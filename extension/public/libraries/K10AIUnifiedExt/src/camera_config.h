#pragma once  // 防止头文件重复包含
#include "esp_camera.h" // camera_config_t 定义 (Mind+ 板包无 OV2640.h, 原先由其间接包含)

// ==================== 强制针对行空板 K10 的引脚定义 ====================
#define CAMERA_PIN_PWDN -1
#define CAMERA_PIN_RESET -1

#define CAMERA_PIN_XCLK 7
#define CAMERA_PIN_SIOD 47
#define CAMERA_PIN_SIOC 48

#define CAMERA_PIN_D7 6
#define CAMERA_PIN_D6 15
#define CAMERA_PIN_D5 16
#define CAMERA_PIN_D4 18
#define CAMERA_PIN_D3 9
#define CAMERA_PIN_D2 11
#define CAMERA_PIN_D1 10
#define CAMERA_PIN_D0 8

#define CAMERA_PIN_VSYNC 4
#define CAMERA_PIN_HREF 5
#define CAMERA_PIN_PCLK 17


camera_config_t esp32cam_ESPCam_config{

    .pin_pwdn = CAMERA_PIN_PWDN,
    .pin_reset = CAMERA_PIN_RESET,
    .pin_xclk = CAMERA_PIN_XCLK,
    .pin_sscb_sda = CAMERA_PIN_SIOD,
    .pin_sscb_scl = CAMERA_PIN_SIOC,
    .pin_d7 = CAMERA_PIN_D7,
    .pin_d6 = CAMERA_PIN_D6,
    .pin_d5 = CAMERA_PIN_D5,
    .pin_d4 = CAMERA_PIN_D4,
    .pin_d3 = CAMERA_PIN_D3,
    .pin_d2 = CAMERA_PIN_D2,
    .pin_d1 = CAMERA_PIN_D1,
    .pin_d0 = CAMERA_PIN_D0,
    .pin_vsync = CAMERA_PIN_VSYNC,
    .pin_href = CAMERA_PIN_HREF,
    .pin_pclk = CAMERA_PIN_PCLK,
    .xclk_freq_hz = 16000000,
    .ledc_timer = LEDC_TIMER_0,
    .ledc_channel = LEDC_CHANNEL_0,
    .pixel_format = PIXFORMAT_RGB565, // RGB565 直接输出, 无需颜色空间转换
    .frame_size = FRAMESIZE_240X240, // GC2145 只能稳定输出 240x240, VGA 会花屏
    .jpeg_quality = 12,
    .fb_count = 2,                    // 双帧缓冲提高捕获稳定性
    .fb_location = CAMERA_FB_IN_PSRAM,
    .grab_mode = CAMERA_GRAB_WHEN_EMPTY}; // 旧版 esp32-camera 的 GRAB_LATEST 有撕裂 bug(偶发局部花屏), WHEN_EMPTY 只写空闲缓冲