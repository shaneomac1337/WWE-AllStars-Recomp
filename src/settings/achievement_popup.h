// The achievement popup in the look of the game's own screens (game_style.h),
// bottom right, one at a time.

#pragma once

#include <memory>

#include <rex/ui/overlay/achievement_notification.h>

namespace rex {
class Runtime;
}  // namespace rex

namespace rex::ui {
class ImmediateDrawer;
}  // namespace rex::ui

namespace wwe::settings {

std::unique_ptr<rex::ui::AchievementNotificationDialog> CreateAchievementPopup(
    rex::ui::ImGuiDrawer* drawer, rex::ui::ImmediateDrawer* immediate_drawer, rex::Runtime* runtime);

}  // namespace wwe::settings
