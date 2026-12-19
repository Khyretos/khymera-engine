# A living town

`khy::LifeSim` (`engine/include/khy/LifeSim.h`) turns a crowd that walks
round at random into a town where people live: everyone has a home, most
have a job with hours, and every day each one has a plan made from who they
are. LifeSim keeps the clock and says where each person goes; the crowd's
walkers (`khy::CrowdTown`, [BIG_CROWDS.md](BIG_CROWDS.md)) do the walking.

The demo is `demos/crowd_demo` (its README, "Life"): the POLYGON City town
with 3,000 people. The plan for the later phases (needs, shops with stock
and prices, friends and families, events, an optional narrator, wildlife on
the island) is in the research report
<https://claude.ai/artifact/W8axRsTEWuEJ9B23ox311Q>.

## What it does

- **The clock.** Town minutes, days of the week. `timeScale` is town seconds
  per real second (the demo's default 30: a day in 48 minutes). In the demo
  the sky follows it: the engine's day/night clock (`clock.*`,
  [MOODS.md](MOODS.md)) is set to the town's hour every frame.
- **Places** (`khy::LifePlace`): homes (households), shops, bakeries,
  cafes, corner shops, offices, the city hall, parks, the plaza, bus stops.
  Each has its door (a node of the walk map), opening hours, and, outdoors,
  the spots people there take (benches, tables, the audience) and a post for
  its outdoor worker (the hot dog stand, the busker's pitch).
- **Jobs** (`khy::LifeJobSlot`): so many people working there, from when to
  when, on which days. Openings go to the nearest-living of a few people
  still looking; office hours slide with the person (early birds come in
  early). Who is left is retired, at home, or works out of town (off to the
  bus stop in the morning); who doesn't fit in the town's homes lives out of
  town and comes in by bus.
- **People** (`khy::LifeResident`): a name, a home, a job and shift, and
  three traits: early bird or night owl, how sociable, how outgoing.
- **A day's plan** (from 04:00 to 04:00, everyone asleep at the start):
  sleep, get up, work (lunch out for office and hall workers, more likely the
  more sociable), an errand on the way home (only to places open then), the
  park, the plaza or a walk, home, perhaps out again after dinner (more on
  Friday and Saturday), bed. A day off: the bakery in the morning, out late
  morning and in the afternoon. Weekends sleep in.
- **Going places.** Each person sets off for the next step when it's time to
  walk there (the way's length at their speed, plus half the crossings'
  lights), so they arrive about on time: early birds are on the streets
  first, the rush hours come on their own. Arriving at a building they go in:
  the walker is hidden, costs nothing and isn't drawn. At an open space they
  take a free seat or walk round.
- **Saving.** `save()` is text with every person's state; `load()` takes it
  back (same places, same number of people) and puts the walkers where the
  people are. The demo keeps it in a save slot ([SAVING.md](SAVING.md)).
- **Deterministic.** The same seed, places and ticks give the same town
  (`stateHash`, tests/test_life_sim.cpp), on one thread or many.

## Using it

```cpp
#include "khy/BigCrowd.h"
#include "khy/LifeSim.h"

khy::CrowdTown town;           // the walkers: map, spots, populate (BIG_CROWDS.md)
khy::LifeSim life;
life.setPlaces(places, jobs);  // your town's places and the jobs they offer
life.settings().timeScale = 30.0f;
life.populate(town, seed, /*day*/ 0, /*hour*/ 7.5f);

// every tick, before the town's
life.step(dt, town);
town.step(dt, pool);

life.clockText();              // "Monday 07:42"
life.census();                 // how many asleep, at work, shopping, on the way...
life.describe(i);              // a few lines about person i
life.planText(i);              // their day
life.jumpTo(17.25f, town);     // skip ahead: everyone where their plan says
life.profile(i);               // their card (khy/LifeProfile.h): name, age, home, job, now, plan, needs, mood
khy::lifeProfileLines(life.profile(i)); // the card as lines for a panel
```

A profile (row 31b) is read from the sim each time, never stored. The age
comes from the seed and who they are (the retired 66 to 90, everyone else 18
to 65), so it is the same after a save and load. The needs are worked out
from their day so far: **rest** rises from when they got up (full after 16
hours), **food** from their last meal (getting up, lunch, dinner at home in
the evening; five hours), **company** from when they were last among people
(work, lunch, the shops, leisure; six hours, times how sociable they are).
The mood follows: asleep, tired, hungry, lonely, else relaxed, busy or
content. The crowd demo's animals have the same card (`Wildlife::profile`,
docs/WILDLIFE.md).

The demo's town is turned into places and jobs in
`demos/crowd_demo/src/TownLife.cpp`: one table of opening hours and jobs per kind
of place, easy to change.

## In the demo

The panel's **Life** section: the clock, the time speed (real time, x10, x30,
x60, x120), whether the sky follows the clock, jumps to 07:30, 12:15, 17:15
and 22:30, who is doing what, **Follow someone** (the camera follows a person
on their way somewhere, waits at the door when they go in, and the panel
shows who they are and their day), and **Save the town** / **Load it back**.
Click (or tap) anyone in town, or an animal at the edge, and the panel's
**Who is this?** shows their card (`LifeSim::profile`, `Wildlife::profile`),
kept up to date twice a second, with **Follow them** and **Close**.

At high speeds the walks take more town time (a 2-minute walk is an hour at
x30 and four at x120), so people set off earlier and more are on the streets.
That is the cost of seeing a day pass fast; x30 is the default for that.

## Interiors

A place can be furnished (`LifePlace::interior`): its people stay in sight
inside instead of being hidden at the door. Asleep they lie in one of its
`beds`, at work they stand at its `post` (behind the counter), and for
anything else (at home, lunch, shopping) they take one of its `seats` (a
chair, the couch, a shop's aisle or till). The spots are `CrowdSpot`s with
`inside` set ([BIG_CROWDS.md](BIG_CROWDS.md)): whoever claims one is there
at once, as if in through the door, facing the way the bed or chair faces,
at the floor's height. When the beds or seats are full the rest are in
another room (hidden as before). People move from the couch to bed without
leaving, keep the same bed every night, and a save brings them back to
their spots.

**Spots on the furniture itself** (khy/LifeSpots.h, row 31 step 2): a chair,
a bed or a counter can carry its spots in its interactions entry (the game's
interactions.json; the editor's Interactions view draws and moves the
shapes), so a room furnished by hand in the editor, a scene or a prefab is
lived in with no code knowing it. `khy::lifeSpots(table, things)` reads the
placed things: every **Sit** shape is a seat (on the floor under it, facing
its +z); on a thing tagged `bed` it is a place to sleep, on the shape's top;
the first **Use** shape on a thing tagged `counter` is where its staff
stand, side by side 0.85 m apart, as many as fit across it, and any more
are where customers stand (the till); every Use shape on a thing tagged
`browse` (a shelf) is where two customers stand. A copy's own tags win.
`khy::giveLifeSpots(places, rooms, spots, townIndex)` then hands each place
the beds, seats and post inside its room. The crowd demo still uses its
own lists below; it moves to these once its town is editor content.

The crowd demo furnishes (demos/crowd_demo/src/Interiors.h):

- **The five cottages** on the edge: a double and a single bed, a
  wardrobe, the kitchen, the couch, a table and chairs.
- **Every shop in town** (cafes, bakeries, shops and corner shops): a
  counter with its staff behind it; the cafes two tables of two, the
  bakeries a queue at the counter, the shops two shelves and the till.
- **The flats over the shops**: a living room seen through the windows
  (a couch, a rug, a table and chairs, a shelf). Nobody is seen in them yet:
  people at home are still hidden there.

All of it is Synty furniture (POLYGON Town, City, Office and Coffee Shop),
placed by measured bounds inside rooms of the modular buildings below.
The panel's **Walls off (see inside)** hides the walls, ceilings, roofs and
upper storeys and leaves the ground floors, so every shop and cottage shows
from above with its people. `KHY_CROWD_WALLS=0` starts with the walls off.
While the **Follow** camera follows someone into a furnished place (at a
bed, a seat or behind the counter, in sight), the walls go off by
themselves after 0.3 s and come back 0.8 s after they are out
(khy::AutoSeeInside, row 31). Walls you switched off by hand stay off, and
walls you put back while it has them off stay until the one followed is out
again. `KHY_OPTION_CROWD_AUTO_WALLS=off`: never by themselves (as before).

## Buildings

The shops, the flats and the cottages are not prefab buildings but are
built wall by wall from POLYGON Shops' modular pieces
(demos/crowd_demo/src/TownKit.h): 2.5 m walls (plain brick, a window, a wide
window, a doorway, a shop window and a shop window with its door), 2.5 m
floor and ceiling tiles, corner pillars, a cornice over the shops, awnings
and a parapet round the flat roof. A prefab is a facade on a box: some had
no windows, some no floors, and the rooms put into them stood half outside.
Built from pieces, every room has a floor, a ceiling, four walls and
windows, and the interiors are inside by construction (tests/test_town_kit.cpp
checks every piece of furniture and every spot against its room's walls).

A building is a grid of 2.5 m cells, each owned by a unit (a shop and the
flats over it, or a cottage). The walls go on the cell edges: an edge
between two units gets one plain wall, an edge to the outside gets a shop
window or a door on the street side of the ground floor and windows above
(`KitPlan::inside` says which side is the street). The cottages are
7.5 x 5 m, one room, the door towards the town, on a stone plinth that takes
up the hill under them.

The windows' glass is left out (the engine draws no see-through glass on
models yet), so the rooms and their lights show from the street. Without
POLYGON Shops installed each piece is a plain box of the same size and
colour, so the town, its rooms and lights work the same (the cloud's
pictures look like that).

## Varied buildings and the suburb (task 156b)

Until task 156b every shops block was the same ring of twelve 5 x 5 m
buildings with one roofline. Now a small building grammar
(demos/crowd_demo/src/TownGrammar.h) decides each building's shape on the kit's
own grid before the kit builder places a single piece, so whatever it
decides can be built from real Synty pieces and every room stays whole. The
research behind it is in research/procedural-buildings-156a.md; learned from
Parish and Müller 2001, Wonka et al. 2003 and Müller et al. 2006, written
anew.

- **Lots:** a block's buildable 20 x 20 m square is cut into lots: the four
  corners are 2 or 3 cells (5 or 7.5 m) along each street, the sides between
  them are split into lots 2 to 4 cells wide, no deeper than the shallower
  corner, so no two lots ever share a cell; a courtyard stays in the middle
  with a tree.
- **Heights:** each block has a density, 1 at the plaza and falling towards
  the town's edge (Parish and Müller's population map, one number a block).
  A lot is 2 storeys at the edge to 5 in the middle, a storey either way at
  random, corners one taller: 2 to 6 storeys.
- **Setbacks:** at 5 storeys and up the top floor steps back from each
  street side the lot is deep enough for, over a terrace with its parapet.
  The kit builder works out walls, floors, flat roofs and parapets from
  which neighbouring cells are filled on each storey, so a setback needs no
  special case (the mass model of Müller et al.).
- **Facades:** each building has one of six wall styles (the pack's brick
  and five tints: warm red, grey, sand, dark brown, pale green-grey) and one
  window pattern for all its upper floors (plain, alternating wide and
  plain, all wide, or a blank bay between pairs), so the windows line up
  floor over floor (Wonka et al.'s split grammar). Four of the six styles
  are drawn in POLYGON Office's plaster and trim walls (checked on soucouyant:
  their outside is their +z face, as the Shops walls'); `KHY_TOWN_OFFICE_WALLS=0`
  draws every building in the Shops brick.
- **Suburb:** the south row of blocks and the two blocks at its ends hold
  four detached houses each, one in each quarter, facing one of its two
  streets: 5 or 7.5 m wide, one or two storeys, a pitched roof in red clay,
  slate or brown with eaves, a front garden with a picket fence (POLYGON
  Town's, white or wood), a gate and a path to the door, a lawn round the
  house, hedges between the gardens, a tree at the back, a planter and a
  mailbox. Each house hugs its quarter's outside corner, so the gaps between
  neighbours open towards the block's middle and no two houses touch. One
  household lives in each; its ground floor is furnished and its rooms are
  lit in the evening. The suburb's pavements are quieter: trees instead of
  benches, one bus stop. The hall moved up beside the plaza, and the three
  office towers stand along the north edge.

One seed (`KHY_TOWN_SEED`, default 11) gives the same town every time.
`KHY_TOWN_VARIED=0` builds the old ring for before-and-after videos on the
same build; `KHY_TOWN_SUBURB=0` puts shops back on the south edge.
`KHY_CROWD_VIEW=suburb` walks the camera along the suburb's streets.
tests/test_town_grammar.cpp checks it: the same seed gives the same town,
lots never share a cell (300 seeds), the buildings differ, houses stand apart
with a gate in front of every door (200 seeds), and no tree, planter, fence
or hedge stands in a room.

The grammar runs once when the town loads; what costs frames is drawing.
The town has fewer, larger shops than before (about a hundred instead of
216) and so fewer room lights at night: 603 lights in the town instead of
920.

## Floor plans (task 156c)

Each house and flat is split into rooms (demos/crowd_demo/src/FloorPlan.h), on
the kit's 2.5 m grid so every inside wall stands on a cell edge and is a real
piece: POLYGON Town's `SM_Bld_House_InteriorWall_01..03` and
`SM_Bld_House_InteriorWall_Door_01` (plain stand-ins without the pack).

- **Houses**: one storey holds a hall, the living room, kitchen, a bedroom
  and the bathroom; two storeys have the hall, living room and kitchen
  downstairs, the bedrooms and bathroom upstairs, and a stair right behind
  the front door.
- **Flats**: over a side shop 3 or more cells along its street, a stair core
  at one end of the frontage: its own street door into a hall, the stair at
  the back, a landing on every floor with the flat's door off it. The shop
  keeps the rest of the ground floor. Over corners and narrow shops, a flat
  over the whole floor as before, now split into rooms.
- **How rooms are made**: the stair, hall or landing first; then each room of
  the storey's program grows from a seed cell (Lopes et al. 2010), living
  rooms towards the street, kitchens and bathrooms to the back, as
  rectangles first, then L shapes. The doors are a tree from the entrance
  (Merrell et al. 2010's rules: the hall, landing and living room give out
  the doors, a bathroom never opens off the kitchen).
- **Stairs**: one cell a storey, a U (task 156e): up the near half away from
  the room it opens to, round on a half landing along the back wall, up the
  far half towards that room again, so one steps off the top into the room
  above. The side it opens on has no wall at all, its outside walls no
  windows, and the last flight is railed off upstairs.
- **Furniture**: per room kind (bed, bedside table, wardrobe; couch,
  bookshelf, lamp; sink, oven, counters, fridge; bath, toilet, basin), each
  against a wall facing in, clear of every doorway and of each other; tall
  pieces only against blank walls, never in front of a window.

`KHY_TOWN_PLANS=0` gives task 156b's one room a storey, with the same
buildings. `KHY_CROWD_VIEW=plans` looks down on each house and stair core
in turn, five seconds each, with the walls off. tests/test_floor_plan.cpp
checks 600 houses and over 1000 flats.

## Rules per kind (task 156e)

Each kind of generation has its own rules, on the same base algorithms (the
kit grid, the grammar, the grown plans): demos/crowd_demo/src/TownRules.h, with
the defaults written out in demos/crowd_demo/rules/town_rules.json.

| Kind | Its rules |
|---|---|
| City | the built-up middle's radius, a tree in each block's courtyard, the lights' budget |
| Shops | corner widths, storeys at the edge and in the middle, a storey either way, corners taller, the least and most storeys, setbacks from which storey and lot depth |
| Apartments | a stair core from which frontage and storeys, at the frontage's far or near end, on corners too; lifts and from how many storeys (task 156i) |
| Shopping and office districts | as Shops, their own storeys (task 156i) |
| Houses | how often wide, how often two storeys (narrow and wide), the stair behind the door or in the back corner |
| Interiors | each room kind's furniture list (model, size, tall, room in front, how far it may shrink), the small room's list, a rug; the gaps to walls and pieces, a doorway's clear zone, the shrink step; the pack the rooms' and gardens' things come from first (`pack`: POLYGON_Town, task 156g) and per-model fits (`models`: turn and scale for a model bigger than the real thing or facing sideways) |

`KHY_TOWN_RULES=<file>` loads another set (a missing key keeps the default,
a misspelt one is an error and the defaults stay).

What every result must then pass is demos/crowd_demo/src/TownValidate.h's,
whatever the rules: every built cell has its floor (but a stair's hole) and
every top cell its roof; every outside edge has a wall and a stair's no
window; every cell is in one room and every room can be reached; the
stair's open side is open onto a room and no doorway is beside a flight;
furniture is inside its room, out of the doorways and the stair, not on
another piece, and tall pieces only stand against blank walls. The town runs
the checks as it is made: a plan that fails is drawn again, a piece of
furniture that fails is left out, and the log says how many ("town checks:
... buildings, 0 shell problems, 0 plan problems"). tests/test_town_rules.cpp
runs them over 24 whole towns and 200 seeds of houses, and breaks good
results on purpose to prove each check fires.

The floor plans' inside walls, stairs and furniture are left out past 70 m
from the camera (`KHY_TOWN_INTERIOR_FAR=<m>`, 0: never), where they are a few
pixels behind a window.

## Rooms and gardens that look lived in (task 156d)

After the furniture, each room is dressed by its kind's rules (TownRules.h):

- **Small things by Wave Function Collapse** (demos/crowd_demo/src/RoomClutter.h,
  on the engine's `khy/Wfc.h`): a 0.5 m grid over the floor that is still
  free (not furniture, the room in front of it, a doorway's way through or
  the stair). Each cell knows whether it is along a wall or in a corner.
  A plant goes in a corner, a laundry basket or a bin along a wall, a stool
  anywhere free; never two side by side, at most so many of each, and an
  empty cell's weight sets how full a room gets.
- **On the furniture**: a lamp or a book on the bedside table, a microwave,
  toaster or coffee machine on the counters, a pot on the oven, a TV on the
  drawers, a fruit bowl on the coffee table; they stand on the piece's own
  top, spread along its width.
- **A coffee table** in front of the couch, on the rug.
- **Pictures** on blank inside walls with nothing in front (a clock in the
  kitchen, a mirror in the bathroom), at eye height.
- **Back gardens**: flowers along the fences, a barbecue, deckchairs, a bird
  bath, a hose reel, by the same WFC scatter on a 1 m grid, never on the
  front path, the house or the tree.

Everything placed still passes the furniture checks (TownValidate.h) or is
left out. The log says how much: "town dressing: N small things in rooms
(WFC), N on furniture, N pictures, N garden things". `KHY_TOWN_DRESS=0`
gives the furniture only.

## Walls without seams (task 156f)

Each kit wall maps its tiling brick or plaster on its own, so the pattern
started again at every 2.5 m joint and 3 m storey and the joins showed (Kees
2026-11-15). demos/crowd_demo/src/KitUv.h maps the tiling surfaces of walls,
pillars, floors and ceilings again from where they are in the piece (a box
mapping by each face's direction) at the image's own scale, rounded so a
whole number of repeats fits 2.5 m along and 3 m up: pieces placed edge to
edge on the grid continue each other's pattern. Window frames, doors and
trims (on the atlas) keep their UVs. `KHY_TOWN_SEAMLESS=0` shows the old
mapping for a before and after.

## Hallways, stairs and lifts; districts (task 156i)

Kees (2026-11-15): "if you want to reach the last floor, you should be able
to reach that, whether it's by stairs or by elevator." Every building is
now walked through, and the town's checker rejects one that can't be:

- **What spans the floors first** (Hahn, Bhatt and Bidarra 2006, as Lopes
  et al. 2010 tell it): every lot of two storeys or more gets a stair core,
  corners and 2-cell fronts too. Offices (2 x 3 or 3 x 2 cells and more)
  and flats of 4 storeys or more (4 x 3 cells and more) get a lift against
  the back wall beside the stair, its door onto a lobby cell that joins the
  landing. The lift is a fixed room on every storey: its door
  (POLYGON Office's lift wall) on each, the car at its foot, no floor over
  the shaft.
- **Corridors** (Marson and Musse 2010, section 3.4): after the rooms grow
  round the core, a room that touches no hall, landing, corridor or living
  room gets a corridor carved to it from the circulation, out of rooms that
  stay in one piece. Two rooms of one size swap what they are when that gives
  both a way in (the bedroom by the landing, its bathroom off it as an
  en-suite). A floor is grown up to 32 times; then up to 32 more where a spare
  bedroom or office may become the corridor.
- **Doors from the circulation first** (Merrell et al. 2010's door tree,
  two phases): every room that touches a hall or landing gets its door from
  it; only then any door.
- **The check** (TownValidate.h `validateCirculation`): a building of 2+
  storeys with no stair or lift; a storey missing its stair or lift; a room
  not reached from the street through doorways, up the stairs and in the
  lift; a bedroom, bathroom, kitchen or office that opens only onto another
  such room (an en-suite bathroom, an office's own toilet are fine). A
  building it rejects is drawn again, like the other checks.

**Districts** (Parish and Müller 2001's density map, one rule a district):
the shops blocks next to the plaza are the **shopping district** (2 to 3
storeys, POLYGON Shopping Plaza's glass fronts); the north row and the
blocks by the towers are the **office district** (4 to 7 storeys, POLYGON
Office's walls, glass, lift doors, desks and a reception in the lobby;
office floors of desks off corridors); the rest is the **centre** (POLYGON
Shops), with the **suburb** of Town houses on the south edge. Each district
has its own rules in town_rules.json (`shopping_district`,
`office_district`; `city.districts`: false for one district).

`KHY_CROWD_VIEW=inside` walks in at an office's door, across its lobby, into
the lift and up to the top floor. `KHY_CROWD_FREE_EYE` and
`KHY_CROWD_FREE_LOOK` put the free camera anywhere for close-ups.
tests/test_town_circulation.cpp checks 24 towns: 0 problems, a stair in
each of the 2634 buildings of 2+ storeys, 534 lifts.

## Lights at night

The town lights itself with the engine's many lights (khy/ClusteredLights.h,
`Lighting::manyLights`): a warm lamp under the arm of each of the 200 street
lamps (and a glowing bulb you can see), a ceiling light in every shop and a
light in each flat. Street lamps come on when the sun is low (about ten
degrees up, so the Light row's sunset lights them too). A shop is lit while
it is open (half an hour either side of its hours), day or night, so a lit
shop at night is one you can go into: the cafes and corner shops till 23:30.
Each flat's household has its own evening: on between 16:30 and 19:30, off
between 21:30 and 01:30. The panel's **Lights** row chooses at night, always
on or off, **Light brightness** scales them all, **Lamp glow** the street
lamps' lenses (task 133e: at their old glow of 6 a lens next to the camera
was a white box; now about 2, warm), **Lamps fade with distance** whether
the street lamps fade like real light (on; task 133f: off, each lit an even
round pool 9 m across and stopped, and the dark gaps between pools showed
as diagonal bands on the shop fronts), and a line says how many are on.
`KHY_TOWN_LIGHTS=night|on|off`, `KHY_TOWN_LIGHT_BRIGHT=<x>`,
`KHY_TOWN_LAMP_GLOW=<x>` and `KHY_TOWN_LAMP_FADE=0` set them from the start, `KHY_TOWN_FLATS=0` leaves the flats unfurnished (to
measure what their furniture costs).

Most lights cast no shadows (the engine has four point-shadow slots), so a
street lamp also lights the room behind the wall nearest it a little. The
nearest lit street lamps do (next section).

A street lamp always hangs from a pole: POLYGON City's
`SM_Prop_LightPole_Base_01` when the pack is there, else a pole of plain
shapes of the same height and reach (the log's `lights:` line counts those).

## The night (task 133b)

The night is lit by everything at once, the way the day is by the sun and
its sky:

- **The moon** is the key light at night (`lights[0]`, khy::DayNight): blue,
  from high up opposite the sun, with its shadows. Its strength follows the
  phase (a full moon the brightest, a half about a third, a new moon only a
  little starlight) and `clock.moonLight` (0 to 3).
- **The moonlit sky** glows a deep blue that fills the shadows (the sky's
  ambient light and reflections), also by the phase, scaled by
  `clock.moonSky` (0 to 3).
- **Clouds** dim both: the weather takes the moon's light down
  (`WeatherType::sunlight`: clear 1, partly cloudy 0.85, overcast 0.45, storm
  0.18) and covers the stars and the moon's disc, and clouds in front of the
  moon leave a quarter of the sky's glow. A clear night with a full moon is
  the brightest; an overcast one is dark, lit mostly by the lamps and windows.
- **The street lamps, shops and flats** as above; the nearest lit street lamps
  (two by default) light from a key slot with point shadows, so people, poles
  and trees near you throw shadows on the pavement. They move to the nearest
  ones as you walk.
- **The shops you look into** (task 133i): the nearest lit shops whose street
  side faces you (two by default, within 25 m) light from a key slot with
  point shadows too: the counter, the shelves and the staff throw shadows, the
  walls keep the light in, and the window's opening shapes the light on the
  pavement. Lamps and shops share the engine's four point-shadow maps
  (`ShadowMap::kMaxPointShadows`); when more want one, the nearest win.
- **Room lights stay in their rooms** (task 133i): a shop's, a flat's or a
  cottage's light without shadows is kept to its room's box
  (`khy::Light::clipCentre/clipHalf/clipYaw`, one test in the many-light
  loop). Before, a shop's 7 m light shone through the walls: an open shop lit
  the closed one next door at about 60% of its own light, and the flats over
  it. A shop's box reaches 4.5 m out over the pavement in front of its window,
  about where its light fades out anyway, so its pool on the pavement stays.
- **Shadows near what you see** (task 133i): the flights and the shops tour
  place the camera after every module's update (`Application::setCameraDirector`),
  so the demo picked its shadowed lamps near the orbit camera's spot, not near
  the view. It now picks them near where the last frame was seen from.
- **People in the lamps' and shops' shadows** (task 133i): the crowd drew no
  point-light shadows at all, so the clerks and passers-by cast none from a
  street lamp or a shop. Now the people the view draws at their nearest level
  (within about 30 m) are drawn into each shadowed light's six faces
  (`BigCrowdModule::Settings::pointShadows`, the Look panel's "People in lamp
  and shop shadows", `KHY_CROWD_POINT_SHADOWS=0` to measure it).
- **Nobody stands inside another** (task 133i): indoors nobody's avoidance
  moves people, so their places keep them apart. The two behind a counter
  stand side by side 0.85 m apart (`khy::CrowdSpot::row`); in the old 0.25 m
  spread they stood 0.32 m apart, shoulders inside each other. Tests:
  `LivingTown.NobodyIndoorsStandsInsideAnother`, `LifeSim.NoTwoPeopleIndoorsOverlap`,
  `LivingTown.RoomLightsStayInTheirRooms`.

The panel's Life section: **Lamp shadows** (off, 1 to 4 nearest), **Shop
shadows** (off, 1 to 4 nearest), **Room lights stay in their rooms**, **Moon**
(full, half, crescent, new), **Moonlight** and **Moonlit sky** (0 to 3);
the Weather row picks clear or cloudy. From the start: `KHY_MOON=full|half|
crescent|new`, `KHY_MOON_LIGHT=<x>`, `KHY_MOON_SKY=<x>`, `KHY_LAMP_SHADOWS=0..4`,
`KHY_SHOP_SHADOWS=0..4`, `KHY_TOWN_ROOM_CLIP=0` (the old leaking room lights) and `KHY_CROWD_WEATHER=clear|partly_cloudy|overcast|...`.

What it costs: the moon and its sky cost nothing extra (the key light and the
sky were there already); the many lights are clustered (each pixel only walks
the lamps whose cell it is in); each shadowed lamp is six shadow passes over
what is within its 12 m reach, a shop's over its room and the pavement in
front (about 7 m). `KHY_LAMP_SHADOWS=0` and `KHY_SHOP_SHADOWS=0` measure them.
The room boxes make the cells list a room's light only out to its room's far
corner, so they cost less than nothing on the cells' side.
Task 148c: each shadowed lamp or shop now gathers the copies within its
reach once a frame and its six faces test only those (before, every face
tested all ~53,000 copies of the town: 10 ms of the frame's CPU, which
made the night street miss 60 fps with the GPU at 13.9 ms).
`KHY_POINT_SHADOW_CULL=0` measures the old way; the Look panel's
"Depth prepass (town)" (`KHY_DEPTH_PREPASS=1`) is off until it measures
faster on a real GPU.

Task 148d: the bench's p95 under vsync was not slow frames. The GPU took
14.2 ms every frame; the CPU's intervals swung 13.8 / 19.5 ms in pairs (two
refreshes) while the screen got a new picture every refresh. The bench CSV
now adds `missed_refreshes` and `shown_p95_ms` (khy/FramePacing.h): judge a
vsync run by those (0 and 16.67 at 60 Hz = smooth).

Lying down: the crowd bodies' library (UAL1) has no sleep loop, so a
sleeper is the last frame of its fall (`death01@end`) held still and laid
straight on the bed. UAL2's lying-down (`idletolay@end`) is used first
when a body has it.

## What it costs

Measured in the cloud (one run of a whole day, 3,000 people, x30, 30 ticks
a second, 4 threads; see the table in demos/crowd_demo/README.md): LifeSim's
part of a tick is a small fraction of the town's walking, and indoors people
cost nothing on the GPU. Real-GPU numbers come from soucouyant.

## Not yet (the next phases)

- Needs (hunger, energy, fun, social) choosing what to do through
  `khy::ai::Utility` curves, and smart places that advertise what they give.
- Commerce: money, wages, stock and prices, deliveries.
- Relationships: friends who meet up, families, couples; events (a market,
  a festival); weather (shelter in the rain).
- A sim level of detail for towns bigger than the camera sees.
- An optional narrator (llama.cpp, a small FOSS model) that tells the town's
  news from a log of what happened.
- Wildlife round the town is built: [WILDLIFE.md](WILDLIFE.md), with cottage households (homes marked `first` are lived in before the flats) and farmers (`LifeJob::Farmer` at the `Farm`'s post).
- More clips for the crowd bodies (eating, carrying shopping, a real sleeping loop).
- People seen at home in the flats (beds, couch); the camera taking the walls off by itself when it follows someone in.
- The kit's buildings merged into one model per block (fewer instances), if the soucouyant numbers ask for it.
