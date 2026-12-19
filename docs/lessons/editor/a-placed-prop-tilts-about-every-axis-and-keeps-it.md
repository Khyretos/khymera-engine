---
id: editor/a-placed-prop-tilts-about-every-axis-and-keeps-it
title: "A placed prop tilts about every axis and its scene keeps the tilt"
area: editor
kind: fix
status: queued
date: 2026-12-19
tasks: [G899]
tags: [editor, gizmo, rotate, scenes, usability]
what: "Models a script or the editor placed turned about the up axis only: a sign could not lean on a wall or a plank tip onto a step. Placements, scene files and .kkb bakes kept a yaw only, so any tilt was flattened on the next edit, and Move into Scene skipped tilted models and ramps."
why: "Tester usability log 19 Dec row 22."
how: "PlacedOverride, SceneObject and scene.fbs gain pitch and roll (Ry * Rx * Rz, as a prefab part; left out when 0). The gizmo allows all rings; the Inspector shows Rotation (pitch, yaw, roll). Bake format 4."
purpose: "Props can be posed as in real streets, and a saved tilt comes back the same."
proof: [engine/src/EditorEdits.cpp, engine/src/SceneFile.cpp, tests/test_editor_edits.cpp]
source: "EDITOR, tester usability log 19 Dec"
---

## How to check it

proof-recipe.md "Tilting props (row 22)". Tests EditorEdits.ATiltedPlacementComesApartAndBackTogether,
EditorEdits.AScriptBoxBecomesACubeCopyStandingWhereTheBoxStood, SceneFile.TheEditorsNameGroupTintAndHiddenRoundTrip,
SceneBake.EveryFieldSurvives.
