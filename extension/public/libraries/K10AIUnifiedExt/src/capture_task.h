#pragma once
#include <FreeRTOS.h>
#include <queue.h>

/// 在加载模型之前调用。5MB arena 放进去之后，PSRAM 通常不再有连续的一帧空间。
bool captureReserveFrame();

/// 从 K10 SDK 的摄像头队列复制一帧给推理。不调用 esp_camera_init，画面仍由原显示任务消费。
bool captureTaskStart(QueueHandle_t aiQueue);

/// 推理任务已经读完固定帧缓冲，取帧任务可以写入下一帧。
void captureFrameDone();

struct K10AICrop;

/// 刚画到屏幕上的是这张推理图。取帧任务在等待期间对照实时画面，变了就擦框。
void captureWatchOverlay(const uint8_t *rgb888, int w, int h, struct K10AICrop crop);

/// 当前没有框需要看守。
void captureDropOverlay();

/// 实时画面相对这张推理图是否已经换成另一场景。
bool captureLiveDiffersFrom(const uint8_t *rgb888, int w, int h, struct K10AICrop crop);

/// 停止取帧任务。不释放摄像头，摄像头仍归打开画面的积木所有。
void captureTaskStop();
