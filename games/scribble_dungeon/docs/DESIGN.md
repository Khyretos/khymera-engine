# Scribble Dungeon: design (not built yet)

Status: **[theory]** a design from the engine's own docs (docs/TWO_D.md, docs/api/lua/gen.yaml, twod.yaml). Nothing here has been
run. The build waits for the editor's Build button (G9) and the 2D panel gaps (G1, G2) in docs/lessons/EDITOR-GAPS.md.

## What the engine already gives us

| Need | Engine piece | Limit found by reading |
|---|---|---|
| a dungeon per view | `gen.run("dungeon", {seed=...})` returns a grid map and a graph of rooms and links (docs/api/lua/gen.yaml); WFC too | the result is a layout; drawing it as tiles is Lua (`twod.tilemap` with a legend) |
| tiles, atlas | `twod.atlas(name, image, columns, rows)`, `twod.tilemap{map=..., legend=...}`; Kenney Dungeons `tilesheet.png` is 896 x 704, 64 px tiles = 14 x 11 cells | needs the sheet imported (G2) |
| top-down | `twod.tilemap` plus `twod.body` | works as the 2D toolkit does |
| side-scroller | `twod.body` with ramps and one-way planks (demos/two_d_demo) | the dungeon grid has to be cut into platforms |
| isometric | Tiled isometric maps load and draw (docs/TWO_D.md) | **drawn only, no collision** (G12) |
| enemies, coins | `twod.body` / sensors, scripts | placed by script per room (G5) |
| sword, bow | scripts; Kenney `weapon_sword`, `weapon_bow`, `weapon_arrow` | G6 |
| exit and E | a zone or sensor plus an input event | Lua |

## The game, per view

- **Rooms:** each view runs `gen.run` with its own seed and reads the rooms graph. In every room: 2 enemies placed in
  random free cells, away from the door. The start room has none.
- **Coins:** 5, spread over distinct rooms by seed. HUD "coins 2/5".
- **Exit:** the last room of the longest path in the graph. Standing on it shows "Press E". E wins the level.
- **Attacks:** sword (short arc in front, press attack), bow (arrow flies straight, 3 per second at most), jump
  (side-scroller only): falling onto an enemy from above kills it and bounces the player.
- **Art:** dungeons pack for top-down and isometric (character, enemies, weapons, tiles), platformer pack for the side
  view. All CC0; the licence files are in `assets/sprites/kenney_scribble/*/License.txt`.

## One game in three views

One `game.lua` picks the view from a setting (`view = "top" | "iso" | "side"`) and loads `view_top.lua`, `view_iso.lua`
or `view_side.lua`. The rules (rooms, coins, enemies, exit, attacks) are shared in `rules.lua`; a view only draws and
moves. Switching the setting is the lesson's last click.

## Gaps this design hits (see docs/lessons/EDITOR-GAPS.md)

G1 no new tilemap, G2 no import-as-atlas, G4 no view switch, G5 no enemies/coins settings, G6 controls only in Lua,
G12 isometric maps don't collide.
