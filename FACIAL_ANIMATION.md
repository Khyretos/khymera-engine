# Blend shapes and facial animation

ENG-F25. A face is a mesh whose shape changes: a smile, a blink, a jaw that drops, a mouth for each vowel. Those
are **blend shapes** (glTF calls them morph targets): each is a list of offsets from the rest shape, and at weight
`w` the mesh is `rest + w * offset`, summed over the targets. The engine reads them from glTF, applies them before
skinning (so a face morphs and moves with its bones), and `khy::FaceRig` turns "happy", "say this" and "blink" into weights.

## Blend shapes

A `.glb`/`.gltf` with morph targets loads them with their names (`mesh.extras.targetNames`, which Blender writes) and
default weights (`khy::ModelMesh::morphs`, `morphWeights`; `khy/ModelAsset.h`). They are kept sparse, only the vertices a target moves.

```lua
local head = models.spawn(models.load("my_character"), {pos = {0, 0, 0}})
face.morphs(head)                        -- {"jawOpen", "mouthSmileLeft", "eyeBlinkLeft", ...}: the model's own names
face.morph(head, "jawOpen", 0.6)         -- one blend shape by name; any spelling ("jaw_open", "JawOpen")
```

In C++: `ModelModule::setMorphWeight(instance, "jawOpen", 0.6f)`, `setMorphWeights(instance, {{"jawOpen", 0.6f}})`,
`morphNames(instance)`. One name moves every mesh part that has it (the head, the eyes and the teeth each carry "blink" or "jawOpen").
A weight can go past 1 (to exaggerate) or below 0.

How it is drawn: each skinned part with a weight not zero gets its own bind-pose vertices (the rest shape plus the targets, normals
corrected), uploaded when the weights change, and the skinning pass reads those instead of the model's shared ones. The CPU skinning
path does the same maths on the CPU; the two give the same picture. A face at rest costs nothing.
`tools/morph_test_model.py` writes a small skinned glTF with morph targets to try it on.

## Blend shapes animated in a clip

A glTF animation with a `weights` channel moves blend shapes over time (Blender's shape key animation exports one). The loader reads it into the clip (`ModelAnimation::morphNames`, `morphFrames`, sampled at the clip's rate), and playing the clip, with `models.play` or the animation player, sets the weights by target name, blended by the state's weight. Clip states inside a mixer do not set weights. On a model with a face rig (`face.*`) the clip's weights are added to the rig's (G893). When the clip stops carrying weights the face goes back to rest (or to the rig's face).

## Facial animation: `face.*` and `khy::FaceRig`

```lua
face.expressions(head)                   -- {"happy", "blink", "aa", ...}: what this model can do
face.expression(head, "happy", 0.8)      -- eases to it; true, or false when the model cannot do it
face.expression(head, "neutral")         -- every emotion back to rest
face.say(head, "Welcome to the village.", 3.0)   -- the mouth moves through the vowels of the text for 3 seconds
face.level(head, 0.7)                    -- or follow a voice's loudness, 0..1 (every frame while it talks)
face.blink(head); face.autoBlink(head, false)
face.clear(head)
```

Expressions: `happy angry sad surprised relaxed blink blinkLeft blinkRight`, and the mouth shapes (visemes)
`aa ih ou ee oh sil`. Faces name their shapes in a few different ways, so each expression is a list of recipes tried in
order, and the first one the model has all the shapes for is used:

| Expression | Tried in order |
|---|---|
| `happy` | `happy` (VRM), `joy`, `Fcl_ALL_Joy` (VRoid), `mouthSmileLeft` + `mouthSmileRight` + `cheekSquint` (Apple ARKit), `smile` |
| `blink` | `blink`, `eyeBlinkLeft` + `eyeBlinkRight`, `Fcl_EYE_Close`, `eyesClosed`, `eyeClose` |
| `aa` `ih` `ou` `ee` `oh` | the VRM names, `viseme_aa` ... (Oculus, Ready Player Me), `Fcl_MTH_A` ... (VRoid), or the ARKit mouth shapes (`jawOpen`, `mouthPucker`, `mouthFunnel`...) |
| `angry` `sad` `surprised` `relaxed` | the VRM names, VRoid's `Fcl_ALL_*`, or the ARKit brow, eye and mouth shapes |

Names match ignoring case and `_`, `-`, space. `face.expressions()` says what a model ended up with.

The rig eases every expression (emotions in about a quarter of a second, mouth shapes and blinks faster), blinks by
itself every two to six seconds unless the eyes are held shut, and never lets a morph past 1 when two expressions
share one. `face.say` builds its mouth movement from the vowels of the text spread over the time you give (a, e, i, o, u and
the accented vowels open the mouth, m b p and pauses close it): it reads as speech beside a subtitle (`subtitles.say` with the same text and
the same number of seconds). For exact sync, give `FaceRig::say` your own keys. Once a model has a face rig, the rig owns its
weights: use `face.morph`, not `models`-level calls.

In C++: `models->face(instance).setExpression("happy", 0.8f)`; `FaceRig` itself (`khy/FaceRig.h`) is pure logic you can test or
drive without a model.

## Face capture (G893)

A recorded face moved onto a character: `khy/FaceCapture.h`, Lua `models.faceClip`, and the editor's
**Face capture** panel (Animation view). The engine only reads takes. A capture tool on a PC writes them;
nothing runs in the cloud or in the game. Design note: `hardtasks-g893-face-capture-design.md` in the
project files.

1. **The take** (`*.face.csv`): one line per frame, columns by name. They can be:
   - the 68 OpenXR face shapes (`XR_ANDROID_face_tracking`'s order and names, camelCase: `browLowererL` ..
     `tongueDown`, `khy::faceShapeNames()`);
   - Apple ARKit / MediaPipe names (`jawOpen`, `eyeBlinkLeft`, ...), which become the OpenXR shapes
     (`khy::addArkitShape`);
   - optionally `time` and `confLower`/`confUpperL`/`confUpperR`.

   First line: `# khy face take 1, rate 30, source mediapipe`. Frames under 0.3 confidence keep their
   region's last good weights. MediaPipe scores a shut eye only 0.76-0.86 (a real face, G893), so its
   `eyeBlinkLeft`/`eyeBlinkRight` are spread when read: 0.2 and under is open, 0.65 and over is shut.
2. **The table** (`*.face-retarget.json`): rows `{from: OpenXR shape, to: the character's morph, scale}`.
   A morph gets the sum of its rows, clamped to 0..1.
   - `guessFaceRetarget` fills it from the character's morph names. It tries the OpenXR name, then ARKit
     (a two-to-one shape such as `browInnerUp` takes half of each side), then VRoid/VRM/viseme names.
   - `mirror` swaps left and right.
   - `smoothing` (seconds) evens out capture jitter, forwards then back, so the clip doesn't lag. The
     morphs a blink drives are smoothed a quarter as long, so a quick blink still shuts the eyes.
3. **The clip**: `faceClip(take, table, model, name)`. Its `morphFrames` are the character's weights, and
   its bones hold the rest pose. It plays like a glTF weights clip (`ModelModule::clipMorphs`).
   - Play it on a layer above the body's, so the body keeps moving.
   - Saved as `anim/<name>.face.csv` (`# khy face clip 1`, the morph names as columns). `models.faceClip`
     reads a take or a saved clip.

```lua
local girl = models.load("assets/anime/HairSample_Female.vrm")
local talk = models.faceClip(girl, "anim/hello.face.csv")              -- a take: table guessed
local talk2 = models.faceClip(girl, "anim/hello.face.csv", "hello", "anim/hello.face-retarget.json")
```

The panel:
- pick a character with blend shapes;
- open a take (and its table, if one was saved);
- set each of the 68 shapes' morph and scale (one undo step per change), and Mirror and Smoothing;
- scrub or play the take on the character;
- Save table, and Save clip (writes the clip and adds it to the model at once).

The shapes a character can't show are listed.

Our bodies: the UBC (Quaternius) FBX has no blend shapes [theory: no BlendShape node in the file]. Of the
repo's models, only the VRoid samples (`assets/anime/HairSample_*.vrm`, `Fcl_*` names) have them. A UBC or
Synty face needs its shapes made first (a separate art row).

Capture tool (PC, offline): `tools/face/capture_face.py`. It scores each frame of a video or a webcam with
**MediaPipe Face Landmarker** (Apache 2.0, about 4 MB, CPU, real time) and writes a take with 51 of ARKit's 52 names (no tongueOut),
the frame times and confidence (0 on a frame with no face, so the engine holds the last face there).

```sh
pip install mediapipe opencv-python
python3 tools/face/capture_face.py --fetch                          # the model, once, to ~/.cache/khymera/
python3 tools/face/capture_face.py talk.mp4 -o games/<game>/anim/talk.face.csv
python3 tools/face/capture_face.py webcam --seconds 10 --preview -o games/<game>/anim/hello.face.csv
python3 tools/face/capture_face.py --selftest -o /tmp/test.face.csv # a made-up 3 s take: no camera, no mediapipe
```

`tools/capture/record.py face --name hello --game games/<game>` records from the webcam (mirrored preview, a 3 s
countdown) and runs this on the recording; `all` also writes the body clip (docs/MOVEMENT.md "Recording yourself").

MediaPipe has no tongue shapes, so the 4 OpenXR tongue shapes, `tongueOut`, `cheekSuck` and `lipTightener` stay 0.

To see a take on a face without opening the editor, `tools/face/film_face_take.py` plays it with `models.faceClip` on the VRoid
sample in a Blank project, with the camera on her head, and makes a film (with `--video`, the video beside her face). It fails
when her mouth looks the same at the take's most open and most closed jaw. No webcam is needed: any recorded clip of one face,
seen from the front, works.

```sh
python3 tools/face/film_face_take.py --video talk.mp4 --bin <a throwaway copy of build/bin> --out /tmp/face   # side-by-side.mp4
python3 tools/face/film_face_take.py --selftest --bin <...> --out /tmp/face                                  # no video, no mediapipe
```

A character with a face rig (any `face.*` call: expressions, blinks, lip sync) shows a face clip too: the clip's weights
are added to the rig's. VRoid files name their shapes with the mesh and material first (`Face.M_F00_000_00_Fcl_MTH_A`); the
guessed table reads the `Fcl_` part, as the face rig does. A smile drives VRoid's `Fcl_MTH_Fun`, the closed-lip
smile; `Fcl_MTH_Joy` opens the mouth wider than `Fcl_MTH_A`, so it is used only on a rig without Fun.

The offline, fuller model is **Google GNM Prediction** (Apache 2.0, a few GB, GPU recommended, video only). Its
fitter (`gnm/prediction/examples/fit_gnm_to_video.py`) fits a head to each frame. Save its per-frame expressions
(383 numbers a frame) as a `.npy`, and `--model gnm --expressions fit.npy --rate 30` runs GNM's OpenXR mapper and
writes the 68 OpenXR shapes, tongue included. [theory: the mapper's call is from its model card; the fitter's
expression output is still to be found in that script on the PC.]

## Not done

- Blend shape weights animated inside a clip (glTF animation channels of type `weights`) are not read yet: drive them
  from `face.*` or Lua.
- VRM files' own expression presets (`blendShapeMaster`) are not read: the VRM loader is in the anime-style work that is not
  merged yet; its presets map onto the recipes above by name.
- Static (unskinned) meshes with morph targets are read but not morphed on screen; give the mesh a one-bone skin.
- Eye look (looking at a target with the eyes) and tongue shapes from FaceRig (a face capture take carries both).
- A mesh the loader had to flat-shade (no normals in the file) drops its morph targets.
