#include "faithful_profile.h"
#include "xd_settings.h"
#ifdef NDEBUG
#undef NDEBUG
#endif
#include <cassert>

int main() {
  using namespace engine::settings;
  Registry reg;
  xd_settings::Register(reg);
  assert(reg.ValueText(reg.Find("video.movie_fit")) == "fit");
  reg.ApplyPreset(Preset::Enhanced);
  reg.SetBool("system.discord_presence", true);
  reg.SetBool("system.stream_overlay", true);
  reg.SetInt("video.resolution_scale", 3);
  assert(reg.SetFromText("video.movie_fit", "normal"));
  reg.SetInt("audio.master_volume", 60);
  assert(reg.SetFromText("keyboard1.a", "j"));
  reg.SetFloat("gamepad1.left_stick_deadzone", 0.3f);
  reg.SetBool("cheats.enabled", true);
  xd::faithful::Apply(reg);
  assert(reg.ValueText(reg.Find("gameplay.text_speed")) == "original");
  assert(!reg.Bool("gameplay.fast_forward").Get());
  assert(!reg.Bool("touch.ff_button").Get());
  assert(!reg.Bool("system.newgame_setup").Get());
  assert(!reg.Bool("cheats.enabled").Get());
  assert(reg.ValueText(reg.Find("keyboard1.a")) == "j");
  assert(reg.Float("gamepad1.left_stick_deadzone").Get() == 0.3f);
  assert(!reg.Bool("system.discord_presence").Get());
  assert(!reg.Bool("system.stream_overlay").Get());
  assert(reg.Bool("system.settings_entry").Get());
  assert(reg.Int("video.resolution_scale").Get() == 3);
  assert(reg.ValueText(reg.Find("video.movie_fit")) == "normal");
  assert(reg.Int("audio.master_volume").Get() == 60);
  assert(!xd::faithful::Allowed("cheats.enabled"));
  assert(!xd::faithful::Allowed("x.mods"));
  assert(!xd::faithful::Allowed("touch.ff_button"));
  assert(xd::faithful::Allowed("touch.layout"));
  assert(xd::faithful::Allowed("touch.enabled"));
  assert(xd::faithful::Allowed("touch.smart_hide"));
  assert(xd::faithful::Allowed("touch.direct"));
  assert(xd::faithful::Allowed("touch.menu_pad"));
  assert(reg.ValueText(reg.Find("touch.enabled")) == "on");
  assert(reg.Bool("touch.smart_hide").Get());
  assert(reg.ValueText(reg.Find("touch.direct")) == "smart");
  assert(reg.ValueText(reg.Find("touch.menu_pad")) == "smart");
  // Old Enhanced settings cannot re-enable gameplay changes through presets.
  reg.ApplyPreset(Preset::Enhanced);
  assert(reg.ValueText(reg.Find("gameplay.text_speed")) == "original");
}
