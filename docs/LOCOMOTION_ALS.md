# LOCOMOTION_ALS.md — ALS-style locomotion

The engine's take on the **Advanced Locomotion System** (ALS V4, the
community C++ version: [ALS-Community](https://github.com/PanicPetal/ALS-Community),
MIT). Its source is the base; its Unreal parts are not. Played with the
**Universal Animation Library 2** (Quaternius) on `khy::AnimPlayer`
([ANIMATION_PLAYER.md](ANIMATION_PLAYER.md)), it is the locomotion every
game and demo can use.

What ALS gives us, and where it lives:

| ALS part | In khymera-engine | Status |
|---|---|---|
| Mantle component: low, high and falling-catch mantles (plus our climb up from a hang), a clip per type with a position/correction curve and a starting offset, play rate and start position by height, mantling onto moving objects | `khy/Mantle.h`, `khy::Locomotion` (`TraversalStyle::Als`) | Phase 1 (this) |
| Motion warping (from Unreal's Game Animation Sample, not ALS): the clip's path bent onto named targets in windows, so one clip fits many obstacles | `khy/MotionWarp.h`; the vault, and mantles as a mode | Phase 1c |
| Gait blending, stride and play rate, starts, stops, pivots, turn in place, foot locking, lean, roll on a hard landing | `khy::AnimPlayer` mixers + a locomotion animation layer | Phase 2 |
| Overlay poses and body-part layering, aim and look offsets, rotation modes, ragdoll and get up | AnimPlayer layers with bone masks | Phase 3 |
| Everything as one data file per project, Lua `loco.*` | `.loco.json` | Phase 4 (the editor's viewer comes after) |

**Licence.** ALS-Community's `Source/` is MIT (copyright 2020 Doğa Can
Yanıkoğlu and LongmireLocomotion); the notice is in
[third_party/LICENSES/ALS-Community-MIT.txt](../third_party/LICENSES/ALS-Community-MIT.txt) and in
[DEPENDENCIES.md](DEPENDENCIES.md). Its `Content/` folder (the mannequin
animations, the mantle curves, the blueprints) comes from Epic's
marketplace ALS V4 and is only for Unreal: none of it is used. The clips
are Quaternius' (CC0); the curves are baked from them here.

## Mantling (phase 1)

A climb onto a top (a block, a ledge, a wall you can stand on) works the
ALS way when a game picks it:

```cpp
khy::Locomotion::Settings& s = loco.settings();
s.traversal = khy::Locomotion::TraversalStyle::Als; // Classic (the default) keeps the fixed path
s.mantles = myMantles;                              // std::shared_ptr<const khy::MantleSet>; null = the built-in curves
```

Locomotion still decides *whether* (its probe finds the top, checks there
is room to stand, and says vault, climb or nothing). ALS decides *how*:

1. **The type.** In the air it is a **falling catch**; on the ground a top
   higher than `MantleSet::highFrom` (1.25 m, ALS's 125 cm) is a **high
   mantle**, anything lower a **low mantle**. Vaults over thin obstacles,
   hangs, ledge leaps and wall runs are Locomotion's own and work the same
   in both styles.
2. **The asset.** Each type has a `MantleAsset`: the clip, a curve, where
   the clip starts (`back` metres from the wall, `down` metres below the
   top), and how the height maps to a play rate and a start position. A
   top lower than the clip was made for skips the clip's first part, so
   the body starts at its real height.
3. **The motion** (`khy::MantleMotion`, ALS's `MantleUpdate`). Every frame
   the body is placed from the curve: the *xy* and *z correction* channels
   move it from where it really started onto where the clip starts, then
   the *position* channel (and our *height* channel, so a climb can go up
   before it goes in) moves it onto the target. A short blend-in from the
   real start hides any difference (no pop).
4. **Moving ledges.** The target is kept relative to the body it stands on
   (`Obstacle::base`), so a platform that moves carries the mantle, and the
   character rides it at the end. A ledge faster than
   `Settings::mantleMaxBaseSpeed` (3 m/s) is climbed the classic way.
5. **The clip** plays at `mantle().clipTime()`: the animation and the body
   read the same clock, so the hands land on the edge.

`Locomotion::mantling()`, `mantle().type()`, `mantle().asset().clip`,
`mantle().clipTime()` and `traversalProgress()` tell the animation side
what to play.

### Curves from the clip (`khy::bakeMantle`)

ALS ships a hand-drawn curve per mantle clip, made in Unreal. Here the
curve comes from the clip itself: `bakeMantle` follows the pelvis through
the clip, and its rise and travel become the curve (height and position
progress), `down` and `back`. The pelvis travel then comes out of the clip
(it plays in place) since the body now carries it. Any climb clip works
this way, from any pack; a clip that doesn't climb (the pelvis rises less
than 0.3 m) is refused and the hand-made curve stays.

### The data (for the editor)

A `MantleSet` reads and writes JSON (`fromJson`, `toJson`); unknown fields
are errors, so a typo shows. Keys are `[time, position, xy, z, height]`:

```json
{
  "highFrom": 1.25,
  "low":  { "clip": "ClimbUp_1m", "back": 0.55, "down": 1.0,
            "lowHeight": 0.5, "lowPlayRate": 1.0, "lowStartPosition": 0.42,
            "highHeight": 1.0, "highPlayRate": 1.0, "highStartPosition": 0.0,
            "blendIn": 0.2,
            "keys": [[0, 0, 0, 1, 0], [0.2, 0, 1, 1, 0.12], [1.0, 1, 1, 1, 1]] },
  "high": { "clip": "ClimbUp_2m" },
  "fallingCatch": { "blendIn": 0.12 }
}
```

The phase 4 profile (`.loco.json`) carries this per project or demo, and
the editor's animation viewer edits it.

## Motion warping (phase 1c)

ALS fits a mantle with its correction curve. Unreal's Game Animation
Sample adds *motion warping*: the clip carries windows that end on named
targets ("front ledge", "back ledge", "back floor"), and the body is bent
onto them, so one vault clip fits a thin fence and a deep wall, a low one
and a high one, from close up or a long run-up. `khy::MotionWarp` is our
version (the idea, not their code or assets):

- `khy::WarpTrack`: the clip's pelvis path in its own frame (right, up,
  forward), its windows and the obstacle height it was made for. Plain
  JSON for the editor's timeline. `bakeWarpTrack` reads it from a clip,
  `findVaultWindows` finds vault windows from the path: the hands land
  when the body is halfway up, leave when it is halfway down, the feet
  land when it is down; the planted hand gives the obstacle height.
- `khy::MotionWarp`: per axis, the clip's movement (up scaled by
  obstacle height / the clip's) plus a correction that is exactly right
  at each window's end and a smooth monotone curve in between, so the body
  never overshoots a target and comes back. A target pins chosen axes:
  the vault pins sideways and forward at the ledges and everything at the
  floor, so the height between is the clip's own arc.

Where it is used (`TraversalStyle::Als`):

| Move | Targets | Setting |
|---|---|---|
| Vault | frontLedge (the body at the near face), backLedge (past the far edge), backFloor (`Obstacle::target`) | `Settings::vaultWarp` (null = Locomotion's own arc) |
| Mantles | frontLedge (the holding hand on the edge), top (where the clip's feet end on the top) | `MantleAsset::follow`: `Warp` when the clip has hands and feet (bakeMantle finds their holds), else `Curve` ("follow" in JSON) |

The clip plays at the warp's time (`Locomotion::vaultClipTime()`,
`MantleMotion::clipTime()`), so the hands and feet stay in step with
where the body is. The UAL2 clips have no forward travel at all (even in
`UAL2_RM.fbx`), so the forward path comes from the targets and the clip
gives the height and the timing.

### Climbs that sit on the world (contacts)

A climb must not put the arms through the top or step on air. The clip
knows where its ledge is: its hands rest on it, its feet stand on the
floor and then on the top. `khy::bakeContactPath` reads that:

- **Holds.** A hand holds while it stays at the edge height (from just
  below to a little above: a hand pressing on the top lifts its wrist as
  the arm straightens) and doesn't move forward (a hand moving forward at
  edge height is reaching for it). A foot holds on the floor it left or,
  after a hand held, on the top. At least 3 frames.
- **Up** is the floor under the feet, from where they start to where they
  end, never back down. Only that rise is taken out of the pelvis
  (`AnimationSet::moveBone` with the clip time), so the hands and feet
  keep their heights against the edge and the top.
- **Across**, the body moves so holding limbs stay where they took hold,
  is kept in front of the face while a foot is below the top (no knees in
  the wall), and goes in until the rear foot is a heel's length onto the
  top.
- The holds go into `WarpTrack::contacts` (JSON: `"contacts"`).

At run time `MantleMotion` puts the body where the holding hand is on the
world's edge (also when a lower top skips the clip's start: the rise from
there is scaled to the top) and ends where the clip's feet are on the top;
Locomotion ends the climb there. The starter game then (`PlayerBody::contactIk`):

- switches the feet's ground pull off at once in climbs, hangs and vaults
  (`CharacterIk::feetOnGround(false, true)`; fading, it dragged the rising
  body and arms down into the top);
- lifts a foot a little below the top onto it and pushes one deep in the
  block out to its face;
- makes holding hands grab the corner, the wrist just outside the face so
  the forearm comes up past the corner, not through it
  (`PlayerBody::gripEdge`). Hanging, the hand hooks over the corner
  halfway between the forearm and flat (fingers over the top, palm into
  the corner, the wrist hardly bent); pushing on the top, the palm lies
  flat. Hanging hands hold unless the clip moves one on along the edge
  (a shimmy's leading hand, faster than the other); in
  a climb, while the mantle's track says they hold, and further in once
  the forearm is over the top. A hand deep in the block goes out to its
  face. Moved hands keep the clip's elbow and their place along the edge.
  `KHY_CONTACT_IK=0` turns all of this off to compare.

The starter game also picks the vault by the **lead foot** (the GASP
chooser idea): `SafetyVault` or its mirror, whichever has the foot that
is in front at take-off in front, so the stride carries on into the vault.

## The clips

| Move | Universal Animation Library 2 | Without it (UAL1 only) |
|---|---|---|
| Low mantle | `ClimbUp_1m` (0.67 s) | `Jump_Start` posed by progress, hands on the edge by IK |
| High mantle, falling catch | `ClimbUp_2m` (1.30 s) | the same |
| Vault | `SafetyVault` (0.73 s) | `Jump_Loop` posed by progress, hands by IK |
| Wall run | `WallRun_L_Loop`, `WallRun_R_Loop` | `Sprint_Loop` |
| Hang, shimmy, hops, climb up | Mixamo clips (below) | the take-off pose, hands by IK |

UAL2 is not in the repository: put `UAL2.fbx` and `UAL2_RM.fbx` next to
`UAL1_Standard.fbx` in `assets/animations/` (a folder under it is fine),
or keep the *Universal Animation Library 2* pack in your asset folder
([ASSETS.md](ASSETS.md)). The climbs and the vault come from
`UAL2_RM.fbx`, the root-motion export: in `UAL2.fbx` (in place) their
rise is taken out, so there is nothing to bake a curve from. The wall
runs come from `UAL2.fbx`. The starter game logs which mantles it baked.

### Hanging: Mixamo clips

Neither UAL pack has a hang. Mixamo's are free to use but not open
source, so they never go in the repository (`.gitignore` keeps
`assets/animations/mixamo/` out). Download them yourself (FBX Binary,
Without Skin, 30 fps, no keyframe reduction) into
`assets/animations/mixamo/` or point `KHY_MIXAMO_DIR` at a folder (the
first `assets/animations` up the tree that has a `mixamo/` folder is used,
so `khymera-engine/assets/animations/mixamo/` is found from `play/` and from the
build; docs/ASSETS.md). File
names are matched by their letters and digits, so "Hanging Idle.fbx" and
"Hanging_Idle.fbx" are the same. The " (1)" a browser adds to a file
downloaded twice is ignored: "Hanging Idle (1).fbx" is "Hanging Idle".
Each clip is retargeted onto the mannequin, renamed after its role (Mixamo
calls every clip `mixamo.com`) and moved so the wrists sit on the edge
where Locomotion holds it. A side
that is missing is the other side mirrored.

| Role | Braced (feet on the wall) | Free (no wall under the edge) |
|---|---|---|
| Idle | Hanging Idle | Hanging Idle 2, or Hanging Idle |
| Shimmy left / right | Braced Hang Shimmy / mirrored | Left Shimmy / Right Shimmy |
| The catch | Jumping To Hanging, or Braced Hang | Jump To Hang |
| Let go | Braced Hang Drop | Freehang Drop |
| Hop left / right / up | Braced Hang Hop Left / Right / Up | Free Hang Hop Left / Right |
| Climb up (the `fromHang` mantle) | Braced Hang To Crouch | the same |

Braced or free is decided when the hands catch: a ray from where braced
feet would be finds the wall, or not. A kind with a clip missing plays
the other kind's. The shimmy plays faster with the shimmy speed (one
cycle per 0.6 m, between half and double speed); hops are posed by the
leap's progress; the catch starts where its hands reach the edge.

## In the starter game

`games/template/animation/PlayerBody.cpp` is the worked example: the body plays on
an `AnimPlayer` (a speed mixer for idle, walk, jog and sprint; the jump,
fall and land clips; the mantle clip at the mantle's time), the mantles
are baked from UAL2 at load, and `PlayerModule` turns on
`TraversalStyle::Als` with them. The level (`scripts/game.lua`) has two
walls to hang from: the grey one braced, the one with the orange overhang
free. Jump at the top to catch it, steer sideways to shimmy, jump to climb
up, crouch (C, pad B) to let go.

## Tests

`tests/test_mantle.cpp` (curves, the height mapping, the motion starts on
the body and ends on the target, a moving target, JSON, baking a synthetic
climb clip, a hang climb measured by its feet) and the `LocomotionAls.*`
tests in `tests/test_locomotion.cpp` (low and high mantles, a falling
catch, a mantle onto a moving platform, the climb up from a hang, the
classic style unchanged). `tests/test_animator.cpp` covers the clip edits
the hang clips need (`offsetBone`, `removeTravel` on an animated root).
`tests/test_motion_warp.cpp` covers the warp (targets hit at each window's
end, forward never back, height scale, yaw and a mid-clip start, finding
vault windows and the obstacle height from a clip, JSON) and the contact
path (up from the feet's floor, hands holding still, a reach is no hold,
holds in JSON, moveBone's clip time); `LocomotionAls.WarpedVault*` /
`WarpModeMantle*` the moves; `CharacterIk.FeetOffTheGroundFadeOrSwitchAtOnce`
the ground pull switch.
