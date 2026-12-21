# Physics bench (tool)

Was the physics demo. G261 (Kees, 2026-12-06): the demo goes, its scripted physics benchmark and the Bodies lab stay
as this tool, `bin/tools/khy_physics_bench`. It is not in the demo list and has no title screen or menus: it starts
straight in the scene. It still opens a window, because the benchmark measures drawing and frame rate along with the
physics steps. (`khy_physics_benchmark`, a separate tool, times FEMFX alone with no window.)


Soft and breakable objects on a studio floor, simulated with AMD FEMFX,
a finite element method (FEM) library for deformable solids. Six wooden
tetrahedra fall from staggered heights when it starts, and you walk among
them as the starter game's character, with a camera that follows him
(on a PC, a controller or a phone's touch controls). From the panel,
the buttons or the touch buttons you drop more tetrahedra of wood, stone,
iron, rubber or glass, and drop in prepared scenes: a glass pane that
shatters in a star, a stone brick that breaks into irregular chunks, a
rubber ball that squashes and bounces, a car that dents as it drives
into a wall that cracks, a cube that shatters in the material you chose,
a cube that dents and stays dented, and a "break test" where iron balls
hit glass, a wooden plank and a stone wall. Every impact and every break
makes a sound of the materials involved.

The demo teaches the three things FEMFX gives a game that ordinary rigid
bodies cannot: **deformation** (an object bends and springs back),
**plasticity** (it dents and stays dented) and **fracture** (it breaks
along cracks). It is the starting point for destruction in any game:
breakable walls and windows, crash damage on vehicles, props that
splinter, and the numbers (materials, thresholds, the debris budget) that
make breaking look right and stay fast. Ordinary crates, the character
and level collision use Jolt instead; the character here is a Jolt
character on a Jolt floor, and `PhysicsBridgeModule` mixes the two
worlds ([docs/PHYSICS_BRIDGE.md](../../docs/PHYSICS_BRIDGE.md)), so
pieces land on him and bump off him.

There is no screenshot of this demo itself in `docs/website/static/media/`.
`glass-shatter.webp` there shows the same break-test kind of scene in
`khy_demo`'s breaking yard.

## Run it

The executable is `khy_physics_bench` (`khy_add_game(khy_physics_bench ...)` in
[CMakeLists.txt](CMakeLists.txt)). It needs the CMake option
**`KHY_ENABLE_FEMFX=ON`** (on by default since task 15j, off in a browser). The root
`CMakeLists.txt` only adds this folder inside `if(KHY_ENABLE_FEMFX)`, so
in a default build the target does not exist. The `everything` and
`everything-release` presets turn it on, and so does `android-arm64`; the
`low-end-pc` preset turns it off. On x86 FEMFX's code is compiled with
AVX2 and FMA (`KHY_FEMFX_SIMD_FLAGS`: `-mavx2 -mfma`, or `/arch:AVX2` on
MSVC), so the CPU must have them; on arm64 the same code runs on NEON
through SIMDe (third_party/simde/KHY_VENDORED.md).

```bash
cmake --workflow --preset everything          # FEMFX, GPU profiler, Lua; build/
# or by hand:
cmake -B build -G Ninja -DKHY_ENABLE_FEMFX=ON && cmake --build build --target khy_physics_bench

cd build/bin
./tools/khy_physics_bench
KHY_SKIP_INTRO=1 ./tools/khy_physics_bench               # skip the logo intro
KHY_PHYSICS_SCENES=breaktest ./tools/khy_physics_bench   # start with a scene already spawned
```

| Variable | Effect | Read in |
|---|---|---|
| `KHY_PHYSICS_SCENES=a,b,...` | spawns scenes on the first physics tick: `glass`, `brick`, `ball`, `car`, `lava`, `cube`, `plastic`, `breaktest` | `PhysicsModule::fixedUpdate` |
| `KHY_PHYSICS_THREADS=<n>` | FEMFX worker threads (default: the usable cores, within the engine's resource budget: its step threads) | `PhysicsModule::init` |
| `KHY_STEP_BORROW=0` | FEMFX keeps the governor's worker share alone, without the free core it borrows while stepping (row 182, to compare) | `PhysicsModule::init` |
| `KHY_PHYSICS_BENCH=<ticks>` | the scripted benchmark: spawns a fixed list of scenes at fixed ticks, logs a `BENCH RESULT:` line, writes a report and quits; with `KHY_PHYSICS_SCENES=glass,glass,...` it times those scenes instead of its own list (G261: 5 glass slabs) | `PhysicsModule::init`, `benchTick` |
| `KHY_BENCH_DIR=<dir>` | where the benchmark report goes | `writeBenchReport` |

`cmake -P tools/run_physics_benchmarks.cmake` runs the benchmark once per
thread count and writes a summary ([tools/run_physics_benchmarks.cmake](../../tools/run_physics_benchmarks.cmake),
[docs/PERFORMANCE_NOTES.md](../../docs/PERFORMANCE_NOTES.md)).

Rebindings are saved to `physics_bench_input.json` (the name passed to
`InputModule` in [main.cpp](src/main.cpp)).

## Controls

The demo uses the layout every demo shares
([khy/DemoControls.h](../../engine/include/khy/DemoControls.h),
`khy::DemoControlsModule`): the standard third-person layout. The
character is the starter game's ([games/template/animation/PlayerModule.cpp](../../games/template/animation/PlayerModule.cpp)),
compiled from that folder. `PhysicsDemoModule::init` hangs the demo's
own actions on the shared buttons.

The bar at the bottom of the screen says what each button does right
now, with the picture of the button for the keyboard or the controller
in your hands, and lights a button up while it is pressed (on a touch
screen it stays off: the touch buttons carry their own names).

| Action | Keyboard / mouse | Controller | Phone |
|---|---|---|---|
| Walk | W A S D | left stick | the stick, bottom left |
| Camera | mouse (click the view first; Esc lets go) | right stick | drag anywhere free |
| Sprint | hold Shift | click the left stick | - |
| Jump, vault, climb | Space | A (south) | Jump |
| Drop a tetrahedron in front of you (`fire`) | left click | R2 | Drop a tetrahedron |
| Drop the chosen scene (`use`) | F | X (west) | Drop the chosen scene |
| Next / previous material (`item.next`, `item.prev`) | X or Q / Z, keys 1-5 | d-pad right / left | Next item |
| Next / previous scene (`scene.next`, `scene.prev`) | Tab / ` (left of 1) | RB / LB | Next scene |
| Clear everything (`reset`) | R | hold Y | Clear everything |
| First / third person | V | click the right stick | - |
| Settings panel (`panel.toggle`) | F3, or click the panel | View (Back) | tap the panel's title |
| In the panel: choose a row / change it / press / leave | arrows, Enter, Esc | d-pad or left stick, A, B | tap |
| Pause menu (Controls page: rebind, Reset) | Esc | Start | the pause button, top right |
| Controls bar big / small | H | - | - |
| Developer panels (ImGui) | F1 (developer builds only) | no controller binding | - |

Rebindings are saved next to the demo, and the pause menu's Controls
page has Reset.

Notes from the code:

- Button names are positions (SDL's `SOUTH`, `WEST`, `NORTH`), so on a
  PlayStation pad A is Cross, X is Square and Y is Triangle. The bar at
  the bottom and the panel's first line show the right glyphs for the
  device you last touched.
- On a phone the touch buttons are exactly the six above
  (`TouchLayoutOptions::buttons` in `PhysicsDemoModule::init`), and the
  panel folds up the first time you play with fingers
  (`PhysicsDemoModule::update`), so the view stays free on an upright
  phone. Tap its title to open it.
- F1 is `PlayerModule`'s developer-panels key, so the panel's own F1 is
  off (`setDeveloperPanelsKey(false)` in [main.cpp](src/main.cpp)); otherwise
  one press would show and hide them.
- Esc lets go of the mouse. There is no pause menu: the bench is a tool
  (G261), so `GameShellModule` is not added.

## How it plays

There are no rules. You spawn things and watch them.

The panel ("Physics", on the left) replaced the old mouse-only Material
Grid. Its rows:

- The controls line, with button prompts.
- **Material**: Wood, Stone, Iron, Rubber, Glass
  (`MaterialGridModule::presetLabel`).
- **Spawn tetrahedron**.
- **Scene**: Break test, Glass sheet, Brick, Rubber ball, Car crash,
  Fracturable cube, Plastic cube.
- **Spawn scene**, **Clear all**.
- **Debris budget**: 0..500 pieces (starts at the module's 200).
- **Fracture seed**: a slider, 1..999 (`PhysicsModule::fractureWorldSeed`,
  1 by default), and **New fracture seed**, which picks a random one in
  that range. The seed is read when a breakable spawns, so a change shows
  on the next thing you spawn. Spawn the same scene with the same seed and
  it breaks the same way again (HW-014).
- A live line: objects, FEMFX step time (average and maximum over the
  last second), ticks per second, pieces and how many are awake, faces
  drawn, frames per second.
- "Simulation can't keep up: running in slow motion", shown only when
  the last frame used the maximum number of fixed steps and physics ran
  below 55 ticks per second.
- A note: "Lava and melting: run melt_demo."

What each scene does (`PhysicsModule::spawnScene`,
[PhysicsModule.cpp](../../engine/src/backends/femfx/PhysicsModule.cpp)):

| Scene | What spawns | What it shows | How it breaks |
|---|---|---|---|
| Break test | clears the floor, then a glass pane on two blocks, a wooden plank bridging two blocks and a free-standing stone wall; about 4 s later (240 ticks) iron balls drop on the pane and plank and one is thrown at the wall | three break patterns side by side | Khymera breakables, armed after settling |
| Glass sheet | a 2 x 0.15 x 2 m pane (12 x 1 x 12 cells, 864 tets) thrown down at 20 m/s | a radial star: small shards near the centre, long wedges further out | Khymera breakable, `FracturePattern::Radial` |
| Brick | a 1 x 0.5 x 0.5 m stone brick (768 tets) thrown down at 20 m/s | irregular chunks in clusters | Khymera breakable, `FracturePattern::Voronoi` |
| Rubber ball | a 0.35 m sphere of soft rubber thrown down at 18 m/s | squash and bounce, elastic | does not break (threshold 1e6) |
| Car crash | a 2 x 0.6 x 1 m "car" of aluminium-like metal driven at 22 m/s into a 0.3 x 2 x 3 m stone wall, both on the floor | the car dents (plasticity) and the wall cracks | FEMFX's own fracture for the wall |
| Fracturable cube | a 1 m cube (2 x 2 x 2 cells) of **the chosen material**, thrown down at 25 m/s | glass shatters, rubber survives, iron mostly dents | FEMFX's own fracture |
| Plastic cube | a 1 m cube of 6 tets, thrown down at 25 m/s | a permanent dent: the shape changes and does not spring back | does not break |

"Spawn tetrahedron" drops one tetrahedron of the chosen material from
5 m, with a little sideways jitter so repeated spawns do not stack. A
single tetrahedron cannot crack (it has no inner faces), so the material
changes its weight, stiffness and look. Use "Fracturable cube" to see
the materials break differently.

## Bodies lab (task 182)

The last scene in the list, **Bodies lab**, is a proof of concept for
soft bodies in a fight ([BodiesLab.h](src/BodiesLab.h),
[khy/SoftBodyLabScene.h](../../engine/include/khy/SoftBodyLabScene.h),
[khy/SoftBodyLab.h](../../engine/include/khy/SoftBodyLab.h)): one to eight
people stand in a row, each body part a FEM muscle cage whose inner nodes
are held on the bone, each person holding a wooden shield on the left
forearm. A scripted arm swings a steel sword (also a FEM body, held by its
grip) and a bow shoots from the front.

```bash
./khy demo physics                                   # then Tab to "Bodies lab", F
KHY_OPTION_LAB=bodies ./khy demo physics             # start in the lab
KHY_OPTION_LAB=bodies KHY_OPTION_CASE=all KHY_OPTION_BODIES=4 ./khy demo physics
KHY_OPTION_LAB_BENCH=1 KHY_OPTION_LAB_CSV=perf.csv ./khy demo physics   # 1/2/4/8 people, writes the csv (from where you started it; the log's 'bench written to' says where), quits
```

The csv has one row per people count and phase (settle, idle, hit, awake).
`femfx_step_ms` is that phase's own FEMFX steps averaged (`femfx_steps` of
them), `frame_ms` and `frame_max_ms` are the game clock (a fixed step shows
16.67), and `wall_frame_ms` is real time per frame. A machine faster than
real time shows `wall_frame_ms` under `frame_ms`.

| Key | Controller | Case |
|---|---|---|
| 1 | d-pad to the first | Sword on the shield: the board chips where the edge lands, the blade bends and springs back |
| 2 | | Sword on the arm: the muscle of the right upper arm dents and wobbles; only that part (and what it touches) wakes |
| 3 | | Arrow through the thigh: 55 m/s in, about 39 once the whole arrow is out (Poncelet drag plus friction along the shaft), stuck in the back wall; slow motion 0.1x while it flies |
| 4 | | Everything at once |
| Left click | R2 | the chosen case again |
| E | Y | 1, 2, 4 or 8 people |

The panel's "Bodies lab" section shows tets, awake tets, awake body parts,
frame, FEMFX step, lab and GPU time, the shield's chips, the blade's bend and
the arrow's speeds, and has every knob: slow motion, nothing sleeps (the
parts sway: the cost without wake-where-hit), sword stays bent (plasticity),
flesh, steel and shield strength, blade press, arrow speed, the flesh's grip
on the arrow, flesh cell size, sleep speed.

**The lab camera (task 182c).** In the lab the camera is the lab's own, with
one framing per case (`softlab::cameraShot`): the shield and upper body of the
middle person from the front right for 1, the right upper arm from the front
for 2, the last person in the row from the side for 3 (thigh to back wall, the
wall drawn as a frame), the whole row for 4. Changing case glides to the new
framing. The player is parked out of the shot meanwhile; the panel's "Lab
camera" off brings him back to walk among them (`KHY_OPTION_LAB_CAMERA=0`
starts that way). People are spawned a few parts a frame ("Parts spawned a
frame", 2 by default, a person is 13 parts: 8 people take 0.9 s), so 8 of them
no longer stop one frame for 81 ms; `KHY_OPTION_CASE` counts its 1.5 s from
when everyone is there; a case asked for while they are still coming starts once
everyone is there. `khy_physics_lab bodyspawn` measures the slowest frame of
both ways headless.

What it shows and costs (cloud numbers in the lesson
[performance/soft-bodies-wake-only-where-hit](../../docs/lessons/performance/soft-bodies-wake-only-where-hit.md);
`khy_physics_lab bodies` measures the same headless): asleep it costs almost
nothing; a hit costs about a millisecond a person; everything awake all the
time does not fit beside a game on the CPU. Known limits: the swordsman is
only an arm; the skeleton stands still (no Jolt ragdoll under it yet); an
arrow that stops in flesh stays where it stopped instead of riding the
wobble; muscles do not flex (rest-shape change is the next research step,
section 8 of research/souls-dungeon-tools.md).

## How it works

### Startup and the frame

[main.cpp](src/main.cpp) is compiled with `#if KHY_ENABLE_FEMFX`. Without
FEMFX, `main` prints "khy_physics_bench requires -DKHY_ENABLE_FEMFX=ON" and
returns 1; in practice CMake never builds it then. With FEMFX it creates
the `Application` (1280 x 720), sets the `studio` mood (a neutral
backdrop, `assets/moods/studio.yaml`) and adds the modules in this order:

1. `InputModule` (`physics_bench_input.json`)
2. `DemoControlsModule`, the shared controls and the bar that shows them
3. `RigidBodyModule` (Jolt: the character and the floor he walks on) and
   `ModelModule` (his mannequin)
4. `PhysicsModule(renderScale = 1.0, initialObjectCount = 6)`, its ImGui
   "Physics" window hidden (`setUiVisible(false)`), its floor drawn 40 m
   wide (`setGroundWidth`), then `PhysicsBridgeModule` and
   `starter::PlayerModule` (spawn (0, 0.1, 7), facing the objects)
4. `AudioModule` ("impacts and breaks make sound")
5. `SoundVisualizerModule`
6. `UiModule` (RmlUi)
7. `khy_physics_bench::PhysicsDemoModule`, the bench's controls and panel
8. `DemoPanelModule("Physics")`, on the left
9. `DebugControlModule`
10. `StatsModule`

Between 5 and 6 it turns on the second light as a cool fill light:
directional, direction (0.6, -0.3, 0.5), colour (0.55, 0.65, 0.85),
intensity 0.35, "so it softens shadowed faces without washing out the
real directional shading the key light provides".

`PhysicsDemoModule::dependencies()` requires `PhysicsModule` ("the soft
bodies it spawns"), `InputModule` and `RigidBodyModule` ("the floor the
player walks on"). Its `init` copies the module's debris budget, applies
material 0 (Wood), adds a static Jolt box as wide as the drawn floor
with its top at y = 0 (the bridge ignores it: FEMFX has its own floor
plane), hides the ImGui windows, hangs its actions on the shared
buttons, picks the touch buttons and builds the panel section.
`DemoControlsModule` runs each action's function when it is pressed.
Drops land 2.5 m in front of the player, 4 m up
(`PhysicsDemoModule::dropInFront`). All the simulation is in
`PhysicsModule`, which runs on the fixed step (60 Hz by default,
`Application`'s `fixedUpdateHz`):

- `frameStart` clears the frame's break and impact lists.
- `fixedUpdate` steps FEMFX (`AMD::FmUpdateScene(m_scene, ctx.fixedDt)`),
  splits Khymera breakables whose borders broke, enforces the debris budget,
  collects impacts for sound, and runs the break test's timer, the
  `KHY_PHYSICS_SCENES` list (first tick) and the benchmark.
- `render` and `renderShadow` draw every piece and the floor.

`AudioModule` reads `PhysicsModule::frameImpacts()` and `frameBreaks()`
each frame and plays impacts of the materials involved.

### The demo module is thin on purpose

`PhysicsDemoModule` holds a few ints (material, scene, debris budget)
and does little but hang panel rows and the shared buttons on calls that
`PhysicsModule` already has:

```cpp
c->items("Material", materials, [this] { return m_material; }, [this](int i) { m_material = i; applyMaterial(); });
c->scenes(scenes, [this] { return m_scene; }, [this](int i) { m_scene = i; });
c->onPress("fire", "drop a tetrahedron", [this] { dropInFront(); });
c->onPress(khy::demo_controls::kUse, "drop the chosen scene", [this] { spawnChosenScene(); });
c->onPress(khy::demo_controls::kReset, "clear everything", [physics] { physics->clearAll(); });
```

`applyMaterial` writes the preset into `PhysicsModule::selectedMaterial()`,
which `spawnTetrahedron` and the Fracturable cube scene read. The
scene list `kScenes` leaves out `Scene::LavaMelt`: "LavaMelt is kept for
the scripted benchmark only; real melting lives in demos/melt_demo."

### Materials

A `khy::Material` ([Material.h](../../engine/include/khy/Material.h))
holds both physics and look: density, stiffness, Poisson's ratio,
`fractureStressThreshold`, `plasticYieldThreshold`, `plasticCreep`,
metallic, roughness and a texture id. The five presets are in
`MaterialGridModule.cpp`:

| Preset | Density (kg/m3) | Stiffness | Fracture threshold | Yield threshold | Creep |
|---|---|---|---|---|---|
| Wood | 600 | 1e7 | 8,000 | 6,000 | 0.3 |
| Stone | 2500 | 3e7 | 4,000 | 3,000 | 0.1 |
| Iron | 7870 | 2e8 | 150,000 | 100,000 | 0.2 |
| Rubber | 1200 | 1e5 | 1,000,000 | 700,000 | 0.05 |
| Glass | 2500 | 7e7 | 2,000 | 1,800 | 0.02 |

The thresholds were measured, not derived. The comment above the presets
says a first attempt scaled them with stiffness and got rubber and iron
backwards; a temporary log inside FEMFX then measured the real stress
each material reaches in this engine's standard fracturable-cube drop
(rubber about 1,200 to 8,450; iron about 6,690 to 314,820), and each
threshold was placed within its own material's range: glass and stone
near the low end (they break), wood in the middle, iron high (it mostly
dents), rubber above its maximum (it never breaks).

The scenes use their own materials, with values next to them in
`spawnScene`; for example the glass sheet's threshold is 1.5e5 because
breakables compare a different stress (see below).

### The simulation: tetrahedra, elasticity, plasticity

FEMFX represents a solid as a mesh of tetrahedra (tets). Each step it
works out how much each tet is stretched or squashed from its rest shape
and pushes the corners back with a force set by stiffness and Poisson's
ratio. That gives deformation for free: a soft rubber ball flattens when
it lands and springs back.

When the stress in a tet goes above `plasticYieldThreshold` and the
object was spawned with plasticity (`spawnPlasticTetMesh`), part of the
deformation becomes the new rest shape, at a rate set by `plasticCreep`.
The Plastic cube scene uses a very low yield threshold (2.0) and creep
1.0; its comment records how that was checked: the distance between two
corners grew from 1.0000 to over 1.02 and never went back.

Shapes come from `PhysicsModule::buildGridBox` (a box of cells, 6 tets
per cell) and `buildSphere` (the same grid pushed out onto a sphere).
Real meshes can be turned into tets with `khy::voxelizeToTets`
(`VoxelTets.h`) or loaded from `.ktet.json` (`TetMeshAsset.h`).

### Two ways to break

**FEMFX's own fracture** (`spawnFracturableTetMesh`): when a tet's stress
passes `fractureStressThreshold`, FEMFX separates it from its neighbour
along the tet face. The Fracturable cube and the car crash's wall use
it. Without help, every inner face can crack, so objects crumble into
single tets.

**Khymera breakables** (`spawnPatternedBox`): the glass sheet, the brick and
the break test. The object is baked into pieces first
(`khy::bakeFracture` with a `FracturePattern`: `Radial` for glass,
`Voronoi` for stone, `Splinters` for wood, see
[FracturePattern.h](../../engine/include/khy/FracturePattern.h)). Each
step the stress in tets on a piece border is compared with that border's
threshold, overloaded borders break (`khy::BreakGraph`), and a part whose
pieces are no longer connected is swapped for one FEMFX body per
connected group, starting from the old vertex positions and velocities.
The reason is in the comment above `struct Breakable` in
[PhysicsModule.h](../../engine/include/khy/modules/PhysicsModule.h):
measured with `tools/physics_lab`, every chunked brick dropped at 20 m/s
blew up under FEMFX's own fracture, whatever the settings.

Two more ideas make breakables behave:

- **Settle, then arm.** The break test spawns its targets unbreakable,
  waits until they rest (at most 3 s), then sets each tet's threshold to
  the material's plus 1.25 times the stress it carried while settling.
  Only the stress an impact adds can break it, so a plank does not snap
  under its own weight (`TetSpawnOptions::armFractureAfterSeconds`).
- **A fracture seed.** Every breakable's pattern comes from the world's
  fracture seed mixed with its handle, so the same world breaks the same
  way on every run, and a network client can rebuild the host's pieces
  ([docs/NETWORKING.md](../../docs/NETWORKING.md) "Breakables"). The
  panel's Fracture seed row and New fracture seed button change it, so
  it can be set with a controller; the ImGui "Physics" window (F1) has
  the same setting.

### The debris budget

A break adds bodies, and FEMFX costs about 0.15-0.2 ms per awake body per
step on one core. `PhysicsModule::enforceDebrisBudget` keeps at most
`debrisBudget()` pieces of broken breakables: past it, it removes the
oldest sleeping piece, and only when none sleeps, the oldest awake one.
Whole objects are not debris. The budget covers Khymera breakables only;
pieces from FEMFX's own fracture (the fracturable cube, the car-crash
wall) are not counted. The panel's slider calls `setDebrisBudget`; 0
means no limit. See [docs/OPTIMIZATION.md](../../docs/OPTIMIZATION.md)
(item 24).

### The floor, sleeping and threads

The floor is not a body. It is FEMFX's built-in collision plane at y = 0
(`controlParams.collisionPlanes.minY = 0`). The comment in
`PhysicsModule::init` gives the reason: a kinematic ground box used to
wake every resting piece on each step, because FEMFX treats rigid bodies
as always awake; with the plane, a settled 475-piece pile went from about
95 ms to about 0.2 ms a step on one core. The floor you see is a thin
slab clamped to at most 10 m wide (`groundWidth` in `render`), drawn so
its top is exactly at y = 0; the physics plane is unbounded.

FEMFX needs a task system. `PhysicsModule` gives it a thread pool with
one worker per usable core (capped by the engine's resource budget, or
`KHY_PHYSICS_THREADS`). With one worker it runs tasks inline. The history
is in [docs/HISTORY.md](../../docs/HISTORY.md) "Real multithreading".

### Rendering

`PhysicsModule` draws with the engine's `cube.vert` / `cube.frag` and
`shadow.vert` / `shadow.frag` shaders (listed in
[CMakeLists.txt](CMakeLists.txt)), with back faces culled, and a small
procedural texture per material (wood grain, stone speckle, brushed iron,
rubber, glass, lava), 64 x 64, generated in `init`. Every frame it
rebuilds the drawn surface of objects that still have an awake piece,
from FEMFX's vertex positions; sleeping objects keep their last surface.
Fresh crack faces get an interior colour (`khy/InteriorColor.h`). `renderScale` is 1.0 here,
so physics metres are render metres. The class's default is 0.02, which
was tuned for `khy_demo_game`'s small camera.

### Sound

`AudioModule` has two FEMFX inputs. `frameImpacts()`: FEMFX's collision
report (one contact per object pair per step, approaching faster than
1 m/s), plus landings on the floor, which FEMFX does not report, found
from a piece that was falling fast and stopped at the floor.
`frameBreaks()`: a hard hit of the material plus a few smaller ones for
the pieces. The only Jolt bodies are the floor and the character, so
the audio's room and occlusion rays hit nothing above the floor and
everything sounds as if outdoors
([docs/AUDIO.md](../../docs/AUDIO.md) "FEMFX impacts").

### The panel and the developer panels

The panel is `khy::DemoPanelModule`
([docs/DEMO_PANEL.md](../../docs/DEMO_PANEL.md)), built in
`PhysicsDemoModule::init`. The stats line uses
`PhysicsModule::panelStats()`, which exists so a game's own UI can show
what the ImGui panel shows. The slow-motion warning compares
`Application::fixedStepsLastFrame()` with `maxFixedStepsPerFrame()` (4 by
default, G694; docs/TIMESTEP.md): when physics cannot keep up the engine drops time instead of
spiralling, so the game runs slower rather than freezing.

The ImGui windows (the "Physics" window with extra buttons and its own
copy of the fracture seed, "Debug Control", "Performance") start hidden
(`PhysicsDemoModule::init`) and F1 shows them in developer builds.

## Design decisions

- **A separate demo instead of more buttons in `khy_demo_game`.** The
  comment at the top of [main.cpp](src/main.cpp): real physics units (a floor
  at metre scale, gravity 9.88, objects falling from 5 m) "don't share a
  sensible camera" with `khy_demo_game`'s unit cube "without a render-time
  scale hack shrinking everything down to nearly invisible." So
  `PhysicsModule` and `OrbitCameraModule` got constructor parameters
  (`renderScale`, `initialObjectCount`, and the camera's distance, pitch,
  yaw, target) rather than copies ([docs/HISTORY.md](../../docs/HISTORY.md)
  "demos/physics_demo").
- **A character to walk, not an orbit camera (task 135).** Kees,
  2026-11-13, on his phone: "the camera is not tied to the character ...
  that demo needs to be fixed for the phone", and he chose a walking
  character with a follow camera. The player is the starter game's,
  built from `games/template/` rather than copied (the destruction demo
  has its own copy), so it gets every locomotion fix the starter game
  gets. Its actions are only defined when the shared demo controls
  haven't defined them yet, so no key is bound twice.
- **Six objects at the start, spread out.** "Enough to be visibly
  'several things happening,' spread out ... so they don't all land in
  one overlapping pile": `PhysicsModule::init` places them 2.5 m apart on
  a 3-wide grid, 1.5 m higher each, from 5 m.
- **An RmlUi panel instead of the Material Grid and the ImGui window.**
  Commit 944d596: "physics_demo's panel replaces the mouse-only Material
  Grid". The presets moved to static functions
  (`MaterialGridModule::presetCount/presetLabel/presetMaterial`) so any UI
  can use them, and `PhysicsModule` gained `clearAll`,
  `spawnTetrahedronHere` and `panelStats` so the panel calls the same
  code as the ImGui buttons.
- **The demo module only maps input to engine calls.** Every behaviour is
  a public `PhysicsModule` function, so a game, a script or the benchmark
  can do the same thing (the comment above `enum class Scene`: "callable
  from code rather than only from renderUi()'s buttons").
- **Lava is not in the scene list.** Its comment in `spawnScene` calls it
  "an honest, clearly-labeled approximation, not real melting physics";
  the panel sends you to `melt_demo` instead.
- **Thresholds from measurement.** See "Materials": the preset comment
  records the measured stress ranges and why a formula was dropped.
- **Khymera breaks breakables, not FEMFX.** See "Two ways to break": FEMFX's
  own fracture exploded on chunked pieces in every setting tried;
  swapping in new plain bodies at a break is also cheaper
  ([docs/OPTIMIZATION.md](../../docs/OPTIMIZATION.md) item 21).
- **The floor is a collision plane.** It lets settled objects sleep
  (item 1 in [docs/OPTIMIZATION.md](../../docs/OPTIMIZATION.md)).
- **Car crash starts on the floor.** "They used to spawn ~6 m up and
  fall first, which is not what a car crash looks like."
- **A fill light.** The second light is turned on in
  [main.cpp](src/main.cpp) as a cool, dim fill from the opposite side of the
  key light.
- **`main` still checks `KHY_ENABLE_FEMFX`.** CMake already skips the
  folder, but the `#if` keeps `main.cpp` compiling if it is ever built
  without FEMFX, and says why it exits.

## Tuning

| What | Where | Effect |
|---|---|---|
| `renderScale` (1.0), `initialObjectCount` (6) | [main.cpp](src/main.cpp), `PhysicsModule` constructor | render scale of physics units; objects at start |
| Player spawn (0, 0.1, 7) | [main.cpp](src/main.cpp) | where you start; the camera is `khy::CameraRig`'s third-person view |
| Floor width 40 m (`kFloorWidth`) | [PhysicsDemoModule.h](src/PhysicsDemoModule.h) | drawn and walkable floor; past its edge you fall and start again |
| Drop distance 2.5 m, height 4 m | `PhysicsDemoModule::dropInFront` | where a dropped tetrahedron falls |
| Fill light direction, colour, intensity | [main.cpp](src/main.cpp) | softer or harder shadows |
| Material presets | `kPresets` in `engine/src/modules/MaterialGridModule.cpp` | lower `fractureStressThreshold` breaks sooner; lower `plasticYieldThreshold` dents sooner; higher `plasticCreep` dents faster |
| Scene materials, sizes, cells, speeds | `PhysicsModule::spawnScene` | more cells: more, smaller pieces, more cost |
| `chunkSize`, `cellsPerCluster`, pattern | `spawnPatternedBox` calls in `spawnScene` | piece size and how pieces group |
| Debris budget (200 default, 0 = no limit) | panel slider, `setDebrisBudget` | fewer pieces kept, cheaper steps |
| Break-test delay (240 ticks) | `m_breakTestTicks` in `spawnScene` | when the iron balls come |
| Spawn height (5 m) | `m_nextSpawnHeight` in `PhysicsModule.h` | drop height for tetrahedra and scenes |
| `KHY_PHYSICS_THREADS` | environment | FEMFX worker threads |
| Fixed-step rate and maximum steps per frame | `Application` (60 Hz, 2) | accuracy versus cost; when the slow-motion warning shows |

## Engine features it uses

| Feature | Header / module | Doc |
|---|---|---|
| FEMFX deformable bodies, plasticity, fracture | `khy/modules/PhysicsModule.h` | [HISTORY.md](../../docs/HISTORY.md) "Physics: AMD FEMFX integration" |
| Materials (physics and look) | `khy/Material.h`, `MaterialGridModule` presets | [HISTORY.md](../../docs/HISTORY.md) "khy::Material" |
| Fracture patterns, pre-baked pieces, break graph | `khy/FracturePattern.h`, `khy/VoronoiFracture.h`, `khy/BreakGraph.h` | [OPTIMIZATION.md](../../docs/OPTIMIZATION.md) |
| Tet meshes from meshes or files | `khy/VoxelTets.h`, `khy/TetMeshAsset.h` | [HISTORY.md](../../docs/HISTORY.md) "Content pipeline" |
| Debris budget, sleeping | `PhysicsModule::setDebrisBudget` | [OPTIMIZATION.md](../../docs/OPTIMIZATION.md), [SCALING.md](../../docs/SCALING.md) |
| Impact and break sounds | `khy/modules/AudioModule.h` | [AUDIO.md](../../docs/AUDIO.md) "FEMFX impacts" |
| Sound visualizer | `khy/modules/SoundVisualizerModule.h` | [AUDIO.md](../../docs/AUDIO.md) |
| The starter game's player: Jolt character, locomotion, animated mannequin, follow camera | `games/template/animation/PlayerModule.h`, `khy/Locomotion.h`, `khy/CameraRig.h` | [MOVEMENT.md](../../docs/MOVEMENT.md) |
| Shared demo controls and their bar | `khy/modules/DemoControlsModule.h` | [INPUT.md](../../docs/INPUT.md) |
| Touch controls (phones) | `khy/TouchControls.h` | [TOUCH.md](../../docs/TOUCH.md) |
| Settings panel (RmlUi, pad + keyboard + mouse) | `khy/modules/DemoPanelModule.h` | [DEMO_PANEL.md](../../docs/DEMO_PANEL.md) |
| Actions and bindings | `khy/modules/InputModule.h` | [INPUT.md](../../docs/INPUT.md) |
| Moods | `Application::setMood` | [MOODS.md](../../docs/MOODS.md) |
| Ragdolls on FEMFX (not used here) | `IRagdollPhysics` on `PhysicsModule` | [RAGDOLLS.md](../../docs/RAGDOLLS.md) |
| FEMFX and Jolt together | `khy/modules/PhysicsBridgeModule.h` | [PHYSICS_BRIDGE.md](../../docs/PHYSICS_BRIDGE.md) |

## Assets

None of its own and no Synty packs ([docs/SCENES.md](../../docs/SCENES.md)
listed it, as `physics_demo`, among the demos that use no packs). Shapes are built
from grids of tets in code and textures are generated in
`PhysicsModule::init`. From the engine's shared files it uses the
`studio` mood, the Noto Sans Regular and Noto Color Emoji fonts copied by
its [CMakeLists.txt](CMakeLists.txt), and FEMFX itself (vendored and
patched at `third_party/FEMFX/`: MIT, with Sony's vector-maths library
inside under BSD-3-Clause, see
[docs/DEPENDENCIES.md](../../docs/DEPENDENCIES.md)).

## Make a game like this

1. **Build with FEMFX.** `cmake --workflow --preset everything`, or add
   `-DKHY_ENABLE_FEMFX=ON`. Put your game's `add_subdirectory` inside an
   `if(KHY_ENABLE_FEMFX)` block like this demo's.
2. **Copy the folder.** `cp -r tools/physics_bench games/my_wrecker`,
   rename the target, the namespace `khy_physics_bench`, the module and the
   input file. (For a Lua game, `tools/new_game` and the `breakable`
   table in [docs/SCRIPTING.md](../../docs/SCRIPTING.md) give you
   `breakable.box{...}` and `breakable.ball{...}` without C++.)
3. **Pick the right tool per object.** Jolt (`RigidBodyModule`) for
   crates, the level and the character; FEMFX for the few hero objects
   that must dent or break. Add `PhysicsBridgeModule` so the two collide
   ([docs/PHYSICS_BRIDGE.md](../../docs/PHYSICS_BRIDGE.md)); it also hands
   small debris to Jolt, which is far cheaper.
4. **Break things with `spawnPatternedBox`** (or `spawnTetMeshWithOptions`
   with `chunkOfTet` for your own meshes): choose the pattern by material
   and pass `armSeconds > 0` for anything that rests before it is hit.
5. **Dent things with plasticity.** `spawnPlasticTetMesh`, or
   `TetSpawnOptions::plastic`, with a yield threshold low against the
   stresses your impacts reach.
6. **Tune materials by measuring.** Start from the presets, then change
   one threshold at a time and drop the same object from the same height.
7. **Set a debris budget** that fits your frame on your slowest target
   and show the slow-motion warning while you test.
8. **Read next:** [PHYSICS_BRIDGE.md](../../docs/PHYSICS_BRIDGE.md),
   [RAGDOLLS.md](../../docs/RAGDOLLS.md),
   [OPTIMIZATION.md](../../docs/OPTIMIZATION.md),
   [SCALING.md](../../docs/SCALING.md),
   [HISTORY.md](../../docs/HISTORY.md) "Physics: AMD FEMFX integration",
   and `demos/melt_demo` for melting.

Pitfalls the code shows:

- A single tetrahedron cannot fracture or visibly dent; use a grid box.
- The whole-scene capacity is fixed in `PhysicsModule::init` (512 objects,
  4096 pieces); FEMFX logs when a limit is hit.
- A rigid body touching a resting FEMFX piece keeps it awake. Keep
  kinematic bodies away from settled debris.
- Breakable thresholds and FEMFX-fracture thresholds are compared with
  different stresses: the glass sheet's 1.5e5 is not the glass preset's
  2,000.
- `renderScale` must match your camera: 1.0 for metre-scale scenes.
- FEMFX is not deterministic across machines; in multiplayer the host
  decides which borders break and clients follow
  (`setBreakableFollower`, `applyBrokenBorders`).
- A small, light, stiff object (a 57 g tennis ball) loses most of its
  gravity and bounce in FEMFX's implicit solver. To throw one around from
  game code, steer it: `objectMotion` reads its centre and velocity,
  `changeVertexVelocities` kicks, spins or squashes it, `translateObject`
  and `resetObject` put it somewhere. [Tennis](../../games/tennis/README.md) flies
  its ball on its own maths and steers the FEMFX body along, so the
  squash and the wobble stay FEMFX's.

## Files

| File | What is in it |
|---|---|
| [main.cpp](src/main.cpp) | The FEMFX guard, the application, mood, camera, fill light and module list |
| [PhysicsDemoModule.h](src/PhysicsDemoModule.h) | The module: controls summary, chosen material, scene and debris budget |
| [PhysicsDemoModule.cpp](src/PhysicsDemoModule.cpp) | The scene list, the five actions, the RmlUi panel section, input handling |
| [BodiesLab.h](src/BodiesLab.h), [BodiesLab.cpp](src/BodiesLab.cpp) | The Bodies lab scene: PhysicsModule as the lab's FEMFX host, its keys, panel, slow motion and the 1/2/4/8 measurement |
| [game.json](game.json) | Marketplace manifest (id, title, description, tags, modules, requirements) |
| [CMakeLists.txt](CMakeLists.txt) | The executable, fonts and manifest copies, the cube, shadow and RmlUi shaders |
