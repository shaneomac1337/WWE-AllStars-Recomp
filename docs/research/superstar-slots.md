# 100 slots for Created Superstars

Date 2026-12-30. Issue 19 asks for more than the 15 superstars Create a Superstar can save.
This note says where the 15 comes from and how `src/superstar_slots.cpp` raises it to 100.
**Every guest address here is a TU2 address** (ADR-0022). Everything was read in Ghidra
(`WWEAllStarsTU2`) and in the decompiled menu movies, then run in the game.

## Where the limit is

- **The slot manager.** `[0x836FBD54]`, 0x74 bytes, built by `0x82B08350`. It holds 19 record
  pointers at `+0x14`: slots 0-14 are the saved superstars, 15-18 the four players of an
  online match. `+0x60`-`+0x73` holds other fields, so the array can't simply grow.
- **A record.** `+0x34` name (string), `+0x40` name as an engine name, `+0x80` ready, `+0x84`
  seen, `+0x88` id (a hash of the name), `+0x8C` flags (`0x80000000`: damaged save).
- **The saves have no slot number.** Each superstar is a save of its own, `CAP_SAVE_<id>.SAV`.
  The start-up load `0x82B08C50` lists them and puts each in the first free slot.
- **The menus have no limit.** The Create menu (`UI_SHELL_1fe6f`) and the select screen
  (`UI_SHELL_c04b`) build their lists from what the game sends, and use names.

## What the port changes

The manager moves to a larger block. The pointers of 85 more slots start right behind it, at
index 24, so the game's own "manager + 0x14 + index * 4" reaches them. Slots 0-18 stay with the
game's code.

| Where | What |
|---|---|
| `0x82B08350`, `0x82B07EC8` | build and free the extra records |
| `0x82B07A70`, `7AF0`, `7B70`, `7BF8`, `7C40`, `7C70`, `7CB0`, `0x82B08048`, `8128`, `84B8`, `8AD8` | find, clear, copy, get and list: the original, then the extra slots |
| `0x82B9FB68`, `0x82BD008C`, `0x82BF8FA8` | loops over slots 0-14: the menu list, the names in use, sending online |
| `0x82B08F20`, `0x82B08924` | `slot < 15`: loading a save, putting a superstar in a match |
| `0x82B08790`, `0x82B0825C`, `0x82B08300` | `slot < 19` on a slot found by name: delete, store, get |
| `0x82B2100C` | room in the saves listing: 93 more items of 308 bytes, on a 256 KB stack |

**Order.** Saves load in the order of their file names, which are hashes, so 100 superstars
came in no visible order. The slots are sorted by name after the load. The Create menu shows
what it gets first at the bottom, so `0x82B9FAD0` hands it the slots from last to first and
`0x82B9FB14` counts the entries for its scroll bar. A superstar made since the start is last
until the next one.

## Compatibility

Nothing in a save changes. A version without this loads 15 of the superstars and leaves the
other files alone.

## Tested

On Linux through Proton, with 100 saves (one made in the game, the others copies of it under
other names): all load; Modify, Copy and Delete list them A to Z; Modify and save, Delete and
Copy work past slot 15; the select screen counts "1/100"; a match with a superstar in an extra
slot runs; the 101st gets the game's own "No more open slots".

Not tested: an extra-slot superstar in an online match, and on Windows.
