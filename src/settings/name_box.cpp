#include "settings/name_box.h"

#include <algorithm>
#include <atomic>
#include <memory>
#include <string>

#include <imgui.h>
#include <imgui_internal.h>

#include <rex/input/input_system.h>
#include <rex/kernel/xam/keyboard_prompt.h>
#include <rex/logging.h>
#include <rex/string.h>

#include "settings/game_style.h"
#include "settings/name_box_model.h"

namespace wwe::settings {

namespace {

using namespace style;
using rex::kernel::xam::KeyboardPrompt;
using rex::kernel::xam::KeyboardPromptView;

std::atomic<bool> open = false;

class NameBox final : public KeyboardPromptView {
 public:
  NameBox(rex::input::InputSystem* input, const KeyboardPrompt& prompt)
      : input_(input),
        user_(prompt.user_index < 4 ? prompt.user_index : 0),
        title_(prompt.title.empty() ? "ENTER A NAME" : prompt.title),
        description_(prompt.description == prompt.title ? "" : prompt.description),
        model_(prompt.default_text, prompt.max_length, NowMs()) {
    open = true;
  }
  ~NameBox() override { open = false; }

  std::u16string text() const override { return model_.text(); }

  State Draw(ImGuiIO& io) override {
    // The window sends typed characters only while ImGui asks for text, which its
    // own text fields do and this box has to do itself. ImGui passes on only a
    // change, and still remembers the last box's yes, so the first frame says no.
    const bool wants_text = drawn_ && model_.visible();
    drawn_ = true;
    ImGuiContext& context = *ImGui::GetCurrentContext();
    context.PlatformImeData.WantTextInput = wants_text;
    if (wants_text) context.WantTextInputNextFrame = 1;
    const Frame f = GameFrame();
    switch (model_.Update(ReadInput(io, f), NowMs())) {
      case NameBoxModel::State::kAccepted:
        REXLOG_INFO("name box: accepted, {} characters", model_.text().size());
        return State::kAccepted;
      case NameBoxModel::State::kCancelled:
        REXLOG_INFO("name box: cancelled");
        return State::kCancelled;
      case NameBoxModel::State::kOpen:
        break;
    }
    if (model_.visible()) {
      // Keeps a double click on a letter from toggling fullscreen. Not once answered: the
      // capture would outlast the last frame.
      ImGui::SetNextFrameWantCaptureMouse(true);
      DrawBox(f);
    }
    return State::kOpen;
  }

 private:
  struct Rect {
    float x, y, w, h;
  };

  static constexpr float kLeft = 340, kRight = 940;  // the panel's content

  static Rect KeyRect(int key) {
    if (key < NameBoxModel::kChars) {
      return {kLeft + float(key % NameBoxModel::kColumns) * 60 + 3,
              282 + float(key / NameBoxModel::kColumns) * 54, 54, 48};
    }
    return {kLeft + float(key - NameBoxModel::kChars) * 150 + 3, 282 + 4 * 54.0f, 144, 48};
  }

  NameInput ReadInput(ImGuiIO& io, const Frame& f) const {
    NameInput in;
    rex::input::X_INPUT_STATE state = {};
    if (input_->HeldPadState(user_, &state)) {
      in.pad = {state.gamepad.buttons, state.gamepad.thumb_lx, state.gamepad.thumb_ly};
    }
    // With the keyboard's bound keys: what the game would see without the hold.
    if (input_->HeldState(user_, &state)) {
      const auto pushed = [](int16_t v) {
        return v > PageModel::kStickDeadZone || v < -PageModel::kStickDeadZone;
      };
      in.held = state.gamepad.buttons || pushed(state.gamepad.thumb_lx) ||
                pushed(state.gamepad.thumb_ly);
    }
    in.held |= ImGui::IsKeyDown(ImGuiKey_Enter) || ImGui::IsKeyDown(ImGuiKey_Escape) ||
               ImGui::IsKeyDown(ImGuiKey_Backspace);
    for (ImWchar c : io.InputQueueCharacters) in.typed += char16_t(c);
    in.backspace = ImGui::IsKeyPressed(ImGuiKey_Backspace);
    // Alt+Enter toggles fullscreen. The window reports either Alt as the left one.
    in.enter = !ImGui::IsKeyDown(ImGuiKey_LeftAlt) &&
               (ImGui::IsKeyPressed(ImGuiKey_Enter, false) ||
                ImGui::IsKeyPressed(ImGuiKey_KeypadEnter, false));
    in.escape = ImGui::IsKeyPressed(ImGuiKey_Escape, false);
    if (ImGui::IsMouseClicked(ImGuiMouseButton_Left)) {
      for (int key = 0; key < NameBoxModel::kKeys; ++key) {
        const Rect r = KeyRect(key);
        if (ImGui::IsMouseHoveringRect(f.At(r.x, r.y), f.At(r.x + r.w, r.y + r.h), false)) {
          in.clicked = key;
        }
      }
    }
    return in;
  }

  // Draws text centred on x, shrunk to fit width.
  static void Centred(ImDrawList* draw, const Frame& f, float size, float x, float middle, float width,
                      ImU32 color, const std::string& text) {
    const float natural = TextWidth(heading, size, f, text);
    if (natural > width) size *= width / natural;
    Text(draw, heading, size, f, x - TextWidth(heading, size, f, text) / 2, middle - size * 0.61f,
         color, text);
  }

  void DrawBox(const Frame& f) const {
    ImDrawList* draw = ImGui::GetForegroundDrawList();
    draw->AddRectFilled({0, 0}, f.At(1280, 720), IM_COL32(0, 0, 0, 130));
    const ImVec2 a = f.At(kLeft - 26, 86), b = f.At(kRight + 26, 632);
    draw->AddRectFilledMultiColor(a, b, kPanelTop, kPanelTop, kPanelBottom, kPanelBottom);
    draw->AddRect(a, b, IM_COL32(60, 110, 200, 160), 0, 0, 1.5f * f.scale);

    Centred(draw, f, 38, 640, 122, kRight - kLeft, kWhite, title_);
    Rule(draw, f, kLeft, kRight, 150);
    if (!description_.empty()) {
      const float width = TextWidth(body, 21, f, description_);
      Text(draw, body, width > 600 ? 21 * 600 / width : 21, f,
           640 - std::min(width, 600.0f) / 2, 158, kGrey, description_);
    }

    // The name with a blinking caret, and how much of it is used.
    draw->AddRectFilled(f.At(kLeft + 3, 192), f.At(kRight - 3, 262), kBarIdle);
    draw->AddRect(f.At(kLeft + 3, 192), f.At(kRight - 3, 262), kBarTop, 0, 0, 1.5f * f.scale);
    const std::string name = rex::string::to_utf8(model_.text());
    float size = 42;
    if (const float width = TextWidth(heading, size, f, name); width > 480) size *= 480 / width;
    Text(draw, heading, size, f, kLeft + 20, 227 - size * 0.61f, kGold, name);
    if (NowMs() / 500 % 2 == 0) {
      const float x = kLeft + 23 + TextWidth(heading, size, f, name);
      draw->AddRectFilled(f.At(x, 206), f.At(x + 3, 248), kWhite);
    }
    const std::string count =
        std::to_string(model_.text().size()) + "/" + std::to_string(model_.max_length());
    Text(draw, body, 21, f, kRight - 16 - TextWidth(body, 21, f, count), 214, kGrey, count);

    for (int key = 0; key < NameBoxModel::kKeys; ++key) {
      const Rect r = KeyRect(key);
      const ImVec2 top = f.At(r.x, r.y), bottom = f.At(r.x + r.w, r.y + r.h);
      const bool selected = key == model_.key();
      if (selected) {
        draw->AddRectFilledMultiColor(top, bottom, kBarTop, kBarTop, kBarBottom, kBarBottom);
        draw->AddLine(top, {bottom.x, top.y}, IM_COL32(150, 210, 255, 255), 2 * f.scale);
      } else {
        draw->AddRectFilled(top, bottom, kBarIdle);
      }
      std::string label;
      switch (key) {
        case NameBoxModel::kShift: label = model_.upper() ? "abc" : "ABC"; break;
        case NameBoxModel::kSpace: label = "SPACE"; break;
        case NameBoxModel::kDelete: label = "DELETE"; break;
        case NameBoxModel::kDone: label = "DONE"; break;
        default: label = std::string(1, model_.KeyChar(key)); break;
      }
      const bool off = key == NameBoxModel::kDone && !model_.can_accept();
      Centred(draw, f, 28, r.x + r.w / 2, r.y + r.h / 2, r.w - 8,
              off ? IM_COL32(80, 88, 105, 255) : selected ? kGold : kWhite, label);
    }

    Rule(draw, f, kLeft, kRight, 560);
    const auto hint = [&](float y, const std::string& line) {
      Text(draw, body, 21, f, 640 - TextWidth(body, 21, f, line) / 2, y, kGrey, line);
    };
    hint(570, "A  Select     X  Delete     Y  Space     LB  Case     START  Done     B  Cancel");
    hint(598, "Keyboard: type the name,  ENTER  Done     ESC  Cancel");
  }

  rex::input::InputSystem* input_;
  uint32_t user_;
  std::string title_, description_;
  NameBoxModel model_;
  bool drawn_ = false;
};

}  // namespace

bool NameBoxOpen() { return open; }

void InstallNameBox(rex::input::InputSystem* input) {
  rex::kernel::xam::SetKeyboardPromptView([input](const KeyboardPrompt& prompt) {
    return std::unique_ptr<KeyboardPromptView>(new NameBox(input, prompt));
  });
}

}  // namespace wwe::settings
