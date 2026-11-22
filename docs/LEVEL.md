# Blockout levels

A level is **brushes** (boxes, wedges, cylinders, stairs) on a grid plus **entities** (a player start, lights), saved by the
editor's **Level** panel as `<game>/levels/<name>.level.json`. You block a room out in minutes, check it for mistakes,
and a script builds it with `physics.box`. Code: `kke/Level.h`.

```json
{ "grid": 0.5,
  "brushes":  [ { "name": "floor", "shape": "box", "pos": [0, -0.25, 0], "size": [7, 0.5, 7], "material": "steel" } ],
  "entities": [ { "class": "info_player_start", "pos": [0, 0, 0], "yaw": 90 } ] }
```

## The Level panel (Scene view, bottom tab)
- **Four views**: Top, Front, Side and 3D. Click in an orthographic view to place the shape chosen in the toolbar (Box,
  Wedge, Cylinder, Stairs, Player start, Light), snapped to the **Grid** (0.25, 0.5, 1, 2 m or off). Click a shape to
  pick it, drag to move it, pull one of the small squares on its sides to resize it (the opposite side stays, sizes snap to the grid; a whole drag is one undo step), right-click to delete. Mouse wheel zooms, middle drag pans.
- **Size**, **Floor** (the height a shape placed in the top view stands on) and **Depth** (how far along the view a
  shape placed in the front or side view sits) decide what the next click makes. The side panel edits the picked shape
  (name, shape, position, size, turn, material), duplicates and deletes it.
- **Problems** is the list below: red brushes in the views are the ones with an error.
  - **LEAK**: the space around the player start is open to the outside, so the level is not a closed room.
  - No player start; a start inside a wall; a brush with a side of 0; two brushes in the same place; a brush off the grid (info).
- **Import .map** reads a TrenchBroom map (Quake or Valve 220 format): every brush becomes the box that holds it (a
  slope is kept as its bounding box, and the note says how many), map units are 1/32 m, Z up turns into Y up, entities keep
  their class, origin and angle.
- **Save** (Ctrl+S too) writes `levels/<name>.level.json`. Every edit is an undo step.

## From Lua
```lua
local lv = blockout.read("arena")                  -- brushes and entities
for _, p in ipairs(blockout.problems("arena")) do print(p.kind, p.text) end
blockout.importMap("maps/arena.map", "arena")      -- a TrenchBroom map becomes levels/arena.level.json
```
`docs/cookbook/recipes/level_play.lua` builds a level with `physics.box` and puts the player on its start.

## Not yet
Wedges, cylinders and stairs are placed, drawn as boxes in the views and checked for leaks with their real shape, but
`level_play.lua` builds every brush as a box. Sloped `.map` brushes come in as the box that holds them.
