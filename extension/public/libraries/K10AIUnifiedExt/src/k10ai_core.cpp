// k10ai_core.cpp —— 生命周期与检测结果快照 (Mind+ 积木 -> 库 API 入口)
//   初始化 (队列+屏幕+自动装配 flash 模型) / 开始推理 / 停止 / 阈值 / 结果读取
// 模型配置来自 model_config.h (BLOCK_ASSET 注入), 模型字节运行时从 flash 加载
#include "K10AIDetect.h"
#include "k10ai_u_model.h"
#include "JpegImage.h"
#include "ai_task.h"
#include "capture_task.h"
#include "esp_log.h"
#include <string.h>

#define LOCAL_TAG "K10AI"

namespace
{
  QueueHandle_t s_aiQueue = nullptr;     // 摄像头复制帧 -> AI
  bool s_inited = false;                 // k10ai_init 完成
  bool s_modelLoaded = false;            // 解释器就绪
  bool s_running = false;                // 推理任务运行中
  const K10AiModelConfig *s_cfg = nullptr; // 已加载模型配置 (labels/num_classes 等)

  // 检测结果快照: AI 任务写入 (k10ai_publish_detections), 积木读取
  portMUX_TYPE s_snapMux = portMUX_INITIALIZER_UNLOCKED;
  ScreenDets s_snapshot;
  bool s_snapshotValid = false;

  // 日志级别与原模板 sketch.ino configureLogs() 一致
  void configureLogs()
  {
    esp_log_level_set("*", ESP_LOG_WARN);
    esp_log_level_set("AI_TASK", ESP_LOG_INFO);
    esp_log_level_set("CAMERA", ESP_LOG_INFO);
    esp_log_level_set("CAMERA_TASK", ESP_LOG_INFO);
    esp_log_level_set("SCREEN", ESP_LOG_INFO);
    esp_log_level_set("MODEL", ESP_LOG_INFO);
    esp_log_level_set("K10AI", ESP_LOG_INFO);
    esp_log_level_set("K10AI_MODEL", ESP_LOG_INFO);
  }
}

void k10ai_publish_detections(const ScreenDets *dets)
{
  if (dets == nullptr)
    return;
  portENTER_CRITICAL(&s_snapMux);
  s_snapshot = *dets;
  s_snapshotValid = true;
  portEXIT_CRITICAL(&s_snapMux);
}

bool k10ai_init()
{
  if (s_inited)
    return true;
  // 不调用 Serial.begin。主程序已经按自己的波特率打开串口，这里再改成 115200 会让监视器看不到日志。
  configureLogs();
  memset(&s_snapshot, 0, sizeof(s_snapshot));
  s_snapshotValid = false;

  s_aiQueue = xQueueCreate(2, sizeof(JpegImage));

  // 摄像头和画布由其他积木创建。这里再点亮一块 TFT 会和 SDK 的画面抢屏。
  // 帧缓冲必须先于模型 arena 申请，否则 5MB 推理内存会把 PSRAM 切碎。
  captureReserveFrame();
  s_inited = true;
  // 外部模型版: 模型运行时从 flash 加载 (mmap "model" 分区 / SPIFFS), init 时自动装配
  if (!s_modelLoaded)
  {
    if (k10ai_load_default_model())
      Serial.printf("[K10AI] 模型装配成功 name=%s\n", s_cfg && s_cfg->name ? s_cfg->name : "?");
    else
      Serial.printf("[K10AI] 模型装配失败\n");
  }
  return true;
}

bool k10ai_load_model_from(const unsigned char *data, unsigned int len,
                           const K10AiModelConfig *cfg,
                           const char *asset_name,
                           bool from_mmap)
{
  if (!k10ai_init())
    return false;
  if (s_modelLoaded)
    return true;
  // 先加载 AI 模型(需要连续 PSRAM), 再启动摄像头(会碎片化 PSRAM) —— 顺序沿用原模板
  s_cfg = cfg;

  // 兼容入口: 旧积木传入的模型包文件名指纹校验 (形如 ..._<sha8十六进制>.zip):
  // 选错包仅警告不阻止; 新扩展不再生成此调用, init 已自动装配 flash 模型
  if (asset_name && asset_name[0] != '\0')
  {
    char expect[9];
    snprintf(expect, sizeof(expect), "%08lx", (unsigned long)(cfg->sha256_32 & 0xFFFFFFFFu));
    if (strstr(asset_name, expect) == nullptr)
    {
      ESP_LOGW(LOCAL_TAG, "模型包不匹配: 积木选择 [%s] 与固件模型 (sha32=%s) 不一致,"
               " 请重新选择正确的模型包后上传!", asset_name, expect);
    }
    else
    {
      ESP_LOGI(LOCAL_TAG, "模型包匹配: %s", asset_name);
    }
  }

  s_modelLoaded = aiTaskInit(data, len, cfg, from_mmap);
  if (!s_modelLoaded)
  {
    ESP_LOGE(LOCAL_TAG, "model load failed (flash 模型或 arena 分配)");
  }
  return s_modelLoaded;
}

bool k10ai_start()
{
  if (!k10ai_init())
    return false;
  if (s_running)
    return true;
  if (!s_modelLoaded)
  {
    Serial.printf("[K10AI] start FAILED: model not loaded\n");
    ESP_LOGE(LOCAL_TAG, "模型未装配: flash 模型加载失败, 请确认模型 zip 已选择并重新上传");
    return false;
  }
  if (!aiTaskStart(s_aiQueue))
  {
    Serial.printf("[K10AI] 推理任务启动失败\n");
    return false;
  }
  if (!captureTaskStart(s_aiQueue))
  {
    aiTaskStop();
    Serial.printf("[K10AI] 推理任务启动失败\n");
    return false;
  }
  s_running = true;
  Serial.printf("[K10AI] 推理任务启动\n");
  return true;
}

void k10ai_stop()
{
  if (!s_running)
    return;
  captureTaskStop();
  aiTaskStop();
  s_running = false;
  portENTER_CRITICAL(&s_snapMux);
  memset(&s_snapshot, 0, sizeof(s_snapshot));
  s_snapshot.top_cls = -1;
  s_snapshotValid = false;
  portEXIT_CRITICAL(&s_snapMux);
  Serial.printf("[K10AI] 推理任务停止\n");
}

namespace
{
  bool s_modeWarned = false;

  bool useMode(bool wantDet)
  {
    const char *modeName = wantDet ? "detection" : "classification";
    Serial.printf("[K10AI] 开始切换 mode=%s\n", modeName);
    if (!k10ai_init())
      return false;
    if (!s_modelLoaded)
    {
      Serial.printf("[K10AI] 模型加载失败 name=%s mode=%s\n",
                    s_cfg && s_cfg->name ? s_cfg->name : "?", modeName);
      return false;
    }
    // 一个分区只有一个模型。anchors>0 才是检测，和积木不一致就不要拿错的输出去画框。
    if (k10ai_is_detection() != wantDet)
    {
      if (!s_modeWarned)
      {
        Serial.printf("[K10AI] 模式不一致: 积木=%s 模型=%s name=%s\n", modeName,
                      k10ai_is_detection() ? "detection" : "classification",
                      s_cfg->name ? s_cfg->name : "?");
        s_modeWarned = true;
      }
      if (s_running)
        k10ai_stop();
      return false;
    }
    s_modeWarned = false;
    if (s_running)
      k10ai_stop();
    Serial.printf("[K10AI] 模型加载成功 name=%s mode=%s\n",
                  s_cfg->name ? s_cfg->name : "?", modeName);
    return k10ai_start();
  }
}

bool k10ai_use_detection() { return useMode(true); }
bool k10ai_use_classification() { return useMode(false); }

bool k10ai_running()
{
  return s_running;
}

bool k10ai_model_ready()
{
  return s_modelLoaded;
}

const char *k10ai_get_class_label()
{
  return k10ai_get_label(0);
}

const char *k10ai_get_label(int index)
{
  if (s_cfg && index >= 0 && index < s_cfg->num_classes &&
      s_cfg->labels && s_cfg->labels[index])
    return s_cfg->labels[index];
  return "AI";
}

void k10ai_set_conf_threshold(float threshold)
{
  if (threshold < 0.01f)
    threshold = 0.01f;
  if (threshold > 0.99f)
    threshold = 0.99f;
  aiTaskSetConfThreshold(threshold);
  Serial.printf("[K10AI] 置信度阈值 %.0f%%\n", threshold * 100.0f);
}

int k10ai_get_count()
{
  portENTER_CRITICAL(&s_snapMux);
  int n = s_snapshotValid ? s_snapshot.ndet : 0;
  portEXIT_CRITICAL(&s_snapMux);
  return n;
}

// 仅在持有 s_snapMux 时调用；index1 为 1 起始目标序号。
static bool snapshotHasDetection(int index1)
{
  return s_snapshotValid && index1 >= 1 && index1 <= s_snapshot.ndet &&
         index1 <= SCREEN_MAX_DET;
}

// which: 0=x1 1=y1 2=w 3=h 4=conf; index1 为 1 起始目标序号
static float snapField(int index1, int which)
{
  float v = 0.0f;
  portENTER_CRITICAL(&s_snapMux);
  if (snapshotHasDetection(index1))
  {
    switch (which)
    {
    case 0:
      v = s_snapshot.x1[index1 - 1];
      break;
    case 1:
      v = s_snapshot.y1[index1 - 1];
      break;
    case 2:
      v = s_snapshot.x2[index1 - 1] - s_snapshot.x1[index1 - 1];
      break;
    case 3:
      v = s_snapshot.y2[index1 - 1] - s_snapshot.y1[index1 - 1];
      break;
    case 4:
      v = s_snapshot.conf[index1 - 1];
      break;
    }
  }
  portEXIT_CRITICAL(&s_snapMux);
  return v;
}

float k10ai_get_x1(int index1) { return snapField(index1, 0); }
float k10ai_get_y1(int index1) { return snapField(index1, 1); }
float k10ai_get_w(int index1) { return snapField(index1, 2); }
float k10ai_get_h(int index1) { return snapField(index1, 3); }
float k10ai_get_conf(int index1) { return snapField(index1, 4); }

static const char *snapName(int index1)
{
  int id = -1;
  portENTER_CRITICAL(&s_snapMux);
  if (snapshotHasDetection(index1))
    id = s_snapshot.cls[index1 - 1];
  portEXIT_CRITICAL(&s_snapMux);
  if (id < 0)
    return "";
  return k10ai_get_label(id);
}

float k10ai_det_x(int index1) { return k10ai_get_x1(index1); }
float k10ai_det_y(int index1) { return k10ai_get_y1(index1); }
float k10ai_det_w(int index1) { return k10ai_get_w(index1); }
float k10ai_det_h(int index1) { return k10ai_get_h(index1); }
float k10ai_det_conf(int index1) { return k10ai_get_conf(index1) * 100.0f; }
const char *k10ai_det_name(int index1) { return snapName(index1); }

int k10ai_get_class_count() { return k10ai_get_count(); }
const char *k10ai_cls_name(int index1) { return snapName(index1); }
float k10ai_cls_conf(int index1) { return k10ai_get_conf(index1) * 100.0f; }

bool k10ai_detected()
{
  return k10ai_is_detection() && k10ai_get_count() > 0;
}

bool k10ai_classified()
{
  return s_cfg && !k10ai_is_detection() && k10ai_get_count() > 0;
}

int k10ai_get_detect_class_id(int index1)
{
  portENTER_CRITICAL(&s_snapMux);
  const int id = snapshotHasDetection(index1) ? s_snapshot.cls[index1 - 1] : -1;
  portEXIT_CRITICAL(&s_snapMux);
  return id;
}

float k10ai_get_conf_threshold()
{
  return aiTaskGetConfThreshold();
}

bool k10ai_is_detection()
{
  return s_cfg && s_cfg->anchors > 0;
}

// ---- 分类模式读取 (snapshot.top_cls/top_conf, AI 任务每帧写入) ----

/// 最近一帧预测类别 (0 起); 无结果 -1
int k10ai_get_class()
{
  portENTER_CRITICAL(&s_snapMux);
  int cls = (s_snapshotValid && s_snapshot.top_cls >= 0) ? s_snapshot.top_cls : -1;
  portEXIT_CRITICAL(&s_snapMux);
  return cls;
}

const char *k10ai_get_class_name()
{
  return k10ai_get_label(k10ai_get_class());
}

float k10ai_get_top_conf()
{
  portENTER_CRITICAL(&s_snapMux);
  float c = (s_snapshotValid && s_snapshot.top_cls >= 0) ? s_snapshot.top_conf : 0.0f;
  portEXIT_CRITICAL(&s_snapMux);
  return c;
}

int k10ai_get_infer_ms()
{
  portENTER_CRITICAL(&s_snapMux);
  int ms = s_snapshotValid ? (int)s_snapshot.infer_ms : 0;
  portEXIT_CRITICAL(&s_snapMux);
  return ms;
}
