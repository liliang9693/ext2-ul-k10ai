#include "../extension/public/libraries/K10AIUnifiedExt/src/image_preprocess.h"
#include <assert.h>
#include <stdint.h>
#include <vector>

int main()
{
  std::vector<uint8_t> src(240 * 320 * 2);
  for (size_t i = 0; i < src.size(); i += 2)
  {
    src[i] = 0xF8;
    src[i + 1] = 0x00; // K10 摄像头 RGB565: 高字节在前的纯红
  }
  std::vector<uint8_t> dst(224 * 224 * 3);
  K10AICrop crop = k10aiResizeRgb565CenterSquare(
      src.data(), 240, 320, dst.data(), 224, 224, 240);

  assert(crop.x == 0);
  assert(crop.y == 40);
  assert(crop.side == 240);
  for (size_t i = 0; i < dst.size(); i += 3)
  {
    // 与 esp32-camera fmt2rgb888 一致：输出顺序是 B、G、R。
    assert(dst[i] == 0);
    assert(dst[i + 1] == 0);
    assert(dst[i + 2] == 248);
  }

  uint8_t thumb_a[K10AI_THUMB_BYTES];
  uint8_t thumb_b[K10AI_THUMB_BYTES];
  k10aiThumbFromRgb888(dst.data(), 224, 224, thumb_a);
  k10aiThumbFromRgb565(src.data(), 240, 320, crop, thumb_b);
  assert(k10aiThumbChanged(thumb_a, thumb_b) == false);

  for (size_t i = 0; i < src.size(); i += 2)
  {
    src[i] = 0x00;
    src[i + 1] = 0x1F; // 纯蓝
  }
  k10aiThumbFromRgb565(src.data(), 240, 320, crop, thumb_b);
  assert(k10aiThumbChanged(thumb_a, thumb_b) == true);
  return 0;
}
