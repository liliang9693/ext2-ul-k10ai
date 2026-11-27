#pragma once
#include <stdint.h>

/// K10 板载 GT30L24A3W 字库芯片驱动 (自包含, 取自 unihiker_k10 库
/// DFRobot_GT30L24A3W.cpp / Apache-2.0): SPI1 (SCK=44 MISO=41 MOSI=42)
/// + FONTCS=40, 20MHz. 芯片内含 GB2312 点阵, 固件直接按 UTF-8 渲染中文标签.
namespace k10ai_cnfont
{
  void init();                     ///< init_board() 之后调用一次 (创建互斥锁 + SPI)
  /// 12x12 点阵渲染, 返回总步进宽 px; putPixel 为屏幕画点回调 (背景需调用方先铺底色)
  int draw12(int x, int y, const char *utf8, uint16_t fg,
             void (*putPixel)(int x, int y, uint16_t color));
  /// 24x24 点阵 (状态栏大字)
  int draw24(int x, int y, const char *utf8, uint16_t fg,
             void (*putPixel)(int x, int y, uint16_t color));
  int width12(const char *utf8);   ///< 仅测宽 (与 draw12 相同步进规则)
  int width24(const char *utf8);
}
