# house

Generates livable Dutch houses (row of rijtjeshuizen, twee-onder-een-kap, villa) as layered pieces

The engine's house kit (khy/HouseKit.h, G433; docs/HOUSE_KIT.md), part of the general town-making system: a house
is generated as data (rooms, walls with doors and windows, stairs, gardens, a shed, a brandgang, a pool) with real
Dutch proportions, its walls, floors and roof cut into their layers (brick, cavity insulation, calcium-silicate inner
leaf, plaster; concrete and screed floors; pantiles on timber), each layer a box a game builds as it likes (breakable
pieces joined by the joint library, plain physics boxes, or models). Every house passes the livable check
(khy/WalkReach.h): from the street a person 0.6 m across walks to every room, stair foot, fixture they use, the back
garden, the shed and the brandgang; the result and a walk-through route per storey come with the plan.


## house.generate(spec) -> town

A whole town of house-kit houses on a street grid, saved as a layout file if asked.

A town made from numbers (G485): count buildings in the mix asked (rows, semis and villas spread evenly along every
street), on straight streets of streetLength metres along x with a cross street at each end, every house facing its
street and checked with the livable rule. The same seed gives the same town. The result has the shape of house.layout's
(lots with their verdicts, houses, homes, livable, overlaps, pieces, and data = the town as a layout file's table), so
a game places it the same way. save = "name" also writes levels/<name>.layout.json in the game's folder: house.layout
and the editor then read it like a drawn layout, and it can be edited by hand from there (move a lot, delete one).

- `spec` (table): {count = 36 (1 to 2000), seed = 1, mix = {row = 4, semi = 1, villa = 1} (weights), rowUnits = 3 (1 to 12), streetLength = 140 (20 to 2000 m), roof = "loft", save = "name"}; all optional
- returns `town` (table): {lots, houses, homes, livable, overlaps, pieces, data}

```lua
local t = house.generate { count = 60, seed = 4, save = "gen_town" }
print(t.houses, t.livable, t.overlaps)
for _, lot in ipairs(t.lots) do
  local h = house.plan { type = lot.building, units = lot.units, seed = lot.seed }
end
```

## house.layout(spec) -> town

Reads a town's layout file and says, per lot, whether its house is livable.

A town layout file (levels/<name>.layout.json, G485): the streets as polylines and the lots, each a house of the house
kit (khy/StreetPlan.h). Every lot's house is generated and checked with the livable rule (as house.plan does), so a
game places the houses itself, at the lot's pos and yaw, from house.plan{type = lot.building, units = lot.units,
seed = lot.seed}. Keys of the file this does not know (a park, a lake, speed bumps) are the game's own and are ignored.
File: {"streets": [{"id": "ring", "width": 8, "points": [[x, z], ...]}], "lots": [{"building": "row" | "semi" | "villa",
"units": 3, "seed": 7, "pos": [x, z], "yaw": degrees, "street": "ring"}]}. pos is where the house kit's origin (its front
wall's corner) stands; yaw 0 faces the front toward -z, 180 toward +z; seed 0 or none gets one made from the lot's place.
The result: lots = a list of {building, units, seed (the one used), street, yaw, pos, plot, ground (rects {min, max}), livable,
problems (the report lines when it is not livable), pieces (how many pieces its house is made of)}, and houses, homes,
livable (houses that passed), overlaps (pairs of lots whose ground overlaps: 0 when the layout is right), pieces, and
data = the file itself as a Lua table (the streets, the lots as written, and the game's own keys), so a game reads its
whole town from this one call.

- `spec` (table): {file = "town1"}: levels/town1.layout.json in the game folder, or a path with a dot
- returns `town` (table): {lots, houses, homes, livable, overlaps, pieces, data}

```lua
local t = house.layout { file = "town1" }
for i, lot in ipairs(t.lots) do
  if not lot.livable then print("lot", i, lot.problems[1]) end
end
```

## house.plan(spec) -> house

Generates a row, semi or villa with its rooms, layered pieces, joints and livable check.

spec: {type = "row" | "semi" | "villa" (also "rijtjeshuis", "twee-onder-een-kap"), units (row only, 1 to 12, 3),
seed (sizes in the type's range, which way the first home faces), width, depth (one home, m; 0 = from the seed:
row 5.1-5.7 x 8.5-10, semi 7-8 x 9-11, villa 12-15 x 10-14), storeyHeight (2.9 m floor to floor), roofPitch
(degrees; 0 = 45 for row and semi, 35 for a villa), frontGarden, backGarden (m; 0 = the type's), brandgang (2.4 m,
0 = none), walkerRadius (0.3 m), roof = "loft" (a closed loft, the default) | "attic" (row and semi: a stair over the
main one up to an attic room whose ceiling is the roof's slopes; a villa builds a loft) | "flat" (a flat roof with a
parapet, no attic), headroom (1.9 m: the attic is walked only where its sloped ceiling is at least this high),
garage = "none" (the default) | "parking" | "garage" (a villa: its drive ends beside the house in a parking spot or a
small brick garage; a row: one beside each end house, its garden widened behind it; a semi keeps its drive and shed),
carLength, carWidth (4.6 x 1.9 m: the car it must hold), edits = {{op, storey, a, b, by, kind}, ...} (changes by hand,
made in order to every home's plan: op "move" (the wall between rooms a and b moves `by` m into b), "open" (no wall
between a and b), "close" (a wall again), "door" (a doorway between a and b), "nodoor" (walled up), "kind" (room a
becomes `kind`); rooms by name as in their ids, "hall", "bedroom2"; storey 0 = the ground floor; given, they replace a
house file's edits)}. editNotes: one line per edit that could not be made, saying why (also in report.lines); edits:
how many were asked. The result's attic is true when the house has an attic
storey (its index is storeys). bays: each place for a car, {id, unit, covered (a garage), rect (its floor), car (where
the car stands, nose to the street), doorWidth, beside (clear width beside the car), fits}; the report says per bay
whether the car fits (its doors' room, the garage door, the walk past it to the garden door) and walks to its side. The house stands at the origin: x along the street, z away from it (the street at
z < 0), y up. Units count from 1 (0 = shared, such as a party wall or a plot fence).
Each piece: {id, material, role, owner, unit, storey, pos (its middle), size (along its run, up, through it), quat =
{x, y, z, w} (as physics.box{quat} takes it)}. joints["a|b"] (material names in order) lists the joint library's
types that tie the two where they touch; joints["*"] any other pair. routes: per storey of each home (and the plot),
{name, unit, storey, toStairs, path = {Vec...} (corners of the walk, at the floor's height), stops = {room or area
ids}}; toStairs: the walk from a storey's stairs' top to the foot of the stairs up to the attic.
bake = {file = "dormant/lot1", ratio = 0.3, pos = Vec, yaw = degrees} also writes the house as ONE static model (G430, the dormant
look of a house nobody is near, see dormancy.*): every piece as boxes, the faces hidden inside walls and floors left out,
one part a kind of material, moved to pos and turned yaw degrees (a layout lot's), simplified when ratio is under 1; written as
<file>.obj (and .mtl) in the game's folder for models.load. The result then has static = {file, triangles, trianglesBefore, parts}.

- `spec` (table): {type, units, seed, width, depth, storeyHeight, roofPitch, frontGarden, backGarden, brandgang, walkerRadius, roof, headroom, garage, carLength, carWidth, edits, bake}
- returns `house` (table): {type, roof, attic, width, depth, storeys, storeyHeight, mass, footprint, plot, frontDoors, rooms, walls, stairs, plotAreas, garage, bays, edits, editNotes, fixtures, pieces, materials, joints, report = {ok, unreached, targets, lines}, routes}

```lua
local h = house.plan { type = "row", units = 3, seed = 7 }
print(h.width, h.depth, h.report.ok, #h.pieces)
for _, p in ipairs(h.pieces) do
  physics.box { pos = Vec(20, 0, 0) + p.pos, size = p.size, quat = p.quat, static = true }
end
```
