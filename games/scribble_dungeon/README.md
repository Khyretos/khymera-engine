# Scribble Dungeon

A small 2D platformer, three short levels (G269, Zoë's dungeon): collect the coins, stomp or dodge the enemies, mind the spikes,
reach the door. It is written in Lua only, like the 2D cave demo.

Run: `KHY_SCRIPTS_DIR=<repo>/games/scribble_dungeon/scripts KHY_SKIP_INTRO=1 ./games/starter_game`

Keys: A/D or the left stick walk, Space or A jumps; land on an enemy from above to stomp it.

- Levels are text in `scripts/00_levels.lua` (a letter per tile; the legend is in the file's first lines). Save it and the level builds again.
- `scripts/dungeon.lua` has the numbers (`GAME`: lives, walk speed, jump, enemy speed, tints) and the art names (`ART`).
- Art: the engine's own tile sheet (`scripts/tiles.png`, original). The Kenney Scribble sheets (Platformer, CC0; `docs/DESIGN.md`)
  go in the same place: import them with Assets > Import and set `ART`.

Status: playable with the placeholder sheet; the Kenney art is not in the cloud (the network blocks it) and is put in on the PC.
