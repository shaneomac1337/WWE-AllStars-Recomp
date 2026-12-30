#include "settings/game_style.h"

#include <cfloat>
#include <chrono>
#include <filesystem>
#include <span>

namespace wwe::settings::style {

ImFont* heading = nullptr;
ImFont* body = nullptr;

namespace {

float heading_scale = 1.0f;  // makes the built-in heading font as tall as Impact

// The launcher's fonts (SIL Open Font License, launcher/THIRD-PARTY-NOTICES.txt).
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wc23-extensions"
constexpr unsigned char kAnton[] = {
#embed "../../launcher/src/Launcher.App/Assets/Fonts/Anton-Regular.ttf"
};
constexpr unsigned char kBarlowCondensed[] = {
#embed "../../launcher/src/Launcher.App/Assets/Fonts/BarlowCondensed-Bold.ttf"
};
#pragma clang diagnostic pop

}  // namespace

Frame GameFrame() {
  const ImVec2 size = ImGui::GetIO().DisplaySize;
  return {size.x / 1280.0f, size.y / 720.0f};
}

void Rule(ImDrawList* draw, const Frame& f, float left, float right, float y) {
  const ImU32 clear = IM_COL32(255, 140, 20, 0);
  const ImVec2 a = f.At(left, y), m = f.At((left + right) / 2, y + 3), b = f.At(right, y);
  draw->AddRectFilledMultiColor(a, {m.x, m.y}, clear, kRuleOrange, kRuleOrange, clear);
  draw->AddRectFilledMultiColor({m.x, a.y}, {b.x, m.y}, kRuleOrange, clear, clear, kRuleOrange);
}

static float FontSize(ImFont* font, float size) {
  return font && font == heading ? size * heading_scale : size;
}

void Text(ImDrawList* draw, ImFont* font, float size, const Frame& f, float x, float y, ImU32 color,
          const std::string& text, float wrap) {
  draw->AddText(font ? font : ImGui::GetFont(), FontSize(font, size) * f.scale, f.At(x, y), color, text.c_str(),
                nullptr, wrap * f.scale_x);
}

float TextWidth(ImFont* font, float size, const Frame& f, const std::string& text) {
  font = font ? font : ImGui::GetFont();
  return font->CalcTextSizeA(FontSize(font, size), FLT_MAX, 0, text.c_str()).x * f.scale / f.scale_x;
}

void Arrow(ImDrawList* draw, const Frame& f, float x, float y, bool left) {
  const float w = 12, h = 13;
  const ImVec2 tip = f.At(left ? x : x + w, y);
  const ImVec2 top = f.At(left ? x + w : x, y - h), bottom = f.At(left ? x + w : x, y + h);
  draw->AddTriangleFilled(tip, top, bottom, kGold);
}

uint64_t NowMs() {
  return uint64_t(std::chrono::duration_cast<std::chrono::milliseconds>(
                      std::chrono::steady_clock::now().time_since_epoch())
                      .count());
}

void AddFonts(ImFontAtlas* atlas) {
  // Sizes cover a 1440p window without upscaling the glyphs much.
  constexpr float kHeadingSize = 64.0f, kBodySize = 40.0f;
  const char* heading_file = "C:/Windows/Fonts/impact.ttf";
  const char* body_file = "C:/Windows/Fonts/segoeuib.ttf";
  // Proton has neither font. The built-in ones stand in, from read-only data the atlas must not free.
  const auto add_builtin = [&](std::span<const unsigned char> font, float size, ImFontConfig config) {
    config.FontDataOwnedByAtlas = false;
    return atlas->AddFontFromMemoryTTF(const_cast<unsigned char*>(font.data()), int(font.size()), size,
                                       &config);
  };
  if (std::filesystem::exists(heading_file)) {
    heading = atlas->AddFontFromFileTTF(heading_file, kHeadingSize);
  } else {
    // Anton's capitals are 0.571 of the line and start 0.211 down it; Impact's are 0.648 and 0.179.
    ImFontConfig config;
    heading_scale = 0.648f / 0.571f;
    config.GlyphOffset.y = (0.179f / heading_scale - 0.211f) * kHeadingSize;
    heading = add_builtin(kAnton, kHeadingSize, config);
  }
  if (std::filesystem::exists(body_file)) {
    body = atlas->AddFontFromFileTTF(body_file, kBodySize);
  } else {
    body = add_builtin(kBarlowCondensed, kBodySize, {});
  }
}

}  // namespace wwe::settings::style
