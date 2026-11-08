# Crowds

Thousands of POLYGON City people living in a small town, and a plane of up
to two million that the GPU moves itself, with or without collision. Built
on `kke::BigCrowdModule` (docs/BIG_CROWDS.md).

## Run

```sh
cd build/bin
./crowd_demo
```

POLYGON City (`POLYGON_City_Characters` and the city's source files) is found
in `assets/synty/` or `KKE_ASSETS_DIR` / `KKE_SYNTY_DIR`, never copied or
committed. Without it the animation library's mannequins walk a plain board.

## The scenes

**Town** (default, 3000 people): 25 blocks of 30 m on a 210 m square. Shops
with one to three floors of flats, office towers, the city hall, two parks
and a plaza in the middle. POLYGON City's shops and flats are fronts on a
plain box, made to stand in a row, so each shop block is built solid: every
column in it has the same floors, the middle is filled to just under the
roofs, and each corner has a flat facing each street (the one nudged 15 cm
past the other's plain side), so only fronts show from the street and one
roof colour from above. People walk the pavements, wait for green at the
crossings (each light 18 s), sit on benches, wait at bus stops, look in shop
windows, queue at the hot dog stand, watch the busker in the plaza and cheer,
dance in the park, eat at the tables and stop to talk when they meet.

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

## The panel

| Row | What |
| --- | --- |
| Scene | Town or Plane |
| Camera | Fly over (round the town, dipping between the roofs), Street level (down a street at eye height), Plaza (town) / in the crowd (plane), Free (mouse: drag to turn, wheel to zoom), Drone (the plane) |
| FPS on screen | the big frame-rate number top left: off, frames a second, with frame time |
| Frame | average and 95th percentile frame time against the 16.7 ms a 60 fps frame has, GPU time, the town's tick |
| People | how many are in view at each level of detail, triangles, draw calls |
| Town | people (100 to 30,000), keep apart, personal space, how often they stop and chat, the crossing lights |
| Plane | people, world around it, collision, scenario, personal space |
| Island and sky | island on or off, weather, clouds (flat or 3D), light |
| Look and cost | levels of detail, far people as cards, detail distance, shadows (none / nearest / near and mid / every mesh), shadow and draw distance, motion vectors, show people |

## For tests

| Variable | |
| --- | --- |
| `KKE_CROWD_SCENE=plane` | start on the plane |
| `KKE_CROWD_PEOPLE=<n>` | the town's people |
| `KKE_CROWD_PLANE=<n>` | the plane's (the nearest size at or under it) |
| `KKE_CROWD_COLLIDE=0` | the plane without collision |
| `KKE_CROWD_CROSS=1` | the plane's two crowds |
| `KKE_CROWD_VIEW=street\|plaza\|free\|drone` | the camera (the plane starts with the drone) |
| `KKE_CROWD_WORLD=0` | the plane without the world round it |
| `KKE_CROWD_ISLAND=0` | no island: the flat ground of before |
| `KKE_CROWD_WEATHER=<name>` | clear, partly_cloudy, overcast, rain, storm or fog |
| `KKE_CROWD_CLOUDS=0` | the flat cloud layer instead of 3D clouds |
| `KKE_CROWD_LIGHT=<name>` | clear_day, morning, golden_hour or sunset |
| `KKE_CROWD_SWITCH=<frame>` | the other scene at that frame (what the bench does between its town and plane rows) |
| `KKE_CROWD_PANEL=0` | start with the panel hidden (videos, screenshots) |
| `KKE_CROWD_BENCH=<file.csv>` | every size in turn, a row each, then quit (docs/BIG_CROWDS.md "Benchmark") |
