// Bugs in the original game's code. Evidence for each one is in wweallstars_manifest.toml.

#include "generated/default/wweallstars_pch.h"

#include <atomic>
#include <cstdint>
#include <string>
#include <string_view>

#include <fmt/format.h>
#include <rex/hook.h>
#include <rex/logging.h>
#include <rex/system/kernel_state.h>
#include <rex/system/xfile.h>

#include "guest_memory.h"
#include "pool_block.h"

DECLARE_REX_FUNC(sub_82740618);  // flush async loading (inferred from its callers)
DECLARE_REX_FUNC(sub_82628880);  // load a package
DECLARE_REX_FUNC(sub_825C5260);  // open a movie

namespace {

constexpr std::u16string_view kCapSaveName = u"%s%.8X.SAV";

uint32_t AllocateCapSaveName() {
  const uint32_t address =
      REX_KERNEL_MEMORY()->SystemHeapAlloc(uint32_t(kCapSaveName.size() + 1) * 2);
  if (!address) {
    REXLOG_WARN("Create A Superstar: no guest memory for the save name format");
    return 0;
  }
  wwe::guest::StoreU16String(REX_KERNEL_MEMORY()->virtual_membase(), address, kCapSaveName);
  return address;
}

}  // namespace

void WweCapSaveMountName(PPCRegister& r4) {
  static const uint32_t format = AllocateCapSaveName();
  if (format) {
    r4.u64 = format;
  }
}

// GitHub #16: see wweallstars_manifest.toml. r3 is the movie the open returned.
void WweLoaderMovieRetry(PPCRegister& r1, PPCRegister& r13, PPCFPSCRRegister& fpscr, PPCRegister& r3,
                         PPCRegister& r24, PPCRegister& r30, PPCRegister& r31) {
  if (r3.u32) {
    return;
  }
  uint8_t* base = REX_KERNEL_MEMORY()->virtual_membase();
  const auto name = [&](uint32_t offset) {
    const uint32_t chars = wwe::guest::LoadU32(base, r31.u32 + offset);
    return wwe::guest::LoadU32(base, r31.u32 + offset + 4) ? chars : r24.u32;
  };
  PPCContext call{};
  call.r1 = r1;
  call.r13 = r13;
  call.fpscr = fpscr;
  sub_82740618(call, base);
  call.r3.u64 = 0;
  call.r4.u64 = name(0x58);
  call.r5.u64 = 0;
  sub_82628880(call, base);
  call.r3.u64 = r30.u32;
  call.r4.u64 = name(0x78);
  call.r5.u64 = 1;
  call.r6.u64 = 1;
  sub_825C5260(call, base);
  fpscr = call.fpscr;
  r3.u64 = call.r3.u32;
  REXLOG_WARN("Create A Superstar: the loader movie did not open; after a flush and a reload it {}",
              r3.u32 ? "did" : "still did not");
}

// GitHub #24: see wweallstars_manifest.toml. r10 is the free block about to be handed out, r29 its
// size class. The dead object's words are logged: they are the only trace of what wrote into it.
void WwePoolFreeBlock(PPCRegister& r10, PPCRegister& r29) {
  uint8_t* base = REX_KERNEL_MEMORY()->virtual_membase();
  const uint32_t block = r10.u32;
  const uint32_t block_size = wwe::guest::LoadU32(base, r29.u32 + 16);
  const wwe::pool_block::Links links{wwe::guest::LoadU32(base, block),
                                     wwe::guest::LoadU32(base, block + 4)};
  const wwe::pool_block::Links repaired = wwe::pool_block::Repair(block, block_size, links);
  if (repaired == links) {
    return;
  }
  wwe::guest::StoreU32(base, block, repaired.next);
  wwe::guest::StoreU32(base, block + 4, repaired.count);
  static std::atomic<uint32_t> logged{0};
  if (logged.fetch_add(1, std::memory_order_relaxed) >= 32) {
    return;
  }
  std::string words;
  for (uint32_t offset = 0; offset < block_size && offset < 0x100; offset += 4) {
    const uint32_t word = offset == 0   ? links.next
                          : offset == 4 ? links.count
                                        : wwe::guest::LoadU32(base, block + offset);
    words += fmt::format(" {:08X}", word);
  }
  REXLOG_WARN("game memory: a freed {}-byte block at {:08X} was written to; repaired. It held:{}",
              block_size, block, words);
}

// GitHub #16: the disc read of the async file thread, sub_8273AB78(reader, file, -, offset, size,
// destination). With the offset in its 128 KB buffer it copies min(size, buffered) bytes with a
// signed compare, so a negative size becomes a copy of almost 4 GB. Outside the buffer it reads nothing
// and returns 1 (cmpwi r28,0 / ble at 0x8273AC58). A size of 0 does the same in both cases.
DECLARE_REX_FUNC(sub_8273AB78);
REX_HOOK_RAW(sub_8273AB78) {
  if (ctx.r7.s32 >= 0) {
    __imp__sub_8273AB78(ctx, base);
    return;
  }
  // The game passes its file struct by value: the handle is the top half of r4. An offset of -1 means
  // "continue", from the position the reader keeps at +84.
  const uint32_t handle = uint32_t(ctx.r4.u64 >> 32);
  const auto file = REX_KERNEL_OBJECTS()->LookupObject<rex::system::XFile>(handle);
  const int32_t position = int32_t(wwe::guest::LoadU32(base, ctx.r3.u32 + 84));
  REXLOG_WARN("game files: skipped a read of {} bytes at {} from '{}' to {:08X}", ctx.r7.s32,
              ctx.r6.s32 == -1 ? position : ctx.r6.s32, file ? file->path() : "unknown file",
              ctx.r8.u32);
  ctx.r7.s64 = 0;
  __imp__sub_8273AB78(ctx, base);
}
