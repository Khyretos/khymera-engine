# 2D games (ENG-F19)

Tilemaps, sprite sheets, animation, 2D physics, 2D lights and parallax,
all from Lua (`twod.*`), drawn over the 3D view with an orthographic
camera. A 2D game paints a background and draws nothing in 3D; a 3D game
can use the same calls for a 2D layer (a minimap, a card table, a
side-scrolling bonus level). The pure parts are `khy/TwoD.h` (tested in
tests/test_two_d.cpp); the drawing and the Lua side are
`khy::ScriptTwoD`, owned by the script module like the terrain.

World units, y up. `twod.camera(x, y, height)` looks at (x, y) and shows
`height` units from the bottom of the screen to the top (12 by default);
the width follows the window. `twod.bounds(minX, minY, maxX, maxY)` keeps
the view inside a box of the world (a level's edges), whatever the window's
shape: the camera stops at an edge rather than show what lies past it.

## Art

`twod.atlas(name, "tiles.png", columns, rows)` names an image in the
game's folder (next to the scripts, then beside the game, in `assets/`, then in
`assets/textures/`, where the editor's Import puts pictures) cut into a grid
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

### Auto-tile rules

`khy/AutoTile.h` picks the tile to show from the neighbours, as LDtk's auto-layers do: a map keeps the tiles you painted, and a list of
rules decides what is drawn. A rule is a 3x3 pattern and an output tile; the first rule that fits a cell wins, and a cell no rule fits
keeps its own tile. The pattern is nine numbers, the row above the cell first, each row left to right (so number 5 is the cell itself):
a tile id asks for exactly that tile, `kAny` (-1) for anything, `kEmpty` (0) for no tile or outside the map, `kNotEmpty` (-2) for any tile.

```cpp
std::vector<khy::autotile::Rule> rules; // from rulesFromJson, or built by hand
khy::autotile::applyAll(painted, shown, rules);                         // the whole map
khy::autotile::apply(painted, shown, rules, {x, y, w, h});              // after a stroke: that area and one cell round it
```

Rules read the painted map and write the other one, so the order cells are visited in never matters. JSON:
`{"rules": [{"pattern": [0,-1,0, 0,1,1, 0,-1,0], "out": 2}]}` (`rulesFromJson`, `rulesToJson`).

### Animated tiles

`twod.tileAnim(map, tile, {frames = {5, 6, 7}, fps = 8})` makes every
`tile` of that map show the frames in turn (water, torches, conveyor
belts); `seconds = {0.1, 0.3, 0.1}` instead of `fps` gives each frame its
own time; `twod.tileAnim(map, tile)` stops it. Tile numbers here are the
map's (1 is the legend's first character). Only the drawing changes: a
tile collides as itself.

## Tiled maps

Levels can be drawn in [Tiled](https://www.mapeditor.org), the free 2D
level editor, and loaded as they are:

```lua
local level = assert(twod.tiled("levels/cave.tmx", { tile = 1, origin = Vec(0, 0), z = 0 }))
for _, o in ipairs(level.objects) do
  if o.type == "spawn" then hero = twod.body { pos = o.pos, size = Vec(0.8, 0.9) } end
end
```

`.tmx` (XML) and `.tmj` (JSON) maps, with tilesets inside them or in
`.tsx`/`.tsj` files beside them, all inside the game's folder. Orthogonal
maps with square tiles; tile layers as CSV or base64, uncompressed, zlib
or gzip (not zstd: save the map with another compression), finite or
infinite; group layers (their offsets, parallax, opacity, tint and
visibility pass to the layers in them); flipped and turned tiles; tile
animations; custom properties. One map tile is `tile` world units (1);
`origin` is where the map's bottom-left corner goes.

Each tile layer becomes a tilemap per tileset it uses (so `twod.tile`
works on it), drawn from an atlas per tileset (gaps between cells, margin
and spacing, are kept). Layers stack in Tiled's order from `z` up in
steps of 0.01, all under the sprites (z = 1) unless a layer's `z` property
says otherwise. Hidden layers are not drawn but still collide (a
collision layer you hide in Tiled); a layer's parallax and opacity are
used.

**What collides**, from properties set in Tiled:

- On a tile in the tileset: `solid` (bool), `oneway` (bool, a platform
  you jump up through), `slope` (text `"0,1"`: the heights of its line at
  the left and right edge, as in [Slopes](#slopes)). A tile with shapes
  drawn in Tiled's collision editor is solid (as a full tile).
- On a layer: `solid = true` makes every tile in it solid (unless the tile
  says `solid = false`); `solid = false` makes none. Without it, a layer
  collides when its tiles say how (the properties above), and only those
  tiles do.

Isometric maps (`orientation="isometric"`, diamond cells, usually 2:1) load too: `tile` is then the width of a diamond in world units, so a 64 x 32 px diamond with `tile = 1` is one unit wide and half a unit tall, and tiles taller than the diamond stand on its bottom edge as Tiled draws them. Rows are drawn from the top, so near cells cover far ones. Objects keep Tiled's isometric coordinates (a cell is `tileheight` square) and come back as world positions. A layer that collides (`solid = true` as a Tiled layer property, or its `solid` tiles) is solid for rigid bodies (`twod.rigid`), `twod.hit` and the light edges, each solid cell as its diamond, at the place the picture shows it. Characters and bodies that move by grid cells (`twod.body`, `twod.raycast`) do not use it: the grid is not turned, so an isometric game keeps its characters on its own paths. Staggered, hexagonal and infinite isometric maps give an error.

`twod.tiled` returns a table, or nil and the reason:

- `layers[name]` → `{maps = {ids}, z, props}`; `maps`: every tilemap id in
  order.
- `objects`: every object of every object layer: `{id, name, type, layer,
  pos, size, rotation, point, ellipse, visible, polygon, polyline, props}`
  in world units with y up (`pos` is the centre of rectangles, ellipses
  and tile objects, the point of points; `polygon`/`polyline` are points
  in the world; `rotation` in radians, counter-clockwise). Tile objects
  also have `atlas`, `frame` and `flip`, ready for `twod.sprite`. Text
  objects have `text`. `type` is Tiled's class.
- `props` (the map's), `width`, `height`, `tile`, `origin`, and
  `background` (`{r, g, b, a}`, when the map has a background colour, as linear light like every `twod` colour: Tiled's sRGB colours and layer tints are converted):
  `twod.background(table.unpack(level.background))`).

Bool properties come as booleans, int and float as numbers, the rest as
text. Image layers are not drawn (load the image as a sprite instead),
nor are tilesets made of separate images; tiles bigger than the map's grid
are drawn at the grid's size.

### LDtk levels

Levels can also be made in [LDtk](https://ldtk.io), the other free 2D
level editor (MIT), with its auto-tiling rules, and loaded as they are:

```lua
local level = assert(twod.ldtk("world.ldtk", { level = "Level_0", tile = 1, passable = { "water", "ladder" } }))
twod.background(table.unpack(level.background))
for _, e in ipairs(level.objects) do
  if e.name == "Player" then hero = twod.body { pos = e.pos, size = e.size } end
end
```

One level per call: `level` is its name or its number (1, the first, by
default); `levels` lists them all, `worldPos` is where the level sits in
LDtk's world view (to place neighbours side by side with `origin`).
Projects that save levels in separate `.ldtkl` files load them too.
`tile` world units are one cell of the project's default grid.

- **IntGrid layers collide.** Every value is solid except those whose
  name is in `passable`; values named `oneway` or `platform` are one-way
  platforms, `ramp_up` and `ramp_down` 45-degree [slopes](#slopes). The
  grid itself is not drawn: its auto-layer tiles are.
- **Tile and auto layers are drawn** (not solid), each from an atlas per
  tileset; where auto-layer rules stack tiles in one cell, they become
  tilemaps on top of each other. Flips and layer opacity are kept. A
  normal map beside a tileset's image, named like it with `_n`
  (`cave.png`: `cave_n.png`), is used for [lights](#lights).
- **Entities** come as `objects`: `{iid, name, type, layer, pos, size,
  tags, props}` with `pos` their centre in the world, and `atlas` and
  `frame` when the entity shows a tile, ready for `twod.sprite`. Fields
  are `props`: numbers, booleans, text (enums, colours, file paths, an
  entity reference's iid), points as world positions, arrays as lists.
  The level's own fields are `level.props`.

Layers stack from `z` up in steps of 0.01, as in LDtk. `layers[name]` →
`{maps, z}`. Multi-world projects are not read yet (keep one world).

## Sprites and animation

`twod.sprite{atlas, frame, pos = Vec(x, y), size = Vec(w, h), anchor =
Vec(0.5, 0.5), z = 1, color, flip, rotation, unlit, body}` → id.
`twod.set(id, {pos, frame, flip, color, z, visible, rotation, size})`
changes it; `twod.animate(id, {frames = {0, 1, 2, 3}, fps = 8, loop =
true})` plays cells (calling it again with the same animation keeps it
playing, so a state machine can call it every tick); `twod.animate(id)`
stops. `twod.remove(id)` removes a sprite, map or light.

### Aseprite sprites

Sprites drawn in [Aseprite](https://www.aseprite.org) or the free
[LibreSprite](https://libresprite.github.io) load as they are saved, no
export to a sheet first:

```lua
local knight = assert(twod.aseprite("knight", "art/knight.aseprite", { normal = "art/knight_n.aseprite" }))
hero = twod.sprite { atlas = "knight", size = Vec(1, 1) }
twod.animate(hero, knight.tags.walk) -- the tag's frames, with each frame's own duration
```

`twod.aseprite(name, file [, {smooth, normal}])` makes an atlas of the
file's frames (each frame the visible layers blended, with layer and cel
opacity; hidden layers, hidden groups and reference layers left out) and
returns `{atlas, frames, width, height, columns, seconds, tags}`:
`width`/`height` are a frame's pixels, `seconds` each frame's duration,
and `tags[name]` is `{frames, seconds, loop}` ready for `twod.animate`
(reverse and ping-pong tags play in their order; a tag with a repeat
count doesn't loop). `twod.animate` takes `seconds = {...}` for any
animation with uneven frames. `normal` is a normal map drawn as a second
Aseprite file with the same frames (or a sheet image). RGBA, grayscale
and indexed sprites; tilemap layers and blend modes other than normal are
not read (merge them down). The reader (`khy/AsepriteFile.h`) is the
engine's own, from the published file format, and refuses broken files
instead of reading past them.

## 2D physics

`twod.body{pos, size, gravity = 1, solid = true, static = false, snap =
true}` → id: a box that moves and slides against the solid tiles of every
solid tilemap and the other solid bodies, one axis at a time and in steps smaller than a tile, so nothing
passes through a wall however fast it goes. Kinematic by design:
platformers want crisp, predictable movement, not a rigid-body
simulation (that is `twod.rigid`, below). A sprite with `body = id` follows it.

- `twod.velocity(id [, vx, vy])`, `twod.position(id [, x, y])`.
- `twod.state(id)` → `{ground, slope, normal, ceiling, wall}`: what it
  touched last step (jump only when `ground`).
- Bodies with `solid = false` are triggers (coins, doors):
  `twod.overlaps()` lists `{a, b}` pairs touching one this step.
- `twod.gravity(x, y)` (0, -30 by default: units per second squared).
- `twod.ray(from, dir, length)` → hit point and body id (0 = a tile).

Bodies step on the engine's fixed tick, before the scripts' `Tick` hook,
so they replay exactly (docs/DETERMINISM.md). For things that should
tumble and roll instead, see [Rigid bodies](#rigid-bodies).

## Rigid bodies

Crates that tumble, balls that roll, seesaws, ropes, wheels and lifts:
`twod.rigid` makes a body that Box2D (MIT) moves, with mass, friction,
bounce and spin. It collides with the solid tilemaps (slopes and one-way
platforms too), with the other rigid bodies and with the characters made
by `twod.body`, which stand on rigid bodies, ride them when they move,
push them by walking into them and weigh on them (a seesaw tips under a
heavy character). Rigid bodies land on characters' heads.

```lua
crate = twod.rigid { pos = Vec(4, 3), size = Vec(1, 1), density = 1, color = { 0.7, 0.5, 0.3 } }
ball  = twod.rigid { shape = "circle", radius = 0.3, pos = Vec(8, 5), bounce = 0.6 }
twod.sprite { atlas = "props", frame = 2, rigid = ball, size = Vec(0.6, 0.6) } -- turns with it
lift  = twod.rigid { kind = "kinematic", pos = Vec(12, 2), size = Vec(2, 0.3), color = { 0.4, 0.4, 0.5 } }
-- each tick: twod.moveTo(lift, Vec(12, 2 + math.sin(t)))
```

`twod.rigid{pos, angle, shape, size, radius, points, offset, turn,
density = 1, friction = 0.6, bounce = 0, sensor, kind = "dynamic",
velocity, spin, gravity = 1, damping, angularDamping, fixedRotation,
bullet, color}` → id.

- `shape`: `"box"` (`size`), `"circle"` (`radius`), `"capsule"` (`size`:
  end to end, thickness) or `"polygon"` (`points`: 3 to 8 points around
  the body's origin; their outline). `twod.shape(id, {...})` adds more
  shapes to one body (an L-shaped piece, a cart with a cabin). `offset`
  and `turn` place a shape on its body.
- `kind`: `"dynamic"` (moved by forces), `"static"` (never moves),
  `"kinematic"` (moves only as you say: lifts and moving platforms; move
  it with `twod.moveTo(id, pos [, angle])` each tick and it pushes what is
  in its way and carries what stands on it).
- `color` draws the body as flat shapes in that colour (prototypes,
  debris); for art, give a sprite `rigid = id` and it follows the body,
  turning with it.
- `sensor = true`: nothing collides with it; `twod.sensed()` lists
  `{sensor, visitor, begin}` as things enter (`begin = true`) and leave.
- `bullet = true` for small fast things (a cannon ball) that must not
  pass through other bodies.
- One-way platforms and fast bodies: a body moving more than its own
  size in one tick is swept along its path so it cannot skip a wall. The
  sweep treats a one-way platform like every contact does: coming down
  onto it counts, going up through it does not, at any speed.

Moving them: `twod.where(id [, pos, angle])` → pos, angle (with a pos it
teleports); `twod.speed(id [, Vec])`, `twod.spin(id [, radians per
second])`; `twod.push(id, Vec [, at])` (an impulse: a kick, a blast; at a
point it also turns it), `twod.force(id, Vec [, at])` (for the next tick:
call it every tick for a thruster), `twod.torque(id, t)`, `twod.twist(id,
impulse)`; `twod.mass(id)`, `twod.awake(id)` (bodies at rest sleep).
`twod.remove(id)` takes one away.

Joints hold two rigid bodies together, or one to the world (`a` or `b`
left out or 0): `twod.joint{type, a, b, anchor, anchorB, axis, collide,
limit = {lower, upper}, motor = {speed, max}, hertz, damping, length}` →
id.

- `"hinge"` turns about `anchor` (default: b's centre): doors, wheels on
  an axle, a seesaw, a ragdoll's knee. `limit` in radians.
- `"rope"`: at most its length apart (`anchor` on a, `anchorB` on b;
  default their centres); slack when closer. `"spring"`: pulls back to its
  length (`hertz` 3, `damping` 0.3 unless given).
- `"weld"`: glued (with `hertz`, it bends and springs back).
- `"slider"`: moves only along `axis` (a piston, an elevator on rails),
  `limit` in units.
- `"wheel"`: turns freely and rides a spring along `axis` (default up): a
  car's wheel on its suspension.
- `motor = {speed, max}` drives a hinge, slider, wheel or spring;
  `twod.motor(joint, speed [, max])` changes it; `twod.jointAngle(joint)`
  → angle, speed.

Asking the world: `twod.contacts()` lists `{a, b, point, normal, speed}`
for rigid bodies that started touching this tick (`speed`: how hard they
met, for a sound or damage; `0` is a tile, `-n` the `twod.body` n).
`twod.hit(from, to)` → point, normal and id of the first rigid body or
tile on the line (`twod.ray` still sees the `twod.body` bodies);
`twod.pick(pos)` → the rigid bodies under a point (dragging with a mouse
or a finger).

Rigid bodies step with the characters on the engine's fixed tick, on one
thread, and the 2D state is part of the replay checks
(docs/DETERMINISM.md): the same inputs give the same pile of crates on
every machine. `twod.gravity(x, y)` sets both.

## Lights

`twod.ambient(r, g, b)` is the light everywhere (1, 1, 1 = as painted, no
lighting); `twod.light{pos, color, intensity, radius, height = 1}` → id adds
a light that falls off smoothly to nothing at `radius`; `twod.lightAt(id,
pos)` moves it. Lit per pixel in the shader (`engine/shaders/sprite2d.frag`), up
to 64 lights on screen at once (with more, the 64 nearest the view).
`unlit = true` sprites (a HUD, a glowing coin) ignore it.

Normal maps: `twod.atlas(name, image, columns, rows, {normal =
"image_n.png"})` gives an atlas a normal map laid out exactly as its image
(tangent space, green up: the common "OpenGL" style that Laigter, SpriteIlluminator
and most normal-map tools write). Its bumps then face the lights: brighter
on the side towards a light, darker on the side away. A light's `height`
says how far above the sprites it hangs: low lights rake across the bumps,
high ones light them more evenly. Normal maps turn and flip with the
sprite, and with Tiled's flipped and turned tiles. A Tiled tileset takes one
from a `normal` property (a file beside its image). A flat normal lights
exactly as a sprite without one, so a game can add normal maps to some
atlases and not others. `khy::Light2D::lightAt` is the shader's mirror on
the CPU (tests).

Shadows: `shadows = true` on a light makes walls, crates and occluders
cast shadows from it, as Godot's 2D lights do: around the light, the
distance to the first edge in each of 512 directions
(`khy::ShadowMap2D`), and a pixel farther than that is dark, blended
between neighbouring directions for a soft edge. What casts them: the
solid tiles of colliding tilemaps (not one-way platforms), every rigid
body, and `twod.occluder{points = {Vec, ...}, closed = true}` → id for
anything else (a pillar painted in the backdrop, a fence; `closed =
false` for an open line). Light reaches `shadowDepth` (0.4) units into
what casts the shadow, so the face of a wall or a crate towards the light
is lit, not black. Characters (`twod.body`) don't cast shadows. Each
shadowed light costs a little CPU every frame (its directions are worked
out again as things move): a few dozen are fine.

## Background and layers

`twod.background(r, g, b)` fills the screen first: a 2D game over no 3D
scene. Without it the 2D layer draws over the 3D view. Drawing order is
`z`, tilemaps and sprites together.

## Editing in the editor

The editor's 2D panel (docs/EDITOR.md "The 2D panel") paints on the layers `twod.tilemap` and `twod.tiled` made and keeps the result in `tilemap_edits.json` beside the scripts; `khy::ScriptTwoD::mapInfos`, `editableMap`, `marks`, `objects` (`moveObject`, `deleteObject`, `addObject`) and `saveMapEdits` are what it uses. Objects of a Tiled object layer that the editor moved, deleted or added come back that way in `twod.tiled(...).objects` on the next run.

## Not yet

Ceiling slopes, hexagonal and staggered Tiled maps, a character's own collision on isometric maps (rigid bodies and lights use the diamonds), a 2D editor in the
sandbox.

## Project tilemaps: no script needed

The editor's 2D panel can start from nothing (task LESSONS, gaps G1 and G2). Open it with **Ctrl+Shift+P**, type `2D`:

1. **Tile picture**: pick a picture of the project (anything under `assets/`), say how many pixels one tile is, press **Add tile picture**. The editor cuts it into tiles (a 896 x 704 sheet at 64 px is 14 x 11 = 154 tiles) and shows it with the grid.
2. **New tilemap**: a name, which tile picture, a width, a height and a tile size, then **Make tilemap**.
3. Paint with the panel's tools, then **Save**.

Both are kept in `twod_project.json` in the project's folder, beside `game.json` (`khy::ScriptTwoD::saveProject`, `loadProject`; the first update of a game reads it, so the tilemaps are there with no Lua at all). The file holds the tile pictures (`name`, `image` relative to the project, `tile` pixels) and the tilemaps (`name`, `atlas`, `width`, `height`, `tile` world size, `tiles`, `solid`). Adding a picture and making a map are each one undo step. The Lua side is unchanged: `twod.tilemap` and `twod.tiled` still make maps from a script; both kinds show in the panel's Layer list.

### A whole dungeon from the panel

The **Dungeon** section of the 2D panel (G5) draws the engine's dungeon maker (`gen.run("dungeon")`, [WORLD_GENERATORS.md](WORLD_GENERATORS.md)) into a project tilemap: **Seed**, **Rooms**, **Width**, **Height**, **Enemies per room** (default 2), **Coins** (default 5), the **Floor tile** and **Wall tile** numbers (click a tile in the palette, then **Floor = picked tile** or **Wall = picked tile**) and **Make dungeon**. Walls are solid, floor is not. The player starts in the entrance room, the exit is in the room furthest away, every room but the first gets the enemies and the coins land in different rooms. The same seed always makes the same dungeon. One undo step; **Save** keeps it in `twod_project.json` (`dungeons`).

A game reads it with `twod.dungeon(name)`: `{map, seed, width, height, tile, start, exit, rooms = {{pos, size}}, enemies = {Vec}, coins = {Vec}}`, all as world positions (cell centres). The tilemap is already drawn and collides, with no script.

## Clean drawing of hand-drawn art

Pictures keep their proportions and their edges clean (Kees 2026-11-24: Kenney's bean looked squished and jagged):

- **Proportions.** A sprite `size` with a 0 in one direction keeps the picture's proportions: `size = Vec(0, 1.8)` is 1.8 tall and as wide as the
  picture says (a 64 by 128 spear: 0.9); both 0 is one tile high. Never give a picture a size of another shape.
- **Filter.** `twod.atlas(name, image, columns, rows, { smooth = true })` blends neighbouring pixels (with smaller copies of the picture when it
  is drawn small): right for hand-drawn art. The default stays nearest, for crisp pixel art. The 2D panel's **Tile picture** has the same choice, **Filter: Smooth / Pixel**.
- **No bleeding.** A smooth atlas keeps half a texel inside each cell, so a neighbour's picture never leaks a line in.
- **Whole zoom.** `twod.pixelsPerUnit(64)` draws one unit as exactly 64 screen pixels (so a 64 pixel tile is drawn 1 to 1), and the camera lands on
  whole pixels. The 2D panel's Dungeon section has **Pixels per tile**; it is kept in `twod_project.json`.
- Still to do: the mip chain of a smooth atlas is the engine's general one (checked by eye, not by a test), and alpha is not premultiplied.
