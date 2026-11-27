#pragma once
#include <FreeRTOS.h>
#include <queue.h>
#include <TFT_eSPI.h> // 板级库 (ILI9341); 在头文件声明使 arduino-cli 库探测链能发现它 (cpp-only include 探测不到)
#include "JpegImage.h"

// 模型相关常量已移至运行时配置 (K10AiModelConfig, 用户库 k10ai_u_model.h 提供);
// 此处仅保留屏幕布局固定值
#define SCREEN_MAX_DET 8     // 快照/绘制框上限 (与 K10AiModelConfig.max_det 上限一致)
#define SCREEN_IMG_SIZE 240  // 图像区边长 (摄像头帧 1:1 显示在屏幕上部, GC2145 固定 240)

/// 结果快照 (AI 任务 -> 屏幕任务 / Mind+ 积木); 检测/分类模式共用
struct ScreenDets
{
  // ---- 检测模式有效 ----
  int ndet;
  float x1[SCREEN_MAX_DET], y1[SCREEN_MAX_DET];
  float x2[SCREEN_MAX_DET], y2[SCREEN_MAX_DET];
  float conf[SCREEN_MAX_DET];
  int cls[SCREEN_MAX_DET]; // 类别 id (0..C-1, 对应 cfg->labels / k10ai_get_label 下标)

  // ---- 分类模式有效 (检测模式为 -1/-1) ----
  int top_cls;   // 预测类别 (0 起, 对应 cfg->labels 下标); -1=无
  float top_conf; // 预测置信度 (二分类=sigmoid 概率; 多分类=logit 域最大值)

  uint32_t infer_ms; // 推理耗时 (两种模式都有效)
};

/// 启动屏幕任务 (init_board + 背光 + TFT + 帧队列消费)
void startScreenTask(QueueHandle_t frameQueue);

/// AI 任务每帧推送检测结果 (深度 1 队列, 覆盖旧值)
void screenUpdateDetections(const ScreenDets *dets);
