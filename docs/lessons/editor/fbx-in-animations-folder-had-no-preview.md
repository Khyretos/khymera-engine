---
id: editor/fbx-in-animations-folder-had-no-preview
title: "An FBX in an animations folder showed no model when picked"
area: editor
kind: fix
status: queued
date: 2026-12-12
tasks: [G547]
tags: [editor, assets, inspector, fbx]
kees: "I select a UAL2 FBX and it still says no model picked."
what: "Picking a UAL FBX in Project gave the Inspector only a table of meshes and bones, no picture, and the Asset panel kept saying No model picked; double-click found nothing in the Asset studio."
why: "A model file under an animations/ folder counts as an animation, and the Inspector drew a preview only for models. The Asset panel only listened to the asset list, never to Project."
how: "A model-format file (FBX, glTF) of either kind turns in the Inspector's preview and on its tile; a file picked in Project is the Asset panel's model too, turning there (an animation file is shown, not placed)."
purpose: "Whatever model file is picked, the editor shows the model itself."
---
Proof: the CB editor with UAL2_Starter_RM.fbx in assets/animations, before and after on the same base.
