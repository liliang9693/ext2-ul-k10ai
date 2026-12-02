// 摄像头已经由其他积木通过 K10 SDK 打开。这里只偷看队列里的当前帧并复制像素，
// 不取出、不归还，显示任务仍按原样消费，避免两个地方同时初始化 GC2145。
#include "capture_task.h"
#include "JpegImage.h"
#include "image_preprocess.h"
#include "screen_task.h"
#include "K10AIDetect.h"
#include "esp_camera.h"
#include <Arduino.h>
#include <string.h>
#include <unihiker_k10.h>

extern QueueHandle_t xQueueCamer;
extern UNIHIKER_K10 k10;

namespace
{
  TaskHandle_t s_capTaskHandle = nullptr;
  TaskHandle_t s_overlayTaskHandle = nullptr;
  volatile bool s_capStop = false;
  QueueHandle_t s_aiQueue = nullptr;
  uint8_t *s_frame = nullptr;
  size_t s_frameCap = 0;
  volatile bool s_frameBusy = false;
  bool s_warnedQueue = false;
  bool s_warnedCanvas = false;
  uint32_t s_lastPeekLog = 0;
  uint8_t s_overlayThumb[K10AI_THUMB_BYTES];
  volatile bool s_hasOverlay = false;
  K10AICrop s_overlayCrop = {0, 0, 240};

  bool sampleLiveThumb(uint8_t *thumb, K10AICrop crop)
  {
    camera_fb_t *fb = nullptr;
    if (xQueueCamer == nullptr)
      return false;
    if (xQueuePeek(xQueueCamer, &fb, 0) != pdTRUE || fb == nullptr ||
        fb->buf == nullptr || fb->width <= 0 || fb->height <= 0)
      return false;
    k10aiThumbFromRgb565(fb->buf, fb->width, fb->height, crop, thumb);
    return true;
  }

  void captureEraseOverlayIfLiveChanged()
  {
    if (!s_hasOverlay)
      return;
    uint8_t live[K10AI_THUMB_BYTES];
    if (!sampleLiveThumb(live, s_overlayCrop))
      return;
    if (!k10aiThumbChanged(s_overlayThumb, live))
      return;
    s_hasOverlay = false;
    Serial.printf("[K10AI] 实时画面已变，擦掉过期框\n");
    ScreenDets empty;
    memset(&empty, 0, sizeof(empty));
    empty.top_cls = -1;
    k10ai_publish_detections(&empty);
    screenUpdateDetections(nullptr);
  }

  void overlayWatchTask(void *)
  {
    while (!s_capStop)
    {
      captureEraseOverlayIfLiveChanged();
      vTaskDelay(pdMS_TO_TICKS(80));
    }
    s_overlayTaskHandle = nullptr;
    vTaskDelete(nullptr);
  }

  void captureTask(void *)
  {
    while (!s_capStop)
    {
      // 队列或画布还没建好时不做推理，结果保持为空。每种原因只报一次，恢复后重新允许再报。
      if (xQueueCamer == nullptr)
      {
        if (!s_warnedQueue)
        {
          Serial.printf("[K10AI] 摄像头队列还不存在，请先运行打开摄像头的积木\n");
          s_warnedQueue = true;
        }
        vTaskDelay(pdMS_TO_TICKS(200));
        continue;
      }
      s_warnedQueue = false;

      if (k10.canvas == nullptr)
      {
        if (!s_warnedCanvas)
        {
          Serial.printf("[K10AI] 画布还不存在，请先运行打开摄像头的积木\n");
          s_warnedCanvas = true;
        }
        vTaskDelay(pdMS_TO_TICKS(200));
        continue;
      }
      s_warnedCanvas = false;

      camera_fb_t *fb = nullptr;
      if (xQueuePeek(xQueueCamer, &fb, pdMS_TO_TICKS(200)) != pdTRUE ||
          fb == nullptr || fb->buf == nullptr || fb->len == 0)
      {
        uint32_t now = millis();
        if (now - s_lastPeekLog > 1000)
        {
          Serial.printf("[K10AI] 取帧失败: peek 超时或缓冲为空\n");
          s_lastPeekLog = now;
        }
        continue;
      }

      int fw = fb->width;
      int fh = fb->height;
      if (fw <= 0 || fh <= 0)
      {
        Serial.printf("[K10AI] 取帧失败: 帧尺寸 %dx%d\n", fw, fh);
        vTaskDelay(pdMS_TO_TICKS(200));
        continue;
      }
      size_t n = (size_t)fw * (size_t)fh * 2;
      if (n == 0 || n > fb->len)
      {
        Serial.printf("[K10AI] 取帧失败: 缓冲 %u 字节，帧是 %dx%d\n",
                      (unsigned)fb->len, fw, fh);
        vTaskDelay(pdMS_TO_TICKS(200));
        continue;
      }
      if (!s_frame || n > s_frameCap)
      {
        Serial.printf("[K10AI] 复制失败: 帧缓冲 %u 字节，帧是 %dx%d\n",
                      (unsigned)s_frameCap, fw, fh);
        vTaskDelay(pdMS_TO_TICKS(200));
        continue;
      }
      captureEraseOverlayIfLiveChanged();
      if (s_frameBusy)
      {
        vTaskDelay(pdMS_TO_TICKS(10));
        continue;
      }
      memcpy(s_frame, fb->buf, n);
      s_frameBusy = true;

      JpegImage image;
      image.data = s_frame;
      image.length = n;
      image.format = IMG_RGB565;
      image.width = fw;
      image.height = fh;
      image.owned = 0;
      if (xQueueSend(s_aiQueue, &image, 0) != pdTRUE)
        s_frameBusy = false;
    }
    s_capTaskHandle = nullptr;
    vTaskDelete(nullptr);
  }
}

bool captureReserveFrame()
{
  const size_t n = 320 * 240 * 2;
  if (s_frame)
    return true;
  s_frame = (uint8_t *)ps_malloc(n);
  if (!s_frame)
  {
    Serial.printf("[K10AI] 帧缓冲分配失败 %u 字节\n", (unsigned)n);
    return false;
  }
  s_frameCap = n;
  Serial.printf("[K10AI] 帧缓冲 %u 字节已预留\n", (unsigned)n);
  Serial.flush();
  return true;
}

void captureFrameDone()
{
  s_frameBusy = false;
}

void captureWatchOverlay(const uint8_t *rgb888, int w, int h, K10AICrop crop)
{
  if (!rgb888 || w < 1 || h < 1)
  {
    s_hasOverlay = false;
    return;
  }
  k10aiThumbFromRgb888(rgb888, w, h, s_overlayThumb);
  s_overlayCrop = crop;
  s_hasOverlay = true;
}

void captureDropOverlay()
{
  s_hasOverlay = false;
}

bool captureLiveDiffersFrom(const uint8_t *rgb888, int w, int h, K10AICrop crop)
{
  if (!rgb888 || w < 1 || h < 1)
    return false;
  uint8_t inferred[K10AI_THUMB_BYTES];
  uint8_t live[K10AI_THUMB_BYTES];
  k10aiThumbFromRgb888(rgb888, w, h, inferred);
  if (!sampleLiveThumb(live, crop))
    return false;
  return k10aiThumbChanged(inferred, live);
}

bool captureTaskStart(QueueHandle_t aiQueue)
{
  if (s_capTaskHandle)
    return true;
  s_aiQueue = aiQueue;
  s_capStop = false;
  BaseType_t ok = xTaskCreatePinnedToCore(captureTask, "k10ai_cap", 4096, nullptr, 2,
                                          &s_capTaskHandle, 0);
  if (ok != pdPASS)
  {
    Serial.printf("[K10AI] 取帧任务创建失败\n");
    s_capTaskHandle = nullptr;
    return false;
  }
  // 推理占着 CPU0，目标离开后必须在 CPU1 上对照实时画面擦框。
  if (!s_overlayTaskHandle)
  {
    ok = xTaskCreatePinnedToCore(overlayWatchTask, "k10ai_ovl", 4096, nullptr, 1,
                                 &s_overlayTaskHandle, 1);
    if (ok != pdPASS)
    {
      Serial.printf("[K10AI] 擦框任务创建失败，过期框要等本轮推理结束\n");
      s_overlayTaskHandle = nullptr;
    }
  }
  return true;
}

void captureTaskStop()
{
  if (!s_capTaskHandle && !s_overlayTaskHandle)
    return;
  s_capStop = true;
  for (int i = 0; i < 50 && (s_capTaskHandle || s_overlayTaskHandle); i++)
    vTaskDelay(pdMS_TO_TICKS(10));
}
