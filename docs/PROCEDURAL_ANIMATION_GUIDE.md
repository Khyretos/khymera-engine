# Procedural animation: a hands-on guide

For Kees, and anyone who wants to change how the bodies move. This page covers the work we have done,
where each piece lives, how to change it, and how to check what you changed. The full reference is
[PROCEDURAL_ANIMATION.md](PROCEDURAL_ANIMATION.md), and the layer order and rules are in
[engine/src/animation/procedural/README.md](../engine/src/animation/procedural/README.md).

## 1. The idea in one paragraph

A clip (Idle, Walk, Jog, a jump) plays first. Procedural layers then change that pose every frame,
in a fixed order:
- the feet go onto the real ground and stay put while they stand;
- the hips turn before the legs, and stay over the standing foot;
- the hands hold their grips, and the arms come down in the air;
- the back bends under a low roof.

Each layer is a small C++ function with a `Settings` struct of named numbers. The animation rules
always hold:
- the hips over the support foot;
- the centre of mass over the feet;
- no impossible joint angles;
- a held item steady in the hand.

The motion verifier checks those rules on every frame.

### This is the engine's reference animation set

These procedural layers are the animation set every game starts from. The blocks in
`engine/src/animation/procedural` belong to the engine, and the starter player
(`games/template/animation`) puts them together: walking and stairs, jumps, vault, climbing, hanging,
crouching and crawling, a narrow gap, balancing on a beam, reaching, picking up and holding. A new game
copies that player and keeps its layers; a fix to how a body moves goes into the shared code, so every
game gets it. Not part of the starter player yet: falling over and getting up, which
`khy::PoweredRagdoll` does for other characters (the `ragdoll` Lua table, the fighting games).

## 2. Where each one lives

| What you see | Code | The numbers to change |
|---|---|---|
| Walking, planted feet, stairs and kerbs | `engine/src/animation/procedural/CharacterIk.cpp`, `FootPlacer.cpp`, `StairGait.cpp` | `CharacterIk::Settings` (`engine/include/khy/CharacterIk.h`): `footLock`, `feet`, `tall`, `turn`. A game sets them in `games/<game>/animation/PlayerBody.cpp` (`setWeight`) |
| Fast spin: hips first, then the feet step round (G119) | `CharacterIk.cpp` (`turnTo` and the foot lock) | `footLock.turnStep` (25 degrees before a foot steps round), `turn.overFeet` (30 degrees of hips over the feet at most; 40 until G272), `turn.standingSpeed` (300 degrees per second); walking: `footLock.crossRelease` (10 cm) and `footLock.stepAround` (5 cm) keep a held foot from ending under the other leg |
| Arms in the air during a jump (G108) | `engine/src/animation/procedural/JumpArms.cpp` | `downDegrees` (52) in the `lowerArmsInAir` call in `PlayerBody.cpp` |
| Jump wind-up and landing (task 241) | the game's `PlayerBody.cpp` and `khy::Locomotion` | The principles to follow (from GMB Fitness, gmb.io/jump): the jump-principles note in the project files |
| Getting up after a ragdoll | `engine/include/khy/PoweredRagdoll.h` | `getUpLean`, `getUpStagger`, `getUpBaseWait` |
| Holding things, a hand on a grip | `HeldArm.cpp`, `khy/TwoHandBody.h` | In the editor: the grab point's **Finger room** (see section 3) |
| Sledgehammer swing (Kreative Destruction) | `games/template/animation/PlayerBody.cpp` (the shared player, khy_player) | The swing's settings in that file |
| Ducking and crouching under a low gap (G120, work in progress) | `engine/src/animation/procedural/LowGap.cpp` | `LowGapSettings` (`khy/LowGap.h`): the ray heights, `standRoom`, `duckRoom`, `crouchRoom` |
| Crawling on hands and knees | `games/<game>/animation/PlayerCrawl.cpp` | `Crawl::Settings`: `stride`, `stance`, `minHipHeight` |

Every fix also has a lesson that says why it was made and which numbers worked. Before you change
how something moves, search the lessons:

```fish
python3 tools/lessons/lessons.py find spin feet
```

## 3. What you can change in the editor without code

- **Finger room on a grab point.** Pick the model, open its grab points, and set **Finger room** to
  between 0 and 20 mm. The ghost hand shows the change at once. It is saved in `interactions.json`.
- **Clips.** In the Clip Viewer you can trim a clip, add notes, fix bones and set joint limits per
  project. These are saved in `editor_animation.json` and play live.
- **Watching the body.** In the Animation panel you see each layer, its states and their weights. A
  layer's weight bar can be dragged.
- **Check motion.** The beaker button in the Animation toolbar checks every frame while you play (see
  section 5).

The procedural numbers in section 2 are C++ settings. They do not have sliders yet.

## 4. Changing or adding a layer in C++

1. Open the game in the editor from the launcher. Open the game's
   `animation/PlayerBody.cpp` in the Code view.
2. Find the line for the layer you want. For example, search for `lowerArmsInAir` or for
   `m_ik.settings()`. Change a number.
3. Press **Build** in the launcher (C++ needs a build; Lua never does), then **Open** to play.
4. To add your own layer, copy `JumpArms.cpp` as a model. It is a short file, and it is the pattern
   every layer follows:
   1. Take the pose.
   2. Work out a turn for one bone in model space.
   3. Apply that turn with `updateModelBelow`, so the bones below it follow.

   On any model that a script animates, you can run a layer every frame with
   `ModelModule::setPoseModifier` (example in PROCEDURAL_ANIMATION.md, *On any model*).
5. Add a test next to the closest existing one, such as `AnimRig.TheJumpClipsArmsComeDownInTheAir`
   in `tests/test_anim_rig.cpp`. Then run it:

```fish
./khy build khy_tests
./khy test 'AnimRig.*'
```

From Lua, the starter player and every game copied from it have these calls:
- `player.verifyMotion(true)` and `player.motionReport()`;
- `player.crouch`, `player.jump` and `player.hold` (see the lua-scripting skill).

## 5. Testing what you changed

- **In the editor:** turn on the beaker (Check motion), then walk, spin, jump, carry and swing. The
  box under the toolbar shows PASS or FAIL. For each body part it lists the worst amount and the
  setting to tune.
- **Headless, a whole game:**

```fish
./khy verify starter_game --frames 900 --keys 'w shift'
./khy verify scenarios
```

  The second command runs the engine's own scenarios: a kerb, a run start, a carry and stairs.
- **The movement tests** (about 280; they take a few minutes):

```fish
./khy test 'AnimationWeight.*:MotionVerifier.*:CharacterIk.*:PlayerCrawl.*'
```

- **A fast spin, frame by frame:** `env KHY_DBG_SPIN=1 ./khy test 'AnimationWeight.AFastSpin*'`
  prints the hips, the feet and the twist on every frame.
- **Logs while you play:** pass a switch with `--env`, for example
  `./khy run kreative_destruction --env KHY_SWING_LOG=1`. The switches:

  | Switch | What it logs |
  |---|---|
  | `KHY_SWING_LOG=1` | Each hand's drift on the sledgehammer handle, and the drawn wrists |
  | `KHY_POSTURE_LOG=1` | Each switch between standing, ducking, crouching and crawling |
  | `KHY_VERIFY_MOTION=1` | The verifier, for any run |
  | `KHY_VERIFY_DUMP=1` or `2` | The verifier's frames: `1` every frame that broke a rule, `2` every frame |

- **Scenario scripts:** Kreative Destruction's swing scenarios (11 of them: chest, head, waist and
  knee height, close, far, overhead and others) run each swing through the verifier and a pose check.
  They print `TEST scenario N ...: PASS` or `FAIL` in the log. This is the model for testing a new
  move: 5 to 10 situations, each one checked by the verifier (KD's TASKS.md, B7).
- **Look at it.** A number passing is not proof. Film it, or take pictures with `./khy run
  <game> --shots 60,240`, and look at the frames before you call it done (rule R8).
- **Only the frames worth a look (G531).** A long film hides a few bad moments. With the run's log
  (`KHY_VERIFY_MOTION=1`) and its numbered shots, `python3 tools/animation/frames_worth_a_look.py
  run.log out/ --frames shots/` groups the verifier's lines into moments (a hand inside the body, a sole
  under the floor, a foot floating or half off an edge, crossed legs, a limb through a wall ...), keeps
  the 12 worst and copies the worst frame of each, with `out/index.md` saying when, what and by how much.
  `--film run.mp4` cuts the pictures from a film instead; `--soft` adds twitches, floating feet and toe
  tips. The stairs proof (`tools/anim_weight/stairs_proof.sh`) writes them to `stairs-proof-<run>/look/`.

## 6. A first exercise

Make the arms come down further in the air:

1. Open `games/template/animation/PlayerBody.cpp`.
2. Change `khy::lowerArmsInAir(m_rig, pose, m_airArms)` to
   `khy::lowerArmsInAir(m_rig, pose, m_airArms, 70.0f)`.
3. Build, play, jump, and watch the arms.
4. Run `./khy test 'AnimRig.TheJumpClips*'`. The test still passes, because it only asks for at
   least 45 degrees.
5. Turn on the beaker and jump a few times. Check that nothing goes inside the body.
