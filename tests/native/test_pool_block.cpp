#include <catch_amalgamated.hpp>

#include "pool_block.h"

using wwe::pool_block::Links;
using wwe::pool_block::Repair;

TEST_CASE("Sane pool links are left alone") {
  CHECK(Repair(0x4D58EB00, 0xA0, {0, 1}) == Links{0, 1});
  CHECK(Repair(0x4D580000, 0xA0, {0, 409}) == Links{0, 409});
  CHECK(Repair(0x4D58EB00, 0xA0, {0x4D580140, 1}) == Links{0x4D580140, 1});
  CHECK(Repair(0x4D580000, 8, {0, 8192}) == Links{0, 8192});
}

TEST_CASE("A pointer written over the count is dropped (GitHub #24)") {
  CHECK(Repair(0x4D58EB00, 0xA0, {0, 0x4D0C0780}) == Links{0, 1});
  CHECK(Repair(0x4D58EB00, 0xA0, {0x4D580140, 0x4D0C0780}) == Links{0x4D580140, 1});
  CHECK(Repair(0x4D58EB00, 0xA0, {0, 410}) == Links{0, 1});
  CHECK(Repair(0x4D58EB00, 0xA0, {0, 0}) == Links{0, 1});
  // A small number too: only the page's first block can stand for a run.
  CHECK(Repair(0x4D58EB00, 0xA0, {0, 200}) == Links{0, 1});
  CHECK(Repair(0x4D580000, 0xA0, {0, 410}) == Links{0, 1});
}

TEST_CASE("A next that is not another block of the page ends the list") {
  CHECK(Repair(0x4D58EB00, 0xA0, {0x4D580144, 1}) == Links{0, 1});
  CHECK(Repair(0x4D58EB00, 0xA0, {0x4D58FFA0, 1}) == Links{0, 1});  // the page's unused tail
  CHECK(Repair(0x4D58EB00, 0xA0, {0x821E2B18, 1}) == Links{0, 1});
  CHECK(Repair(0x4D58EB00, 0xA0, {0x4D58EB00, 1}) == Links{0, 1});
}
