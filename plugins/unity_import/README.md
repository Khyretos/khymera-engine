# Unity import (the start of a plugin)

No longer a demo (G261, Kees 2026-12-01: it becomes a plugin later). It is still built (`bin/games/unity_import`) so
the code and its tests stay alive; the text below still calls it the demo.

Unity Asset Store packs as the engine reads them, in one world with four
places. Nothing here runs Unity code: models and clips come straight from
the FBX files (ufbx), and what the packs' Unity import settings and
materials say is read by our own tools into small JSON files beside them.
What only Unity can run (C# scripts, its shaders, scenes, prefab logic)
does not come over; where an idea is worth having, it is rebuilt in the
engine instead (RayFire's ideas went to the destruction work, for one).

- **Animations.** Pick a pack, a clip file and a clip. On the left the
  clip plays on the skeleton it was made for: the file's own mesh, or
  its bones as sticks when the file has none (most clip packs). A
  person's bones are orange, the rest grey. On the right our UAL
  mannequin plays the same clip through the engine's retargeting
  (`khy::matchBones`, `khy::retargetAnimations`, with rest matching on
  or off). The panel says how many of the mannequin's bones found a
  partner in the file and which were left at rest. An animal's clips
  play on its own skeleton only. 3ds Max Biped skeletons (`B_L_UpperArm`,
  `Bip001 L Forearm`) map too. A Mecanim clip file named
  `Name@Clip.fbx` takes its rest pose from `Name.fbx` beside it. The
  mannequin's feet stay as high above the pad as the clip's feet are
  (the pelvis is moved each frame), so a clip made on a taller or
  shorter body doesn't sink it into the floor. The CMU mocap clips show
  the title from the pack's own index file (`06_13 basketball -
  dribble`), when it has one.
- **Models.** Every model file of a pack, one on a turntable or the
  whole pack in rows. Textures come from the pack's own Unity materials
  (`khy-materials.json`, through `ModelLoadOptions::textureOverride`),
  so a model shows the texture Unity shows even when its FBX remembers
  some other path. The panel counts triangles, parts, size, bones, clips
  and where each material's texture came from. A rigged person also gets
  our UAL clips ("UAL ..." in the clip list) retargeted onto it.
- **Wildlife.** The animal packs' animals (polyperfect's Low Poly
  Animated Animals, MalberS' Poly Art forest animals) roam a meadow among
  the nature pack's trees, rocks and shrubs. Each one picks its idle,
  walk, run (or trot) and fly clips by name and wanders; it moves as fast
  as its clip travelled when it was made, so feet don't slide. Birds
  fly off now and then, circle and land again; farm birds stay on the
  ground. Pick an animal to follow it and play any of its clips
  (MalberS animals load the rest of their clip files then). A file that
  holds several looks of one animal (two bear bodies, a lion's manes,
  MalberS' "Magic" glow shell) shows one of each by default: "Skin"
  picks a look a Unity prefab gives the model, "Parts, set N" picks
  among the parts that are alternatives of each other. Spots, stripes
  and other overlays stay on their body. Parts bound to the skeleton in
  another pose than the body (spots, tusks) are moved onto it when the
  model loads, and faces a file winds the wrong way are turned round.
- **Effects.** The packs' particle systems, rebuilt as
  `khy::ParticleLibrary` effects by `tools/unity_store/unity_particles.py`.
  Each Unity system became the nearest kind our particles draw (smoke,
  spark, glow, flake, ring) with its colours, sizes, speeds, gravity and
  curves over life; a death sub-emitter became an `onDeath` effect. The
  panel lists, per system, what it became and why, and what was left out.

Start here to see whether a store pack is worth using in a game, to check
a clip on our skeleton before using it, or to see how much of an effect
pack our particles can rebuild.

## Run it

The packs are paid and never in the repository. Unpack them once
(no Unity needed) and write the sidecar files:

```bash
python3 tools/unity_store/unpack_unitypackage.py <folder of .unitypackage files> assets/unity-store
python3 tools/unity_store/unity_import.py assets/unity-store       # clip lists, controller graphs
python3 tools/unity_store/unity_materials.py assets/unity-store    # khy-materials.json per pack
python3 tools/unity_store/unity_particles.py assets/unity-store    # khy-effects.json per pack
cmake --build build --target unity_import
cd build/bin
KHY_UNITY_STORE_DIR=/path/to/assets/unity-store ./games/unity_import
```

An exported copy of this demo never holds the packs (they are licensed to whoever bought them): it starts, and a
card on screen says so. The export prints `needs packs` and the proof table notes it.

The demo finds `assets/unity-store` up from the working folder or the
executable, else `KHY_UNITY_STORE_DIR`, else `KHY_ASSETS_DIR/unity-store`.
Without any packs it opens with an empty world and a card that says where to put
them. The mannequin is `assets/animations/UAL1_Standard.fbx` (CC0, in the
repository).

How the packs come over as Unity shows them:

- **Scale**: a model's `.meta` `globalScale` (polyperfect's boar, pig and
  buffalo are 10) is applied on load.
- **One look per animal**: an animal file holding every look at once (six
  tusks, five antlers, grizzly and wild bear bodies, horns on and off, a
  "Magic" glow shell) shows the first of each set
  (`khy_unity::dropAlternativeParts`); the log says which parts it hid.
- **Colours**: `unity_materials.py` bakes `<pack>/khy-baked/<material>.png`
  for materials with no texture: MalberS' Color4x4 palette as a 4x4 grid
  (Color1 top left, row by row), a plain `_Color` as one colour. Its
  `parts` table gives each prefab part (a tusk beside the skin) its own.
  Run it with `--force` to redo packs written before.
- **Rigid parts on bones** (antlers, tusks parented to the head) follow
  their bone, and **clip files whose skeleton is plain nodes** (MalberS'
  3ds Max dummies) load their bones, so those animals move.
- **The mesh the prefab draws**: a polyperfect animal's prefab mostly
  draws `SKM_<Animal>_Rig.fbx`; the clips come from
  `SKM_<Animal>_Animations.fbx` beside it, whose own mesh can differ (the
  elephant's has other UVs: the prefab's texture turned whole faces black).
  The meadow draws the prefab's mesh with the clip file's clips when every
  bone the skin hangs on is in the clip file (`khy_unity::clipsFitMesh`);
  else the clip file's own mesh. How the clips play on it
  (`khy_unity::chooseClipBinding`, tasks 137d and 137e) is tried on 8
  frames of every clip, in this order, keeping the first that neither
  tears (an edge past x1.6 and 1.25 times what the clip file's own mesh
  does) nor drifts (off the bones the clip file's own mesh hangs on):
  Unity's way (each channel the clip keys, the rest the prefab's), the
  clip file's binds (when both meshes sit together at bind), turns only
  (the clip turns the bones, the prefab keeps its bone lengths below the
  hips), bone by bone. The log line ends with every way's numbers.
  Among colour variants of one model (Horse_Black, Horse_Brown,
  Horse_Grey), a dark one is picked last.
- **A material per material**: a prefab part with two materials (a tree's
  bark and leaves) gets no one texture for both; each material finds its
  own `.mat` as Unity does. A prefab variant (Elephant_Female) dresses its
  model in its own look, not the skin of another model in the folder.
- **Feet on the floor**: animals and both characters on the Animations
  stage stand on their lowest point of the clip's first frame.

The first visit to a model or animal reads its FBX (a big one takes a
second); the model cache keeps it, so the next run is quick. The meadow
fills in one animal a frame.

| Variable | Effect |
|---|---|
| `KHY_UNITY_STORE_DIR=<folder>` | where the unpacked packs are |
| `KHY_UNITY_AREA=animations\|models\|wildlife\|effects` (or 1-4) | the place to start in |
| `KHY_UNITY_PACK=<part of a name>` | the pack picked first in every place (the whole name wins, then a name that starts with it) |
| `KHY_UNITY_FILE=<part of a name>` | the file (Animations), model (Models) or effect (Effects) picked first |
| `KHY_UNITY_FOCUS=<n>` | follow the n-th animal of the meadow once it is in |
| `KHY_UNITY_ANIMAL=wolf,fox (malbers),...` | follow these animals one after another (a part of the panel's name: one that starts the name wins, so `deer` is the Deer, not the Reindeer), `KHY_UNITY_ANIMAL_EVERY` seconds each (6) |
| `KHY_UNITY_CLOSE=1` | a followed animal is framed at its head, close up, from outside the animal as it is posed (pictures; CloseUp.h; the log says which head bone and how far) |
| `KHY_UNITY_CLIP=death` | the picked animal plays the first of its clips whose name holds that, any case (task 137e) |
| `KHY_UNITY_ALONE=1` | with `KHY_UNITY_ANIMAL`, only the named animals come to the meadow, so pictures frame them and not a neighbour (task 137d) |
| `KHY_UNITY_ANIMALS=<n>` | at most this many animals (default 80) |
| `KHY_ANIMATIONS_DIR=<folder>` | where to look for `UAL1_Standard.fbx` |
| `KHY_UNITY_BROWSER=1` | open the file browser at the start |
| `KHY_UNITY_OPAQUE=0` | let a texture's alpha cut holes in materials Unity draws Opaque, as before task 137 (to compare) |
| `KHY_UNITY_TURN_FACES=0` | leave faces wound against the file's normals as they are |
| `KHY_UNITY_DRONE=1` | start in the drone camera |

`tools/unity_store/unity_probe.py <library> build/bin/tools/khy_model_info > report.txt`
writes a read-only report of what the packs hold and how our loader reads
them (Unity's import scale, FBX units, skins, bones, prefab scales,
materials): names and numbers only, so it can be shared without the packs.

## Controls

Every demo uses the same layout, the usual third-person one ([docs/INPUT.md, "Demo controls"](../../docs/INPUT.md#demo-controls)). The bar at the bottom of the screen says what each button does right now, with the picture of the button for the keyboard or the controller in your hands, and lights a button up while it is pressed. What they do here:

| What | Keyboard / mouse | Controller |
|---|---|---|
| Move the view | W A S D | left stick |
| Turn the camera | right-drag | right stick |
| Move faster | hold Shift | click the left stick |
| Camera closer / further | wheel | d-pad up / down |
| Next / previous place | Tab / ` (left of 1) | RB / LB |
| Next / previous clip, model, animal or effect | X or Q / Z | d-pad right / left |
| Next file or pack ([ goes back) | F | X |
| Play it again | left click | R2 |
| Browse files (tree) | E | Y (a quick press) |
| Drone camera on / off (the drone: left stick flies, right stick turns, Space / RT up, Ctrl / LT down, = / - speed) | V | click the right stick |
| Settings panel | F3 | View |
| Pause menu (Controls page: rebind, Reset) | Esc | Start |
| Controls bar big / small | H | - |

The demo hangs its own jobs on the shared actions in [UnityImportDemoModule.cpp](src/UnityImportDemoModule.cpp) through `khy::DemoControlsModule` (`onPress`, `items`, `scenes`, `prompt`); rebindings are saved next to the demo and the pause menu's Controls page has Reset.

The panel's first line always says which camera is on and how to fly it.
The orbit camera stays above the ground and out of rocks and trees (it comes closer instead).
| Settings and choices | F3, then the arrow keys, or click | View |

## What comes over and what doesn't

| Unity | Here |
|---|---|
| FBX meshes, skeletons, skins, takes | read as they are (ASCII FBX 6.1 too: the CMU mocap packs) |
| A model's clip splits (Idle, Walk, ... cut from one take by frame range) | `<file>.khy-clips.json` from its `.meta`, read by `loadModel` |
| Humanoid clips | retargeted by bone name onto any of our characters |
| Prefab material overrides (one model, several skins) | the "Skin" choice, from `looks` in `khy-materials.json` |
| Materials | the albedo texture each one shows (`khy-materials.json`), found the way Unity's importer finds it (the model's remap, a remap of a model beside it, a `.mat` named like it in `Materials` folders up the tree, the nearest one of that name); the rendering mode: an Opaque material's alpha cuts no holes (`alpha`). Unity's shaders, normal maps from the `.mat` and its colour tint are not read yet |
| Animator controllers | `<file>.khy-graph.json` (states, blend trees, transitions) for later use with `khy::AnimPlayer`; not played here |
| Particle systems in text prefabs | rebuilt as our effects; textures, flipbooks, mesh particles drawn as our kinds |
| Particle systems in binary prefabs (War FX) | not read yet |
| Scripts, scenes, shaders | not used: ideas are rebuilt in the engine |
