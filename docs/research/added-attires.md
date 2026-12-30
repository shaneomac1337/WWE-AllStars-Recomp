# Added attires

Date 2026-12-30. Issue 17 asks for modded attires beside the originals instead of over them.
This note says how the game holds attires, what the launcher writes and the one change in the
game. **Every guest address here is a TU2 address** (ADR-0022), read in Ghidra
(`WWEAllStarsTU2`) and checked in the running game.

## How the game holds attires

- **The list.** Each `CharacterData_<id>` entry in `CombinedGlobalCharacters` has a
  `CostumesArray` of any length (data `+0xD8`, count `+0xDC`, 0x2C per element). An element holds
  the model reference (`+0x00`), mesh tree (`+0x04`), entrance model (`+0x08`), two animation
  names (`+0x10`, `+0x1C`) and a scale (`+0x28`). The chosen index is at entry `+0x14C`.
- **The packages.** `CHR_<id>_<letter>` for the ring and, for some, `CHR_<id>_<letter>_C` for the
  entrance. The second also names the first, so both names change together in a renamed copy.
- **Unlocking.** X asks `0x82BE6960` for `EIC_<CodeName>_AA<index>`. The rules are in
  `Unlockables.xxx` (`EIC_TheRock_AA1`...) and cover only the original attires; one without a
  rule is unlocked, so X offers an added attire at once.
- **Entrances.** Some entrance levels pick what to show with `SeqAct_GetAlternateCostumeID`
  (`0x82BBF228`) and a switch with one branch per original attire. An index without a branch
  leaves the screen black for good.

## What the launcher writes

`ModAttires.cs` puts each added attire into the combined content under a free letter, both
packages renamed, and `RosterWriter` adds a copy of the original's array element that points at
them. The letter also says which attire it was made from: D, G, J... from A, E, H, K... from B,
F, I, L... from C.

## What the port changes

A hook at `0x82BBF2E0` (`src/added_attires.cpp`) reads the letter from the model's name and gives
the entrance the original's index. The game's own attires keep theirs.

## Checked

- All 69 attires on the disc can be the original of an added one (roster written and read back).
- In the game: Hulk Hogan with one made from A and one from C, and The Rock with one from B, on
  the select screen; the entrances of Hogan's C and The Rock's B; a match with Hogan's C.
- Not checked: Windows, a DLC wrestler, and an added attire on Created Superstars (they have none).
