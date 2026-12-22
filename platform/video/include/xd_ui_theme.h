#pragma once

#include <imgui.h>

#include <cstdint>
#include <algorithm>
#include <cmath>
#include <string>

// Disc-independent counterpart of XD's red options backdrop, silver frames,
// charcoal message panels and gold cursor accents. Shared by native PC tools.
namespace xd::theme {
inline ImVec4 Hex(uint32_t rgb, float a = 1.f) {
  return ImVec4(((rgb >> 16) & 255) / 255.f, ((rgb >> 8) & 255) / 255.f, (rgb & 255) / 255.f, a);
}
inline const ImVec4 kGood = Hex(0x98EC98), kWarn = Hex(0xFFD868), kBad = Hex(0xFF9888), kBusy = Hex(0xC8D8F0);
inline const ImVec4 kDim = Hex(0xC0C0C8), kFaint = Hex(0x888890);
inline const ImVec4 kText = Hex(0xF0F0F0);
inline const ImVec4 kAccent = Hex(0xA82430), kAccentHover = Hex(0xD84850), kAccentActive = Hex(0x801820);
inline const ImVec4 kGround = Hex(0x240406), kPanel = Hex(0x141416), kPanelHigh = Hex(0x242426), kLine = Hex(0x808084);
inline const ImVec4 kSoft = Hex(0xC0C0C8), kGold = Hex(0xFFD868);

// The game supplies these from the very same disc sprites and font as SETTINGS.
// Launcher/early-boot UI keeps a matching geometry fallback before the disc opens.
enum class Part { Panel, Title, Selection, Button, Value };
using Artwork = bool (*)(ImDrawList*, Part, ImVec2, ImVec2, bool, uint8_t);
using Lettering = bool (*)(ImDrawList*, ImVec2, ImVec2, const std::string&, ImU32, float, bool);
inline Artwork artwork = nullptr;
inline Lettering lettering = nullptr;
inline void SetArtwork(Artwork paint, Lettering text) { artwork = paint; lettering = text; }

inline void Paint(ImDrawList* dl, Part part, ImVec2 a, ImVec2 b, bool selected = false, uint8_t alpha = 255) {
  if (b.x <= a.x || b.y <= a.y) return;
  if (artwork && artwork(dl, part, a, b, selected, alpha)) return;
  const float h = b.y - a.y;
  const float unit = std::max(0.5f, ImGui::GetIO().DisplaySize.y / 480.f);
  const bool pill = part == Part::Button || part == Part::Value || part == Part::Selection;
  const float radius = pill ? h * 0.5f : 8.f * unit;
  const ImU32 fill = part == Part::Selection ? IM_COL32(150, 20, 24, alpha) : IM_COL32(20, 20, 22, alpha);
  dl->AddRectFilled(a, b, fill, radius);
  dl->AddRect(a, b, IM_COL32(192, 192, 200, alpha), radius, 0, 2.f * unit);
  if (selected) {
    const int pulse = static_cast<int>((0.65 + 0.35 * std::sin(ImGui::GetTime() * 6.28)) * alpha);
    dl->AddRect(ImVec2(a.x - 2.f * unit, a.y - 2.f * unit), ImVec2(b.x + 2.f * unit, b.y + 2.f * unit),
                IM_COL32(240, 240, 240, pulse), radius + 2.f * unit, 0, 2.f * unit);
  }
}
inline void Label(ImDrawList* dl, ImVec2 a, ImVec2 b, const std::string& text, ImU32 col, float size, bool centered = false) {
  if (b.x <= a.x || b.y <= a.y || text.empty()) return;
  if (lettering && lettering(dl, a, b, text, col, size, centered)) return;
  ImFont* font = ImGui::GetFont();
  const ImVec2 measured = font->CalcTextSizeA(size, 1e6f, 0, text.c_str());
  const float fitted = size * std::min(1.f, (b.x - a.x) / std::max(1.f, measured.x));
  const ImVec2 at(centered ? a.x + ((b.x - a.x) - measured.x * fitted / size) * 0.5f : a.x,
                  a.y + std::max(0.f, ((b.y - a.y) - fitted) * 0.5f));
  dl->PushClipRect(a, b, true);
  dl->AddText(font, fitted, ImVec2(at.x + 1, at.y + 1), IM_COL32(0, 0, 0, 190), text.c_str());
  dl->AddText(font, fitted, at, col, text.c_str());
  dl->PopClipRect();
}

inline void Apply(ImGuiStyle& s) {
  s.WindowRounding = 10;
  s.ChildRounding = 10;
  s.FrameRounding = 16;
  s.PopupRounding = 10;
  s.GrabRounding = 8;
  s.TabRounding = 7;
  s.ScrollbarRounding = 8;
  s.WindowBorderSize = 3;
  s.ChildBorderSize = 1;
  s.PopupBorderSize = 2;
  s.FrameBorderSize = 2;
  ImVec4* c = s.Colors;
  c[ImGuiCol_Text] = kText;
  c[ImGuiCol_TextDisabled] = kFaint;
  c[ImGuiCol_WindowBg] = kPanel;
  c[ImGuiCol_ChildBg] = kPanel;
  c[ImGuiCol_PopupBg] = Hex(0x141416);
  c[ImGuiCol_TitleBg] = Hex(0x080808);
  c[ImGuiCol_TitleBgActive] = Hex(0x080808);
  c[ImGuiCol_TitleBgCollapsed] = Hex(0x080808);
  c[ImGuiCol_Border] = kSoft;
  c[ImGuiCol_FrameBg] = Hex(0x202022);
  c[ImGuiCol_FrameBgHovered] = Hex(0x38383C);
  c[ImGuiCol_FrameBgActive] = Hex(0x501014);
  c[ImGuiCol_Button] = Hex(0x101010);
  c[ImGuiCol_ButtonHovered] = Hex(0x303034);
  c[ImGuiCol_ButtonActive] = Hex(0x501014);
  c[ImGuiCol_Header] = Hex(0x501014);
  c[ImGuiCol_HeaderHovered] = Hex(0x78141C);
  c[ImGuiCol_HeaderActive] = Hex(0x961418);
  c[ImGuiCol_CheckMark] = Hex(0xFFD868);
  c[ImGuiCol_SliderGrab] = Hex(0x3078F8);
  c[ImGuiCol_SliderGrabActive] = kGold;
  c[ImGuiCol_Tab] = Hex(0x18181A);
  c[ImGuiCol_TabHovered] = Hex(0x681018);
  c[ImGuiCol_TabSelected] = Hex(0x681018);
  c[ImGuiCol_TabSelectedOverline] = kAccentHover;
  c[ImGuiCol_TabDimmed] = Hex(0x18181A);
  c[ImGuiCol_TabDimmedSelected] = Hex(0x343438);
  c[ImGuiCol_TableHeaderBg] = Hex(0x242426);
  c[ImGuiCol_TableRowBg] = Hex(0x141416, 0.0f);
  c[ImGuiCol_TableRowBgAlt] = Hex(0xFFFFFF, 0.025f);
  c[ImGuiCol_TableBorderLight] = Hex(0x505054);
  c[ImGuiCol_TableBorderStrong] = kLine;
  c[ImGuiCol_Separator] = kLine;
  c[ImGuiCol_SeparatorHovered] = kAccent;
  c[ImGuiCol_ScrollbarBg] = Hex(0x000000, 0.0f);
  c[ImGuiCol_ScrollbarGrab] = Hex(0x606064);
  c[ImGuiCol_ScrollbarGrabHovered] = Hex(0x88888C);
  c[ImGuiCol_ScrollbarGrabActive] = Hex(0xC0C0C8);
  c[ImGuiCol_PlotHistogram] = kAccent;
  c[ImGuiCol_ModalWindowDimBg] = Hex(0x000000, 0.65f);
  c[ImGuiCol_BorderShadow] = Hex(0x000000, 0.5f);
  c[ImGuiCol_MenuBarBg] = Hex(0x080808);
  c[ImGuiCol_SeparatorActive] = kAccentHover;
  c[ImGuiCol_ResizeGrip] = Hex(0xC0C0C8, 0.25f);
  c[ImGuiCol_ResizeGripHovered] = kSoft;
  c[ImGuiCol_ResizeGripActive] = kGold;
  c[ImGuiCol_TabDimmedSelectedOverline] = kDim;
  c[ImGuiCol_PlotLines] = kDim;
  c[ImGuiCol_PlotLinesHovered] = kGold;
  c[ImGuiCol_PlotHistogramHovered] = kGold;
  c[ImGuiCol_DragDropTarget] = kGold;
  c[ImGuiCol_NavCursor] = kGold;
  c[ImGuiCol_TextSelectedBg] = Hex(0x961418, 0.65f);
}

// Overlay tools restore the host style, including on collapsed-window returns.
class Scope {
  ImGuiStyle previous_;
public:
  Scope() : previous_(ImGui::GetStyle()) { Apply(ImGui::GetStyle()); }
  ~Scope() { ImGui::GetStyle() = previous_; }
  Scope(const Scope&) = delete;
  Scope& operator=(const Scope&) = delete;
};
}
