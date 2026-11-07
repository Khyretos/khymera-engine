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
and a plaza in the middle. People walk the pavements, wait for green at the
crossings (each light 18 s), sit on benches, wait at bus stops, look in shop
windows, queue at the hot dog stand, watch the busker in the plaza and cheer,
dance in the park, eat at the tables and stop to talk when they meet.

**Plane (stress)**: 1,000 to 2,000,000 people on a checkerboard of 20 m
squares, moved by one compute pass. Collision on: everyone keeps out of the
others' way through a grid of 1 m cells. Scenario "Two crowds cross": half
start on each side and walk through each other.

## The panel

| Row | What |
| --- | --- |
| Scene | Town or Plane |
| Camera | Fly over (round the town, dipping between the roofs), Street level (down a street at eye height), Plaza (town) / in the crowd (plane), Free (mouse: drag to turn, wheel to zoom) |
| Frame | average and 95th percentile frame time against the 16.7 ms a 60 fps frame has, GPU time, the town's tick |
| People | how many are in view at each level of detail, triangles, draw calls |
| Town | people (100 to 30,000), keep apart, personal space, how often they stop and chat, the crossing lights |
| Plane | people, collision, scenario, personal space |
| Look and cost | levels of detail, far people as cards, detail distance, shadows (none / nearest / near and mid / every mesh), shadow and draw distance, motion vectors, show people |

## For tests

| Variable | |
| --- | --- |
| `KKE_CROWD_SCENE=plane` | start on the plane |
| `KKE_CROWD_PEOPLE=<n>` | the town's people |
| `KKE_CROWD_PLANE=<n>` | the plane's (the nearest size at or under it) |
| `KKE_CROWD_COLLIDE=0` | the plane without collision |
| `KKE_CROWD_CROSS=1` | the plane's two crowds |
| `KKE_CROWD_VIEW=street\|plaza\|free` | the camera |
| `KKE_CROWD_PANEL=0` | start with the panel hidden (videos, screenshots) |
| `KKE_CROWD_BENCH=<file.csv>` | every size in turn, a row each, then quit (docs/BIG_CROWDS.md "Benchmark") |
