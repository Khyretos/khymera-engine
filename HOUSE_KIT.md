# House kit (G433)

The engine's house generator, part of the general town-making system (Kees 2026-12-08: "a rijtjeshuis of 3 ... a 2 onder
1 kap ... and the villa ... part of our general town making system inside of the engine"). Code: `khy/HouseKit.h`,
`engine/src/HouseKit.cpp`, Lua `house.plan` (`engine/src/HouseKitLua.cpp`, docs/api/lua/house.yaml). Tests:
`tests/test_house_kit.cpp`. Walk-through: walk demo with `KHY_OPTION_HOUSES=row|semi|villa|all KHY_OPTION_HOUSETOUR=1`
(`demos/walk_demo/scripts/houses.lua`).

## What it makes

| Type | Homes | One home (from the seed) | Plot |
|---|---|---|---|
| `row` (rijtjeshuis) | 3 (1-12), every other one mirrored so two halls share a party wall | 5.1-5.7 m wide, 8.5-10 m deep, 2 storeys + attic | front garden 3.5 m, back garden 10 m with a shed and a gate to the brandgang (2.4 m, 2-3 people side by side) behind; paths at the row's ends |
| `semi` (twee-onder-een-kap) | 2, mirrored about the party wall | 7.0-8.0 x 9-11 m, utility room with a side door | front garden 6 m, a 3.2 m drive on each outer side ending in a shed/garage, back garden 12 m |
| `villa` | 1 | 12-15 x ~0.85 of that deep, 4 bedrooms (one with ensuite), study, gallery | about 30 x 40 m: hedge with a path gate and a drive gate, terrace, 8 x 4 m pool, pool house |

Storeys are 2.9 m floor to floor under a 0.25 m floor: 2.65 m clear. Stairs have 15 risers of 0.19 m and 0.23 m goings.
Sizes are typical Dutch practice (theory, the KD brief `kd-town1-house-brief.md` and common floor plans), not measured
from one real house.

## Floor plans

Each type is a template in its home's own frame (x from the party wall, z from the street), scaled to the seed's size:

- **Row / semi, ground floor**: hall at the front along the party wall with the stairs rising toward the back and the
  toilet behind it; the living room from the front through to an open kitchen across the back; back door in the kitchen.
  The semi adds a utility room in the back corner with a door to the drive.
- **Row / semi, upstairs**: the main bedroom across the front, the landing at the stairs' top, the bathroom beside it, two
  bedrooms at the back, every door off the landing.
- **Villa, ground floor**: central hall with the stairs, study and toilet on one side, living room through the whole depth
  on the other; utility, kitchen and dining room across the back, open to each other and the living room; sliding doors to
  the terrace.
- **Villa, upstairs**: gallery and landing round the stairwell (balustrades), main bedroom with ensuite, three bedrooms,
  bathroom.

## Roofs: loft, attic room, flat (G482)

`Params::roof` (`house.plan{roof = ...}`, the panel's Roof choice) says what is under a row's or a semi's roof:

- **loft** (default): the gable roof over a closed loft, its floor laid but no stair up (a hatch in real houses). The house
  as before G482.
- **attic**: an attic room (zolderkamer) whose ceiling is the roof's slopes. A fixed stair stands over the main one, the
  same way up, as in many Dutch row houses; its foot is reached from the landing along a 0.9 m corridor at the front of the
  stairwell, taken off the main bedroom. The attic is one room round its stairwell (balustrades, kept 5 cm under the roof
  where the roof is lower than 1 m) with a bed along the gable or party wall. It has no walls of its own outside or
  between homes: the slopes and the gables are them. A person stands where the clear height under the slopes is at least
  `headroom` (1.9 m default; at 45 degrees that is 1.9 m in from each eave line), so the livable check walks only that
  band: the strips along the eaves are solid in its plan (less the walker's radius) and its room targets are clipped to
  it. `roofClearance(house, z)` gives the height. A headroom the roof never gives leaves the attic unreached (test
  `AtticCeilingSlopesAndTheHeadroomRuleBites`). A villa asked for an attic builds a loft (its plan has no stair up).
- **flat**: no attic; the top floor is the roof deck (concrete) with insulation and bitumen on it and a 0.5 m brick
  parapet round the building, no gables or tiles. Any type can have it.

Walls are not drawn by hand: every edge where two rooms (or a room and outside) meet becomes a wall of the right kind
(outer, party between homes, inner between rooms, a balustrade round the stairwell upstairs, none between rooms open to
each other). Doors come from the template; windows are placed in each habitable room's stretch of outside wall (not in a
row's side walls).

## Layers and joints (G326)

Every wall, floor and roof is cut into its layers, each a box (`house.pieces`), so KD's tools work on them as on its own
house:

| Part | Layers (outside or top first) | m |
|---|---|---|
| Outer wall | brick, insulation (cavity), calcium silicate (inner leaf), plaster | 0.10, 0.12, 0.10, 0.01 |
| Party wall | plaster, calcium silicate, insulation, calcium silicate, plaster | 0.01, 0.12, 0.06, 0.12, 0.01 |
| Inner wall | plaster, gypsum block, plaster | 0.01, 0.07, 0.01 |
| Floor | screed, concrete | 0.05, 0.20 |
| Roof (45 deg row/semi, 35 deg villa) | roof tile, battens (timber), insulation, boards (timber) | 0.03, 0.03, 0.10, 0.03 |

Walls are cut round their openings: a concrete lintel over each, the parapet under a window; windows get a frame and a
pane in the cavity's plane, outer doors a timber leaf (role `door`: a game decides to build it shut, open or not at all).
Gables are stepped boxes in the wall's layers. `house.joints` maps a material pair to the joint library's types
(`khy/JointLibrary.h`): brick|brick mortar, brick|calcium_silicate bracket (cavity ties), roof_tile|timber nail,
concrete|concrete rebar, frame|glass glue, plaster on anything plaster, and `*` screw for any other pair.
`house.materials` gives each material's density (kg/m^3) and what it is like.

Mass (seed 1): a row of three about 490 t (163 t a home), a semi pair 408 t, the villa 353 t, with the concrete floors
the biggest part. That is close to real houses; the KD brief's estimates (30 / 45 / 90 t) are a game's numbers, which
a game gets by leaving parts out (no ground slab, thinner floors) or scaling density.

## The livable check (156)

`generate()` runs `check()`: one plan for the ground (the plot with every home's ground floor, walked in from the street
at each front door) and one per upper storey of each home and its attic (entered at its stairs' top), on `khy::walkreach` with a walker
0.6 m across. Targets: every room (inset 0.2 m from the walls), each stair's foot, every fixture's use spot (bed from a
long side, the others from the front), the back garden, terrace, pool, shed and brandgang. The test runs 24 seeds of each
type and every target is reached. `house.routes` walks each home: its ground-floor rooms nearest first, outside, back to
the stairs, and each upper storey from the stairs' top round every room and back; the walk demo tour follows them.

Fixtures stand against their wall's face (half the wall's thickness in) and never in front of a door: a walker's width
in front of every doorway stays clear (test `DoorsStayClear`).

## A place for a car: parking spot or garage (G483)

`Params::garage` (`house.plan{garage = ...}`, the panel's Car row; Kees 2026-12-08: "a villa with a driveway, a parking
spot or a small garage; garages on the end houses of a row"):

- **villa**: the drive ends beside the house in a parking spot (3.2 x 5.6 m paving) or a small garage (3.4 x 6.8 m between
  its walls' centre lines, against the house; brick on a block leaf, a flat concrete roof). The garage door (2.6 m for
  the 1.9 m car) faces the street; a door at the back opens to the garden.
- **row**: each end house gets one beside it (a single home: its left side). The end garden runs on behind it, its fence
  moved out to the garage's (or spot's) far side; the side path to the brandgang moves out past it. A spot's back is a
  fence to the garden.
- **semi**: keeps its drive and shed.

The livable check stands the car (`Params::carLength` x `carWidth`, 4.6 x 1.9 m) where `Bay::car` says, nose to the street,
as a solid the walker must get to the side of. Each bay's report line says whether the car fits: 0.5 m beside it for its
doors, the garage door at least the car's width plus 0.2 m each side, and in a garage 0.6 m behind it to walk to the
garden door. A car that does not fit counts as a target not reached (test `ACarTooBigForTheGarageFailsTheCheck`). Walk
demo: `KHY_OPTION_HOUSEGARAGE=parking|garage` draws the car; editor pictures `KHY_EDITOR_HOUSE=villa:0:loft:garage`.

## Changes by hand (G484)

Kees 2026-12-08: the kit is both an automatic generator and a manual tool, with buttons, nothing automatic without one.
`Params::edits` (`house.plan{edits = ...}`, the house file's `"edits"`) is a list of changes made, in order, to the
template after it is laid out, so every home of a row or a twee-onder-een-kap gets them (mirrored with the home) and they
are made again on a new seed or a new size. Rooms are named as in their ids without unit and storey.

| op | what it does | refused when |
|---|---|---|
| `move` | the wall between rooms `a` and `b` moves `by` m into `b` (negative: into `a`); the whole straight wall line moves, the doorways in it go along, doorways in walls square to it stay clear of it | it is the stairwell's wall; a room would get narrower than 0.9 m |
| `open` | no wall between `a` and `b` (one open space) | already open |
| `close` | a wall between them again (give it a door) | there is a wall already |
| `door` | a 0.83 m doorway in the middle of the longest stretch of wall between them | the wall is too short; there is one already |
| `nodoor` | the doorways between them walled up | there is none |
| `kind` | room `a` becomes a room of kind `kind` | no kind; a stairwell |

An edit that can't be made is left out and said in `House::editNotes` and the report ("edit 2 (move hall|living): it is
the stairwell's wall ..."). The livable check runs after the edits, so a door walled up shows as a room no one reaches.

Editor, House kit panel, "Change by hand": click in a room on the plan near the wall to change; that room (orange) and
the one across its nearest wall (cyan) are picked. Buttons: Grow (either room) 10 cm, Open up, Wall between, Add door,
Wall up doors, a kind and "Make ... this". The list shows each change (moves of the same wall add up); Undo last change,
Clear all. The refresh button by Seed generates with a new seed, the changes kept. Save writes them to the house file.

## Not done yet

- Roof windows and dormers in an attic, a knee wall (a short upright wall under the slopes) variant, a ground-floor extension.
- More than one template per type (the seed changes sizes and handedness only).
- Placing houses in the editor (they are made by script, `house.plan`, for now).
