#include "touch_hit.h"

#ifdef NDEBUG
#undef NDEBUG
#endif
#include <cassert>
#include <cstdio>
#include <vector>

using namespace xd::touch;

static void TestRectAndTransforms() {
  const Rect negW = Rect::Normalized(300.f, 100.f, -30.f, 32.f);
  assert(negW.x0 == 270.f && negW.x1 == 300.f && negW.y0 == 100.f && negW.y1 == 132.f);
  assert(negW.Contains(285.f, 116.f));
  assert(!negW.Contains(310.f, 116.f));

  const Rect negBoth = Rect::Normalized(500.f, 400.f, -200.f, -100.f);
  assert(negBoth.x0 == 300.f && negBoth.x1 == 500.f && negBoth.y0 == 300.f && negBoth.y1 == 400.f);

  float gx = 0.f, gy = 0.f, px = 0.f, py = 0.f;
  // 1920x1080 with 4:3 pillarbox: picScale = 1080/480 = 2.25, picX = (1920 - 1440)/2 = 240
  ScreenToGame(960.f, 540.f, 240.f, 0.f, 2.25f, &gx, &gy);
  assert(gx > 319.9f && gx < 320.1f && gy > 239.9f && gy < 240.1f);
  GameToScreen(gx, gy, 240.f, 0.f, 2.25f, &px, &py);
  assert(px > 959.9f && px < 960.1f && py > 539.9f && py < 540.1f);

  // Widescreen edge-shifted UI in left sidebar gives negative game X
  ScreenToGame(60.f, 225.f, 240.f, 0.f, 2.25f, &gx, &gy);
  assert(gx < 0.f && gy > 99.f && gy < 101.f);
}

static void TestBattleMoveSmartHitboxes() {
  // Exact geometry from menuItemBT.c for battle moves (0x39):
  // 4 pill backgrounds (185x28), 4 selectable 16x16 cursor dots, 4 text labels (152x18).
  std::vector<RawSpriteItem> items;
  const struct { float px, py, ax, ay, tx, ty; int id; } rows[4] = {
      {38.f, 373.f, 44.f, 379.f, 63.f, 378.f, 0},
      {214.f, 373.f, 221.f, 379.f, 240.f, 378.f, 1},
      {38.f, 401.f, 44.f, 407.f, 63.f, 406.f, 2},
      {214.f, 401.f, 221.f, 407.f, 240.f, 406.f, 3},
  };
  for (const auto& r : rows) {
    items.push_back({100 + r.id, -1, true, true, false, Rect::Normalized(r.px, r.py, 185.f, 28.f)});
    items.push_back({200 + r.id, r.id, true, false, false, Rect::Normalized(r.ax, r.ay, 16.f, 16.f)});
    items.push_back({300 + r.id, -1, true, false, true, Rect::Normalized(r.tx, r.ty, 152.f, 18.f)});
  }
  const auto targets = BuildSmartHitTargets(items);
  assert(targets.size() == 4);

  // Tapping on the far right of each move pill must still hit that move!
  assert(HitTestTargets(targets, 190.f, 386.f) == 0);
  assert(HitTestTargets(targets, 370.f, 386.f) == 1);
  assert(HitTestTargets(targets, 190.f, 415.f) == 2);
  assert(HitTestTargets(targets, 370.f, 415.f) == 3);
  // Outside returns -1
  assert(HitTestTargets(targets, 500.f, 200.f) == -1);
}

static void TestBattleMoveHiddenPillsAndSeams() {
  // Exact geometry from menuItemBT.c for 0x39 where only move 0's pill (0x10F) is visible,
  // unselected pills (0x111, 0x113, 0x115) have winSpriteSetDisp(0), and label slots (0x117..0x11A)
  // print text via callback (hasText = false, isLabelSlot = true).
  std::vector<RawSpriteItem> items;
  items.push_back({0x0FA, -1, true, true, false, Rect::Normalized(48.f, 377.f, 342.f, 48.f)});
  items.back().isLayoutPill = true;

  const struct { float px, py, ax, ay, tx, ty; int id; bool vis; } rows[4] = {
      {38.f, 373.f, 44.f, 379.f, 63.f, 378.f, 0, true},
      {214.f, 373.f, 221.f, 379.f, 240.f, 378.f, 1, false},
      {38.f, 401.f, 44.f, 407.f, 63.f, 406.f, 2, false},
      {214.f, 401.f, 221.f, 407.f, 240.f, 406.f, 3, false},
  };
  for (const auto& r : rows) {
    RawSpriteItem pill{0x10F + r.id * 2, -1, r.vis, true, false, Rect::Normalized(r.px, r.py, 185.f, 28.f)};
    pill.isLayoutPill = true;
    items.push_back(pill);

    RawSpriteItem dot{0x110 + r.id * 2, r.id, true, false, false, Rect::Normalized(r.ax, r.ay, 16.f, 16.f)};
    items.push_back(dot);

    RawSpriteItem lbl{0x117 + r.id, -1, true, false, false, Rect::Normalized(r.tx, r.ty, 152.f, 18.f)};
    lbl.isLabelSlot = true;
    items.push_back(lbl);
  }

  const auto targets = BuildSmartHitTargets(items);
  assert(targets.size() == 4);

  // Verify no two targets overlap after seam de-overlapping.
  for (size_t i = 0; i < targets.size(); i++) {
    for (size_t j = i + 1; j < targets.size(); j++) {
      const float ox = std::min(targets[i].box.x1, targets[j].box.x1) - std::max(targets[i].box.x0, targets[j].box.x0);
      const float oy = std::min(targets[i].box.y1, targets[j].box.y1) - std::max(targets[i].box.y0, targets[j].box.y0);
      assert(ox <= 0.f || oy <= 0.f);
    }
  }

  // Exact regression points:
  assert(HitTestTargets(targets, 305.f, 387.f) == 1); // right half / text center of Move 1
  assert(HitTestTargets(targets, 222.f, 387.f) == 1); // left edge of Move 1
  assert(HitTestTargets(targets, 130.f, 405.f) == 2); // upper text of Move 2
  assert(HitTestTargets(targets, 315.f, 415.f) == 3); // right half of Move 3
}

static void TestZeroSizedTextAndOverlapTieBreak() {
  std::vector<RawSpriteItem> items;
  items.push_back({1, 0, true, false, true, Rect::Normalized(90.f, 50.f, 0.f, 0.f)});
  items.push_back({2, 1, true, false, true, Rect::Normalized(90.f, 80.f, 0.f, 0.f)});
  const auto targets = BuildSmartHitTargets(items);
  assert(targets.size() == 2);
  assert(HitTestTargets(targets, 98.f, 58.f) == 0);
  assert(HitTestTargets(targets, 98.f, 88.f) == 1);

  // Padded tie-breaking favors nearest center
  const std::vector<HitTarget> close = {
      {0, 1, Rect::Normalized(100.f, 100.f, 40.f, 20.f)},
      {1, 2, Rect::Normalized(100.f, 128.f, 40.f, 20.f)},
  };
  assert(HitTestTargets(close, 120.f, 122.f, 8.f) == 0);
  assert(HitTestTargets(close, 120.f, 126.f, 8.f) == 1);
}

static void TestTapPolicyMatrix() {
  assert(ResolveTap(DirectMode::Off, TargetKind::SimpleButton, true) == TapDecision::None);
  assert(ResolveTap(DirectMode::Off, TargetKind::Dialogue, false) == TapDecision::None);

  // Dialogue & Keyboard always confirm immediately in every non-Off mode.
  for (DirectMode m : {DirectMode::Smart, DirectMode::Single, DirectMode::TwoTap}) {
    assert(ResolveTap(m, TargetKind::Dialogue, false) == TapDecision::FocusAndConfirm);
    assert(ResolveTap(m, TargetKind::KeyboardKey, false) == TapDecision::FocusAndConfirm);
  }

  // Smart mode: 1-tap simple, 2-tap info-rich
  assert(ResolveTap(DirectMode::Smart, TargetKind::SimpleButton, false) == TapDecision::FocusAndConfirm);
  assert(ResolveTap(DirectMode::Smart, TargetKind::InfoRich, false) == TapDecision::FocusOnly);
  assert(ResolveTap(DirectMode::Smart, TargetKind::InfoRich, true) == TapDecision::FocusAndConfirm);

  // Single mode: always confirm
  assert(ResolveTap(DirectMode::Single, TargetKind::InfoRich, false) == TapDecision::FocusAndConfirm);

  // Two-tap mode: focus first even for simple buttons
  assert(ResolveTap(DirectMode::TwoTap, TargetKind::SimpleButton, false) == TapDecision::FocusOnly);
  assert(ResolveTap(DirectMode::TwoTap, TargetKind::SimpleButton, true) == TapDecision::FocusAndConfirm);
}

static void TestGestureTracker() {
  GestureTracker g;

  // Quick tap
  assert(g.OnDown(1, 200.f, 200.f, 1000, false, true, true));
  const auto upTap = g.OnUp(1, 204.f, 198.f, 1120, false);
  assert(upTap.isTap && !upTap.wasDragEnd && !upTap.wasScrolled);

  // Vertical swipe emits scroll steps and suppresses tap
  assert(g.OnDown(2, 200.f, 300.f, 2000, false, true, true));
  const auto mv1 = g.OnMove(2, 200.f, 240.f, 2060);
  assert(mv1.scrollStepsY >= 2);
  const auto upScroll = g.OnUp(2, 200.f, 240.f, 2120, false);
  assert(!upScroll.isTap && upScroll.wasScrolled);

  // Horizontal swipe emits page flip and suppresses tap
  assert(g.OnDown(3, 400.f, 200.f, 3000, false, true, true));
  const auto mvX = g.OnMove(3, 300.f, 205.f, 3080);
  assert(mvX.swipeDirX == 1);
  const auto upX = g.OnUp(3, 300.f, 205.f, 3120, false);
  assert(!upX.isTap && upX.wasScrolled);

  // Hold-to-drag on PC Box slot
  assert(g.OnDown(4, 300.f, 180.f, 4000, true, false, false));
  assert(!g.PollHold(4100).dragStarted);
  assert(g.PollHold(4200).dragStarted);
  assert(g.Dragging());
  const auto mvDrag = g.OnMove(4, 360.f, 240.f, 4250);
  assert(mvDrag.dragMoved);
  const auto upDrag = g.OnUp(4, 360.f, 240.f, 4300, false);
  assert(upDrag.wasDragEnd && !upDrag.isTap);

  // Canceled finger never fires tap
  assert(g.OnDown(5, 200.f, 200.f, 5000, false, true, true));
  const auto upCancel = g.OnUp(5, 200.f, 200.f, 5050, true);
  assert(!upCancel.isTap && !upCancel.wasDragEnd);

  // High-DPI phone thumb roll (18px < 22px) and reading pause (750ms < 1200ms) still register as tap
  assert(g.OnDown(6, 200.f, 200.f, 6000, false, false, false));
  const auto upRoll = g.OnUp(6, 218.f, 200.f, 6750, false);
  assert(upRoll.isTap);

  // Scrollable list drag of 32px still scrolls promptly and suppresses tap
  assert(g.OnDown(7, 200.f, 300.f, 7000, false, true, false));
  const auto mvScroll = g.OnMove(7, 200.f, 268.f, 7080);
  assert(mvScroll.scrollStepsY != 0);
  const auto upScroll2 = g.OnUp(7, 200.f, 268.f, 7120, false);
  assert(!upScroll2.isTap && upScroll2.wasScrolled);
}

static void TestDirections8Way() {
  assert(DirectionBits8Way(0.f, -50.f) == 0x1);   // Up
  assert(DirectionBits8Way(0.f, 50.f) == 0x2);    // Down
  assert(DirectionBits8Way(-50.f, 0.f) == 0x4);   // Left
  assert(DirectionBits8Way(50.f, 0.f) == 0x8);    // Right
  assert(DirectionBits8Way(40.f, -40.f) == 0x9);  // Up-Right
  assert(DirectionBits8Way(-40.f, 40.f) == 0x6);  // Down-Left
}

int main() {
  TestRectAndTransforms();
  TestBattleMoveSmartHitboxes();
  TestBattleMoveHiddenPillsAndSeams();
  TestZeroSizedTextAndOverlapTieBreak();
  TestTapPolicyMatrix();
  TestGestureTracker();
  TestDirections8Way();
  std::puts("xd_touch_game_test: OK");
  return 0;
}
