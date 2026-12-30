// Recomp Achievements: tells RecompLauncher about unlocks as they happen, so it can show and keep
// them. Does nothing when the game was not started from it (third_party/recomp-achievements).
#pragma once

namespace wwe::recomp_achievements {

// Once per guest Present, on the render thread. The first call connects.
void OnPresent();

// RecompLauncher shows its own popup for each unlock, so ours stays away.
bool LauncherShowsPopups();

}  // namespace wwe::recomp_achievements
