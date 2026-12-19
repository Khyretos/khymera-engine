---
id: editor/a-group-line-counts-every-kind-and-the-camera-aims-at-a-spot
title: "A group's line counts every kind it holds; editor.camera can aim at a spot"
area: editor
kind: fix
status: queued
date: 2026-12-19
tasks: [G899]
tags: [editor, groups, camera, proof, live-link]
what: "BUILD's live-link proof on 5f6dd2289: a group of a model and two lamps read 'Group 1 model', and a terrain cut hole could not be framed because editor.camera only took yaw and pitch."
why: "BUILD proof-1e-47-5f6dd2289 rows 47-A and 47-C3."
how: "groupContentsText (EditorEdits.h) counts models and lights from groupMembers; editor.camera{pos=, look=} stands at pos looking at the point (FlyCamera::lookFrom) and returns look as a 4th value."
purpose: "The Inspector says what a group really holds, and a proof run can frame any spot without clicks."
proof: [engine/src/EditorEdits.cpp, engine/src/EditorView.cpp, tests/test_editor_edits.cpp, tests/test_editor_view.cpp]
source: "EDITOR, BUILD proof 19 Dec"
---

## How to check it

proof-recipe.md "Group line and editor.camera look (BUILD 47-A, 47-C3)".
