// K10 板载 GT30L24A3W 字库芯片驱动 —— 取自 unihiker_k10 库 DFRobot_GT30L24A3W.cpp
// (Apache-2.0), 自包含改造: 不依赖 unihiker_k10/LVGL, 互斥锁由本模块创建.
//
// 点阵布局 (与官方 LVGL 字体回调一致):
//   12 号: 12x12, 每行 2 字节, 12 位有效, MSB 优先 —— 中文 gt_12_GetData
//          (芯片压缩 18B -> Uncompress 展开 24B); ASCII ASCII_12_A 16宽x12行 24B 同布局
//   24 号: 24x24, 每行 3 字节, MSB 优先 —— 中文 GBK_24_GetData 72B;
//          ASCII ASCII_24_B 24宽x24行 72B 同布局 (字模含整宽空白边)
#include "k10ai_cnfont.h"
#include <Arduino.h>
#include <SPI.h>
#include <freertos/FreeRTOS.h>
#include <freertos/semphr.h>
#include <string.h>

#define K10AI_FONT_CS 40
#define K10AI_ASCII_12_A 4  // 12x12, 24B
#define K10AI_ASCII_24_B 10 // 12x24, 72B

static SemaphoreHandle_t s_fontMutex = nullptr;

// ---------------------------------------------------------------- SPI 读写
// (照搬官方实现: 0x03 读命令 + 24bit 地址 + 连续读)
unsigned long K10AI_r_dat_bat(unsigned long address, unsigned long DataLen,
                              unsigned char *pBuff)
{
  xSemaphoreTake(s_fontMutex, portMAX_DELAY);
  digitalWrite(K10AI_FONT_CS, 1);
  SPI1.transfer(0x03);
  SPI1.transfer((uint8_t)(address >> 16));
  SPI1.transfer((uint8_t)(address >> 8));
  SPI1.transfer((uint8_t)address);
  for (unsigned long i = 0; i < DataLen; i++)
    pBuff[i] = SPI1.transfer(0xFF);
  digitalWrite(K10AI_FONT_CS, 0);
  xSemaphoreGive(s_fontMutex);
  return pBuff[0];
}

static void K10AI_uncompress(unsigned char *result, unsigned char *a2)
{
  for (uint8_t i = 0; i <= 5u; ++i)
  {
    *(uint8_t *)(result + 4 * i) = a2[3 * i];
    *(uint8_t *)(result + 4 * i + 1) = a2[3 * i + 1] & 0xF0;
    *(uint8_t *)(result + 4 * i + 2) = a2[3 * i + 2];
    *(uint8_t *)(result + 4 * i + 3) = 16 * a2[3 * i + 1];
  }
}

// ---------------------------------------------------------------- 字形取数
static void K10AI_gt_12_GetData(unsigned char MSB, unsigned char LSB,
                                unsigned char *DZ_Data)
{
  unsigned char pBuff[20];
  unsigned int address = 0;
  const unsigned int offset = 2109216;
  if (MSB != 169 || LSB <= 0xA3u)
  {
    if (MSB <= 0xA0u || MSB > 0xA3u || LSB <= 0xA0u)
    {
      if (MSB > 0xAFu && MSB <= 0xF7u && LSB > 0xA0u)
        address = 18 * (94 * MSB + LSB) + offset - 294246;
    }
    else
    {
      address = 18 * (94 * MSB + LSB) + offset - 275310;
    }
  }
  else
  {
    address = 18 * LSB + offset + 2124;
  }
  K10AI_r_dat_bat(address, 0x12u, pBuff);
  K10AI_uncompress(DZ_Data, pBuff);
}

static unsigned long K10AI_GBK_24_GetData(unsigned char c1, unsigned char c2,
                                          unsigned char *DZ_Data)
{
  unsigned char temp = c2;
  int address = 0;
  if (c1 <= 0xA0u || c1 > 0xA3u || c2 <= 0xA0u)
  {
    if (c1 != 166 || c2 <= 0xA0u)
    {
      if (c1 == 169 && c2 > 0xA0u)
        address = 94 * c1 + c2 - 15671;
    }
    else
    {
      address = 94 * c1 + c2 - 15483;
    }
  }
  else
  {
    address = 94 * c1 + c2 - 15295;
  }
  if (c1 <= 0xAFu || c1 > 0xF7u || c2 <= 0xA0u)
  {
    if (c1 > 0xA0u || c1 <= 0x80u || c2 <= 0x3Fu)
    {
      if (c1 > 0xA9u && c2 <= 0xA0u)
      {
        if ((c2 & 0x80u) != 0)
          temp = c2 - 1;
        address = 96 * c1 + temp - 3081;
      }
    }
    else
    {
      if ((c2 & 0x80u) != 0)
        temp = c2 - 1;
      address = 190 * c1 + temp - 17351;
    }
  }
  else
  {
    address = 94 * c1 + c2 - 16250;
  }
  return K10AI_r_dat_bat(72 * address, 0x48u, DZ_Data);
}

// Unicode -> GBK 码表地址换算 (照搬官方 U2G)
static unsigned long K10AI_U2G(unsigned int unicode)
{
  unsigned char pBuff[2];
  const unsigned int offset = 2517590;
  unsigned int address = 0;
  if (unicode > 0x451 || unicode <= 0x9F)
  {
    if (unicode > 0x2642 || unicode <= 0x200F)
    {
      if (unicode > 0x33D5 || unicode < 0x3000)
      {
        if (unicode > 0x9FA5 || unicode < 0x4E00)
        {
          if (unicode > 0xFE6B || unicode <= 0xFE2F)
          {
            if (unicode > 0xFF5E || unicode <= 0xFF00)
            {
              if (unicode > 0xFFE5 || unicode <= 0xFFDF)
              {
                if (unicode > 0xFA29 || unicode <= 0xF92B)
                {
                  if (unicode > 0xE864 || unicode <= 0xE815)
                  {
                    if (unicode > 0x2ECA || unicode <= 0x2E80)
                    {
                      if (unicode > 0x49B7 || unicode <= 0x4946)
                      {
                        if (unicode > 0x4DAE || unicode <= 0x4C76)
                        {
                          if (unicode > 0x3CE0 || unicode <= 0x3446)
                          {
                            if (unicode <= 0x478D && unicode > 0x4054)
                            {
                              address = 2 * (unicode + 2147467178) + 55380;
                            }
                          }
                          else
                          {
                            address = 2 * (unicode + 2147470265) + 50976;
                          }
                        }
                        else
                        {
                          address = 2 * (unicode + 2147464073) + 50352;
                        }
                      }
                      else
                      {
                        address = 2 * (unicode + 2147464889) + 50126;
                      }
                    }
                    else
                    {
                      address = 2 * (unicode + 2147471743) + 49978;
                    }
                  }
                  else
                  {
                    address = 2 * (unicode + 2147424234) + 49820;
                  }
                }
                else
                {
                  address = 2 * (unicode + 2147419860) + 49312;
                }
              }
              else
              {
                address = 2 * (unicode + 2147418144) + 49142;
              }
            }
            else
            {
              address = 2 * (unicode + 2147418367) + 48954;
            }
          }
          else
          {
            address = 2 * (unicode + 2147418576) + 48834;
          }
        }
        else
        {
          address = 2 * (unicode + 2147463680) + 7030;
        }
      }
      else
      {
        address = 2 * (unicode + 2147471360) + 5066;
      }
    }
    else
    {
      address = 2 * (unicode + 2147475440) + 1892;
    }
  }
  else
  {
    address = 2 * (unicode + 2147483488);
  }
  address += offset;
  K10AI_r_dat_bat(address, 2u, pBuff);
  return ((unsigned long)pBuff[0] << 8) + pBuff[1];
}

// ASCII_12_A / ASCII_24_B: 与官方 ASCII_GetData 的 case 4u / 0xAu 相同
static void K10AI_ascii_get(unsigned char asc, unsigned char kind,
                            unsigned char *DZ_Data)
{
  if (asc <= 0x1Fu || asc > 0x7Eu)
    return;
  if (kind == K10AI_ASCII_12_A)
    K10AI_r_dat_bat(26 * asc + 2090144 + 2, 0x18u, DZ_Data);
  else // K10AI_ASCII_24_B
    K10AI_r_dat_bat(74 * asc + 1559864 + 2, 0x48u, DZ_Data);
}

static unsigned char K10AI_ascii_interval(unsigned char asc, unsigned char kind)
{
  unsigned char data[2] = {0, 0};
  if (asc <= 0x1Fu || asc > 0x7Eu)
    return 6;
  if (kind == K10AI_ASCII_12_A)
    K10AI_r_dat_bat(26 * asc + 2090144, 2u, data);
  else
    K10AI_r_dat_bat(74 * asc + 1559864, 2u, data);
  return data[1] ? data[1] : 6;
}

// ---------------------------------------------------------------- UTF-8 遍历
/// 返回码点, 0 = 结束; pp 前进
static uint32_t utf8Next(const char **pp)
{
  const char *p = *pp;
  if (*p == '\0')
    return 0;
  unsigned char c = (unsigned char)*p;
  if (c < 0x80)
  {
    *pp = p + 1;
    return c;
  }
  if ((c & 0xE0) == 0xC0 && (p[1] & 0xC0) == 0x80)
  {
    *pp = p + 2;
    return ((c & 0x1F) << 6) | (p[1] & 0x3F);
  }
  if ((c & 0xF0) == 0xE0 && (p[1] & 0xC0) == 0x80 && (p[2] & 0xC0) == 0x80)
  {
    *pp = p + 3;
    return ((c & 0x0F) << 12) | ((p[1] & 0x3F) << 6) | (p[2] & 0x3F);
  }
  *pp = p + 1; // 非法字节跳过
  return 0xFFFD;
}

namespace k10ai_cnfont
{
  void init()
  {
    if (s_fontMutex == nullptr)
      s_fontMutex = xSemaphoreCreateMutex();
    pinMode(K10AI_FONT_CS, OUTPUT);
    digitalWrite(K10AI_FONT_CS, 0);
    SPI1.begin(44, 41, 42, -1);
    SPI1.setFrequency(20000000);
  }

  /// 内部: 渲染 12x12 (rows=12) 或 24x24 (rows=24, 每行 3 字节) 单字符, 返回步进
  static int drawGlyph(int x, int y, uint32_t cp, bool big, uint16_t fg,
                       void (*putPixel)(int, int, uint16_t))
  {
    unsigned char g[72];
    memset(g, 0, sizeof(g));
    int rows, gw, adv;
    if (cp < 128)
    {
      K10AI_ascii_get(cp, big ? K10AI_ASCII_24_B : K10AI_ASCII_12_A, g);
      // 官方 LVGL 字形框: ASCII_24_B 24宽x24行(72B), ASCII_12_A 16宽x12行(24B);
      // 字模按整宽点阵存储, 只画 12 列会截掉右侧像素 -> ASCII 显示不全 (已修)
      rows = big ? 24 : 12;
      gw = big ? 24 : 16;
      adv = K10AI_ascii_interval(cp, big ? K10AI_ASCII_24_B : K10AI_ASCII_12_A);
    }
    else
    {
      unsigned long gbk = K10AI_U2G(cp);
      if (big)
      {
        K10AI_GBK_24_GetData((gbk >> 8) & 0xFF, gbk & 0xFF, g);
        rows = 24;
        gw = 24;
        adv = 24;
      }
      else
      {
        K10AI_gt_12_GetData((gbk >> 8) & 0xFF, gbk & 0xFF, g);
        rows = 12;
        gw = 12;
        adv = 12;
      }
    }
    const int bpr = big ? 3 : 2; // 每行字节数
    for (int r = 0; r < rows; r++)
    {
      const unsigned char *row = g + r * bpr;
      for (int c = 0; c < gw; c++)
        if (row[c >> 3] & (0x80 >> (c & 7)))
          putPixel(x + c, y + r, fg);
    }
    return adv;
  }

  static int drawTextImpl(int x, int y, const char *utf8, bool big, uint16_t fg,
                          void (*putPixel)(int, int, uint16_t))
  {
    const char *p = utf8;
    int cx = x;
    while (true)
    {
      uint32_t cp = utf8Next(&p);
      if (cp == 0)
        break;
      cx += drawGlyph(cx, y, cp, big, fg, putPixel);
    }
    return cx - x;
  }

  static int widthImpl(const char *utf8, bool big)
  {
    const char *p = utf8;
    int w = 0;
    while (true)
    {
      uint32_t cp = utf8Next(&p);
      if (cp == 0)
        break;
      if (cp < 128)
        w += K10AI_ascii_interval(cp, big ? K10AI_ASCII_24_B : K10AI_ASCII_12_A);
      else
        w += big ? 24 : 12;
    }
    return w;
  }

  int draw12(int x, int y, const char *utf8, uint16_t fg,
             void (*putPixel)(int, int, uint16_t))
  {
    return drawTextImpl(x, y, utf8, false, fg, putPixel);
  }
  int draw24(int x, int y, const char *utf8, uint16_t fg,
             void (*putPixel)(int, int, uint16_t))
  {
    return drawTextImpl(x, y, utf8, true, fg, putPixel);
  }
  int width12(const char *utf8) { return widthImpl(utf8, false); }
  int width24(const char *utf8) { return widthImpl(utf8, true); }
}
