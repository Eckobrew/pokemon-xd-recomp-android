#pragma once

#include <algorithm>
#include <cmath>

namespace xd::movie {
struct Rect { int x, y, w, h; };
// GX keeps a logical 640x480 centre even when the output is widescreen.
// Fit the complete decoded frame, with equal scale on both axes.
inline Rect Fit(int sourceW, int sourceH, int viewW, int viewH) {
  if (sourceW <= 0 || sourceH <= 0 || viewW <= 0 || viewH <= 0) return {0, 0, 0, 0};
  const double scale = std::min(double(viewW) / sourceW, double(viewH) / sourceH);
  const int w = std::max(1, std::min(viewW, int(std::floor(sourceW * scale + 1e-6))));
  const int h = std::max(1, std::min(viewH, int(std::floor(sourceH * scale + 1e-6))));
  return {(640 - viewW) / 2 + (viewW - w) / 2, (viewH - h) / 2, w, h};
}
}
