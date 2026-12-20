---
id: editor/row-click-area-stops-before-its-toggles
title: "A list row's click area stops before its eye and lock"
area: editor
kind: fix
status: queued
date: 2026-12-20
tasks: [G774]
tags: [editor, clip-viewer, imgui, hover]
what: "In the Clip Viewer's bone list, the first click on a bone's eye straight after pressing Pause did nothing; the second took."
why: "Shadow-desktop proof of G774 on f6489df32, 20 Dec (SEEN)."
how: "The row was a full-width selectable with AllowOverlap and the eye and lock were invisible buttons drawn over its right end. ImGui gives an overlapping later item the hover only from the frame after the overlapped one was hovered, so a click made the moment the mouse arrived (a jump from the top bar's Pause, as a test driver moves) went to the row. The row's selectable now ends where the lock begins (no overlap, no AllowOverlap), so the toggles own their clicks from the first frame."
purpose: "Small buttons on a row work on the first click, however fast the mouse got there."
proof: [engine/src/modules/EditorClipUi.cpp]
source: "EDITOR, proof-failure fix 20 Dec"
---

## How to check it

Clip Viewer, Bones on, filter "hand". Press Pause on the top bar, then at once click hand_l's eye (a test driver's jump and click): it crosses at the first click. The lock likewise. A click on the row's name still picks the bone. Not run here.

## The lesson

Buttons drawn over an AllowOverlap row lose a click made on the frame the mouse arrives: keep a row's click area off its own buttons instead of overlapping them.
