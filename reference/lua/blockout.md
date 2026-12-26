# blockout

Blockout levels - read a level file, list what is wrong with it, bake it to a mesh, import a TrenchBroom .map.

Blockout levels (khy/Level.h, docs/LEVEL.md): boxes, wedges, cylinders and stairs on a grid, plus entities such as the
player start, saved by the editor's Level panel as <game>/levels/<name>.level.json. A script reads one and builds it with
physics.box (docs/cookbook/recipes/level_play.lua); cut brushes carve holes (blockout.boxes leaves them open, blockout.bake
writes the carved mesh); a TrenchBroom .map becomes a level with blockout.importMap.


## blockout.bake(name) -> file, triangles

Writes the level, joined and carved, as an .obj model; returns the file and triangles.

The same bake as the Level panel's Bake mesh (khy::bakeLevel). Faces hidden inside walls are gone, one part per material, texture coordinates one per metre. Writes <game>/levels/<name>.obj (and .mtl) next to the level; load it with models.load.
- `name` (string): The level's name or path
- returns `file` (string): The .obj written
- returns `triangles` (integer): How many triangles it has

```lua
local file = blockout.bake("arena")
models.spawn(models.load(file))
```

## blockout.boxes(name) -> boxes

The level as boxes for physics.box, with the cuts taken out (doors stay open).

Each added brush becomes the box it fills, turned as the brush is; a cut placed after it takes the box that holds the cut's shape out (the boxes around the hole are left) when the two are square to each other, the same turn or a quarter turn apart. A cut at another angle leaves that brush whole. Stairs come as a box per step. A wedge or a cylinder comes as the box round it plus `points`, its exact convex hull (corners in the brush's own frame about pos, before yaw), for a hull body so things roll down ramps; cuts leave those whole. Each entry is {pos, size, yaw, brush, material, shape, points, layers, collidesWith}, brush counting from 1; layers and collidesWith are lists of layer names, only when the brush has its own (the Level panel's Collision layers, G43), and physics.box takes them as they are.
- `name` (string): The level's name or path
- returns `boxes` (table): A list of {pos, size, yaw, brush, material, shape, points, layers, collidesWith}

```lua
for _, b in ipairs(blockout.boxes("arena")) do
  if b.points then physics.hull{pos = b.pos, points = b.points, yaw = b.yaw, static = true, layers = b.layers, collidesWith = b.collidesWith}
  else physics.box{pos = b.pos, size = b.size, yaw = b.yaw, static = true, layers = b.layers, collidesWith = b.collidesWith} end
end
```

## blockout.define(name, level?)

Keeps a level made by a script (a generated map) in memory under a name.

The level is a table as a .level.json holds it: {grid, brushes = {{name, shape, pos = Vec, size = Vec, yaw, material, cut}}, entities = {{class, pos = Vec, yaw, props}}} (cut = true makes a brush a cut). blockout.read, boxes, problems, bake and func_instance entities then find it by that name before any file, so a generator can place the game's level pieces (instances) and the game reads the result like any level. Nothing is written to disk. blockout.define(name) with no level forgets it.
- `name` (string): The name read, boxes and instances use
- `level` (table, optional): The level; nil forgets the name

```lua
blockout.define("generated", {brushes = {{name = "field", pos = Vec(0, -0.2, 0), size = Vec(120, 0.5, 120)}},
  entities = {{class = "func_instance", pos = Vec(-38, 0, 0), props = {file = "base", ["$team"] = "red"}}}})
local lv = blockout.read("generated")
```

## blockout.importMap(map, name, scale?) -> brushes, entities, notes

Turns a TrenchBroom .map into a level file; returns brush and entity counts and notes.

Each brush becomes the box that holds it (a slope is kept as its bounding box and the notes say so); Quake units are scaled (1/32 m by default) and turned from Z up to Y up. Writes the level file and returns how many brushes and entities it made.
- `map` (string): The .map file, from the game's folder
- `name` (string): The level to write
- `scale` (number, optional): Metres per map unit
- returns `brushes` (integer): How many brushes
- returns `entities` (integer): How many entities
- returns `notes` (table): What was approximated or left out

## blockout.problems(name) -> problems

What is wrong with a level - leaks, a missing player start, empty or duplicate brushes.

Checks a level and lists each problem with its kind (error, warning or info), the words, and the brush it is about when there is one. A leak means the space around the player start is open to the outside.
- `name` (string): The level's name or path
- returns `problems` (table): A list of {kind, text, brush}

## blockout.read(name) -> level

Reads a level file into a table of brushes and entities.

A level called arena is <game>/levels/arena.level.json; a name with a slash or an extension is a path from the game's folder. brushes is a list of {name, shape, pos, size, yaw, material, cut} (cut is true for a brush that carves its shape out of the ones before it); entities a list of {class, pos, yaw, props}. Level instances are expanded (khy::expandLevelInstances, as Hammer's func_instance): an entity of class func_instance with prop file places that level at its spot, turned by its yaw, and its $ props replace text in the copy's names ("$team" = "red": "$team wall" becomes "red wall"). blockout.boxes, problems and bake see the same expanded level.
- `name` (string): The level's name or path
- returns `level` (table): grid, brushes and entities

```lua
local lv = blockout.read("arena")
for _, b in ipairs(lv.brushes) do physics.box{pos = b.pos, size = b.size, static = true} end
```
