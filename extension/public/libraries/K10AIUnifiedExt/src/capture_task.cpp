// capture_task.cpp —— 摄像头采集任务
// 移植自 multissd_pipeline/arduino_template/capture_task.cpp, 差异:
//   任务可启停 (原版开机常驻); 启动时才 esp_camera_init, 停止时 esp_camera_deinit
#include "capture_task.h"
#include "camera_config.h"
#include "JpegImage.h"
#include "esp_camera.h"
#include "esp_log.h" // Mind+ 板包的 esp_camera.h 不间接包含 esp_log.h (Arduino IDE 板包会)
#include <Arduino.h> // delay()
#define LOCAL_TAG "CAMERA_TASK"

namespace
{
  TaskHandle_t s_capTaskHandle = nullptr;
  volatile bool s_capStop = false;
}

typedef struct
{
  QueueHandle_t aiQueue;
  QueueHandle_t screenQueue;
} CameraTaskParams_t;

static void setupCamera()
{
  ESP_LOGI("CAMERA", "Starting Camera");
  // 帧缓冲优先放内部 SRAM: DVP DMA 写内部 RAM 不与 AI 推理的 PSRAM 访问争带宽,
  // 消除推理期间偶发的横向条带错位 (PSRAM 仲裁导致 DMA 丢字节)
  camera_config_t cfg = esp32cam_ESPCam_config;
  cfg.fb_location = CAMERA_FB_IN_DRAM;
  cfg.fb_count = 1; // 240x240x2=115KB, 内部 RAM 单缓冲即可 (消费侧 ~10fps, 不会反压)
  esp_err_t err = esp_camera_init(&cfg);
  if (ESP_OK != err)
  {
    // 内部 RAM 不足时回退 PSRAM 双缓冲 (老行为)
    ESP_LOGW("CAMERA", "DRAM fb failed (%s), fallback to PSRAM", esp_err_to_name(err));
    cfg.fb_location = CAMERA_FB_IN_PSRAM;
    cfg.fb_count = 2;
    err = esp_camera_init(&cfg);
  }
  if (ESP_OK != err)
  {
    ESP_LOGE("CAMERA", "Failed to start camera, error: %s", esp_err_to_name(err));
    return;
  }

  // GC2145 摄像头配置:修正偏色 + 翻转(K10 物理安装方向需要)
  sensor_t *s = esp_camera_sensor_get();
  if (s)
  {
    ESP_LOGI("CAMERA", "Sensor PID: 0x%04x", s->id.PID);
    s->set_whitebal(s, 1);       // 自动白平衡
    s->set_gain_ctrl(s, 1);      // 自动增益
    s->set_exposure_ctrl(s, 1);  // 自动曝光
    s->set_vflip(s, 1);          // 垂直翻转(K10 物理安装需要)
    s->set_hmirror(s, 0);        // 不水平镜像
    s->set_brightness(s, 0);     // 默认亮度
    s->set_saturation(s, 0);     // 默认饱和度
  }

  // 丢弃上电初期帧: 白平衡/自动曝光未收敛前是脏数据 (表现为屏幕一刹那花屏)
  for (int i = 0; i < 8; i++)
  {
    camera_fb_t *fb = esp_camera_fb_get();
    if (fb)
      esp_camera_fb_return(fb);
    delay(30);
  }

  ESP_LOGI("CAMERA", "Started Camera");
}

/// @brief 复制一帧 RGB565 到目标队列 (队列满则丢弃, 不阻塞)
static bool sendRgb565(QueueHandle_t q, camera_fb_t *fb)
{
  if (uxQueueSpacesAvailable(q) == 0)
    return false;
  JpegImage image;
  image.data = (uint8_t *)malloc(fb->len);
  if (!image.data)
    return false;
  memcpy(image.data, fb->buf, fb->len);
  image.length = fb->len;
  image.format = IMG_RGB565;
  if (xQueueSend(q, &image, 0) != pdPASS)
  {
    free(image.data);
    return false;
  }
  return true;
}

void cameraTask(void *pvParameters)
{
  CameraTaskParams_t *params = (CameraTaskParams_t *)pvParameters;
  QueueHandle_t aiQueue = params->aiQueue;
  QueueHandle_t screenQueue = params->screenQueue;
  free(params);
  TickType_t lastWake = xTaskGetTickCount();

  while (!s_capStop)
  {
    // AI 忙 (队列满) 时仍可为屏幕供帧, 保持预览流畅
    if (uxQueueSpacesAvailable(aiQueue) > 0 ||
        uxQueueSpacesAvailable(screenQueue) > 0)
    {
      camera_fb_t *fb = esp_camera_fb_get();
      if (!fb)
      {
        ESP_LOGE(LOCAL_TAG, "Camera capture failed");
        continue;
      }
      sendRgb565(aiQueue, fb);
      sendRgb565(screenQueue, fb);
      esp_camera_fb_return(fb);
    }
    else
    {
      delay(5);
    }
    // 限频 ~10fps: 每帧 2 次 115KB memcpy + 推屏读取都会争抢 PSRAM 带宽,
    // 而 core 1 的推理对 PSRAM 带宽敏感 (不限频时实测 3218ms -> 4100ms)
    vTaskDelayUntil(&lastWake, pdMS_TO_TICKS(100));
  }
  ESP_LOGI(LOCAL_TAG, "Camera Task exiting");
  s_capTaskHandle = nullptr;
  vTaskDelete(nullptr);
}

/// @brief 启动摄像头任务 (RGB565 直出, 无 JPEG 编码, 无浏览器流)
bool captureTaskStart(QueueHandle_t aiQueue, QueueHandle_t screenQueue)
{
  if (s_capTaskHandle != nullptr)
    return true;
  setupCamera();
  // 摄像头初始化失败时不创建任务 (esp_camera_deinit 保证可重试)
  sensor_t *s = esp_camera_sensor_get();
  if (s == nullptr)
  {
    esp_camera_deinit();
    return false;
  }
  CameraTaskParams_t *params = (CameraTaskParams_t *)malloc(sizeof(CameraTaskParams_t));
  params->aiQueue = aiQueue;
  params->screenQueue = screenQueue;
  s_capStop = false;
  // 必须绑 core 0: 不绑核的任务可能被调度到 core 1, 直接抢占推理 CPU
  BaseType_t ok = xTaskCreatePinnedToCore(
      cameraTask,    // Task function
      "Camera Task", // Name of the task (for debugging purposes)
      8000,          // Stack size (bytes)
      params,        // Parameter to pass to the task
      2,             // 优先级高于屏幕任务, 保证供帧
      &s_capTaskHandle, // Task handle
      0              // 与屏幕任务同在 core 0, core 1 留给推理
  );
  if (ok != pdPASS)
  {
    s_capTaskHandle = nullptr;
    free(params);
    esp_camera_deinit();
    return false;
  }
  return true;
}

/// @brief 停止摄像头任务并释放摄像头
void captureTaskStop()
{
  if (s_capTaskHandle == nullptr)
    return;
  s_capStop = true;
  vTaskDelay(pdMS_TO_TICKS(250)); // 等任务退出 (周期 100ms)
  if (s_capTaskHandle != nullptr) // 兜底强删
  {
    vTaskDelete(s_capTaskHandle);
    s_capTaskHandle = nullptr;
  }
  esp_camera_deinit();
  ESP_LOGI(LOCAL_TAG, "Camera deinit");
}
