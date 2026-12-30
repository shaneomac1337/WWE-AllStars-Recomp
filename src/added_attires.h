// Attires a mod adds to a wrestler (docs/modding.md, "Added attires").

#pragma once

#include <cstdint>
#include <optional>
#include <string_view>

namespace wwe {

// The attire (0 = A) an added one was made from, by its model's asset name, such as
// u"CHR_101_D.Meshes.CHR_101_D"; nothing for the game's own attires A, B and C. The launcher
// picks the letter so that it says this: D, G, J... are made from A, E, H, K... from B and
// F, I, L... from C (launcher/src/Launcher.Core/ModAttires.cs).
constexpr std::optional<uint32_t> OriginalAttire(std::u16string_view model) {
  constexpr std::u16string_view kPrefix = u"CHR_";
  if (!model.starts_with(kPrefix)) {
    return std::nullopt;
  }
  size_t at = kPrefix.size();
  while (at < model.size() && model[at] >= u'0' && model[at] <= u'9') {
    ++at;
  }
  if (at == kPrefix.size() || at + 2 >= model.size() || model[at] != u'_' ||
      model[at + 2] != u'.' || model[at + 1] < u'D' || model[at + 1] > u'Z') {
    return std::nullopt;
  }
  return uint32_t(model[at + 1] - u'D') % 3;
}

}  // namespace wwe
