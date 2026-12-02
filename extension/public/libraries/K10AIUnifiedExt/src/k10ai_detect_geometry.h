#pragma once

// SSD 三尺度步长 8/16/32。输入边长必须能被 32 整除（训练导出的 96/160/224 都满足）。
static inline int k10aiDetectGeometryFromInput(int input_size, int feature_sizes[3],
                                               int scale_offsets[3], int *anchors)
{
  if (!feature_sizes || !scale_offsets || !anchors)
    return 0;
  if (input_size < 32 || (input_size % 32) != 0)
    return 0;
  const int strides[3] = {8, 16, 32};
  int total = 0;
  for (int s = 0; s < 3; ++s)
  {
    int size = input_size / strides[s];
    if (size < 1)
      return 0;
    feature_sizes[s] = size;
    scale_offsets[s] = total;
    total += size * size * 4;
  }
  *anchors = total;
  return 1;
}

static inline int k10aiDetectGeometryFromAnchors(int anchors, int *input_size,
                                                 int feature_sizes[3],
                                                 int scale_offsets[3])
{
  if (!input_size || anchors < 4)
    return 0;
  static const int kKnown[] = {96, 160, 224};
  for (unsigned i = 0; i < sizeof(kKnown) / sizeof(kKnown[0]); ++i)
  {
    int fs[3];
    int off[3];
    int got = 0;
    if (!k10aiDetectGeometryFromInput(kKnown[i], fs, off, &got))
      continue;
    if (got != anchors)
      continue;
    *input_size = kKnown[i];
    if (feature_sizes)
    {
      feature_sizes[0] = fs[0];
      feature_sizes[1] = fs[1];
      feature_sizes[2] = fs[2];
    }
    if (scale_offsets)
    {
      scale_offsets[0] = off[0];
      scale_offsets[1] = off[1];
      scale_offsets[2] = off[2];
    }
    return 1;
  }
  return 0;
}
