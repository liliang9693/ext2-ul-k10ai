// 不推摄像头画面。画面由 K10 SDK 显示，这里只在已有画布上擦掉旧结果再画新结果。
#include "screen_task.h"
#include "K10AIDetect.h"
#include <Arduino.h>
#include <stdio.h>
#include <unihiker_k10.h>

extern UNIHIKER_K10 k10;

void startScreenTask(QueueHandle_t)
{
}

void screenUpdateDetections(const ScreenDets *dets)
{
  if (k10.canvas == nullptr)
  {
    // 取帧任务已经报过一次。画布中途被关掉时这里直接跳过，避免空指针。
    return;
  }
  Canvas *canvas = k10.canvas;
  canvas->canvasClear();
  canvas->canvasSetLineWidth(2);
  if (!dets)
  {
    canvas->updateCanvas();
    return;
  }

  if (k10ai_is_detection())
  {
    for (int i = 0; i < dets->ndet && i < SCREEN_MAX_DET; i++)
    {
      int x = (int)dets->x1[i];
      int y = (int)dets->y1[i];
      int w = (int)(dets->x2[i] - dets->x1[i]);
      int h = (int)(dets->y2[i] - dets->y1[i]);
      if (w < 1)
        w = 1;
      if (h < 1)
        h = 1;
      canvas->canvasRectangle(x, y, w, h, 0xFF0000, 0, false);
      char text[64];
      snprintf(text, sizeof(text), "%s %.0f%%", k10ai_get_label(dets->cls[i]),
               dets->conf[i] * 100.0f);
      int ty = y >= 18 ? y - 18 : y;
      // autoClean 会擦掉一大块画面，所以关掉，清屏只靠上面的 canvasClear。
      // count 是一行大约多少字。设成 1 时 SDK 会把标签拆成一字一行。
      canvas->canvasText(text, x, ty, 0xFFFFFF, Canvas::eCNAndENFont16, 24, false);
    }
  }
  else if (dets->top_cls >= 0)
  {
    char text[64];
    snprintf(text, sizeof(text), "%s %.0f%%", k10ai_get_label(dets->top_cls),
             dets->top_conf * 100.0f);
    canvas->canvasText(text, 4, 4, 0xFFFFFF, Canvas::eCNAndENFont16, 24, false);
  }
  // canvasRectangle / canvasText 只改画布缓冲，不刷新。摄像头任务下一帧才会 lv_task_handler，
  // 这里补一次，否则框要等下一次摄像头刷新才出现。
  canvas->updateCanvas();
}
