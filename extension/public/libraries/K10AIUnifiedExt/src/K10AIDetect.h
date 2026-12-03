#pragma once
// =====================================================================
// K10AIDetect —— 行空板 K10 (ESP32-S3) 端侧 AI 统一引擎 (外部模型版)
//   同一套引擎按模型配置自动分二种模式:
//     检测模型 (model_config.h 带 kAnchors):  SSD anchor 解码 + NMS
//     分类模型 (model_config.h 带 MODEL_IS_BINARY): 二分类 sigmoid / 多分类 argmax
//   - 模型配置常量来自 model_config.h (模型 zip 经 Mind+ BLOCK_ASSET
//     解到临时库编译); 模型字节 model.tflite 由 Mind+ 上传时写入 flash,
//     固件运行时加载: 优先 mmap "model" 分区, 回退 SPIFFS /model.tflite
//     (模型 zip 内嵌 model_data.h 时优先用内嵌字节, 不依赖 flash 烧写)
//   - 推理跑在独立 FreeRTOS 任务 (core 1), 积木只读线程安全快照
//   - 单模型单模式: 一次固件只会运行检测或分类之一 (K10 model 分区只放一个 tflite)
//
// 典型顺序: k10ai_init() (自动加载 flash 模型) -> k10ai_start()
//           -> 检测: k10ai_get_count()/k10ai_get_*()
//              分类: k10ai_get_class()/k10ai_get_class_name()/k10ai_get_top_conf()
//           -> k10ai_stop()
// =====================================================================
#include <Arduino.h>
#include "k10ai_log.h"
#include <ESP_TF.h> // 触发 Arduino 库发现, 将 ESP_TF 的 src 加入头文件搜索路径 (必须保留)
// 画布和摄像头队列的类型在 unihiker_k10 里。只在 .cpp 里包含时，
// 积木工程若没有别的 K10 积木，Arduino 不会把该库加进头文件路径。
#include <unihiker_k10.h>
#include "screen_task.h" // ScreenDets: 检测结果快照结构

/// 模型配置契约: 用户库 k10ai_u_model.h 生成同结构常量 k10ai_model_cfg
/// (训练侧 multissd_pipeline 与固件之间唯一的运行时模型信息契约)
/// 注意: 用户库 k10ai_u_model.h 自带同一结构体定义 (共用 guard 宏,
///       两个头谁先 include 谁定义, 消除库间 include 顺序依赖)
#ifndef K10AI_MODEL_CONFIG_DEFINED
#define K10AI_MODEL_CONFIG_DEFINED
struct K10AiModelConfig
{
    const char *name;             ///< 模型名 (日志用)
    const char *const *labels;    ///< 类别标签数组, 下标 = 类别 id (0..C-1)
    int num_classes;              ///< 正类数 C (不含背景)
    int input_size;               ///< 网络输入边长 (96/160/224)
    int source_size;              ///< 摄像头帧边长 (K10 = 240)
    int arena_bytes;              ///< TFLite tensor arena 字节数
    unsigned tflite_size;         ///< 模型字节数 (启动校验)
    unsigned sha256_32;           ///< 模型 sha256 前 4 字节 (启动校验)
    int feature_sizes[3];         ///< 3 尺度特征图边长 (步长 8/16/32)
    int scale_offsets[3];         ///< 各尺度 anchor 起始索引
    int anchors;                  ///< anchor 总数
    const float (*anchor_wh)[4][2]; ///< 每尺度 4 anchor 的 (w,h) 归一化
    float variance_center;    ///< cx/cy 编码方差 (0.1)
    float variance_size;      ///< w/h 编码方差 (0.2)
    float conf_threshold;     ///< 默认置信度门限
    float nms_iou_threshold;  ///< NMS IoU 门限
    int max_det;              ///< 输出框上限 (<=8)
    int is_binary;            ///< 分类模型: 1=单 logit sigmoid 二分类; 0=C 路 argmax
                              ///< (检测模型填 0, 忽略; kAnchors>0 即检测模式)
};
#endif // K10AI_MODEL_CONFIG_DEFINED

/// 初始化: 日志级别 + 帧队列。不打开摄像头、不创建屏幕，这两步由其他积木完成。
bool k10ai_init();

/// 加载模型 (k10ai_model_cfg, k10ai_u_model.h 提供):
/// 校验尺寸/SHA -> TFLite 解释器 + arena 分配 + 自检
/// from_mmap: 模型来自 flash "model" 分区 mmap (长度=分区大小≠文件长度),
///            置 true 跳过尺寸/SHA 校验 (TFL3 魔数已确认是 tflite)
/// asset_name: 旧积木传入的模型包文件名, 为空跳过; 非空时校验其中的 sha 指纹
///             与配置是否一致, 不一致仅串口警告
bool k10ai_load_model_from(const unsigned char *data, unsigned int len,
                           const K10AiModelConfig *cfg,
                           const char *asset_name = nullptr,
                           bool from_mmap = false);

/// 运行时从 flash 加载模型 (k10ai_model.cpp 实现):
/// 优先 mmap "model" 分区 (TFL3 魔数), 回退 SPIFFS /model.tflite 读入 PSRAM;
/// k10ai_init() 自动调用
bool k10ai_load_default_model();

/// 启动取帧和推理。摄像头必须已经由其他积木打开。
bool k10ai_start();

/// 停止取帧和推理，不关闭摄像头。
void k10ai_stop();

/// 切换到检测或分类。模型与积木不一致时只警告一次，不启动推理。
bool k10ai_use_detection();
bool k10ai_use_classification();

/// 有超过阈值的检测框 / 分类结果时为真。
bool k10ai_detected();
bool k10ai_classified();

/// 分类结果个数。和检测一样只保留超过阈值的项，序号从 1 开始。
int k10ai_get_class_count();
const char *k10ai_cls_name(int index1);
float k10ai_cls_conf(int index1);

/// 第 index1 个目标的名称、屏幕像素和 0–100 的置信度。序号无效时名称是空串，数值是 0。
const char *k10ai_det_name(int index1);
float k10ai_det_x(int index1);
float k10ai_det_y(int index1);
float k10ai_det_w(int index1);
float k10ai_det_h(int index1);
float k10ai_det_conf(int index1);

/// 是否正在推理
bool k10ai_running();

/// 模型是否已装配成功 (解释器就绪)
bool k10ai_model_ready();

/// 打印模型与 flash 存储诊断信息到串口 (可随时/反复调用):
/// 配置常量、装配状态、"model" 分区地址/前16字节、SPIFFS 文件列表
void k10ai_print_model_info();

/// 已加载模型的默认类别标签 (labels[0], 屏幕状态栏显示用); 未加载时返回 "AI"
const char *k10ai_get_class_label();

/// 第 index 个类别 (0 起) 的标签; 越界或未加载返回 "AI"
const char *k10ai_get_label(int index);

/// 运行时置信度阈值 (0.01~0.99, 覆盖模型配置默认值)
void k10ai_set_conf_threshold(float threshold);

/// 当前置信度阈值 (内部使用: 屏幕状态栏按阈值决定绿/黄)
float k10ai_get_conf_threshold();

/// 最近一帧检出目标数量 (仅检测模式)
int k10ai_get_count();

/// 当前模型是否检测模式 (model_config.h 带 kAnchors); 否则为分类模式
bool k10ai_is_detection();

/// 最近一帧预测类别索引 (0 起, 对应 k10ai_get_label 下标); 无结果 -1 (仅分类模式)
int k10ai_get_class();

/// 最近一帧预测类别名称 (标签来自模型配置); 无结果 "AI" (仅分类模式)
const char *k10ai_get_class_name();

/// 最近一帧预测置信度 0..1 (二分类=sigmoid 概率; 多分类=logit 域最大值, 仅显示参考);
/// 无结果 0 (仅分类模式)
float k10ai_get_top_conf();

/// 最近一帧推理耗时 (ms); 无结果 0
int k10ai_get_infer_ms();

/// 第 index1 个目标 (1 起) 的检测框, 坐标为 240x240 源图像素系; 索引无效返回 0
float k10ai_get_x1(int index1);   // 框左上角 X
float k10ai_get_y1(int index1);   // 框左上角 Y
float k10ai_get_w(int index1);    // 框宽度
float k10ai_get_h(int index1);    // 框高度
float k10ai_get_conf(int index1); // 置信度 0..1

/// 第 index1 个目标 (1 起) 的模型类别 ID (0 起，不是跟踪 ID); 目标无效返回 -1
int k10ai_get_detect_class_id(int index1);

/// 内部接口: AI 任务每帧回传检测结果快照 (勿在用户代码调用)
void k10ai_publish_detections(const ScreenDets *dets);
