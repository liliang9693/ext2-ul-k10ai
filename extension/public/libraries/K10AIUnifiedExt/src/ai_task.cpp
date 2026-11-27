// ai_task.cpp —— TFLite 统一推理任务: 检测 (anchor 解码 + NMS) / 分类 (sigmoid/argmax)
// 移植自 multissd_pipeline + mobilenetcls_pipeline/arduino_template/ai_task.cpp, 差异:
//   1) 模型字节运行时从 flash 加载 (mmap "model" 分区 / SPIFFS /model.tflite,
//      aiTaskInit 注入; 配置常量同源, 由 k10ai_model.cpp 装配为 K10AiModelConfig)
//   2) anchor/阈值/尺寸等全部为运行时配置 (K10AiModelConfig); 模式自动判定
//      (cfg->anchors > 0 = 检测模型; 否则分类模型, 走分类预处理/解码分支)
//   3) 任务可启停 (原版开机常驻); 每帧结果额外发布给 k10ai 快照
#include "ai_task.h"
#include "K10AIDetect.h"
#include "JpegImage.h"
#include <Arduino.h>
#include "all_ops_resolver.h"
#include "esp_camera.h"
#include "tensorflow/lite/micro/tflite_bridge/micro_error_reporter.h"
#include "tensorflow/lite/micro/micro_interpreter.h"
#include "tensorflow/lite/schema/schema_generated.h"
#include "esp-nn/esp_nn.h" // 引入 ESP_NN/ARCH_ESP32_S3 宏, 与内核侧(conv.cc)同一判定
#include "screen_task.h"
#include "mbedtls/sha256.h" // 模型 SHA256 校验
#include <math.h>
#include "esp_task_wdt.h"
#include "test_images.h" // 开机自检测试图片
#define LOCAL_TAG "AI_TASK"

/// @brief holds rgb image data
namespace
{
  tflite::ErrorReporter *error_reporter = nullptr;
  const tflite::Model *model = nullptr;
  tflite::MicroInterpreter *interpreter = nullptr;
  TfLiteTensor *input = nullptr;
  // 运行时模型配置 (aiTaskInit 注入, k10ai_u_model.h 的 k10ai_model_cfg)
  const K10AiModelConfig *s_cfg = nullptr;
  const unsigned char *s_modelData = nullptr;
  unsigned s_modelLen = 0;
  // An area of memory to use for input, output, and intermediate arrays.
  uint8_t *tensor_arena = nullptr;
  // 模型期望的输入尺寸(从 input tensor 动态读取)
  int model_input_height = 0;
  int model_input_width = 0;
  int model_input_channels = 0;
  // 临时缓冲区:存放解码后的全尺寸 RGB888 图像
  uint8_t *rgb_buffer = nullptr;
  // 临时缓冲区:存放缩放后的 HWC uint8 图像
  uint8_t *resized_buffer = nullptr;
  // 模型输入数据格式: true=NCHW(PyTorch), false=NHWC(TF)
  bool input_is_nchw = false;
  // 双输出张量索引: 固定 output(0)=cls logits, output(1)=box 偏移 (多类时按
  // 元素数无法区分, 见 initTFInterpreter 中的防呆核对)
  int cls_out_index = -1;
  int box_out_index = -1;

  // 任务生命周期
  TaskHandle_t s_aiTaskHandle = nullptr;
  volatile bool s_aiStop = false;
  bool s_interpreterReady = false;
  // 运行时置信度阈值 (aiTaskInit 时取 cfg 默认值, 积木可覆盖)
  float s_confThreshold = 0.3f;
}

void aiTaskSetConfThreshold(float t) { s_confThreshold = t; }
float aiTaskGetConfThreshold() { return s_confThreshold; }

/// @brief 面积缩放 (box filter) RGB888 图像 —— 对齐训练端 PIL BILINEAR 的缩放行为
/// @note  最近邻缩放与训练预处理不一致; 面积缩放按覆盖加权平均, 上/下采样均无伪影
///        全整数实现: 权重 = 源像素被目标像素覆盖的面积, 以 (1/src) x (1/src) 为单位;
///        覆盖面积和 <= src_w*src_h, 累加器最大 255 * src_w * src_h (~14.7M @240x240), uint32 安全
void resize_rgb888(const uint8_t *src, int src_w, int src_h,
                   uint8_t *dst, int dst_w, int dst_h)
{
  for (int dy = 0; dy < dst_h; dy++)
  {
    // 目标行 dy 覆盖的源行区间 (分子表示, 分母 dst_h)
    const int fy0n = dy * src_h;
    const int fy1n = fy0n + src_h;
    int sy0 = fy0n / dst_h, sy1 = (fy1n + dst_h - 1) / dst_h; // 覆盖的源行区间 [sy0, sy1)
    if (sy1 > src_h) sy1 = src_h;
    for (int dx = 0; dx < dst_w; dx++)
    {
      const int fx0n = dx * src_w;
      const int fx1n = fx0n + src_w;
      int sx0 = fx0n / dst_w, sx1 = (fx1n + dst_w - 1) / dst_w;
      if (sx1 > src_w) sx1 = src_w;
      uint32_t r = 0, g = 0, b = 0, wsum = 0;
      for (int sy = sy0; sy < sy1; sy++)
      {
        // wy = 行覆盖长度 * dst_h (整数), 同列 wx
        int y0n = fy0n > sy * dst_h ? fy0n : sy * dst_h;
        int y1n = fy1n < (sy + 1) * dst_h ? fy1n : (sy + 1) * dst_h;
        uint32_t wy = (uint32_t)(y1n - y0n);
        if (wy == 0) continue;
        for (int sx = sx0; sx < sx1; sx++)
        {
          int x0n = fx0n > sx * dst_w ? fx0n : sx * dst_w;
          int x1n = fx1n < (sx + 1) * dst_w ? fx1n : (sx + 1) * dst_w;
          uint32_t wx = (uint32_t)(x1n - x0n);
          if (wx == 0) continue;
          uint32_t w = wx * wy;
          const uint8_t *p = src + (sy * src_w + sx) * 3;
          r += (uint32_t)p[0] * w;
          g += (uint32_t)p[1] * w;
          b += (uint32_t)p[2] * w;
          wsum += w;
        }
      }
      uint8_t *d = dst + (dy * dst_w + dx) * 3;
      d[0] = (uint8_t)((r + wsum / 2) / wsum); // 四舍五入均值
      d[1] = (uint8_t)((g + wsum / 2) / wsum);
      d[2] = (uint8_t)((b + wsum / 2) / wsum);
    }
  }
}

/// @brief 读取模型输出(支持 float32 / int8), 返回第 i 个 logit
/// 模型输出为原始 logits (最后一个算子是 DEQUANTIZE, 图内无 softmax)
static float readOutputLogit(const TfLiteTensor *out, int i)
{
  if (out->type == kTfLiteFloat32)
    return out->data.f[i];
  // int8 输出: 反量化
  return (float)((int)out->data.int8[i] - out->params.zero_point) * out->params.scale;
}

typedef struct
{
  float x1, y1, x2, y2, conf;
  int cls; // 类别 id (0..C-1, 对应 cfg->labels 下标)
} Detection;

/// @brief 当前模型是否检测模式 (anchors>0); 否则分类模式
static inline bool aiTaskIsDetection()
{
  return s_cfg && s_cfg->anchors > 0;
}

// ===== 分类解码 (来自 mobilenetcls_pipeline) =====
// sigmoid 查表: 初始化时用 expf 生成, [-8,8] 线性插值, 误差 < 1e-4
static const int kSigTableSize = 256;
static float sig_table[kSigTableSize + 1];
static void buildSigmoidTable()
{
  for (int i = 0; i <= kSigTableSize; i++)
    sig_table[i] = 1.0f / (1.0f + expf(8.0f - 16.0f * i / kSigTableSize)); // sigmoid(-8+16i/N)
}
static inline float sigmoidFast(float x)
{
  if (x <= -8.0f)
    return 0.0f;
  if (x >= 8.0f)
    return 1.0f;
  float t = (x + 8.0f) * (kSigTableSize / 16.0f);
  int i = (int)t;
  return sig_table[i] + (sig_table[i + 1] - sig_table[i]) * (t - i);
}

/// @brief 分类解码: 输出 logit(s) -> (类别, 置信度); 阈值运行时可调 (默认取配置)
/// 二分类: 单 logit -> sigmoid -> 与阈值比较;
/// 多分类: C 路 logits -> argmax, 置信度 = softmax(最大 logit), 归一到 [0,1]
static void decodeClassification(int *out_cls, float *out_conf)
{
  TfLiteTensor *out = interpreter->output(0);
  int cls = 0;
  float prob = 0.0f;
  if (s_cfg->is_binary)
  {
    prob = sigmoidFast(readOutputLogit(out, 0));
    cls = prob >= aiTaskGetConfThreshold() ? 1 : 0;
    prob = cls == 1 ? prob : (1.0f - prob); // 预测类别的置信度
  }
  else
  {
    // 多分类: C 路 logits -> argmax; 置信度 = softmax(最大 logit), 归一到 [0,1]
    int best = 0;
    float bv = readOutputLogit(out, 0);
    for (int i = 1; i < s_cfg->num_classes; i++)
    {
      float v = readOutputLogit(out, i);
      if (v > bv)
      {
        bv = v;
        best = i;
      }
    }
    cls = best;
    // 数值稳定 softmax: 以最大 logit 为基准平移 (C 最多十几类, 开销可忽略)
    float sum = 1.0f; // exp(0) 对应 best 自身
    for (int i = 0; i < s_cfg->num_classes; i++)
      if (i != best)
        sum += expf(readOutputLogit(out, i) - bv);
    prob = 1.0f / sum;
  }
  *out_cls = cls;
  *out_conf = prob;
}

/// @brief 安全取类别标签 (越界/未加载回退 "cls?"); 串口日志用
static const char *clsLabel(int c)
{
  return (s_cfg && c >= 0 && c < s_cfg->num_classes && s_cfg->labels)
             ? s_cfg->labels[c] : "cls?";
}

/// @brief 两框 IoU (源图像素坐标, kSourceSize)
static float boxIoU(const Detection &a, const Detection &b)
{
  float ix1 = a.x1 > b.x1 ? a.x1 : b.x1;
  float iy1 = a.y1 > b.y1 ? a.y1 : b.y1;
  float ix2 = a.x2 < b.x2 ? a.x2 : b.x2;
  float iy2 = a.y2 < b.y2 ? a.y2 : b.y2;
  float iw = ix2 - ix1, ih = iy2 - iy1;
  if (iw <= 0.0f || ih <= 0.0f)
    return 0.0f;
  float inter = iw * ih;
  float uni = (a.x2 - a.x1) * (a.y2 - a.y1) + (b.x2 - b.x1) * (b.y2 - b.y1) - inter;
  return uni > 0.0f ? inter / uni : 0.0f;
}

/// @brief 检测解码: cls/box 双输出 -> 源图像素框 (置信度筛选 + 贪心 NMS)
/// anchor/特征图/阈值均来自运行时配置 s_cfg; 置信度阈值运行时可调
static int decodeDetections(Detection *out)
{
  TfLiteTensor *cls_out = interpreter->output(cls_out_index);
  TfLiteTensor *box_out = interpreter->output(box_out_index);
  const int kMaxCand = 128;
  Detection cand[kMaxCand];
  int ncand = 0;
  const int nc = 1 + s_cfg->num_classes; // 每 anchor cls 通道数 (ch0=背景, ch1..C=正类)
  const float confThr = aiTaskGetConfThreshold();
  // 廉价预过滤: 最优正类 logit - 背景 logit >= 阈值 (C=1 时等价旧版 cls1-cls0)
  const float logitThr = logf(confThr / (1.0f - confThr));
  const int srcSize = s_cfg->source_size;

  for (int s = 0; s < 3; s++)
  {
    int size = s_cfg->feature_sizes[s];
    for (int y = 0; y < size; y++)
      for (int x = 0; x < size; x++)
        for (int a = 0; a < 4; a++)
        {
          int i = s_cfg->scale_offsets[s] + (y * size + x) * 4 + a;
          float bg = readOutputLogit(cls_out, i * nc);
          float best = readOutputLogit(cls_out, i * nc + 1);
          int best_k = 0;
          for (int k = 1; k < s_cfg->num_classes; k++)
          {
            float v = readOutputLogit(cls_out, i * nc + 1 + k);
            if (v > best)
            {
              best = v;
              best_k = k;
            }
          }
          float d = best - bg;
          if (d < logitThr)
            continue;
          // softmax (数值稳定: 以 best 为基准平移); C=1 时等价 sigmoid(best-bg)
          float sum = expf(bg - best) + 1.0f;
          for (int k = 0; k < s_cfg->num_classes; k++)
            if (k != best_k)
              sum += expf(readOutputLogit(cls_out, i * nc + 1 + k) - best);
          float conf = 1.0f / sum;
          // 二次过滤: C>1 时其他正类的 exp 项会进一步压低 softmax conf,
          // 预过滤 (best-bg>=logitThr) 通过 != 最终 conf 达标 (多类实测会出现
          // conf 0.15~0.29 的噪声检出漏网, PC 端 filter_dets 无此问题)
          if (conf < confThr)
            continue;
          float ax = (x + 0.5f) / size, ay = (y + 0.5f) / size;
          float aw = s_cfg->anchor_wh[s][a][0], ah = s_cfg->anchor_wh[s][a][1];
          // variance=0.1/0.2 (cfg 可调); exp 参数 clamp ±10 防溢出
          float cx = ax + readOutputLogit(box_out, i * 4) * s_cfg->variance_center * aw;
          float cy = ay + readOutputLogit(box_out, i * 4 + 1) * s_cfg->variance_center * ah;
          float ew = readOutputLogit(box_out, i * 4 + 2) * s_cfg->variance_size;
          float eh = readOutputLogit(box_out, i * 4 + 3) * s_cfg->variance_size;
          if (ew > 10.0f) ew = 10.0f; else if (ew < -10.0f) ew = -10.0f;
          if (eh > 10.0f) eh = 10.0f; else if (eh < -10.0f) eh = -10.0f;
          float w = aw * expf(ew), h = ah * expf(eh);
          float x1 = cx - w * 0.5f, y1 = cy - h * 0.5f;
          float x2 = cx + w * 0.5f, y2 = cy + h * 0.5f;
          if (x1 < 0.0f) x1 = 0.0f; // clamp [0,1] (解码后框)
          if (y1 < 0.0f) y1 = 0.0f;
          if (x2 > 1.0f) x2 = 1.0f;
          if (y2 > 1.0f) y2 = 1.0f;
          if (ncand < kMaxCand)
            cand[ncand++] = {x1 * srcSize, y1 * srcSize,
                             x2 * srcSize, y2 * srcSize,
                             conf, best_k};
        }
  }
  // 候选按 conf 降序 (插入排序, 候选少)
  for (int i = 1; i < ncand; i++)
  {
    Detection key = cand[i];
    int j = i - 1;
    while (j >= 0 && cand[j].conf < key.conf)
    {
      cand[j + 1] = cand[j];
      j--;
    }
    cand[j + 1] = key;
  }
  // 贪心 NMS: 同类且 IoU > 阈值才抑制 (跨类不互压: 人抱着猫时 person/cat 框共存)
  const int maxDet = s_cfg->max_det > SCREEN_MAX_DET ? SCREEN_MAX_DET : s_cfg->max_det;
  int n = 0;
  for (int i = 0; i < ncand && n < maxDet; i++)
  {
    bool keep = true;
    for (int j = 0; j < n; j++)
      if (cand[i].cls == out[j].cls && boxIoU(cand[i], out[j]) > s_cfg->nms_iou_threshold)
      {
        keep = false;
        break;
      }
    if (keep)
      out[n++] = cand[i];
  }
  return n;
}

/// @brief 外部模型数组与配置匹配校验 (防 anchor 配置与模型错位)
/// @note  SPIFFS 路径文件长度精确, 校验尺寸 + SHA256 前 4 字节;
///        mmap 分区读不到真实文件长度, 跳过 (TFL3 魔数 + kAnchors/输入尺寸双重兜底)
static bool verifyModel(const unsigned char *data, unsigned len,
                        const K10AiModelConfig *cfg, bool from_mmap)
{
  if (from_mmap)
  {
    ESP_LOGW(LOCAL_TAG, "model 来自 mmap 分区, 跳过尺寸/SHA256 校验");
    return true;
  }
  if (len != cfg->tflite_size)
  {
    ESP_LOGE(LOCAL_TAG, "模型尺寸不匹配: 文件 %u vs 配置 %u (model.tflite 与 "
             "model_config.h 来自不同次导出!)", len, cfg->tflite_size);
    return false;
  }
  uint8_t sha[32];
  mbedtls_sha256(data, len, sha, 0);
  uint32_t got = ((uint32_t)sha[0] << 24) | ((uint32_t)sha[1] << 16)
               | ((uint32_t)sha[2] << 8) | (uint32_t)sha[3];
  if (got != cfg->sha256_32)
  {
    ESP_LOGE(LOCAL_TAG, "模型 SHA256 不匹配: 0x%08lX vs 配置 0x%08lX (配置与模型错位!)",
             (unsigned long)got, (unsigned long)cfg->sha256_32);
    return false;
  }
  ESP_LOGI(LOCAL_TAG, "模型校验通过 (%s: size=%u, sha32=0x%08lX)",
           cfg->name, len, (unsigned long)got);
  return true;
}

static TfLiteStatus initTFInterpreter(const unsigned char *model_data,
                                      unsigned model_len,
                                      const K10AiModelConfig *cfg,
                                      bool from_mmap)
{
  static tflite::MicroErrorReporter micro_error_reporter;
  error_reporter = &micro_error_reporter;
  // 模型运行时从 flash 加载 (mmap "model" 分区 或 SPIFFS /model.tflite)
  if (!verifyModel(model_data, model_len, cfg, from_mmap))
  {
    return kTfLiteError;
  }
  tensor_arena = (uint8_t *)ps_malloc(cfg->arena_bytes);
  if (!tensor_arena)
  {
    ESP_LOGE(LOCAL_TAG, "Failed to allocate tensor arena (%d bytes)", cfg->arena_bytes);
    return kTfLiteError;
  }
  model = tflite::GetModel(model_data);
  if (model->version() != TFLITE_SCHEMA_VERSION)
  {
    ESP_LOGE(LOCAL_TAG,
        "Model provided is schema version %d not equal "
        "to supported version %d.",
        model->version(), TFLITE_SCHEMA_VERSION);
    return kTfLiteError;
  }
  CREATE_ALL_OPS_RESOLVER(op_resolver)
  static tflite::MicroInterpreter static_interpreter(
      model, op_resolver, tensor_arena, cfg->arena_bytes);
  interpreter = &static_interpreter;

  TfLiteStatus allocate_status = interpreter->AllocateTensors();
  if (allocate_status != kTfLiteOk)
  {
    ESP_LOGE(LOCAL_TAG, "AllocateTensors() failed");
    return kTfLiteError;
  }
  buildSigmoidTable(); // sigmoid 查表 (二分类解码用, 检测模式闲置)
  input = interpreter->input(0);
  ESP_LOGI(LOCAL_TAG, "Input Shape");
  for (int i = 0; i < input->dims->size; i++)
  {
    ESP_LOGI(LOCAL_TAG, "%d", input->dims->data[i]);
  }

  ESP_LOGI(LOCAL_TAG, "%s", TfLiteTypeGetName(input->type));
  ESP_LOGI(LOCAL_TAG, "Input quant: scale=%.6f, zero_point=%d",
           input->params.scale, input->params.zero_point);

  TfLiteTensor *output = interpreter->output(0);
  ESP_LOGI(LOCAL_TAG, "Output Shape");
  for (int i = 0; i < output->dims->size; i++)
  {
    ESP_LOGI(LOCAL_TAG, "%d", output->dims->data[i]);
  }
  ESP_LOGI(LOCAL_TAG, "%s", TfLiteTypeGetName(output->type));
  ESP_LOGI(LOCAL_TAG, "Arena Used:%d bytes of memory", interpreter->arena_used_bytes());

  // 性能诊断: CPU 频率 / 内存分布 / arena 位置 / esp_nn 状态
  ESP_LOGI(LOCAL_TAG, "===== 性能诊断 =====");
  ESP_LOGI(LOCAL_TAG, "CPU freq: %d MHz", getCpuFrequencyMhz());
  ESP_LOGI(LOCAL_TAG, "Arena size: %d KB, used: %d KB",
           cfg->arena_bytes / 1024, interpreter->arena_used_bytes() / 1024);
  ESP_LOGI(LOCAL_TAG, "Arena in %s",
           heap_caps_get_free_size(MALLOC_CAP_SPIRAM) > 0 ? "PSRAM" : "DRAM");
  ESP_LOGI(LOCAL_TAG, "Free internal RAM: %u bytes",
           (unsigned)heap_caps_get_free_size(MALLOC_CAP_INTERNAL));
  ESP_LOGI(LOCAL_TAG, "Free PSRAM: %u bytes",
           (unsigned)heap_caps_get_free_size(MALLOC_CAP_SPIRAM));
  ESP_LOGI(LOCAL_TAG, "ESP_NN: %s",
#if defined(ARCH_ESP32_S3)
           "ENABLED (ESP32-S3 SIMD vector kernels)"
#elif defined(CONFIG_NN_OPTIMIZED)
           "ENABLED (generic optimized kernels)"
#else
           "DISABLED (reference kernels, will be slow)"
#endif
  );
  ESP_LOGI(LOCAL_TAG, "=====================");

  // ===== 输出张量校验: 检测/分类两种模式 =====
  auto countElems = [](TfLiteTensor *t) {
    int elems = 1;
    for (int i = 0; i < t->dims->size; i++)
      elems *= t->dims->data[i];
    return elems;
  };
  int elems0 = countElems(interpreter->output(0));
  if (cfg->anchors > 0)
  {
    // 固定双输出: output(0)=cls logits [1,N,1+C], output(1)=box 偏移 [1,N,4]
    // (多类时按元素数无法区分, 顺序与训练侧导出约定一致; 元素数防呆核对,
    //  顺序相反的模型自动互换, 保证 cls/box 与 1+C/4 通道数严格对上)
    int n_outputs = interpreter->outputs_size();
    if (n_outputs < 2)
    {
      ESP_LOGE(LOCAL_TAG, "输出张量不足 (期望 cls/box 双输出, 实际 %d 个)", n_outputs);
      return kTfLiteError;
    }
    int expect_cls = cfg->anchors * (1 + cfg->num_classes);
    int expect_box = cfg->anchors * 4;
    int elems1 = countElems(interpreter->output(1));
    if (elems0 == expect_cls && elems1 == expect_box)
    {
      cls_out_index = 0;
      box_out_index = 1;
    }
    else if (elems0 == expect_box && elems1 == expect_cls)
    {
      cls_out_index = 1; // 模型导出顺序相反, 互换
      box_out_index = 0;
    }
    else
    {
      ESP_LOGE(LOCAL_TAG, "输出张量形状与配置不符! (期望 cls=%d/box=%d 元素, 实际 output0=%d/output1=%d; "
               "anchor 数或 num_classes 配置与模型错位?)", expect_cls, expect_box, elems0, elems1);
      return kTfLiteError;
    }
    ESP_LOGI(LOCAL_TAG, "SSD 输出: 分类=output[%d], 检测框=output[%d] (%d classes)",
             cls_out_index, box_out_index, cfg->num_classes);
  }
  else
  {
    // 分类: 单输出, 元素数应为 1 (二分类单 logit) 或 num_classes (多分类)
    if (interpreter->outputs_size() < 1)
    {
      ESP_LOGE(LOCAL_TAG, "无输出张量");
      return kTfLiteError;
    }
    int expect = cfg->is_binary ? 1 : cfg->num_classes;
    if (elems0 != expect)
    {
      ESP_LOGE(LOCAL_TAG, "分类输出元素数不匹配: 模型 %d vs 配置 %d (模型与 model_config.h 错位!)",
               elems0, expect);
      return kTfLiteError;
    }
    cls_out_index = 0;
    box_out_index = -1;
    ESP_LOGI(LOCAL_TAG, "分类输出: output[0] = %d 路 logits (is_binary=%d)", elems0, cfg->is_binary);
  }

  // 读取模型期望的输入尺寸
  TfLiteIntArray *dims = input->dims;
  if (dims->size == 4)
  {
    if (dims->data[1] == 3 || dims->data[1] == 1)
    {
      // NCHW: [batch, channels, height, width]
      input_is_nchw = true;
      model_input_channels = dims->data[1];
      model_input_height = dims->data[2];
      model_input_width = dims->data[3];
    }
    else
    {
      // NHWC: [batch, height, width, channels]
      input_is_nchw = false;
      model_input_height = dims->data[1];
      model_input_width = dims->data[2];
      model_input_channels = dims->data[3];
    }
  }
  // 输入尺寸与配置二次核对
  if (model_input_width != cfg->input_size || model_input_height != cfg->input_size)
  {
    ESP_LOGE(LOCAL_TAG, "模型输入 %dx%d 与配置的 %d 不一致!",
             model_input_width, model_input_height, cfg->input_size);
    return kTfLiteError;
  }
  ESP_LOGI(LOCAL_TAG, "Model expects: %dx%dx%d", model_input_width, model_input_height, model_input_channels);

  // 分配临时缓冲区存放全尺寸 RGB888 (摄像头帧, source_size)
  rgb_buffer = (uint8_t *)ps_malloc(cfg->source_size * cfg->source_size * 3);
  if (!rgb_buffer)
  {
    ESP_LOGE(LOCAL_TAG, "Failed to allocate rgb_buffer");
    return kTfLiteError;
  }
  // 分配缩放后的临时缓冲区 (模型输入尺寸)
  resized_buffer = (uint8_t *)ps_malloc(model_input_width * model_input_height * model_input_channels);
  if (!resized_buffer)
  {
    ESP_LOGE(LOCAL_TAG, "Failed to allocate resized_buffer");
    return kTfLiteError;
  }

  s_interpreterReady = true;
  return kTfLiteOk;
}

// 前声明: writeTestImageToInput 定义在后面, aiTask 中先用到
static void writeTestImageToInput(const unsigned char *src);

void aiTask(void *pvParameters)
{
  QueueHandle_t jpegQueue = *(QueueHandle_t *)pvParameters; // aiTaskStart 传的是"指向句柄的指针", 需解引用
  free(pvParameters); // 释放包装内存
  JpegImage image;
  ESP_LOGI(LOCAL_TAG, "Starting AI Task (%s, %d classes)",
           clsLabel(0), s_cfg->num_classes);
  while (!s_aiStop)
  {

    if (xQueueReceive(jpegQueue, &image, pdMS_TO_TICKS(100)) == pdTRUE)
    {
      if (image.format == IMG_RGB565)
      {
        // RGB565 直转 RGB888 (不经 JPEG 编解码, 避免丢色)
        fmt2rgb888(image.data, image.length, PIXFORMAT_RGB565, rgb_buffer);
        free(image.data);
      }
      else
      {
        // JPEG 路径 (兼容旧流程)
        fmt2rgb888(image.data, image.length, PIXFORMAT_JPEG, rgb_buffer);
        free(image.data);
      }
      // 缩放+量化写入 input tensor (通用面积缩放路径, 对齐训练端 BILINEAR)
      resize_rgb888(rgb_buffer, s_cfg->source_size, s_cfg->source_size,
                    resized_buffer, model_input_width, model_input_height);
      writeTestImageToInput(resized_buffer);
      delay(10); // feed watchdog
      uint32_t start = millis();
      uint32_t infer_ms = 0;
      esp_task_wdt_delete(xTaskGetCurrentTaskHandle());
      if (kTfLiteOk != interpreter->Invoke())
      {
        ESP_LOGE(LOCAL_TAG, "Invoke failed.");
      }
      else
      {
        // 推理耗时进快照 (屏幕状态栏/推理耗时(ms) 积木可读), 不再自动刷串口
        infer_ms = millis() - start;
      }
      esp_task_wdt_add(xTaskGetCurrentTaskHandle());

      // ===== 后处理: 检测 (anchor 解码 + NMS) / 分类 (sigmoid/argmax) =====
      ScreenDets sd;
      memset(&sd, 0, sizeof(sd));
      sd.ndet = 0;
      sd.top_cls = -1;
      sd.top_conf = 0.0f;
      sd.infer_ms = infer_ms;
      if (aiTaskIsDetection())
      {
        Detection dets[SCREEN_MAX_DET];
        int ndet = decodeDetections(dets);
        for (int i = 0; i < ndet; i++)
          ESP_LOGI(LOCAL_TAG, "%s[%d] conf=%.3f box(%d)=[%.1f,%.1f,%.1f,%.1f]",
                   clsLabel(dets[i].cls), i, dets[i].conf, s_cfg->source_size,
                   dets[i].x1, dets[i].y1, dets[i].x2, dets[i].y2);
        sd.ndet = ndet > SCREEN_MAX_DET ? SCREEN_MAX_DET : ndet;
        for (int i = 0; i < sd.ndet; i++)
        {
          sd.x1[i] = dets[i].x1;
          sd.y1[i] = dets[i].y1;
          sd.x2[i] = dets[i].x2;
          sd.y2[i] = dets[i].y2;
          sd.conf[i] = dets[i].conf;
          sd.cls[i] = dets[i].cls;
        }
      }
      else
      {
        // 分类: 解码 + 发布 (ndet=0, 屏幕不画框; 状态栏画预测标签大字)
        decodeClassification(&sd.top_cls, &sd.top_conf);
        ESP_LOGI(LOCAL_TAG, "cls=%d (%s) conf=%.3f",
                 sd.top_cls, clsLabel(sd.top_cls), sd.top_conf);
      }

      // ===== 推送结果到屏幕任务 + Mind+ 快照 =====
      screenUpdateDetections(&sd);
      k10ai_publish_detections(&sd);
    }
  }
  ESP_LOGI(LOCAL_TAG, "AI Task exiting");
  s_aiTaskHandle = nullptr;
  vTaskDelete(nullptr);
}

/// @brief 把已是模型输入尺寸的 uint8 HWC 像素写入 input tensor
///        自动适配 input->type (float32/int8/uint8) 和布局 (NCHW/NHWC)
///        归一化契约按模型模式分支:
///          检测 (multissd_pipeline):    float /255.0; int8 = px/scale (归一化烘进图外, [0,1] 域)
///          分类 (mobilenetcls_pipeline): float /127.5-1; int8 = (px/127.5-1)/scale ([-1,1] 域)
static void writeTestImageToInput(const unsigned char *src)
{
  int H = model_input_height;
  int W = model_input_width;
  int C = model_input_channels; // 3
  int total = H * W * C;
  const bool det = aiTaskIsDetection();

  if (input->type == kTfLiteFloat32)
  {
    float *dst = input->data.f;
    if (det)
    {
      // 检测契约: [0,1] 归一化 /255.0
      if (input_is_nchw)
      {
        // NCHW: [C][H][W]
        for (int c = 0; c < C; c++)
          for (int y = 0; y < H; y++)
            for (int x = 0; x < W; x++)
              dst[c * H * W + y * W + x] = src[(y * W + x) * C + c] / 255.0f;
      }
      else
      {
        // NHWC: [H][W][C]
        for (int i = 0; i < total; i++)
          dst[i] = src[i] / 255.0f;
      }
    }
    else
    {
      // 分类契约: [-1,1] 归一化 /127.5-1
      if (input_is_nchw)
      {
        for (int c = 0; c < C; c++)
          for (int y = 0; y < H; y++)
            for (int x = 0; x < W; x++)
              dst[c * H * W + y * W + x] =
                  (float)src[(y * W + x) * C + c] / 127.5f - 1.0f;
      }
      else
      {
        for (int i = 0; i < total; i++)
          dst[i] = (float)src[i] / 127.5f - 1.0f;
      }
    }
  }
  else if (input->type == kTfLiteInt8)
  {
    const float inv_scale = 1.0f / input->params.scale;
    const int zp = input->params.zero_point;
    if (det)
    {
      // 检测量化契约: q = round(px / scale) + zp (px>=0), clamp [-128,127]
      for (int i = 0; i < total; i++)
      {
        // (int)(x+0.5) 等价 lroundf (x>=0), 224 输入下每帧 15 万次调用值得省
        int q = (int)((float)src[i] * inv_scale + 0.5f) + zp;
        if (q < -128)
          q = -128;
        else if (q > 127)
          q = 127;
        input->data.int8[i] = (int8_t)q;
      }
    }
    else
    {
      // 分类量化契约 (mobilenetcls_pipeline 实测导出): 输入为 [-1,1] 归一化域 int8
      // (scale≈2/255=0.007839, zp=0), 归一化 NOT 烘进 tflite 图 ——
      // 必须先 v = px/127.5 - 1 再 q = round(v/scale) + zp, clamp [-128,127]。
      // (直接拿原始像素 px/scale 会让 px>=2 全部饱和到 127, 模型输出废掉)
      if (input_is_nchw)
      {
        for (int c = 0; c < C; c++)
          for (int y = 0; y < H; y++)
            for (int x = 0; x < W; x++)
            {
              float v = (float)src[(y * W + x) * C + c] / 127.5f - 1.0f;
              // (int)(x±0.5) 等价 lroundf, 96 输入下每帧 2.7 万像素值得省
              int q = (int)(v * inv_scale + (v >= 0 ? 0.5f : -0.5f)) + zp;
              if (q < -128)
                q = -128;
              else if (q > 127)
                q = 127;
              input->data.int8[c * H * W + y * W + x] = (int8_t)q;
            }
      }
      else
      {
        // NHWC: [H][W][C] (tinynn fuse_transform 导出的实际布局)
        for (int i = 0; i < total; i++)
        {
          float v = (float)src[i] / 127.5f - 1.0f;
          int q = (int)(v * inv_scale + (v >= 0 ? 0.5f : -0.5f)) + zp;
          if (q < -128)
            q = -128;
          else if (q > 127)
            q = 127;
          input->data.int8[i] = (int8_t)q;
        }
      }
    }
  }
  else
  {
    // uint8 直接拷贝
    memcpy(input->data.uint8, src, total);
  }
}

/// @brief 自检/诊断入口: test_images 先缩放到模型输入尺寸再写入
static void writeTestImageScaled(const unsigned char *src)
{
  if (model_input_width != TEST_IMG_SIZE || model_input_height != TEST_IMG_SIZE)
  {
    resize_rgb888(src, TEST_IMG_SIZE, TEST_IMG_SIZE, resized_buffer, model_input_width, model_input_height);
    src = resized_buffer;
  }
  writeTestImageToInput(src);
}

/// @brief 启动自检: 用 test_images.h 样本验证 推理+解码 链路
static void runSelfTest()
{
  ESP_LOGI(LOCAL_TAG, "==== AI 自检开始 (%d 张样本, 输入 %dx%d) ====",
           NUM_TEST_IMAGES, TEST_IMG_SIZE, TEST_IMG_SIZE);
  for (int i = 0; i < NUM_TEST_IMAGES; i++)
  {
    writeTestImageScaled(test_images[i]);
    uint32_t t0 = millis();
    TfLiteStatus status = interpreter->Invoke();
    uint32_t dt = millis() - t0;
    if (status != kTfLiteOk)
    {
      ESP_LOGE(LOCAL_TAG, "自检 Invoke 失败 (image %d)", i);
      continue;
    }
    if (aiTaskIsDetection())
    {
      Detection dets[SCREEN_MAX_DET];
      int ndet = decodeDetections(dets);
      Serial.printf("[AI_TASK][自检 %d] %s | 检出 %d | 推理 %lu ms (%.1f FPS)\n",
                    i, test_image_names[i], ndet, (unsigned long)dt,
                    dt > 0 ? 1000.0f / dt : 0.0f);
      for (int j = 0; j < ndet; j++)
        ESP_LOGI(LOCAL_TAG, "    conf=%.3f box(%d)=[%.1f,%.1f,%.1f,%.1f]",
                 dets[j].conf, s_cfg->source_size,
                 dets[j].x1, dets[j].y1, dets[j].x2, dets[j].y2);
    }
    else
    {
      // 分类: 检测版样本图仅验证 Invoke 链路通畅 (输出语义对分类模型无意义)
      int cls;
      float conf;
      decodeClassification(&cls, &conf);
      Serial.printf("[AI_TASK][自检 %d] %s | cls=%d conf=%.3f (样本图非分类集, 仅验证链路) | 推理 %lu ms\n",
                    i, test_image_names[i], cls, conf, (unsigned long)dt);
    }
  }
  ESP_LOGI(LOCAL_TAG, "==== AI 自检完成 ====");
}

/// @brief 初始化解释器并自检 (不创建任务); 配置与模型数组来自运行时 flash 加载
bool aiTaskInit(const unsigned char *model_data, unsigned model_len,
                const K10AiModelConfig *cfg, bool from_mmap)
{
  if (s_interpreterReady)
    return true;
  if (cfg == nullptr || model_data == nullptr || model_len == 0)
  {
    ESP_LOGE(LOCAL_TAG, "aiTaskInit: 模型数组/配置为空 (flash 模型未烧入?)");
    return false;
  }
  s_cfg = cfg;
  s_modelData = model_data;
  s_modelLen = model_len;
  s_confThreshold = cfg->conf_threshold;
  ESP_LOGI(LOCAL_TAG, "Creating tensorflow interpreter (%s, %s模式)",
           cfg->name, cfg->anchors > 0 ? "检测" : (cfg->is_binary ? "二分类" : "多分类"));
  TfLiteStatus initStatus = initTFInterpreter(model_data, model_len, cfg, from_mmap);
  if (initStatus != kTfLiteOk)
  {
    ESP_LOGE(LOCAL_TAG, "Failed to initialize tensorflow interpreter");
    return false;
  }
  ESP_LOGI(LOCAL_TAG, "Created tensorflow interpreter");
  runSelfTest();
  return true;
}

/// @brief 创建推理任务 (独占 core 1); 重复调用只创建一次
bool aiTaskStart(QueueHandle_t jpegQueue)
{
  if (s_aiTaskHandle != nullptr)
    return true;
  if (!s_interpreterReady)
  {
    ESP_LOGE(LOCAL_TAG, "interpreter not ready, call aiTaskInit first");
    return false;
  }
  QueueHandle_t *params = (QueueHandle_t *)malloc(sizeof(QueueHandle_t));
  *params = jpegQueue;
  s_aiStop = false;
  BaseType_t ok = xTaskCreatePinnedToCore(
      aiTask,    // Task function
      "AI Task", // Name of the task (for debugging purposes)
      8000,      // Stack size (bytes)
      params,    // Parameter to pass to the task
      1,         // Task priority
      &s_aiTaskHandle, // Task handle
      1          // 独占 core 1, 推理不受屏幕/摄像头影响
  );
  if (ok != pdPASS)
  {
    s_aiTaskHandle = nullptr;
    free(params);
    return false;
  }
  return true;
}

/// @brief 停止推理任务 (可再次 aiTaskStart, 解释器复用)
void aiTaskStop()
{
  if (s_aiTaskHandle == nullptr)
    return;
  s_aiStop = true;
  vTaskDelay(pdMS_TO_TICKS(200)); // 等任务退出 (接收超时 100ms)
  if (s_aiTaskHandle != nullptr)  // 兜底强删 (如卡在 Invoke)
  {
    vTaskDelete(s_aiTaskHandle);
    s_aiTaskHandle = nullptr;
  }
}
