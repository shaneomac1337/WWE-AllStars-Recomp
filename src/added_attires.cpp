// Entrances of attires a mod adds to a wrestler.
//
// The launcher appends the attire to the wrestler's CostumesArray, and the select screen and
// the match take it from there. Some entrance levels (Intro_CHR101) pick a part by attire
// number with a Kismet switch that has branches for the game's own attires only. With an added
// one nothing starts, and the game stays on a black screen. So the entrance gets the number of
// the attire the added one was made from.

#include "generated/default/wweallstars_pch.h"

#include <cstdint>
#include <string>

#include <rex/system/kernel_state.h>

#include "added_attires.h"
#include "guest_memory.h"

namespace {

// Roster entry: CostumesArray data and count, elements of 0x2C bytes that start with the model.
constexpr uint32_t kCostumes = 0xD8;
constexpr uint32_t kCostumeCount = 0xDC;
constexpr uint32_t kCostumeSize = 0x2C;
// SD_StringAssetReference: m_AssetName, data and length with terminator.
constexpr uint32_t kAssetName = 0x34;

}  // namespace

// SeqAct_GetAlternateCostumeID, on the attire number it just read from the roster entry.
void WweEntranceAttire(PPCRegister& r11, PPCRegister& r30) {
  using wwe::guest::LoadU32;
  const uint8_t* base = REX_KERNEL_MEMORY()->virtual_membase();
  const uint32_t entry = r30.u32;
  const uint32_t costumes = LoadU32(base, entry + kCostumes);
  if (costumes == 0 || r11.u32 >= LoadU32(base, entry + kCostumeCount)) {
    return;
  }
  const uint32_t model = LoadU32(base, costumes + r11.u32 * kCostumeSize);
  if (model == 0) {
    return;
  }
  const uint32_t text = LoadU32(base, model + kAssetName);
  const uint32_t length = LoadU32(base, model + kAssetName + 4);
  if (text == 0 || length <= 1 || length > 256) {
    return;
  }
  std::u16string name;
  for (uint32_t i = 0; i + 1 < length; ++i) {
    name += char16_t(base[text + i * 2] << 8 | base[text + i * 2 + 1]);
  }
  if (const auto original = wwe::OriginalAttire(name)) {
    r11.u64 = *original;
  }
}
