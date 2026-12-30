// The attire an added one was made from, by the letter the launcher gave it.

#include <catch_amalgamated.hpp>

#include "added_attires.h"

using wwe::OriginalAttire;

TEST_CASE("an added attire's letter says which attire it was made from", "[attires]") {
  CHECK(OriginalAttire(u"CHR_101_D.Meshes.CHR_101_D") == 0u);
  CHECK(OriginalAttire(u"CHR_101_E.Meshes.CHR_101_E") == 1u);
  CHECK(OriginalAttire(u"CHR_101_F.Meshes.CHR_101_F") == 2u);
  CHECK(OriginalAttire(u"CHR_219_G.Meshes.CHR_219_G") == 0u);
  CHECK(OriginalAttire(u"CHR_219_Z.Meshes.CHR_219_Z") == 1u);
}

TEST_CASE("the game's own attires and other models keep their number", "[attires]") {
  CHECK_FALSE(OriginalAttire(u"CHR_101_A.Meshes.CHR_101_A"));
  CHECK_FALSE(OriginalAttire(u"CHR_101_C.Meshes.CHR_101_C"));
  CHECK_FALSE(OriginalAttire(u"CHR_101_D_C.Meshes.CHR_101_D_C"));
  CHECK_FALSE(OriginalAttire(u"CHR_Base_Skeleton.Meshes.CHR_Base_Skeleton_Tpose"));
  CHECK_FALSE(OriginalAttire(u"CHR_101_D"));
  CHECK_FALSE(OriginalAttire(u"CHR_101_"));
  CHECK_FALSE(OriginalAttire(u""));
}
