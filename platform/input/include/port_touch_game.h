#ifndef PLATFORM_PORT_TOUCH_GAME_H
#define PLATFORM_PORT_TOUCH_GAME_H

#include <stdbool.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef enum PortTouchGameMode {
  PORT_TOUCH_GAME_NONE = 0,
  PORT_TOUCH_GAME_DIALOGUE = 1,
  PORT_TOUCH_GAME_MENU = 2,
  PORT_TOUCH_GAME_PCBOX = 3,
  PORT_TOUCH_GAME_PURIFY = 4,
  PORT_TOUCH_GAME_NAME = 5,
  PORT_TOUCH_GAME_SETTINGS = 6,
  PORT_TOUCH_GAME_MOVIE = 7,
} PortTouchGameMode;

enum {
  PORT_TOUCH_CTL_STICK = 1u << 0,
  PORT_TOUCH_CTL_DPAD  = 1u << 1,
  PORT_TOUCH_CTL_A     = 1u << 2,
  PORT_TOUCH_CTL_B     = 1u << 3,
  PORT_TOUCH_CTL_X     = 1u << 4,
  PORT_TOUCH_CTL_Y     = 1u << 5,
  PORT_TOUCH_CTL_Z     = 1u << 6,
  PORT_TOUCH_CTL_L     = 1u << 7,
  PORT_TOUCH_CTL_R     = 1u << 8,
  PORT_TOUCH_CTL_START = 1u << 9,
  PORT_TOUCH_CTL_C     = 1u << 10,
  PORT_TOUCH_CTL_ALL_GAMEPLAY = 0x7FFu,
  PORT_TOUCH_SCENE_CINEMA = 1u << 30, // FMV / fade / loading: dim utility controls subtly
};

typedef enum PortTouchDirectMode {
  PORT_TOUCH_DIRECT_OFF = 0,
  PORT_TOUCH_DIRECT_SMART = 1,
  PORT_TOUCH_DIRECT_SINGLE = 2,
  PORT_TOUCH_DIRECT_TWOTAP = 3,
} PortTouchDirectMode;

typedef struct PortTouchGameCallbacks {
  int (*query_mode)(bool* cancellable);
  bool (*finger_down)(int64_t id, float gx, float gy);
  bool (*finger_move)(int64_t id, float gx, float gy);
  bool (*finger_up)(int64_t id, float gx, float gy, bool cancel);
  bool (*back_pressed)(void);
  // Returns bitmask of PORT_TOUCH_CTL_* controls relevant to the live game state when smart_hide is enabled.
  // `directEnabled` is true when direct menu touch is active; `menuPadMode` is 0=smart, 1=hide, 2=dim, 3=keep.
  uint32_t (*query_controls)(bool directEnabled, int menuPadMode);
} PortTouchGameCallbacks;

void PortTouchPad_SetGameTouch(const PortTouchGameCallbacks* cb);
void PortTouchPad_Buzz(void);
void PortTouchPad_ShowRipple(float gx, float gy, bool confirm);
int PortTouchPad_DirectMode(void);

#ifdef __cplusplus
}
#endif

#endif
