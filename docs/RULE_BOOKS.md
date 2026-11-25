# Rule books: every generated place can be finished

Task 195. Kees: "a good dungeon will always be able to be finalized ... you should always be able to
start a dungeon and end by either going to the exit or going back to the entrance". Like BPMN:
everything that starts must end.

A rule book is a list of rules a generated place must keep. The engine checks them on the real cells
of the map (not on what the generator meant) and a generator makes another layout when one breaks its
book. Code: `engine/include/kke/RuleBook.h`, `engine/src/RuleBook.cpp`; generators: `gen::rulesStage()`
in `kke/Gen.h`; Lua: `rulebook.*` (`docs/api/lua/rulebook.yaml`); tests: `tests/test_rulebook.cpp`.

## Try it

    ./kke gen dungeon --seed 42                 # the report, and the traced way as '*' on the map
    ./kke gen dungeon --seed 42 --rules zelda   # the last gate needs a hookshot from outside
    ./kke gen wfc --seed 162 --fallback crawl   # a crawl hole round the cracked wall instead of a bomb flower
    ./kke demo wfc                              # seed 162: footprints from the entrance to the far room, keys, doors, bombs
    RULES=none ./kke demo wfc                   # the old dungeon, nothing added or checked

## How it works

1. **The map becomes a small graph.** Every open area between gates is one place; doors (`1`-`9`, the
   key level), cracked walls (`=`, a bomb opens it and is used up) and outside gates (`%`, an item from
   outside) are the ways; keys (`K`), bombs (`b`) and bomb flowers (`f`, bombs again every visit) are
   the things. A crawl hole (`o`) is open floor.
2. **Every state is walked.** A state is where you stand, which cracked walls you opened, what you
   picked up and how many bombs you carry. From each one: walk through what you can pass, or throw a
   bomb at a cracked wall next to you (also the wrong one). Then, backwards, every state that can still
   reach the end (and the exit) is marked.
3. **The rules read that.**

| Rule | Holds when |
|---|---|
| start-and-end | there is a start and an end |
| end-reachable | a way leads from the start to the end (the traced way) |
| never-stuck | from every state you can reach, you can still finish (a wasted bomb included) |
| can-leave | from every state you can still walk back out the entrance, or finish (also without outside items) |
| keys-before-locks | each door's key lies in the dungeon and can be reached before that door |
| gates-look-different | a gate that needs a key or an item looks different from the walls |

## Books

| Book | Rules | Adds by default |
|---|---|---|
| static (default) | all six | 3 staged keys, 1 cracked wall on the way, 1 shortcut wall, a bomb flower as the fallback |
| zelda | all six; the last gate may need an outside item (hookshot) | as static, the gate before the end needs the item |
| diggable | start-and-end, end-reachable, can-leave (the player digs anywhere: dead ends are fine) | 2 shortcut walls, no keys |
| none | nothing | nothing |

`rulebook::addRule` and `rulebook::addBook` plug in more: the "building" book below (task 204).

| building | start-and-end, end-reachable, can-leave, street-reaches-every-room, flats-are-whole | no keys, walls or bombs; registered by `validateBuildingRules` |

## Buildings (task 204)

The same engine checks the buildings the town generates (`validateBuildingRules` in `demos/crowd_demo/src/TownValidate.h`,
called for every plan; a plan that fails is made again, as the other plan checks do). A building becomes a `Map`:
place 0 is the street, then every room of every storey, then the roof; ways are the street door, the shops' own
doors, every doorway, the stair between storeys, the lift, and the top of the stair shaft or lift onto a flat roof
(a house's pitched roof is not walked on, and a building with no stair and no lift is not asked for a roof). `Map::group`
says which flat a room belongs to. Start is the street, end the roof, exit the street.

| Rule | What it says |
|---|---|
| `street-reaches-every-room` | every room of every storey can be reached from the street (stairs, lift and doorways) |
| `end-reachable`, `can-leave` | the roof can be reached, and you can always walk back out |
| `flats-are-whole` | every flat has a front door, and from it every room of the flat is reached without leaving the flat |
| stairs-have-room-in-front (cells, not places) | the stair opens onto a hall, landing, corridor, living room, lobby or shop, never a bedroom, bathroom or kitchen, and stands one tile off a wall or doorway at least, or in a room with space to step aside. Houses always pass (their halls and landings are two cells when the floor has room). A shop or office block's core is one cell wide by the lot's geometry, so its stair front is counted as a *tight stair front* (`TownCheck::tightStairFronts`), not failed: widening cores changes the lots and waits for the PC's look |

The checks over many seeds are in `tests/test_town_building_rules.cpp`: 300 shop seeds and 100 office seeds (3463 lots) report no rule failure, 3693 storeys count as tight stair fronts, and a
building with a cut-off storey, a flat with its inside doors taken out and a stair onto a bedroom are each named.
[theory]: the roof is reached through the stair shaft in the plan only: the kit has no roof door or hatch piece, so
what a player sees at the top (and the walk-in look from the street) waits for the PC.

## Regional style packs (task 206)

The town generator's regional packs are checked by a book of their own (`regional-dutch`, rules `street-reaches-every-house` and
`bike-path-reaches-every-house` on top of the usual start-and-end rules); see [Regional styles](REGIONAL_STYLES.md).

## What plan() adds

- **Staged keys.** Gates only go on narrow cells the end can't be reached without (so no loop walks
  round a lock), spread along the shortest way. Each door's key lies in the stage before it, as far off
  the main way as that stage allows (keys reward exploring). A map with fewer narrow places gets fewer
  keys; the note says how many fit. WFC dungeons (big open room clusters) usually have 1-3.
- **A cracked wall** in the middle of the run: it looks different (cracked rock, crack decals) and
  needs a bomb. Its fallback (`--fallback`): `refill` a bomb flower before it, `spares` enough bombs for
  every cracked wall you can reach before it plus one, `crawl` a crawl hole round it.
- **Shortcut walls**: a cracked wall between two places of the same stage that are a long walk apart.
  Never needed; it is where a player wastes a bomb, which never-stuck proves harmless.

## Generators

`dungeon` and `wfc` run the `rules` stage after their map stage, with the parameters `--rules`,
`--keys`, `--cracked`, `--shortcuts`, `--fallback` and `--attempts` (24). When a layout breaks the
book, `Context::reject()` starts over with the next try's seed; the layout's notes say which try and
why, `stats.attempts` how many it took, and the command still names the seed you asked for. The layout
carries `startCell`, `endCell`, `route` (the traced walk, through every key, bomb and gate in order),
`rules` and `rulesReport`; markers `key` and `locked-door` carry their `level`; gate colliders say
which gate they are (`door:2`, `cracked`, `outside:hookshot`) so a game removes them when it opens.

## Sources

Learned from, written anew: Joris Dormans 2010, "Adventures in level design: generating missions and
spaces for action adventure games" (lock-and-key missions); tcoxon/metazelda (key levels, a key in the
stage before its lock); the reachability "logic" checkers of game randomizers (walk the states a
player can be in). Task 172 builds the full lock-and-key graph on this; task 204 the buildings.

## The shortest way to get stuck (task 212)

When the rule `never-stuck` fails, the message now says how: `softLocks(map, book, analysis)` (kke/RuleBook.h) takes the states
`analyse()` found, shortest first, and for each different last move that makes the end unreachable it returns a `SoftLock`:

- `trace`: the steps from the start, numbered, in plain words ("1. Use a bomb on the cracked wall between the entrance and the closet").
- `cause`: why the end is out of reach from there ("From the entrance and the closet (2 areas) the way on to the boss room is shut: the
  cracked wall between the entrance and the hall needs a bomb, and you have no bombs left and none lie here.").
- `fixes`: what to change, most useful first: put more of the used-up item in reach (a pickup, or a refill such as a bomb flower), put the
  key or item where it can be reached, make a one-way drop work both ways, or take the lock off. The fix for the move that was made comes
  first (a wasted bomb: more bombs; a drop: a way back).

`SoftLock::text()` joins the three; `never-stuck` appends it to its message, so the editor's Problems list and `kke_gen` show it. A map
that cannot be finished at all has no soft lock (nothing was lost): `end-reachable` reports that. The search is the same state walk as
before (`Analysis::parent` and `via` now keep how each state was reached), so a level the check passes costs nothing more. Plan:
research/puzzle-dependency-graphs.md section 5; the idea (the fewest moves to a dead end, from the reachability search) is the soft-lock
check speedrun and randomizer logic checkers run, written anew.

### The fix button (task 212b)

The plain-words fixes are advice. For a grid (the Grid layer) some of them are also data, and those can be applied:

- `gridFixes(grid, book)` turns a soft lock's remedies into `GridFix`es: put a bomb flower (a refill that gives bombs again each visit)
  or the missing key on a plain floor cell of the area the player is stuck in. Each fix is tried on a copy of the grid and kept only when
  the copy passes **every** rule of its book, so applying one is safe by construction. A fix that changes the design (make a drop work
  both ways, take a lock off, move an item) is never offered as a button; the advice still lists it.
- `applyGridFix(grid, fix)` puts the glyph on the cell (and a key's level on the key list).
- Lua: `rulebook.fixes(rows, opts)` lists the safe fixes (`title, x, y, glyph, level, why`, cells 1-based); `rulebook.fix(rows, opts)` applies
  them one by one (at most 8) and returns the checked result with `applied`, the titles.
- Editor: `rulebook.check(rows, {name = "level", ...})` also lists the grid's soft lock in the Problems panel (module "Level", source
  "rule book") with the cause, the trace in its tooltip and a button with the first safe fix. Pressing it applies the fix to the checked
  grid and marks the row Fixed; the game gets the fixed rows with `rulebook.fixedRows("level")` (nil until then) and rebuilds from them.
  A source that checks again replaces its row; a grid that cannot get stuck any more drops it.

Not done: writing the fixed rows back into a level file (the editor does not know where a game keeps its rows), and fixes for maps that
are not grids.
