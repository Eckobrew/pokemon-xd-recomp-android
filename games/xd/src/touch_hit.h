#ifndef XD_TOUCH_HIT_H
#define XD_TOUCH_HIT_H

#include <cstdint>
#include <vector>

namespace xd::touch {

struct Rect {
  float x0 = 0.f;
  float y0 = 0.f;
  float x1 = 0.f;
  float y1 = 0.f;

  static Rect Normalized(float x, float y, float w, float h);
  float Width() const { return x1 - x0; }
  float Height() const { return y1 - y0; }
  float Area() const { return (x1 > x0 && y1 > y0) ? (x1 - x0) * (y1 - y0) : 0.f; }
  float CenterX() const { return (x0 + x1) * 0.5f; }
  float CenterY() const { return (y0 + y1) * 0.5f; }
  bool Valid() const { return x1 > x0 && y1 > y0; }
  bool Contains(float x, float y, float pad = 0.f) const;
  float DistSqToCenter(float x, float y) const;
  Rect Union(const Rect& other) const;
};

struct RawSpriteItem {
  int itemId = 0;
  int selectIndex = -1;
  bool visible = true;
  bool hasTexture = false;
  bool hasText = false;
  Rect box{};
  bool isLayoutPill = false; // Non-selectable button pill present in layout even when highlight sprite is hidden
  bool isLabelSlot = false;  // Non-selectable text or custom-callback label box (e.g. 0x39 move name slots)
};

struct HitTarget {
  int selectIndex = -1;
  int itemId = 0;
  Rect box{};
};

enum class DirectMode { Off = 0, Smart = 1, Single = 2, TwoTap = 3 };
enum class TargetKind { SimpleButton = 0, InfoRich = 1, KeyboardKey = 2, Dialogue = 3 };
enum class TapDecision { None = 0, FocusOnly = 1, FocusAndConfirm = 2 };

inline void ScreenToGame(float px, float py, float picX, float picY, float picScale, float* gx, float* gy) {
  const float s = picScale > 0.001f ? picScale : 1.f;
  *gx = (px - picX) / s;
  *gy = (py - picY) / s;
}

inline void GameToScreen(float gx, float gy, float picX, float picY, float picScale, float* px, float* py) {
  *px = picX + gx * picScale;
  *py = picY + gy * picScale;
}

std::vector<HitTarget> BuildSmartHitTargets(const std::vector<RawSpriteItem>& items);
Rect ComputeWindowBounds(const std::vector<RawSpriteItem>& items, const std::vector<HitTarget>& targets);
int HitTestTargets(const std::vector<HitTarget>& targets, float gx, float gy, float pad = 6.f);
TapDecision ResolveTap(DirectMode mode, TargetKind kind, bool alreadyFocused);

// Computes 8-way GameCube menu D-pad bitmask (1=U,2=D,4=L,8=R) from (dx,dy) in game coords.
uint16_t DirectionBits8Way(float dx, float dy);

struct GestureMoveOut {
  int scrollStepsY = 0; // +1 = drag up (scroll list down), -1 = drag down (scroll list up)
  int swipeDirX = 0;    // +1 = swipe left (next page/box), -1 = swipe right (prev page/box)
  bool dragStarted = false;
  bool dragMoved = false;
};

struct GestureUpOut {
  bool isTap = false;
  bool wasDragEnd = false;
  bool wasScrolled = false;
  float tapX = 0.f;
  float tapY = 0.f;
};

class GestureTracker {
public:
  static constexpr float kTapSlop = 22.f;
  static constexpr float kScrollStartPx = 15.f;
  static constexpr float kRowStepPx = 28.f;
  static constexpr float kPageSwipePx = 72.f;
  static constexpr float kDragMovePx = 14.f;
  static constexpr uint64_t kDragHoldMs = 180;
  static constexpr uint64_t kTapMaxMs = 1200;

  void Reset();
  bool Active() const { return active_; }
  int64_t FingerId() const { return id_; }
  bool Dragging() const { return dragging_; }
  bool Scrolled() const { return scrolled_; }
  float StartX() const { return startX_; }
  float StartY() const { return startY_; }
  float CurX() const { return curX_; }
  float CurY() const { return curY_; }

  bool OnDown(int64_t id, float gx, float gy, uint64_t nowMs, bool canDrag, bool allowScroll = true, bool allowSwipeX = true);
  GestureMoveOut OnMove(int64_t id, float gx, float gy, uint64_t nowMs);
  GestureMoveOut PollHold(uint64_t nowMs);
  GestureUpOut OnUp(int64_t id, float gx, float gy, uint64_t nowMs, bool cancel);

private:
  bool active_ = false;
  int64_t id_ = 0;
  float startX_ = 0.f, startY_ = 0.f;
  float curX_ = 0.f, curY_ = 0.f;
  float anchorY_ = 0.f;
  uint64_t startMs_ = 0;
  bool canDrag_ = false;
  bool allowScroll_ = true;
  bool allowSwipeX_ = true;
  bool dragging_ = false;
  bool scrolled_ = false;
  bool swipedX_ = false;
};

} // namespace xd::touch

#endif
