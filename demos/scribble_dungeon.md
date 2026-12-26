# Scribble Dungeon

A small 2D platformer, three short levels (G269, Zoë's dungeon): collect the coins, stomp or dodge the enemies, mind the spikes,
reach the door. It is written in Lua only, like the 2D cave demo.

Run: `KHY_SCRIPTS_DIR=<repo>/games/scribble_dungeon/scripts KHY_SKIP_INTRO=1 ./games/starter_game`

Keys: A/D or the left stick walk, Space or A jumps; land on an enemy from above to stomp it.

- Levels are text in `scripts/00_levels.lua` (a letter per tile; the legend is in the file's first lines). Save it and the level builds again.
- `scripts/dungeon.lua` has the numbers (`GAME`: lives, walk speed, jump, enemy speed, tints) and the art names (`ART`).
- Art: Kenney Scribble Platformer (CC0, www.kenney.nl): `scripts/scribble_tiles.png` is eight of its 64 px tiles in one 4 x 2
  sheet, cut from the pack's `spritesheet_default.png` (stone, grass, spikes, bridge, door, coin, round green hero, square red
  enemy). The engine's own sheet `scripts/tiles.png` still works: set `ART` and the tints in `dungeon.lua` back to it.

Status: playable with the Scribble art (G269 proof run: BUILD filming level 1).
