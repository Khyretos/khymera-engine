# World generators: one command makes a world

Making a level by hand, or asking an AI to "think up" a dungeon each time, is slow and never
the same twice. A world generator is a small program with knobs: give it a seed and a few
numbers and it makes the whole layout, the same one every time for the same seed. Khymera has one
way to run all of them, from a terminal, from Lua, and (soon) from the editor.

```
./kke gen list                                  # every generator, one a line
./kke gen help dungeon                          # its knobs: type, default, range; its stages
./kke gen dungeon --seed 42                     # make one: a map, the counts, the command again
./kke gen dungeon --seed 42 --rooms 14 --loops 0.5 --scene play/levels/dungeon_42.scene.json
./kke gen wfc --seed 7 --width 12               # the Wave Function Collapse dungeon (docs/WFC.md)
./kke gen city --seed 7 --blocks 6 --out city_7.layout.json
./kke gen dungeon --seed 42 --stage graph       # stop after a stage: watch it build
./kke gen dungeon --seed 42 --check             # 3 runs, one on another thread: identical or it fails
```

```lua
local d = gen.run("dungeon", { seed = 42, rooms = 14 })      -- here and now (about a millisecond)
gen.start("wfc", { seed = 7 }, function(level) build(level) end) -- on a worker thread
print(d.command)                                               -- ./kke gen dungeon --seed 42 --rooms 14
```

A true/false knob can be written `--suburb` (true) or `--no-suburb` (false). A mistake says
what is allowed: `rooms 999 is outside 2..80`, `no parameter 'room' (did you mean 'rooms'?)`,
`no generator 'dungen' - did you mean 'dungeon'?`. Exit code 0 worked, 1 the generator could
not (for example a WFC seed with no answer: try another), 2 a mistake on the command line.

**Worked examples:** the world algorithms showcase (`./kke demo worlds`, [demos/worlds_demo](../demos/worlds_demo/README.md)): `demos/worlds_demo/scripts/` scene_09_dungeon.lua (stage by stage, dressed, loops, the WFC dungeon) and scene_10_city.lua (the city).

## What there is

| Generator | Makes | Knobs (besides `seed`) | Where |
|---|---|---|---|
| `dungeon` | Rooms and corridors: rooms dropped without touching, joined as a tree (Prim's minimum spanning tree) with a few extra links for loops, L-shaped corridors, doorways. Entrance = the room nearest the bottom edge; boss = the room most steps away; each room's intensity = its steps over the most. Tags: `torch-room`, `chest` (dead ends), `kill-quota` (intensity 0.5 and up), `mist` (0.75 and up), `boss`. Markers: spawn, boss, chests, doors, torches, enemies. | `width` `height` (cells), `rooms`, `roomMin` `roomMax`, `loops` 0..1, `torchEvery`, `cell` (m, 0 = the kit's module), `wallHeight`, `theme`, `kit` | `engine/src/GenDungeon.cpp` |
| `wfc` | Task 162's Wave Function Collapse dungeon (the world builder demo's tiles and rules): corridor blocks, rooms, a path from the entrance to the far room | `width` `height` (blocks of 3 x 3 cells), `minRooms`, `maxCross`, `tries`, `cell`, `wallHeight`, `theme`, `kit` | `engine/src/GenDungeon.cpp` |
| `city` | The crowd demo's living town (task 156): blocks of shops and flats in lots of their own sizes, a suburb of houses, floor plans, furniture, dressing; its checks (shell, plan problems) become the stats | `blocks`, `varied`, `suburb`, `plans`, `dress`, `furnishFlats` | `demos/crowd_demo/src/CityGen.cpp` (in `./kke gen`, the tests and any program that registers it) |

Times on the cloud machine (one core of a shared server, `--repeat 20`): `dungeon` default 0.2 ms,
160 x 160 cells with 80 rooms 2.2 ms; `wfc` default 2.3 ms; `city` 5 x 5 blocks 60-80 ms. The plan's
budget for a whole dungeon is 50 ms on a worker (`research/souls-dungeon-tools.md`).

## The map

Both dungeons print the same glyphs (the `legend` field says them too):

```
#  rock          .  room floor     ,  corridor     +  doorway
S  entrance      B  boss           C  chest        t  a torch on a wall here
```

## What a generator gives back: the layout

One **layout** for every generator (`kke::gen::Layout`, JSON format `kke.layout` v1 with `--out`):

- **grid**: width, height, metres a cell, rows of glyphs.
- **graph**: nodes (kind, rectangle, depth, key level, intensity 0..1, tags) and links (a, b, lock,
  one-way, loop). Task 172's lock-and-key graph fills `keyLevel`, `lock` and `oneWay`.
- **markers**: what stands where for a game or a theme to use (`spawn`, `torch`, `door`, `chest`,
  `boss`, `enemy`, the town's `door.<place>`, `lamp.*`, `kit.<role>`), with position and yaw in metres
  and degrees.
- **placements**: kit pieces by name and pack, placed like a scene's objects (centred on the
  position, bottom at its height).
- **colliders**: boxes for the walls, one per run of wall cells along a row (a 48 x 36 dungeon has
  about 150, not 335).
- **stats** (counts and measures), **notes** (what a person should know), the **spawn**, and the
  **timings** of each stage (left out of the fingerprint).

`--scene FILE` turns it into a level file (`docs/SCENES.md`): the placements as objects, the spawn,
a ground under the grid. The tool prints how to walk it:
`KKE_SCENES_DIR=<folder> KKE_SCENE=<name> ./kke editor`. To judge the pieces from above (walls
turned the wrong way, gaps between tiles), add `KKE_EDITOR_VIEW=top`: the editor opens looking
straight down on the whole level, north at the top; Numpad 7 goes back to that view any time.

The dungeon's pieces come from the pack's kit tags (task 171, [KITS.md](KITS.md)): `--kit` (default
POLYGON_Dungeon, `none` for task 170's built-in names) picks floors, walls, gates and props by role and
tag, and `--cell 0` (the default) is the kit's module: 5 m, the plainest wall's measured width (task
170 assumed 4 m, so walls overlapped a metre at the corners). A measured floor or wall that is not one
cell wide is scaled to the cell. `--theme none` still gives markers and colliders only. The `city`
layout keeps the buildings' modular pieces as `kit.*` markers (the crowd demo picks their models),
so its scene file has the street pieces only.

## The same bytes every time

Same generator version + same parameters = the same layout, byte for byte, on every platform and
thread. Every random number comes from `Context::rng(stage, salt)`: a seed tree,
`hash(seed, stage, salt)` (the same idea as `PROCEDURAL_WORLDS.md`'s one seed tree), never the clock
or a generator shared between stages. So changing how many rooms the `rooms` stage tries does not
change which corridors bend which way. The **fingerprint** (16 hex digits) is the hash of the
layout's JSON: the tool prints it, Lua's result has it, `--check` proves it. `tests/test_gen.cpp`
holds every built-in generator to it over 60 seeds, on another thread too, and checks 300 dungeon
seeds for a reachable room from the entrance, one boss in the farthest room and no wall collider over
a floor cell.

When a change makes the same parameters give another layout, bump the generator's `version`: saved
commands then say which version they were made with.

## Rule books: every dungeon can be finished

`dungeon` and `wfc` run a `rules` stage (task 195): staged keys and locked doors, a cracked wall with
a fallback, then a check of every state a player can be in; a layout that breaks the book is made
again with the next try's seed (`--attempts`). `--rules static|zelda|diggable|none` picks the book.
`./kke gen` prints the report and the traced way as `*`. A new grid generator adds the same with
`gen::addRuleParams(g)` and `gen::rulesStage()` after its map stage (it sets `startCell` and `endCell`).
See [RULE_BOOKS.md](RULE_BOOKS.md). The dungeon's second round (task 210) adds tiers (`--tier easy|medium|hard|epic`),
sections (key, slay, torches, button, lure, boss), forks that meet again, fortress floors, players, doors you
push and noise that travels: [DUNGEON_RULES.md](DUNGEON_RULES.md). The puzzle side (keys, locks, fights, buttons, what needs what) is checked by dependency graphs: [DEPENDENCY_GRAPHS.md](DEPENDENCY_GRAPHS.md).

## Marker themes: the same layout, many looks

A generator never names a mesh. It lays the rooms out from the mission graph (`--mission grammar`) and
a **theme** says what the markers become (task 173). Pick one theme or several:

```
./kke gen dungeon --seed 7 --mission grammar --dressing crypt            every room in the crypt look
./kke gen dungeon --seed 7 --mission grammar --dressing crypt,mine,overgrown --still map.png
```

Several themes make a **theme graph**: the entrance room takes the first theme, the boss room the last,
the rooms between take the others by how deep they lie (their `intensity`), and a corridor cell takes the
theme of the nearest room. `--still FILE` writes a top-down picture: rooms tinted by theme, corridor types
coloured (dead end orange, hallway grey, corner yellow, T green, crossing pink), the pieces as dark dots.

For a 3D look without the art, `tools/gen/standin_view.py layout.json out/scripts/main.lua` writes a script that
draws every placed piece as a box of its measured size, coloured by kit role (walls cut to 1.6 m); run it
with `tools/check_game starter_game --scripts out/scripts --shot look.jpg --headless` (works on lavapipe).

**Corridor cell types.** Every corridor cell is a dead end, a hallway, a corner, a T or a crossing,
by how many of its four sides are open (`theme::classify`), with the turn that fits it (the `yaw` of the
marker `corridor-dead-end`, `-straight`, `-corner`, `-tee`, `-cross`).

**Theme files** are `assets/themes/<name>.theme.json` (a project's own folder first): a list of entries,
each a marker, the kit pieces it may become (by kit role and tags, never by name), and rules.

| marker | where | knobs |
|---|---|---|
| `room-centre` | the middle of a room | `chance`, `rooms` (entrance, boss, dead-end) |
| `decor-away-from-wall` | floor cells with no wall in reach | `count` `[min, max]` per room |
| `decor-along-wall` | floor cells beside a wall, facing away | `count` |
| `ground-clutter` | filled by Wave Function Collapse | `tall`, `chance`, theme `clutter` weights |
| `corridor-<type>` | every corridor cell of that type | `every`, `chance` |
| `corridor-light` | along hallways, alternating sides | `every`, `offset`, `height` |

Any entry may also set `offset` (metres, turned with the marker), `yaw`, `randomYaw`, `collide`, and
several `pick` choices (one is chosen by the seed). Doorways, gates, keys and torches keep their space:
no prop stands beside one, and clutter that would cut a room's free floor in two is taken away until the
floor is one piece again. The same seed and themes give the same layout (`--check`).

## Walking a dungeon in the engine

`character.*` (docs/api/lua/character.yaml) gives a script a walking character: `character.spawn{pos = ...}`,
`character.move(id, Vec(vx, 0, vz))` each Tick, `character.position(id)`, `character.grounded(id)`. It walks on the level's
bodies and on a loaded scene's collision, so a script can walk an exported dungeon.
`tools/gen/dungeon_walker.py` writes that script: it reads the layout's JSON (`kke gen dungeon --json`), finds the way from the
entrance to the boss with the same rules as the cloud test (`tests/test_dungeon_playthrough.cpp`: keys, bombs, cracked walls,
section challenges), and steers a character along it. The scene's own pieces are the walls, so it needs the art the scene
names (the Synty packs on the PC); without the packs the scene has no collision and the walker falls through the floor
(the script reports it and fails). Run it:

```sh
./kke gen dungeon --seed 3 --rooms 9 --mission grammar --dressing crypt --scene /tmp/dg/scenes/dg3.scene.json --out /tmp/dg/dg3.json
python3 tools/gen/dungeon_walker.py /tmp/dg/dg3.json --out /tmp/dg/scripts
KKE_SCENES_DIR=/tmp/dg/scenes tools/check_game starter_game --scripts /tmp/dg/scripts --headless --frames 100000 --seconds 900
```

It prints `WALKER OK` when the character stands within 2.5 m of the boss, or `WALKER STUCK at x,z` with where it stopped.

## Adding a generator: the brick

```cpp
#include "kke/Gen.h"

kke::gen::Generator caves() {
    kke::gen::Generator g;
    g.name = "caves";
    g.title = "Cellular automaton caves";
    g.tip = "noise smoothed into caves";
    g.params = { kke::gen::Param::integer("size", 64, 16, 512, "cells a side"),
                 kke::gen::Param::real("fill", 0.45, 0.1, 0.9, "rock at the start") };
    g.stages = {
        { "noise", "random rock", [](kke::gen::Context& c) {
              auto& l = c.layout();
              const int n = c.params().integer("size");
              l.fill(n, n, '.');
              kke::Rng rng = c.rng();               // this stage's own numbers
              for (int y = 0; y < n; ++y)
                  for (int x = 0; x < n; ++x)
                      if (rng.unit() < c.params().real("fill")) l.set(x, y, '#');
          } },
        { "smooth", "4-5 rule, 4 times", [](kke::gen::Context& c) { /* ... */ } },
    };
    return g;
}

kke::gen::registry().add(caves());   // now ./kke gen caves, gen.run("caves", ...) and the editor have it
```

- The **schema** is the only place a knob is described: the command line's flags, `--help`, Lua's
  table and the editor's panel all come from it. `seed` is added when a generator has none.
- **Stages** run in order and are timed; a run can stop after any stage or be cancelled between two.
  Stages hand data on through `Context::scratch` (one generator's own type).
- `Context::fail(why)` stops a run with a reason a person can act on.
- An engine generator goes in `registerBuiltins` (`engine/src/Gen.cpp`); a game's or demo's next to
  its code, registered by whoever links it (the crowd demo's `registerCityGenerator`).

## Placing a layout, and why each piece is there

`gen.place(layout [, {origin, group, fallback}])` puts a layout's kit pieces in the scene as the
script's models. Each placement also says why it is there (task 158-8): `stage` and `rule` (which
stage and rule chose it), `source` (for WFC, the tile behind its cell), `cellX`/`cellY` and `node`.
These fields stay out of `toJson` and the fingerprint. The editor's Generated by section
(docs/EDITOR.md) shows them for a picked piece; `gen.origin(inst)` gives them to scripts.

## The editor (next)

The World Blueprint view (task 174, the editor thread) shows a layout as graph, grid and 3D side by
side, with the colliders, a stage slider (`RunOptions::stopAfter`), a seed box, Rebuild, Playtest and
"Copy as command" (`kke::gen::toCommand`) / "Copy as Lua" (`kke::gen::toLua`). The runs scripts made
are kept for it (`ScriptModule::gen().recent()`).

## Sources

- Marker themes (task 173, `kke/DungeonTheme.h`): the five corridor types after catprisbrey's
  timchi_maze_generation (MIT); the marker-to-piece theme graph after a Godot blueprint-dungeon plugin shown
  in a video (`research/souls-dungeon-tools.md`); learned from, written anew.
- Rooms and corridors: the roguelike recipe as RogueBasin's "Grid based dungeon generation" and Bob
  Nystrom's "Rooms and Mazes" (2014) describe it; Prim's minimum spanning tree; learned from, written
  anew.
- The WFC dungeon: task 162 (`docs/WFC.md`; Gumin 2016, Boris the Brave's DeBroglie).
- The town: task 156 (`docs/LIVING_TOWN.md`; Parish and Müller 2001, Müller et al. 2006, Wonka 2003,
  Lopes 2010, Merrell 2010).
- The brick shape (schema in, stages, one layout out): `research/souls-dungeon-tools.md` section 3,
  after the PCG Forge for Godot tool's Param Gen / Level Graph / Room Generator tabs as the plan describes them (nothing copied).
