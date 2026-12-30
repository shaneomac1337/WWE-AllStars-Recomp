// The look of the port's own screens over the game (PC SETTINGS, the name box),
// after the game's OPTIONS screens: its fonts, colours and 1280x720 frame.

#pragma once

#include <cstdint>
#include <string>

#include <imgui.h>

namespace wwe::settings::style {

extern ImFont* heading;  // bold condensed, for titles and rows
extern ImFont* body;     // for help lines

// Adds the fonts (Impact for headings, Segoe UI Bold for help text, or the
// launcher's fonts where they are missing, as under Proton). Call from OnConfigureFonts.
void AddFonts(ImFontAtlas* atlas);

// Colours sampled from the game's OPTIONS and SOUND screens.
inline constexpr ImU32 kWhite = IM_COL32(255, 255, 255, 255);
inline constexpr ImU32 kGold = IM_COL32(250, 200, 40, 255);
inline constexpr ImU32 kGrey = IM_COL32(140, 152, 175, 255);
inline constexpr ImU32 kPanelTop = IM_COL32(6, 16, 48, 255), kPanelBottom = IM_COL32(2, 6, 22, 255);
inline constexpr ImU32 kBarTop = IM_COL32(40, 120, 230, 245), kBarBottom = IM_COL32(10, 55, 150, 245);
inline constexpr ImU32 kBarIdle = IM_COL32(14, 32, 78, 205);
inline constexpr ImU32 kRuleOrange = IM_COL32(255, 140, 20, 255);

// Maps the game's 1280x720 frame into the window the way Native shows the
// game: stretched to fill it (at 16:9 that is a plain scale). x follows the
// width, y and text sizes follow the height, so text keeps its shape.
struct Frame {
  float scale_x;
  float scale;  // vertical, and for text
  ImVec2 At(float x, float y) const { return {x * scale_x, y * scale}; }
};

Frame GameFrame();

// The gold-orange rule under the game's titles: bright in the middle, fading out.
void Rule(ImDrawList* draw, const Frame& f, float left, float right, float y);

void Text(ImDrawList* draw, ImFont* font, float size, const Frame& f, float x, float y, ImU32 color,
          const std::string& text, float wrap = 0);

// Width of text drawn with Text, in frame x units.
float TextWidth(ImFont* font, float size, const Frame& f, const std::string& text);

void Arrow(ImDrawList* draw, const Frame& f, float x, float y, bool left);

uint64_t NowMs();

}  // namespace wwe::settings::style
