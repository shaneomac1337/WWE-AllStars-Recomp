// The game's pool allocator (0x82411F28 allocates, 0x82411AA0 frees) keeps two words at the start
// of each free block: the next free block and the number of blocks left in this run. A free sets the
// count to 1; a fresh 64 KB page starts with 64 KB / block size. Both are words of a dead object, so
// a write through a stale pointer breaks them. Tests: tests/native/test_pool_block.cpp.

#pragma once

#include <cstdint>

namespace wwe::pool_block {

constexpr uint32_t kPageSize = 0x10000;

struct Links {
  uint32_t next, count;
  bool operator==(const Links&) const = default;
};

// The words the allocator can use safely: the same ones when they are sane. A broken count becomes
// 1 (hand out this block only) and a broken next becomes 0 (end of the page's list); the blocks that
// drop out are lost to the pool, which costs memory but never hands out a wrong address.
constexpr Links Repair(uint32_t block, uint32_t block_size, Links links) {
  const uint32_t blocks = block_size ? kPageSize / block_size : 0;
  // Only a fresh page's first block stands for a run of blocks; every freed block counts 1.
  const bool count_ok = links.count == 1 || (block % kPageSize == 0 && links.count >= 1 &&
                                             links.count <= blocks);
  const uint32_t offset = links.next % kPageSize;
  const bool next_ok = links.next == 0 ||
                       (links.next / kPageSize == block / kPageSize && links.next != block &&
                        blocks && offset % block_size == 0 && offset / block_size < blocks);
  return {next_ok ? links.next : 0, count_ok ? links.count : 1};
}

}  // namespace wwe::pool_block
