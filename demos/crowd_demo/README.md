# Crowds

Thousands of people (an optional paid city characters pack) living in a small town, and a plane of up
to two million that the GPU moves itself, with or without collision. Built
on `khy::BigCrowdModule` (docs/BIG_CROWDS.md).

## Run

```sh
cd build/bin
./demos/crowd_demo
```

POLYGON City (`POLYGON_City_Characters` and the city's source files) is found
in `assets/synty/` or `KHY_ASSETS_DIR` / `KHY_SYNTY_DIR`, never copied or
committed. Without it the animation library's mannequins walk a plain board.
The shops, flats and cottages are built from POLYGON Shops' modular pieces;
without that pack they are plain boxes of the same sizes.

## Benchmark (for a friend's PC)

One command, the same on every system, from the folder with the programs (`build/bin`, or the unpacked download):

```sh
./demos/crowd_demo --benchmark
```

On Windows: `demos\crowd_demo.exe --benchmark`. It starts straight in the town (no menu), waits until the town and
its wild edge stand, then flies a fixed one-minute path (round the town over the rooftops, down the shopping street,
round the lake, back from the farm) and measures 60 s after a 3 s warm-up, uncapped (no vsync). `--benchmark=120`
measures longer. Then it quits, and the last lines of its log say how it went:

```
benchmark: frame 11.20 ms avg, 14.90 ms p95, 1% low 52.3 fps (19.12 ms), against a 16.7 ms budget (60 fps): within it for 95% of frames, over it in the slowest moments
crowd benchmark done: ...; report .../benchmark/crowd_benchmark_<date>.json
```

The report (the engine's benchmark report, docs/BENCHMARKS.md: the PC, its GPU and driver, every module's time,
the hitches and the slowest and fastest seconds' pictures) is the file to send back. It needs POLYGON City and the
Shops pack in `assets/synty/` (or `KHY_ASSETS_DIR`), as the town does; without them it measures the plain boxes, and
the log says so at start.

## The scenes

**Town** (default, 3000 people): 25 blocks of 30 m on a 210 m square. Shops
with one to five floors of flats, three office towers, the city hall, two
parks, a plaza in the middle and a suburb of detached houses along the south
edge. Each shops block is cut into lots of their own widths, depths and
heights round a courtyard (TownGrammar.h, docs/LIVING_TOWN.md "Varied
buildings and the suburb"), built wall by wall from POLYGON Shops' modular
pieces (TownKit.h, "Buildings"): glass shop fronts with a door and an awning,
windows round the flats in each building's own pattern and wall colour,
taller corners, the top floor stepped back on the tallest, a floor and a
ceiling in every room. The suburb's houses have pitched roofs, gardens,
picket fences and hedges. One seed (`KHY_TOWN_SEED`) gives the same town
every time; `KHY_TOWN_VARIED=0` the old ring of alike shops. Every shop is furnished inside, the flats have
living rooms you see through their windows, and at night the street lamps,
the open shops and the flats light up (docs/LIVING_TOWN.md "Lights at night"), the moon lights the streets by its phase and clouds dim it ("The night"). People walk the pavements, wait for green at the
crossings (each light 18 s), sit on benches, wait at bus stops, look in shop
windows, queue at the hot dog stand, watch the busker in the plaza and cheer,
dance in the park, eat at the tables and stop to talk when they meet.

**Life** (the town, on by default; docs/LIVING_TOWN.md): the 3,000 people
live there. Everyone has a home in the flats over the shops (who doesn't fit
lives out of town and comes in by bus), most have a job with hours (shops,
bakeries, cafes, corner shops, three office towers, the city hall, the hot dog
stand, the busker, street sweepers; some work out of town and take the bus),
and each day a plan from who they are: up early or late, work, lunch out,
an errand on the way home, the park or the plaza, home, out again in the
evening, bed. Indoors they aren't drawn, so the streets fill at the rush
hours, the plaza at lunch, and they empty at night; the sky follows the
town's clock (a day in 48 minutes at the default x30). A whole weekday of
it, from the cloud run (3,000 people, x30):

| Hour | Asleep | At home | At work | Out (park, plaza, walk) | On the way |
| --- | --- | --- | --- | --- | --- |
| 06 | 2,564 | 342 | 35 | 0 | 59 |
| 08 | 2 | 1,743 | 396 | 0 | 846 |
| 10 | 0 | 1,194 | 1,464 | 2 | 338 |
| 12 | 0 | 845 | 1,035 | 241 | 858 |
| 17 | 0 | 1,675 | 335 | 174 | 752 |
| 20 | 0 | 2,009 | 142 | 314 | 535 |
| 23 | 1,568 | 1,283 | 46 | 0 | 103 |
| 02 | 3,000 | 0 | 0 | 0 | 0 |

What it costs (cloud Xeon, 4 threads): the town's life about 0.02 ms a
tick, the walking about 0.2 ms, at 30 ticks a second: about 0.1 ms of each
16.7 ms frame at 60 fps.

**Wild edge** (the town, on by default; docs/WILDLIFE.md): round the town,
meadows and forest, a lake, a farm with its animals and five cottages, and
about 180 animals from the Unity packs (deer, moose, boar, a wolf pack,
bears, foxes, rabbits, raccoons, a cougar, squirrels, beavers): each with
its hours, needs and feelings. Grazers crop the grass, hunters kill and drag
their kills home, rabbits and foxes go underground, wolves howl at dusk.

A sent copy can't carry the Unity packs. It shows the farm only: sheep, cows,
pigs and horses from Quaternius' Farm Animal Pack
([quaternius.com/packs/farmanimal.html](https://quaternius.com/packs/farmanimal.html),
CC0), listed in [data/wildlife_shipped.json](data/wildlife_shipped.json). The
pack goes in `assets/synty/Farm Animals Animated  by Quaternius/`; the export
cooks the four animals it opens. Sheep and pigs have no walk clip, so they hop.
A PC without the Unity packs shows the same.

**Plane (stress)**: 1,000 to 2,000,000 people moved by one compute pass.
Collision on: everyone keeps out of the others' way through a grid of 1 m
cells. Scenario "Two crowds cross": half start on each side and walk through
each other.

**World around it** (on by default; off: the bare checkerboard of 20 m
squares): the square the crowd fills gets a ring road, a pavement with
lamps, benches and bins, parked cars, and four districts of buildings facing
it, each from its own packs (north city: City, Town, Shops, Coffee Shop,
Casino, Heist, Office...; east sci-fi: SciFi City, Scifi Space, Mech, Kaiju;
south fantasy: Viking Realm, Dungeons Realms, Goblin War Camp, Pirate, Frog
Shrine...; west country: Farm, Horror Carnival, Kids, Generic, Starter...).
A district whose packs aren't installed gets the city's. Beyond them trees
and rocks to the horizon (Meadow Forest, Alpine Mountain, Arid Desert), and
in the crowd fountains, statues, stalls and trees every 70 m or so that the
people walk round (`BigCrowdModule::Plane::obstacles`). Models are chosen
once from whatever is installed (CrowdWorld.cpp: whole buildings only, by
name and size, and only ones with something on at least three sides, their
plainest side turned to the fields: `worldSideDetail`); the log says how many
of each it found.

**The island and the sky** (both scenes; panel "Island and sky"): what is
built stands on a plain in the middle of an island 4 to 16 km across
(`scripts/island.lua`, the engine's terrain with `island` and `plain`, and
`water.sea`): mountain ranges round the plain with snow on the tops and
valleys between them open to the coast, beaches, and the open sea to the
horizon. Trees from the NatureBiomes packs (Meadow Forest low down, Alpine
pines higher up) or POLYGON City's. The weather (clear, partly cloudy, the
default, overcast, rain, storm, fog), the clouds (3D by default, or the flat
layer) and the light (clear day, the default, morning, golden hour, sunset)
are the engine's: rain wets the streets, clouds cast shadows, and players turn
any of it down in Settings. Off ("Island"), the flat ground of before.

**Drone** (the plane's camera): a loop from high over the ring road, where
the whole crowd and the city round it are in view, down into the crowd
just over the heads, round the things standing there, and up again; it
looks round as it flies, side to side low down and at the crowd from high up.

The big number at the top left is the frame rate (green holds 60, amber 30,
red under): the panel's "FPS on screen" turns it off or adds the frame time.
It is the engine's own readout, in every game's Settings too.

## Controls

Every demo uses the same layout, the usual third-person one ([docs/INPUT.md, "Demo controls"](../../docs/INPUT.md#demo-controls)). The bar at the bottom of the screen says what each button does right now, with the picture of the button for the keyboard or the controller in your hands, and lights a button up while it is pressed. What they do here:

| What | Keyboard / mouse | Controller |
|---|---|---|
| Move the view | W A S D | left stick |
| Turn the camera | right-drag | right stick |
| Move faster | hold Shift | click the left stick |
| Camera closer / further | wheel | d-pad up / down |
| Town / Plane (stress) | Tab / ` (left of 1) | RB / LB |
| Camera view (moving or turning makes it Free) | X or Q / Z, keys 1-9 | d-pad right / left |
| Settings panel | F3 | View |
| Pause menu (Controls page: rebind, Reset) | Esc | Start |
| Controls bar big / small | H | - |

The demo hangs its own jobs on the shared actions in [CrowdDemoModule.cpp](src/CrowdDemoModule.cpp) through `khy::DemoControlsModule` (`onPress`, `items`, `scenes`, `prompt`); rebindings are saved next to the demo and the pause menu's Controls page has Reset.

## The panel

| Row | What |
| --- | --- |
| Scene | Town or Plane |
| Camera | Fly over (round the town, dipping between the roofs), Street level (down a street at eye height), Plaza (town) / in the crowd (plane), Free (the engine's drone camera, also F4 or a controller's Share button: WASD or the left stick to fly level, Space/E and C/Q or the triggers up and down, Shift faster, right-drag or the right stick to turn, middle-drag to slide, wheel or d-pad up/down closer; it eases up to speed and glides to a stop, docs/INPUT.md "Drone camera". An exported game has no drone camera: the row reads Free camera and is an orbit camera, without F4), Drone (the plane), Follow someone (the town) |
| FPS on screen | the big frame-rate number top left: off, frames a second, with frame time |
| Frame | average and 95th percentile frame time against the 16.7 ms a 60 fps frame has, GPU time, the town's tick |
| People | how many are in view at each level of detail, triangles, draw calls |
| Life | the living town on or off, the clock, time speed, sky follows the clock, jump to 07:30 / 12:15 / 17:15 / 22:30, who is doing what, Follow someone (their job, home, what they're doing and why, their day), Save the town / Load it back |
| Town | people (100 to 30,000), keep apart, personal space, how often they stop and chat, the crossing lights |
| Wild edge | wildlife on or off, how many, hunting, kills dragged home, every kill goes limp, births, the clock and its cost, grass eaten, Follow an animal, the count per species, what happened lately |
| Plane | people, world around it, collision, scenario, personal space |
| Island and sky | island on or off, weather, clouds (flat or 3D), light |
| Look and cost | levels of detail, far people as cards, detail distance, shadows (none / nearest / near and mid / every mesh), shadow and draw distance, motion vectors, show people |

## For tests

| Variable | |
| --- | --- |
| `KHY_CROWD_SCENE=plane` | start on the plane |
| `KHY_CROWD_PEOPLE=<n>` | the town's people |
| `KHY_CROWD_PLANE=<n>` | the plane's (the nearest size at or under it) |
| `KHY_CROWD_COLLIDE=0` | the plane without collision |
| `KHY_CROWD_CROSS=1` | the plane's two crowds |
| `KHY_CROWD_VIEW=fly\|street\|plaza\|free\|drone\|follow\|shops\|suburb\|plans\|inside\|block` | the camera: fly (the flight over the town, the default), street, plaza, free (yours, stays put until you move it), drone, follow, shops (into the open shops), suburb (along the suburb's streets), plans (from above over each house and stair core, walls off; task 156c), inside (in at an office's door, across the lobby, up in the lift to the top floor; task 156i; 156j: the lift's doors open for you, shut behind you and the car rides up with you) (block (one suburb block framed whole from the south and above: the rows of houses, yards and bike paths of `KHY_TOWN_REGION=dutch`, the same picture without it to compare) (the plane starts with the drone) |
| `KHY_TOWN_STREAM=0\|1`, `KHY_TOWN_BUDGET_MS=<ms>` | task 217: the town is planned (and its model files parsed) on a worker thread, then built a few milliseconds a frame behind the title menu (task 217b: what a 60 fps frame has left, 1.5-12 ms; `KHY_TOWN_BUDGET_MS` fixes it) under a bar at the top; 0 builds it all at once (the default for benchmarks and runs with `KHY_SHOTS` or `KHY_FIXED_DT`) |
| `KHY_CROWD_FREE_EYE=<x,y,z>\|lift\|stair`, `KHY_CROWD_FREE_LOOK=<x,y,z>` | with `KHY_CROWD_VIEW=free`: where the camera starts and what it looks at (metres, the town's frame), for close-ups; `lift`/`stair`: 2.2 m in front of the first lift door or stair (task 156i) |
| `KHY_TOWN_DISTRICT_KITS=0` | every building in POLYGON Shops' kit and the centre's paints (task 156i: by default the shopping district by the plaza has Shopping Plaza's glass fronts and the office district POLYGON Office's walls, glass and lift doors; task 156j: each district its own paints too, the offices cool stone and steel, the shopping streets cream and terracotta) |
| `KHY_TOWN_GLASS=0` | the windows and shop fronts without glass, open frames as before task 156j (by default their glass is drawn see-through, one mesh for the town, after everything opaque) |
| `KHY_TOWN_REGION=dutch` | a regional style pack (task 206, docs/REGIONAL_STYLES.md): the suburb as rows of joined houses with front and back gardens, a bike path along every block side; `none` is the default |
| `KHY_TOWN_SEED=<n>`, `KHY_TOWN_VARIED=0`, `KHY_TOWN_SUBURB=0` | the town (task 156b): another seed gives another town (the same seed, the same town); 0 builds the old ring of alike shops / no suburb |
| `KHY_TOWN_BLOCKS=<n>` | blocks per side, 1 to 12: 5 on a PC, 3 in a browser (it plans on one core; 5 took over a minute there) |
| `KHY_TOWN_PLANS=0` | one furnished room a storey instead of the floor plans (task 156c: rooms, inside walls, doors, stairs, stair cores for the flats) |
| `KHY_TOWN_RULES=<file>` | each kind of generation's rules from a JSON file (task 156e; the defaults: `rules/town_rules.json`); a bad file logs its error and keeps the defaults |
| `KHY_TOWN_INTERIOR_FAR=<m>` | the floor plans' inside walls, stairs and furniture are left out past this many metres from the camera (default 70, 0: never) |
| `KHY_TOWN_DRESS=0` | the rooms with their furniture only (task 156d: by default each room also gets its small things by Wave Function Collapse, things on the furniture, pictures, a coffee table, and the back gardens their things) |
| `KHY_TOWN_SEAMLESS=0` | the kit's walls, pillars and floors with their files' own UVs (task 156f: by default their brick and plaster run on over the joints, no seams) |
| `KHY_TOWN_OFFICE_WALLS=0`, `KHY_TOWN_OFFICE_FLIP=1` | every building in the Shops brick (by default four of the six styles use POLYGON Office's plaster and trim walls); flip turns the Office walls round (wrong on the real pack: kept for checks) |
| `KHY_LIFE=0` | no life: people wander the pavements as before |
| `KHY_LIFE_HOUR=<h>` | the town's clock starts at this hour (Monday; default 7.5) |
| `KHY_LIFE_SPEED=<x>` | time speed: 1, 10, 30 (default), 60 or 120 |
| `KHY_LIFE_SKY=0` | the sky keeps the Light row's light instead of following the clock |
| `KHY_LIFE_STATS=<file.csv>` | who is doing what, a row every town hour |
| `KHY_WILD=0` | no wild edge |
| `KHY_WILD_DENSITY=<percent>` | how many animals (100) |
| `KHY_WILD_FOLLOW=1` | the camera follows an animal that is drawn (the log names it: `KHY_WILD_FOLLOW: the camera follows a ...`); with no animal drawn (their packs missing) the log says so and the camera stays where it was |
| `KHY_WILD_KILL=<s>` | that many seconds after the wild edge stands, the followed animal (else the first one drawn) is killed, once, as a hunt's prey (for a film of a kill going limp, row 30; no hunter drags it). The log: `KHY_WILD_KILL: a <species> (animal N) killed for the film` |
| `KHY_CROWD_FOLLOW=inside` | the Follow camera first picks someone walking into a furnished place (a shop, or a home with its furniture), so the walls come off by themselves when they get there; nobody on the way yet: it looks again every 2 s (row 31; the log: `follow: resident N walks into a furnished place`) |
| `KHY_OPTION_CROWD_RAGDOLL_KILLS=off\|all` | a kill of a species with no death clip goes limp (a ragdoll on the island's ground) and is dragged home by the neck (row 30); `all`: every kill does (the panel's "Every kill goes limp"); `off`: never, and no physics world at all (as before). A species whose bones the ragdoll doesn't know keeps its death pose; the log names its bones, and data/wildlife.json's `"ragdoll": {"hips", "torso", "shoulders", "neck", "head", "upperLegs", "lowerLegs", "feet", "tail"}` maps them (Quaternius' farm animals need none) |
| `KHY_OPTION_CROWD_CLICK_PROFILE=off` | a click in the town picks nobody (row 31b: a click or tap on a person or an animal opens their card in the panel's "Who is this?": name, age, home, job, what they're doing, their day, needs and mood) |
| `KHY_CROWD_PROFILE=<n>\|a<n>` | the n-th resident's card (or with `a`, the n-th animal's) open from the start, for a film of the card |
| `KHY_OPTION_WILD_WEATHER=off` | the animals don't notice rain or storms (row 32: heavy rain or a storm sends them to shelter at their dens, burrowers underground, cows, horses and moose lie low where they are; docs/WILDLIFE.md) |
| `KHY_CROWD_WALLS=0` | the buildings' walls off (see the cottages, cafes, bakeries and shops inside from above) |
| `KHY_OPTION_CROWD_AUTO_WALLS=off` | the walls no longer go off by themselves while the Follow camera follows someone inside a shop or cottage (row 31; as before) |
| `KHY_TOWN_LIGHTS=night\|on\|off` | the street lamps, shops' and flats' lights (default: at night) |
| `KHY_TOWN_LIGHT_BRIGHT=<x>` | times their brightness (1) |
| `KHY_TOWN_LAMP_GLOW=<x>` | times the street lamps' lens glow (1; 0 = unlit glass) |
| `KHY_TOWN_LAMP_FADE=0` | street lamps light an even 9 m pool, as before task 133f (1: they fade with the square of the distance out to 12 m) |
| `KHY_LAMP_SHADOWS=0..4` | how many of the nearest lit street lamps cast shadows (2) |
| `KHY_SHOP_SHADOWS=0..4` | how many of the nearest lit shops you can see into cast shadows (2; they share the four point-shadow maps with the lamps, nearest first; task 133i) |
| `KHY_CROWD_POINT_SHADOWS=0` | people cast no shadows from the shadowed street lamps and shops (1: the nearest people in view do; task 133i) |
| `KHY_TOWN_ROOM_CLIP=0` | shop, flat and cottage lights shine through the walls as before task 133i (1: each stays in its room) |
| `KHY_MOON=full\|half\|crescent\|new` | the moon's phase at night (full) |
| `KHY_MOON_LIGHT=<x>` / `KHY_MOON_SKY=<x>` | times the moon's light (0.35) / the moonlit sky's glow (1); 0 to 3 |
| `KHY_TOWN_FLATS=0` | the flats without furniture |
| `KHY_UNITY_DIR=<folder>` | the Unity packs (else assets/unity-store) |
| `KHY_WILD_SOURCE=shipped` | the CC0 farm animals a sent copy shows, even with the Unity packs here (the export records with this) |
| `KHY_CROWD_WORLD=0` | the plane without the world round it |
| `KHY_CROWD_ISLAND=0` | no island: the flat ground of before |
| `KHY_CROWD_WEATHER=<name>` | clear, partly_cloudy, overcast, rain, storm or fog |
| `KHY_CROWD_CLOUDS=0` | the flat cloud layer instead of 3D clouds |
| `KHY_CROWD_SKY=photo` | the light's photo sky (its own fixed clouds; weather and the Clouds choice no longer change the sky) |
| `KHY_CROWD_LIGHT=<name>` | clear_day, morning, golden_hour or sunset |
| `KHY_CROWD_SWITCH=<frame>` | the other scene at that frame (what the bench does between its town and plane rows) |
| `KHY_CROWD_PANEL=0` | start with the panel and the controls bar hidden (videos, screenshots; `KHY_CONTROLS_BAR` still sets the bar) |
| `KHY_CROWD_BENCH=<file.csv>` | every size in turn, a row each, then quit (docs/BIG_CROWDS.md "Benchmark") |
| `KHY_CROWD_BENCH_TOWN=1` | with KHY_CROWD_BENCH: only the town at 3,000 people (one row; to measure a night setting) |
| `KHY_CROWD_BENCH_SECONDS=<s>` | with KHY_CROWD_BENCH: each row measured that long (default 6; 20 gives a steadier p95 and p99) |
