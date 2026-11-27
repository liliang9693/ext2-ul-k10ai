#include "screen_task.h"
#include "K10AIDetect.h"  // k10ai_get_class_label (运行时模型标签)
#include "k10ai_cnfont.h" // 板载 GT30L24A3W 字库芯片 (中文标签渲染)
#include <Arduino.h>
#include <TFT_eSPI.h>  // 板级包自带 (ILI9341, 引脚已在 User_Setup.h 配好: MOSI=21 SCLK=12 CS=14 DC=13, 40MHz)
#include "initBoard.h" // 板级 SDK: XL9535 I2C 扩展芯片 (背光在扩展芯片 P0, 非 ESP32 原生 GPIO)
#include <string.h>
#include <stdio.h>
#include "esp_log.h"

#define LOCAL_TAG "SCREEN"

// 布局: 竖屏 240x320; 摄像头画面 1:1 显示在顶部; 状态栏占 y SCREEN_IMG_SIZE..319
#define STATUS_Y SCREEN_IMG_SIZE

static TFT_eSPI tft; // 官方 TFT_eSPI (与 unihiker_k10 库 initScreen 内部同一驱动)

static QueueHandle_t s_resultQueue = nullptr;

static void px12(int x, int y, uint16_t c) { tft.drawPixel(x, y, c); }

/// 绘制类别标签条 (黄底黑字): 类别名走字库芯片 12 号字 (支持中文),
/// 置信度尾巴用内置 ASCII 字体
static void drawLabelBar(int cls, const char *label, int pct, int x, int y)
{
  char tail[8];
  snprintf(tail, sizeof(tail), " %d%%", pct);
  const int kTailW = (int)strlen(tail) * 12; // textSize(2) 每字符 12px
  const int nameW = k10ai_cnfont::width12(label);
  const int barH = 16;
  int ty = y - (barH + 2) < 0 ? y + 2 : y - (barH + 2);
  tft.fillRect(x, ty, nameW + kTailW + 4, barH, TFT_YELLOW);
  tft.fillRect(x + nameW + kTailW + 4, ty, 2, barH, TFT_YELLOW); // 视觉稍加宽
  k10ai_cnfont::draw12(x + 2, ty + 2, label, TFT_BLACK, px12);
  tft.setTextSize(2);
  tft.setTextColor(TFT_BLACK, TFT_YELLOW);
  tft.setCursor(x + 2 + nameW, ty);
  tft.print(tail);
}

void screenUpdateDetections(const ScreenDets *dets)
{
  if (s_resultQueue != nullptr)
    xQueueOverwrite(s_resultQueue, dets); // 深度 1, 覆盖旧结果, 非阻塞
}

/// @brief 状态栏: 推理耗时 / FPS / (检测: 检出数+类别大字 | 分类: 置信度+预测类别大字)
///        标签来自运行时模型配置; 按模型模式自动切两种布局
static void drawStatus(const ScreenDets *dets, bool has)
{
  tft.fillRect(0, STATUS_Y, SCREEN_IMG_SIZE, 320 - STATUS_Y, TFT_BLACK);
  if (has)
  {
    char line[48];
    float fps = dets->infer_ms > 0 ? 1000.0f / (float)dets->infer_ms : 0.0f;
    tft.setTextSize(2);
    tft.setTextColor(TFT_CYAN, TFT_BLACK);
    tft.setCursor(8, STATUS_Y + 8);
    if (k10ai_is_detection())
    {
      snprintf(line, sizeof(line), "%lums %.1f/S N=%d",
               (unsigned long)dets->infer_ms, fps, dets->ndet);
      tft.print(line);
      // 大字类别名 (字库芯片 24 号, 支持中文): 取置信度最高检出的类别
      if (dets->ndet > 0)
      {
        int best = 0;
        for (int i = 1; i < dets->ndet; i++)
          if (dets->conf[i] > dets->conf[best])
            best = i;
        tft.setTextColor(TFT_GREEN, TFT_BLACK);
        k10ai_cnfont::draw24(8, STATUS_Y + 40,
                             k10ai_get_label(dets->cls[best]), TFT_GREEN, px12);
      }
      else
      {
        tft.setTextColor(TFT_RED, TFT_BLACK);
        k10ai_cnfont::draw24(8, STATUS_Y + 40, "NO DETECT", TFT_RED, px12);
      }
    }
    else
    {
      snprintf(line, sizeof(line), "%lums %.1f/S %d%%",
               (unsigned long)dets->infer_ms, fps,
               (int)(dets->top_conf * 100.0f + 0.5f));
      tft.print(line);
      // 大字预测类别 (字库芯片 24 号, 支持中文): 过阈值绿, 未过黄, 无结果红
      bool ok = dets->top_cls >= 0 && dets->top_conf >= k10ai_get_conf_threshold();
      uint16_t col = dets->top_cls < 0 ? TFT_RED : (ok ? TFT_GREEN : TFT_YELLOW);
      k10ai_cnfont::draw24(8, STATUS_Y + 40,
                           dets->top_cls >= 0 ? k10ai_get_label(dets->top_cls) : "NO CLASS",
                           col, px12);
      tft.setTextColor(col, TFT_BLACK);
    }
  }
  else
  {
    tft.setTextSize(2);
    tft.setTextColor(TFT_YELLOW, TFT_BLACK);
    tft.setCursor(8, STATUS_Y + 8);
    tft.print("AI LOADING");
  }
}

static void screenTask(void *pvParameters)
{
  QueueHandle_t frameQueue = (QueueHandle_t)pvParameters;
  JpegImage img;
  ESP_LOGI(LOCAL_TAG, "Screen task started");
  while (true)
  {
    if (xQueueReceive(frameQueue, &img, pdMS_TO_TICKS(500)) == pdTRUE)
    {
      if (img.format != IMG_RGB565 || img.data == nullptr ||
          img.length < SCREEN_IMG_SIZE * SCREEN_IMG_SIZE * 2)
      {
        free(img.data);
        continue;
      }

      // 1) 图像区整帧推屏 (RGB565, 1:1)
      // swap=false: esp32-camera 的 RGB565 帧缓冲本身是大端字节序 (与 K10 官方
      // LV_COLOR_16_SWAP=1 + pushColors(false) 的行为一致), TFT_eSPI 按内存字节序原样发送
      tft.startWrite();
      tft.setAddrWindow(0, 0, SCREEN_IMG_SIZE, SCREEN_IMG_SIZE);
      tft.pushColors((uint16_t *)img.data, SCREEN_IMG_SIZE * SCREEN_IMG_SIZE, false);
      tft.endWrite();

      // 2) 检测框 + score (坐标与画面同为源图像系)
      ScreenDets dets;
      bool has = (xQueuePeek(s_resultQueue, &dets, 0) == pdTRUE);
      if (has)
      {
        for (int i = 0; i < dets.ndet && i < SCREEN_MAX_DET; i++)
        {
          int x = (int)dets.x1[i], y = (int)dets.y1[i];
          int w = (int)(dets.x2[i] - dets.x1[i]), h = (int)(dets.y2[i] - dets.y1[i]);
          if (w <= 0 || h <= 0)
            continue;
          // 2 像素红框
          tft.drawRect(x, y, w, h, TFT_RED);
          tft.drawRect(x + 1, y + 1, w - 2, h - 2, TFT_RED);
          // 类别标签条 (黄底黑字, 支持中文): 放框上方, 顶部越界则放框内
          drawLabelBar(dets.cls[i], k10ai_get_label(dets.cls[i]),
                       (int)(dets.conf[i] * 100.0f + 0.5f), x, y);
        }
      }
      free(img.data);

      // 3) 状态栏
      drawStatus(&dets, has);
    }
    else
    {
      // 无新帧: 摄像头/AI 未就绪
      tft.fillRect(0, STATUS_Y, SCREEN_IMG_SIZE, 320 - STATUS_Y, TFT_BLACK);
      tft.setTextSize(2);
      tft.setTextColor(TFT_YELLOW, TFT_BLACK);
      tft.setCursor(8, STATUS_Y + 8);
      tft.print("LOADING");
    }
  }
}

void startScreenTask(QueueHandle_t frameQueue)
{
  // 板级初始化 + 点亮背光 (K10 背光由 XL9535 扩展芯片 P0 控制, 高电平点亮)
  init_board();
  digital_write(eLCD_BLK, 1);
  k10ai_cnfont::init(); // 字库芯片 (SPI1 44/41/42 + CS40) —— 中文标签渲染

  tft.begin();
  tft.setRotation(2); // 竖屏 240x320 旋转180° (与 Mind+ dir=2 一致); 烧录后若上下颠倒改成 0
  tft.fillScreen(TFT_BLACK);
  tft.setTextSize(2);
  tft.setTextColor(TFT_CYAN, TFT_BLACK);
  tft.setCursor(64, 150);
  tft.print("AI LOADING");

  s_resultQueue = xQueueCreate(1, sizeof(ScreenDets));
  xTaskCreatePinnedToCore(screenTask, "Screen Task", 6000, (void *)frameQueue, 1, NULL, 0);
  ESP_LOGI(LOCAL_TAG, "Screen task created");
}
