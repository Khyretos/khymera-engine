# Procedural animation: how it all ties together

This is the map. The details, numbers and papers are in [PROCEDURAL_ANIMATION.md](../PROCEDURAL_ANIMATION.md).

## The one idea

A character's pose is a list of bone transforms (`khy::Pose`). Every frame the pose goes through a **stack of layers**.
Each layer takes the pose, changes a little, and passes it on, with a **weight** so it can fade in and out. Clips are
just the bottom layer. Nothing else is special.

```
 1  clips             Animator / AnimPlayer        what an artist made (or nothing: the rest pose)
 2  masks and adds    blendPosesMasked, addPose    arms wave while legs walk; an additive flinch
 3  legs              ProceduralGait + applyGait   feet find the hills and steps; any number of legs
                      LegPlacer / StairGait        clip legs on hills; foot on each stair tread
 4  body              CharacterIk                  planted feet, hips drop, spine leans, turn order, settle
 5  look              LookAt, then Gaze (last)     head and spine toward a target; eyes on what the action is for
 6  hands and chains  solveTwoBone, solveFabrik,   a hand on a thing, a tail, a tentacle; fingers on an edge
                      solveHumanArm, EdgeFingers
 7  limits            MotionLimits, PosePops       human joint limits, no twitching; finds a pop in a recording
 8  secondary         JigglePhysics                things that lag, overshoot and settle
 9  physics           Ragdoll, PoweredRagdoll      the body follows the pose with motors; a hit pushes it off
```

The order matters: controller first, physics last. When you add a layer, put it where its job belongs in this list.

## Where each block lives

| Block | Header | What it does |
|---|---|---|
| Clips, blend spaces, state machine | `khy/Animator.h` | Sample, blend, crossfade |
| Clips from code | `khy/AnimPlayer.h` | Play a clip with a fade, layers and masks, mixers; the `anim` Lua table ([ANIMATION_PLAYER.md](../ANIMATION_PLAYER.md)) |
| Switch without a pop | `khy/Inertialization.h` | The old motion dies out on a spring |
| Motion matching | `khy/MotionMatching.h` | The frame that fits the pose and the asked-for path plays; `anim.match` ([MOTION_MATCHING.md](../MOTION_MATCHING.md)) |
| Rig, two-bone IK, retargeting | `khy/AnimRig.h` | Posing in the model's own space |
| Gait, look-at, FABRIK, ... | `khy/ProceduralAnim.h` | The reference for the procedural blocks |
| A person's layers | `khy/CharacterIk.h` | Foot planting, weight, turn order |
| Stairs | `khy/StairGait.h` | Feet tread by tread |
| Fingers on an edge | `khy/EdgeFingers.h` | Each finger's pad over the lip |
| Body as capsules | `khy/BodyShape.h` | So IK keeps arms and held things out of the body |
| Human limits | `khy/MotionLimits.h`, `khy/PosePops.h` | Joint speed limits; pop finder |
| Mantle and vault | `khy/Mantle.h`, `khy/MotionWarp.h` | Body follows the clip, bent to hit targets in the world |
| Where the capsule goes | `khy/Locomotion.h` | What inputs mean this frame |
| Hold things | `khy/Equipment.h`, `khy/HandheldFit.h` | Sockets; grips measured from the mesh |
| Jiggle | `khy/JigglePhysics.h` | Secondary motion |
| Ragdolls | `khy/Ragdoll.h`, `khy/PoweredRagdoll.h`, `khy/ScriptRagdoll.h` | Plain data, balance and get-up, the `ragdoll` Lua table |
| Faces | `khy/FaceRig.h` | Blend shapes from an expression |
| Auto rig | `khy/AutoRig.h` | Bones and weights for a mesh with no skeleton |
| Events | `khy/AnimEvents.h`, `khy/Footsteps.h` | Footstep and hit points in a clip |
| Hitboxes | `khy/Hitboxes.h` | Capsules on bones for melee |

## Putting it on any model

```cpp
models.setPoseModifier(instance, [&](std::vector<glm::mat4>& bones, float dt) {
    khy::Pose pose = khy::poseFromModel(model, bones);
    look.apply(model, pose, &targetInModelSpace, dt);
    bones = khy::poseToModel(model, pose);
});
```

It runs after the clip and before skinning. It is skipped while a ragdoll drives the skeleton.

## A whole worked character: the starter player

`games/template/` is the best place to see the stack running on a real person (every game reuses it):

| File | Layer it owns |
|---|---|
| `PlayerBody.cpp` | Loads the clips (Universal Animation Library), builds the `AnimPlayer`, sets weight, inertia, stride matching, the arms' layer for swings, holding things |
| `PlayerGestures.cpp` | The world-driven layer: leans on slopes, looks at things, reaches |
| `PlayerFingers.cpp` | Fingers on the ledge the hand holds |
| `PlayerCrawl.cpp` | Crawling made from the crouch clip when a space is too low |
| `PlayerModule.cpp` | The module: input, `Locomotion`, camera, calls the body each frame |

Its log line "anim weight / gait / body limits ..." prints how well each layer behaves (foot slide, twitch, clipping).
The Animation panel of the [editor](editor.md) shows every layer live.

## Which demo shows what

| Demo | Shows |
|---|---|
| [`procedural_demo`](make/procedural_demo.md) | Four creatures with no clips: the layer order in the smallest form |
| [`walk_demo`](make/walk_demo.md) | One walk clip; slopes, stairs, tight spaces, reaching |
| [`retarget_proof`](make/retarget_proof.md) | Retargeting by bone slots; beside it blend spaces, rest matching, CCD against FABRIK |
| [`jiggle_demo`](make/jiggle_demo.md) | Secondary motion |
| [`cookbook`](make/cookbook.md) | Look-at, two-bone IK, foot placement in 20 lines each |
| [`duel`](make/duel.md), [`tennis`](make/tennis.md) | Stance, guard and swings by IK |
| [`climb_race`](make/climb_race.md) | Hands and feet on holds |

## Rules this motion must follow (Kees)

Human joint limits; no twitching; no clipping; the standing leg stays planted; the gaze follows intent; hitboxes per
body part; strike surfaces. Motion is only done when there is a **video**. The lessons that made these rules are in
[docs/lessons/animation](../lessons/index.md).
