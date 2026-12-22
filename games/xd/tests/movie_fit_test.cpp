#include "movie_fit.h"
#ifdef NDEBUG
#undef NDEBUG
#endif
#include <cassert>
#include <cmath>
#include <cstdio>
#include <utility>

int main() {
  for (auto view : {std::pair{640, 480}, {854, 480}, {1120, 480}, {360, 640}}) {
    for (auto source : {std::pair{640, 480}, {1280, 720}, {1920, 1080}, {720, 576}, {320, 240}}) {
      const auto r = xd::movie::Fit(source.first, source.second, view.first, view.second);
      const int left = (640 - view.first) / 2;
      assert(r.x >= left && r.x + r.w <= left + view.first);
      assert(r.y >= 0 && r.y + r.h <= view.second);
      assert(r.w == view.first || r.h == view.second);
      assert(std::abs(double(r.w) / source.first - double(r.h) / source.second) <= 1.0 / std::min(source.first, source.second));
    }
  }
  assert(xd::movie::Fit(0, 480, 640, 480).w == 0);
  const auto wide = xd::movie::Fit(1280, 720, 854, 480);
  assert(wide.w == 853 && wide.h == 480);
  const auto original = xd::movie::Fit(640, 480, 854, 480);
  assert(original.x == 0 && original.y == 0 && original.w == 640 && original.h == 480);
  std::puts("movie fitting: all passed");
}
