---
id: editor/zoom-follows-what-you-look-at
title: The editor camera zooms by the real distance, and F works anywhere
area: editor
kind: fix
status: merged
date: 2026-11-15
tasks: [158]
tags: [editor, camera, zoom, wheel, dolly, focus, frame, F key, far plane, console, copy, scene tree]
what: Zoomed far out, the wheel barely moved the camera back in (it felt stuck); F only framed the pick while the mouse was over the scene view; the console was hard to read and its lines could not be copied; a pick from the scene did not put its row in the middle of the tree; the top level's guide line ran through its children's arrows and dashes ended at different gaps before icons.
why: "Kees: when zoomed far away the camera becomes unresponsive and I cannot zoom in properly; F does not always work."
how: Each wheel step first measures the distance to what the middle of the view looks at (a surface, else the ground plane) and moves a share of that, so steps grow and shrink with the real distance. The focus cap went from 500 m to 20 km and the far plane grows with it (up to 40 km). F is read before the mouse-over-view check. The console is near black and solid; click, Shift+click, Ctrl+A pick lines, Ctrl+C or right-click copies. The tree scrolls a picked row to its middle; guide lines start under each group's arrow (none at the top level) and every dash ends 0.15 font sizes before the child's arrow or where its icon really starts.
purpose: A camera that never feels stuck at any distance, a frame key that always answers, a console you can copy from.
settings:
  - name: FlyCamera::kMaxFocus
    default: 20000 m
    range: metres
    does: the furthest the wheel's pivot can be; the old 500 m cap was the stall
  - name: free camera far plane
    default: "max(game far, min(focus*4 + |position|/2, 40000))"
    range: metres
    does: keeps the level drawn while zoomed far out
  - name: console background
    default: "sRGB 0.024, 0.022, 0.034"
    range: colour
    does: the Output well, solid and near black in every theme
proof: [showcase/editor/task158-4/]
---

## What happened

The wheel dolly moved the camera by a share of `focus`, the distance to the
point it orbits. `focus` was capped at 500 m, but the camera kept moving out
(free fly, framing a big level), so far away each step in was a share of 500 m
of a much larger distance: it looked stuck. F was handled in the scene view's
key code, which ran only with the mouse over the view.

## The fix

engine/src/modules/EditorViewport.cpp: before `m_fly.dolly`, set `m_fly.focus`
from `surfaceHit` along the view's middle (or the ground plane); the far plane
follows the focus. `FlyCamera::kMaxFocus` (EditorView.h) replaces the 500 cap.
F is handled before the `inScene` check and says on the status bar when there is
nothing to frame. EditorShellUi.cpp `outputPanel`: darker colours, a draw-list
channel for line backgrounds, picking by log seq, copy as `time LEVEL [module]
text`. `sceneTree`: `SetScrollHereY(0.5f)` on the revealed row.

## How to check it

By hand: free camera, wheel out until the level is a dot, wheel in: it comes
back as fast as it went. Put the mouse on the tree, press F: the camera frames
the pick. Output: click a line, Shift+click another, Ctrl+C, paste.

## Lesson

A zoom step must be a share of the distance to what you look at, measured now,
not of a remembered pivot. And a key shown as "F frames" must work wherever the
user's mouse happens to be.

## Soucouyant result (2026-11-15)

Merged with 158-4 (PC batch 18, HEAD d206162e, 3004 pass); editor audit 37 of 37 OK.
