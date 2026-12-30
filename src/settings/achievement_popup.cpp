#include "settings/achievement_popup.h"

#include <algorithm>
#include <deque>
#include <mutex>
#include <string>

#include <imgui.h>
#include <rex/ui/immediate_drawer.h>
#include <rex/ui/overlay/achievement_icon_cache.h>

#include "recomp_achievements.h"
#include "settings/game_style.h"

namespace wwe::settings {

namespace {

using namespace style;

class AchievementPopup : public rex::ui::AchievementNotificationDialog {
 public:
  AchievementPopup(rex::ui::ImGuiDrawer* drawer, rex::ui::ImmediateDrawer* immediate_drawer,
                   rex::Runtime* runtime)
      : AchievementNotificationDialog(drawer), icons_(immediate_drawer, runtime) {
    // Registered only while there is something to show: the app adds it after each Push.
    drawer->RemoveDialog(this);
  }

  void Push(const rex::system::AchievementEvent& event) override {
    if (recomp_achievements::LauncherShowsPopups()) return;
    std::lock_guard lock(mutex_);
    queue_.push_back(event);
  }

  // A paint of its own between two paced game frames makes the next ones late.
  bool PaintsWithGuestFrames() const override { return true; }

 protected:
  void OnDraw(ImGuiIO&) override {
    const uint64_t now = NowMs();
    rex::system::AchievementInfo achievement;
    {
      std::lock_guard lock(mutex_);
      if (shown_since_ && now - shown_since_ >= kShownMs) {
        queue_.pop_front();
        shown_since_ = 0;
      }
      if (queue_.empty()) {
        imgui_drawer()->RemoveDialog(this);
        return;
      }
      // The clock starts at the first draw, so a popup queued during a load is still seen.
      if (!shown_since_) shown_since_ = now;
      achievement = queue_.front().achievement;
    }
    const float age = float(now - shown_since_);
    Draw(achievement, std::clamp(std::min(age / 300.0f, (float(kShownMs) - age) / 500.0f), 0.0f, 1.0f));
  }

 private:
  static constexpr uint64_t kShownMs = 4500;

  void Draw(const rex::system::AchievementInfo& achievement, float alpha) {
    const auto faded = [alpha](ImU32 color) {
      const ImU32 a = ImU32(float(color >> IM_COL32_A_SHIFT) * alpha + 0.5f);
      return (color & ~IM_COL32_A_MASK) | (a << IM_COL32_A_SHIFT);
    };
    const Frame f = GameFrame();
    ImDrawList* draw = ImGui::GetForegroundDrawList();
    constexpr float kWidth = 400, kHeight = 80, kMargin = 30;
    const float x = 1280 - kMargin - kWidth, y = 720 - kMargin - kHeight, right = x + kWidth;
    const ImVec2 a = f.At(x, y), b = f.At(right, y + kHeight);
    draw->AddRectFilledMultiColor(a, b, faded(kPanelTop), faded(kPanelTop), faded(kPanelBottom),
                                  faded(kPanelBottom));
    draw->AddRect(a, b, faded(IM_COL32(60, 110, 200, 160)), 0, 0, 1.5f * f.scale);

    float text = x + 16;
    if (rex::ui::ImmediateTexture* icon = icons_.GetIcon(achievement)) {
      draw->AddImage(reinterpret_cast<ImTextureID>(icon), f.At(x + 10, y + 10), f.At(x + 70, y + 70),
                     {0, 0}, {1, 1}, faded(kWhite));
      text = x + 84;
    }

    const std::string score = std::to_string(achievement.gamerscore) + "G";
    const float score_left = right - 16 - TextWidth(heading, 24, f, score);
    Text(draw, heading, 24, f, score_left, y + 10, faded(kGold), score);
    Text(draw, heading, 20, f, text, y + 12, faded(kGold), "ACHIEVEMENT UNLOCKED");
    const float room = right - 16 - text, width = TextWidth(heading, 26, f, achievement.label);
    const float size = width > room ? 26 * room / width : 26;
    // Middle of the line stays put when a long label shrinks.
    Text(draw, heading, size, f, text, y + 56 - size * 0.61f, faded(kWhite), achievement.label);
  }

  std::mutex mutex_;  // Push comes from guest threads
  std::deque<rex::system::AchievementEvent> queue_;
  uint64_t shown_since_ = 0;  // 0: the front one was not drawn yet
  rex::ui::AchievementIconCache icons_;
};

}  // namespace

std::unique_ptr<rex::ui::AchievementNotificationDialog> CreateAchievementPopup(
    rex::ui::ImGuiDrawer* drawer, rex::ui::ImmediateDrawer* immediate_drawer, rex::Runtime* runtime) {
  if (!drawer || !immediate_drawer || !runtime) return nullptr;
  return std::make_unique<AchievementPopup>(drawer, immediate_drawer, runtime);
}

}  // namespace wwe::settings
