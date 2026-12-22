#ifndef XD_TOUCH_GAME_H
#define XD_TOUCH_GAME_H

#include <stdbool.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

void PortXD_TouchGameInit(void);
void PortXD_TouchMenuDaemon(void);
void PortXD_TouchFrameTick(void);
void PortXD_TouchApplyWindowKeys(void* keyInfoPtr);
void PortXD_TouchApplyMetaKeys(void* keyInfoOut, int32_t port);
uint32_t PortXD_TouchGsButtons(void);
uint32_t PortXD_TouchGsChanged(void);
uint32_t PortXD_TouchGsRepeat(void);
bool PortXD_IsMessageWaiting(void);
bool PortXD_IsPurifyChamberOpen(void);
int PortXD_WideMenuShiftFor(const void* window, const void* sprite);

// Wrapped cursor callbacks (registered via menuData.c COMPILE_DEFINITIONS)
void PortXD_TouchPokemonCursor(void* w);
int PortXD_TouchPocket2Cursor(void* w);
int PortXD_TouchPocket2ActionCursor(void* w);
int PortXD_TouchShopCursor(void* w);
int32_t PortXD_TouchNameEntryCursor(void* w);
void PortXD_TouchWorldMapCursor(void* w);
void PortXD_TouchPokemonStatusCursor(void* w);
int32_t PortXD_TouchWazaOshieCursor(void* w);
int32_t PortXD_TouchPdaCursorCtrl(void* w);
int32_t PortXD_TouchPdaMailListCursor(void* w);
int32_t PortXD_TouchPdaDpmListCursor(void* w);
int32_t PortXD_TouchPdaMemoListCursor(void* w);

// Draw observers for live coordinates in PC Box, Purify Chamber, and Summary
void PortXD_TouchPtDrawSprite2(int16_t x, int16_t y, int16_t w, int16_t h, uint32_t color, void* ctx, uint16_t key, uint32_t flags, int layer);
void PortXD_TouchSummaryDrawSprite(int16_t x, int16_t y, void* ctx, uint16_t key, uint32_t flags, int32_t layer);

// Port Settings menu touch bridge (called from settings_real.inc & settings_menu.cpp)
void PortXD_TouchSetSettingsActive(int kind); // 0 = off, 1 = real bag, 2 = real title, 3 = fallback drawn
bool PortXD_TouchPollSettingsEvent(int* outType, int64_t* outId, float* outGx, float* outGy, bool* outCancel);
void PortXD_TouchSetSettingsCancellable(bool cancellable);

#ifdef __cplusplus
}
// C++ linkage to match menuReliveHall.cpp / menuPocketTool.cpp
void PortXD_TouchReliveDrawMarker(uint16_t id, int32_t x, int32_t y, uint32_t color);
#endif

#endif
