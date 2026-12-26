# JIGGLE.md — jiggle physics

Secondary motion as core engine functionality: soft parts of a character
(breasts, glutes, belly, thighs, hair, tails) lag, overshoot and settle
when the body moves, and whole soft objects (jelly, slime) dent and wobble.
Everything is in `engine/include/khy/JigglePhysics.h`, pure CPU, no GPU
types, tested in `tests/test_jiggle.cpp`. The demo is `demos/jiggle_demo`.

## The pieces

| Piece | What it does | Cost |
|---|---|---|
| `khy::JiggleRig` | Bone chains become verlet points that chase the animated pose; the bones are turned (and, with `stretch`, lengthened, squashed) to follow them. Runs after the Animator, on its `Pose`. | 8 points for a full body: ~20-40 µs per character per frame, including the pose rebuild |
| `khy::addJiggleBone` | Adds a soft-tissue bone to a rig that has none (most game rigs, Synty's included) and moves the nearby skin onto it. Nothing changes at rest. | load time |
| `khy::inflateSkin` | Reshapes the body: pushes the skin near a point outward (volume in metres). | load time |
| `khy::addHumanoidSoftTissue` | All of the above for any humanoid in one call: finds chest, pelvis and thighs by bone name and the skin around them, reshapes, adds breast and glute bones, returns rig chains and skin zones (belly, thighs, and one on each breast: a bone only swings a breast about a point inside it, a skin zone moves it as a whole and lets it lag, which is most of what a breast does when the body jogs; `HumanoidSoftTissue::breastZones`, `breastTravel`, `breastSkin`). | load time |
| `khy::JiggleSkin` | Jiggle on the mesh without bones: a few verlet points ride on bones and displace the skin near them (`ModelModule::setSkinJiggle`, applied after skinning). Belly, thighs. | a few µs |
| `khy::JellyBody` | A whole soft body: a particle lattice kept in shape by shape matching over every 2x2x2 cell, a rounded render surface embedded in it, two-way collision with balls. | 320 particles, 3 iterations at 120 Hz: ~0.8 ms per frame |

## Bounce per part (G262 r2)

Breasts and buttocks move as whole parts, each on its own spring in three
directions of its own frame: across (left and right), up and down, out of the
body (front and back). `khy::TissueSpring` per part, all in
`HumanoidSoftTissue::breastSpring` / `gluteSpring` and the demo's panel:

- `hz`: bounces per second each way. Lower is softer, slower and swings further.
- `damping`: share of the damping that stops a bounce without overshoot (0 bounces on, 1 settles at once).
- `travel`: the most it moves each way, metres; it eases into this (tanh), never stops hard on it.

What drives them is how the body speeds up and slows down at the part: a
bob moves them up and down, a sway left and right, a body that stops dead
throws them forward, in the air they float up and landing throws them down.
Defaults (G262 r3): breasts 3.2 / 4.4 / 4.4 Hz (across, up, out), damping
0.25 / 0.3 / 0.35, travel 3 / 4 / 2.5 cm; buttocks firmer (4.2 / 5.0 / 5.2 Hz,
damping 0.3 / 0.35 / 0.4) and shorter (1.4 / 2 / 1.2 cm). r2's 2.6 Hz up sat
on a jog's steps (2.7 a second): every stride pumped the breasts to the end of
their travel, 81.8 mm up and down at a jog, a sprint and the stop alike (BUILD
films on 3edd1a10e); over the steps a stride moves a part about half the
body's own bob [theory until the r3 films; Scurr, White and Hedger 2010
measured unsupported breasts in running moving most up and down, then side to
side].

Three solvers move the parts, the same parameters for each
(`khy/JiggleTissue.h`, `JiggleSkin::setTissueKind`, the demo's
`KHY_JIGGLE_SOLVER=springs|jolt|femfx`):

| Solver | What it is | Cost |
|---|---|---|
| Springs (default) | a damped spring per axis, 120 Hz fixed step | 4 parts: microseconds (khy_bench `jiggle_tissue_springs_4`) |
| Jolt | each part a closed, filled soft body (a dome of ~100 vertices) with its back held on the body, in its own Jolt world | khy_bench `jiggle_tissue_jolt_4` (PC and phone: BUILD) |
| FEMFX | each part a dome of ~190 tetrahedra (finite elements) with its back held on the body, in its own FEMFX scene; stiffness from `hz` (a share below 1 for a sweep: `KHY_TISSUE_FEMFX_SOFT`, damping follows), Poisson 0.3 (0.4 locked the coarse tets: 1.2 mm throw instead of 19, G262 r3c), Rayleigh damping 2 zeta omega | khy_bench `jiggle_tissue_femfx_4` |

The soft solvers squash and bulge for real inside; what the skin is given
of them is where each part's middle went (the mean of its free vertices),
eased into the same travel. Zones reach `breastZoneRadius` (0.1 m for a
1.8 m person): r1's 0.125 m reached the other breast and the breastbone,
so the chest moved as one lump.

Contact: `JiggleSkin::setColliders` takes capsules (a stick). They push the
parts (each solver its own way: springs move the part by `TissueZone::give`
of the press, the soft bodies are pushed vertex by vertex) and, where they
still press in after that, dent the skin there (an extra skin zone at the
point pressed). The skin's normals bend with every zone
(`skinJiggleNormal`, skin.comp), so a dent shades as one: in r2 the dent moved
the skin but the light fell as on smooth skin, and from the front none
showed. `pushParts = false`: dents only. The demo's stick test
(`KHY_JIGGLE_STICK=1`): she stands, a stick passes in front of her breasts
left to right and back, then behind her buttocks, pressing in
`KHY_JIGGLE_STICK_DEPTH` (1.8 cm); `KHY_JIGGLE_STICK_MODE=dent` for dents
only. Every 2 s the demo logs a `[g262]` line: the solver's ms per frame,
its points, each part's travel peak to peak each way (mm) and the stick's
press. Films with those lines: `tools/jiggle/g262r2_film.sh BIN_DIR OUT
[springs|jolt|femfx] [tour|stick|dent]`.

## Use

```cpp
khy::ModelData body = khy::loadModel(path, options);
khy::HumanoidSoftTissue tissue;
tissue.bust = 0.06f;   // metres of extra volume, 0 = the artist's shape
tissue.glutes = 0.05f;
khy::HumanoidJiggleSetup setup = khy::addHumanoidSoftTissue(body, tissue);
// ... retarget clips onto `body` now (the new bones stay at rest in them)
auto id = models.add(std::move(body), "my-character");

khy::JiggleRig rig(rigData, setup.chains);
khy::JiggleSkin skin(rigData, setup.zones, setup.zonePositions);
// every frame, after the Animator:
khy::Pose pose = animator.pose();
rig.apply(rigData, pose, instanceTransform, dt);
skin.apply(rigData, pose, instanceTransform, dt);
models.setSkinJiggle(instance, skin.offsets());
khy::poseToLocals(pose, *models.boneLocals(instance));
```

Hair, tails, antennae: `JiggleRig::Chain{ firstHairBone }` on the rig's
own bones; the last bone gets a virtual tip continuing its parent's
direction. `JiggleCollider` spheres and capsules keep points out of the
body.

## Settings (`khy::JiggleSettings`, all 0..1 unless noted)

- `stiffness`: pull back to the animated pose each step.
- `soften`: how much weaker that pull is near rest (soft wobble for small
  motions, still held for big ones).
- `stretch`: 0 keeps bone length, 1 is a free spring (squash and stretch;
  a one-bone chain from `addJiggleBone` scales along its axis, keeping volume).
- `drag`: damping relative to the parent (the tissue's own wobble).
- `airDrag`: damping in the world (what makes a ponytail trail).
- `gravity`: multiple of world gravity (sag). `blend`: 0 = animation only.
- `angleLimit` (degrees), `maxStretch` (ratio), `radius` (metres, for colliders).

## How it's built (and what the "jiggle physics" trope gets wrong)

Techniques from naelstrof's JigglePhysics for Unity, rewritten for this
engine rather than copied, plus fixes for what makes jiggle look bad:

- **Driven by the difference from animation.** Points chase where the
  pose puts them, so the authored pose always wins and nothing drifts. A
  character standing still has no energy to bounce with: no bouncing on
  its own at idle.
- **Fixed internal step (90 Hz) with interpolation of the offset from the
  pose**, not of the positions. Frame-rate independent, and no lag or
  jitter against the body at any frame rate (interpolating positions would
  trail the body by one step).
- **Two drags.** Relative drag damps the tissue's own wobble, air drag
  damps world motion. Separate, so riding in a car or an elevator doesn't
  set everything wobbling forever.
- **Soften near rest**, angle limits, hard length clamps, colliders: it
  stays anatomically sane whatever the sliders say.
- **Every step is a blend or a clamp, never a force.** It can't explode.
- **Sleep.** A rig whose points are still and whose pose isn't moving
  skips its solve. **Teleports** (more than `teleportDistance` in one
  frame) reset instead of whipping across the map.
- **Hitches** run at most 4 steps and drop the rest.
- **Flat-shaded art.** `inflateSkin` pushes by position, never by vertex
  normal: low-poly meshes split every corner per face, and a normal-based
  push would tear them open.

The jelly uses lattice shape matching (Müller et al. 2005, "Meshless
deformations based on shape matching"; per-cell regions as in Rivers &
James 2007, "FastLSM"). Each cell's rotation comes from Müller et al. 2016,
"A robust method to extract the rotational part of deformations",
warm-started from the last step, so three iterations are enough. Balls
collide with the particles and with the top as a height field, so a fast
ball can dent the jelly but never end up inside it.

## Why not FEMFX

FEMFX (`khy::PhysicsModule`) solves real volumetric elasticity and
fracture; that's the right tool for breakable hero objects. Jiggle is
secondary motion that has to run on every character every frame: FEMFX
costs about 0.2 ms per body per step on its own and needs a tet mesh; the
rig above costs tens of microseconds for a whole character and needs
nothing but the skeleton. For a jelly you want to *break*, FEMFX is still
the tool (see the physics demo's rubber ball); for a jelly that wobbles,
`JellyBody` is ~0.8 ms and works on builds without FEMFX (the default). G262 r2 puts FEMFX (and a Jolt soft body) under
breasts and buttocks anyway, to compare look and cost on the same body: see
"Bounce per part".

## The demo

`cd build/bin && ./demos/jiggle_demo`. `Tab` switches scenes.

- **Jelly**: balls rain onto a jelly with fruit set in it. `Space` toggles
  the rain, `B` drops a big ball, `P` squishes it, `R` resets; sliders for
  firmness, iterations, damping, and the look: flavour (strawberry, lime,
  blue raspberry, orange, panna cotta, clear gelatin), density, milkiness.
  `KHY_JELLY_LOOK=0..5` picks the flavour.

  The jelly is drawn with `DynamicMeshRenderer::drawTranslucent`, a
  reusable translucent material (`engine/shaders/translucent*.{glsl,frag}`): one
  pass multiplies what's behind by the transmittance (Beer-Lambert through
  a thickness that grows toward the silhouette, so edges look richer, as
  real jelly does), a second adds Fresnel reflection, light scattered
  inside, light shining through from behind and a glossy highlight. No
  sorting or extra render targets; draw it after the opaque scene.
- **Body**: Quaternius' Universal Base Characters woman
  (`assets/bodies/ubc_female/`, CC0, on UAL's skeleton), uncovered (the pack's
  body has no nipples or other marks), her bust and buttocks a little fuller
  (`KHY_JIGGLE_BUST` 0.018, `KHY_JIGGLE_GLUTES` 0.012 m); the panel's
  "Bounce" rows pick the solver and set each part's springs. Before G262 r2,
  and with `KHY_JIGGLE_BODY=vitruvian`: a full-figured woman (our Vitruvian body,
  `assets/bodies/vitruvian_voluptuous.glb`, CC0, with Vitruvian's own
  Mixamo skeleton and skin weights; a body with none is rigged at load by
  `khy::autoRigHumanoid`, [AUTO_RIG.md](AUTO_RIG.md)) with
  soft-tissue bones from `addHumanoidSoftTissue` and strand hair
  ([HAIR.md](HAIR.md)); `KHY_JIGGLE_CHARACTER` picks a Synty character
  reshaped with `addHumanoidSoftTissue` instead. She runs
  a circle on UAL clips: stand, jog, jump, sprint, stop dead, jump,
  walk (`5`, the tour), or `1`-`4` for one gait, `Space` to jump. The camera
  follows from the side. "Twin without jiggle" adds the same body without
  jiggle a metre ahead of her, in the same pose; "Show points" draws the simulated points
  (pink) against their animated targets (blue). Breast and glute sliders.

Environment: `KHY_JIGGLE_SCENE=body`, `KHY_JIGGLE_MOVE=0..4`,
`KHY_JIGGLE_SOLVER=springs|jolt|femfx`, `KHY_JIGGLE_STICK=1`,
`KHY_JIGGLE_STICK_MODE=push|dent`, `KHY_JIGGLE_STICK_DEPTH=<m>`,
`KHY_JIGGLE_CHARACTER=SK_...`, `KHY_JIGGLE_BODY=ubc|vitruvian|<file>`,
`KHY_JIGGLE_HAIR=<style>`, `KHY_JIGGLE_TWIN=1`,
`KHY_JIGGLE_VIEW=yaw,pitch,distance` (screenshots), `KHY_JIGGLE_TRACE=1`
(logs swing and stretch every frame). The body scene needs `assets/bodies/vitruvian_voluptuous.glb` and
`assets/animations/UAL1_Standard.fbx`, both in the repository (see
SCENES.md); `KHY_BODIES_DIR` moves the first.
