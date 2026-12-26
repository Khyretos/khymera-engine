---
id: editor/a-snapped-ring-turn-counts-from-zero-at-the-click
title: "A snapped ring turn counts from exactly zero at the click"
area: editor
kind: fix
status: queued
date: 2026-12-21
tasks: [G985]
tags: [editor, gizmo, rotate, snap, imguizmo]
what: "A 90 degree turn on the screen ring with 15 degree snapping (Flat top view) showed 89.97 and saved yaw 89.9657, not 90. How far off it was depended on where the ring was clicked."
why: "Phone thread, G901-a on 20392d736 (20 Dec): the lean was gone, but a snapped turn must land on the step exactly."
how: "At the click, ImGuizmo's HandleRotation set the angle origin with ComputeAngleOnPlan. That is the acosf of the click's direction against itself, and a dot product a few float steps under 1 gives up to about 0.035 degrees, not 0. The snap counts the total from that origin. The vendored copy now sets the origin to 0 at the click (marked Khymera, KHY_VENDORED.md, third change). Test EditorUi.AScreenRingTurnSnappedTo15DegreesLandsOn90Exactly drags the screen ring headless from 19 places. Before the fix, 4 of them gave 89.9802, 90.0280, 89.9721 and 89.9802; now all are within 0.00002 degrees of 90."
purpose: "A snap promises a round number: it has to give exactly that number, not one that only looks round."
proof: [third_party/imguizmo/ImGuizmo.cpp, engine/src/backends/imgui/test_editor_ui.cpp]
source: "EDITOR, proof-run finding 20 Dec"
---

## How to check it

Scratch copy on the shadow desktop: place a Synty piece, Flat top view, turn tool, snapping on (15 degrees), and turn it 90 degrees on the white screen ring. Rotation reads 0.00, 90.00, 0.00 and the saved entry says "yaw": 90. Do it again, clicking the ring at another spot: still 90. Not run here.

## The lesson

The angle between a direction and itself is 0: set it, don't measure it, because acos near 1 is where float rounding is worst.
