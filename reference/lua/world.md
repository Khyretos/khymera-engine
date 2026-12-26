# world

Streamed open worlds - cells near the player load, far ones unload, no loading stops.

World streaming (khy/WorldStream.h, docs/SCENES.md "Streaming"). A world too big for memory is
cut into cells (a grid, or your own list). Cells within loadRadius of a focus (the player, the
camera) load nearest first; a cell unloads only when every focus is beyond unloadRadius, so
standing on a border doesn't load and unload every frame. Your load and unload functions do
the work (a scene, spawned objects, terrain); a load can answer "pending" and finish later
with world.done or world.failed. The hooks CellLoaded, CellUnloaded and CellFailed follow it.
100,000 cells and 16 foci at most.


## world.contents(cell, items) -> ok, why

Says what a cell holds (assets and where they stand), for the World panel's HLOD bake.

The editor's World panel merges and simplifies these into one stand-in model per group of
cells (Bake HLOD, khy/Hlod.h). Each item is {asset, pos = {x, y, z}, yaw, scale}; scale is a
number or {x, y, z}. Calling it again replaces the cell's list.

- `cell` (string): The cell's name
- `items` (table[]): {asset = "models/x.glb", pos = {x, y, z}, yaw = degrees, scale = n or {x, y, z}} each
- returns `ok` (boolean): It was taken
- returns `why` (string): Why not (no such cell, an item without an asset)

## world.distance(name) -> metres

How far the nearest focus is from a cell's edge, in metres (nil for no such cell).

0 when a focus stands inside it.
- `name` (string): The cell
- returns `metres` (number|nil): Distance, or nil

## world.done(name) -> ok

Says a cell whose load answered "pending" is in now; true if it was pending.

Call it from the callback that finished the work (scene.loadAsync's).
- `name` (string): The cell
- returns `ok` (boolean): It was pending

## world.failed(name, why?) -> ok

Says a pending cell's load failed, and why; it is retried later.

After maxRetries it is given up and the CellFailed hook runs.
- `name` (string): The cell
- `why` (string, optional): Shown in CellFailed's e.reason
- returns `ok` (boolean): It was pending

## world.focus(id, pos) -> ok

Sets a point the world streams around (the player, a second player); true if taken.

Call it as the focus moves (every frame is fine). A new id adds a focus; 16 at most.
- `id` (string): Your name for it: "player"
- `pos` (Vec): Where it is
- returns `ok` (boolean): false when 16 foci are in use

```lua
world.focus("player", models.position(hero))
```

## world.force(name, on?) -> ok

Loads a cell from anywhere and keeps it (a quest target); false lets it go.

A forced cell counts for ready(). Returns false for no such cell.
- `name` (string): The cell
- `on` (boolean, optional): Default true
- returns `ok` (boolean): There is such a cell

## world.hlod(opts) -> ok, why

Draws a baked stand-in for some cells while they are not all loaded and a focus is near.

The stand-in shows while a focus is within distance of the cells' area and at least one of
the cells is not loaded; it goes when all of them are in. A second call with the same name
replaces the first.

- `opts` (table): The stand-in
- returns `ok` (boolean): It was taken
- returns `why` (string): Why not (no model, an unknown cell)

## world.layer(name, on?) -> on

Switches a data layer on or off; the cells of a layer that is off stay unloaded.

Cells join a layer with cells = {{layer = "name"}} or grid = {layer = "name"} in
world.stream. Without on, it only answers whether the layer is on.

- `name` (string): The layer
- `on` (boolean, optional): true switches it on, false off
- returns `on` (boolean): Whether the layer is on now

## world.loaded() -> names

The names of every loaded cell.

In no set order.
- returns `names` (string[]): Cell names

## world.loading() -> names

The names of the cells loading now.

At most maxLoading of them.
- returns `names` (string[]): Cell names

## world.pin(name, on?) -> ok

Keeps a cell once it is loaded, however far away; false lets it go.

A pinned cell never unloads for distance. Returns false for no such cell.
- `name` (string): The cell
- `on` (boolean, optional): Default true
- returns `ok` (boolean): There is such a cell

## world.progress() -> progress

How much of what ready() waits for is in, 0 to 1 (a loading bar).

The share of the required cells that are loaded.
- returns `progress` (number): 0..1

## world.ready() -> ready

True when every cell a focus needs close by is in (for a loading screen).

The cells inside requiredRadius, persistent and forced ones; ones that failed for good don't count.
- returns `ready` (boolean): All in

```lua
if world.ready() then ui.show(loadingScreen, false) end
```

## world.state(name) -> state

A cell's state, "unloaded", "loading", "loaded" or "failed" (nil for no such cell).

"failed" means it was given up after its retries.
- `name` (string): The cell
- returns `state` (string|nil): The state, or nil

## world.stop()

Unloads every cell (through your unload) and forgets the world.

world.stream starts a new one.

## world.stream(opts) -> ok, reason

Describes the world's cells and how they load; returns true, or false and why.

Replaces the world there was (its cells go through the old unload first). A mistake is
refused with a reason and the old world carries on. load(cell) gets cell.name, cell.data,
cell.minX..cell.maxZ and the middle cell.x, cell.z; it returns true (in), "pending" (call
world.done later), or false and why. unload(cell) gets the same.

- `opts` (table): The world
- returns `ok` (boolean): It was taken
- returns `reason` (string|nil): What is wrong with it

```lua
world.stream{grid = {prefix = "tile", size = 128, x = {-8, 8}, z = {-8, 8}}, followCamera = true,
  load = function(cell) return true end, unload = function(cell) end}
```

## world.unfocus(id) -> removed

Removes a focus; true if there was one with that id.

Cells only it kept close start to unload.
- `id` (string): As given to world.focus
- returns `removed` (boolean): There was one
