# wfc

Wave Function Collapse - fill a grid with pieces that fit their neighbours (dungeons, towns, rooms).

Wave Function Collapse (khy/Wfc.h, docs/WFC.md): give it pieces with named sides (the simple
tiled model) or a small example map drawn by hand (the overlapping model), a grid size and a seed;
it fills the grid so every neighbour fits, keeps the cells you fixed, the path connected and the
counts you asked for, and backtracks when it gets stuck. The same seed always gives the same
result. wfc.solve works here and now (small grids, at load); wfc.start runs it on a worker thread
so a frame never waits. Cells are numbered from 1 like Lua tables: cell = x + (y - 1) * width +
(z - 1) * width * height. Every problem a script solves shows in the editor's Wave Function
Collapse view.


## wfc.cancel(job)

Stops waiting for a started job.

A job not yet started is skipped; a running one finishes on its thread and is thrown away.
- `job` (integer): From wfc.start

## wfc.dirs(grid?) -> names

The direction names of a grid, in order.

square: +x -x +y -y; hex: +q -q +r -r +q-r -q+r; cube: +x -x +y -y +z -z (y is up).
- `grid` (string, optional): square, hex or cube
- returns `names` (string[]): Direction names

## wfc.poll(job) -> result

A started job's result once it is finished, nil while it runs.

The job is forgotten once its result was given.
- `job` (integer): From wfc.start
- returns `result` (table|nil): As wfc.solve's, or nil while running

## wfc.solve(spec) -> result

Fills a grid now and returns the result (small grids; big ones go to wfc.start).

Every field but tiles (or sample) and size is optional. Sides go round the piece: square +x, +y,
-x, -y; hex the six neighbours from +q round; cube +x, +z, -x, -z, then top and bottom. One
label is every side. Two sides fit when one reads like the other backwards ("ab" fits "ba"; one
letter fits itself); a top fits the bottom above it when they are the same. symmetry says which
turned and mirrored copies to make: X (one), I/half (2), L/T/rotate (4, 6 on hex), F/rotateflip
(8, 12 on hex); the copies share the piece's weight. Tile names in rules can name one copy:
"corner@1" is turned once, "ramp@0f" mirrored.

- `spec` (table): The problem
- returns `result` (table): {ok, failure, width, height, depth, map = rows of glyphs, tiles = copy names per cell, pieces = piece names, yaw = degrees, flip = booleans, order = cells in the order they were decided, ms, backtracks, decisions, tries}

```lua
local r = wfc.solve{
  size = {20, 12}, seed = 7, border = "rock",
  tiles = {
    { name = "rock", glyph = "#", weight = 6, sides = "w" },
    { name = "hall", glyph = "-", weight = 2, symmetry = "I", sides = {"f", "w", "f", "w"} },
    { name = "bend", glyph = "+", symmetry = "L", sides = {"f", "f", "w", "w"} },
  },
}
for _, row in ipairs(r.map) do print(row) end
```

## wfc.start(spec, done?) -> job

Fills a grid on a worker thread; done(result) runs on a later frame.

Takes the same table as wfc.solve. Without a callback (or spec.done), read the result with wfc.poll.
- `spec` (table): As wfc.solve
- `done` (function, optional): Called with the result once it is finished
- returns `job` (integer): For wfc.poll and wfc.cancel

```lua
wfc.start({ tiles = kit, size = {64, 64}, seed = 3 }, function(r)
  if r.ok then build(r) end
end)
```
