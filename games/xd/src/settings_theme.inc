// Native overlays share SETTINGS' disc artwork instead of approximating it.
namespace settings_theme {
bool Paint(ImDrawList* dl, xd::theme::Part part, ImVec2 a, ImVec2 b, bool selected, uint8_t alpha) {
  using xd::kit2::Piece;
  using xd::theme::Part;
  const float w = b.x - a.x, h = b.y - a.y;
  const uint32_t sheet = part == Part::Selection ? 0x16C1 : 0x16BD;
  if (!xd::kit2::Texture(sheet).ok) return false;
  auto piece = [&](uint32_t tex, int u, int v, int tw, int th, float x, float y, float dw, float dh, bool fx = false, bool fy = false) {
    xd::kit2::DrawPiece(dl, ImVec2(a.x + x, a.y + y), ImVec2(a.x + x + dw, a.y + y + dh),
                        Piece{tex, u, v, tw, th}, fx, fy, IM_COL32(255, 255, 255, alpha));
  };
  if (part == Part::Selection) {
    const float cap = std::min(h * 0.5f, w * 0.5f);
    piece(sheet, 47, 2, 14, 28, 0, 0, cap, h);
    piece(sheet, 62, 2, 8, 28, cap, 0, w - cap * 2, h);
    piece(sheet, 47, 2, 14, 28, w - cap, 0, cap, h, true);
    const float dot = h * 18.f / 28.f;
    piece(sheet, 1, 1, 18, 18, h * 3.f / 28.f, (h - dot) * 0.5f, dot, dot);
    piece(sheet, 101, 1, 18, 18, h * 3.f / 28.f, (h - dot) * 0.5f, dot, dot);
    return true;
  }
  if (part == Part::Button || part == Part::Value) {
    // These controls use the title settings' oval value and exit sprites.
    const Screen sc{a.x, a.y, 1.f};
    const int index = part == Part::Button ? kOptExit : kOptChoice;
    const ItemPic pic = ItemPicture(kOptMenu, index);
    if (!pic.ok) return false;
    DrawItem(dl, sc, index, 0, 0, w, h, alpha, std::min(h * 0.5f, w * 0.5f));
    if (selected) {
      const uint8_t pulse = static_cast<uint8_t>(kit::Pulse() * alpha / 255);
      if (part == Part::Button) DrawItem(dl, sc, kOptExitCursor, -2, -2, w + 4, h + 4, pulse, std::min(h * 0.5f + 2, w * 0.5f));
      else DrawItem(dl, sc, index, 0, 0, w, h, pulse, std::min(h * 0.5f, w * 0.5f));
    }
    return true;
  }
  // Resizable version of the in-game settings description frame.
  const float scale = std::min({ImGui::GetIO().DisplaySize.y / 480.f, w / 48.f, h / 32.f});
  const float cx = 24.f * scale, cy = 16.f * scale, side = 14.f * scale, edge = 6.f * scale;
  piece(sheet, 152, 166, 8, 8, side, edge, w - side * 2, h - edge * 2);
  piece(sheet, 187, 36, 24, 16, 0, 0, cx, cy);
  piece(sheet, 187, 36, 24, 16, w - cx, 0, cx, cy, true);
  piece(sheet, 187, 36, 24, 16, 0, h - cy, cx, cy, false, true);
  piece(sheet, 187, 36, 24, 16, w - cx, h - cy, cx, cy, true, true);
  piece(sheet, 128, 166, 14, 6, 0, cy, side, h - cy * 2);
  piece(sheet, 128, 166, 14, 6, w - side, cy, side, h - cy * 2);
  piece(sheet, 144, 166, 6, 6, cx, 0, w - cx * 2, edge);
  piece(sheet, 144, 166, 6, 6, cx, h - edge, w - cx * 2, edge);
  return true;
}
bool Label(ImDrawList* dl, ImVec2 a, ImVec2 b, const std::string& text, ImU32 color, float size, bool centered) {
  const UseFont font(1);
  if (GlyphOf('A') == nullptr) return false;
  const float scale = size / std::max(1.f, static_cast<float>(sFontW));
  const float width = std::max(1.f, static_cast<float>(TextWidth(text.c_str())) * scale);
  const float squeeze = std::min(1.f, (b.x - a.x) / width);
  const float x = centered ? a.x + ((b.x - a.x) - width * squeeze) * 0.5f : a.x;
  const float y = a.y + std::max(0.f, ((b.y - a.y) - size) * 0.5f);
  const uint8_t rgba[4] = {static_cast<uint8_t>((color >> IM_COL32_R_SHIFT) & 255), static_cast<uint8_t>((color >> IM_COL32_G_SHIFT) & 255),
                           static_cast<uint8_t>((color >> IM_COL32_B_SHIFT) & 255), static_cast<uint8_t>((color >> IM_COL32_A_SHIFT) & 255)};
  dl->PushClipRect(a, b, true);
  DrawText(dl, Screen{}, x, y, text.c_str(), rgba, squeeze, scale);
  dl->PopClipRect();
  return true;
}
}
