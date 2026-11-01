# 2D games (ENG-F19)

Tilemaps, sprite sheets, animation, 2D physics, 2D lights and parallax,
all from Lua (`twod.*`), drawn over the 3D view with an orthographic
camera. A 2D game paints a background and draws nothing in 3D; a 3D game
can use the same calls for a 2D layer (a minimap, a card table, a
side-scrolling bonus level). The pure parts are `kke/TwoD.h` (tested in
tests/test_two_d.cpp); the drawing and the Lua side are
`kke::ScriptTwoD`, owned by the script module like the terrain.

World units, y up. `twod.camera(x, y, height)` looks at (x, y) and shows
`height` units from the bottom of the screen to the top (12 by default);
the width follows the window.

## Art

`twod.atlas(name, "tiles.png", columns, rows)` names an image in the
game's folder (next to the scripts, then beside the game) cut into a grid
of `columns` x `rows` cells. Cell 0 is the top-left, then left to right,
top to bottom. Pixel art is drawn crisp (nearest pixel); pass
`{smooth = true}` for painted art.

## Tilemaps

```lua
local level = twod.tilemap { atlas = "tiles", legend = "#B=o", oneway = "=", passable = "o",
  rows = {
    "B..........B",
    "B....===...B",
    "B..o.......B",
    "############",
  } }
```

`rows` are text, the top row first; each character of `legend` is a tile
(the first character is atlas cell 0, the next cell 1, ...); `.` and
space are empty. Tiles collide unless listed in `passable`; tiles in
`oneway` are platforms you jump up through and land on. Optional: `tile`
(world units per tile, 1), `origin` (where the bottom-left tile's corner
is), `z` (drawing order with the sprites), `parallax` (1 moves with the
world; 0.3 is a far background that scrolls slowly; layers with parallax
are not solid unless `solid = true`), `color` (a tint).
`twod.tile(map, x, y [, tile])` reads or changes a tile (a broken block,
a collected coin; 0 is empty).

Collision merges the solid tiles into few rectangles
(`Tilemap::solidBoxes`), the same for any physics engine or debug view;
`Tilemap::solidShapes` adds the slopes as polygons.

### Slopes

`/` and `\` in the legend are 45-degree ramps (up to the right, up to the
left). Other slopes are named by the heights of their line at the tile's
left and right edge, 0 to 1 of a tile: `slopes = {a = {0, 0.5}, b = {0.5,
1}}` is a gentle ramp over two tiles. A slope is solid below its line.

Bodies follow the line at their centre, walking up and down without
leaving the ground (no little hops going down: `snap = false` on a body
turns that off). The tile at the top of a ramp is stepped onto, the
ground beside a ramp doesn't hold a body up, and a ramp's high side is a
wall. Rays hit the line. `twod.state(id)` says `slope = true` and gives
the ground's `normal` (for tilting a sprite or sliding down).

## Sprites and animation

`twod.sprite{atlas, frame, pos = Vec(x, y), size = Vec(w, h), anchor =
Vec(0.5, 0.5), z = 1, color, flip, rotation, unlit, body}` → id.
`twod.set(id, {pos, frame, flip, color, z, visible, rotation, size})`
changes it; `twod.animate(id, {frames = {0, 1, 2, 3}, fps = 8, loop =
true})` plays cells (calling it again with the same animation keeps it
playing, so a state machine can call it every tick); `twod.animate(id)`
stops. `twod.remove(id)` removes a sprite, map or light.

## 2D physics

`twod.body{pos, size, gravity = 1, solid = true, static = false, snap =
true}` → id: a box that moves and slides against the solid tiles of every
solid tilemap and the other solid bodies, one axis at a time and in steps smaller than a tile, so nothing
passes through a wall however fast it goes. Kinematic by design:
platformers want crisp, predictable movement, not a rigid-body
simulation (Jolt does that in 3D). A sprite with `body = id` follows it.

- `twod.velocity(id [, vx, vy])`, `twod.position(id [, x, y])`.
- `twod.state(id)` → `{ground, slope, normal, ceiling, wall}`: what it
  touched last step (jump only when `ground`).
- Bodies with `solid = false` are triggers (coins, doors):
  `twod.overlaps()` lists `{a, b}` pairs touching one this step.
- `twod.gravity(x, y)` (0, -30 by default: units per second squared).
- `twod.ray(from, dir, length)` → hit point and body id (0 = a tile).

Bodies step on the engine's fixed tick, before the scripts' `Tick` hook,
so they replay exactly (docs/DETERMINISM.md).

## Lights

`twod.ambient(r, g, b)` is the light everywhere (1, 1, 1 = as painted, no
lighting); `twod.light{pos, color, intensity, radius}` → id adds a light
that falls off smoothly to nothing at `radius`; `twod.lightAt(id, pos)`
moves it. Lit at the corners of every tile and sprite (smooth over
tile-sized pieces; cheap however many tiles). `unlit = true` sprites
(a HUD, a glowing coin) ignore it.

## Background and layers

`twod.background(r, g, b)` fills the screen first: a 2D game over no 3D
scene. Without it the 2D layer draws over the 3D view. Drawing order is
`z`, tilemaps and sprites together.

## Not yet

Per-pixel lights and normal-mapped sprites, tile animation, ceiling slopes,
Tiled (.tmx) import, a 2D editor in the sandbox.
