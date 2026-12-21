---
id: animation/a-face-rig-and-a-face-clip-both-show
title: "A character with a face rig shows a face clip's blend shapes too"
area: animation
kind: fix
status: queued
date: 2026-12-21
tasks: [G893]
tags: [animation, face, capture, blendshapes, facerig]
what: "ModelModule::clipMorphs returned at once when the instance had a FaceRig ('the face rig owns the weights'). Any face.* call (expressions, blinks, lip sync, autoBlink) made a face capture clip, or any clip with weights, do nothing on screen."
why: "G893: the take played on the VRoid sample after face.autoBlink and her mouth never opened (pictures the same at jaw 0 and 1)."
how: "clipMorphs now adds the rig's weights to the clip's (each clamped at 1) and sets them; the face update only sets the rig's weights itself while no clip has weights. When the clip's weights end the rig's are put back."
purpose: "A recorded face and the game's own expressions can play on one character."
proof: [engine/src/modules/ModelModule.cpp, tools/face/film_face_take.py]
source: "EDITOR, G893 round 2, 21 Dec"
---

## How to check it

`python3 tools/face/film_face_take.py --selftest --bin <copy of bin> --out <dir>` prints that her mouth at the most open jaw differs from the most closed (about 4 here; 0 before) and face.mp4 shows the jaw opening and closing, a blink at 1 s and a smile at the end. Not a unit test: ModelModule's update needs a running game.

## The lesson

When two systems write the same output, decide how they mix; a silent "this one owns it" hides the other one completely.
