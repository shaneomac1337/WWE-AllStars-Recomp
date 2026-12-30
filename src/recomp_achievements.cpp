#include "recomp_achievements.h"

#include <rl_achievements.h>

#include <rex/cvar.h>
#include <rex/logging.h>
#include <rex/system/kernel_state.h>

REXCVAR_DECLARE(bool, wwe_cheat_infinite_finishers);
REXCVAR_DECLARE(bool, wwe_cheat_infinite_signatures);
REXCVAR_DECLARE(bool, wwe_cheat_max_health);
REXCVAR_DECLARE(bool, wwe_cheat_weak_enemy);
REXCVAR_DECLARE(bool, wwe_cheat_no_reversal);

namespace wwe::recomp_achievements {

namespace {

void Connect() {
  rl_ach_set_info(nullptr, WWE_VERSION);
  auto& achievements = rex::system::kernel_state()->achievements();
  const auto list = achievements.ListAchievements();
  for (const auto& achievement : list) {
    rl_ach_native_define(achievement.id, achievement.label.c_str(), achievement.description.c_str(),
                         achievement.gamerscore);
  }
  const bool connected = rl_ach_init("x360", nullptr, nullptr) != 0;
  // Kept by RecompLauncher as earned before, so they never count as fresh unlocks.
  for (const auto& achievement : list) {
    if (achievements.IsUnlocked(achievement.id)) rl_ach_native_earlier(achievement.id);
  }
  achievements.RegisterUnlockCallback(
      [](const rex::system::AchievementEvent& event) { rl_ach_native(event.achievement.id); });
  REXLOG_INFO("Recomp Achievements: {} achievements, RecompLauncher {}", list.size(),
              connected ? "connected" : "not connected");
}

bool CheatOn() {
  return REXCVAR_GET(wwe_cheat_infinite_finishers) || REXCVAR_GET(wwe_cheat_infinite_signatures) ||
         REXCVAR_GET(wwe_cheat_max_health) || REXCVAR_GET(wwe_cheat_weak_enemy) ||
         REXCVAR_GET(wwe_cheat_no_reversal);
}

}  // namespace

void OnPresent() {
  static bool started = false, casual = false;
  if (!started) {
    started = true;
    Connect();
  }
  if (!casual && CheatOn()) {
    // For the rest of the session, also when the cheat is turned off again.
    casual = true;
    rl_ach_casual("cheats");
  }
  rl_ach_frame();
}

bool LauncherShowsPopups() { return rl_ach_connected() && rl_ach_quiet_toasts(); }

}  // namespace wwe::recomp_achievements
