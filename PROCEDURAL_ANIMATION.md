# Procedural animation

Motion worked out every frame instead of played back from a clip: feet that
find the ground, animals with any number of legs that walk, trot and gallop
without a single walk clip, heads that turn toward what they notice, and
bodies that stagger when hit and catch themselves (or don't).

> **Status (2026-09-27):** done: the engine side, the play-to-make blocks
> (Shove, Look at, Look away) and `demos/procedural_demo` are on main and
> tested.

Everything lives in [`khy/ProceduralAnim.h`](../engine/include/khy/ProceduralAnim.h)
(the reference) on top of what was already there:

| Already in the engine | Where |
| --- | --- |
| Clips, blend spaces, crossfading state machine | `khy/Animator.h` |
| Two-bone IK, biped foot placement, retargeting | `khy/AnimRig.h` |
| Ragdolls (humanoid, quadruped), joint limits | `khy/Ragdoll.h`, [RAGDOLLS.md](RAGDOLLS.md) |
| Secondary motion (tails, ears, soft bodies) | `khy/JigglePhysics.h`, [JIGGLE.md](JIGGLE.md) |
| Locomotion controller (what moves the capsule) | `khy/Locomotion.h`, [MOVEMENT.md](MOVEMENT.md) |

Nothing here is new science. The algorithms are the standard published ones:
FABRIK for long chains (Aristidou & Lasenby 2011), the Raibert heuristic for
where a foot lands (Raibert 1986), gait phase tables from biomechanics
(Hildebrand; Alexander 1984, including the Froude number that tells every
animal when to change gait), and motor-driven active ragdolls exactly the way
Jolt's own `JPH::Ragdoll::DriveToPoseUsingMotors` does it (Jolt is already a
dependency; no new library was needed).

## The layers, in order

Every piece is a layer that takes a `khy::Pose` and changes it, with a weight
so it can fade in and out:

```
Animator (clips)                      or the rest pose, for a creature with no clips
  -> blendPosesMasked / addPose       upper body waves while the legs walk; additive flinch
  -> ProceduralGait + applyGait       procedural legs          (or LegPlacer: clip legs on hills)
  -> LookAt                           head / spine toward a target
  -> Gaze (last)                      the eyes on what an action is for
  -> solveTwoBone / solveFabrik       hands on things, tails, tentacles
  -> JigglePhysics                    secondary motion
  -> ActiveRagdoll                    physics follows all of the above; hits push it off
```

## Legs for any animal: `ProceduralGait`

The controller (AI, player input, `khy::Locomotion`) moves the creature as a
point with a heading. `ProceduralGait` plans the footsteps: each foot stays
planted in the world until its turn in the gait, then swings in an arc to
where it will be needed next, found by asking the ground. The body rises and
settles with the terrain, pitches and rolls to its feet, bobs at push-off and
leans into turns.

```cpp
#include "khy/ProceduralAnim.h"

// A dog-sized quadruped: 0.8 m long, 0.3 m wide, hips 0.5 m up.
khy::ProceduralGait gait(khy::makeLegs(4, 0.8f, 0.3f, 0.5f));

auto ground = [&](const glm::vec3& from, glm::vec3& hit, glm::vec3& normal) {
    auto h = physics->physicsRaycast(from, {0, -1, 0}, 3.0f); // any IPhysicsWorld
    if (!h.hit) return false;
    hit = h.point; normal = h.normal; return true;
};

gait.reset(bodyWorld, ground);                                // once, and after teleports
// every frame, after the controller moved the body:
gait.update(bodyWorld, velocity, turnRateDegrees, ground, dt);
for (int i = 0; i < gait.legCount(); ++i) {
    const auto& f = gait.foot(i);                             // f.position, f.normal, f.planted
    if (f.landed) footstepAt(f.position);                     // sound and dust
}
glm::mat4 drawnBody = gait.bodyPose();                        // for the torso / pelvis
```

**Legs** are numbered front to back, left then right: a biped is L, R; a
quadruped FL, FR, BL, BR (the same order as `khy::QuadrupedBones`); six legs
L1, R1, L2, R2, L3, R3; eight likewise. `makeLegs(count, length, width,
hipHeight)` lays out mirror pairs; a `LegDesc` per leg (hip, rest foot, upper
and lower segment lengths, in body space: +Z forward, origin on the ground)
describes anything else.

**Gaits** (`khy::Gait`): walk, trot, pace, canter, gallop, bound, pronk,
tripod, wave, and `Auto`, which picks from speed with the Froude number
v²/(g·hip height): quadrupeds walk below 0.5, trot to 2.5 and gallop above;
bipeds walk then run; six and eight legs wave then run on tripods. Because the
thresholds are relative to leg length, a pug and a horse both change gait at
the right speed for their size. Gaits change mid-stride without feet
teleporting: a leg finishes its swing before the new timing takes over.

**Timing.** A cycle is between `cycleFast` and `cycleSlow` pendulum periods of
the leg (2π√(L/g)), and never so long that a foot would have to drag further
than `strideScale` × leg length. Standing still, feet that ended up far from
rest (`resettle`) step back under the body, one gait beat at a time.

### On a skeleton

For a rigged animal (the Quaternius farm animals, anything with
`QuadrupedBones` names) the same gait drives the bones:

```cpp
auto chains = khy::quadrupedLegChains(model);                 // FL, FR, BL, BR
khy::ProceduralGait gait(khy::legsFromSkeleton(model, chains, modelToBody));
int hips = /* index of "Hips" */;
// per frame:
khy::Pose pose = animSet.restPose();                          // or an Animator pose (idle, eat...)
khy::applyGait(model, pose, chains, hips, gait, instanceTransform);
```

`applyGait` moves the hips by the gait's body sway and puts every foot on its
planned spot with two-bone IK. Knees keep bending the way they bend at rest,
so front knees and hind hocks fold opposite ways.

### Clip legs on hills: `LegPlacer`

An animal with good walk and run clips doesn't need procedural legs, only
feet that meet the ground. `LegPlacer` is `FootPlacer` for any number of
legs: each foot keeps its animated height above the ground under it, the body
drops as far as the lowest foot needs and pitches / rolls to the slope, and
two-bone IK bends the legs.

```cpp
khy::LegPlacer legs(khy::quadrupedLegChains(model), hips);
legs.apply(model, pose, groundInModelSpace, dt, onGround ? 1.0f : 0.0f);
```

## Look-at and aim: `LookAt`

```cpp
khy::LookAt look = khy::LookAt::quadruped(model);   // Neck, Head
// or khy::LookAt::humanoid(model)                  // spine_02, spine_03, neck_01, head
glm::vec3 target = worldToModel * glm::vec4(player, 1);
look.apply(model, pose, noticed ? &target : nullptr, dt);
```

The turn is shared along the chain (more in the head, less in the spine),
limited (`maxYaw`, `maxPitch`) and smoothed (`speed`). A target further round
than `giveUpYaw` is dropped and the head comes back to forward rather than
snapping over the shoulder. For aiming, build a `LookAt` from any chain of
`Link{bone, share}` and pass the weapon's direction as `forward`.

### The eyes on what an action is for: `Gaze`

`LookAt` adds a turn from the model's forward to whatever the clip does; on
a clip that already bends (picking something up) the view overshoots.
`khy::Gaze` measures instead: a point between the eyes and the way it looks
are read off the posed head, and the neck and head turn until that view
points at the target (task 122d, Kees: "a dot representing their centre of
view ... the forward vector of that dot pointing towards the object").

```cpp
khy::Gaze gaze(model);                            // neck_01, head (spineShare 0)
glm::vec3 target = worldToModel * glm::vec4(lanternPos, 1);
gaze.apply(model, pose, picking ? &target : nullptr, dt); // last, after IK
float off = gaze.error();                          // degrees off the target
```

The view eases toward the target (`follow`), never faster than
`maxTurnRate` (300 degrees/s), within `maxYaw` / `maxPitchUp` /
`maxPitchDown` of the chest, and the layer fades in and out (`blendRate`).
Apply it last: the starter player feeds it `Gestures::focus()`, the
intention behind the current action (what it picks up or reaches for, or
Lua `player.look(pos)`).

## A person's arm: `solveHumanArm`

`solveTwoBone` bends a chain wherever its pole says and swings it the
shortest way, so a person's arm can end up reaching through its own back,
bending its elbow backwards or twisting its upper arm. For people, use
`solveHumanArm` ([khy/AnimRig.h](../engine/include/khy/AnimRig.h)): it
places the elbow by its swivel round the shoulder-hand line (Tolani,
Goswami & Badler 2000), starting from where an elbow hangs, and builds
each bone from its direction and the elbow's hinge, so the elbow only
bends forward. `ArmLimits` holds the joint ranges: the shoulder's (in the
chest's frame, so a turned torso turns it), the elbow's bend, the
forearm's twist, the wrist's bend and twist. A goal outside them is moved
to the nearest pose the arm can make, and the result says where the hand
went: attach what the hand holds to that.

```cpp
khy::HumanArm right = khy::makeHumanArm(model, rightArm, leftArm); // once
khy::ArmGoal goal;
goal.hand = targetModelSpace;
goal.handRotation = gripRotation;  // optional: the forearm and wrist turn it as far as they go
goal.elbowToward = poleModelSpace; // optional: leans the elbow, within ArmLimits::swivel
khy::ArmResult held = khy::solveHumanArm(model, pose, right, goal);
```

Raised overhead, the range closes in (`acrossOverhead`, `behindOverhead`:
the hand can't go as far across or behind the head as it can at shoulder
height), and the **shoulder girdle** moves with the arm: when the rig has a
clavicle above the upper arm (`HumanArm::clavicle`, found by name), the
clavicle lifts about one degree for every two the arm rises past shoulder
height (up to `shoulderShrug`, 30°) and swings forward as the hand reaches
ahead (`shoulderReach`). That is the scapulohumeral rhythm every person
has; an arm raised by the shoulder joint alone pinches the mesh at the
shoulder and looks dislocated.

Tennis holds its racket this way (the racket follows the hand) and Climb
Race puts its hands on holds with it. Both use the overload that also
knows the body (`khy/BodyShape.h`: the arm goes round the torso, head and
legs, never through them) and hold things by the palm with the fingers
closed on them (`khy/Equipment.h`); [EQUIPMENT.md](EQUIPMENT.md) explains
both.

## Clip, contacts, lean: `CharacterIk`

`khy::CharacterIk` ([khy/CharacterIk.h](../engine/include/khy/CharacterIk.h))
is the whole layer a person gets on top of their animation, in the order
the big engines run it:

1. **The clip is the base.** The Animator's pose carries the style and
   the timing of every move (walk, vault, climb, hang).
2. **Contacts put the hands and feet where the world says they are.**
   Feet stand on the ground under them (`FootPlacer`, which asks under the
   heel, the ball and the toe tip of each foot and takes the highest, so a
   foot half over a step stands on it and never in it; a planted foot never
   sinks while the smoothing catches up). A foot can also be planted on a
   ledge, a wall or a box top (`foot(side, point, normal)`), and a hand put
   on an edge or a handle (`hand(side, point, elbowToward)`), solved as a
   human arm that keeps out of its own body.
3. **Procedural fine-tuning.** The upper body leans into speeding up,
   slowing down and turning (1.6° per m/s², at most 9°).

Contacts are set every frame in world space; a limb without one fades back
to the clip, so a hand reaching for a ledge or a foot leaving a wall never
pops.

### Weight: planted feet, turn order, settle (task 121)

Three more layers make a body feel heavy instead of floating. Each has its
own switch and numbers in `CharacterIk::Settings`:

| Layer | What it does | Settings |
|---|---|---|
| Foot locking (`footLock`) | A foot the clip has planted (low, and not moving over the ground) is held where it landed until the clip lifts it. When the body turns or shifts more than `maxStretch` over a standing foot, the foot takes a small quick step (`stepTime`, `stepHeight`) instead of sliding. | `on`, `plantSpeed`, `plantHeight`, `maxStretch`, `lockIn`, `releaseTime`, `stepTime`, `stepHeight` |
| Turn order (`turn`) | The head turns first, then the chest, the hips last. `turnTo(yaw, dt)` returns the yaw to draw the body at; the spine, neck and head make up the rest (shares sum to 1, so the head looks where the character faces). | `on`, `hipsHalfLife`, `maxTwist`, `spine`, `chest`, `upperChest`, `neck`, `head` |
| Settle (`settle`) | The pelvis dips on landing (`land(speed)`) and when braking hard, on a spring with a little give. | `on`, `perLandingSpeed`, `perBraking`, `maxDip`, `frequency`, `damping` |

```cpp
// every frame, before drawing the body:
const float drawYaw = ik.turnTo(facingYaw, dt, onGround);  // hips trail, head leads
if (justLanded) ik.land(fallSpeed);
ik.apply(rig, pose, modelToWorld(drawYaw), groundRay, velocity, dt);
```

`Settings::measure` makes `footSlide()` count how far each planted foot
travels over the ground per plant (centimetres), and `khy::PosePopDetector`
([khy/PosePops.h](../engine/include/khy/PosePops.h)) counts joints that turn
further in one frame than a body can (25 degrees at 60 fps), with what was
playing: the tool for finding arm flips. The starter player logs both with
`KHY_ANIM_STATS=1` (and every pop with `KHY_POSE_POPS=1`);
`KHY_ANIM_WEIGHT=0` turns the weight layers off to compare, and
`KHY_INERTIA`, `KHY_FOOT_LOCK`, `KHY_TURN_ORDER`, `KHY_SETTLE` (0 or 1)
switch them one by one. Clip switches can also be inertialized
([ANIMATION_PLAYER.md](ANIMATION_PLAYER.md#inertialization)). Tests:
`tests/test_animation_weight.cpp`, which walks, stops, turns on the spot
and runs the mannequin with the weight off and on and prints the numbers.

Where a planted foot slides (G731): while measuring, `CharacterIk` also
feeds a `khy::FootLockTrace`
([khy/FootLockTrace.h](../engine/include/khy/FootLockTrace.h),
`footLockTrace()`), which splits the slide by the part of the foot lock it
happened in (taking hold, held, letting go, no hold) and keeps the five
plants that slid furthest: when each came down, how long it stayed, its
slide in each part and its biggest one-frame jump. `KHY_ANIM_STATS=1` logs
it as the `foot lock phases` line (every 10 s and at the end), and
`tools/anim_weight/check_log.py` prints it (`--max-held-slide CM` fails a
held foot that slides more). A foot slide number then points at one part of
the lock: "held" is the lock not holding, "taking hold" and "letting go" the
easing in and out, "no hold" a plant the lock never took. Tests:
`tests/test_foot_lock_trace.cpp`.

#### Round 2 (task 121b): stairs, ledge hands, scene cuts

- **Swinging feet over higher ground** (`FootPlacer::Settings`):
  `swingClearance` (0.06 m) lets a foot in the air clear a higher floor by
  its swing height or 6 cm, whichever is less, instead of adding its whole
  swing on top; `minReach` (0.5 of the leg) keeps a swinging foot at least
  that far from its hip. Walking down stairs, the trailing foot over the
  step behind was pulled up to the hip, the knee folded flat and flipped
  50-100 degrees in one frame.
- **The starter player's body follows the capsule over steps** over a few
  frames (it snaps up or down a stair in one), never more than 30 cm behind.
  A move of more than 0.75 m in one frame counts as a teleport (the scene
  cuts of a tour): the IK starts fresh and the pop meter skips that frame.
- **Ledge hands**: the hang clips are lined up so their wrists sit where
  the grip holds them (1.5 cm over the top, 3 cm out from the face), not
  8 cm in and 6 cm down, which put the elbows in the wall and left the arm
  too short to reach the corner with Mixamo's Hanging Idle. A hand moving
  on in a shimmy keeps its grip and only lifts off the top or out from the
  face as far as the clip takes it (before, it let go for a frame or two on
  every step: the arm flicked and the fingers sank into the corner). A grip
  eases in from where the clip has the hand and starts once the hand is
  about at the top. All under `KHY_ANIM_FIXES` (on).
- Numbers (cloud, with the same Mixamo files as soucouyant, 40 s tour):
  hand in the corner 379 of 503 hang frames (worst 9.9 cm) -> 1 frame;
  pose pops 150 (136 made after the clip) -> 25 (11); foot slide 2.14 ->
  2.11 cm mean. `tools/anim_weight/check_log.py` checks a tour log.

#### Round 3 (task 122b): human limits, the standing foot, real grips

- **Joint speed limits** (`khy::PoseRateLimiter`,
  [khy/MotionLimits.h](../engine/include/khy/MotionLimits.h)): what the
  layers add to the clip (IK, a reaching hand, balancing arms, the chest in
  a hallway) may turn each joint only so fast and speed up or slow down
  only so fast, per body part (arms 400 degrees/s, the chest slower, the
  fingers faster). The clip's own motion goes through untouched. It brakes
  before it arrives, so it never overshoots. `player.superpower(seconds)`
  turns the limits off for a moment (a dash, a hit); hanging and climbing
  ease them off so the grip is exact, and so does a hand at the bottom of
  a pick-up (the straight path would go through the thing).
- **The standing foot stays put.** The Universal Animation Library walk's
  stride covers 0.98 m/s; the controller walks at 1.6, so the standing
  foot was dragged 36 cm a step. Three fixes: the walk plays faster to
  match (`strideRate`, `khy::clipStrideSpeed` measures each clip); the foot
  is held by its ball, so the heel lifts while the ball stays
  (`FootLock::ballPivot`); and a held foot lets go only once the other
  foot is down (`FootLock::weightTransfer`). The drawn body is pushed by
  the standing foot (at most 8 cm off the capsule, easing back), so the
  hips follow the leg that carries them, not the swinging one.
- **Hands stay out of things.** `CharacterIk::handKeepOut(side, box, half)`
  keeps the hand's skin (the wrist and every finger joint, with their
  radii) out of a box, with a small squeeze; `guardHands` checks it again
  after the limits. A pick-up takes a thing by its grip
  (`Equipment::handFor`), upright the way it is carried, with the body
  below the handle as a box; the hand is not closed until it is within
  2.5 cm. A reaching hand and the wall touch stop 3 cm before what a ray
  from the shoulder finds. `Gestures::Settings::handsThroughThings` lets a
  hand through (a ghost, a game rule).
- **No snaps from the foot lock**: a foot letting go follows the clip's
  foot plus the gap the hold left, and the gap eases away on a
  minimum-jerk curve (`FootLock::releaseTime`, never faster than
  `releaseSpeed` past the clip; a long quick step takes longer too).
  Before, it glided toward the spot it was held on while the clip's foot
  ran ahead, and the step that closed the gap snapped. A foot switching
  from ball to ankle hold (a walk becoming a run) also hopped 14 cm.
- **The hand-over to the carry**: the pick-up's grab hands the item to
  `PlayerBody::hold` in the same frame (before, nothing held the hand for
  one frame and it fell to the clip's), and the carry starts from where
  the hand is drawn, easing to its own place.
- **Other bodies**: `khy::RetargetPins` puts a retargeted character's hands
  and feet where the mannequin's are (a Synty body has other proportions,
  so the same joint turns put its hand in the lantern and slid its feet).
- **Meters**: `khy::TwitchMeter` (per joint: how much faster and sharper
  than the clip it moves; limits 2.5 m/s and 60 m/s^2) and
  `khy::StanceSlideMeter` (the standing foot's travel during single
  support). `KHY_ANIM_STATS=1` logs them as `body limits` lines;
  `KHY_POSE_POPS=1` also logs every frame past the twitch limits with what
  the body was doing. `tools/anim_weight/record_122b.sh` records the
  close-up before/after videos.
- Switches (0 or 1): `KHY_BODY_LIMITS`, `KHY_STANCE_PUSH`,
  `KHY_STRIDE_MATCH`, `KHY_SKIN_PINS`. Tests:
  `tests/test_motion_limits.cpp`, the lantern test in
  `tests/test_player_gestures.cpp`.
- Numbers (mannequin, tests): standing foot 36 cm a step (ankle lock at
  1.6 m/s) -> 12 cm (ball lock, weight transfer) -> 0 at the matched
  stride; the hand's skin 126 mm inside the lantern -> 3.5 mm, on the grip
  (0.0 cm) when it takes it; retargeted hand 5.2 cm off -> 0.
- Numbers (cloud, the walking tour, mannequin): the standing foot 36.5 ->
  0.2 cm a single step (first 40 s), 25 -> 0.3 cm at the lantern; pose
  pops made after the clip 14 -> 1 (40 s) and 14 -> 0 (lantern); the
  hand on the lantern's grip, 0 mm inside it. Frames past the twitch
  limits remain on the stairs and in the crouch (calves and feet, the
  foot placer's work), see the hand-off sheet.

Task 122c (round 4, Kees: "One does not walk with bent knees", "it feels
like the character is floating", stairs "walks like a kid", the hang
"clipping through the wall and the shoulders are dislocated"):

- **Stand tall** (`CharacterIk::Settings::tall`, `KHY_STAND_TALL`): after
  the feet are placed, the pelvis rises toward its rest height until a
  leg would pass 97 % of its length (per foot: the ankle's height plus
  sqrt(R^2 - h^2), the inverted pendulum), a soft minimum of the wanted
  height and both caps; both legs are solved again to the same feet.
  Turned down by crouching and under a low ceiling.
- **Feet flush** (`KHY_FEET_FLUSH`): a held foot follows the clip down as
  well as up (`FootLock::followDown`); the floor is the plane under the
  ball (`FootPlacer::Settings::slopePlane`); a step seen ahead counts only
  while the foot rises (`lookAheadUntilDown`); a toe tip over a stair's
  edge backs the foot off the edge (`toeBackOff`); the last 3 cm snap the
  sole onto the ground (`soleSnap`).
- **Stride warp** (`strideScale`, `KHY_STRIDE_WARP`): the run plays no
  slower than 80 % and shortens the steps for the rest.
- **Carry clear** (`BodyAvoid::held`, `KHY_CARRY_CLEAR`): the held item's
  capsule stays out of the body, not only the hand.
- **Hang fit** (`PlayerBody::hangFit`, `KHY_HANG_FIT`): with the Mixamo
  hang clips, the body is pushed out of the wall and toward the grip
  until each shoulder is within 97 % of its arm's reach.
- **Meters**: `khy::GaitMeter` (pelvis against idle, stance knee at
  mid-stance, sole gap) logged as `gait` lines; `carry clear`, `hang fit`
  and `twitch by joint` lines. Test: `tests/test_gait.cpp`.
  `tools/anim_weight/record_122c.sh` records the before/after videos.
- Numbers (cloud harness, 1.6 m/s): pelvis below idle 4.4 / 17.5 / 13.8 cm
  (flat / slope / stairs) -> -1.1 / 2.8 / 1.4; stance knee 126 / 96 / 102
  -> 152 / 147 / 143 degrees; sole gap 65 / 170 / 139 mm -> 1 / 4 / 13.
  walk_demo stairs: knee 117 -> 148 degrees, soles 83 -> 10 mm, twitch
  frames 83 -> 91.

Learned from (round 4): the stride warping idea from Epic's Paragon
locomotion talks (GDC 2016); Kuo 2007 again for the stiff standing leg;
ideas only, no code.

Learned from (round 3): Torsten Kröger and Friedrich Wahl, "Online
Trajectory Generation: Basic Concepts for Instantaneous Reactions to
Unforeseen Events", IEEE Transactions on Robotics 26(1), 2010 (speed and
acceleration limited motion); Arthur Kuo, "The six determinants of gait
and the inverted pendulum analogy", Human Movement Science 26, 2007 (the
body vaults over the standing leg); Tamar Flash and Neville Hogan, "The
coordination of arm movements", Journal of Neuroscience 5(7), 1985 (the
minimum-jerk curve a foot or hand eases along); ideas only, no code.

Learned from: David Bollo, "Inertialization: High-Performance Animation
Transitions in Gears of War" (GDC 2018); Daniel Holden, "Spring-It-On: The
Game Developer's Spring-Roll-Call" (theorangeduck.com, 2021), for the
half-life springs; the foot locking and turn order follow what Unreal's
public animation docs describe (distance matching, orientation warping) as
ideas; no code from any of them.

```cpp
khy::CharacterIk ik(rig, &skinnedModel);                  // once: bones, arms, body shape
// every frame, after the Animator:
khy::Pose pose = animator.pose();
ik.feetOnGround(onGround);                                 // off in the air
if (hanging) {
    ik.hand(khy::CharacterIk::Left, edgeLeft, elbowHintLeft);
    ik.hand(khy::CharacterIk::Right, edgeRight, elbowHintRight);
    ik.foot(khy::CharacterIk::Left, wallPoint, wallNormal); // braced on the wall
}
ik.apply(rig, pose, modelToWorld, groundRay, velocity, dt);
khy::poseToLocals(pose, locals);
```

The walkable showcase (`games/showcase`, `khy_demo`) uses it for walking,
vaulting, climbing, hanging and shimmying: hands on the edge, the balls of
the feet braced on the wall while hanging, feet onto the top at the end of
a climb. Tests: `tests/test_character_ik.cpp`.

## Clips that walk away: `makeClipsInPlace`

Some clips have the travel baked into the root or hips bone (Synty's
animals, many mocap walks). Played on a character the game moves itself,
the model walks ahead of its body and snaps back every loop. `loadModel`
now makes every clip play in place (`ModelLoadOptions::clipsInPlace`, on
by default): the topmost bone whose own translation travels from the first
frame to the last loses that steady drift and keeps its sway and bob. A
turn in place isn't touched. Set `clipsInPlace = false` for a file meant as
root motion (`AnimationSet::extractRootMotion`).

## Long chains: `solveFabrik`

Two-bone IK (`khy::solveTwoBone`, or `solveHumanArm` for people's arms) is exact for arms and most legs. Tails,
necks, tentacles and three-segment insect legs use FABRIK:

```cpp
khy::IkChain tail = khy::findIkChain(model, "Tail1", "Tail4");
khy::solveFabrik(model, pose, tail, targetModelSpace, &pole);
```

`fabrikPoints` does the same on bare joint positions (creatures drawn from
primitives), and `kneePosition` gives the knee of a two-segment limb.

When the chain must bend like a body does (a spine, a tentacle that can't
fold back on itself), `solveCcd` (ENG-G19) keeps every joint within a bend
limit, and a step limit per pass spreads the bend instead of curling the
tip, which plain CCD does:

```cpp
khy::CcdSettings ccd;
ccd.maxBendDegrees.assign(tail.bones.size() - 1, 25.0f); // per joint, root first
ccd.maxStepDegrees = 4.0f;                                // damping
khy::solveCcd(model, pose, tail, targetModelSpace, 1.0f, ccd);
```

Measured on 1000 random targets: FABRIK is faster (0.9 against 61 µs for 10
joints) and reaches more, but leaves 60 to 90% of its solves past those
limits; CCD never does. Damping 4 degrees a pass brings the sharpest bend of
a 10-joint reach from 57 to 38 degrees. `ccdPoints` works on bare points.

## Layering clips: `blendPosesMasked`, `addPose`

```cpp
khy::BoneMask upper = khy::boneMask(model, {"spine_01"});        // spine and everything above
khy::blendPosesMasked(walkPose, wavePose, upper, 1.0f, pose);    // walk + wave
khy::addPose(pose, flinchPose, flinchFirstFrame, {}, 0.7f, pose); // additive flinch on top
```

## Active ragdoll: hit reactions and balance

A ragdoll whose joints have motors, driven toward the animation: at full
strength it looks exactly like the clip; a hit weakens the muscles around the
body that was hit (and, less, the joints next to them), knocks the balance,
and both recover over time. Too far off balance (the torso leaning more than
`fallTilt` from where the clip has it, or the pelvis sinking by `fallDrop`)
and it goes limp, lies there for `getUpDelay`, then blends back to the clip.

```
Animated --hit()--> Active --steady for calmSeconds--> GettingUp --> Animated
                      \--off balance--> Fallen --getUpDelay--/
```

```cpp
khy::ActiveRagdoll active(desc);                            // desc from buildHumanoidRagdoll / buildQuadrupedRagdoll
// when something hits the character:
if (!active.physical()) handle = ragdolls->createRagdoll(desc, velocity);
active.hit(body, push);
ragdolls->pushRagdollBody(handle, body, push);
// every frame:
active.setTargets(binding, animatedBoneWorld);              // where the clip has the bones
std::vector<glm::mat4> bodies;
ragdolls->ragdollBodyTransforms(handle, bodies);
active.update(dt, bodies);
if (active.physical()) ragdolls->driveRagdoll(handle, active.drive());
else if (handle) { ragdolls->destroyRagdoll(handle); handle = 0; }
// skin from poseFromRagdoll(...) while physical(); in GettingUp blend with
// blendPoses(ragdollPose, animatedPose, active.getUpBlend()).
```

`IRagdollPhysics::driveRagdoll` is implemented by the Jolt module
(`RigidBodyModule`): swing-twist and hinge motors in position mode, torque
limited by strength (`torquePerKg` × the heavier body's mass at full
strength), plus an optional pull on a few bodies straight to their targets
(`assistBodies` and `assist`: the pelvis, and the chest too on four legs,
with gravity fed forward so it doesn't sag) that is what keeps a hit
character on its feet and goes away when balance is lost. It is applied
before every physics step, so it holds the same at 20 fps as at 144. FEMFX ragdolls have no motors: there
`driveRagdoll` returns false and characters simply go limp.

## Compression: `AnimationSet::compress`

A baked clip is a 4x4 matrix per bone per frame: 64 bytes x 60 bones x 30 frames
a second is 115 KB for every second of animation, and most of it says nothing a
curve doesn't. `khy/AnimCompress.h` (ENG-F63) packs a clip:

1. It splits the clip into translation, rotation and scale tracks per bone.
2. It keeps only the frames a track needs. A key is dropped when the curve
   through its neighbours stays within a tolerance of it (Ramer-Douglas-Peucker
   over time; rotations are measured as the angle between them, translations
   in metres). A track that never moves is one key; a constant-speed turn is two.
3. It stores the keys as 16-bit numbers: translations and scales over the
   track's own range, rotations as the three smaller components of the unit
   quaternion ("smallest three").

```cpp
khy::AnimationSet set(model);
khy::AnimCompressionStats stats;
set.compress({}, &stats);            // defaults: 0.5 mm, 0.05 degrees, 16-bit
// set.sample(...) plays as before, from the packed clips; the frames are freed
printf("%.1fx smaller, worst error %.2f mm\n", stats.ratio(), stats.maxPositionError * 1000);
```

On the shipped Universal Animation Library (43 clips) that is 8.6 MB as
matrices to 0.51 MB: **17x smaller**, worst error 0.5 mm and 0.051 degrees.
`sample` returns what it did before within the tolerance (it blends the two
frames around the time exactly as before). Root motion and lift removal still
work after packing: `extractRootMotion` and `removeLift` unpack the clips they
edit (and `compress` packs them again).

For cooked art, `PackedClip` is a file: `packAnimation(clip, options, packed)`,
`packed.serialize()` and `PackedClip::deserialize(bytes, packed, &error)`. The
reader trusts nothing (header, version, counts, key order and ranges are checked;
cut-short and corrupted files are refused, never crash). `quantize = false` keeps
32-bit floats (about twice the size). Clips are limited to 65,535 frames.

Not done: playing from the packed form without the `AnimationSet`'s pose copy in
`ModelModule` (which still lerps matrices from `ModelData::animations`), and
per-bone tolerances that scale with the length of the chain below the bone.

## On any model: `ModelModule::setPoseModifier`

A skinned model playing a clip can have a procedural layer on top: the
modifier gets the clip's pose as model-space bone matrices each frame and
changes them, and that is what is skinned and what `boneWorld()` returns.
`poseFromModel` turns the matrices into the per-bone pose the layers here
take (and `poseToModel` back):

```cpp
models.setPoseModifier(instance, [&](std::vector<glm::mat4>& bones, float dt) {
    khy::Pose pose = khy::poseFromModel(model, bones);
    look.apply(model, pose, &targetInModelSpace, dt);
    bones = khy::poseToModel(model, pose);
});
```

It is skipped while a ragdoll (`setBoneWorldOverride`) drives the skeleton.

## Driven by the AI

`khy::ai::Agent` ([AI.md](AI.md)) already says what each animal wants, so a
rig reads it rather than keeping its own state:

| Agent field | Drives |
| --- | --- |
| `position`, `yaw`, `velocity` | `ProceduralGait::update(body, velocity, turnRate, ground, dt)`: the body frame from position and yaw, the gait (walk, trot, gallop) from the speed |
| `anim` | the layer on top: `eat`/`drink`/`sniff` lower the head (`LookAt` at the ground in front), `rest` lowers the body (`GaitSettings`), `attack` is a lunge, `alert` holds still and looks |
| `hasLookAt`, `lookAt` | `LookAt::apply` (neck and head), `nullptr` when `hasLookAt` is false |
| `enabled = false` | ragdolled: hand the body to `ActiveRagdoll` and give it back on `Animated` |

Turn rate is the change in `yaw` over the frame. A hit on an animal is
`ActiveRagdoll::hit`; while it is `physical()` set `enabled = false` so the
AI doesn't steer a body it doesn't control.

## Play-to-make

Following [PLAY_TO_MAKE.md](PLAY_TO_MAKE.md), the same blocks are open at the
node and Lua levels, and the Simple level gets them through its recipes:

| Node ("People") | Lua | What happens |
| --- | --- | --- |
| "Shove" | `play.stagger(thing [, push])` | They stagger and try to keep their feet (joint motors toward the pose they had); a big shove (about 4 m/s and up) still knocks them over, and they get up again by themselves where they landed. `FellOver` / `StoodUp` fire as usual. The bat still knocks them flat, even mid-stagger. |
| "Look at" | `play.lookAt(thing [, at])` | They keep turning head and upper spine toward `at`: a thing (followed as it moves), a place (`Vec`, Lua), or you (the camera) when left out. Works on top of whatever clip they play. |
| "Look away" | `play.lookAway(thing)` | Back to looking ahead, smoothly. |

A world without joint motors (a FEMFX-only build) makes Shove an ordinary
knock-over, and Look at returns false; neither is an error, so a graph made
in one build runs in any.

## Trying it

`demos/procedural_demo` (no Synty assets needed): a spider, a beetle, a dog
and a person, built from generated skeletons with no clips at all, walk over
hills and a flight of steps. Click the ground and everyone comes to the
flag; click the dog or the person to hit them (Shift for a hard hit that
knocks them down; they get up again); click a bug and it runs off. 1 / 2 / 3
make the dog walk, trot or gallop, 0 lets it pick by speed. See its
[README](../demos/procedural_demo/README.md) for the `KHY_PROC_*` switches.

![The procedural demo](images/procedural_demo.png)

In the sandbox, `play.stagger` and `play.lookAt` work on placed people
(from a node graph or a Lua script).

### The stairs proof: a scripted run, a video and a frame-by-frame report

```
tools/anim_weight/stairs_proof.sh build/bin out/stairs [OLD_build/bin or an old walk_demo]
```

walk_demo's tour from `START=stairsproof` walks up and down the stone stairs, runs up and down, stops,
turns about at the top and the bottom, then turns quickly on the flight while it changes between a walk
and a run. Every frame is filmed (`stairs-proof-new.mp4`) and checked (`tools/anim_weight/stairs_proof.py`):
hips sunk over every standing leg (a squat or a kneel), a standing foot in a tread, the pelvis jumping in a
frame, and everything the motion verifier (`KHY_VERIFY_MOTION=1`) finds: joints past a person's range,
balance lost, crossed legs, twitches. `report.md` lists them per part of the run and frame by frame,
`timeline.csv` has every frame, and the video has each frame's part and problems written on it. Give an
old build too and both run the same script, side by side in `stairs-proof-old-vs-new.mp4`.

The jump proof is the same tool from `START=jumpproof`:

```
KHY_PROOF_START=jumpproof KHY_PROOF_FRAMES=1400 tools/anim_weight/stairs_proof.sh build/bin out/jumps [OLD]
```

At the foot of the stairs: a tap jump and a held (squat) jump standing, a tap jump walking, a sprint's held long jump
onto the stairs, a jump down off them and a tap jump at a run. `report.md` adds a table of landings: the lowest the hips
come in the 0.5 s after touch-down, as a share of standing (absorbed between 0.65 and 0.92, over that stiff, under it a
collapse; gmb.io/jump: the landing absorbs with the knees and hips and looks like the start position).

### The launch proof: walking over the pieces of a wall

```
tools/anim_weight/launch_proof.sh build/bin out/launch
```

Kreative Destruction's `tests/splinter_launch.lua`: he swings the sledgehammer at the hut's front wall, then walks along
it over what fell, back, and across. `report.md` has per walk the highest he rose over where he started and his fastest
climb, and the engine's `KHY_CHARACTER_TRACE=1` lines with the fastest climbs: what he stood on (a loose or a fixed body),
its speed under his feet, every contact's normal, distance and speed, and his velocity before and after.

## Tests

`tests/test_procedural_anim.cpp`: gait tables (diagonal pairs trot together,
duty factors), Froude gait changes, feet staying planted while in stance,
steps landing on raised ground, body pitch on a slope, look-at limits and
give-up, FABRIK reach and bone lengths, masked and additive blending, the
active ragdoll state machine, and the Jolt motor drive holding a limb on
target, a ball joint reaching its target, and a motor-driven character
staying up where a limp one falls (`tests/test_jolt_ragdoll.cpp`). The play
blocks are covered in `tests/test_node_graph.cpp`
(`ShoveAndLookAtWorkWithAnyWorld`).

#### Task 122i: stairs tread by tread (`khy::StairGait`)

Kees: "the legs will go each on one step ... it shouldn't stop parallel ...
some kind of point indicating the tip of the foot". On stairs the walk clip's
steps are replaced by a planned gait (`engine/include/khy/StairGait.h`, after
Johansen 2009 ch. 5; runevision's LocomotionSystem learnt from, MPL-2.0,
nothing copied): the ground along the walk is cut into treads, the back foot
swings to the tread 1 past the other at a walk, 2 at a run, the same tread
under 0.35 m/s; reach and knee-fold checks take a nearer tread; a toe probe
(heel, middle, toe tip) keeps every sole out of the risers; the back foot rolls
onto its ball with the toes flat. `CharacterIk::stairLegs` puts the legs to
those feet and stands the hips up over them; `PlayerBody` draws the body over
the floor of the foot that carries it (up: after the foot lands; down: lowered
through the swing), not at the physics capsule, which steps up early. Lessons:
`animation/stairs-tread-by-tread-gait`, `animation/stairs-body-rises-after-the-foot`.

Bug 218-34: only a flight starts the stair gait, at least `minRisers` (2)
risers in a row with treads no deeper than `maxTread` (1 m) between them. A
single kerb, doorstep or ledge is walked over by the plain foot placement, and
the hips go down no faster than `FootPlacer::Settings::pelvisDropSpeed`
(0.6 m/s). Before this fix one 5 cm kerb started the stair gait: the hips
crouched and the legs lunged at steps that weren't there.
Proof: `tests/test_kerb_gait.cpp`. Lesson: `animation/a-kerb-is-not-a-flight-of-stairs`.
