#include "touch_hit.h"

#include <algorithm>
#include <cmath>
#include <limits>

namespace xd::touch {

Rect Rect::Normalized(float x, float y, float w, float h) {
  Rect r;
  if (w >= 0.f) {
    r.x0 = x;
    r.x1 = x + w;
  } else {
    r.x0 = x + w;
    r.x1 = x;
  }
  if (h >= 0.f) {
    r.y0 = y;
    r.y1 = y + h;
  } else {
    r.y0 = y + h;
    r.y1 = y;
  }
  return r;
}

bool Rect::Contains(float x, float y, float pad) const {
  return x >= x0 - pad && x <= x1 + pad && y >= y0 - pad && y <= y1 + pad;
}

float Rect::DistSqToCenter(float x, float y) const {
  const float dx = x - CenterX();
  const float dy = y - CenterY();
  return dx * dx + dy * dy;
}

Rect Rect::Union(const Rect& other) const {
  if (!Valid()) return other;
  if (!other.Valid()) return *this;
  return Rect{std::min(x0, other.x0), std::min(y0, other.y0), std::max(x1, other.x1), std::max(y1, other.y1)};
}

std::vector<HitTarget> BuildSmartHitTargets(const std::vector<RawSpriteItem>& items) {
  std::vector<HitTarget> out;
  std::vector<const RawSpriteItem*> selectables;
  for (const auto& it : items) {
    if (it.selectIndex >= 0 && it.visible) {
      selectables.push_back(&it);
    }
  }
  if (selectables.empty()) return out;

  auto containsOtherSelectable = [&](const Rect& box, const RawSpriteItem* self, float pad) {
    for (const auto* other : selectables) {
      if (other == self) continue;
      if (box.Contains(other->box.CenterX(), other->box.CenterY(), pad)) return true;
    }
    return false;
  };

  out.reserve(selectables.size());
  std::vector<std::pair<float, float>> anchors;
  anchors.reserve(selectables.size());
  for (const auto* s : selectables) {
    Rect r = s->box;
    if (r.Width() < 4.f) r.x1 = r.x0 + 24.f;
    if (r.Height() < 4.f) r.y1 = r.y0 + 20.f;
    anchors.emplace_back(r.CenterX(), r.CenterY());

    const bool isSmallAnchor = (r.Width() <= 36.f || r.Height() <= 24.f);
    if (isSmallAnchor) {
      const float cx = r.CenterX();
      const float cy = r.CenterY();

      // 1. Expand to an enclosing button-sized non-selectable sibling sprite (e.g., Battle pills 185x28).
      for (const auto& sib : items) {
        if (sib.selectIndex >= 0 || !((sib.visible && sib.hasTexture) || sib.isLayoutPill)) continue;
        const float w = sib.box.Width();
        const float h = sib.box.Height();
        if (w < 40.f || w > 380.f || h < 18.f || h > 92.f) continue;
        if (!sib.box.Contains(cx, cy, 6.f)) continue;
        if (containsOtherSelectable(sib.box, s, 2.f)) continue;
        r = r.Union(sib.box);
      }

      // 2. Expand to an adjacent same-row text label sibling without encroaching on another selectable item.
      for (const auto& sib : items) {
        if (sib.selectIndex >= 0 || !((sib.visible && sib.hasText) || sib.isLabelSlot)) continue;
        const float w = sib.box.Width();
        const float h = sib.box.Height();
        if (w <= 0.f || w > 340.f || h <= 0.f || h > 56.f) continue;
        if (std::fabs(sib.box.CenterY() - s->box.CenterY()) > 16.f) continue;
        if (sib.box.x0 < s->box.x0 - 8.f || sib.box.x0 > r.x1 + 28.f) continue;
        const Rect candidate = r.Union(sib.box);
        if (containsOtherSelectable(candidate, s, 0.f)) continue;
        r = candidate;
      }
    }

    out.push_back(HitTarget{s->selectIndex, s->itemId, r});
  }

  // 3. De-overlap seams between expanded neighbor targets along their dominant separation axis.
  for (size_t i = 0; i < out.size(); i++) {
    for (size_t j = i + 1; j < out.size(); j++) {
      const float ox = std::min(out[i].box.x1, out[j].box.x1) - std::max(out[i].box.x0, out[j].box.x0);
      const float oy = std::min(out[i].box.y1, out[j].box.y1) - std::max(out[i].box.y0, out[j].box.y0);
      if (ox <= 0.f || oy <= 0.f) continue;
      const float adx = std::fabs(anchors[i].first - anchors[j].first);
      const float ady = std::fabs(anchors[i].second - anchors[j].second);
      if (adx > ady) {
        const float midX = 0.5f * (std::max(out[i].box.x0, out[j].box.x0) + std::min(out[i].box.x1, out[j].box.x1));
        if (anchors[i].first < anchors[j].first) {
          out[i].box.x1 = midX;
          out[j].box.x0 = midX;
        } else {
          out[j].box.x1 = midX;
          out[i].box.x0 = midX;
        }
      } else if (ady > 4.f) {
        const float midY = 0.5f * (std::max(out[i].box.y0, out[j].box.y0) + std::min(out[i].box.y1, out[j].box.y1));
        if (anchors[i].second < anchors[j].second) {
          out[i].box.y1 = midY;
          out[j].box.y0 = midY;
        } else {
          out[j].box.y1 = midY;
          out[i].box.y0 = midY;
        }
      }
    }
  }
  return out;
}

Rect ComputeWindowBounds(const std::vector<RawSpriteItem>& items, const std::vector<HitTarget>& targets) {
  Rect bounds{0.f, 0.f, 0.f, 0.f};
  bool any = false;
  auto add = [&](const Rect& r) {
    if (!r.Valid()) return;
    bounds = any ? bounds.Union(r) : r;
    any = true;
  };
  for (const auto& t : targets) add(t.box);
  for (const auto& it : items) {
    if (!it.visible) continue;
    if (it.box.Width() >= 600.f && it.box.Height() >= 440.f) continue;
    if (!it.hasTexture && !it.hasText && it.selectIndex < 0) continue;
    add(it.box);
  }
  return any ? bounds : Rect{0.f, 0.f, 0.f, 0.f};
}

int HitTestTargets(const std::vector<HitTarget>& targets, float gx, float gy, float pad) {
  int bestExact = -1;
  float bestArea = std::numeric_limits<float>::max();
  float bestExactDist = std::numeric_limits<float>::max();
  for (const auto& t : targets) {
    if (!t.box.Contains(gx, gy, 0.f)) continue;
    const float area = t.box.Area();
    const float dist = t.box.DistSqToCenter(gx, gy);
    if (area < bestArea - 0.5f || (std::fabs(area - bestArea) <= 0.5f && dist < bestExactDist)) {
      bestExact = t.selectIndex;
      bestArea = area;
      bestExactDist = dist;
    }
  }
  if (bestExact >= 0) return bestExact;

  if (pad <= 0.f) return -1;
  int bestPad = -1;
  float bestPadDist = std::numeric_limits<float>::max();
  for (const auto& t : targets) {
    if (!t.box.Contains(gx, gy, pad)) continue;
    const float dist = t.box.DistSqToCenter(gx, gy);
    if (dist < bestPadDist) {
      bestPad = t.selectIndex;
      bestPadDist = dist;
    }
  }
  return bestPad;
}

TapDecision ResolveTap(DirectMode mode, TargetKind kind, bool alreadyFocused) {
  if (mode == DirectMode::Off) return TapDecision::None;
  if (kind == TargetKind::Dialogue || kind == TargetKind::KeyboardKey) {
    return TapDecision::FocusAndConfirm;
  }
  if (mode == DirectMode::Single) return TapDecision::FocusAndConfirm;
  if (mode == DirectMode::TwoTap) {
    return alreadyFocused ? TapDecision::FocusAndConfirm : TapDecision::FocusOnly;
  }
  // Smart mode
  if (kind == TargetKind::SimpleButton) return TapDecision::FocusAndConfirm;
  return alreadyFocused ? TapDecision::FocusAndConfirm : TapDecision::FocusOnly;
}

uint16_t DirectionBits8Way(float dx, float dy) {
  if (dx * dx + dy * dy < 1.f) return 0;
  // Angle in radians: 0 = right, +pi/2 = down (screen coords).
  const float a = std::atan2(dy, dx);
  const float s = std::sin(a);
  const float c = std::cos(a);
  uint16_t bits = 0;
  // cos(67.5 deg) = 0.3827f gives clean 8-sector division.
  if (c > 0.3827f) bits |= 0x8;  // RIGHT
  if (c < -0.3827f) bits |= 0x4; // LEFT
  if (s > 0.3827f) bits |= 0x2;  // DOWN
  if (s < -0.3827f) bits |= 0x1; // UP
  return bits;
}

void GestureTracker::Reset() {
  active_ = false;
  dragging_ = false;
  scrolled_ = false;
  swipedX_ = false;
  canDrag_ = false;
}

bool GestureTracker::OnDown(int64_t id, float gx, float gy, uint64_t nowMs, bool canDrag, bool allowScroll, bool allowSwipeX) {
  if (active_) return false;
  active_ = true;
  id_ = id;
  startX_ = curX_ = gx;
  startY_ = curY_ = anchorY_ = gy;
  startMs_ = nowMs;
  canDrag_ = canDrag;
  allowScroll_ = allowScroll;
  allowSwipeX_ = allowSwipeX;
  dragging_ = false;
  scrolled_ = false;
  swipedX_ = false;
  return true;
}

GestureMoveOut GestureTracker::OnMove(int64_t id, float gx, float gy, uint64_t nowMs) {
  GestureMoveOut out{};
  if (!active_ || id != id_) return out;
  curX_ = gx;
  curY_ = gy;
  const float dx = curX_ - startX_;
  const float dy = curY_ - startY_;
  const float dist = std::sqrt(dx * dx + dy * dy);

  if (canDrag_) {
    if (!dragging_ && (dist >= kDragMovePx || (nowMs >= startMs_ && nowMs - startMs_ >= kDragHoldMs))) {
      dragging_ = true;
      out.dragStarted = true;
    } else if (dragging_) {
      out.dragMoved = true;
    }
    return out;
  }

  if (allowScroll_ && !swipedX_) {
    const float relY = curY_ - anchorY_;
    if (scrolled_ || (std::fabs(dy) >= kScrollStartPx && std::fabs(dy) >= std::fabs(dx) * 0.9f)) {
      while (relY - out.scrollStepsY * (-kRowStepPx) <= -kRowStepPx) {
        out.scrollStepsY += 1;
      }
      while (relY - out.scrollStepsY * (-kRowStepPx) >= kRowStepPx) {
        out.scrollStepsY -= 1;
      }
      if (out.scrollStepsY != 0) {
        anchorY_ += static_cast<float>(out.scrollStepsY) * (-kRowStepPx);
        scrolled_ = true;
      }
    }
  }

  if (allowSwipeX_ && !scrolled_ && !swipedX_) {
    if (std::fabs(dx) >= kPageSwipePx && std::fabs(dx) > std::fabs(dy) * 1.4f) {
      swipedX_ = true;
      out.swipeDirX = dx < 0.f ? 1 : -1;
    }
  }
  return out;
}

GestureMoveOut GestureTracker::PollHold(uint64_t nowMs) {
  GestureMoveOut out{};
  if (!active_ || !canDrag_ || dragging_) return out;
  if (nowMs >= startMs_ && nowMs - startMs_ >= kDragHoldMs) {
    dragging_ = true;
    out.dragStarted = true;
  }
  return out;
}

GestureUpOut GestureTracker::OnUp(int64_t id, float gx, float gy, uint64_t nowMs, bool cancel) {
  GestureUpOut out{};
  if (!active_ || id != id_) return out;
  curX_ = gx;
  curY_ = gy;
  const float dx = curX_ - startX_;
  const float dy = curY_ - startY_;
  const float dist = std::sqrt(dx * dx + dy * dy);
  const bool wasDrag = dragging_;
  const bool wasScroll = scrolled_ || swipedX_;
  const bool isTap = !cancel && !wasDrag && !wasScroll && dist < kTapSlop &&
                     (nowMs >= startMs_ && nowMs - startMs_ <= kTapMaxMs);
  out.isTap = isTap;
  out.wasDragEnd = wasDrag;
  out.wasScrolled = wasScroll;
  out.tapX = startX_;
  out.tapY = startY_;
  Reset();
  return out;
}

} // namespace xd::touch
