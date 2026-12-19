# Khymera Retarget Proof

One clip each from UAL2, Mixamo and Mesh2Motion, played on the Vitruvian body and the Synty mannequin side by side, through
`khy::retargetBySlots` (both rigs mapped to the humanoid slots by name, then by shape). Made so a screen recording shows the
auto-mapper working on real clips (task 46d-0).

- Rows: one per clip pack found. Columns: the pack's own rig (the reference), the Vitruvian body, the Synty mannequin.
- The panel lists, per figure, how many bones were paired and how many slots the names and the shape placed.
- A pack or body that is not on the machine is left out and listed under "Not found".

Where it looks: `assets/animations/UAL2.fbx`, folders `assets/animations/mixamo` and `assets/animations/mesh2motion`,
`assets/animations/synty`, `assets/bodies/vitruvian_voluptuous.glb`. Or set `KHY_PROOF_UAL2`, `KHY_PROOF_MIXAMO`, `KHY_PROOF_M2M`
(a clip file each), `KHY_PROOF_VITRUVIAN`, `KHY_PROOF_SYNTY` (a body file each); `KHY_PROOF_CLIP` picks a clip by part of its name
(default: a walk).

Run: `cd build/bin && ./khy demo retarget_proof` (`KHY_ASSETS_DIR=~/Synty` too when the packs are kept elsewhere).

## The animation tools (beside the rows)

16 m to the right of the rows stands what was the animation demo (G253 folded it in here). The panel's **Animation tools**
section has a button to go there and one to come back; `KHY_ANIM_AT=1` starts there.

- **A mannequin you steer** while it keeps facing the way the camera
  looks. One 2D blend space (`khy::BlendSpace2D`) over idle, a walk in
  eight directions and a forward jog picks the clips from its velocity
  in its own frame; the panel shows each clip's weight live.
- **Two copies of it modelled in an A-pose** (arms 45 degrees down)
  that copy its pose every frame (`khy::PoseRetarget`). The left one has
  rest matching off: its arms stay 45 degrees low in every pose. The
  right one has it on: it moves exactly like the mannequin.
- **Two tentacles** that reach for the mannequin's head when it comes
  near, and sway about when it doesn't: FABRIK (green, no limits) and CCD
  with a bend limit per joint and damping (purple). Joints bent past the
  limit turn red.

![The rest pose: the mannequin, the A-pose copy without rest matching (arms down) and with it (arms out), and the two tentacles](../../docs/images/anim_demo.png)

While you are there the move stick walks the mannequin and the camera follows it:

| What | Keyboard / mouse | Controller |
|---|---|---|
| Walk the mannequin (the camera follows) | W A S D | left stick |
| Turn the camera | right-drag | right stick |
| Camera closer / further | wheel | d-pad up / down |
| Settings panel | F3 | View |
| Pause menu (Controls page: rebind, Reset) | Esc | Start |
| Controls bar big / small | H | - |

| Variable | Effect |
|---|---|
| `KHY_ANIM_AT=1` | start at the animation tools instead of the rows |
| `KHY_ANIM_MOVE=x,y` | hold the move stick there (x right, y forward, -1 to 1): for checks without a controller |
| `KHY_ANIM_CIRCLE=<s>` | turn that stick round once every `<s>` seconds, through every direction of the blend space |
| `KHY_ANIM_REST=1` | start with "Show the rest pose" on |
| `KHY_ANIM_MIRROR=1` | start with the polished floor (with `KHY_REFLECTIONS=screen`, `khy` or `classic` it reflects the scene) |
| `KHY_ANIM_GLASS=1` | start with the glass block in front of the tentacles (with reflections on it bends what is behind it; `KHY_REFRACTIONS=0` to compare) |
| `KHY_ANIM_LIGHTS=n` | start with n small coloured lamps over the floor, the many lights past the 16 key ones (clustered; `KHY_CLUSTERS=0` walks them all, to compare; try `KHY_MOOD=night`) |
| `KHY_ANIM_VIEW=d,p,y` | start the camera `d` metres away at pitch `p` and yaw `y` (radians) |
| `KHY_ANIMATIONS_DIR=<folder>` | where to look for `UAL1_Standard.fbx` and `UAL2.fbx` |
| `KHY_SKIP_INTRO=1` | skip the logo intro (engine-wide) |

The panel has the live blend weights, "Show the rest pose", and the tentacles' bend limit (8 to 60 degrees a joint) and
damping (1 to 30 degrees a pass).

### How it works

[AnimDemoModule.cpp](animation/AnimDemoModule.cpp):

- `loadCharacters()` loads UAL1, adds UAL2's clips to the same skeleton
  (`khy::appendClipsByBoneName`), and spawns the mannequin. `aPoseOf()`
  makes the A-pose copies: the same model with each upper arm turned 45
  degrees down at rest. The skin keeps its T-pose binding, so drawn at
  rest the arms hang down, as an A-pose character's do. Two
  `khy::PoseRetarget`s copy the mannequin onto it, `matchRest` off and on.
- `buildBlendSpace()` lays the clips out by velocity in the character's
  own frame (x = right, y = forward, m/s): idle at the middle, the walk
  round it at 1.5 m/s every 45 degrees, the jog at 3.5 m/s ahead. The
  gradient band weights (polar: direction as an angle, speed as a
  length) change smoothly as the stick turns, so there is no pop
  between "strafe left" and "walk forward", and all weighted clips play
  at one shared phase so the feet never slide.
- `steer()` turns the stick into a velocity relative to the camera
  (running only ahead, walking sideways and back, the clips UAL has) and
  gives the blend space that velocity in the mannequin's frame.
- `reach()` runs `khy::fabrikPoints` on one tentacle and
  `khy::ccdPoints` with `maxBendDegrees` and `maxStepDegrees` on the
  other, and measures the sharpest bend of each the same way.
