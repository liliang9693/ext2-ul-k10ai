#pragma once
#include <FreeRTOS.h>
#include <queue.h>

#define SCREEN_MAX_DET 8

/// 一帧结果。检测时 ndet 是框数，坐标是屏幕像素；分类时 ndet 是超过阈值的类别数，按置信度从高到低。
struct ScreenDets
{
  int ndet;
  float x1[SCREEN_MAX_DET], y1[SCREEN_MAX_DET];
  float x2[SCREEN_MAX_DET], y2[SCREEN_MAX_DET];
  float conf[SCREEN_MAX_DET];
  int cls[SCREEN_MAX_DET];
  int top_cls;
  float top_conf;
  uint32_t infer_ms;
};

/// 保留空实现：屏幕和摄像头由别的积木创建，这个库不再点亮 TFT。
void startScreenTask(QueueHandle_t frameQueue);

/// 清掉上一帧的框和文字，再把本帧结果画到已经存在的 k10.canvas 上。
void screenUpdateDetections(const ScreenDets *dets);
