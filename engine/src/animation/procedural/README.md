# Procedural animation: the body over the clip

The clip (Idle, Walk, Jog...) is the base. These files move the legs, hips, spine and arms on top of
it, so the body stands on the real ground, keeps its balance and holds things steady. One class runs
them all: `khy::CharacterIk` (`engine/include/khy/CharacterIk.h`). A game's player body feeds it each
frame (`games/template/animation/PlayerBody.cpp`, copied into every game's `animation/`).

## Which file does what

| File | What it does |
|---|---|
| `CharacterIk.cpp` | The order of the layers each frame (`apply`), and most of them: lean into speed changes, turn order (hips trail the head), the landing dip, **foot locking** (a planted foot stays where it landed), **stand tall** (the hips as high as the standing legs allow), the stair legs, the hands. |
| `FootPlacer.cpp` | The feet onto the ground under them (slopes, steps), the footstep planning (where the swinging foot will land), and how far the hips go down for the **standing** foot. |
| `StairGait.cpp` | On a flight of stairs (two risers or more), the feet step tread by tread and the hips go up the stairs over them. A single kerb is *not* a flight: it is walked like flat ground. |
| `FootFloor.cpp` | The floor under a foot: heel and ball probes, the edge of a step. |
| `Balance.cpp` | **The balance rules** (bug 218-34): never both feet ahead of the hips, and a foot letting go never kicks out further (or higher) than where it was held and where the clip has it. |
| `HeldArm.cpp` | **Held items** (bug 218-34): a hand holding something stops swinging with the walk (held steady like a gimbal, a heavier item steadier), and the hips shift against the weight. |
| `MotionVerifier.cpp`, `MotionScenario.cpp` | **The motion verifier**: checks every frame of a body against its limits and says which body part broke which rule, how often, by how much, and which setting to tune (below). |
| `MotionLimits.cpp` | The meters the tests use: twitches (a joint turning too fast), the gait (knee angles, hip height), foot slide. |

The order each frame (`CharacterIk::apply`): stride warp, stair gait update, lean, turn order, landing
dip, weight shift for held items, feet onto the ground (FootPlacer), foot locks with the balance rules,
stand tall, stair legs, held arms, hands.

## The rules (Kees, 2026-11-23)

- **Hips at their standing height over the supporting foot.** Only a foot that stands decides how
  low the hips go (`FootPlacer`, `standTall`, the stair legs). A swinging foot over lower ground bends
  its own knee instead. The height is over the floor of the foot that took the weight last, not the
  body's origin (which lags behind on a kerb). Going down a kerb, the hips go down no faster than
  `feet.pelvisDropSpeed`.
  Biomechanics: in a normal walk the standing knee bends about 15-20 degrees at loading response and
  about 5 degrees at mid-stance (J. Perry & J. M. Burnfield, *Gait Analysis: Normal and Pathological
  Function*, 2nd ed., SLACK 2010). So the standing leg is nearly straight, about 95-98 %
  of its length: `tall.reach = 0.98`.
- **The centre of mass over the support.** The pelvis stands in for the centre of mass (in a standing
  adult it sits in the pelvis, just in front of the sacrum: D. A. Winter, *Biomechanics and Motor
  Control of Human Movement*, Wiley).
- **Never both feet ahead of the hips.** While one foot stands more than `balance.aheadMax` ahead of
  the pelvis, the swinging foot goes no further ahead than that. Standing still with both feet ahead
  of the pelvis (a stop whose last step landed ahead), the one more than `balance.aheadMax` ahead steps
  back under the body.
- **No leg kicked out.** A foot letting go of its hold goes no further ahead, and no higher, than both
  the spot it was held on and the clip's foot.
- **Always a foot down at a walk.** The first frame (spawned, reset) counts a low foot of a still body
  as standing.
- **No crouch** on kerbs or stairs. A kerb doesn't start the stair gait (`stairs.minRisers = 2`), and
  on stairs only the standing legs set the hips.
- **Held items** (`holdSteady(side, kg)`): the arm doesn't swing, the hand's turn stays steady, the
  hips lean against the weight (the lever rule: the items' mass times their distance from the pelvis,
  over the body's and the items' mass). Two-handed: call it for both hands.

## The tunables

All of them are fields of `CharacterIk::Settings` (`engine/include/khy/CharacterIk.h`); `feet` is
`FootPlacer::Settings` (`engine/include/khy/AnimRig.h`), `stairs` is `StairGait::Settings`
(`engine/include/khy/StairGait.h`). The ones the rules above use:

| Setting | Default | What it does |
|---|---|---|
| `tall.on` | false (the player turns it on) | Stand tall: the hips as high as the standing legs allow |
| `tall.reach` | 0.98 | Share of the leg's length a standing leg stretches to |
| `tall.maxRaise` | 0.12 m | Hips above the clip's at most (over the supporting floor) |
| `tall.maxDrop` | 0.08 m | Hips below where the other layers put them at most |
| `tall.riseHalfLife` / `dropHalfLife` | 0.05 / 0.03 s | How fast the hips go up / down |
| `feet.maxDrop` | 0.45 m | How far FootPlacer may take the hips down for a standing foot |
| `feet.pelvisDropSpeed` | 0.6 m/s | The hips go down no faster than this (stepping off a kerb) |
| `feet.smoothing` / `riseSmoothing` | 14 / 40 1/s | Feet following the ground down / up (a foot in the air: always the quick one) |
| `feet.swingDropHalfLife` | 0.04 s | A foot in the air coming down to lower ground (the next stair down) on a critically damped spring: eases in and out, the same path at any frame rate (0 = at `riseSmoothing`) |
| `balance.on` | true | The balance rules |
| `balance.aheadMax` | 0.10 m | How far ahead of the hips a foot may be while the other one is too |
| `footLock.on` | true | A planted foot stays where it landed |
| `footLock.maxStretch` / `maxStretchSingle` | 0.2 / 0.35 m | How far the clip may pull a held foot before it lets go / steps |
| `footLock.releaseTime` / `releaseSpeed` | 0.25 s / 2 m/s | How a foot lets go of its hold |
| `footLock.groundSettle` | 14 1/s | A held foot settles onto the ground under it this fast |
| `stairs.on` | true | The stair gait (env `KHY_STAIR_GAIT=0` turns it off) |
| `stairs.minRisers` | 2 | Risers in a row before it is a flight of stairs |
| `stairs.maxTread` | 1.0 m | A tread deeper than this ends the flight |
| `stairs.downHold` | 0 m/s | Down a flight, a body coming in no faster than this is stepped tread by tread and held to the gait's pace (0 = every pace past it is a jog on the clip's legs; KHY_STAIR_DOWN_HOLD overrides) |
| `stairStandReach` | 0.985 | On stairs, the hips go up until the standing legs are this straight |
| `steady.on` | true | Held items: the steady arm and the weight shift |
| `steady.halfLife` / `heavyHalfLife` | 0.25 / 0.6 s | How slowly a light / heavy item's hand follows the clip's average |
| `steady.heavyKg` | 8 kg | Heavy from here on |
| `steady.lightKeep` | 0.25 | Share of the walk's swing a weightless item keeps (none at `heavyKg`) |
| `steady.bodyKg` | 75 kg | The character's weight, for the weight shift |
| `steady.shiftMax` / `shiftHalfLife` | 0.06 m / 0.2 s | The hips' shift against the weight at most / how fast |
| `carryKnees.on` / `margin` / `most` / `letGo` | true / 0.05 m / 35 deg / 0.08 s | With a piece carried in front, a leg in the air whose knee is in it turns back at the hip until it is out (G409, the template's `CarryKnees.h`; `KHY_CARRY_KNEES=0` off) |
| `gestures.*` | as `khy/GestureSettings.h` | The template's gestures (`games/template/animation/PlayerGestures.cpp`), which the body runs after these layers: reach, pick up, squeeze between walls, balance on a beam, slope lean, wall touch, look. Same names as Lua `player.gestures{}` (G879) |
| `gestures.slopeLean` / `slopeMaxLean` / `slopeDownShare` | 0.5 deg per deg / 12 deg / 0.5 | Walking up a slope the upper body leans forward this much per degree, at most this far; going down it leans back by this share of that |

## The tests

- `tests/test_kerb_gait.cpp`: a 5 and a 10 cm kerb up and down, walking and jogging, and the run start
  standing at the kerb. Checks the hips over the supporting foot, both feet ahead, a foot kicked up, no
  foot down, knee angles, twitches. `KHY_KERB_REPORT=1` prints the numbers only;
  `KHY_KERB_DUMP=1` prints every frame (feet, locks, hips).
- `tests/test_held_arm.cpp`: the hand's swing with nothing, 1 kg, 10 kg and 20 kg in both hands, and
  the hips' shift.
- `tests/test_gait.cpp`, `tests/test_stair_gait.cpp`: flat, slope and stairs.

Run them: `cd build/bin/tests && ./khy_tests --gtest_filter='KerbGait.*:HeldArm.*:Gait.*:StairGait.*'`.

## The motion verifier (Kees, 2026-11-23: "hardening and testing")

`khy::MotionVerifier` (`engine/include/khy/MotionVerifier.h`) is fed the body frame by frame and lists
every rule it broke: the kind, the body part, how many frames, the first and the worst frame, how far
past the limit at worst, what was going on (`context`) and **the settings that drive it** (`tune`), so
the numbers above can be tuned against what went wrong.

| Kind | What it checks | Limit (`MotionVerifier::Limits`) |
|---|---|---|
| Joint | A joint past a person's range (`defaultJointLimit`, or the project's limits in `editor_animation.json`); a knee bent backwards; a knee or an elbow folded past its stop; a thigh pointing back behind the trunk's line further than a hip goes | `jointSlack` 0, `hyperextend` 5 deg, `kneeMin` 30 deg, `elbowMin` 25 deg, `hipExtend` 42 deg |
| Overlap | An arm in the trunk, or a held item in the body (not the holding hand and forearm), from the body's capsules | `overlap` 0.02 m, `heldOverlap` 0.01 m |
| Grip | A hand off the grip it should hold (`Frame::grips`) | `grip` 0.04 m |
| Reach | A hand or foot that didn't get to its IK target: out of reach | `reach` 0.04 m |
| Balance | Standing: the centre of mass outside the feet's area. Moving: both feet ahead of it (not when braking), or both behind at a walk (not when speeding up or running) | `standMargin` 0.05 m, `feetAhead` 0.12 m, `feetBehind` 0.20 m, `steadyAccel` 2 m/s², `standSpeed` 0.3 m/s |
| Airborne | Both feet up without a jump or a fall (`Frame::airOk`), slower than a run | `runSpeed` 2.5 m/s, `soleDown` 0.03 m |
| Footing | With a ground query (`Frame::ground`): a sole (heel or ball) sunk into the ground, or a standing foot half off an edge (ground at two heights under its heel and ball) | `sink` 0.03 m, `edgeDrop` 0.05 m |
| Fluidity | Kees 2026-11-24 ("continuous motion without stopping"): the hips falling behind the body's pace (smoothed 0.1 s), both feet standing still at pace (stop and decide), a step landing much later than the ones before | `fluidSpeed` 1 m/s, `speedDip` 0.25, `pauseTime` 0.35 s, `stepLate` 1.6 x |
| Twitch | A joint's own path against itself smoothed over 7 frames (0.1 s, `TwitchMeter::Limits::smoothed`, window 3), and only what the joint has MORE of than the clip's own joint, measured the same way, counts (`minusClip`: a foot strike is a kink in the clip itself, and a clip pop the layers smoothed away is not a twitch). A pop is what a joint does that its own smooth path does not. Judged 3 frames late (the frame in the middle of the window) and flagged when fed. Set `smoothed = false` for the old reference (the clip's motion) | `twitch` (khy/MotionLimits.h) |

The verdict is PASS only with no violation of any kind, twitches included (Kees: "no twitching").
The first line splits the frames into hard breaks (every kind but Twitch) and twitches, e.g.
`FAIL: 240 frames, 9 with a violation (0 hard-break frames, 10 twitch frames, summed over body parts)`;
the JSON has `hardFrames` and `twitchFrames`. Then the fluidity scores: the share of the pace the hips
kept (mean and least) and how even the steps are (1 minus the spread of the times between landings
over their mean): `speedKept`, `speedKeptMin`, `stepEvenness`, `steps`. Today flat walking is 96%
even, 8 stairs up at a walk 90%, down 76%, jogging up 50% and down 55%: that unevenness is the
"struggle" Kees sees on stairs, and the number the stair rework has to raise.

The centre of mass is from the body's capsule volumes; the balance rule follows Hof's extrapolated
centre of mass (Hof, Gazendam & Sinke 2005, doi 10.1016/j.jbiomech.2004.03.025) and Winter's
standing-balance base of support.

Five ways to use it:

- **The editor**: the Animation panel's **Check motion** switch (the beaker) for the starter body,
  with the report live under the toolbar (docs/EDITOR.md, *Animation*).
- **Lua** (the starter player and games copied from it): `player.verifyMotion(true)`, play, then
  `print(player.motionReport())` (text) or `player.motionReport(true)` (JSON).
- **The command line / MCP**: `./khy verify <project>` plays it headless with every frame checked and
  prints the report; `./khy verify scenarios` runs the engine's own scenarios. `KHY_VERIFY_MOTION=1`
  does the same for any run; the log gets a line at most four times a second and the report at the end.
- **A test**: make a `MotionVerifier(rig, &skinnedModel)`, fill a `MotionVerifier::Frame` each frame
  (`pose`, `toWorld`, `velocity`, `feetDown`, plus `grips` / `handTargets` / `held` for what the body
  should do), `feed(frame)`, then `report()`: `pass()`, `count(kind)`, `text()`, `json()`.
- **A scenario**: `runLocomotionScenario(rig, scenario, report, &settings)` walks the starter body's
  layers over a kerb, a flight of stairs or flat ground, standing first or not, carrying or not, with
  the `CharacterIk::Settings` you want to try. tests/test_motion_verifier.cpp runs the kerb, the run
  start, the carry and the stairs; all must have no Joint, Overlap, Balance or Airborne frame.

`KHY_VERIFY_DUMP=1` with the scenario tests prints every frame that broke a rule (where the body
was, which feet stood, what broke); `KHY_VERIFY_DUMP=2` prints every frame with both ankles (drawn and
in the clip) and both knees, to find the frame a pop starts and which layer moved it. That is how
the stair pops below were found:

    cd build/bin/tests && KHY_VERIFY_DUMP=2 ./khy_tests --gtest_filter='MotionVerifier.TheKerb*' | grep "stairs up"

### Look at it, not only at the numbers

Kees (2026-11-24): numbers passing is not proof; motion is done when it **looks** right. `KHY_VERIFY_DUMP=3`
prints every frame's joints, and `tools/animation/scenario_frames.py` draws them as stick figures from
the side, over the ground, a contact sheet of every 4th or 5th frame plus every flagged frame (outlined
red, the verdict under it), and a trail of every frame's ankles, knees and hips (a pop is a kink):

    cd build/bin/tests && KHY_VERIFY_DUMP=3 ./khy_tests --gtest_filter='MotionVerifier.TheKerb*' > /tmp/joints.txt
    python3 tools/animation/scenario_frames.py /tmp/joints.txt "stairs down, walk" /tmp/frames --every 4

Open the pictures and write down what you see (feet on the treads? a leg thrown back? hips dropping?)
before calling a change better. The first time this was done it overturned the numbers: a stair gait
that followed the walk clip's beat, two treads a step (twitch frames 304 down to 180 going down, steps
76% to 82% even), showed the trailing leg held straight back at hip height for several frames, which
no check had caught; it was rolled back, and the `hipExtend` check was added. Stick figures show the
legs' geometry; a skinned video from the PC (`./khy verify` with a recording) is still the final look.

### Scenario results (2026-11-24)

| Scenario | Joint, overlap, balance, airborne | Twitch frames of 240 (worst) |
|---|---|---|
| flat walk, kerb ±5 cm walk/jog, run start at a kerb, carry 10/20 kg | 0 | 7 to 41 (the clips' own pops count too) |
| 8 stairs up, walk 1.2 m/s | 0 | 97 (calf 313 m/s² past 60); was 131 (758) before the stair fixes |
| 8 stairs down, walk | 0 | 116 (calf 621) |
| **Open:** 8 stairs up, jog 3 m/s | footing: toes into a riser, a foot half off an edge | 119: the swinging foot 7 m/s faster than the clip |
| **Open:** 8 stairs down, jog 3 m/s | knees bent backwards, ankles past range, feet half off edges | 134: a tread a step can't keep up, the feet fall behind |
| run start at a -5 cm kerb | footing: the right heel 1 cm too deep, 4 frames | 36 |

A first comparison (8 stairs, the stair gait off, plain foot placement): 34 to 41 twitch frames
instead of 97 to 134, no joint problem at a jog. The footing check is there to show what plain
placement gets wrong on stairs (feet half off treads) before deciding which to use when.

The open ones are reported by the test, not failed, until they are fixed.

A swing or a held tool (a sledgehammer): give each frame the grips (`Frame::grips`, the handle points
each hand should be on), the held item's capsules (`Frame::held`, `heldBy`) and `airOk` while
jumping; the report then says which hand left the handle, whether the handle went through the body,
and which elbow or shoulder went past its range.
