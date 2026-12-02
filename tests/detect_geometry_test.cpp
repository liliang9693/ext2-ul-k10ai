#include "../extension/public/libraries/K10AIUnifiedExt/src/k10ai_detect_geometry.h"
#include <assert.h>

int main(void)
{
  int fs[3];
  int off[3];
  int anchors = 0;

  assert(k10aiDetectGeometryFromInput(96, fs, off, &anchors));
  assert(fs[0] == 12 && fs[1] == 6 && fs[2] == 3);
  assert(off[0] == 0 && off[1] == 576 && off[2] == 720);
  assert(anchors == 756);

  assert(k10aiDetectGeometryFromInput(160, fs, off, &anchors));
  assert(fs[0] == 20 && fs[1] == 10 && fs[2] == 5);
  assert(off[0] == 0 && off[1] == 1600 && off[2] == 2000);
  assert(anchors == 2100);

  assert(k10aiDetectGeometryFromInput(224, fs, off, &anchors));
  assert(fs[0] == 28 && fs[1] == 14 && fs[2] == 7);
  assert(off[0] == 0 && off[1] == 3136 && off[2] == 3920);
  assert(anchors == 4116);

  assert(!k10aiDetectGeometryFromInput(0, fs, off, &anchors));
  assert(!k10aiDetectGeometryFromInput(100, fs, off, &anchors));

  int input = 0;
  assert(k10aiDetectGeometryFromAnchors(756, &input, fs, off));
  assert(input == 96);
  assert(k10aiDetectGeometryFromAnchors(2100, &input, fs, off));
  assert(input == 160);
  assert(k10aiDetectGeometryFromAnchors(4116, &input, fs, off));
  assert(input == 224);
  assert(!k10aiDetectGeometryFromAnchors(1, &input, fs, off));
  return 0;
}
