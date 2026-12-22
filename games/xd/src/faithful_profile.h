#ifndef XD_FAITHFUL_PROFILE_H
#define XD_FAITHFUL_PROFILE_H
#include <settings.h>
#include <string_view>

namespace xd::faithful {
// Only presentation, sound and device preferences may differ from the console.
inline bool Allowed(std::string_view id) {
  if (id.starts_with("controls.")) return true;
  for (auto prefix : {"keyboard1.", "keyboard2.", "keyboard3.", "keyboard4.",
                      "gamepad1.", "gamepad2.", "gamepad3.", "gamepad4."}) {
    if (id.starts_with(prefix)) return true;
  }
  if (id.starts_with("touch.")) {
    for (auto allowed : {"touch.layout", "touch.show", "touch.size", "touch.opacity", "touch.stick",
                         "touch.haptics", "touch.positions_classic", "touch.positions_sidebars", "touch.positions_few"}) {
      if (id == allowed) return true;
    }
    return false;
  }
  if (id.starts_with("audio.") && id.ends_with("_volume")) return true;
  constexpr std::string_view ids[] = {
    "video.resolution_scale", "video.performance", "video.widescreen",
    "video.movie_fit", "video.widescreen_shape", "video.widescreen_edge_menus", "video.fullscreen",
    "video.borderless_window", "video.frame_rate", "video.frame_pacing",
    "video.anti_aliasing", "video.texture_filtering", "video.graphics_mode",
    "video.fps_counter", "system.disc_path", "system.pause_on_focus_loss",
    "system.background_controller", "system.settings_entry", "system.settings_page_drawn"
  };
  for (auto candidate : ids) if (candidate == id) return true;
  return false;
}
inline void Apply(engine::settings::Registry& reg) {
  using namespace engine::settings;
  for (size_t i = 0; i < reg.Count(); ++i) {
    const auto& def = reg.Get(i);
    if (!Allowed(def.id)) reg.Override(def.id, reg.TextOf(i, def.original));
  }
  reg.Override("touch.ff_button", "false");
  reg.Override("system.discord_presence", "false");
  reg.Override("system.update_check", "false");
  reg.Override("system.settings_entry", "true");
  reg.Override("system.newgame_setup", "false");
}
}
#endif
