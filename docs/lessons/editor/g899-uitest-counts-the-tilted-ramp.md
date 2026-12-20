---
id: editor/g899-uitest-counts-the-tilted-ramp
title: "The G899 uitest counts the tilted ramp among the boxes moved into the scene"
area: editor
kind: fix
status: queued
date: 2026-12-20
tasks: [G899]
tags: [editor, uitest, move-into-scene]
what: "BUILD's uitest round on c53eef97d read \"Moved 3 model(s) and 4 box(es)\" where the G899 check wanted 3 boxes."
why: "BUILD uitest round 1 on c53eef97d, 20 Dec (SEEN)."
how: "The check was written when Move into Scene left tilted boxes with their script. Row 22 (d2185088b) made boxCopyPlacement keep a box's tilt, so the street's 15-degree ramp now moves in too: 4 boxes is right. The check (tools/editor/uitest/proof_1206.py) now wants 3 models and 4 boxes, and 4 removedBodies after Ctrl+S; the moved torch still stays with the script."
purpose: "A proof check follows what the code is meant to do now, so a pass means the feature works."
proof: [tools/editor/uitest/proof_1206.py]
source: "EDITOR, proof-failure fix 20 Dec"
---

## How to check it

tools/editor/uitest/run.sh proof OUT with UITEST_ARGS="--only G899": the log line reads "Moved 3 model(s) and 4 box(es)", editor_placed.json has 3 bakedModels and 4 removedBodies, and the ramp stands tilted where it stood. Not run here.

## The lesson

When a change widens what a feature takes in, look for the proof checks that counted the old limit and move them with it.
