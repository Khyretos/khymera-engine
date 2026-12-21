# Walking tour demo

A character walks a tour where the world decides what the body does. No
clip was made for any of it: the walk is the same Universal Animation
Library walk the starter game plays, and the starter player's procedural
layer (`games/template/animation/PlayerGestures.h`) puts the rest on top, every frame,
from what rays find round the body.

| Where | What the body does | How |
|---|---|---|
| Sand dunes | leans into the hill going up, a little back coming down | the ground half a metre ahead against half a metre behind gives the slope; the spine leans by `slopeLean` degrees a degree |
| Stone stairs | each foot on its own step, the whole sole on one tread, the hips drop for the lower foot | `khy::CharacterIk` / `FootPlacer` (the starter player's feet on the ground); task 122g plans each step as the foot lifts: where it will land, then moved by up to 20 cm so heel to toe sits on one tread (after Johansen 2009, below); task 122i: `khy::StairGait` steps the feet tread by tread on stairs, one foot at a time, the back leg swinging past the front one (one tread at a walk, two running, both feet on a tread when slow), a toe probe over every riser, the body rising after the foot lands |
| The ruin wall | the near hand brushes the stone as it passes | a ray from the chest finds a wall within `wallTouchReach`; the hand goes to the wall a little ahead and lower |
| The bell under the arch | reaches up, rings it; the chest turns toward it and the head looks | `player.reach`: the hand eases out to the point and back; the bell is a Jolt box on a rope (`physics.joint`) and swings |
| The narrow wall top (the beam) | arms out at the sides, slowly see-sawing, careful steps | rays down beside the feet: a drop on both sides |
| The cave | walks in past torches on the walls, their light in each flame | the flame is the middle of the torch head's vertices (`models.centreAt`), the light and the fire put there |
| The gap in the rock | turns the shoulders sideways, tucks the arms in, slows down | rays left and right: walls closer than `squeezeStart` (1.05 m) turn the upper body by up to `squeezeTurn` |
| The low cave (0.85 m) | ducks before its head gets there, then goes on hands and knees, the hands and knees planted while the body moves over them; up again outside | the ceiling ahead picks standing, crouching or crawling and the capsule's height (`PlayerModule::updatePosture`); the crawl is made from the crouch walk (`games/template/animation/PlayerCrawl.h`): the trunk tipped level, the limbs walking left hand, right knee, right hand, left knee, the body's capsules fitted under the roof and off the walls |
| The ditch | runs, jumps across | `player.jump()` |
| The lantern on the sand | looks at it, bends the knees and the back, the hand takes it, stands up and carries it low at the side | `player.pickUp` lowers the pelvis (the feet stay on the ground, so the knees bend) and hands it to `player.hold{low = true}`; its light sits in the glass, moved with `player.onHeld` |
| The brazier | looks at the bowl and holds the lantern up to it; the main light catches, then it lowers the lantern | `player.hold{low = false}` eases the lantern up in front; the brazier lights once the lantern's flame is near its bowl |
| Everywhere | footprints and a puff of dust in the sand, footsteps of the ground's own sound | `decal.place("footprint")`, `fx.play("dust")`; the player plays a step each time a foot comes down (`khy::CharacterFootsteps`), sand sounding like dirt (`terrain.create{material = M.Dirt}`) |

Around it, the rest of the engine: the dunes are the engine's terrain with
Synty desert plants that sway in the wind and grass; the sun sinks while
you walk (the clock), 3D clouds and their shadows, dust lying in the
hollows that parts as you go (ground mist), light that bounces round the
ruins (live light probes), the torches, the lantern and the brazier as
lamps with shadows (inverse-square fade), the bell and the vases as rigid
and breakable bodies, desert music and wind from Kees's sound library, a
cave that echoes (a reverb zone), rumble on the bell and when the brazier
catches, and the number of visits kept between runs.

The route, in Kees's order (task 122d): up and down the dunes, the stairs,
the ruin wall and the bell, along the beam, into the cave, through the gap,
crawling through the low cave, a run and a jump, the lantern, and with the
lantern the main light at the end, as night falls.

This is the place to start for any game where a character has to move
through a built world believably: adventure and exploration games, cozy
games with things to pick up, platformers with ledges, beams and tight
gaps.

## Run it

You walk it yourself, with the same third-person controller and camera as
every 3D demo (the starter player, `games/template/PlayerModule`). Press
**T** (or the pause menu's **Autoplay** switch) and it walks the route for
you from where you are; the camera stays yours in both modes (move the
mouse or the right stick and the tour's camera shots stop). T again and
you walk.

```bash
cmake --build build --target walk_demo
cd build/bin
./demos/walk_demo                                         # you walk (T: Autoplay)
KHY_OPTION_TOUR=1 ./demos/walk_demo                       # starts with Autoplay and the tour's camera shots
KHY_OPTION_TOUR=1 KHY_OPTION_START=crawl ./demos/walk_demo   # from one place on
KHY_OPTION_TOUR=1 KHY_OPTION_GESTURES=0 ./demos/walk_demo   # the same walk with the layer off, to compare
KHY_OPTION_TOUR=1 KHY_OPTION_SEED=7 ./demos/walk_demo       # a procedural route: the same seed, the same route
```

| Option | Effect |
|---|---|
| `KHY_OPTION_TOUR=1` | starts with Autoplay on, with a camera per place that shows what the body does there (the mouse takes the camera back) |
| `KHY_OPTION_RESETAT=<s>` | presses Reset once, that many seconds in (checks and videos of the reset) |
| `KHY_OPTION_AUTOPLAYAT=<s>` | switches Autoplay once, as T does, that many seconds in |
| `KHY_OPTION_START=<place>` | with the tour: start at `dunes`, `stairs`, `wall`, `bell`, `narrow`, `cave`, `gap`, `crawl`, `run`, `lantern` or `light`; `stairsdown` (not on the route) goes down the stone stairs from the top; `stairsproof` walks and runs the stone stairs up and down with stops, turns about and quick pace changes, for `tools/anim_weight/stairs_proof.sh` (a video and a frame-by-frame report) |
| `KHY_OPTION_SEED=<n>` | a procedural route (G266): the same places in the same order, but the seed draws the dunes, the step height (the terrace 1.53 to 1.89 m up), the ruin wall, the terrace, the beam's length and width, the cave, the gap and the crawl (lengths, widths, the crawl's height), the ditch, where the ruins stand and what they are. The same seed gives the same route on every PC; without it the route is the hand-made one |
| `KHY_OPTION_CRAWL_ROOF=<m>` | test runs (G120 part 2): the crawl's height, 0.5 to 1.2 m. At 0.6 the body lies flat on the belly and army crawls under it (KHY_OPTION_PRONE=off: it stops in front, too low for hands and knees) |
| `KHY_OPTION_CRAWL_SIDE=1` | films of the crawl (G120 part 2): the crawl's left wall still stops the body but isn't drawn, no rocks heaped on that side, and the tour's crawl shot is from the side, low (2.4 m off, 0.5 m up), so the body on its belly shows whole |
| `KHY_OPTION_GUARD_POSTURE=off` | test runs: the spawn guard's look ahead of a scripted run at the standing capsule's height, as before. Default: at the height of the capsule the body has, or takes for the low gap ahead (the rock over a crawl's mouth is no wall: no more "faces a wall" there) |
| `KHY_OPTION_CAMERA=follow` | with the tour: keep the gameplay camera |
| `KHY_OPTION_RUN=1` | with the tour: jog instead of walk |
| `KHY_OPTION_GESTURES=0` | the procedural layer off (the pause menu has the same switch) |
| `KHY_OPTION_SKIN=<name>` | the character to wear, a model name (`SK_Character_Female_Druid` is tried first, then a farmer and the Synty dummy); `0` keeps the engine's mannequin |
| `KHY_OPTION_HOUR=<h>` | the hour the walk starts at (16.5) |
| `KHY_BODY_LIMITS=0` | human speed limits on the joints off, to compare (task 122b) |
| `KHY_STANCE_PUSH=0` | the standing foot held by the ankle again, and the body not pushed from it |
| `KHY_STRIDE_MATCH=0` | the walk played at its own speed (the standing foot drags) |
| `KHY_STAND_TALL=0` | the body sinks with the clip's bent knees again (task 122c: the pelvis rises to standing height, the standing knee nearly straight) |
| `KHY_STAIR_GAIT=0` / `KHY_STAIR_BODY=0` | the 122h stairs (the walk clip's steps; the body following the capsule up) for before pictures; `KHY_STAIR_TRACE=1` logs every frame for `tools/anim_weight/stair_trace.py` |
| `KHY_FEET_FLUSH=0` | the soles float again (task 122c: the held foot follows the clip down, slopes use the plane under the ball, no stepping onto air on stairs) |
| `KHY_CARRY_CLEAR=0` | a carried thing may go through the body again |
| `KHY_STRIDE_WARP=0` | the run plays at its full stride (task 122c: played no slower than 80 %, the steps shortened for the rest) |
| `KHY_HANG_FIT=0` | (starter game) the hanging body may go into the wall again |
| `KHY_SKIN_PINS=0` | the Synty character's hands and feet not pinned where the mannequin's are |
| `KHY_CRAWL=0` | (starter game) no crawl: under a low roof it only crouches, to compare (task 122d) |
| `KHY_GAZE=0` | (starter game) the old head turn instead of the gaze: the eyes no longer go to what the hands are for, to compare (task 122d) |
| `KHY_ANIM_STATS=1` | logs foot slide, pops, twitching and the standing foot's slide (`body limits` lines), twitching by joint, the walk's height, knee and sole gap (`gait`), the carried thing in the body (`carry clear`) and the hang against the wall (`hang fit`) |

The assets: the ruins are Synty's `POLYGON_Dungeon` pieces and the plants,
rocks and tent `POLYGON_NatureBiomes_AridDesert`, looked for in
`assets/synty`; the character is a Synty character (`player.skin`, it copies
the mannequin's pose bone by bone, `khy::PoseRetarget`). The clips are
`assets/animations/UAL1_Standard.fbx` and `UAL2.fbx`. Without the packs plain
stone stands in and the log says once what is missing. The music and sounds
come from the sound library (`tools/sounds/map_sounds.py`: `music.desert`,
`bell.ring`, `item.pickup`, `footstep.dirt`, `ambience.wind_soft`,
`fire.torch`).

## Controls

Every demo uses the same layout ([docs/INPUT.md, "Demo controls"](../../docs/INPUT.md#demo-controls)); the bar at the bottom says what each button does right now.

| What | Keyboard / mouse | Controller |
|---|---|---|
| Walk (the camera follows) | W A S D | left stick |
| Turn the camera | mouse | right stick |
| Camera closer / further | mouse wheel | d-pad up / down |
| Autoplay on / off (walks the route from where you are) | T | (pause menu: Game, Autoplay) |
| Jump, vault, climb | Space | A |
| Ring the bell, pick up the lantern, light the brazier (when they are in reach) | E | Y (a quick press) |
| Crouch (a toggle; under something low it crouches or crawls by itself) | C | B |
| Throw a stone where the camera looks (a real stone: it flies, bounces and breaks the vases) | left click | R2 |
| Start again (the stones, the vases, the lantern and the brazier too) | R | hold Y |
| Settings panel | F3 | View |
| Pause menu (settings: the body's reactions) | Esc | Start |

The pause menu's settings change the layer while you walk: the body
reacting at all, how far the shoulders turn, how much it leans into slopes,
how far the arms go out for balance, the hand on walls, footprints.

## How it works

- [scripts/walk.lua](scripts/walk.lua) builds the level, the sky and the
  sound, and runs the tour. The stone the feet stand on (stairs, the wall
  top, the cave) is plain boxes, so every step is exactly where the
  collision is; the Synty pieces dress it.
- [games/template/animation/PlayerGestures.cpp](../../games/template/animation/PlayerGestures.cpp)
  is the layer. It runs after the clip and before `khy::CharacterIk`, so
  its hand targets go through the human arm solver (joint ranges, the arm
  kept out of the body) and the feet stay on the ground while it lowers the
  hips. Each part fades in and out (no pops) and has a switch and its
  numbers in `Gestures::Settings`; Lua sets them with `player.gestures{}`
  and reads what the body does with `player.gesture()`.
- [games/template/animation/PlayerCrawl.cpp](../../games/template/animation/PlayerCrawl.cpp)
  is the crawl (task 122d). It runs last, after `khy::CharacterIk`: from the
  crouch walk it tips the trunk level, walks the four limbs in the lateral
  sequence on the distance covered (three on the floor at any time, a limb
  on the floor never slides), and fits the body's capsules
  (`khy::BodyShape`) under the roof and off the walls with rays, lowering
  the hips or moving aside. `Crawl::Settings` holds its numbers.
- `khy::Gaze` (engine/include/khy/ProceduralAnim.h) turns the eyes to what
  an action is for (task 122d): the point between the eyes and the way it
  looks are read off the head, and the neck and head turn until that view
  points at `Gestures::focus()` (what it picks up, what it reaches for, or
  `player.look(pos)`), eased, never faster than a head turns, and only
  as far as a neck goes. It runs last, after the IK and the rate limits.
- [games/template/animation/PlayerModule.cpp](../../games/template/animation/PlayerModule.cpp)
  adds `player.reach`, `player.pickUp`, `player.look`, `player.gestures`,
  `player.gesture` (with `posture`, `crawl`, `ceiling`, `clearance`, `gaze`, `gazeOff`),
  `player.jump`, `player.crouch` and `player.skin`, holds the feet still while picking
  up, and makes the steps careful on a wall top and between close walls.

- The stone (task 122g) is a Jolt sphere (`physics.sphere`, 7.5 cm, granite's
  2400 kg/m3) with a Synty rock drawn on it. `player.strike("OverhandThrow")`
  plays the UAL2 overhand throw on the upper body; the stone rides in the hand
  (`player.hand`) until the hand comes forward fast after the draw-back, and
  leaves it there with the hand's direction and 13 m/s. The last 12 stay.
- The footstep plan on stairs (task 122g, `FootPlacer::planFootstep` in
  engine/src/AnimRig.cpp): when a foot lifts, where the clip would put it
  down is moved on by the body's speed for the rest of the swing; the ground
  along the walk is sampled every 2 cm round that spot, and the plan picks the
  smallest shift (up to `planFoothold`, 20 cm) where the whole foot, heel to
  toe, lies on one tread, and not the other foot's if it can. It looks again
  at 40 % of the swing, keeping the same tread, and eases the foot there over
  the swing (`planReach`). The swing aims at that tread's height. Learnt from
  R. S. Johansen, *Automated Semi-Procedural Animation for Character
  Locomotion* (Aarhus University, 2009), chapter 5 (footstep prediction), and
  the Locomotion System it describes (github.com/runevision/LocomotionSystem, MPL-2.0):
  reimplemented, no code copied. The planted foot that never slides is the
  idea of L. Kovar, J. Schreiner, M. Gleicher, *Footskate Cleanup for
  Motion Capture Editing* (SCA 2002): `CharacterIk`'s foot lock. Also read:
  D. Rosen, *An Indie Approach to Procedural Animation* (GDC 2014), and
  A. Abdul Karim et al., *Procedural Locomotion of Multilegged Characters in
  Dynamic Environments* (2013).

What it costs: the layer is a handful of rays and a few bone turns, about
0.05 ms a frame on the CPU (tests/test_player_gestures.cpp prints it).

## Make a game like it

Copy the starter game (`tools/new_game`), build your level in Lua, and call
`player.reach(pos)` when the player touches something, `player.pickUp(pos,
{instance = id, model = id})` for things on the ground; the squeeze, the
balance, the slope and the wall touch need nothing: they come from the
level's own shape.

## A generated town (G485)

`KHY_OPTION_TOWN=60` builds a town of 60 house-kit buildings beside the tour
(`scripts/town.lua`, `house.generate`): rows, semis and villas along streets
with a cross street at each end, every house checked livable, each one baked
once into `models/town/` as a static model and placed per lot. Options:
`TOWNSEED`, `TOWNVIEW=far|near`, `TOWNSAVE=<name>` (writes
`levels/<name>.layout.json`, which `house.layout` and the editor read),
`TOWNRATIO`, `TOWNSTREET`. Far houses become impostor cards after
`./khy bake walk_demo` has made cards for the baked houses (docs/LOD.md), in
`impostors/` of the folder the log's "the game's own models: ... in
<folder>/models" line names. A card takes over only when a house fills under
2% of the view's height times the detail bias, so the far view (about 190 m)
draws none; `TOWNVIEW=cards` stands about 740 m off with `models.lodBias(0.25)`
(`TOWNCARDBACK`, `TOWNLODBIAS` change them), where the log counts one card per
house. In a play folder copied out of the source tree, `./khy bake` finds the
source through `bin/.source-dir`, which the build writes; `KHY_REPO` still wins.
