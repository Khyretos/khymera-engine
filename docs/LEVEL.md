# Blockout levels

A level is **brushes** (boxes, wedges, cylinders, stairs) on a grid plus **entities** (a player start, lights), saved by the
editor's **Level** panel as `<game>/levels/<name>.level.json`. A brush can also be a **cut**: it carves its shape out of
the brushes before it (a door, a window, a tunnel). You block a room out in minutes, check it for mistakes, bake it to one
mesh, and a script builds it with `physics.box`. Code: `khy/Level.h`, `khy/Csg.h`.

```json
{ "grid": 0.5,
  "brushes":  [ { "name": "floor", "shape": "box", "pos": [0, -0.25, 0], "size": [7, 0.5, 7], "material": "steel" },
                { "name": "door", "shape": "box", "pos": [0, 1, 3.25], "size": [1, 2, 1], "op": "subtract" } ],
  "entities": [ { "class": "info_player_start", "pos": [0, 0, 0], "yaw": 90 } ] }
```

## The Level panel (Scene view, bottom tab)
- **Four views**: Top, Front, Side and 3D. Click in an orthographic view to place the shape chosen in the toolbar (Box,
  Wedge, Cylinder, Stairs, Player start, Light), snapped to the **Grid** (0.25, 0.5, 1, 2 m or off). Click a shape to
  pick it, drag to move it, pull one of the small squares on its sides to resize it (the opposite side stays, sizes snap to the grid; a whole drag is one undo step), right-click to delete. Mouse wheel zooms, middle drag pans.
- **Size**, **Floor** (the height a shape placed in the top view stands on) and **Depth** (how far along the view a
  shape placed in the front or side view sits) decide what the next click makes. The side panel edits the picked shape
  (name, shape, position, size, turn, material, cut), duplicates and deletes it.
- **Extrude** (G934): hold **Shift** and pull one of the small squares: a new shape grows out of that side instead of the
  shape getting bigger (a porch off a floor, a wall pulled up from a kerb). It is as wide and high as that side, as deep
  as you pull (snapped to the grid), and keeps the material, the turn and the cut flag. A box, or a cylinder pulled up or
  down, keeps its shape; any other side gives a box. When you let go, the new shape is the picked one. One undo step.
- **Snap to pieces** (G934, toolbar, on by default): moving or resizing a shape also snaps its sides onto the sides of the
  models placed in the scene (Synty walls, kerbs, floor tiles) and of the level's prop entities within 3 m, when one is
  closer than 0.4 of a grid step. A resized side can then end off the grid, exactly on the piece.
- **Cut** (toolbar: the next shape; side panel: the picked one) makes a brush carve instead of add. Cuts draw cyan.
  Order matters: a cut carves only the brushes placed before it, so a pillar placed after a cut stands in the hole.
- **Solid** (on by default) shows the baked level in the 3D view: brushes joined, faces inside walls gone, cuts carved
  out, coloured by material (brick, steel, wood, stone, concrete, grass, glass; others grey). It rebakes on every edit.
- **Bake mesh** writes `levels/<name>.obj` (and `.mtl`), one part per material, flat normals, texture coordinates one
  per metre. A cut face gets the cut's material (a door's sides are wood when the door cut is wood).
- **Bake into scene** (G934) bakes the mesh as Bake mesh does, then puts it in the open scene where the brushes stand: a
  placed model named "Level <name>" that you pick, move, hide and delete like any other, solid with its exact triangles
  (an Exact collider in `interactions.json`, the Inspector's Physics section), so you walk on its floors and through its
  cut doorways in Play. Bake into scene again after an edit and the scene's copy is swapped for the new mesh where it
  stands. Save Scene keeps it. One undo step.
- **Problems** is the list below: red brushes in the views are the ones with an error.
  - **LEAK**: the space around the player start is open to the outside, so the level is not a closed room.
  - No player start; a start inside a wall; a brush with a side of 0; two brushes in the same place; a brush off the grid (info); a cut that touches no brush before it (it cuts nothing).
  - Leaks and "inside a wall" count cuts: a door cut in a closed room's wall is a leak.
- **Import .map** reads a TrenchBroom map (Quake or Valve 220 format): every brush becomes the box that holds it (a
  slope is kept as its bounding box, and the note says how many), map units are 1/32 m, Z up turns into Y up, entities keep
  their class, origin and angle.
- **Entities that stand for a model** (Kreative Destruction, 2026-11-25). An entity with a `model` value draws that
  model's outline in every view (filled faintly, turned by the entity's Turn, sized by a `scale` value), so a skip or an
  office shows where it stands. The value is an asset name (`SM_Prop_Skip_Large_01`, or `POLYGON_Construction/...` when
  two packs share the name) or a file in the game's folder (`models/crate.obj`). The model loads in the background the
  first time; the side panel says when it is loading or can't be found. Drag a model from the **Assets** view onto a flat
  view to place a `prop` entity with that model; the side panel's **Use <name>** sets the picked entity's model to the
  row picked in the Assets view. Click inside an outline to pick it (the smallest one under the mouse); drag an entity to
  move it.
- **Second points**: an entity value named `to`, `end`, `target`, `aim` or `look_at` holding "x y z" (a fence line's
  end) draws a line from the entity to it, and the picked entity gets a square there to drag (snapped to the grid, one
  undo step). Moving the entity moves its second points with it.
- **Save** (Ctrl+S too) writes `levels/<name>.level.json`. Every edit is an undo step.

## From Lua
```lua
local lv = blockout.read("arena")                  -- brushes and entities
for _, p in ipairs(blockout.problems("arena")) do print(p.kind, p.text) end
for _, b in ipairs(blockout.boxes("arena")) do      -- boxes for physics, with the cuts left open
  if b.points then physics.hull{pos = b.pos, points = b.points, yaw = b.yaw, static = true} -- a ramp, a post
  else physics.box{pos = b.pos, size = b.size, yaw = b.yaw, static = true} end
end
local file, tris = blockout.bake("arena")           -- writes levels/arena.obj: the carved mesh
blockout.importMap("maps/arena.map", "arena")      -- a TrenchBroom map becomes levels/arena.level.json
```
`docs/cookbook/recipes/level_play.lua` builds a level with `physics.box` and puts the player on its start.

## How the bake works
Each brush becomes a closed solid of flat faces (a cylinder has 16 sides, stairs 8 steps). Solids are joined and cut with
BSP trees: Thibault and Naylor, "Set operations on polyhedra using binary space partitioning trees" (SIGGRAPH 1987), in
the compact form of Evan Wallace's csg.js (MIT licence, github.com/evanw/csg.js); `engine/src/Csg.cpp` is our own C++ of
it. After the cuts every island is welded (`csg::weld`): where a face's corner lies on another face's edge (the
T-junction a cut leaves beside a door) the corner is added to that edge, so faces share corners exactly and the mesh has
no hairline cracks; every edge of a baked room belongs to exactly two triangles. Brushes whose boxes never touch are kept apart (islands), so a level of many rooms bakes in about the time of its
rooms: the 84-brush street in `tests/test_csg.cpp` bakes in milliseconds.

## Not yet
`blockout.boxes` (physics) carves a cut out of a brush only when the two are square to each other (the same turn or a
quarter turn apart). Stairs come as a box per step; a wedge or a cylinder comes with `points`, its exact hull (G45),
which cuts leave whole: make it with `physics.hull{pos = b.pos, points = b.points, yaw = b.yaw, static = true}`
(docs/cookbook/recipes/level_play.lua). Sloped `.map` brushes come in as the box that holds them.
