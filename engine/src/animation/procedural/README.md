# Procedural animation: the body over the clip

The clip (Idle, Walk, Jog...) is the base. These files move the legs, hips, spine and arms on top of
it, so the body stands on the real ground, keeps its balance and holds things steady. One class runs
them all: `kke::CharacterIk` (`engine/include/kke/CharacterIk.h`). A game's player body feeds it each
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
  the pelvis, the swinging foot goes no further ahead than that.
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

All of them are fields of `CharacterIk::Settings` (`engine/include/kke/CharacterIk.h`); `feet` is
`FootPlacer::Settings` (`engine/include/kke/AnimRig.h`), `stairs` is `StairGait::Settings`
(`engine/include/kke/StairGait.h`). The ones the rules above use:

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
| `balance.on` | true | The balance rules |
| `balance.aheadMax` | 0.10 m | How far ahead of the hips a foot may be while the other one is too |
| `footLock.on` | true | A planted foot stays where it landed |
| `footLock.maxStretch` / `maxStretchSingle` | 0.2 / 0.35 m | How far the clip may pull a held foot before it lets go / steps |
| `footLock.releaseTime` / `releaseSpeed` | 0.25 s / 2 m/s | How a foot lets go of its hold |
| `footLock.groundSettle` | 14 1/s | A held foot settles onto the ground under it this fast |
| `stairs.on` | true | The stair gait (env `KKE_STAIR_GAIT=0` turns it off) |
| `stairs.minRisers` | 2 | Risers in a row before it is a flight of stairs |
| `stairs.maxTread` | 1.0 m | A tread deeper than this ends the flight |
| `stairStandReach` | 0.985 | On stairs, the hips go up until the standing legs are this straight |
| `steady.on` | true | Held items: the steady arm and the weight shift |
| `steady.halfLife` / `heavyHalfLife` | 0.25 / 0.6 s | How slowly a light / heavy item's hand follows the clip's average |
| `steady.heavyKg` | 8 kg | Heavy from here on |
| `steady.lightKeep` | 0.25 | Share of the walk's swing a weightless item keeps (none at `heavyKg`) |
| `steady.bodyKg` | 75 kg | The character's weight, for the weight shift |
| `steady.shiftMax` / `shiftHalfLife` | 0.06 m / 0.2 s | The hips' shift against the weight at most / how fast |

## The tests

- `tests/test_kerb_gait.cpp`: a 5 and a 10 cm kerb up and down, walking and jogging, and the run start
  standing at the kerb. Checks the hips over the supporting foot, both feet ahead, a foot kicked up, no
  foot down, knee angles, twitches. `KKE_KERB_REPORT=1` prints the numbers only;
  `KKE_KERB_DUMP=1` prints every frame (feet, locks, hips).
- `tests/test_held_arm.cpp`: the hand's swing with nothing, 1 kg, 10 kg and 20 kg in both hands, and
  the hips' shift.
- `tests/test_gait.cpp`, `tests/test_stair_gait.cpp`: flat, slope and stairs.

Run them: `cd build/bin/tests && ./kke_tests --gtest_filter='KerbGait.*:HeldArm.*:Gait.*:StairGait.*'`.
