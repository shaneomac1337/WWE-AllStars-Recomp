// 100 save slots for Created Superstars instead of 15 (evidence in
// docs/research/superstar-slots.md).
//
// The game keeps one record per slot in the slot manager [0x836FBD54]: 19 pointers at
// +0x14, 0-14 for the saved superstars and 15-18 for the four players of an online match.
// +0x60..+0x73 holds other fields, and the object ends at +0x74. The constructor hook puts
// the manager in a larger block, so the pointers of the extra slots start right behind it,
// at index 24, and the game's own "manager + 0x14 + index * 4" reaches them. Indices 19-23
// are never handed out.
//
// Slots 0-18 stay with the game's code. Each function below runs the original first and
// adds the extra slots. Three loops and five range checks inside longer functions have
// midasm hooks instead, and so has the start-up listing, whose buffer had room for 15.
//
// A superstar is a save of its own, found by name. Nothing about the slot is saved, so the
// saves stay compatible: a build without this loads 15 of them and leaves the rest alone.

#include "generated/default/wweallstars_pch.h"

#include <algorithm>
#include <cstdint>
#include <string>
#include <utility>
#include <vector>

#include <rex/hook.h>
#include <rex/system/kernel_state.h>

#include "guest_memory.h"

DECLARE_REX_FUNC(sub_82924048);  // allocate(size)
DECLARE_REX_FUNC(sub_825F9890);  // free(block)
DECLARE_REX_FUNC(sub_826177A8);  // unroot(record), lets the garbage collector have it
DECLARE_REX_FUNC(sub_82B07FA8);  // new empty record
DECLARE_REX_FUNC(sub_82B0FDD8);  // clear(record)
DECLARE_REX_FUNC(sub_82B0F1F0);  // drop the record's cached files(record, 1, 1)
DECLARE_REX_FUNC(sub_82B11990);  // copy(to, from)
DECLARE_REX_FUNC(sub_82B0E5F8);  // set name(record, string)
DECLARE_REX_FUNC(sub_82410210);  // wide compare, any case
DECLARE_REX_FUNC(sub_8243DB30);  // wide compare, exact
DECLARE_REX_FUNC(sub_83234898);  // the empty string
DECLARE_REX_FUNC(sub_8290C478);  // new array element(size, array)
DECLARE_REX_FUNC(sub_824EB978);  // new array element(size, array)
DECLARE_REX_FUNC(sub_824135E0);  // copy string(to, from)

DECLARE_REX_FUNC(sub_82B07A70);
DECLARE_REX_FUNC(sub_82B07AF0);
DECLARE_REX_FUNC(sub_82B07B70);
DECLARE_REX_FUNC(sub_82B07BF8);
DECLARE_REX_FUNC(sub_82B07C40);
DECLARE_REX_FUNC(sub_82B07C70);
DECLARE_REX_FUNC(sub_82B07CB0);
DECLARE_REX_FUNC(sub_82B07EC8);
DECLARE_REX_FUNC(sub_82B08048);
DECLARE_REX_FUNC(sub_82B08128);
DECLARE_REX_FUNC(sub_82B08350);
DECLARE_REX_FUNC(sub_82B084B8);
DECLARE_REX_FUNC(sub_82B08AD8);
DECLARE_REX_FUNC(sub_82B08C50);

namespace {

using wwe::guest::LoadU32;
using wwe::guest::StoreU32;

constexpr uint32_t kGameSaved = 15;     // slots 0-14
constexpr uint32_t kOnline = 4;         // slots 15-18
constexpr uint32_t kManagerSize = 0x74;
constexpr uint32_t kPointers = 0x14;
constexpr uint32_t kFirstExtra = (kManagerSize - kPointers) / 4;
constexpr uint32_t kTotalSaved = 100;
constexpr uint32_t kExtra = kTotalSaved - kGameSaved;
constexpr uint32_t kEndExtra = kFirstExtra + kExtra;
static_assert(kFirstExtra == 24 && kFirstExtra >= kGameSaved + kOnline);

// The start-up listing also returns the game's own saves (GameTrackedStats, STORY).
constexpr uint32_t kExtraListed = kExtra + 8;

// Record fields.
constexpr uint32_t kName = 0x34;        // string: data, length with terminator, capacity
constexpr uint32_t kNameLength = 0x38;
constexpr uint32_t kNameKey = 0x40;     // the name as an engine name, 8 bytes
constexpr uint32_t kReady = 0x80;
constexpr uint32_t kSeen = 0x84;
constexpr uint32_t kId = 0x88;
constexpr uint32_t kFlags = 0x8C;
constexpr uint32_t kDamaged = 0x80000000;

// The manager whose block has the extra slots, 0 while there is none.
uint32_t g_manager = 0;

bool IsExtra(uint32_t slot) { return g_manager != 0 && slot >= kFirstExtra && slot < kEndExtra; }

uint32_t Record(const uint8_t* base, uint32_t slot) {
  return LoadU32(base, g_manager + kPointers + slot * 4);
}

bool HasName(const uint8_t* base, uint32_t record) {
  return LoadU32(base, record + kNameLength) > 1;
}

// Calls a guest function and returns r3. The caller's volatile registers are lost, as after
// any call.
template <typename... Args>
uint32_t Call(PPCContext& ctx, uint8_t* base, void (*function)(PPCContext&, uint8_t*),
              Args... args) {
  PPCRegister* const registers[] = {&ctx.r3, &ctx.r4, &ctx.r5, &ctx.r6};
  size_t i = 0;
  ((registers[i++]->u64 = uint64_t(args)), ...);
  function(ctx, base);
  return ctx.r3.u32;
}

// First extra slot whose record passes `test`, or -1.
template <typename Test>
int64_t FindExtra(const uint8_t* base, uint32_t manager, Test test) {
  if (g_manager == 0 || manager != g_manager) {
    return -1;
  }
  for (uint32_t slot = kFirstExtra; slot < kEndExtra; ++slot) {
    const uint32_t record = Record(base, slot);
    if (record != 0 && test(record)) {
      return slot;
    }
  }
  return -1;
}

// Whether the menus may offer the record.
bool IsUsable(const uint8_t* base, uint32_t record) {
  return record != 0 && LoadU32(base, record + kReady) != 0 &&
         (LoadU32(base, record + kFlags) & kDamaged) == 0;
}

// The saved slots in order: 0-14, then the extra ones.
uint32_t NextSlot(uint32_t slot) { return slot + 1 == kGameSaved ? kFirstExtra : slot + 1; }

// The slot as far from the last saved slot as `slot` is from the first.
uint32_t MirroredSlot(uint32_t slot) {
  const uint32_t place = slot < kGameSaved ? slot : slot - kFirstExtra + kGameSaved;
  const uint32_t mirrored = kTotalSaved - 1 - place;
  return mirrored < kGameSaved ? mirrored : mirrored - kGameSaved + kFirstExtra;
}

std::u16string UpperName(const uint8_t* base, uint32_t record) {
  const uint32_t length = LoadU32(base, record + kNameLength);
  const uint8_t* text = base + LoadU32(base, record + kName);
  std::u16string name;
  for (uint32_t i = 0; i + 1 < length; ++i) {
    const char16_t ch = char16_t(text[i * 2] << 8 | text[i * 2 + 1]);
    name += ch >= u'a' && ch <= u'z' ? char16_t(ch - 32) : ch;
  }
  return name;
}

// Puts the saved superstars in A to Z order, the empty records last. Every list shows them
// in slot order, and they load in the order of their file names, which are hashes.
void SortByName(uint8_t* base) {
  std::vector<uint32_t> slots;
  std::vector<std::pair<std::u16string, uint32_t>> used;
  std::vector<uint32_t> records;
  for (uint32_t slot = 0; slot < kEndExtra; slot = NextSlot(slot)) {
    const uint32_t record = Record(base, slot);
    if (record == 0) {
      continue;
    }
    slots.push_back(slot);
    if (HasName(base, record)) {
      used.emplace_back(UpperName(base, record), record);
    } else {
      records.push_back(record);
    }
  }
  std::ranges::stable_sort(used, {}, &std::pair<std::u16string, uint32_t>::first);
  for (size_t i = 0; i < slots.size(); ++i) {
    StoreU32(base, g_manager + kPointers + slots[i] * 4,
             i < used.size() ? used[i].second : records[i - used.size()]);
  }
}

// Moves a loop over the saved slots 0-14 on to the extra ones. Runs at its closing
// "cmpwi slot,15" and returns true to go round again.
bool NextSavedSlot(PPCRegister& slot) {
  if (g_manager != 0 && slot.u32 == kGameSaved) {
    slot.u64 = kFirstExtra;
  }
  return IsExtra(slot.u32);
}

}  // namespace

// Constructor(block of 0x74 bytes). Every caller keeps the returned pointer.
REX_HOOK_RAW(sub_82B08350) {
  const uint32_t block = ctx.r3.u32;
  const uint32_t larger = Call(ctx, base, sub_82924048, kManagerSize + kExtra * 4);
  if (larger == 0) {
    ctx.r3.u64 = block;
    __imp__sub_82B08350(ctx, base);
    return;
  }
  for (uint32_t i = 0; i < kExtra; ++i) {
    StoreU32(base, larger + kManagerSize + i * 4, 0);
  }
  ctx.r3.u64 = larger;
  __imp__sub_82B08350(ctx, base);
  for (uint32_t i = 0; i < kExtra; ++i) {
    StoreU32(base, larger + kManagerSize + i * 4, Call(ctx, base, sub_82B07FA8, larger));
  }
  g_manager = larger;
  Call(ctx, base, sub_825F9890, block);
  ctx.r3.u64 = larger;
}

// Destructor(manager).
REX_HOOK_RAW(sub_82B07EC8) {
  const uint32_t manager = ctx.r3.u32;
  if (g_manager != 0 && manager == g_manager) {
    for (uint32_t slot = kFirstExtra; slot < kEndExtra; ++slot) {
      if (const uint32_t record = Record(base, slot)) {
        Call(ctx, base, sub_826177A8, record);
      }
    }
    g_manager = 0;
  }
  ctx.r3.u64 = manager;
  __imp__sub_82B07EC8(ctx, base);
}

// First free slot(manager), -1 when all are used.
REX_HOOK_RAW(sub_82B07A70) {
  const uint32_t manager = ctx.r3.u32;
  __imp__sub_82B07A70(ctx, base);
  if (ctx.r3.s32 < 0) {
    ctx.r3.s64 = FindExtra(base, manager, [&](uint32_t record) {
      return !HasName(base, record) && LoadU32(base, record + kId) == 0;
    });
  }
}

// Clears every slot(manager): the player signed out or the storage went away.
REX_HOOK_RAW(sub_82B07AF0) {
  const uint32_t manager = ctx.r3.u32;
  __imp__sub_82B07AF0(ctx, base);
  FindExtra(base, manager, [&](uint32_t record) {
    if (HasName(base, record)) {
      Call(ctx, base, sub_82B0F1F0, record, 1u, 1u);
    }
    Call(ctx, base, sub_82B0FDD8, record);
    return false;
  });
}

// Copies the given record over the slot with the same id(manager, record).
REX_HOOK_RAW(sub_82B07B70) {
  const uint32_t manager = ctx.r3.u32;
  const uint32_t source = ctx.r4.u32;
  const uint32_t id = LoadU32(base, source + kId);
  for (uint32_t slot = 0; slot < kGameSaved + kOnline; ++slot) {
    const uint32_t record = LoadU32(base, manager + kPointers + slot * 4);
    if (record != 0 && LoadU32(base, record + kId) == id) {
      __imp__sub_82B07B70(ctx, base);
      return;
    }
  }
  const int64_t slot = FindExtra(
      base, manager, [&](uint32_t record) { return LoadU32(base, record + kId) == id; });
  if (slot >= 0) {
    Call(ctx, base, sub_82B11990, Record(base, uint32_t(slot)), source);
  }
}

// Record of a slot(manager, slot), 0 when out of range.
REX_HOOK_RAW(sub_82B07BF8) {
  if (IsExtra(ctx.r4.u32) && ctx.r3.u32 == g_manager) {
    ctx.r3.u64 = Record(base, ctx.r4.u32);
    return;
  }
  __imp__sub_82B07BF8(ctx, base);
}

// Sets +0x84(manager, slot, value).
REX_HOOK_RAW(sub_82B07C40) {
  if (IsExtra(ctx.r4.u32) && ctx.r3.u32 == g_manager) {
    if (const uint32_t record = Record(base, ctx.r4.u32)) {
      StoreU32(base, record + kSeen, ctx.r5.u32);
    }
    return;
  }
  __imp__sub_82B07C40(ctx, base);
}

// Whether +0x84 is set(manager, slot).
REX_HOOK_RAW(sub_82B07C70) {
  if (IsExtra(ctx.r4.u32) && ctx.r3.u32 == g_manager) {
    const uint32_t record = Record(base, ctx.r4.u32);
    ctx.r3.u64 = record != 0 && LoadU32(base, record + kSeen) != 0;
    return;
  }
  __imp__sub_82B07C70(ctx, base);
}

// Sets +0x80(manager, slot, value).
REX_HOOK_RAW(sub_82B07CB0) {
  if (IsExtra(ctx.r4.u32) && ctx.r3.u32 == g_manager) {
    if (const uint32_t record = Record(base, ctx.r4.u32)) {
      StoreU32(base, record + kReady, ctx.r5.u32);
    }
    return;
  }
  __imp__sub_82B07CB0(ctx, base);
}

// Slot of a name(manager, text, exact case), -1 when there is none.
REX_HOOK_RAW(sub_82B08048) {
  const uint32_t manager = ctx.r3.u32;
  const uint32_t text = ctx.r4.u32;
  const auto compare = ctx.r5.u32 != 0 ? sub_8243DB30 : sub_82410210;
  __imp__sub_82B08048(ctx, base);
  if (ctx.r3.s32 >= 0 || text == 0 || (base[text] == 0 && base[text + 1] == 0)) {
    return;
  }
  const int64_t slot = FindExtra(base, manager, [&](uint32_t record) {
    return HasName(base, record) &&
           Call(ctx, base, compare, LoadU32(base, record + kName), text) == 0;
  });
  ctx.r3.s64 = slot;
}

// Slot of an id(manager, id), -1 when there is none.
REX_HOOK_RAW(sub_82B08128) {
  const uint32_t manager = ctx.r3.u32;
  const uint32_t id = ctx.r4.u32;
  __imp__sub_82B08128(ctx, base);
  if (ctx.r3.s32 < 0 && id != 0) {
    ctx.r3.s64 = FindExtra(
        base, manager, [&](uint32_t record) { return LoadU32(base, record + kId) == id; });
  }
}

// Slot of an engine name(manager, name, by name key). The one caller, 0x825D51E8, passes 1.
REX_HOOK_RAW(sub_82B084B8) {
  const uint32_t manager = ctx.r3.u32;
  const uint32_t index = LoadU32(base, ctx.r4.u32);
  const uint32_t number = LoadU32(base, ctx.r4.u32 + 4);
  const bool by_key = ctx.r5.u32 != 0;
  __imp__sub_82B084B8(ctx, base);
  if (ctx.r3.s32 < 0 && by_key && (index != 0 || number != 0)) {
    ctx.r3.s64 = FindExtra(base, manager, [&](uint32_t record) {
      return LoadU32(base, record + kNameKey) == index &&
             LoadU32(base, record + kNameKey + 4) == number;
    });
  }
}

// Lists the usable superstars(manager, names, slots, online) and returns how many. The
// original also takes the name off a slot that has one but isn't usable.
REX_HOOK_RAW(sub_82B08AD8) {
  const uint32_t manager = ctx.r3.u32;
  const uint32_t names = ctx.r4.u32;
  const uint32_t slots = ctx.r5.u32;
  const bool online = ctx.r6.u32 != 0;
  __imp__sub_82B08AD8(ctx, base);
  if (online || g_manager == 0 || manager != g_manager) {
    return;
  }
  for (uint32_t slot = kFirstExtra; slot < kEndExtra; ++slot) {
    const uint32_t record = Record(base, slot);
    if (record == 0 || !HasName(base, record)) {
      continue;
    }
    if (!IsUsable(base, record)) {
      const uint32_t empty = Call(ctx, base, sub_83234898);
      Call(ctx, base, sub_82B0E5F8, record, empty);
      continue;
    }
    if (const uint32_t name = Call(ctx, base, sub_8290C478, 12u, names)) {
      Call(ctx, base, sub_824135E0, name, record + kName);
    }
    if (const uint32_t entry = Call(ctx, base, sub_824EB978, 4u, slots)) {
      StoreU32(base, entry, slot);
    }
  }
  ctx.r3.u64 = LoadU32(base, names + 4);
}

// Loads the saved superstars(manager + 4) at start-up and when the storage comes back. Nobody
// has picked one by slot at that point, so the slots can still change places.
REX_HOOK_RAW(sub_82B08C50) {
  const uint32_t manager = ctx.r3.u32 - 4;
  __imp__sub_82B08C50(ctx, base);
  if (g_manager != 0 && manager == g_manager) {
    SortByName(base);
  }
}

// The Edit, Copy and Delete list, "cmpwi r30,15".
bool WweSuperstarMenuLoop(PPCRegister& r30) { return NextSavedSlot(r30); }

// The menu puts what it gets first at the bottom, so it gets the slots from the last to the
// first and shows them in slot order. Runs where the loop asks for the record.
void WweSuperstarMenuSlot(PPCRegister& r4) {
  if (g_manager != 0) {
    r4.u64 = MirroredSlot(r4.u32);
  }
}

// The menu's scroll bar takes the highest number it gets as the length of the list, so count
// the listed superstars. The menu finds the chosen one by name, not by this number.
void WweSuperstarMenuNumber(PPCRegister& r11, PPCRegister& r30) {
  if (g_manager == 0) {
    return;
  }
  const uint8_t* base = REX_KERNEL_MEMORY()->virtual_membase();
  uint32_t number = 0;
  for (uint32_t slot = 0; slot != r30.u32; slot = NextSlot(slot)) {
    number += IsUsable(base, Record(base, MirroredSlot(slot)));
  }
  r11.u64 = number;
}

// The list of names in use, "cmpwi r29,15".
bool WweSuperstarNamesLoop(PPCRegister& r29) { return NextSavedSlot(r29); }

// Sending the chosen superstar to an online match, "cmpwi r30,15".
bool WweSuperstarSendLoop(PPCRegister& r30) { return NextSavedSlot(r30); }

// Start-up load: "cmpwi r3,15" on the free slot it got.
bool WweSuperstarLoadSlot(PPCRegister& r3) { return IsExtra(r3.u32); }

// Putting a superstar in a match: "cmpwi r30,15" on the chosen slot.
bool WweSuperstarMatchSlot(PPCRegister& r30) { return IsExtra(r30.u32); }

// Deleting, storing and looking up a superstar by name: "cmpwi r3,19" on the slot found.
bool WweSuperstarDeleteSlot(PPCRegister& r3) { return IsExtra(r3.u32); }
bool WweSuperstarStoreSlot(PPCRegister& r3) { return IsExtra(r3.u32); }
bool WweSuperstarNamedSlot(PPCRegister& r3) { return IsExtra(r3.u32); }

// Room in the saves listing, counted in saves of 308 bytes on the guest stack.
void WweSaveListingSize(PPCRegister& r29) { r29.u64 = r29.u32 + kExtraListed; }
