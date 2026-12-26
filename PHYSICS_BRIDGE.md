# FEMFX <-> Jolt bridge

FEMFX (deformable, breakable objects) and Jolt (rigid bodies, the
character) are two separate worlds. `khy::PhysicsBridgeModule` (issue #7)
lets them meet. Add it next to `PhysicsModule` and `RigidBodyModule`, as
`khy_demo` does.

## What it does, every fixed step

1. **Jolt -> FEMFX.** Jolt bodies and characters near *moving* FEMFX
   pieces are mirrored into FEMFX as kinematic boxes
   (`PhysicsModule::setExternalBoxes`). Pieces land on crates and walls,
   bounce off them, and get shoved by the character. A box is exact for
   Jolt boxes and the shape's bounds for spheres, capsules and hulls.
   Triangle-mesh bodies (Synty level meshes) are left out.
2. **FEMFX -> Jolt.** FEMFX reports no contact forces, so the bridge
   measures them. It records the velocities of the vertices near each
   movable box before the step. After the step, a vertex at the box's
   surface whose velocity changed (beyond gravity) away from the box was
   pushed by it, and the box gets the opposite push
   (`khy::boxContactImpulse`). A shard resting on a crate presses it down
   with its weight. A shard flying into a crate's side pushes it along.
   The pushes go into Jolt as impulses (`RigidWorld::addImpulse`).

## Why only near moving pieces

FEMFX treats rigid bodies as always awake, and a rigid body touching a
sleeping piece wakes it (docs/PERFORMANCE_NOTES.md: that once kept a
settled pile of 480 pieces awake). So a box exists only while a piece
near it is awake, or while the Jolt body itself moves into a piece.
Settled scenes have no boxes and cost nothing. The proxies also have
FEMFX sleeping on, so pieces resting on them can fall asleep.

## Collision groups

FEMFX starts with every collision group colliding only with itself.
`PhysicsModule` pairs the pieces (group 0) with the proxies
(`kExternalCollisionGroup`, 4) and with ragdoll limbs (group 3). Without
that pairing the proxies exist but nothing hits them.

## Rubble: small pieces leave FEMFX (issue #31)

FEMFX costs ~0.15-0.2 ms per awake piece a step; Jolt a few microseconds
per body. So once a breakable's break has played out (the piece is past
its break grace and not about to split), the bridge hands pieces over:

- pieces that are a single baked chunk (nothing left in it to break): any
  up to `rubbleMaxSize` (0.35 m) and `rubbleMaxTets` (64), and larger ones
  up to `rubbleMaxChunkSize` (0.8 m).

A piece that still holds several chunks stays in FEMFX however small, so
it can break again there (ENG-G10). In practice breakables shatter along
every chunk: in the breaking yard (`KHY_DEMO_BRIDGE=1`, plus a stone brick
thrown at the ground) all 67 pieces that went were single chunks.

Each becomes a Jolt convex hull of its vertices with the piece's mass,
velocity and spin (`PhysicsModule::describeRubble`), and the piece leaves
the FEMFX scene (`convertToRubble`). PhysicsModule keeps drawing its
frozen surface where Jolt puts it (`setRubbleTransform`), and a
breakable's embedded render points (Synty props) follow it too. At most
`rubblePerStep` (6) go per fixed step, so a pane shattering into 30
shards is spread over a few steps. `rubbleBudget` (800) caps the Jolt
debris: past it the oldest resting piece is removed.

Rubble doesn't break again: it is one rigid hull, and only pieces with nothing left to break become rubble. (Builds without FEMFX
break on Jolt from the start, where groups of pieces do break again:
BREAKABLES.md "Without FEMFX".) Rubble isn't mirrored back into FEMFX as boxes: FEMFX pieces pass through
shards lying on the ground (a detail; dozens of shards would fill the
proxy budget). Pieces broken by FEMFX's own fracture (not a breakable)
stay in FEMFX.

## One interface for both engines

`khy::IPhysicsWorld` (khy/Capabilities.h) is what both modules answer:
raycasts, blasts (a velocity change fading with distance), stats and
bounds queries. `khy/PhysicsWorld.h` asks every module at once:

```cpp
auto worlds = app.findCapability<khy::IPhysicsWorld>();
khy::IPhysicsWorld::Hit hit = khy::physicsRaycast(worlds, from, dir, 50.0f); // closest, either engine
khy::physicsBlast(worlds, hit.point, 3.0f, 8.0f);                            // crates, shards and glass alike
```

Ragdolls go through `IRagdollPhysics` the same way; `bestRagdollPhysics()`
picks Jolt's when both engines are there (joint limits, limbs collide),
FEMFX's otherwise. [RAGDOLLS.md](RAGDOLLS.md) has the presets and their limits.

## Things that exist in both worlds

A support block that is both a FEMFX object and a Jolt static box
(`khy_demo`'s breaking yard) must not be mirrored: FEMFX would find a
kinematic box inside its own block. `PhysicsBridgeModule::ignore(body)`
leaves such a body out.

## Trying it

- `KHY_DEMO_BRIDGE=1 ./games/khy_demo` (a FEMFX build) drops an iron ball on the
  yard's glass. The shards fall on the three small crates under it.
  Then it rolls a second ball along the ground into the pyramid's
  bottom crate. The log says how far the crates moved.
- `KHY_BRIDGE=0` turns the bridge off, for comparison: the shards then
  fall through the crates to the ground.
- `KHY_RUBBLE=0` keeps every piece in FEMFX, for comparison.
- `KHY_BRIDGE_LOG=1` logs once a second how many boxes are mirrored and
  how many pushes went into Jolt, and what the bridge costs a step. The "FEMFX <-> Jolt" panel (F1) shows
  the same, with an on/off switch and a push scale.

## Measured (FEMFX build, Xvfb, 2026-09-26)

| | Bridge on | Bridge off |
|---|---|---|
| Glass shards on the three crates | 120-300 N s of pushes a second, crates settle 3-4 mm | shards pass through |
| Iron ball rolled into a crate | crate knocked 0.84 m back | ball passes through |
| Bridge cost | 0.04-0.05 ms a fixed step (6-14 boxes) | 0 |

Rubble (same run, `KHY_DEMO_BRIDGE=1`, Debug build, Xvfb, 2026-09-26):

| | Rubble on | `KHY_RUBBLE=0` |
|---|---|---|
| Glass pieces left in FEMFX | 0 of 31 (all to Jolt within a second) | 31, all awake |
| FEMFX step, the second the glass breaks | 15.5 ms avg, 26 ms max | 30 ms avg, 45 ms max |
| FEMFX step afterwards | ~9.5 ms (8-9 awake pieces) | ~22 ms (40 awake pieces) |
| Bridge cost, handoff second | 0.15 ms a step | 0.09 ms |

`khy_physics_benchmark` doesn't add the bridge, so its numbers are
unchanged.

## Wake-up zones: soft bodies only where something hit (row 29c)

Things that bend (a steel beam, a car door, a brick wall) stand still as
plain static bodies until something hits them. A hit wakes the one it
struck into a FEMFX body (or khy::VehicleCage's springs). That body bends,
breaks (the pieces go to Jolt as rubble, above) and settles. Then it bakes
its new shape back and frees its tetrahedra (research/femfx-worlds.md, H1
and H2). `khy::WakeZones` (khy/WakeZones.h) keeps the books, the same for
any solver:

- **Which thing a hit wakes.** The one whose box holds the point; the
  smallest when boxes overlap.
- **The awake-tet budget** (`tetBudget`, 20 000 by default). When it's
  full, awake things that matter less (importance times how big they look
  from the eye) bake early, the least important first, and only as many
  as needed. If that isn't enough, the thing wakes on its coarser cage. If
  even that doesn't fit, it's refused, and the caller's fallback (rigid
  breakables, khy::Dents) takes the hit. The frame time stays flat, and
  the quality bends instead.
- **When an awake thing has settled.** Its fastest corner has been under
  `settleSpeed` for `settleSeconds`, or `maxAwakeSeconds` have passed
  since its last hit. With `bake` off it only rests, and keeps its tets.

Step 1 is the bookkeeping, with unit tests (tests/test_wake_zones.cpp).

Step 2 is `khy::WakeBodies` (khy/WakeBodies.h): the things themselves, on
QW's cage (khy/VehicleCage.h, task 200 step 2). Each is a placed model
with two cages of tetrahedra round it, the full one (`cage.cell`, 0.3 m)
and a coarser one (`coarseCell` times bigger). Its drawn mesh is glued in
the cage that runs (khy::skinOnCage). A hit cuts the mesh finer where it
lands (khy::refineNear) and pushes the cage's corners there, as a car's
dent does (VehicleWreck). It dents, settles, and the shape it settled in
becomes its still mesh: the next hit bends on from there. A thing given a
break depth (`setBreakDepth`) breaks when a dent goes deeper; the caller
hands it to its rigid breakables (`takeBroken`). Pure CPU, no ModelModule:
the caller draws `Body::dented` (tests/test_wake_bodies.cpp, with the
cage's springs).

The destruction demo uses it on the jackhammer street
(demos/destruction_demo/WakeThings.cpp): any editor-placed copy whose
interactions entry is tagged `bends` (a steel beam, a car door), and
`breaks` too for the brick wall. Bullets, the sledge and grenades dent
them; the panel sets the zone margin, the cage size, the awake-tet budget
and bake on or off. Off: `KHY_OPTION_DESTRUCT_WAKE_ZONES=off`. Round 1
limits: the still hull the bullets hit isn't dented with the mesh; the
thrown ball, the car and the crane's ball don't wake them.

## Limits

- Kinematic proxies can't be moved by FEMFX within a step. FEMFX steps
  first and its measured impulses go into Jolt just before Jolt's step,
  so a push acts in the same step (ENG-G10); the proxy boxes FEMFX sees
  are where the Jolt bodies were after the last step.
- Rubble doesn't deform once it's in Jolt (it holds no unbroken chunks, so there is nothing to break).
- FEMFX's `rigidBodiesExternal` scene mode was evaluated (2026-11-02)
  and doesn't fit Jolt. In that mode the rigid bodies take part in
  FEMFX's own constraint solve: on every inner iteration FEMFX writes each
  body's velocity change out (`FmWriteRigidBodyDeltaVel`), calls the
  island's `innerIterationCallback` so the outside solver runs one
  Gauss-Seidel pass over its rigid-rigid contacts, and reads the result
  back (`FmReadRigidBodyDeltaVel`), then the same for the position pass.
  AMD's sample does it with a second FEMFX scene as the rigid solver.
  Jolt solves a whole step in `PhysicsSystem::Update` and can't be run
  one iteration at a time from outside, so using the mode would mean
  moving the bridged bodies out of Jolt into FEMFX's rigid solver: other
  joints, characters and vehicles stay in Jolt and would then lag the
  other way. The impulse bridge already lands FEMFX's pushes in the same
  Jolt step, so there's nothing to gain that's worth that.
