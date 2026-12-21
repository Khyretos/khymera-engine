# MOVEMENT.md — how characters move, and why

`khy::Locomotion` (`engine/include/khy/Locomotion.h`) is the movement layer
between input actions and `RigidWorld`'s character controller. Its rules
come from PointDown's controller, "mechanics museum" and parkour videos
(<https://www.youtube.com/@PointDown>). They're Godot videos, but the
principles are engine-independent. This file keeps the notes and says
where each principle lives in the code.

Tested in `tests/test_locomotion.cpp` (12 tests, including the whole
khy_demo parkour lane at 60 and at 15 fps). You can play it in `khy_demo`:
walk to the lane at x = 20, or run `KHY_DEMO_AUTOPILOT=1 ./games/khy_demo` to watch
it run the lane by itself. The Synty scenes (SCENES.md) are real-art trails:
`SceneTrails.*` runs them headless when the packs are present.

## The frame

PointDown's controller core (*Advanced controller core*, E3BxMgmP4m0) splits
a character into **input → model → presentation**:

1. **Input**: `InputModule` / `InputMap` gather actions (`move`, `sprint`,
   `walk`, `crouch`, `jump`). The game never reads keys.
2. **Area awareness** runs next, before any state logic, and is the only
   code that asks the world questions (`Locomotion::probe`).
3. **Translation, per state**: the current state turns actions into a move.
   `jump` on the ground becomes a *vault* if a thin, hip-high obstacle is
   ahead, a *climb* if there's a top with room, and a *jump* otherwise
   (*Designing AAA parkour system*, veOpS2S8Lco: "input actions are not
   move names").
4. **Update**: the state moves the capsule.
5. **Presentation**: the Animator picks poses from the state. Animations are
   *pose providers*: they never decide where the capsule goes
   (*Root motion once and for all*, _PHRm2EqfX0).

## Area awareness: dynamic, no markup

PointDown compares static awareness (trigger volumes placed by a designer)
with dynamic awareness (ray casts that read the level). Dynamic costs more
code but lets a level designer drop in any mesh (*Designing AAA parkour
system*; *Ledge actions*, IMSFMmekFxg). We use dynamic awareness because
the Synty levels have hundreds of props nobody will mark up. `probe()`
costs about 15–30 ray casts and 2–4 capsule tests, and runs only on the
frame "go up" is pressed, or every frame while in the air.

- **Face**: rays forward at knee, hip and chest height, from the middle and
  both shoulders (a centre ray slips through the seam between two fence
  panels). Anything lower is a stair the controller steps up by itself.
- **Top**: one ray down, just past the face, from above the highest top this
  sensor can reach, and a second one further in when the rim is bevelled
  (rocks). A ray that starts inside geometry means the obstacle is too tall.
- **Depth**: rays down across the top until it drops away. Thin is a fence
  (vault); a platform is a climb.
- **Room**: capsule tests for a tucked body over the top, and for a standing
  body at the landing or on the top.
- **Sensors per state** (PointDown's "ray slice" resources): walking looks
  0.7 m ahead and reaches 1.9 m, sprinting looks 1.6 m ahead and reaches
  2.2 m, and the air sensor reaches 2.1 m. A 2.1 m ledge is only climbable
  from a sprint.

## Floor: three tiers, not two

From *Designing AAA parkour system*: on the floor; up to 25 cm above the
floor, which still counts as walking (snap down, no fall animation on a
kerb or a stair edge going down); and in the air. That removes the
fall/land stutter on small drops. Coyote time (0.12 s) and a jump buffer
(0.15 s, PointDown's "queued input") come from the same idea: don't make
the player hit a one-frame window.

## Drawing it: between physics steps

The capsule moves at the physics rate (60 Hz). Drawn at its raw position
on a faster screen it stands still one frame and jumps the next, and a
camera that follows it smoothly (the spring arm's lag) shows that as a
shaking body, worst while the camera turns. Games draw the character, and
point the camera, at `RigidWorld::characterDrawPosition(id,
app.fixedAlpha())`: the feet between the last two physics steps. Gameplay
(Locomotion, hits, the network) keeps using `characterPosition`. The
showcase, the starter game, the cookbook, Climb Race, the party game,
tennis, the duel, the goblin horde and the pet do this.

## Turning (*Smoother turn movement*, MM1, ysKxT3q4tA8)

- **Speed and direction are separate.** Input rotates the direction at a
  limited rate (600°/s running, 320°/s sprinting) instead of replacing the
  velocity. The head doesn't jump 40 cm in one frame when you mash A/D.
- **Sharp turns slow you down** to 60% while the turn lasts ("creatures
  that value their lives drop speed in turns").
- **A 180° reversal keeps its side.** Near 180° the sign of the angle
  flips on float noise, and the turn would change sides every frame; the
  last turn direction wins inside ±12° of 180°.
- **The animation follows the measured speed**: the blend space gets how
  far the feet actually moved, not the requested speed. Legs slow down in
  turns and stop against walls. It is measured over the time physics simulated
  since the last frame (physics steps at 60 Hz, frames don't), so a frame
  between two physics steps doesn't read as standing still (BUG-054).

## Jumping and the air (*Jump & Fall control*, MM2, vPFAh2T8Ipg)

- **Air control is a small acceleration** (5 m/s²), added to the flight and
  capped at the take-off speed (at least 1.6 m/s for standing jumps). It
  corrects a jump; it doesn't fly the character.
- **Facing is stored separately from velocity.** When a wall deflects the
  flight, the body still faces where you meant to go.
- **Take-off is a glue window.** The last grounded frame may re-aim the run
  at the input, so a jump straight after a turn goes where you asked.
- **A jump always happens.** The press is kept until a physics step takes
  it (`RigidWorld::CharacterInput::jump`): on a screen faster than the
  60 Hz physics most frames have no step, and the next frame's input used
  to wipe the jump while the jump animation still played. A coyote jump
  (or one from the kerb tier) jumps even when the capsule isn't touching
  the ground that step (`jumpInAir`): Locomotion has already decided.
- **No bunny hopping.** Jumping again within 0.3 s of landing a jump goes
  up at 82% of the last one's speed (67% of the height), down to 60% of a
  full jump (`repeatJumpWindow`, `repeatJumpFactor`, `repeatJumpMin`); a
  moment on the ground gives a full jump again. Mashing the button can't
  keep the character floating, and the jump animation plays only when a
  jump really starts (`Locomotion::jumped()`). Tests:
  `Locomotion.JumpSurvivesFramesWithoutAPhysicsStep`, `CoyoteJumpGoesUp`,
  `RepeatJumpsGoLessHigh`.
- **Ledge grab in the air**: rising slowly or falling, steering into a wall
  whose top is within reach turns into a climb when "go up" is held, or
  when the top is less than 1.5 m above the feet. Otherwise it hangs.

## Ledge hang and shimmy (*Ledge actions*, IMSFMmekFxg)

- **Grab**: in the air, steering into a wall whose top is 1.5-2.35 m
  above the feet (and "go up" not held) hangs from it. That includes edges
  the probe can't stand on, like a thin wall's top. The capsule is pulled
  in over 0.15 s to 2.05 m below the top, square to the wall.
- **Shimmy**: the sideways part of the input moves along the edge at
  1.1 m/s. Every step re-finds the wall (at chest height) and the top
  (just in from the face). Where either is gone, the top steps by more
  than 15 cm, or the capsule wouldn't fit, the character stops: it never
  shimmies off the end or through a side wall. The wall normal is
  re-read each step, so gently curved walls work.
- **Corners**: where the edge ends, an outside corner (the wall turns
  away) or an inside corner (a wall ahead) with a top at the same height
  is followed: the character moves around it over 0.3 s and hangs from
  the new face. The held input keeps going the same way along the ledge,
  even though it no longer points along the new wall. A top that steps
  up or down is a real end.
- **Jump back**: "go up" while pushing away from the wall jumps off it
  (3.5 m/s out, 80% of a jump up), facing away, with no re-grab for 0.4 s.
- **Climb up**: "go up" runs the normal checked climb from the hang (so
  a thin wall with no room on top can be hung from but not climbed).
- **Let go**: crouch. A small push off the wall, no coyote jump, and no
  re-grab for 0.4 s.
- Animation: no hang clip in the UAL sets, so khy_demo uses the fall
  pose slowed down with hand IK on the edge; a pack with `Hang_Idle` is
  picked up by name. `KHY_DEMO_HANG=1 ./games/khy_demo` runs a jump, hang,
  shimmy around the wall's end and a jump back at the lane's 3 m wall by itself.
- Tests: `Locomotion.JumpAtAHighWallHangsFromTheTop`,
  `ShimmyAlongTheEdgeStopsWhereItEnds`, `ClimbUpFromAHang`,
  `CrouchLetsGoAndDoesNotRegrab`, `HangsFromAThinWallItCannotStandOn`,
  `ShimmyAlongTheEdgeAndAroundTheCorner`, `ShimmyStopsWhereTheTopStepsUp`,
  `ShimmyIntoAnInsideCorner`, `JumpBackOffAHang`.

## Ledge leaps (*Ledge actions*, IMSFMmekFxg)

- **Sideways**: hanging, "go up" with the stick pushed along the wall
  leaps to the next edge that way. The search walks along the wall past
  the end of the current edge (the part shimmying covers is skipped) and
  takes the nearest edge within 2.2 m that is up to 1.3 m higher or 1 m
  lower. It lands a body width in from that edge's end, so the hands
  aren't on a corner.
- **Up**: with the stick into the wall (or no stick), "go up" climbs if
  there is room on top. If there isn't (a thin wall, a sill), it leaps up
  to an edge above on the same wall, up to 1.3 m higher.
- The target is found and checked before the leap, including room for
  the body there and at the middle of the arc. The body moves
  kinematically for 0.45 s: evenly along the ground, on a parabola in
  height that peaks about 0.3 m above the higher end (PointDown's
  ledge-leap parabola). It hangs on arrival. Hand IK reaches for the new
  edge in the last 40%.
- No target (nothing in reach, no room) means no leap. A sideways "go up"
  then climbs if it can, as before.
- Tests: `Locomotion.LeapsSidewaysAcrossAGapToAHigherEdge`,
  `LeapsUpToAnEdgeAbove`.

## Wall climb (run up a wall)

- **Start**: on the ground, running into a wall at 2.5 m/s or more,
  "go up" with the wall at most 1.2 m past the capsule, square to it
  (within about 45 degrees), and its top too high to climb straight
  (above the sprint sensor's 2.2 m) but no higher than 4.3 m above the
  feet. There must be a hangable edge at the top and room for the body
  all the way up.
- **The move**: a Leap (`wallClimbing()` is true) that goes to the wall's
  foot in the first third and rises the whole way, slowing as it goes
  (the run-up's momentum running out), 0.6 s to the hang position. It
  hangs on arrival, and "go up" climbs on from there.
- Animation in khy_demo: the start of UAL2's `ClimbUp_2m` (the spring
  and the reach), with foot IK planting two steps on the wall, left then
  right, each held where it first touched while the body rises past it.
- Standing still, "go up" at the same wall is a plain jump.
- Tests: `Locomotion.RunningAtATallWallRunsUpItAndHangs`,
  `StandingAtATallWallIsNoWallClimb`.

## Auto vault (walking into a low obstacle)

- `Settings::autoVaultHeight` (0 = off, the default). Walking into an obstacle
  no higher than this above the feet, and held up by it for `autoVaultDelay`
  (0.15 s, so brushing past does nothing), starts the same vault or climb as
  "go up" would. Anything taller still needs the press. It works crouched too:
  a game may crouch the player by itself under a low ceiling (a lintel over a
  blast hole), and the vault still checks for room over the top.
- Why: in Chaos Buddies (2026-11-26, the b62 `PROOF=c4throw WALK=1` film) the
  knee-high wall left under a blast hole stopped a walking player for good: it
  is taller than a step (`stepHeight` 0.4 m) and nothing pressed "go up".
  Chaos Buddies sets 1.0 m. Many third-person games mantle low obstacles on
  contact; this is written here from that idea, no code taken.
- Tests: `Locomotion.KneeHighWallStopsAWalkWithoutAutoVault`,
  `AutoVaultTakesAKneeHighWall`, `AutoVaultLeavesATallerWallToThePress`,
  `LocomotionAls.AutoVaultTakesAKneeHighWall`.

## Hang vault (over a thin wall from a hang)

- Hanging from a wall too thin to stand on (the probe finds no room on
  top), "go up" looks across the top for where it drops away (at most
  1.1 m), for a floor on the far side (at most 4 m below the top), and
  for room for the tucked body over the top and the standing body at the
  landing. Then it vaults over: a Vault (`hangVaulting()` is true).
- **Path**: pull up at the wall until the feet are level with the top
  (the first 45% of 1 s), then across with the feet never below the top
  until past its far side, then down to the floor, falling faster as it
  goes. It ends on the ground with a little of the run (40% of run speed).
- An edge above to leap up to comes first (the trick course's beam over
  its thin wall); the hang vault is for a thin wall with nothing above.
- Animation in khy_demo: `ClimbUp_2m`'s pull-up, then the second half of
  `SafetyVault`; hand IK keeps the hands on the top until the body is over.
- Test: `Locomotion.VaultsOverAThinWallFromAHang`.

## Wall run

- **Start**: in the air, going at least 4 m/s, still holding the run,
  with a vertical wall at the hips and head within 0.45 m of the
  capsule's side, and running along it rather than into it (the wall is
  within 60 degrees of parallel). At least 0.35 m off the ground, so a
  wall beside a kerb doesn't count.
- **On the wall**: the body moves kinematically along the wall at the
  entry speed, with the wall's normal re-read each step (gently curved
  walls work). Height follows a lighter gravity (7 m/s² instead of 9.8),
  starting with 70% of the take-off's vertical speed, so a run arcs up
  about a metre and comes down. It lasts at most 1.1 s.
- **Ends**: "go up" is a wall jump (4.5 m/s off the wall, 85% of a jump
  up, 80% of the run kept). Letting go of the stick or crouching drops
  off. Where the wall ends, the runner flies on with the momentum.
  Something in the way stops the run. Landing on the floor keeps the run
  going on the ground. The same wall can't catch you again for 0.35 s,
  but another wall can, so wall-to-wall chains work.
- Animation: UAL2's `WallRun_L_Loop` / `WallRun_R_Loop` by wall side
  (`Locomotion::wallRunSide()`). The camera's shoulder moves to the open
  side during the run, because over the wall shoulder the spring arm
  would pull in behind the head.
- Tests: `Locomotion.JumpingAlongAWallRunsOnIt`,
  `WallJumpKicksOffTheWall`, `SlowJumpNextToAWallIsNoWallRun`.
- khy_demo: the trick course at x = 26 has a 12 m wall to run along, a
  row of thin pillars with 1 m gaps and rising tops for leaps, and a thin
  wall under a beam for the leap up. `KHY_DEMO_TRICKS=1 ./games/khy_demo` plays
  through all of them.

## Slide (crouch while sprinting)

On the ground at `slideMinSpeed` (5 m/s, near the sprint), pressing crouch
starts a slide: a push of `slideBoost` at the start, then the speed drops by
`slideFriction` (4 m/s^2) every second. It ends when the crouch is let go,
below `slideEndSpeed`, after `slideMaxTime`, when it runs into something (the
measured speed falls away) or when the ground drops away (a kerb's few
centimetres keep it going). Steering bends the line at `slideTurnRate`
(50 degrees a second), not more. The capsule goes down to `slideHeight`
(0.9 m) for the slide, so it fits under a low bar, and back to its height
after it where there is room. "Go up" during a slide jumps with the slide's
speed (a slide jump). `slideMinSpeed = 0` turns the slide off.

It is a Ground state (`sliding()`), so games that switch on `State` need no
new case. The animation hooks are `sliding()`, `slideStarted()` (one frame),
`slideJumped()` (one frame, with `jumped()`) and `slideTime()` /
`slideProgress()`. Chaos Buddies poses it on the crouch idle with a few bone
aims (the lead leg out, the other folded under) and reads it for its slide
slaps. Tests: `LocomotionSlide.*` in `tests/test_locomotion.cpp`.

## Vault and climb (*Parkour ep3*, rhzwhJPb-jQ; *Ledge actions*)

- The capsule becomes **kinematic** for the move (`RigidWorld::
  setCharacterKinematic`). It follows a path that was checked for room
  before the move started, so there's no fight with the solver halfway
  over.
- **Correction window** (first 0.2 s): the body turns square to the
  obstacle, whatever angle you came in at.
- **Vault path**: PointDown's ledge-leap parabola (`leapParabola`). It is
  solved through the start and the landing, with a peak that clears both
  edges of the top. Horizontal speed stays constant, so a speed vault
  keeps its momentum (90% of the entry speed).
- **Climb path**: up the wall to the edge (hands on top), then over it onto
  the top.
- At the end the momentum goes back to the controller, and the character
  is on the floor that the probe found (no "stand on thin air" snap).
- **ALS mantling** (`Settings::traversal = TraversalStyle::Als`, the
  starter game's choice): the climb follows the mantle clip's own curve
  instead of the fixed path: low, high or a falling catch, and it follows
  a ledge that moves. [LOCOMOTION_ALS.md](LOCOMOTION_ALS.md) has the
  details; the fixed path stays as `TraversalStyle::Classic` (the default).

## Low gaps: duck, crouch, crawl (`khy/LowGap.h`, G120)

Kees's design: forward rays from the front of the head, the middle of the
torso, the hips and the knees (`LowGapSettings::rayAt`, shares of the body's
height), a few a frame. Only the head ray hits: duck (the back and neck
arched forward, `duckHead`). The torso ray hits too: crouch. The hips or
knees hit: crawl. `probeLowGap(world, feet, ahead, settings, accept)` also
casts up rays over the feet, just ahead and under the front edge of what a
forward ray met, so `room` is the free height of the way in;
`choosePosture` turns it into Stand, Duck, Crouch or Crawl with `standRoom`
(1.85 m), `duckRoom` (1.3) and `crouchRoom` (0.95). Pass the level only to
`accept`: a sparring partner leaning over you is not a roof.

**A rubble heap is not a roof** (G115, Chaos Buddies): an up ray that starts
inside a piece of rubble (the body standing in a heap a charge left) does not
count as a roof, and the room is measured over the floor under the roof (the
heap's top), not over the ground. So the body crouches over a C4 hole's heap
instead of crawling into it. It is only a bug when the gap is big enough for
a posture and the character still cannot pass.

**Flat on the belly** (G120 part 2, `LowGapPosture::Prone`): under
`proneRoom` (0.8 m, where the hands-and-knees capsule no longer fits) the
body lies flat with a `proneCapsule` (0.45 m) capsule of `proneRadius`
(0.2 m), made with `RigidWorld::setCharacterShape` (a capsule is never
lower than twice its radius, so the standing 0.3 m one could not go that
low). Under `proneCapsule` + margin nothing gets through
(`lowGapPasses`). The starter player's crawl (`PlayerCrawl.h`,
`Crawl::setFlat`) goes down onto the belly over about 1.4 s: the hips on
the floor, up on the elbows, a forearm and the opposite knee moving
together at 0.3 m/s, and the camera comes down to 0.4 m. CB's lie-down
(double press) lies flat too under such a gap. `KHY_OPTION_PRONE=off`:
the crawl is the lowest (before). Tuning keys (G876's player tuning):
`lowGap.proneRoom`, `lowGap.proneCapsule`, `lowGap.proneRadius`, and
`proneSpeed`, `pronePivot`, `proneCameraEase`. Tests: `LowGap.AGapTooLowToCrawl...`,
`LowGap.LyingFlatTheCapsule...`, `PlayerCrawl.FlatOnTheBelly...`.

## Free climbing (`khy::ClimbWall`, `khy::Climber`; `games/climb_race`)

Ledge hang is for edges you run into; free climbing is a whole rock face
where you choose every hold.

- **The wall** (`ClimbWall::generate(seed)`) is a height field over x, y:
  bands of lean (an easy start, a forced overhang in the middle, a slab at
  the top), fbm relief and buttresses. Ledges are boxes sticking out of the
  rock. Holds (jug, crimp, sloper, edge) are placed along a drawn line that
  is always climbable, then filled in around it. Same seed, same mountain.
- **Reach** is `ClimbWall::reachDistance`: sideways and up count fully,
  in and out of the rock a quarter. Routes, the climber and the bot all use it.
- **The climber** (`khy::Climber`) is pure logic, with no physics. The
  capsule is kinematic at `feet()` while climbing and goes back to
  `khy::Locomotion` on a fall or at the top. The triggers move the hands
  (1.55 m reach), the bumpers step the feet onto footholds, and jump held
  then let go lunges the body up to 1.35 m (grab in time or fall). The
  body hangs under the hands and stays out of the rock. Stamina is the
  one resource: it comes back only with both feet on, and the arms alone
  cost double.
- **The body** is IK only: the hang clip slowed down, with two-bone IK
  putting each hand and foot exactly where `Climber` says.
- Tests: `tests/test_climb_wall.cpp` covers 25 seeds climbable, reaches,
  lunges, feet, loose holds, stamina, no clipping and the bot to the top.

## Animations

The Universal Animation Library "Standard" set in `assets/animations/` has
**no vault or climb clips** (its 43 clips are locomotion, jump, crouch,
combat, sitting, swimming and interaction). **Volume 2** (`UAL2.fbx`, CC0,
same skeleton, git-ignored like the first) has them: put it next to
`UAL1_Standard.fbx` and khy_demo plays

- `SafetyVault` for vaults (one hand on the top, legs swung to the side),
- `ClimbUp_1m` for climbs up walls under 1.6 m, `ClimbUp_2m` above that.

Those clips are made in place: the pelvis rises up to 0.8 m and comes back
down at the end. Locomotion already moves the capsule up and over, so
`AnimationSet::removeLift` takes the vertical travel out of them (the
forward and sideways body motion stays). And they aren't played by the
clock: `Animator::setProgress` poses them at Locomotion's progress through
the move, so a vault that takes 0.4 s or 0.8 s (it depends on the entry
speed) still puts the hand down on the edge. Other players see the same
clips: the network state carries the obstacle height during the move.

Without volume 2 the stand-ins are used: the tucked jump pose for the
vault, the take-off reach and a crouch step for the climb. There is no
hang or shimmy clip in either volume (the hang uses the slowed fall pose).
khy_demo makes the shimmy with IK: hand over hand along the edge, each
hand planted while the body moves past it (60% of a 0.36 m stride), then
lifted a few centimetres and moved on, the leading hand first; the feet
step along the wall below in between.

After the Animator, two small modifiers run in a fixed order
(`engine/include/khy/AnimRig.h`, PointDown's *SkeletonModifier3D* idea):

- **Feet on the ground.** Each foot keeps its animated lift above the
  ground under it, the hips drop when one foot has to go lower than the
  capsule's floor (stairs, slopes, rock), and analytic two-bone IK bends
  the legs. Each foot also tilts to lie along the ground under it (the
  ray's normal, at most 30 degrees), keeping the animated foot angle on
  top of that. Smoothed over frames, and off in the air.
- **Hands on the edge.** During the first part of a vault or climb, the
  hands go to the top edge the probe found, shoulder-width apart, with
  the elbows bending out and back. It stands in for the hand plant the
  stand-in clips don't have.

**Any Synty character can wear the UAL clips.** Bones pair up by name
(UAL and Synty both follow the Unreal mannequin, give or take case and
Synty's `indexFinger`/`finger`), and each paired bone copies the source's
rotation change from its rest pose, turned by the difference in facing
(UAL faces -Z, Synty +Z); the pelvis travel scales with leg length. The
match logs which bones stayed at rest (Synty's eyes, eyebrows and toes).
*Importing animated 3D characters* (a0_JVEY7sbY) puts it as a contract: a
clip only means something for the skeleton it was made for, so a
mismatch should be visible, not silent. Try it in khy_demo's Character
panel, or `KHY_CHARACTER=SK_Character_Father_01 ./games/khy_demo`.

**2D blend spaces** (ENG-G19) blend clips placed over two parameters,
usually the velocity in the character's own frame (x right, y forward,
m/s): `Animator::addBlendState2D` with a `BlendSpace2D`, then
`setParameter2` every frame. Every clip gets a weight by gradient band
interpolation (Johansen 2009, the method behind Unity's freeform blend
trees) instead of a triangulated grid (Unreal), so any layout works and
the weights change smoothly; in the default polar mode direction is an
angle and speed a length, so a full-speed diagonal blends forward and
right only, never idle. All weighted clips run at one shared phase, so
feet don't slide. goblin_horde's heroes strafe with one: walking round a
circle the weights change by at most 0.006 per half degree, where the
old left/right/back thresholds jumped from one clip to the next; it
costs 3.6 µs an update for a 65-bone hero against 2.3 µs for a 1D space.

**Root motion** is available as data: `AnimationSet::extractRootMotion`
moves a bone's horizontal travel out of the clips into a track, the clip
plays in place, and `Animator::rootMotion()` reports the travel each
update for the game to apply. Locomotion clips don't use it (the
controller moves the capsule, and the blend space follows the measured
speed); it's for authored moves such as a real vault clip.

**Animation events** (ENG-F28, Unity's animation events, Unreal's
notifies): a name at a point in a clip, reported on the update that
passes it, for footstep sounds, the frame a sword hits or a ball leaves
the hand. `Animator::addEvent(state, fraction, name)` places one at a
0..1 fraction of a state's cycle, so it also works on blend spaces (a
step at 0.25 and 0.75 lands with the feet at any speed);
`Animator::events()` lists what the last `update()` passed, current state
only (one fading out says nothing), once per pass (a loop every cycle),
events at 0 on the first update after `play()`. For plain clips on an
instance, `ModelModule::addClipEvent(model, clip, seconds, name)` and
`clipEvents()` do the same in seconds; Lua has them as `models.event`
and the `AnimEvent` hook ([SCRIPTING.md](SCRIPTING.md)). The window maths
(`khy/AnimEvents.h`) is shared and unit-tested.

```lua
local hero = models.load("Hero")
models.event(hero, "Walk_Loop", 0.3, "step")
models.event(hero, "Walk_Loop", 0.8, "step")
hook.Add("AnimEvent", "hero.steps", function(e)
    if e.name == "step" then audio.impact(heroPos, "Stone", 0.3) end
end)
```

## Retargeting between rest poses

`khy::retargetAnimations` and `khy::PoseRetarget` copy each bone's turn
away from its rest pose. Two skeletons modelled in different rest poses
(an A-pose character playing T-pose clips) would keep that difference in
every frame, so rest matching (on by default, ENG-G19) first turns each
arm and leg bone of the target to point the way the source's points at
rest. Hands turn with the forearm, feet stay flat on the floor and the
spine keeps its curve: those differences are the body's shape, not its
pose. Pass `matchRest = false` to keep the old copy.

Measured with UAL's walk on one character from each of 26 installed
Synty packs (`AnimRig.RestMatchingOnInstalledCharacters`): the worst limb
pointed 5 to 6.2 degrees away from the clip without matching (the
werewolf's arms rest 30 degrees off UAL's), 0.0 with it, and no foot
moved. `PoseRetarget::restDifferenceDegrees()` says how much was matched.

## Mapping a rig by shape: `khy/BoneAutoMap.h` (task 46d-0, part A)

`matchBones` pairs bones by canonical name. For a rig whose names say nothing (an export that calls its bones `Bone12`, a rig from a tool the name tables do not know), `khy::autoMapHumanoid(model)` gives each bone a canonical slot (`pelvis`, `spine_01..05`, `neck_01`, `head`, and per side `clavicle`, `upperarm`, `lowerarm`, `hand`, `thigh`, `calf`, `foot`, `ball`) in two steps: by name first (`canonicalBoneName`, with aliases), then by the skeleton's shape: the pelvis is where the two legs and the spine split, the spine climbs to the chest, where the neck and an arm to each side leave, and which side is left comes from where the rig faces (`SlotMapOptions::forward`, +Z by default). The result says which bones the shape placed (`byShape`), and which core slots stay empty (`missing`): a four-legged rig is not forced into a person's slots. Tested on made-up skeletons (`tests/test_bone_automap.cpp`: names only, shape only, a mix, a rig facing -Z, arms without a clavicle, a four-legged rig). Also run on two real rigs with every bone name blanked, so only the shape is left: the Universal Animation Library's mannequin and the Vitruvian body (Mixamo names) get the same pelvis, head, legs and arms as their names give. Not yet run on a Synty character or an animal rig (the animal rigs and the chain retargeter, part B, come next). **The slot names are data** (part B): `assets/rigs/humanoid.json` is the rig profile (`khy::RigProfile`): the pelvis, spine, neck, head, leg and arm slot lists, the two side suffixes, the core slots a map must fill and this rig's own aliases (file bone name -> slot). Copy it, change the names or add aliases, and pass it with `SlotMapOptions::profile` (`rigProfileFromJson` reads it, `rigProfileToJson` writes it); no rebuild. The same content is built in (`defaultRigProfile()`), and a test keeps the two equal. `khy::withSlotNames(model, map)` returns a copy whose bones carry their slot names, the form `matchBones`, `mirrorBones` and the rest matching understand. `khy::retargetBySlots(source, target)` maps both rigs, renames, matches and retargets every clip in one call (tested: a clip for a named rig turns the same bone, called nothing useful, on another rig, by the same angle). The names step still knows the built-in slot names; a profile with other slot names applies to the shape step.

Idea learned from Mesh2Motion's bone auto-map (MIT, github.com/Mesh2Motion/mesh2motion-app); no code copied.

## Motion capture: `khy/Mocap.h`

Mocap libraries (CMU, Mixamo exports, Rokoko, Perception Neuron, Blender) ship
**BVH** files: a skeleton of offsets and rotation channels, then a line of
numbers per frame (ENG-F23). A BVH file loads as a model with no meshes: its
joints are the bones, its offsets the rest pose, its motion the one clip,
sampled at the file's frame rate. `loadModel("walk.bvh")` and `loadBvh` do it
(cooked files too), so the retargeter takes it like any skeleton:

```cpp
khy::ModelData mocap = khy::loadBvh("walk.bvh");
khy::BoneMatch match = khy::matchBones(mocap, hero);        // by canonical bone name
auto clips = khy::retargetAnimations(mocap, hero, match);   // clips for the hero's skeleton
```

- Rotations apply in the order the channels list them (`Zrotation Xrotation
  Yrotation` is Rz x Rx x Ry), as the format defines; root position channels
  add to its offset.
- Units: a skeleton over 3 units tall is taken as centimetres (the usual),
  otherwise metres; `BvhImportOptions::scale` says so outright. `zUp` turns a
  Z-up file to Y up.
- Names with colons (`mixamorig:Hips`) and Windows line endings work.
- A bad file is refused with its line: `line 12: unknown channel 'Wrotation'`.
  Joints are limited to 512, frames to 200,000.

From Lua, `models.retarget(target, source, {inPlace=, smooth=, loop=})` does this
and the clean-up below in one call (SCRIPTING.md "Motion capture"). Files that
keep the hip height in the root's position channels and leave its OFFSET at 0
(CMU's) stand at their first frame's height in the rest pose, so a retarget
moves the hips by the travel only.

Capture is noisy. `cleanAnimation(clip, options)` (or `cleanMotion` on poses)
works in this order, each step off until asked for:

| Option | Does |
|---|---|
| `trimStart`, `trimEnd` | cuts seconds off the ends |
| `fixFlips` (on) | q and -q are one rotation: keeps neighbours on the same side |
| `spikeDegrees`, `spikeMetres` | a value that jumps and straight back (a tracking glitch) is replaced by its neighbours' midpoint |
| `smoothSeconds` | Gaussian smoothing with this sigma |
| `resampleRate` | the clip at another frame rate |
| `skeleton`, `feet` | foot contacts: planted feet held still (below) |
| `inPlaceBone` | takes that bone's (the root's) horizontal travel out; its height stays; the report says how far it went |
| `loopBlendSeconds` | the end crossfades into the start and the clip gets that much shorter, so a clip that returns to its pose loops without a pop (the root should be in place) |

`MotionCleanReport` has the frame counts, how many spikes went and the travel.

### Foot contacts

A captured foot that should stand still skates: the suit drifts a centimetre
or two while the actor's weight is on it. Give the clean-up the skeleton and
the legs (`footChains(model)` finds a person's two, thigh, calf and foot, by
canonical name: CMU, Mixamo, UE and Synty all work) and it finds where each
foot is **planted** and holds it there:

```cpp
khy::MotionCleanOptions o;
o.skeleton = &mocap;
o.feet = khy::footChains(mocap);
o.inPlaceBone = 0;                           // after the feet, as cleanMotion orders it
khy::MotionCleanReport report;
auto clip = khy::cleanAnimation(mocap.animations[0], o, &report);
// report.footContacts, footFramesLocked, footSlideBefore / footSlideAfter (metres)
```

- Planted: the foot is within `footHeight` (5 cm) of the lowest any foot
  gets and moves slower than `footSpeed` (0.3 m/s) across the ground, for at
  least `footMinContact` (0.1 s).
- Held: at the average of where it stood, by two-bone IK on the leg; the knee
  keeps bending the way it did and the foot keeps its own rotation. It eases
  on and off over `footBlend` (0.1 s) either side, so the foot comes down onto
  its spot and lifts off from it.
- It runs on the travelling motion, before `inPlaceBone` takes the travel out
  (a planted foot of an in-place walk slides back at the walking speed, as it
  should).
- A spot the leg cannot reach (a capture whose hips go too far over one
  planted foot) is reached as far as the leg goes.

From Lua: `models.retarget(hero, mocap, {feet = true, inPlace = true})`.
Tested on a synthetic walk that skates 3 cm a step: 1.5 cm of slide before,
under 1 mm after (tests/test_mocap.cpp, `MocapFeet`).

Not done: finger solving for hand-less markers.

### Recording yourself: `tools/body/capture_body.py`, `tools/capture/record.py` (G995)

A mini motion capture at the desk, offline on a PC: stand in front of a webcam, show or explain a pose, and get a BVH
clip with the body, hands and fingers. **MediaPipe Pose Landmarker** (33 points round the hips) and **Hand Landmarker**
(21 points a hand), Apache 2.0, CPU, give each frame's points; the tool turns them into turns of the engine's own bone
names (pelvis, spine_01..03, neck_01, head, clavicle/upperarm/lowerarm/hand, thigh/calf/foot/ball, the fingers
_01.._03, each _l and _r), so `matchBones` pairs every bone by name and the clip goes onto any character.

```sh
pip install mediapipe opencv-python numpy
python3 tools/body/capture_body.py --fetch                           # the two models, once (~/.cache/khymera/)
python3 tools/capture/record.py body --seconds 8 --name wave --game games/<game>   # webcam: games/<game>/mocap/wave.bvh
python3 tools/capture/record.py hands --name count                   # framed for the hands; arms follow if the body shows
python3 tools/capture/record.py body --name wave --bin /tmp/khy-bin   # and film it on the UBC woman beside the recording
python3 tools/body/film_body_take.py --clip wave.bvh --video wave.mp4 --bin /tmp/khy-bin --out /tmp/wave   # any clip
python3 tools/capture/record.py all --name hello --game games/<game> # face take (anim/) and body clip from one recording
python3 tools/body/capture_body.py wave.mp4 -o wave.bvh --check-video wave-points.mp4   # any recorded video
python3 tools/body/capture_body.py --selftest -o /tmp/test.bvh       # a made-up motion solved back (numpy only)
```

```lua
local first = models.retarget(hero, models.load("mocap/wave.bvh"), { inPlace = true })
```

- A bone points along its two points; its turn about that line comes from a second line: the forearm's bend for the
  upper arm and thigh, the palm for the forearm and hand, heel to toe for the shin and foot. A straight limb turns the
  least way from its parent, easing into its bend's turn from 10 to 30 degrees of bend.
- The spine is read from the hips and shoulders only: its three bones share the turn between them, as the neck shares
  the chest's and head's. A hand goes on the arm whose wrist is nearest in the picture (MediaPipe's own left/right
  assumes a mirrored picture). The clip is in place; the hips go down as the feet come up (a crouch, a sit).
- A frame with no body keeps the last pose; a point MediaPipe can't see (an arm behind the body) uses its guess
  (`--min-seen 0.3` holds those bones instead). Legs are the exception: a knee or ankle seen under 0.5 (sitting at a
  desk, the legs under it) eases that leg back to standing within half a second, as MediaPipe's guess bends the knee
  up, and the hips turn only the way the shoulders face (level: the guessed hips slanted them). With the body in under half the frames the tool reads only the hands (`--hands-only`: the fingers against the
  palm, whatever way the hand is held to the camera; the body at rest).
- `record.py` asks the camera for 1920x1080 as MJPG (most webcams give their big sizes only that way, and quietly give
  1280x720 otherwise) and says what it got; a camera that fails its first reads is tried again for 3 seconds. With
  `--bin` the clip goes on the UBC woman at once (`tools/body/film_body_take.py`, the recording beside her, in a window
  on the desktop; `--headless` draws off screen). Given the installed builds folder it runs from a copy of the game,
  `runtime/` and `lib/` (the game writes its settings beside itself), removed after.
- Checked by `--selftest` (every point of a made-up motion back within 5 mm, also with `--hands-only`) and
  `Bvh.ABodyCaptureGoesOntoAUbcBodyWithItsArmsAndFingers` (tests/data/capture_body_selftest.bvh on the UBC body: arms
  raised or level, a fist, sides right). The face: docs/FACIAL_ANIMATION.md "Face capture".

## Not done yet (next)

- Animation layering (upper body over locomotion; *Animation layering
  pipelines*, Fsa2wxyQvzM, blocked below).

## Transcripts

Fetched 2026-09-26 as auto-captions. YouTube blocks this server after
about a dozen requests, so these videos didn't come through: *God Tier 3D
Character Controller* (qIf5YQ8qJng), *Detect climbable ledges*
(yxWxHfjNpa4), *Animation layering pipelines* (Fsa2wxyQvzM), *Post-start
melee attack redirection* (WGZ-QG-0cpw), *Use professional AAA practices*
(FgO5edghqRE). *Importing animated 3D characters* (a0_JVEY7sbY) came
through on a retry. Their principles overlap with the videos above; retrying
from another network would complete the set.
