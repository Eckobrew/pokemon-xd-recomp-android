#include "xd_touch_game.h"
#include "touch_hit.h"

#include <port_menu.h>
#include <port_touch_game.h>

#include <game/bitfield.h>
#include <game/gcptr.h>
#include <game/winwork.h>
#include <game/worldMapData.h>

#include <SDL3/SDL_timer.h>

#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <mutex>
#include <vector>

extern "C" {
void* windowSearchID(int32_t id);
int32_t windowGetActiveID(void);
void* windowGetKeyInfo(void);
void windowCreateCursorSprite(void* w);
void windowDrawSprite2(int16_t x, int16_t y, int16_t w, int16_t h, uint32_t color, void* ctx, uint16_t key, uint32_t flags, int layer);
void menuDaemon(void);
void menuPlaySe(int32_t id, int32_t event);
void* menuDataBiosGetPtr(int32_t menuID);
void* menuItemBiosGetPtr(int32_t menuID, uint32_t index);
uint8_t menuItemBiosGetSelectFlag(int32_t menuID, int32_t index);
int32_t menuGetSelectItemNum(int32_t id);
int32_t menuGetCursor(int32_t id);
int32_t menuSetCursor(int32_t id, int8_t cursor);
uint32_t GSmsgGetRect(uintptr_t msg);
int8_t fadeCheck(int32_t mode);
uint8_t GSsndPlayNow(uint32_t id);
uint32_t PortVI_GetFlipCount(void);
uint8_t fightIsFight(void);
int32_t floorGetCurrent(void);
bool PortXD_LandingCoverActive(void);
uint32_t PortXD_LastFieldFreeFlip(void);
uint32_t PortXD_LastMovieDrawFlip(void);
bool PortXD_OrbitCameraActive(void);
void windowDrawSprite(int16_t x, int16_t y, void* ctx, uint16_t key, uint32_t flags, int32_t layer);
int menuPcBoxPeekCursor(int* box, int* place, int* state, int* holding, int* quick, void** under);
extern void (*menuPcBoxSlotDraw)(int box, int place, void* p, short x, short y);

// Cursor callbacks being wrapped in menuData.c
void menuPokemonCursor(void* w);
int menuPocket2Cursor(void* w);
int menuPocket2ActionCursor(void* w);
int menuShopCursor(void* w);
int32_t menuNameEntryCursor(void* w);
void menuWorldMapCursor(void* w);
void menuPokemonStatusCursor(void* w);
int32_t menuScriptWazaOshieCursor(void* w);
int32_t menuPdaCursorCtrl(void* w);
int32_t menuPdaMailListCursorXD(void* w);
int32_t menuPdaDPMListCursor(void* w);
int32_t menuPdaMemoListCursor(void* w);

// Cursor BIOS (used for Bag tab cursor positions)
struct TouchCursorPos { int16_t x; int16_t y; };
TouchCursorPos cursorBiosGetPos(uint16_t index);
TouchCursorPos cursorBiosSetPos(uint16_t index, TouchCursorPos newPos);

// World map projection
extern void* worldmapXD_data;
extern int32_t* worldmapXD_data_number;
void* GSresGetResourceAllGroup(uint32_t id);
struct TouchVec { float x, y, z; };
void GSmodelGetPosition(void* model, TouchVec* pos);
int32_t GSgfxProjectFastList(const TouchVec* pts, TouchVec* screen, uint32_t count);
}

// Purify Chamber marker draw helper (C++ linkage in menuPocketTool.cpp / menuReliveHall.cpp)
void menuPtSpriteDrawCenterColor(uint16_t id, int32_t x, int32_t y, uint32_t color);

namespace {

using namespace xd::touch;

// Menu KeyInfo bitmasks (match menu.cpp _menuGetGcKeyInfo)
constexpr uint16_t kKeyUp = 0x001;
constexpr uint16_t kKeyDown = 0x002;
constexpr uint16_t kKeyLeft = 0x004;
constexpr uint16_t kKeyRight = 0x008;
constexpr uint16_t kKeyA = 0x010;
constexpr uint16_t kKeyB = 0x020;
constexpr uint16_t kKeyX = 0x040;
constexpr uint16_t kKeyY = 0x080;
constexpr uint16_t kKeyZ = 0x100;
constexpr uint16_t kKeyR = 0x200;
constexpr uint16_t kKeyL = 0x400;
constexpr uint16_t kKeyStart = 0x800;

// Raw GSinput button masks (match PAD_BUTTON_* / msgctrlKeyWait)
constexpr uint32_t kGsA = 0x0100;
constexpr uint32_t kGsB = 0x0200;
constexpr uint32_t kGsStart = 0x1000;

struct KeyInfoView {
  uint16_t on;
  uint16_t up;
  uint16_t trg;
  uint16_t rep;
  uint16_t rel;
  int8_t timer[16];
};
static_assert(sizeof(KeyInfoView) == 0x1A, "KeyInfo size");

struct MenuDataView {
  GC_BITS5(uint8_t f0a : 3, uint8_t f0b : 2, uint8_t f0c : 1, uint8_t f0d : 1, uint8_t f0e : 1)
  GC_BITS3(uint8_t f1a : 4, uint8_t f1b : 3, uint8_t f1c : 1)
  GC_BITS2(uint8_t f2a : 3, uint8_t f2b : 5)
  uint8_t pad3;
  uint8_t cursorID;
  uint8_t pad5;
  int16_t firstItem;
  int16_t x;
  int16_t y;
};

struct MenuItemView {
  GC_BITS4(uint8_t selectable : 1, uint8_t last : 1, uint8_t spriteType : 2, uint8_t low : 4)
  GC_BITS2(uint8_t top2 : 2, uint8_t rest1 : 6)
  uint8_t alpha;
  uint8_t pad3;
  int16_t spriteID;
  int16_t x, y, w, h;
  int16_t cursorSprite;
  void* msg;
  void* callback;
  int16_t next;
};
static_assert(sizeof(MenuItemView) == 0x28, "MenuItemView size on PC");

struct NameEntryArgView {
  uint16_t defName[12];
  uint16_t* name;
  int32_t mode;
  intptr_t param;
  int32_t* sheet;
  int32_t* curX;
  int32_t* curY;
  float* animTime;
  int32_t* nameCurX;
};

struct TouchEvent {
  int type; // 1 = down, 2 = move, 3 = up, 4 = back
  int64_t id;
  float gx, gy;
  bool cancel;
  uint64_t ms;
};

std::mutex sQueueLock;
std::vector<TouchEvent> sQueue;
std::vector<TouchEvent> sSettingsQueue;

std::atomic<int> sPublishedMode{PORT_TOUCH_GAME_NONE};
std::atomic<bool> sPublishedCancellable{false};
std::atomic<int32_t> sPublishedActiveId{-1};
std::atomic<bool> sPublishedCinema{false};
std::atomic<bool> sPublishedInBattle{false};
std::atomic<bool> sPublishedBattleGrace{false};
std::atomic<bool> sPublishedFieldFree{false};
std::atomic<bool> sPublishedFieldGrace{false};
std::atomic<bool> sPublishedOrbitCam{false};
std::atomic<bool> sPublishedNoHeroYet{true};
std::atomic<int32_t> sPublishedFloor{-1};
std::atomic<int> sSettingsKind{0};
std::atomic<bool> sSettingsCancel{true};
uint32_t sLastBattleMenuFlip = ~0u;

// Injection state (game thread only)
uint16_t sMenuTrg = 0, sMenuRep = 0, sMenuOn = 0;
uint16_t sMenuTrgNext = 0;
uint16_t sMetaTrg = 0, sMetaRep = 0, sMetaOn = 0;
uint32_t sGsOn = 0, sGsTrg = 0;
int sGsPulseTicks = 0;
bool sDialogueHeld = false;
int32_t sLastActiveMenu = -1;
bool sAppliedThisDaemon = false;
uint32_t sLastDaemonFlip = ~0u;

GestureTracker sGesture;

// Queued cursor step targets (game thread only)
int sPcTargetPlace = -1;
int sPcStepBudget = 0;
bool sPcPendingConfirm = false;
bool sPcDragActive = false;
bool sPcDragNeedZ = false;
bool sPcDragNeedA = false;
int sPcDragSrcPlace = -1;
int sPcDragHoverPlace = -1;
uint64_t sPcEdgeFlipAt = 0;
int sPcEdgeDir = 0;

void (*sPrevSlotDraw)(int box, int place, void* p, short x, short y) = nullptr;
bool sSlotHookInstalled = false;
struct SlotPos {
  bool seen = false;
  int16_t x = 0, y = 0;
  uint32_t flip = 0;
};
SlotPos sPcSlots[40];

// Live Purify Chamber marker & cursor tracking
struct MarkerPos {
  bool seen = false;
  int x = 0, y = 0;
  uint32_t flip = 0;
};
MarkerPos sPurifyMarkers[12];
int sPurifyMarkerCount = 0;
uint32_t sPurifyMarkerFlip = ~0u;
int sPurifyCursorX = 320, sPurifyCursorY = 240;
uint32_t sPurifyCursorFlip = ~0u;
int sPurifySeekX = -1, sPurifySeekY = -1;
bool sPurifyPendingConfirm = false;
int sPurifySeekBudget = 0;

// Bag & Shop & PDA pending requests
int sBagTargetTab = -1;
int sBagPendingRow = -1;
int sBagPendingScrollSteps = 0;
bool sBagPendingConfirm = false;
int sBagLastRowCheck = -1;
int sBagBudget = 0;

int sShopPendingRow = -1;
int sShopPendingScrollSteps = 0;
bool sShopPendingConfirm = false;

int sPartyPendingSlot = -1;
bool sPartyPendingConfirm = false;

int sPdaTopPending = -1;
bool sPdaTopConfirm = false;
int sPdaListPendingRow = -1;
bool sPdaListConfirm = false;
int sPdaListScrollSteps = 0;

int sWorldMapTargetIdx = -1;
bool sWorldMapPendingConfirm = false;
int sWorldMapBudget = 0;
int sWorldMapLastSel = -1;
int sWorldMapWaitTicks = 0;

// Summary (0x5E) live tracking & step requests
uint32_t sSummaryMoveHighlightFlip = ~0u;
int sSummaryMoveHighlightVisRow = -1;
uint32_t sSummaryFiveMoveFlip = ~0u;
int sSummaryTargetTab = -1;
int sSummaryTargetVisRow = -1;
int sSummaryStepBudget = 0;
bool sSummaryPendingConfirm = false;

// Move Tutor / Reminder (0xE4 / 0xE5) pending requests
int sWazaOshiePendingRow = -1;
int sWazaOshiePendingScrollSteps = 0;
bool sWazaOshiePendingConfirm = false;

DirectMode GetDirectMode() {
  switch (PortTouchPad_DirectMode()) {
  case PORT_TOUCH_DIRECT_OFF: return DirectMode::Off;
  case PORT_TOUCH_DIRECT_SINGLE: return DirectMode::Single;
  case PORT_TOUCH_DIRECT_TWOTAP: return DirectMode::TwoTap;
  default: return DirectMode::Smart;
  }
}

void ClearAllInjections() {
  sMenuTrg = sMenuRep = sMenuOn = 0;
  sMenuTrgNext = 0;
  sMetaTrg = sMetaRep = sMetaOn = 0;
  sGsTrg = 0;
  sGsPulseTicks = 0;
  sPcTargetPlace = -1;
  sPcPendingConfirm = false;
  sPcDragActive = false;
  sPcDragNeedZ = sPcDragNeedA = false;
  sPurifySeekX = sPurifySeekY = -1;
  sPurifyPendingConfirm = false;
  sBagTargetTab = -1;
  sBagPendingRow = -1;
  sBagPendingScrollSteps = 0;
  sBagPendingConfirm = false;
  sShopPendingRow = -1;
  sShopPendingScrollSteps = 0;
  sShopPendingConfirm = false;
  sPartyPendingSlot = -1;
  sPartyPendingConfirm = false;
  sPdaTopPending = -1;
  sPdaTopConfirm = false;
  sPdaListPendingRow = -1;
  sPdaListConfirm = false;
  sPdaListScrollSteps = 0;
  sWorldMapTargetIdx = -1;
  sWorldMapPendingConfirm = false;
  sSummaryTargetTab = -1;
  sSummaryTargetVisRow = -1;
  sSummaryStepBudget = 0;
  sSummaryPendingConfirm = false;
  sWazaOshiePendingRow = -1;
  sWazaOshiePendingScrollSteps = 0;
  sWazaOshiePendingConfirm = false;
  sGesture.Reset();
}

void PulseMenuKey(uint16_t bits) {
  sMenuTrg |= bits;
  sMenuRep |= bits;
  sMenuOn |= bits;
}

void PulseMetaKey(uint16_t bits) {
  sMetaTrg |= bits;
  sMetaRep |= bits;
  sMetaOn |= bits;
}

void PulseGsKey(uint32_t bits, int ticks = 2) {
  sGsTrg |= bits;
  sGsPulseTicks = std::max(sGsPulseTicks, ticks);
}

void SlotDrawObserver(int box, int place, void* p, short x, short y) {
  if (place >= 4 && place < 40) {
    sPcSlots[place].seen = true;
    sPcSlots[place].x = x;
    sPcSlots[place].y = y;
    sPcSlots[place].flip = PortVI_GetFlipCount();
  }
  if (sPrevSlotDraw != nullptr) {
    sPrevSlotDraw(box, place, p, x, y);
  }
}

void EnsureSlotHook() {
  if (menuPcBoxSlotDraw != SlotDrawObserver) {
    sPrevSlotDraw = menuPcBoxSlotDraw;
    menuPcBoxSlotDraw = SlotDrawObserver;
    sSlotHookInstalled = true;
  }
}

bool IsDialogueMenuId(int32_t id) {
  switch (id) {
  case 0x00F: case 0x010: case 0x011: case 0x02A: case 0x02B:
  case 0x033: case 0x034: case 0x052: case 0x053: case 0x0B6:
  case 0x112:
    return true;
  default:
    return false;
  }
}

bool IsSimpleMenuId(int32_t id) {
  switch (id) {
  case 0x035: case 0x055: case 0x056: // Yes/No
  case 0x03A: case 0x08E: case 0x08F: // Battle Top Commands
  case 0x057: case 0x058: case 0x070: // Field Start Menu
  case 0x116: case 0x118:             // Title Top / Battle Select
  case 0x02D:                         // Bag Action Menu
  case 0x065:                         // Name Entry preset select
  case 0x06B: case 0x107:             // PDA Top
  case 0x086:                         // PC Box popup
  case 0x059: case 0x0AE:             // Generic choice popups
    return true;
  default:
    return false;
  }
}

bool IsNonCancellableMenuId(int32_t id) {
  switch (id) {
  case 0x03A: case 0x08E: // Battle top commands (turn cannot be cancelled)
  case 0x116:             // Title top menu
  case 0x011: case 0x112: // Press Start / Warning
    return true;
  default:
    return false;
  }
}

bool IsInfoRichMenuId(int32_t id) {
  switch (id) {
  case 0x039: case 0x090: case 0x092: case 0x09E: case 0x0A1: // Moves
  case 0x05C: case 0x091: case 0x0A0: case 0x0A3:             // Targets
  case 0x04C:                                                  // Party
  case 0x02C: case 0x03B: case 0x03C: case 0x08B:             // Bag / Disk / Shop / PC Items
  case 0x054:                                                  // World Map
  case 0x06E: case 0x074: case 0x078:                         // PDA lists
  case 0x0EC: case 0x0FD:                                      // Battle Disk / Orre Colosseum
  case 0x117: case 0x11E:                                      // Title options
  case 0x012:                                                  // Move forget/replace
    return true;
  default:
    return false;
  }
}

bool IsQuantityMenuId(int32_t id) {
  return id == 0x002 || (id >= 0x02E && id <= 0x031) || id == 0x03D || id == 0x08C || id == 0x0B9;
}

bool IsPdaListMenuId(int32_t id) {
  return id == 0x06E || id == 0x074 || id == 0x078;
}

bool IsPdaViewerMenuId(int32_t id) {
  return id == 0x06F || id == 0x075 || (id >= 0x07C && id <= 0x07E) || id == 0x06D;
}

bool WindowHasModalPopup(const WinWorkLayout* w) {
  return w != nullptr && (w->used & 2) != 0 && w->state == 2 && w->closeFlag == 0 && w->itemNum > 0;
}

int DetectGameMode(bool* outCancellable) {
  if (outCancellable != nullptr) *outCancellable = false;
  if (PortMenu_Active()) {
    const int sk = sSettingsKind.load(std::memory_order_relaxed);
    if (sk != 0) {
      if (outCancellable != nullptr) *outCancellable = sSettingsCancel.load(std::memory_order_relaxed);
      return PORT_TOUCH_GAME_SETTINGS;
    }
    return PORT_TOUCH_GAME_NONE;
  }

  if (fadeCheck(0) != 0) return PORT_TOUCH_GAME_NONE;
  const uint32_t flip = PortVI_GetFlipCount();
  const uint32_t mvFlip = PortXD_LastMovieDrawFlip();
  if (mvFlip != ~0u && (flip - mvFlip) <= 3) return PORT_TOUCH_GAME_MOVIE;

  const int32_t activeId = windowGetActiveID();
  auto* w = static_cast<WinWorkLayout*>(activeId > 0 ? windowSearchID(activeId) : nullptr);

  // Check if PC Box / Purify Chamber is running without a modal popup window on top.
  int pcBox = 0, pcPlace = 0, pcState = 0, pcHold = 0, pcQuick = 0;
  void* pcUnder = nullptr;
  const bool inPc = menuPcBoxPeekCursor(&pcBox, &pcPlace, &pcState, &pcHold, &pcQuick, &pcUnder) != 0;
  const bool inPurify = PortXD_IsPurifyChamberOpen();

  // If a real selectable popup or message window is active on top, handle it first!
  if (w != nullptr && (w->used & 2) != 0 && w->state == 2 && w->closeFlag == 0) {
    if (activeId == 0x066) {
      if (outCancellable != nullptr) *outCancellable = true;
      return PORT_TOUCH_GAME_NAME;
    }
    if (IsDialogueMenuId(activeId)) {
      return PORT_TOUCH_GAME_DIALOGUE;
    }
    if (w->itemNum > 0 && (!inPc || (activeId != 0x080 && activeId != 0x082 && activeId != 0x084 && activeId != 0x08A))) {
      if (outCancellable != nullptr) {
        *outCancellable = (w->closeFlags & 0x10) == 0 && !IsNonCancellableMenuId(activeId);
      }
      return PORT_TOUCH_GAME_MENU;
    }
    if (IsPdaViewerMenuId(activeId) || IsQuantityMenuId(activeId) || activeId == 0x05E || activeId == 0x02C || activeId == 0x03C) {
      if (outCancellable != nullptr) *outCancellable = (w->closeFlags & 0x10) == 0;
      return PORT_TOUCH_GAME_MENU;
    }
  }

  if (inPc) {
    if (outCancellable != nullptr) *outCancellable = true;
    return PORT_TOUCH_GAME_PCBOX;
  }
  if (inPurify) {
    if (outCancellable != nullptr) *outCancellable = true;
    return PORT_TOUCH_GAME_PURIFY;
  }

  if (PortXD_IsMessageWaiting()) {
    return PORT_TOUCH_GAME_DIALOGUE;
  }
  return PORT_TOUCH_GAME_NONE;
}

void PublishState() {
  bool cancel = false;
  const int mode = DetectGameMode(&cancel);
  const uint32_t flip = PortVI_GetFlipCount();
  const uint32_t mvFlip = PortXD_LastMovieDrawFlip();
  const uint32_t ffFlip = PortXD_LastFieldFreeFlip();
  const bool inMovie = (mvFlip != ~0u && (flip - mvFlip) <= 3);
  const bool inFade = (fadeCheck(0) != 0);
  const bool cinema = PortXD_LandingCoverActive() || inFade || inMovie;
  const bool inBattle = (fightIsFight() != 0);
  const int32_t activeId = windowGetActiveID();
  if (inBattle && mode == PORT_TOUCH_GAME_MENU) {
    sLastBattleMenuFlip = flip;
  }
  const bool battleGrace = (sLastBattleMenuFlip != ~0u && (flip - sLastBattleMenuFlip) <= 10);
  const bool fieldFree = (ffFlip != ~0u && (flip - ffFlip) <= 45);
  sPublishedMode.store(mode, std::memory_order_relaxed);
  sPublishedCancellable.store(cancel, std::memory_order_relaxed);
  sPublishedActiveId.store(activeId, std::memory_order_relaxed);
  sPublishedCinema.store(cinema, std::memory_order_relaxed);
  sPublishedInBattle.store(inBattle, std::memory_order_relaxed);
  sPublishedBattleGrace.store(battleGrace, std::memory_order_relaxed);
  sPublishedFieldFree.store(fieldFree, std::memory_order_relaxed);
  sPublishedNoHeroYet.store(ffFlip == ~0u, std::memory_order_relaxed);
  sPublishedOrbitCam.store(PortXD_OrbitCameraActive(), std::memory_order_relaxed);
  sPublishedFloor.store(floorGetCurrent(), std::memory_order_relaxed);
}

// Builds RawSpriteItem list for a WinWorkLayout including exact widescreen shift.
std::vector<RawSpriteItem> CollectWindowItems(WinWorkLayout* w, int* outSelectableCount = nullptr) {
  std::vector<RawSpriteItem> items;
  if (w == nullptr) return items;
  const auto* md = static_cast<const MenuDataView*>(menuDataBiosGetPtr(w->menuID));
  if (md == nullptr) return items;

  // Map itemId -> selectIndex in MenuData::firstItem -> next chain.
  struct SelEntry { int16_t id; int idx; };
  std::vector<SelEntry> selMap;
  int selCount = 0;
  int16_t curId = md->firstItem;
  for (int guard = 0; guard < 256 && curId >= 0; guard++) {
    const auto* mi = static_cast<const MenuItemView*>(menuItemBiosGetPtr(w->menuID, static_cast<uint32_t>(curId)));
    if (mi == nullptr) break;
    if (mi->selectable) {
      selMap.push_back({curId, selCount++});
    }
    if (mi->last) break;
    curId = mi->next;
  }
  if (outSelectableCount != nullptr) *outSelectableCount = selCount;

  auto findSel = [&](int16_t id) -> int {
    for (const auto& e : selMap) {
      if (e.id == id) return e.idx;
    }
    return -1;
  };

  for (auto* sp = static_cast<SpriteWorkLayout*>(w->itemSprites); sp != nullptr; sp = static_cast<SpriteWorkLayout*>(sp->next)) {
    const int selIdx = findSel(sp->id);
    const bool hasTex = (sp->flags & 0x13) != 0;
    const bool hasText = (sp->msg != 0);
    const bool visible = (selIdx >= 0)
                             ? (((sp->kind & 2) != 0) || ((sp->flags & 8) != 0) || (!hasTex && !hasText))
                             : (((sp->kind & 2) != 0) && sp->color[3] > 0);
    if (selIdx >= 0 && menuItemBiosGetSelectFlag(w->menuID, sp->id) == 0) continue;

    float sw = static_cast<float>(sp->w);
    float sh = static_cast<float>(sp->h);
    if (std::fabs(sw) < 1.f && std::fabs(sh) < 1.f && hasText) {
      const uint32_t rect = GSmsgGetRect(sp->msg);
      sw = static_cast<float>(rect >> 16);
      sh = static_cast<float>(rect & 0xFFFF);
    }
    const int shift = PortXD_WideMenuShiftFor(w, sp);
    RawSpriteItem raw;
    raw.itemId = sp->id;
    raw.selectIndex = selIdx;
    raw.visible = visible;
    raw.hasTexture = hasTex;
    raw.hasText = hasText;
    raw.isLayoutPill = (selIdx < 0 && hasTex);
    raw.isLabelSlot = (selIdx < 0 && (hasText || (!hasTex && std::fabs(sw) >= 40.f && std::fabs(sw) <= 340.f &&
                                                  std::fabs(sh) >= 12.f && std::fabs(sh) <= 56.f)));
    raw.box = Rect::Normalized(static_cast<float>(w->offX + sp->x + shift),
                               static_cast<float>(w->offY + sp->y), sw, sh);
    items.push_back(raw);
  }
  return items;
}

void AugmentBattleTargetTargets(std::vector<HitTarget>& targets) {
  // Map selectable arrow itemId -> battle status HUD menuID
  struct Map { int itemId; int32_t hudId; };
  static const Map kMap[] = {
      {0x138, 0x37},
      {0x139, 0x40},
      {0x13A, 0x38},
      {0x13B, 0x41},
  };
  for (auto& t : targets) {
    for (const auto& m : kMap) {
      if (t.itemId != m.itemId) continue;
      auto* hud = static_cast<WinWorkLayout*>(windowSearchID(m.hudId));
      if (hud == nullptr || (hud->used & 2) == 0) continue;
      const auto items = CollectWindowItems(hud);
      const Rect b = ComputeWindowBounds(items, {});
      if (b.Valid()) t.box = t.box.Union(b);
    }
  }
}

void HandleGenericMenuTap(WinWorkLayout* w, float gx, float gy) {
  if (w == nullptr) return;
  const DirectMode mode = GetDirectMode();
  if (mode == DirectMode::Off) return;

  const auto items = CollectWindowItems(w);
  auto targets = BuildSmartHitTargets(items);
  if (w->menuID == 0x05C) {
    AugmentBattleTargetTargets(targets);
  }

  const int hit = HitTestTargets(targets, gx, gy, 8.f);
  if (hit >= 0) {
    const int cur = static_cast<int>(w->cursorX) + static_cast<int>(w->cursor);
    const bool focused = (cur == hit);
    TargetKind kind = TargetKind::SimpleButton;
    if (IsInfoRichMenuId(w->menuID) && !IsSimpleMenuId(w->menuID)) {
      kind = TargetKind::InfoRich;
    }
    const TapDecision dec = ResolveTap(mode, kind, focused);
    if (dec == TapDecision::None) return;

    if (!focused) {
      w->cursor = static_cast<int16_t>(hit - w->cursorX);
      windowCreateCursorSprite(w);
      menuPlaySe(w->menuID, 1);
      if (dec == TapDecision::FocusAndConfirm) {
        // Delay A by 1 tick so tickCallback sees updated cursor cleanly.
        sMenuTrgNext |= kKeyA;
      }
      PortTouchPad_ShowRipple(gx, gy, dec == TapDecision::FocusAndConfirm);
      PortTouchPad_Buzz();
    } else if (dec == TapDecision::FocusAndConfirm) {
      PulseMenuKey(kKeyA);
      PortTouchPad_ShowRipple(gx, gy, true);
      PortTouchPad_Buzz();
    }
    return;
  }

  // Tap outside popup cancels cancellable menus.
  const Rect bounds = ComputeWindowBounds(items, targets);
  const bool cancellable = (w->closeFlags & 0x10) == 0 && !IsNonCancellableMenuId(w->menuID);
  if (cancellable && bounds.Valid() && !bounds.Contains(gx, gy, 18.f)) {
    PulseMenuKey(kKeyB);
    PortTouchPad_ShowRipple(gx, gy, false);
    PortTouchPad_Buzz();
  }
}

void HandleQuantityTap(WinWorkLayout* w, float gx, float gy) {
  const auto items = CollectWindowItems(w);
  const Rect b = ComputeWindowBounds(items, {});
  if (b.Valid() && !b.Contains(gx, gy, 24.f)) {
    PulseMenuKey(kKeyB);
    PortTouchPad_ShowRipple(gx, gy, false);
    PortTouchPad_Buzz();
    return;
  }
  const float cy = b.Valid() ? b.CenterY() : 240.f;
  const float h = b.Valid() ? b.Height() : 80.f;
  if (gy < cy - h * 0.18f) {
    PulseMenuKey(kKeyUp);
    PortTouchPad_ShowRipple(gx, gy, false);
  } else if (gy > cy + h * 0.18f) {
    PulseMenuKey(kKeyDown);
    PortTouchPad_ShowRipple(gx, gy, false);
  } else {
    PulseMenuKey(kKeyA);
    PortTouchPad_ShowRipple(gx, gy, true);
    PortTouchPad_Buzz();
  }
}

void HandlePartyTap(WinWorkLayout* w, float gx, float gy) {
  const DirectMode mode = GetDirectMode();
  const auto items = CollectWindowItems(w);
  const auto targets = BuildSmartHitTargets(items);
  const int hit = HitTestTargets(targets, gx, gy, 8.f);
  if (hit < 0) {
    const Rect b = ComputeWindowBounds(items, targets);
    if (b.Valid() && !b.Contains(gx, gy, 18.f)) {
      PulseMenuKey(kKeyB);
      PortTouchPad_ShowRipple(gx, gy, false);
    }
    return;
  }
  // Cancel item on Party menu is 0x162 (always 1-tap).
  bool isCancel = false;
  for (const auto& t : targets) {
    if (t.selectIndex == hit && t.itemId == 0x162) isCancel = true;
  }
  const bool focused = (w->cursor == hit);
  const TapDecision dec = ResolveTap(mode, isCancel ? TargetKind::SimpleButton : TargetKind::InfoRich, focused);
  sPartyPendingSlot = hit;
  sPartyPendingConfirm = (dec == TapDecision::FocusAndConfirm);
  PortTouchPad_ShowRipple(gx, gy, sPartyPendingConfirm);
  PortTouchPad_Buzz();
}

// Bag tab centers from menuItemMX.cpp (menuPocket2DrawActiveTab items: 252,212,172,131,91; activeSpr 0x9F..0x9B)
void HandleBagTap(WinWorkLayout* w, float gx, float gy) {
  const DirectMode mode = GetDirectMode();
  const int shift = PortXD_WideMenuShiftFor(w, nullptr);
  const float sx = gx - static_cast<float>(shift);

  // Check pocket tab buttons (TabTbl[0..4].activeSpr = 0x9F..0x9B; fallback menuItemMX.cpp x=91,131,172,212,252)
  static const float kTabX[5] = {91.f, 131.f, 172.f, 212.f, 252.f};
  if (gy >= 68.f && gy <= 120.f && sx >= 82.f && sx <= 292.f) {
    int best = -1;
    float bestD = 999.f;
    for (int i = 0; i < 5; i++) {
      const auto* mi = static_cast<const MenuItemView*>(menuItemBiosGetPtr(0x2C, static_cast<uint32_t>(0x9F - i)));
      const float tx = (mi != nullptr) ? static_cast<float>(mi->x) : kTabX[i];
      const float tw = (mi != nullptr && mi->w > 0) ? static_cast<float>(mi->w) : 31.f;
      const float d = std::fabs(sx - (tx + tw * 0.5f));
      if (d < bestD && d <= 22.f) { bestD = d; best = i; }
    }
    if (best >= 0 && best != w->cursor) {
      sBagTargetTab = best;
      sBagBudget = 16;
      PortTouchPad_ShowRipple(gx, gy, false);
      PortTouchPad_Buzz();
      return;
    }
  }

  // Scroll arrows (177, 121) and (177, 416)
  if (sx >= 158.f && sx <= 214.f && gy >= 114.f && gy <= 144.f) {
    sBagPendingScrollSteps -= 3;
    PortTouchPad_ShowRipple(gx, gy, false);
    return;
  }
  if (sx >= 158.f && sx <= 214.f && gy >= 402.f && gy <= 434.f) {
    sBagPendingScrollSteps += 3;
    PortTouchPad_ShowRipple(gx, gy, false);
    return;
  }

  // Item list area (menuPocket2PrintItemList: 51, 146, 284, 258; 9 visible rows of 30px)
  if (sx >= 36.f && sx <= 346.f && gy >= 140.f && gy <= 416.f) {
    const int row = std::clamp(static_cast<int>((gy - 146.f) / 29.f), 0, 8);
    // Active tab cursorIdx in menuPocket.cpp TabTbl[0..4] is {3,4,5,6,7}
    const int tab = std::clamp(static_cast<int>(w->cursor), 0, 4);
    const TouchCursorPos cur = cursorBiosGetPos(static_cast<uint16_t>(3 + tab));
    const bool focused = (cur.y == row);
    const TapDecision dec = ResolveTap(mode, TargetKind::InfoRich, focused);
    sBagPendingRow = row;
    sBagPendingConfirm = (dec == TapDecision::FocusAndConfirm);
    PortTouchPad_ShowRipple(gx, gy, sBagPendingConfirm);
    PortTouchPad_Buzz();
    return;
  }

  // Sort (R) / Reorder (X) help chips in bottom-right panel
  if (sx >= 365.f && sx <= 615.f && gy >= 34.f && gy <= 72.f) {
    if (sx < 490.f) PulseMenuKey(kKeyR);
    else PulseMenuKey(kKeyX);
    PortTouchPad_ShowRipple(gx, gy, false);
    PortTouchPad_Buzz();
    return;
  }

  // Tap outside cancels
  if (sx < 12.f || sx > 628.f || gy < 20.f || gy > 460.f) {
    PulseMenuKey(kKeyB);
    PortTouchPad_ShowRipple(gx, gy, false);
  }
}

void HandleBagActionTap(WinWorkLayout* w, float gx, float gy) {
  struct ActionMenuParamView { const void* menu; int32_t n; };
  const auto* param = reinterpret_cast<const ActionMenuParamView*>(w->params[0]);
  const int n = (param != nullptr && param->n >= 1 && param->n <= 4)
                    ? param->n
                    : std::clamp(static_cast<int>(w->itemNum), 1, 4);
  const int shift = PortXD_WideMenuShiftFor(w, nullptr);
  const float sx = gx - static_cast<float>(shift);
  const int base = 4 - n;
  const float boxY0 = 219.f + static_cast<float>(base) * 26.f;
  const float boxY1 = boxY0 + static_cast<float>(n) * 26.f;
  if (sx >= 366.f && sx <= 628.f && gy >= boxY0 - 6.f && gy <= boxY1 + 6.f) {
    const int row = std::clamp(static_cast<int>((gy - boxY0) / 26.f), 0, n - 1);
    const bool focused = (w->cursor == row);
    const TapDecision dec = ResolveTap(GetDirectMode(), TargetKind::SimpleButton, focused);
    if (dec == TapDecision::None) return;
    if (!focused) {
      w->cursor = static_cast<int16_t>(row);
      menuPlaySe(w->menuID, 1);
      if (dec == TapDecision::FocusAndConfirm) sMenuTrgNext |= kKeyA;
      PortTouchPad_ShowRipple(gx, gy, dec == TapDecision::FocusAndConfirm);
    } else if (dec == TapDecision::FocusAndConfirm) {
      PulseMenuKey(kKeyA);
      PortTouchPad_ShowRipple(gx, gy, true);
    }
    PortTouchPad_Buzz();
    return;
  }
  if (sx < 356.f || sx > 634.f || gy < 204.f || gy > 340.f) {
    PulseMenuKey(kKeyB);
    PortTouchPad_ShowRipple(gx, gy, false);
    PortTouchPad_Buzz();
  }
}

void HandleSummaryTap(WinWorkLayout* w, float gx, float gy) {
  const int shift = PortXD_WideMenuShiftFor(w, nullptr);
  const float sx = gx - static_cast<float>(shift);
  const uint32_t flip = PortVI_GetFlipCount();
  const bool inInspect = (sSummaryMoveHighlightFlip != ~0u && (flip - sSummaryMoveHighlightFlip) <= 4);
  const bool fiveMove = (sSummaryFiveMoveFlip != ~0u && (flip - sSummaryFiveMoveFlip) <= 4);

  // Top page tabs (4 icons at centers ~353, 386, 418, 450)
  if (!fiveMove && gy >= 30.f && gy <= 78.f && sx >= 336.f && sx <= 470.f) {
    static const float kTabCenters[4] = {353.f, 386.f, 418.f, 450.f};
    int best = 0;
    float bestD = 999.f;
    for (int i = 0; i < 4; i++) {
      const float d = std::fabs(sx - kTabCenters[i]);
      if (d < bestD) { bestD = d; best = i; }
    }
    if (inInspect) PulseMenuKey(kKeyB);
    sSummaryTargetTab = best;
    sSummaryStepBudget = 12;
    PortTouchPad_ShowRipple(gx, gy, false);
    PortTouchPad_Buzz();
    return;
  }
  // Top-right A detail pill
  if (gy >= 26.f && gy <= 66.f && sx >= 476.f && sx <= 624.f) {
    PulseMenuKey(kKeyA);
    PortTouchPad_ShowRipple(gx, gy, true);
    PortTouchPad_Buzz();
    return;
  }
  // Left-panel prev/next Pokemon arrows
  if (!fiveMove && sx >= 16.f && sx <= 316.f) {
    if (gy >= 74.f && gy <= 116.f) {
      PulseMenuKey(kKeyUp);
      PortTouchPad_ShowRipple(gx, gy, false);
      PortTouchPad_Buzz();
      return;
    }
    if (gy >= 280.f && gy <= 320.f) {
      PulseMenuKey(kKeyDown);
      PortTouchPad_ShowRipple(gx, gy, false);
      PortTouchPad_Buzz();
      return;
    }
  }
  // Right-panel Moves list (5 visual rows, pitch 44px starting at y=92)
  if ((w->cursor == 2 || fiveMove) && sx >= 324.f && sx <= 638.f && gy >= 92.f && gy <= 316.f) {
    const int visRow = std::clamp(static_cast<int>((gy - 92.f) / 44.f), 0, 4);
    if (!fiveMove && visRow == 0) {
      PulseMenuKey(inInspect ? kKeyB : kKeyA);
      PortTouchPad_ShowRipple(gx, gy, true);
      PortTouchPad_Buzz();
      return;
    }
    if (!inInspect) {
      PulseMenuKey(kKeyA);
      sSummaryTargetVisRow = visRow;
      sSummaryStepBudget = 12;
      sSummaryPendingConfirm = false;
      PortTouchPad_ShowRipple(gx, gy, false);
      PortTouchPad_Buzz();
      return;
    }
    const bool focused = (sSummaryMoveHighlightVisRow == visRow);
    const TapDecision dec = ResolveTap(GetDirectMode(), TargetKind::InfoRich, focused);
    if (!focused) {
      sSummaryTargetVisRow = visRow;
      sSummaryStepBudget = 12;
      sSummaryPendingConfirm = (dec == TapDecision::FocusAndConfirm);
      PortTouchPad_ShowRipple(gx, gy, sSummaryPendingConfirm);
      PortTouchPad_Buzz();
    } else if (dec == TapDecision::FocusAndConfirm) {
      PulseMenuKey(kKeyA);
      PortTouchPad_ShowRipple(gx, gy, true);
      PortTouchPad_Buzz();
    }
    return;
  }
  if (sx < 10.f || sx > 630.f || gy < 18.f || gy > 462.f) {
    PulseMenuKey(kKeyB);
    PortTouchPad_ShowRipple(gx, gy, false);
    PortTouchPad_Buzz();
  }
}

void HandleWazaOshieTap(WinWorkLayout* w, float gx, float gy) {
  const int shift = PortXD_WideMenuShiftFor(w, nullptr);
  const float sx = gx - static_cast<float>(shift);
  if (sx >= 165.f && sx <= 220.f && gy >= 38.f && gy <= 64.f) {
    sWazaOshiePendingScrollSteps -= 3;
    PortTouchPad_ShowRipple(gx, gy, false);
    return;
  }
  if (sx >= 165.f && sx <= 220.f && gy >= 338.f && gy <= 366.f) {
    sWazaOshiePendingScrollSteps += 3;
    PortTouchPad_ShowRipple(gx, gy, false);
    return;
  }
  if (sx >= 30.f && sx <= 358.f && gy >= 65.f && gy <= 344.f) {
    const int row = std::clamp(static_cast<int>((gy - 65.f) / 31.f), 0, 8);
    const bool focused = (w->cursor == row);
    const TapDecision dec = ResolveTap(GetDirectMode(), TargetKind::InfoRich, focused);
    sWazaOshiePendingRow = row;
    sWazaOshiePendingConfirm = (dec == TapDecision::FocusAndConfirm);
    PortTouchPad_ShowRipple(gx, gy, sWazaOshiePendingConfirm);
    PortTouchPad_Buzz();
    return;
  }
  if (sx < 16.f || sx > 624.f || gy < 20.f || gy > 460.f) {
    PulseMenuKey(kKeyB);
    PortTouchPad_ShowRipple(gx, gy, false);
  }
}

void HandleShopTap(WinWorkLayout* w, float gx, float gy) {
  const DirectMode mode = GetDirectMode();
  const int shift = PortXD_WideMenuShiftFor(w, nullptr);
  const float sx = gx - static_cast<float>(shift);

  // Scroll arrows from menuItemMX.cpp (177, 96) and (177, 420)
  if (sx >= 158.f && sx <= 214.f && gy >= 84.f && gy <= 116.f) {
    sShopPendingScrollSteps -= 3;
    PortTouchPad_ShowRipple(gx, gy, false);
    return;
  }
  if (sx >= 158.f && sx <= 214.f && gy >= 408.f && gy <= 440.f) {
    sShopPendingScrollSteps += 3;
    PortTouchPad_ShowRipple(gx, gy, false);
    return;
  }

  // Item list area (10 visible rows of 30px, starting ~y=114)
  if (sx >= 36.f && sx <= 360.f && gy >= 108.f && gy <= 414.f) {
    const int row = std::clamp(static_cast<int>((gy - 112.f) / 30.f), 0, 9);
    const bool focused = (w->cursor == row);
    const TapDecision dec = ResolveTap(mode, TargetKind::InfoRich, focused);
    sShopPendingRow = row;
    sShopPendingConfirm = (dec == TapDecision::FocusAndConfirm);
    PortTouchPad_ShowRipple(gx, gy, sShopPendingConfirm);
    PortTouchPad_Buzz();
    return;
  }

  if (sx < 12.f || sx > 628.f || gy < 20.f || gy > 460.f) {
    PulseMenuKey(kKeyB);
    PortTouchPad_ShowRipple(gx, gy, false);
  }
}

void HandleNameEntryTap(WinWorkLayout* w, float gx, float gy) {
  const int shift = PortXD_WideMenuShiftFor(w, nullptr);
  const float sx = gx - static_cast<float>(shift);

  // X button / sheet cycle area (376, 39, 98, 13)
  if (sx >= 340.f && sx <= 520.f && gy >= 26.f && gy <= 72.f) {
    PulseMenuKey(kKeyX);
    PortTouchPad_ShowRipple(gx, gy, false);
    PortTouchPad_Buzz();
    return;
  }

  // Character grid from menuItemMX.cpp (293, 186, 282, 232) & menuNameEntryDraw50Text (dx=26, dy=30, x0=-2)
  const float gridX0 = static_cast<float>(w->offX + 293 - 2);
  const float gridY0 = static_cast<float>(w->offY + 186);
  const int col = static_cast<int>(std::floor((sx - gridX0) / 26.f));
  const int row = static_cast<int>(std::floor((gy - gridY0) / 30.f));

  if (col >= 0 && col <= 10 && row >= 0 && row <= 7) {
    if (row >= 6 && col >= 7) {
      if (row == 6) PulseMenuKey(kKeyB);     // Backspace
      else PulseMenuKey(kKeyStart);          // OK / Confirm
      PortTouchPad_ShowRipple(gx, gy, row == 7);
      PortTouchPad_Buzz();
      return;
    }
    auto* arg = reinterpret_cast<NameEntryArgView*>(w->params[0]);
    if (arg != nullptr && arg->curX != nullptr && arg->curY != nullptr) {
      *arg->curX = col;
      *arg->curY = row;
      PulseMenuKey(kKeyA);
      PortTouchPad_ShowRipple(gx, gy, true);
      PortTouchPad_Buzz();
    }
  }
}

void HandlePdaTopTap(WinWorkLayout* w, float gx, float gy) {
  const auto items = CollectWindowItems(w);
  const auto targets = BuildSmartHitTargets(items);
  const int hit = HitTestTargets(targets, gx, gy, 12.f);
  if (hit < 0) {
    const Rect b = ComputeWindowBounds(items, targets);
    if (b.Valid() && !b.Contains(gx, gy, 24.f)) {
      PulseMenuKey(kKeyB);
      PortTouchPad_ShowRipple(gx, gy, false);
    }
    return;
  }
  sPdaTopPending = hit;
  sPdaTopConfirm = (ResolveTap(GetDirectMode(), TargetKind::SimpleButton, w->cursor == hit) == TapDecision::FocusAndConfirm);
  PortTouchPad_ShowRipple(gx, gy, sPdaTopConfirm);
  PortTouchPad_Buzz();
}

void HandlePdaListTap(WinWorkLayout* w, float gx, float gy) {
  const int shift = PortXD_WideMenuShiftFor(w, nullptr);
  const float sx = gx - static_cast<float>(shift);
  if (sx >= 60.f && sx <= 580.f && gy >= 100.f && gy <= 410.f) {
    const int vis = (w->menuID == 0x06E) ? 5 : 6;
    const float rowH = (w->menuID == 0x06E) ? 48.f : 42.f;
    const float startY = (w->menuID == 0x06E) ? 128.f : 120.f;
    const int row = std::clamp(static_cast<int>((gy - startY) / rowH), 0, vis - 1);
    const bool focused = (w->cursor == row);
    sPdaListPendingRow = row;
    sPdaListConfirm = (ResolveTap(GetDirectMode(), TargetKind::InfoRich, focused) == TapDecision::FocusAndConfirm);
    PortTouchPad_ShowRipple(gx, gy, sPdaListConfirm);
    PortTouchPad_Buzz();
    return;
  }
  if (sx < 24.f || sx > 616.f || gy < 20.f || gy > 460.f) {
    PulseMenuKey(kKeyB);
    PortTouchPad_ShowRipple(gx, gy, false);
  }
}

void HandleWorldMapTap(WinWorkLayout* w, float gx, float gy) {
  if (worldmapXD_data == nullptr || worldmapXD_data_number == nullptr) return;
  const int count = *worldmapXD_data_number;
  auto* table = static_cast<WorldMapData*>(worldmapXD_data);

  int selIdx = 0;
  int bestSel = -1;
  float bestD2 = 46.f * 46.f;
  for (int i = 0; i < count; i++) {
    const WorldMapData& d = table[i];
    if (menuItemBiosGetSelectFlag(0x54, static_cast<int32_t>(d.selectIndex)) == 0) continue;
    TouchVec pos{}, scr{};
    bool ok = false;
    void* mdl = GSresGetResourceAllGroup(d.model);
    if (mdl != nullptr) {
      GSmodelGetPosition(mdl, &pos);
      if (GSgfxProjectFastList(&pos, &scr, 1) == 2 && scr.z != -1.f) ok = true;
    }
    if (!ok) {
      const auto* mi = static_cast<const MenuItemView*>(menuItemBiosGetPtr(0x54, d.selectIndex));
      if (mi != nullptr) {
        scr.x = static_cast<float>(mi->x + mi->w * 0.5f);
        scr.y = static_cast<float>(mi->y + mi->h * 0.5f);
        ok = true;
      }
    }
    if (ok) {
      const float dx = gx - scr.x, dy = gy - scr.y;
      const float d2 = dx * dx + dy * dy;
      if (d2 < bestD2) {
        bestD2 = d2;
        bestSel = selIdx;
      }
    }
    selIdx++;
  }

  if (bestSel >= 0) {
    const bool focused = (w->cursor == bestSel);
    const TapDecision dec = ResolveTap(GetDirectMode(), TargetKind::InfoRich, focused);
    sWorldMapTargetIdx = bestSel;
    sWorldMapPendingConfirm = (dec == TapDecision::FocusAndConfirm);
    sWorldMapBudget = 24;
    sWorldMapLastSel = w->cursor;
    sWorldMapWaitTicks = 0;
    PortTouchPad_ShowRipple(gx, gy, sWorldMapPendingConfirm);
    PortTouchPad_Buzz();
  }
}

// Compute PC Box slot center coordinates (live observed via menuPcBoxSlotDraw + menuItemBios fallback).
bool GetPcSlotCenter(int place, float* outX, float* outY) {
  const uint32_t flip = PortVI_GetFlipCount();
  if (place >= 4 && place < 40 && sPcSlots[place].seen && (flip - sPcSlots[place].flip) <= 4) {
    *outX = static_cast<float>(sPcSlots[place].x);
    *outY = static_cast<float>(sPcSlots[place].y);
    return true;
  }
  if (place == 0) { *outX = 0x164; *outY = 0x3A; return true; }
  if (place == 1) { *outX = 0x10F; *outY = 0x1AC; return true; }
  if (place == 2) { *outX = 0x1FE; *outY = 0x1AC; return true; }
  if (place == 3) { *outX = 0x162; *outY = 0x1AD; return true; }
  if (place >= 10 && place < 40) {
    const auto* base = static_cast<const MenuItemView*>(menuItemBiosGetPtr(0x82, 0x3EE));
    const float bx = base != nullptr ? static_cast<float>(base->x) : 254.f;
    const float by = base != nullptr ? static_cast<float>(base->y) : 114.f;
    const int idx = place - 10;
    const int col = idx % 6;
    const int row = idx / 6;
    *outX = bx + static_cast<float>(col) * 58.f + 22.f;
    *outY = by + static_cast<float>(row) * 58.f + 22.f;
    return true;
  }
  return false;
}

int PcHitSlot(float gx, float gy, bool includeParty) {
  // Check Box Title (0) & bottom buttons (1=Party, 2=Exit, 3=Release/etc.)
  if (gx >= 275.f && gx <= 440.f && gy >= 34.f && gy <= 78.f) return 0;
  if (gx >= 225.f && gx <= 312.f && gy >= 404.f && gy <= 452.f) return 1;
  if (gx >= 468.f && gx <= 562.f && gy >= 404.f && gy <= 452.f) return 2;
  if (gx >= 322.f && gx <= 400.f && gy >= 404.f && gy <= 452.f) return 3;

  int best = -1;
  float bestD2 = 34.f * 34.f;
  const int start = includeParty ? 4 : 10;
  for (int p = start; p < 40; p++) {
    float cx = 0.f, cy = 0.f;
    if (!GetPcSlotCenter(p, &cx, &cy)) continue;
    if (p >= 4 && p < 10 && cy >= 455.f) continue; // Party tray off-screen
    const float dx = gx - cx, dy = gy - cy;
    const float d2 = dx * dx + dy * dy;
    if (d2 < bestD2) { bestD2 = d2; best = p; }
  }
  return best;
}

uint16_t PcStepDirection(int cur, int target) {
  if (cur == target || cur < 0 || target < 0) return 0;
  // Moving inside box grid (10..39)
  if (cur >= 10 && target >= 10) {
    const int cr = (cur - 10) / 6, cc = (cur - 10) % 6;
    const int tr = (target - 10) / 6, tc = (target - 10) % 6;
    if (tc < cc) return kKeyLeft;
    if (tc > cc) return kKeyRight;
    if (tr < cr) return kKeyUp;
    if (tr > cr) return kKeyDown;
  }
  // Moving inside party (4..9)
  if (cur >= 4 && cur <= 9 && target >= 4 && target <= 9) {
    return target < cur ? kKeyUp : kKeyDown;
  }
  // Cross-region transitions
  if (cur == 0 && target >= 10) return kKeyDown;
  if (target == 0 && cur >= 10) return kKeyUp;
  if (target >= 1 && target <= 3 && cur >= 10) return kKeyDown;
  if (cur >= 1 && cur <= 3 && target >= 10) return kKeyUp;
  if (cur >= 1 && cur <= 3 && target >= 1 && target <= 3) return target < cur ? kKeyLeft : kKeyRight;
  if (cur >= 10 && target >= 4 && target <= 9) return kKeyLeft;
  if (cur >= 4 && cur <= 9 && target >= 10) return kKeyRight;
  if (cur >= 4 && cur <= 9 && target >= 1 && target <= 3) return kKeyDown;
  if (cur >= 1 && cur <= 3 && target >= 4 && target <= 9) return kKeyUp;
  return kKeyUp;
}

int HitPurifySlot(float gx, float gy, float* outCx, float* outCy) {
  const uint32_t flip = PortVI_GetFlipCount();
  int best = -1;
  float bestD2 = 46.f * 46.f;
  for (int i = 0; i < sPurifyMarkerCount; i++) {
    if (!sPurifyMarkers[i].seen || (flip - sPurifyMarkers[i].flip) > 6) continue;
    const float dx = gx - static_cast<float>(sPurifyMarkers[i].x);
    const float dy = gy - static_cast<float>(sPurifyMarkers[i].y);
    const float d2 = dx * dx + dy * dy;
    if (d2 < bestD2) {
      bestD2 = d2;
      best = i;
      if (outCx) *outCx = static_cast<float>(sPurifyMarkers[i].x);
      if (outCy) *outCy = static_cast<float>(sPurifyMarkers[i].y);
    }
  }
  if (best >= 0) return best;

  // Known static Purify Chamber action button centers (from menuReliveHall.cpp _cursorPositionTblDefault / AddPc)
  struct Btn { float x, y; int id; };
  static const Btn kBtns[] = {
      {320.f, 280.f, 100}, // Purify
      {198.f, 428.f, 101}, // PC
      {357.f, 428.f, 102}, // Switch/PC
      {539.f, 428.f, 103}, // Exit
  };
  for (const auto& b : kBtns) {
    if (std::fabs(gx - b.x) <= 58.f && std::fabs(gy - b.y) <= 28.f) {
      if (outCx) *outCx = b.x;
      if (outCy) *outCy = b.y;
      return b.id;
    }
  }
  return -1;
}

void DrainGameEvents() {
  std::vector<TouchEvent> evs;
  {
    std::lock_guard<std::mutex> g(sQueueLock);
    evs.swap(sQueue);
  }
  bool cancellable = false;
  const int mode = DetectGameMode(&cancellable);
  if (mode == PORT_TOUCH_GAME_NONE) {
    sDialogueHeld = false;
    return;
  }

  const int32_t activeId = windowGetActiveID();
  auto* w = static_cast<WinWorkLayout*>(activeId > 0 ? windowSearchID(activeId) : nullptr);

  // Poll PC Box hold-to-drag timer even with zero motion events.
  if (mode == PORT_TOUCH_GAME_PCBOX && sGesture.Active() && !sGesture.Dragging()) {
    const GestureMoveOut hold = sGesture.PollHold(SDL_GetTicks());
    if (hold.dragStarted) {
      int box = 0, place = 0, state = 0, holding = 0, quick = 0;
      void* under = nullptr;
      if (menuPcBoxPeekCursor(&box, &place, &state, &holding, &quick, &under) != 0 &&
          state == 2 && holding == 0 && sPcDragSrcPlace >= 4 && place == sPcDragSrcPlace && under != nullptr) {
        sPcDragActive = true;
        sPcDragNeedZ = (quick == 0);
        sPcDragNeedA = true;
        sPcDragHoverPlace = sPcDragSrcPlace;
        PortTouchPad_Buzz();
      }
    }
  }

  // Edge box-flip while dragging in PC Box.
  if (mode == PORT_TOUCH_GAME_PCBOX && sPcDragActive && sPcEdgeDir != 0) {
    const uint64_t now = SDL_GetTicks();
    if (sPcEdgeFlipAt != 0 && now >= sPcEdgeFlipAt) {
      PulseMetaKey(sPcEdgeDir < 0 ? kKeyL : kKeyR);
      sPcEdgeFlipAt = now + 480;
      PortTouchPad_Buzz();
    }
  }

  for (const TouchEvent& ev : evs) {
    if (ev.type == 4) { // Back gesture / BACK pill
      if (mode == PORT_TOUCH_GAME_PCBOX || mode == PORT_TOUCH_GAME_PURIFY) {
        PulseMetaKey(kKeyB);
      } else {
        PulseMenuKey(kKeyB);
      }
      continue;
    }

    if (mode == PORT_TOUCH_GAME_MOVIE) {
      if (ev.type == 1) {
        PulseGsKey(kGsA | kGsStart, 3);
      }
      continue;
    }

    if (mode == PORT_TOUCH_GAME_DIALOGUE) {
      if (ev.type == 1) {
        sDialogueHeld = true;
        PulseMenuKey(activeId == 0x011 ? static_cast<uint16_t>(kKeyA | kKeyStart) : kKeyA);
        PulseGsKey(activeId == 0x011 ? (kGsA | kGsStart) : kGsA, 3);
        PortTouchPad_ShowRipple(ev.gx, ev.gy, true);
      } else if (ev.type == 3) {
        sDialogueHeld = false;
      }
      continue;
    }

    if (mode == PORT_TOUCH_GAME_PCBOX) {
      int box = 0, place = 0, state = 0, holding = 0, quick = 0;
      void* under = nullptr;
      if (menuPcBoxPeekCursor(&box, &place, &state, &holding, &quick, &under) == 0) continue;
      if (state == 0xD) { // Deposit box picker
        if (ev.type == 1) sGesture.OnDown(ev.id, ev.gx, ev.gy, ev.ms, false, false, true);
        else if (ev.type == 2) {
          const auto mv = sGesture.OnMove(ev.id, ev.gx, ev.gy, ev.ms);
          if (mv.swipeDirX < 0) PulseMetaKey(kKeyLeft);
          else if (mv.swipeDirX > 0) PulseMetaKey(kKeyRight);
        } else if (ev.type == 3) {
          const auto up = sGesture.OnUp(ev.id, ev.gx, ev.gy, ev.ms, ev.cancel);
          if (up.isTap) {
            if (up.tapX < 250.f) PulseMetaKey(kKeyLeft);
            else if (up.tapX > 390.f) PulseMetaKey(kKeyRight);
            else if (up.tapY >= 140.f && up.tapY <= 340.f) PulseMetaKey(kKeyA);
            else PulseMetaKey(kKeyB);
            PortTouchPad_ShowRipple(up.tapX, up.tapY, true);
          }
        }
        continue;
      }
      if (state != 2) continue;

      if (ev.type == 1) {
        EnsureSlotHook();
        const int slot = PcHitSlot(ev.gx, ev.gy, true);
        const bool canDrag = (holding == 0 && slot >= 4 && slot < 40);
        if (canDrag) {
          sPcDragSrcPlace = slot;
          sPcTargetPlace = slot;
          sPcStepBudget = 16;
          sPcPendingConfirm = false;
        } else {
          sPcDragSrcPlace = -1;
        }
        sGesture.OnDown(ev.id, ev.gx, ev.gy, ev.ms, canDrag, false, !canDrag);
      } else if (ev.type == 2) {
        const auto mv = sGesture.OnMove(ev.id, ev.gx, ev.gy, ev.ms);
        if (mv.swipeDirX < 0) {
          PulseMetaKey(kKeyL);
          PortTouchPad_Buzz();
        } else if (mv.swipeDirX > 0) {
          PulseMetaKey(kKeyR);
          PortTouchPad_Buzz();
        }
        if (mv.dragStarted && sPcDragSrcPlace >= 4 && holding == 0 && place == sPcDragSrcPlace && under != nullptr) {
          sPcDragActive = true;
          sPcDragNeedZ = (quick == 0);
          sPcDragNeedA = true;
          sPcDragHoverPlace = sPcDragSrcPlace;
          PortTouchPad_Buzz();
        }
        if (sPcDragActive) {
          const int hover = PcHitSlot(ev.gx, ev.gy, true);
          if (hover >= 4 && hover < 40) {
            sPcDragHoverPlace = hover;
            sPcTargetPlace = hover;
            sPcStepBudget = 16;
          }
          // Edge flip check
          int edge = 0;
          if (ev.gy >= 40.f && ev.gy <= 360.f) {
            if (ev.gx >= 210.f && ev.gx <= 252.f) edge = -1;
            else if (ev.gx >= 475.f && ev.gx <= 525.f) edge = 1;
          }
          if (edge != sPcEdgeDir) {
            sPcEdgeDir = edge;
            sPcEdgeFlipAt = edge != 0 ? (ev.ms + 480) : 0;
          }
        }
      } else if (ev.type == 3) {
        const auto up = sGesture.OnUp(ev.id, ev.gx, ev.gy, ev.ms, ev.cancel);
        sPcEdgeDir = 0;
        sPcEdgeFlipAt = 0;
        if (sPcDragActive) {
          const int drop = ev.cancel ? sPcDragSrcPlace : PcHitSlot(ev.gx, ev.gy, true);
          sPcTargetPlace = (drop >= 4 && drop < 40) ? drop : sPcDragSrcPlace;
          sPcPendingConfirm = true;
          sPcStepBudget = 20;
          sPcDragActive = false;
          PortTouchPad_ShowRipple(ev.gx, ev.gy, true);
          PortTouchPad_Buzz();
        } else if (up.isTap) {
          // Box left/right arrows
          if (up.tapY >= 34.f && up.tapY <= 78.f && up.tapX >= 215.f && up.tapX <= 275.f) {
            PulseMetaKey(kKeyL);
            PortTouchPad_ShowRipple(up.tapX, up.tapY, false);
            PortTouchPad_Buzz();
          } else if (up.tapY >= 34.f && up.tapY <= 78.f && up.tapX >= 440.f && up.tapX <= 505.f) {
            PulseMetaKey(kKeyR);
            PortTouchPad_ShowRipple(up.tapX, up.tapY, false);
            PortTouchPad_Buzz();
          } else {
            const int slot = PcHitSlot(up.tapX, up.tapY, true);
            if (slot == 2) {
              PulseMetaKey(kKeyB);
              PortTouchPad_ShowRipple(up.tapX, up.tapY, true);
              PortTouchPad_Buzz();
            } else if (slot == 1) {
              sPcTargetPlace = 1;
              sPcPendingConfirm = true;
              sPcStepBudget = 16;
              PortTouchPad_ShowRipple(up.tapX, up.tapY, true);
              PortTouchPad_Buzz();
            } else if (slot >= 0) {
              const bool focused = (place == slot);
              const TargetKind kind = (holding != 0 || slot == 1) ? TargetKind::SimpleButton : TargetKind::InfoRich;
              const TapDecision dec = ResolveTap(GetDirectMode(), kind, focused);
              sPcTargetPlace = slot;
              sPcPendingConfirm = (dec == TapDecision::FocusAndConfirm);
              sPcStepBudget = 18;
              PortTouchPad_ShowRipple(up.tapX, up.tapY, sPcPendingConfirm);
              PortTouchPad_Buzz();
            }
          }
        }
        sPcDragSrcPlace = -1;
      }
      continue;
    }

    if (mode == PORT_TOUCH_GAME_PURIFY) {
      if (ev.type == 1) sGesture.OnDown(ev.id, ev.gx, ev.gy, ev.ms, false, false, true);
      else if (ev.type == 2) {
        const auto mv = sGesture.OnMove(ev.id, ev.gx, ev.gy, ev.ms);
        if (mv.swipeDirX < 0) { PulseMetaKey(kKeyL); PortTouchPad_Buzz(); }
        else if (mv.swipeDirX > 0) { PulseMetaKey(kKeyR); PortTouchPad_Buzz(); }
      } else if (ev.type == 3) {
        const auto up = sGesture.OnUp(ev.id, ev.gx, ev.gy, ev.ms, ev.cancel);
        if (up.isTap) {
          // Top L/R set arrows
          if (up.tapY >= 24.f && up.tapY <= 92.f && up.tapX <= 120.f) {
            PulseMetaKey(kKeyL);
            PortTouchPad_ShowRipple(up.tapX, up.tapY, false);
            PortTouchPad_Buzz();
            continue;
          }
          if (up.tapY >= 24.f && up.tapY <= 92.f && up.tapX >= 520.f) {
            PulseMetaKey(kKeyR);
            PortTouchPad_ShowRipple(up.tapX, up.tapY, false);
            PortTouchPad_Buzz();
            continue;
          }
          float tx = 0.f, ty = 0.f;
          const int hit = HitPurifySlot(up.tapX, up.tapY, &tx, &ty);
          if (hit == 103) {
            PulseMetaKey(kKeyB);
            PortTouchPad_ShowRipple(up.tapX, up.tapY, true);
            PortTouchPad_Buzz();
          } else if (hit >= 0) {
            const float dx = tx - static_cast<float>(sPurifyCursorX);
            const float dy = ty - static_cast<float>(sPurifyCursorY);
            const bool focused = (dx * dx + dy * dy) <= 28.f * 28.f;
            const TargetKind kind = (hit >= 100) ? TargetKind::SimpleButton : TargetKind::InfoRich;
            const TapDecision dec = ResolveTap(GetDirectMode(), kind, focused);
            sPurifySeekX = static_cast<int>(tx);
            sPurifySeekY = static_cast<int>(ty);
            sPurifySeekBudget = 16;
            sPurifyPendingConfirm = (dec == TapDecision::FocusAndConfirm);
            PortTouchPad_ShowRipple(up.tapX, up.tapY, sPurifyPendingConfirm);
            PortTouchPad_Buzz();
          }
        }
      }
      continue;
    }

    if (mode == PORT_TOUCH_GAME_NAME && w != nullptr) {
      if (ev.type == 1) {
        HandleNameEntryTap(w, ev.gx, ev.gy);
      }
      continue;
    }

    if (mode == PORT_TOUCH_GAME_MENU && w != nullptr) {
      const bool scrollable = (w->menuID == 0x02C || w->menuID == 0x03C || w->menuID == 0x0E4 || w->menuID == 0x0E5 || IsPdaListMenuId(w->menuID) || IsPdaViewerMenuId(w->menuID));
      const bool swipeX = (w->menuID == 0x02C || IsPdaListMenuId(w->menuID) || IsPdaViewerMenuId(w->menuID) || w->menuID == 0x05E);
      if (ev.type == 1) {
        sGesture.OnDown(ev.id, ev.gx, ev.gy, ev.ms, false, scrollable, swipeX);
      } else if (ev.type == 2) {
        const auto mv = sGesture.OnMove(ev.id, ev.gx, ev.gy, ev.ms);
        if (mv.scrollStepsY != 0) {
          if (w->menuID == 0x02C) sBagPendingScrollSteps += mv.scrollStepsY;
          else if (w->menuID == 0x03C) sShopPendingScrollSteps += mv.scrollStepsY;
          else if (w->menuID == 0x0E4 || w->menuID == 0x0E5) sWazaOshiePendingScrollSteps += mv.scrollStepsY;
          else if (IsPdaListMenuId(w->menuID)) sPdaListScrollSteps += mv.scrollStepsY;
          else PulseMenuKey(mv.scrollStepsY > 0 ? kKeyDown : kKeyUp);
        }
        if (mv.swipeDirX != 0) {
          if (w->menuID == 0x02C || w->menuID == 0x05E || IsPdaListMenuId(w->menuID) || IsPdaViewerMenuId(w->menuID)) {
            PulseMenuKey(mv.swipeDirX > 0 ? kKeyRight : kKeyLeft);
          }
        }
      } else if (ev.type == 3) {
        const auto up = sGesture.OnUp(ev.id, ev.gx, ev.gy, ev.ms, ev.cancel);
        if (!up.isTap) continue;
        if (w->menuID == 0x02C) HandleBagTap(w, up.tapX, up.tapY);
        else if (w->menuID == 0x02D) HandleBagActionTap(w, up.tapX, up.tapY);
        else if (w->menuID == 0x03C) HandleShopTap(w, up.tapX, up.tapY);
        else if (w->menuID == 0x04C) HandlePartyTap(w, up.tapX, up.tapY);
        else if (w->menuID == 0x054) HandleWorldMapTap(w, up.tapX, up.tapY);
        else if (w->menuID == 0x05E) HandleSummaryTap(w, up.tapX, up.tapY);
        else if (w->menuID == 0x0E4 || w->menuID == 0x0E5) HandleWazaOshieTap(w, up.tapX, up.tapY);
        else if (w->menuID == 0x06B || w->menuID == 0x107) HandlePdaTopTap(w, up.tapX, up.tapY);
        else if (IsPdaListMenuId(w->menuID)) HandlePdaListTap(w, up.tapX, up.tapY);
        else if (IsQuantityMenuId(w->menuID)) HandleQuantityTap(w, up.tapX, up.tapY);
        else if (IsPdaViewerMenuId(w->menuID)) {
          if (up.tapX < 140.f) PulseMenuKey(kKeyLeft);
          else if (up.tapX > 500.f) PulseMenuKey(kKeyRight);
          else if (up.tapX < 24.f || up.tapX > 616.f || up.tapY < 24.f || up.tapY > 456.f) PulseMenuKey(kKeyB);
        } else {
          HandleGenericMenuTap(w, up.tapX, up.tapY);
        }
      }
    }
  }
}

void AdvanceMetaCursorSteppers() {
  int box = 0, place = 0, state = 0, holding = 0, quick = 0;
  void* under = nullptr;
  if (menuPcBoxPeekCursor(&box, &place, &state, &holding, &quick, &under) != 0 && state == 2) {
    if (sPcDragNeedZ && holding == 0) {
      sPcDragNeedZ = false;
      PulseMetaKey(kKeyZ);
      return;
    }
    if (sPcDragNeedA && holding == 0) {
      sPcDragNeedA = false;
      PulseMetaKey(kKeyA);
      return;
    }
    if (sPcTargetPlace >= 0) {
      if (place == sPcTargetPlace || --sPcStepBudget <= 0) {
        sPcTargetPlace = -1;
        if (sPcPendingConfirm && place >= 0) {
          sPcPendingConfirm = false;
          PulseMetaKey(kKeyA);
        }
      } else {
        const uint16_t step = PcStepDirection(place, sPcTargetPlace);
        if (step != 0) PulseMetaKey(step);
      }
    } else if (sPcPendingConfirm) {
      sPcPendingConfirm = false;
      PulseMetaKey(kKeyA);
    }
    return;
  }

  if (PortXD_IsPurifyChamberOpen() && sPurifySeekX >= 0) {
    const float dx = static_cast<float>(sPurifySeekX - sPurifyCursorX);
    const float dy = static_cast<float>(sPurifySeekY - sPurifyCursorY);
    if (dx * dx + dy * dy <= 28.f * 28.f || --sPurifySeekBudget <= 0) {
      sPurifySeekX = sPurifySeekY = -1;
      if (sPurifyPendingConfirm) {
        sPurifyPendingConfirm = false;
        PulseMetaKey(kKeyA);
      }
    } else {
      const uint16_t dir = DirectionBits8Way(dx, dy);
      if (dir != 0) PulseMetaKey(dir);
    }
  }
}

void AdvanceWorldMapSeek() {
  if (sWorldMapTargetIdx < 0) return;
  auto* w = static_cast<WinWorkLayout*>(windowSearchID(0x54));
  if (w == nullptr || (w->used & 2) == 0 || w->state != 2) {
    sWorldMapTargetIdx = -1;
    sWorldMapPendingConfirm = false;
    return;
  }
  if (w->cursor == sWorldMapTargetIdx) {
    sWorldMapTargetIdx = -1;
    if (sWorldMapPendingConfirm) {
      sWorldMapPendingConfirm = false;
      PulseMenuKey(kKeyA);
    }
    return;
  }
  if (sWorldMapWaitTicks > 0) {
    sWorldMapWaitTicks--;
    return;
  }
  if (--sWorldMapBudget <= 0) {
    sWorldMapTargetIdx = -1;
    sWorldMapPendingConfirm = false;
    return;
  }
  // Project current and target locations to emit 8-way direction toward target.
  if (worldmapXD_data == nullptr || worldmapXD_data_number == nullptr) return;
  auto* table = static_cast<WorldMapData*>(worldmapXD_data);
  const int count = *worldmapXD_data_number;
  TouchVec curScr{}, tgtScr{};
  bool haveCur = false, haveTgt = false;
  int sel = 0;
  for (int i = 0; i < count; i++) {
    if (menuItemBiosGetSelectFlag(0x54, static_cast<int32_t>(table[i].selectIndex)) == 0) continue;
    void* mdl = GSresGetResourceAllGroup(table[i].model);
    TouchVec pos{}, scr{};
    if (mdl != nullptr) {
      GSmodelGetPosition(mdl, &pos);
      if (GSgfxProjectFastList(&pos, &scr, 1) == 2) {
        if (sel == w->cursor) { curScr = scr; haveCur = true; }
        if (sel == sWorldMapTargetIdx) { tgtScr = scr; haveTgt = true; }
      }
    }
    sel++;
  }
  if (haveCur && haveTgt) {
    const uint16_t dir = DirectionBits8Way(tgtScr.x - curScr.x, tgtScr.y - curScr.y);
    if (dir != 0) PulseMenuKey(dir);
  } else {
    PulseMenuKey(sWorldMapTargetIdx > w->cursor ? kKeyRight : kKeyLeft);
  }
  sWorldMapWaitTicks = 4;
}

// Callbacks registered with platform/input/touch_pad.cpp
int CbQueryMode(bool* cancellable) {
  if (cancellable != nullptr) *cancellable = sPublishedCancellable.load(std::memory_order_relaxed);
  return sPublishedMode.load(std::memory_order_relaxed);
}

bool CbFingerDown(int64_t id, float gx, float gy) {
  const int mode = sPublishedMode.load(std::memory_order_relaxed);
  if (mode == PORT_TOUCH_GAME_NONE) return false;
  if (mode == PORT_TOUCH_GAME_SETTINGS) {
    std::lock_guard<std::mutex> g(sQueueLock);
    sSettingsQueue.push_back({1, id, gx, gy, false, SDL_GetTicks()});
    return true;
  }
  // Ignore extreme far-outside touches on non-widescreen sidebars so dimmed side-bar buttons can still be tapped if desired.
  if (gx < -200.f || gx > 840.f || gy < -10.f || gy > 490.f) return false;
  std::lock_guard<std::mutex> g(sQueueLock);
  sQueue.push_back({1, id, gx, gy, false, SDL_GetTicks()});
  return true;
}

bool CbFingerMove(int64_t id, float gx, float gy) {
  const int mode = sPublishedMode.load(std::memory_order_relaxed);
  if (mode == PORT_TOUCH_GAME_SETTINGS) {
    std::lock_guard<std::mutex> g(sQueueLock);
    sSettingsQueue.push_back({2, id, gx, gy, false, SDL_GetTicks()});
    return true;
  }
  std::lock_guard<std::mutex> g(sQueueLock);
  sQueue.push_back({2, id, gx, gy, false, SDL_GetTicks()});
  return true;
}

bool CbFingerUp(int64_t id, float gx, float gy, bool cancel) {
  const int mode = sPublishedMode.load(std::memory_order_relaxed);
  if (mode == PORT_TOUCH_GAME_SETTINGS) {
    std::lock_guard<std::mutex> g(sQueueLock);
    sSettingsQueue.push_back({3, id, gx, gy, cancel, SDL_GetTicks()});
    return true;
  }
  std::lock_guard<std::mutex> g(sQueueLock);
  sQueue.push_back({3, id, gx, gy, cancel, SDL_GetTicks()});
  return true;
}

bool CbBackPressed() {
  const int mode = sPublishedMode.load(std::memory_order_relaxed);
  const bool can = sPublishedCancellable.load(std::memory_order_relaxed);
  if (mode == PORT_TOUCH_GAME_NONE || mode == PORT_TOUCH_GAME_MOVIE || !can) return false;
  if (mode == PORT_TOUCH_GAME_SETTINGS) {
    std::lock_guard<std::mutex> g(sQueueLock);
    sSettingsQueue.push_back({4, 0, 0.f, 0.f, false, SDL_GetTicks()});
    return true;
  }
  std::lock_guard<std::mutex> g(sQueueLock);
  sQueue.push_back({4, 0, 0.f, 0.f, false, SDL_GetTicks()});
  return true;
}

uint32_t CbQueryControls(bool directEnabled, int menuPadMode) {
  const bool cinema = sPublishedCinema.load(std::memory_order_relaxed);
  if (cinema) return PORT_TOUCH_SCENE_CINEMA;

  const int mode = sPublishedMode.load(std::memory_order_relaxed);
  const bool cancel = sPublishedCancellable.load(std::memory_order_relaxed);
  const int32_t activeId = sPublishedActiveId.load(std::memory_order_relaxed);

  // menuPadMode: 0 = smart, 1 = hide, 2 = dim, 3 = keep
  if (mode == PORT_TOUCH_GAME_MOVIE) return PORT_TOUCH_SCENE_CINEMA;
  if (mode == PORT_TOUCH_GAME_SETTINGS) {
    if (directEnabled && (menuPadMode == 0 || menuPadMode == 1)) return 0u;
    return PORT_TOUCH_CTL_DPAD | PORT_TOUCH_CTL_A | PORT_TOUCH_CTL_B | PORT_TOUCH_CTL_L | PORT_TOUCH_CTL_R;
  }
  if (mode == PORT_TOUCH_GAME_DIALOGUE) {
    if (directEnabled && (menuPadMode == 0 || menuPadMode == 1)) return 0u;
    return PORT_TOUCH_CTL_A | PORT_TOUCH_CTL_B;
  }
  if (mode == PORT_TOUCH_GAME_PCBOX) {
    if (directEnabled) {
      if (menuPadMode == 1) return 0u;
      if (menuPadMode == 0) return PORT_TOUCH_CTL_X | PORT_TOUCH_CTL_Z;
    }
    return PORT_TOUCH_CTL_DPAD | PORT_TOUCH_CTL_A | PORT_TOUCH_CTL_B | PORT_TOUCH_CTL_X | PORT_TOUCH_CTL_Z |
           PORT_TOUCH_CTL_L | PORT_TOUCH_CTL_R;
  }
  if (mode == PORT_TOUCH_GAME_PURIFY) {
    if (directEnabled && (menuPadMode == 0 || menuPadMode == 1)) return 0u;
    return PORT_TOUCH_CTL_STICK | PORT_TOUCH_CTL_DPAD | PORT_TOUCH_CTL_A | PORT_TOUCH_CTL_B |
           PORT_TOUCH_CTL_L | PORT_TOUCH_CTL_R;
  }
  if (mode == PORT_TOUCH_GAME_NAME) {
    if (directEnabled && (menuPadMode == 0 || menuPadMode == 1)) return 0u;
    return PORT_TOUCH_CTL_DPAD | PORT_TOUCH_CTL_A | PORT_TOUCH_CTL_B | PORT_TOUCH_CTL_X | PORT_TOUCH_CTL_START;
  }
  if (mode == PORT_TOUCH_GAME_MENU) {
    if (directEnabled && (menuPadMode == 0 || menuPadMode == 1)) return 0u;
    uint32_t mask = PORT_TOUCH_CTL_DPAD | PORT_TOUCH_CTL_A | (cancel ? PORT_TOUCH_CTL_B : 0u);
    if (activeId == 0x02C || activeId == 0x05E || IsPdaListMenuId(activeId) || IsPdaViewerMenuId(activeId)) {
      mask |= PORT_TOUCH_CTL_L | PORT_TOUCH_CTL_R;
    }
    if (activeId == 0x02C) mask |= PORT_TOUCH_CTL_X | PORT_TOUCH_CTL_R;
    return mask;
  }

  // Battle animation / intro with no active menu or dialogue
  if (sPublishedInBattle.load(std::memory_order_relaxed)) {
    (void)sPublishedBattleGrace.load(std::memory_order_relaxed);
    return 0u;
  }

  // Field / overworld
  if (sPublishedFieldFree.load(std::memory_order_relaxed)) {
    return PORT_TOUCH_CTL_STICK | PORT_TOUCH_CTL_A | PORT_TOUCH_CTL_B | PORT_TOUCH_CTL_X |
           (sPublishedOrbitCam.load(std::memory_order_relaxed) ? PORT_TOUCH_CTL_C : 0u);
  }
  if (!sPublishedNoHeroYet.load(std::memory_order_relaxed)) {
    // Hero was previously free and has been locked > 45 flips: scripted cutscene / camera pan.
    return 0u;
  }
  const int32_t fl = sPublishedFloor.load(std::memory_order_relaxed);
  if (fl < 0 || fl == 0x384 || fl == 0x399 || fl == 0x39A) {
    return 0u;
  }
  return PORT_TOUCH_CTL_STICK | PORT_TOUCH_CTL_A | PORT_TOUCH_CTL_B | PORT_TOUCH_CTL_X;
}

} // namespace

extern "C" {

void PortXD_TouchGameInit(void) {
  static const PortTouchGameCallbacks kCbs = {
      CbQueryMode,
      CbFingerDown,
      CbFingerMove,
      CbFingerUp,
      CbBackPressed,
      CbQueryControls,
  };
  PortTouchPad_SetGameTouch(&kCbs);
  EnsureSlotHook();
}

void PortXD_TouchFrameTick(void) {
  if (PortMenu_Active()) {
    PublishState();
    return;
  }
  const int32_t activeId = windowGetActiveID();
  if (activeId != sLastActiveMenu || fadeCheck(0) != 0) {
    sLastActiveMenu = activeId;
    ClearAllInjections();
  }
  if (sGsPulseTicks > 0) {
    sGsPulseTicks--;
    if (sGsPulseTicks == 0) sGsTrg = 0;
  }
  sMenuTrg = sMenuTrgNext;
  sMenuTrgNext = 0;
  sMenuRep = sMenuTrg;
  sMenuOn = sMenuTrg | (sDialogueHeld ? kKeyA : 0);
  sMetaTrg = sMetaRep = sMetaOn = 0;

  EnsureSlotHook();
  DrainGameEvents();
  AdvanceWorldMapSeek();
  PublishState();
}

void PortXD_TouchMenuDaemon(void) {
  PortXD_TouchFrameTick();
  sAppliedThisDaemon = false;
  sLastDaemonFlip = PortVI_GetFlipCount();
  menuDaemon();
  sAppliedThisDaemon = false;
}

void PortXD_TouchApplyWindowKeys(void* keyInfoPtr) {
  if (keyInfoPtr == nullptr) return;
  auto* k = static_cast<KeyInfoView*>(keyInfoPtr);
  if (sMenuTrg != 0 || sMenuRep != 0 || sMenuOn != 0) {
    k->trg |= sMenuTrg;
    k->rep |= sMenuRep;
    k->on |= sMenuOn;
    // Clear one-shot triggers once applied on this daemon pass.
    if (!sAppliedThisDaemon) {
      sAppliedThisDaemon = true;
    }
  }
}

void PortXD_TouchApplyMetaKeys(void* keyInfoOut, int32_t port) {
  if (keyInfoOut == nullptr || port != 1) return;
  const uint32_t flip = PortVI_GetFlipCount();
  if (flip != sLastDaemonFlip) {
    sLastDaemonFlip = flip;
    if (!PortMenu_Active()) {
      EnsureSlotHook();
      DrainGameEvents();
      PublishState();
    }
  }
  AdvanceMetaCursorSteppers();
  if (sMetaTrg != 0 || sMetaRep != 0 || sMetaOn != 0) {
    auto* k = static_cast<KeyInfoView*>(keyInfoOut);
    k->trg |= sMetaTrg;
    k->rep |= sMetaRep;
    k->on |= sMetaOn;
    sMetaTrg = sMetaRep = sMetaOn = 0;
  }
}

uint32_t PortXD_TouchGsButtons(void) {
  return (sDialogueHeld ? kGsA : 0u) | sGsTrg;
}
uint32_t PortXD_TouchGsChanged(void) { return sGsTrg; }
uint32_t PortXD_TouchGsRepeat(void) { return sGsTrg; }

void PortXD_TouchPtDrawSprite2(int16_t x, int16_t y, int16_t w, int16_t h, uint32_t color, void* ctx, uint16_t key, uint32_t flags, int layer) {
  // Hand cursor sprite 0x214 is drawn at (p.x + 7, p.y + 0x23) after p -= 0x2D.
  if (key == 0x214) {
    sPurifyCursorX = static_cast<int>(x) + 38;
    sPurifyCursorY = static_cast<int>(y) + 10;
    sPurifyCursorFlip = PortVI_GetFlipCount();
  }
  windowDrawSprite2(x, y, w, h, color, ctx, key, flags, layer);
}

void PortXD_TouchSummaryDrawSprite(int16_t x, int16_t y, void* ctx, uint16_t key, uint32_t flags, int32_t layer) {
  const uint32_t flip = PortVI_GetFlipCount();
  if (key == 0xF2) {
    sSummaryMoveHighlightFlip = flip;
    sSummaryMoveHighlightVisRow = std::clamp(static_cast<int>(y) / 44, 0, 4);
  } else if (key == 0xF8 && x == 7 && y == 0x14) {
    sSummaryFiveMoveFlip = flip;
  }
  windowDrawSprite(x, y, ctx, key, flags, layer);
}

} // extern "C"

void PortXD_TouchReliveDrawMarker(uint16_t id, int32_t x, int32_t y, uint32_t color) {
  const uint32_t flip = PortVI_GetFlipCount();
  if (flip != sPurifyMarkerFlip) {
    sPurifyMarkerFlip = flip;
    sPurifyMarkerCount = 0;
  }
  if ((id == 0x294 || id == 0x296) && sPurifyMarkerCount < 12) {
    sPurifyMarkers[sPurifyMarkerCount++] = {true, x, y, flip};
  }
  menuPtSpriteDrawCenterColor(id, x, y, color);
}

extern "C" {

// Wrapped cursor callbacks (zero snapshot edits!)
void PortXD_TouchPokemonCursor(void* vp) {
  auto* w = static_cast<WinWorkLayout*>(vp);
  if (sPartyPendingSlot >= 0 && w != nullptr) {
    const int target = std::clamp(sPartyPendingSlot, 0, 6);
    const bool confirm = sPartyPendingConfirm;
    sPartyPendingSlot = -1;
    sPartyPendingConfirm = false;
    auto* k = static_cast<KeyInfoView*>(windowGetKeyInfo());
    if (k != nullptr) {
      const uint16_t savedRep = k->rep;
      const uint16_t savedOn = k->on;
      const uint16_t dir = (target > w->cursor) ? kKeyDown : kKeyUp;
      for (int guard = 0; guard < 7 && w->cursor != target; guard++) {
        k->rep = dir;
        k->on = dir;
        menuPokemonCursor(vp);
      }
      k->rep = savedRep;
      k->on = savedOn;
      if (w->cursor == target && confirm) {
        sMenuTrgNext |= kKeyA;
      }
    }
    return;
  }
  menuPokemonCursor(vp);
}

int PortXD_TouchPocket2Cursor(void* vp) {
  auto* w = static_cast<WinWorkLayout*>(vp);
  auto* k = static_cast<KeyInfoView*>(windowGetKeyInfo());
  if (w != nullptr && k != nullptr) {
    if (sBagTargetTab >= 0) {
      if (w->cursor == sBagTargetTab || --sBagBudget <= 0) {
        sBagTargetTab = -1;
      } else {
        k->rep |= (sBagTargetTab > w->cursor) ? kKeyRight : kKeyLeft;
      }
    } else if (sBagPendingScrollSteps != 0) {
      k->rep |= (sBagPendingScrollSteps > 0) ? kKeyDown : kKeyUp;
      sBagPendingScrollSteps += (sBagPendingScrollSteps > 0) ? -1 : 1;
    } else if (sBagPendingRow >= 0) {
      const int tab = std::clamp(static_cast<int>(w->cursor), 0, 4);
      const TouchCursorPos cur = cursorBiosGetPos(static_cast<uint16_t>(3 + tab));
      if (cur.y != sBagPendingRow) {
        k->rep |= (sBagPendingRow > cur.y) ? kKeyDown : kKeyUp;
      } else {
        sBagPendingRow = -1;
        if (sBagPendingConfirm) {
          sBagPendingConfirm = false;
          sMenuTrgNext |= kKeyA;
        }
      }
    }
  }
  return menuPocket2Cursor(vp);
}

int PortXD_TouchPocket2ActionCursor(void* vp) {
  return menuPocket2ActionCursor(vp);
}

void PortXD_TouchPokemonStatusCursor(void* vp) {
  auto* w = static_cast<WinWorkLayout*>(vp);
  auto* k = static_cast<KeyInfoView*>(windowGetKeyInfo());
  if (w != nullptr && k != nullptr) {
    const uint32_t flip = PortVI_GetFlipCount();
    const bool inInspect = (sSummaryMoveHighlightFlip != ~0u && (flip - sSummaryMoveHighlightFlip) <= 4);
    if (sSummaryTargetTab >= 0 && !inInspect) {
      if (w->cursor == sSummaryTargetTab || --sSummaryStepBudget <= 0) {
        sSummaryTargetTab = -1;
      } else {
        k->rep |= (sSummaryTargetTab > w->cursor) ? kKeyRight : kKeyLeft;
      }
    } else if (sSummaryTargetVisRow >= 0 && inInspect) {
      if (sSummaryMoveHighlightVisRow == sSummaryTargetVisRow || --sSummaryStepBudget <= 0) {
        const bool reached = (sSummaryMoveHighlightVisRow == sSummaryTargetVisRow);
        sSummaryTargetVisRow = -1;
        if (reached && sSummaryPendingConfirm) {
          sSummaryPendingConfirm = false;
          sMenuTrgNext |= kKeyA;
        }
      } else {
        k->rep |= (sSummaryTargetVisRow > sSummaryMoveHighlightVisRow) ? kKeyDown : kKeyUp;
      }
    }
  }
  menuPokemonStatusCursor(vp);
}

int32_t PortXD_TouchWazaOshieCursor(void* vp) {
  auto* w = static_cast<WinWorkLayout*>(vp);
  auto* k = static_cast<KeyInfoView*>(windowGetKeyInfo());
  if (w != nullptr && k != nullptr) {
    if (sWazaOshiePendingScrollSteps != 0) {
      k->rep |= (sWazaOshiePendingScrollSteps > 0) ? kKeyDown : kKeyUp;
      sWazaOshiePendingScrollSteps += (sWazaOshiePendingScrollSteps > 0) ? -1 : 1;
    } else if (sWazaOshiePendingRow >= 0) {
      if (w->cursor != sWazaOshiePendingRow) {
        k->rep |= (sWazaOshiePendingRow > w->cursor) ? kKeyDown : kKeyUp;
      } else {
        sWazaOshiePendingRow = -1;
        if (sWazaOshiePendingConfirm) {
          sWazaOshiePendingConfirm = false;
          sMenuTrgNext |= kKeyA;
        }
      }
    }
  }
  return menuScriptWazaOshieCursor(vp);
}

int PortXD_TouchShopCursor(void* vp) {
  auto* w = static_cast<WinWorkLayout*>(vp);
  auto* k = static_cast<KeyInfoView*>(windowGetKeyInfo());
  if (w != nullptr && k != nullptr) {
    if (sShopPendingScrollSteps != 0) {
      k->rep |= (sShopPendingScrollSteps > 0) ? kKeyDown : kKeyUp;
      sShopPendingScrollSteps += (sShopPendingScrollSteps > 0) ? -1 : 1;
    } else if (sShopPendingRow >= 0) {
      if (w->cursor != sShopPendingRow) {
        k->rep |= (sShopPendingRow > w->cursor) ? kKeyDown : kKeyUp;
      } else {
        sShopPendingRow = -1;
        if (sShopPendingConfirm) {
          sShopPendingConfirm = false;
          sMenuTrgNext |= kKeyA;
        }
      }
    }
  }
  return menuShopCursor(vp);
}

int32_t PortXD_TouchNameEntryCursor(void* vp) {
  return menuNameEntryCursor(vp);
}

void PortXD_TouchWorldMapCursor(void* vp) {
  menuWorldMapCursor(vp);
}

int32_t PortXD_TouchPdaCursorCtrl(void* vp) {
  auto* w = static_cast<WinWorkLayout*>(vp);
  auto* k = static_cast<KeyInfoView*>(windowGetKeyInfo());
  if (w != nullptr && k != nullptr && sPdaTopPending >= 0) {
    if (w->cursor == sPdaTopPending) {
      sPdaTopPending = -1;
      if (sPdaTopConfirm) {
        sPdaTopConfirm = false;
        sMenuTrgNext |= kKeyA;
      }
    } else {
      k->rep |= (sPdaTopPending > w->cursor) ? kKeyDown : kKeyUp;
    }
  }
  return menuPdaCursorCtrl(vp);
}

int32_t PortXD_TouchPdaMailListCursor(void* vp) {
  auto* w = static_cast<WinWorkLayout*>(vp);
  auto* k = static_cast<KeyInfoView*>(windowGetKeyInfo());
  if (w != nullptr && k != nullptr) {
    if (sPdaListScrollSteps != 0) {
      k->rep |= (sPdaListScrollSteps > 0) ? kKeyDown : kKeyUp;
      sPdaListScrollSteps += (sPdaListScrollSteps > 0) ? -1 : 1;
    } else if (sPdaListPendingRow >= 0) {
      if (w->cursor != sPdaListPendingRow) k->rep |= (sPdaListPendingRow > w->cursor) ? kKeyDown : kKeyUp;
      else {
        sPdaListPendingRow = -1;
        if (sPdaListConfirm) { sPdaListConfirm = false; sMenuTrgNext |= kKeyA; }
      }
    }
  }
  return menuPdaMailListCursorXD(vp);
}

int32_t PortXD_TouchPdaDpmListCursor(void* vp) {
  auto* w = static_cast<WinWorkLayout*>(vp);
  auto* k = static_cast<KeyInfoView*>(windowGetKeyInfo());
  if (w != nullptr && k != nullptr) {
    if (sPdaListScrollSteps != 0) {
      k->rep |= (sPdaListScrollSteps > 0) ? kKeyDown : kKeyUp;
      sPdaListScrollSteps += (sPdaListScrollSteps > 0) ? -1 : 1;
    } else if (sPdaListPendingRow >= 0) {
      if (w->cursor != sPdaListPendingRow) k->rep |= (sPdaListPendingRow > w->cursor) ? kKeyDown : kKeyUp;
      else {
        sPdaListPendingRow = -1;
        if (sPdaListConfirm) { sPdaListConfirm = false; sMenuTrgNext |= kKeyA; }
      }
    }
  }
  return menuPdaDPMListCursor(vp);
}

int32_t PortXD_TouchPdaMemoListCursor(void* vp) {
  auto* w = static_cast<WinWorkLayout*>(vp);
  auto* k = static_cast<KeyInfoView*>(windowGetKeyInfo());
  if (w != nullptr && k != nullptr) {
    if (sPdaListScrollSteps != 0) {
      k->rep |= (sPdaListScrollSteps > 0) ? kKeyDown : kKeyUp;
      sPdaListScrollSteps += (sPdaListScrollSteps > 0) ? -1 : 1;
    } else if (sPdaListPendingRow >= 0) {
      if (w->cursor != sPdaListPendingRow) k->rep |= (sPdaListPendingRow > w->cursor) ? kKeyDown : kKeyUp;
      else {
        sPdaListPendingRow = -1;
        if (sPdaListConfirm) { sPdaListConfirm = false; sMenuTrgNext |= kKeyA; }
      }
    }
  }
  return menuPdaMemoListCursor(vp);
}

void PortXD_TouchSetSettingsActive(int kind) {
  sSettingsKind.store(kind, std::memory_order_relaxed);
  if (kind == 0) {
    std::lock_guard<std::mutex> g(sQueueLock);
    sSettingsQueue.clear();
  }
  PublishState();
}

void PortXD_TouchSetSettingsCancellable(bool cancellable) {
  sSettingsCancel.store(cancellable, std::memory_order_relaxed);
  PublishState();
}

bool PortXD_TouchPollSettingsEvent(int* outType, int64_t* outId, float* outGx, float* outGy, bool* outCancel) {
  std::lock_guard<std::mutex> g(sQueueLock);
  if (sSettingsQueue.empty()) return false;
  const TouchEvent ev = sSettingsQueue.front();
  sSettingsQueue.erase(sSettingsQueue.begin());
  if (outType) *outType = ev.type;
  if (outId) *outId = ev.id;
  if (outGx) *outGx = ev.gx;
  if (outGy) *outGy = ev.gy;
  if (outCancel) *outCancel = ev.cancel;
  return true;
}

} // extern "C"
