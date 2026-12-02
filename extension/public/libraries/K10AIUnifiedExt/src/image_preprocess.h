#pragma once

#include <stddef.h>
#include <stdint.h>

struct K10AICrop
{
  int x;
  int y;
  int side;
};

// 模型配置中的 source_size 是训练预处理使用的正方形边长。先从相机帧中心
// 取该正方形，再直接从 RGB565 面积缩放到网络输入，避免额外分配整幅 RGB888。
static inline K10AICrop k10aiResizeRgb565CenterSquare(
    const uint8_t *src, int src_w, int src_h,
    uint8_t *dst, int dst_w, int dst_h, int requested_side)
{
  int side = requested_side;
  if (side > src_w)
    side = src_w;
  if (side > src_h)
    side = src_h;
  if (side < 1)
    side = 1;
  K10AICrop crop = {(src_w - side) / 2, (src_h - side) / 2, side};

  for (int dy = 0; dy < dst_h; ++dy)
  {
    int fy0 = dy * side;
    int fy1 = fy0 + side;
    int sy0 = fy0 / dst_h;
    int sy1 = (fy1 + dst_h - 1) / dst_h;
    if (sy1 > side)
      sy1 = side;
    for (int dx = 0; dx < dst_w; ++dx)
    {
      int fx0 = dx * side;
      int fx1 = fx0 + side;
      int sx0 = fx0 / dst_w;
      int sx1 = (fx1 + dst_w - 1) / dst_w;
      if (sx1 > side)
        sx1 = side;
      uint32_t b = 0, g = 0, r = 0, weight_sum = 0;
      for (int sy = sy0; sy < sy1; ++sy)
      {
        int y0 = fy0 > sy * dst_h ? fy0 : sy * dst_h;
        int y1 = fy1 < (sy + 1) * dst_h ? fy1 : (sy + 1) * dst_h;
        uint32_t wy = (uint32_t)(y1 - y0);
        for (int sx = sx0; sx < sx1; ++sx)
        {
          int x0 = fx0 > sx * dst_w ? fx0 : sx * dst_w;
          int x1 = fx1 < (sx + 1) * dst_w ? fx1 : (sx + 1) * dst_w;
          uint32_t weight = (uint32_t)(x1 - x0) * wy;
          const uint8_t *p =
              src + ((size_t)(crop.y + sy) * src_w + crop.x + sx) * 2;
          // K10 摄像头与 esp32-camera 的 RGB565 帧均为高字节在前。
          // 保持 fmt2rgb888 的 BGR 输出顺序，模型训练和原版推理都使用该顺序。
          uint8_t high = p[0];
          uint8_t low = p[1];
          b += (uint32_t)((low & 0x1F) << 3) * weight;
          g += (uint32_t)(((high & 0x07) << 5) | ((low & 0xE0) >> 3)) * weight;
          r += (uint32_t)(high & 0xF8) * weight;
          weight_sum += weight;
        }
      }
      uint8_t *out = dst + ((size_t)dy * dst_w + dx) * 3;
      out[0] = (uint8_t)((b + weight_sum / 2) / weight_sum);
      out[1] = (uint8_t)((g + weight_sum / 2) / weight_sum);
      out[2] = (uint8_t)((r + weight_sum / 2) / weight_sum);
    }
  }
  return crop;
}

enum
{
  K10AI_THUMB_SIDE = 8,
  K10AI_THUMB_BYTES = K10AI_THUMB_SIDE * K10AI_THUMB_SIDE * 3
};

static inline void k10aiThumbFromRgb888(const uint8_t *src, int w, int h, uint8_t *dst)
{
  if (w < 1)
    w = 1;
  if (h < 1)
    h = 1;
  for (int y = 0; y < K10AI_THUMB_SIDE; ++y)
  {
    int sy = (int)(((int64_t)y * h + h / 2) / K10AI_THUMB_SIDE);
    if (sy >= h)
      sy = h - 1;
    for (int x = 0; x < K10AI_THUMB_SIDE; ++x)
    {
      int sx = (int)(((int64_t)x * w + w / 2) / K10AI_THUMB_SIDE);
      if (sx >= w)
        sx = w - 1;
      const uint8_t *p = src + ((size_t)sy * w + sx) * 3;
      uint8_t *d = dst + ((size_t)y * K10AI_THUMB_SIDE + x) * 3;
      d[0] = p[0];
      d[1] = p[1];
      d[2] = p[2];
    }
  }
}

static inline void k10aiThumbFromRgb565(const uint8_t *src, int src_w, int src_h,
                                        K10AICrop crop, uint8_t *dst)
{
  if (src_w < 1)
    src_w = 1;
  if (crop.side < 1)
    crop.side = 1;
  (void)src_h;
  for (int y = 0; y < K10AI_THUMB_SIDE; ++y)
  {
    int sy = crop.y + (int)(((int64_t)y * crop.side + crop.side / 2) / K10AI_THUMB_SIDE);
    for (int x = 0; x < K10AI_THUMB_SIDE; ++x)
    {
      int sx = crop.x + (int)(((int64_t)x * crop.side + crop.side / 2) / K10AI_THUMB_SIDE);
      const uint8_t *p = src + ((size_t)sy * src_w + sx) * 2;
      uint8_t high = p[0];
      uint8_t low = p[1];
      uint8_t *d = dst + ((size_t)y * K10AI_THUMB_SIDE + x) * 3;
      d[0] = (uint8_t)((low & 0x1F) << 3);
      d[1] = (uint8_t)(((high & 0x07) << 5) | ((low & 0xE0) >> 3));
      d[2] = (uint8_t)(high & 0xF8);
    }
  }
}

// 平均每通道相差超过 24/255，视为推理帧和当前画面已经不是同一场景。
static inline bool k10aiThumbChanged(const uint8_t *a, const uint8_t *b)
{
  uint32_t sad = 0;
  for (int i = 0; i < K10AI_THUMB_BYTES; ++i)
  {
    int d = (int)a[i] - (int)b[i];
    if (d < 0)
      d = -d;
    sad += (uint32_t)d;
  }
  return sad > (uint32_t)K10AI_THUMB_BYTES * 24u;
}
