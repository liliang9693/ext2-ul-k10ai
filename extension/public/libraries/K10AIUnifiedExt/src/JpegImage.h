#pragma once
#include <stdio.h>
#include <time.h>

// 图像数据格式
typedef enum {
    IMG_JPEG = 0,     // JPEG 压缩数据
    IMG_RGB565 = 1,   // RGB565 原始数据 (每像素2字节)
} ImageFormat;

typedef struct
{
    uint8_t *data;       // Pointer to the data
    size_t length;       // Length in bytes of the data
    ImageFormat format;  // 数据格式 (默认 JPEG)
} JpegImage;
