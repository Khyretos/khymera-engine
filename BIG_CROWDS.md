# Big crowds

Thousands to millions of animated people (ENG-F73 part 2). `khy::ai::Crowd`
and the Lua `crowd.*` (AI.md "Crowds") steer up to 1024 agents on a navmesh,
each a ModelModule instance with a shared pose. That is the right tool for
the people a game talks to. For everyone else, the town's passers-by, a
stadium, an army on the horizon, there is `khy::BigCrowdModule`: a person is
32 bytes, the GPU poses, culls and draws them, and a million fit.

The demo is `demos/crowd_demo` (README there): a POLYGON City town of
thousands and a plane of up to two million.

## How it works

**Baking a body** (`khy::bakeCrowdBody`, khy/BigCrowd.h). Once, at load:

- the clips (any skeleton: retargeted by bone name, AnimRig) are sampled at
  30 frames a second into skin matrices, three `vec4` rows per bone per
  frame (the palette); travel is taken out of each clip and kept as its
  speed (metres a second its feet move at), so a walk plays at the speed the
  person goes and the feet don't slide;
- the mesh is merged into one, weights into four bytes, and simplified into
  three levels of detail (meshoptimizer, as `MeshLod`): 100 %, 35 %, 12 %;
- a card: the body seen from 5 x 5 directions over the upper hemisphere
  (hemi-octahedral, as `Impostor`), in ten poses (standing, eight of the
  walk, sitting). The card stores the body's own UV and normal per pixel, not
  a colour, so every colour variant of the body draws from the same card,
  lit by the same light as the meshes.

Eight actions: idle, walk, run, talk, sit, sit and talk, dance, cheer
(`khy::CrowdAction`). A body without one plays its idle.

**A person** (`khy::CrowdAgentGpu`, 32 bytes): feet position and yaw; body,
colour variant, action and the action it's fading from with the fade; the
two clips' phases.

**Every frame** (`BigCrowdModule::computeEveryFrame`), on the GPU:

1. last frame's people are copied aside (motion vectors, and the plane's step);
2. the people are sent (a game moving them on the CPU, `setPeople`), or the
   GPU moves them itself (`startPlane`, `engine/shaders/crowd_sim.comp`: a grid of
   1 m cells, each person pushed off its neighbours and stepping to the
   right of anyone in its way);
3. `engine/shaders/crowd_cull.comp`, for each pass (the view and each shadow
   cascade): the frustum test and a level from the person's height on the
   screen, then the people listed by body and level and one
   `VkDrawIndexedIndirectCommand` per body and level;
4. the draws: one multi-draw-indirect call for the meshes and one for the
   cards per pass (or one call per body and level on a GPU without
   multi-draw); the vertex shader reads the person, blends the two frames
   of each clip and the two clips of a fade, and skins.

The CPU's work doesn't grow with the crowd beyond the upload of `setPeople`
(32 bytes a person): no per-person draw, matrix or skinning on the CPU.

## The town's people (khy::CrowdTown)

The CPU side for a crowd that lives somewhere: a walk map (points on the
pavements and the links between them; a link over a road is a crossing with
a light), places to stop (`khy::CrowdSpot`: a bench seat, a busker's
audience, a queue, a shop window, a chat circle) and the walkers.

A tick has two phases, after the research report's "two-phase tick": every
walker decides from last tick's state in parallel (where it wants to go,
who is too close, whether it'll stop to chat), then the decisions that
touch others (a seat, a chat partner) and the moves are applied in order.
No thread races, and the result doesn't depend on how many threads ran it:
same seed, map and ticks, same town (tests/test_big_crowd.cpp). The demo
ticks at 30 Hz and draws between the last two ticks.

What they do: walk to a goal along the shortest way (crossings cost a
little more, so they keep to the pavement when it's as short), wait at a red
light, now and then stop at a place near their goal (sit, queue, watch,
cheer, dance), stop to chat when two meet, keep their distance, jog
(3 %).

**Directed walkers** (for khy::LifeSim, [LIVING_TOWN.md](LIVING_TOWN.md)): a
walker can be sent somewhere (`sendTo`: the shortest way, the lights, then it
stands, `Arrived`), take a place at a spot until released (`claimSpot`,
`release`), go into a building (`hide`: not moved, not drawn, out of
everyone's avoidance; the GPU skips anyone whose `spare` is below 0) and come
out at a door (`show`). A spot can be `staffOnly` (the busker's pitch) or
`needs` another spot taken (the audience only gathers while the busker
plays). Walkers on their way somewhere don't stop to chat.

**Off the pavements** (`setGround`): walkers follow the ground the game gives
for where it is (a footpath over the hills to a cottage), and keep their
height where it says no (the town's own flat pavements). **Size**: an agent
with `spare` 2..4 is drawn at `spare - 2` times its body's size
(`crowdSpareScale`; the crowd demo's young animals); the plane's 0..1 and the
town's 0 leave it as baked.

**Inside a building** (`CrowdSpot::inside`, with `staffOnly`): whoever claims
the spot is there at once (no walk across a floor the ground doesn't know),
facing its `yaw`, drawn at its `pos.y` (the floor, a mattress's top) and not
pulled down to the ground. `moveSpot` moves a spot and whoever is at it (a
cottage's beds once the cottage stands on the island). khy::LifeSim's
furnished places use them ([LIVING_TOWN.md](LIVING_TOWN.md#interiors)).

**Held poses**: a clip name ending `@end` or `@start` (in `crowdClipNames` or
`CrowdBakeOptions::clipNames`) bakes that clip's last or first frame as a
still pose, turned so the head is at -Z, the middle between head and feet on
the spot and the lowest point on the ground. Sleep falls back to
`idletolay@end`, `laytoidle@start`, then `death01@end`: lying in bed with
libraries that have no sleep loop.

## Settings (every cost is one)

`BigCrowdModule::Settings`, all live:

| Setting | Default | What it costs |
| --- | --- | --- |
| `levels` | on | off: everyone at full detail (the GPU's vertex work grows with the crowd) |
| `cards` | on | off: the farthest at the coarsest mesh instead of a card |
| `lodBias` | 2.0 | > 1 keeps finer levels farther (1.0 = the full mesh until a person is 10 % of the screen) |
| `lodSizes` | 10 %, 4.5 %, 2.2 % | screen height below which levels 1, 2 and the card take over |
| `shadows` | 3 (every mesh level) | 0 none, 1 nearest, 2 the two nearest; cards never cast |
| `shadowDistance` | 150 m | |
| `drawDistance` | 3000 m | |
| `motionVectors` | on | FSR's per-person motion; off: FSR sees them as still (ghosting) |

`CrowdTownSettings`: walking speed and its spread, joggers, how often people
stop and chat, how hard they keep apart and how far, the crossing lights'
green.

The defaults are the best look that holds 60 fps on soucouyant's RX 9070 XT
at 1440p with the town's 3000 people; the plane's sizes past 250,000 are
there to find the limit.

## Benchmark

```sh
KHY_CROWD_BENCH=crowd_bench.csv ./demos/crowd_demo
```

runs the town at 1000 to 20,000 people and the plane at 10,000 to two
million (collision on, then a million and two million with it off, and the
two-crowds scenario), 3 s to settle and 6 s measured each, writes one row a
run (average, 95th percentile and worst frame against the 16.7 ms a 60 fps
frame has, GPU time, people per level, triangles, draw calls, the town's
tick, then the 99th percentile frame (the "1% low": 1000 / p99_ms frames a
second), how many town lights were on and how many lamps cast shadows) and
quits. On soucouyant it runs on Hyprland workspace 7 (a real GPU;
Xvfb only has llvmpipe).

Measured on soucouyant (RX 9070 XT, 2560x1440, the old defaults: detail
x1.0, shadows on the two nearest levels to 80 m), average frame against
16.7 ms:

| Run | avg ms | p95 ms |
| --- | --- | --- |
| Town 1,000 / 3,000 / 10,000 / 20,000 | 2.22 / 2.25 / 2.31 / 2.55 | 2.65 at 3,000, 3.46 at 20,000 |
| Plane 100k / 250k / 500k, collision | 1.90 / 2.68 / 3.98 | |
| Plane 1M collision / no collision | 6.68 / 5.85 | |
| Plane 2M no collision | 10.46 | 11.81 |

That is under a seventh of the frame for the town, so the defaults were
raised to detail x2.0 and shadows from every mesh level to 150 m (the 60 fps
rule: the best look that holds 60 fps).

## Limits and what's next

- At most 255 bodies, 255 colour layers, 255 bones a body; colour layers
  share one size (the largest, at most 1024).
- People don't collide with the town's props or walls: they walk its
  pavements, which are kept clear (props stand at the kerb).
- The plane's collision is people with people (a grid of last frame's
  places), and with things standing in it (`Plane::obstacles`: x, z and
  radius; each grid cell knows the nearest one within 3 m, so the cost
  doesn't grow with how many there are). Walkers steer along the edge of
  one ahead, are never inside one, and a goal inside one moves to its
  edge. Its people don't plan paths: keep things at least their radius
  plus 3 m apart.
- Not yet: networking a town's people (the seed and the tick are enough to
  replay one, as `khy::CrowdTown` is deterministic), the editor's view of
  them, motion matching between clips.

## Files

`engine/include/khy/BigCrowd.h`, `engine/src/BigCrowd.cpp` (baking, the
town), `engine/include/khy/modules/BigCrowdModule.h`,
`engine/src/modules/BigCrowdModule.cpp` (the GPU), `engine/shaders/crowd*.{vert,frag,comp,glsl}`,
`tests/test_big_crowd.cpp`, `demos/crowd_demo/`. The town's life:
[LIVING_TOWN.md](LIVING_TOWN.md).

## In a browser (the GL tier)

WebGL2 and GLES 3.0 have no compute and no storage buffers, so
engine/src/BigCrowdGl.cpp does the culling pass's work on the processor
and draws one instance a person, posed by engine/shaders/crowd_gl.glsl from
the bodies' palettes in a 2048-wide RGBA16F texture (instanced palette
skinning: Dudash, "Animated Crowd Rendering", GPU Gems 3, chapter 2). The
limits there: the 1500 nearest people in view (150 with the finest mesh),
the 300 nearest within 40 m in the sun's shadows, 2000 walkers on the
stress plane; no cards, point-light shadows or motion vectors.

