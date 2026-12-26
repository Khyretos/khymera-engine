# Water demo

A tank of water with an open front to look in. At the start a dam
breaks: a metre of water 80 cm deep falls over, races across the floor,
climbs the far wall and sloshes back and forth until it settles. Three
wooden crates drop into it, get carried along by the wave and end up
floating about half under; a stone block sinks. A paddle at the right
wall makes waves on demand.

The demo teaches three engine pieces that work together:

- `khy::MpmWater`: water as particles on a grid, the Moving Least Squares
  Material Point Method (Hu et al. 2018, docs/RESEARCH.md). No neighbour
  search, so it runs on the GPU (`khy::MpmWaterGpu`, four compute passes
  a substep); on the CPU it splits over the cores.
- `khy::WaterBodyLink`: the crates and the paddle are ordinary Jolt
  bodies. Each step their boxes go to the water, and what the water did to
  them comes back as velocity changes: buoyancy, being pushed by a wave,
  drag. Jolt keeps gravity and contacts.
- `khy::FluidSurfaceRenderer` with `Settings::clearWater`: the particles
  drawn as one see-through surface, tinted by how much water you look
  through (red goes first, as in real water), bending what's behind,
  reflecting the sky, with foam where the water is fast.

Start here for water a player can splash in: pools, flooding rooms,
buckets, boats on a pond, a dam breaking in a level. For the open sea use
`khy::Ocean` (demos/sea_demo); for lava and small pours with temperature,
`khy::ParticleFluid` (demos/melt_demo).

## Run it

The executable is `water_demo` ([CMakeLists.txt](CMakeLists.txt)). The
root `CMakeLists.txt` adds it when Jolt is on (`KHY_ENABLE_JOLT`, the
default).

```bash
cmake --build build --target water_demo
cd build/bin
./demos/water_demo
KHY_SKIP_INTRO=1 ./demos/water_demo           # skip the logo intro
KHY_WATER_CELL=0.05 ./demos/water_demo        # coarser, cheaper water (the old default)
KHY_WATER_VIEW=close ./demos/water_demo       # camera low over the water (look checks)
```

| Variable | Effect |
|---|---|
| `KHY_WATER_CELL=metres` | the water's grid spacing, 0.02 to 0.2. Default 0.04 on a GPU (0.035 took 27 ms a step on an RX 9070 XT), 0.07 on the CPU. Halving it gives 8x the particles. Also the panel's "Water detail" slider (2.5 to 7 cm; the scene starts again) |
| `KHY_WATER_FILTER=bilateral` | the older bilateral surface filter instead of the narrow-range one (A/B; also a panel toggle) |
| `KHY_WATER_SPRAY=0` / `test` / `balls` | test: run the spray test but draw no drops (to time the test on its own). 0: lone particles stay part of the surface (each shows as a see-through ball) instead of being drawn as spray (also a panel toggle). balls: the look before task 140, every lone particle a small lit ball, slow ones too (also a panel toggle) |
| `KHY_WATER_SOFT=0` | the water's colour from hard spheres instead of soft blobs (also a panel toggle) |
| `KHY_MPM_GPU_PIPELINE=0` | the GPU water waits every step, as before (default: it runs alongside the frame and is shown one step, 1/60 s, late). Also a panel toggle |
| `KHY_WATER_VIEW=close` | start the camera low and close over the water, as a player looks at a puddle |
| `KHY_MPM_GPU=0` / `1` | keep the water on the CPU / put it on the GPU even on a software one (lavapipe) |
| `KHY_WATER_SCENE=ice` | start in the ice scene (also a panel button): warm water a hand deep, a freezer under the left third (-30 C), a hot plate under the right third (90 C) and an ice ring dropped in. The left freezes into a slab, the ring melts where the warm water touches it, and more rings drop from the panel. Melting and freezing step on the CPU |
| `KHY_MPM_GPU_SORT=0` | the GPU water's straight particles -> grid pass (108 atomic adds on the grid a particle), as before PF2. Default: the particles are sorted by grid block once a step and added up in shared memory first. Both give the same water to the last bit |
| `KHY_WATER_CULL=0` | draw every particle into the surface's depth pass. Default: particles buried inside the water (their whole 3x3x3 neighbourhood full) only count towards how much water a pixel looks through. Also a panel toggle |
| `KHY_WATER_HASH=1` | every 300 steps, log a fingerprint of every particle's position (`water hash at step N`), to show two ways of stepping give the same water |
| `KHY_MPM_GPU_CHECK=1` | every 120th step runs on both the GPU and the CPU from the same state and logs how far apart the particles end up (`check:` lines) |

## Spray (task 140)

A particle with little water around it (under three cells' worth in its
3x3x3 neighbourhood) is either spray or a thin film:

- slow (under "Spray from", 0.8 m/s), within 1.5 cells of the floor or a
  wall and with at least a cell's worth of water round it, it is a **thin
  film** of water left there: it stays part of
  the surface, drawn "Thin film joins up" (1.6x) bigger so the film's
  sparse particles run together instead of standing as beads;
- otherwise (fast, or in the air, even slow at the top of its flight) it
  is **spray**, drawn by `khy::FluidSprayRenderer` (khy/FluidSpray.h) as a
  soft streak back along its velocity (a short-shutter camera's motion
  blur), showing the sky it reflects, the sun it scatters forward and a
  white mist; no ball, no hard edge.

Every number is a panel slider and a `FluidSprayRenderer::Settings` field
for games (amount, drop size, streak length, mist, tint); the player's
"Splash spray" setting (`graphics.waterSpray`, 0 to 1, Settings > Effects >
Water) scales the amount in every game, 0 draws none.

Every 5 s it logs a `water:` line: particles, step time, substeps, GPU or
CPU, bodies in the water, the fastest particle, GPU steps and late ones (and in the ice scene an `ice:` line: how many particles are frozen, coldest and hottest).

## Controls

Actions (rebindable in `water_demo_input.json`, keyboard or controller):

Every demo uses the same layout, the usual third-person one ([docs/INPUT.md, "Demo controls"](../../docs/INPUT.md#demo-controls)). The bar at the bottom of the screen says what each button does right now, with the picture of the button for the keyboard or the controller in your hands, and lights a button up while it is pressed. What they do here:

| What | Keyboard / mouse | Controller |
|---|---|---|
| Move the view | W A S D | left stick |
| Turn the camera | right-drag | right stick |
| Move faster | hold Shift | click the left stick |
| Camera closer / further | wheel | d-pad up / down |
| Water: clear water or particles | X or Q / Z, keys 1-9 | d-pad right / left |
| Make a wave | left click | R2 |
| Drop a crate | F | X |
| Drop a stone block | E | Y (a quick press) |
| The dam breaks again | R | hold Y |
| Settings panel | F3 | View |
| Pause menu (Controls page: rebind, Reset) | Esc | Start |
| Controls bar big / small | H | - |

The demo hangs its own jobs on the shared actions in [WaterDemoModule.cpp](WaterDemoModule.cpp) through `khy::DemoControlsModule` (`onPress`, `items`, `scenes`, `prompt`); rebindings are saved next to the demo and the pause menu's Controls page has Reset.

The panel (F3, or a controller's View button) has the same buttons, the
water's thickness (viscosity: 0 is water, 0.01 is syrup), how murky it is,
how strongly it bends what's behind, the water detail (cell size), the
surface filter and the live numbers.

## Why it looked like slime (2026-11-08)

Two causes, both measured:

- **The grid was too coarse for the pool.** MPM water loses wave energy
  to its grid: a wave needs several cells per wavelength and depth. In the
  ice scene the water is 12 cm deep, only ~2.4 cells of 5 cm. A slosh test
  (1.2 m channel, 12 cm deep, `MpmWaterWaves.AWaveInAShallowPoolKeepsRunning`)
  keeps 23% of its wave after 4 s at 5 cm and 41% at 3.5 cm (2.5 cm: 47%).
  3.5 cm is the look to aim for, but on an RX 9070 XT it took 27 ms a step, so
  the default on a GPU is 4 cm (11 ms). A lower sound speed, FLIP blending
  and bulk viscosity were tried and did not help; a pressure projection on
  the collocated grid made checkerboard modes (needs a staggered MAC grid,
  Stomakhin 2014: a possible later round).
- **The surface added lumps.** The bilateral blur keeps bumps the size of a
  particle, it stopped at 20 px close up, and the water was milky. The
  surface now uses the narrow-range filter (Truong & Yuksel, I3D 2018):
  depths further than a cell and a half behind are left out, nearer ones
  are clamped, so flat water reads flat and edges stay sharp. The blur
  reaches its world-size radius at any distance (taps spread out past 24),
  and the water absorbs less and has a darker deep colour.

## How it fits together

`WaterDemoModule::fixedUpdate` runs after `RigidBodyModule` (a declared
dependency), so the crates have already moved this step:

```cpp
world.moveKinematic(paddle, ...);   // the wave paddle
link.pull(world, water);            // bodies in the tank -> water.bodies()
water.step(dt);                     // substeps on the GPU or the CPU
link.push(world, water);            // what the water did -> addVelocity
```

Drawing: `prepass` hands every particle to the surface renderer (radius
0.55 of a cell, foam from speed); `renderTranslucent` calls `drawWater`,
after everything opaque, so the floor and the crates show through.

The tank's water box is taller than its walls (an invisible lid at 2 m),
so a splash can rise over the rim and fall back in. The open front is a
wall for the water and the crates all the same.

## Numbers

docs/OPTIMIZATION.md #46 and docs/HARDWARE_TESTS.md HW-021.
