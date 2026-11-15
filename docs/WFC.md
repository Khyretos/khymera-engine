# Wave Function Collapse

Wave Function Collapse (WFC) fills a grid with pieces so that every piece
fits its neighbours. Give it a kit (corridors, rooms, roads, buildings) and
the rules for which side fits which, or a small map drawn by hand to copy
the look of, and it makes as many different dungeons, town blocks, rooms or
patterns as you have seeds. The same seed always makes the same one.

**Worked examples:** the world algorithms showcase (`./kke demo worlds`, [demos/worlds_demo](../demos/worlds_demo/README.md)): `demos/worlds_demo/scripts/` scene_06_wfc_tiled.lua (pieces with sides, 2D, hex, 3D) and scene_07_wfc_sample.lua (the overlapping model).

It is part of the engine (task 162): `kke/Wfc.h` and `kke/WfcModels.h` in
C++, `wfc.*` in Lua ([the API](api/lua/wfc.yaml)), a view in the editor,
and the world builder demo ([demos/wfc_demo](../demos/wfc_demo/README.md)).

## How it works

Every cell starts able to be every piece. Then, again and again:

1. **Pick a cell**: the undecided cell with the least choice left (the
   lowest *entropy* over the pieces' weights; a little noise breaks ties).
2. **Pick a piece** for it, at random by weight.
3. **Propagate**: a neighbour can no longer be a piece that has no allowed
   partner left here, so that piece is removed there, which can remove more
   further on, until nothing changes.

When a cell is left with no piece at all (a *contradiction*), the solver
**backtracks**: it undoes its last choice and forbids it, instead of
throwing everything away. Only when backtracking runs out of budget does it
start again with a new seed.

What makes it fast: for every cell, piece and direction the solver keeps a
count of the neighbour's pieces that still allow it (AC-4 counting, as in
Gumin's code), so removing a piece only touches its own partners. Every
removal goes on a trail, so undoing a choice puts back exactly what it took.

## Two ways to make the rules

**The simple tiled model** (`kke::wfc::TileSet`, Lua `tiles = {...}`):
pieces with named sides. Sides go round the piece (square: +x, +y, -x, -y;
hex: the six neighbours from +q round; cube: +x, +z, -x, -z, then top and
bottom). Two sides fit when one reads like the other backwards (`"ab"` fits
`"ba"`; a one-letter label fits itself); a top fits the bottom of the piece
above when they are the same. A piece's *symmetry* says which turned and
mirrored copies of it to make:

| symmetry | Gumin's letters | copies (square / hex) | for |
|---|---|---|---|
| `X` | X | 1 | rock, a room, a crossing |
| `half` | I, \ | 2 / 3 | a straight corridor, a road |
| `rotate` | L, T | 4 / 6 | a bend, a fork, a dead end |
| `rotateflip` | F | 8 / 12 | anything without a mirror line |

The copies share the piece's weight. In rules, `corner@1` names one copy
(turned once), `ramp@0f` the mirrored one; a plain name means every copy.
Rules beyond the sides: `allow`, `ban`, and `turned` (allowed for every
turn of both, like Gumin's neighbour lists).

**The overlapping model** (`kke::wfc::OverlapModel`, Lua `sample = {...}`):
draw a small example (rows of characters or a picture), and every N x N
patch of it becomes a pattern; the output only uses those patterns, overlapping
where they agree. It copies the look of the example (rooms, caves, walls)
without anyone writing a rule.

## Constraints

| | Lua | C++ |
|---|---|---|
| fixed cells | `fixed = {{x=, y=, tile=}}`, or `map = {"#??"}` | `Solver::fix`, `restrict`, `ban` |
| the border | `border = "rock"`, `notBorder = {...}` | `restrictBorder`, `banBorder` |
| how many | `counts = {{tiles = {"chest"}, min = 1, max = 2}}` | `CountConstraint` |
| connected | `path = {tiles = {...}, ends = {{x, y}}, exits = {...}}` | `PathConstraint` |

The path constraint keeps every path piece connected to the others and to
the ends; with `exits` it follows the ways a piece really opens (a corridor
running past a room's wall is no way in). Cells that are the only way
between two parts are put on the path early (DeBroglie's articulation
points), so it rarely has to backtrack for it.

## Grids

Square (4 neighbours), hex (6, axial coordinates q and r, a parallelogram
of cells), cube (6, voxels, y up). Each axis wraps round or not (`wrap =
true` or `{x = true}`); a mask leaves cells out (C++ `Topology::setMask`).
`wfc.dirs(grid)` lists the direction names.

## Never a hitch

WFC can take from microseconds to seconds. Two ways to keep the frame:

- **On a worker**: `wfc.start(spec, done)` in Lua, `kke::wfc::solve(problem)`
  in a `kke::BackgroundJobs` job in C++. The result arrives on a later frame.
- **A bit every frame**: `Solver::runFor(ms)` steps for at most that long
  (the editor's view does this).

Small grids at load (a room's clutter, a 10 x 10 layout) are fine with
`wfc.solve` here and now.

Measured in the cloud (a shared 4-core VM, Release build, one core), 200
seeds each with the world builder's `BENCH=200` option:

| problem | grid | median | 95% | slowest | backtracks |
|---|---|---|---|---|---|
| dungeon (path + count constraints, fixed entrance and far room) | 11 x 9 blocks | 1.20 ms | 1.53 ms | 3.76 ms | 8.6 a seed |
| town block (one road network, 1 to 3 parks) | 8 x 8 | 0.18 ms | 0.22 ms | 0.24 ms | 0 |
| a room's clutter (32 pieces, 2 to 12 cells a side, 1000 rooms) | | 0.14 ms a room | | | |

None failed. Run `KKE_OPTION_BENCH=200 ./kke demo wfc` for your own
machine's numbers (the log lines start with `wfc bench:`).

## Watching it fill

`Solver::step()` makes one choice and propagates it, so a grid can be filled
one choice at a time. `order()` (Lua `result.order`) lists the cells in the
order they were decided, so a finished grid can be replayed the same way:
the world builder demo places its pieces in that order while you watch from
above.

## In the editor

View, Wave Function Collapse (it opens by itself once a game solved one).
It lists every problem the game's scripts solved and runs the picked one
again here, one choice at a time: decided cells in their piece's colour and
glyph, undecided ones grey by how many pieces they can still be (dark = few,
red = none), the last choice ringed; hover a cell for what it can still be.
Play, Step, Run to the end, Reset, a new seed, which cell to pick next and
backtracking on or off. Under it the pieces: weight, symmetry and sides can
be changed and the grid runs again with them; for the picked piece, what
may sit next to it in each direction. Copy as Lua gives the `wfc.solve{...}`
table with your changes for the script. Nothing here changes the running
game.

## From C++

```cpp
#include "kke/WfcModels.h"
using namespace kke::wfc;

TileSet kit(Grid::Square);
kit.add({ "rock", 3.0, Symmetry::X, { "w" } });
kit.add({ "hall", 2.0, Symmetry::Half, { "f", "w", "f", "w" } });
kit.add({ "bend", 1.0, Symmetry::Rotate, { "f", "f", "w", "w" } });
Rules rules = kit.build();
Topology grid = Topology::square(20, 12);
Solver solver(grid, rules, { .seed = 7 });
solver.restrictBorder(kit.variantsOf(kit.findTile("rock")));
if (solver.run() == Status::Done)
    for (int cell = 0; cell < grid.cellCount(); ++cell) place(kit.variants()[solver.result()[cell]]);
```

Rules without sides (a room's clutter: which object may stand next to
which): make `Rules(tiles, grid.dirCount())` and call `allow(a, dir, b)`
yourself, with `setWeight` per tile. `kke/WfcRecipe.h` holds a whole
problem as data (what Lua reads and the editor edits).

## Sources

Learned from, cited, and written anew; nothing copied:

- Maxim Gumin, *WaveFunctionCollapse* (2016), MIT,
  <https://github.com/mxgmn/WaveFunctionCollapse>: the overlapping and simple
  tiled models, entropy with noise, AC-4 style support counting.
- Boris the Brave, *DeBroglie*, MIT, <https://github.com/BorisTheBrave/DeBroglie>,
  and its [features and topologies](https://boristhebrave.github.io/DeBroglie/articles/features.html#topology):
  backtracking, path, count and border constraints, articulation points,
  hex and 3D grids, masks.
- Boris the Brave, *Wave Function Collapse tips and tricks* (2020),
  <https://www.boristhebrave.com/2020/02/08/wave-function-collapse-tips-and-tricks/>:
  fixed cells, borders, path constraints, weights over many tiles.
- SIGMM Records, *Procedural content generation: the open source success
  story of Wave Function Collapse*; the PulseGeek explainer *How does Wave
  Function Collapse work*.
- Hendrikx, Meijer, Van der Velden and Iosup, *Procedural Content Generation
  for Games: A Survey* (ACM TOMM 2013): where WFC sits among the other ways
  to generate worlds.
- Merrell, Schkufza and Koltun, *Computer-Generated Residential Building
  Layouts* (SIGGRAPH Asia 2010), and Müller, Wonka, Haegler, Ulmer and Van
  Gool, *Procedural Modeling of Buildings* (SIGGRAPH 2006): building layouts
  and shape grammars, which the procedural city (task 156) uses for the
  buildings; WFC fills in what the grammar leaves (rooms' clutter, blocks).
