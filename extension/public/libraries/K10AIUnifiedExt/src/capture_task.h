#pragma once
#include <FreeRTOS.h>
#include <queue.h>

/// 启动摄像头任务: RGB565 帧分发到 AI 队列与屏幕队列; 重复调用只启动一次
bool captureTaskStart(QueueHandle_t aiQueue, QueueHandle_t screenQueue);

/// 停止摄像头任务并释放摄像头 (esp_camera_deinit); 之后可再次 captureTaskStart
void captureTaskStop();
