---
id: editor/the-clip-viewers-bone-rows-have-an-eye-and-a-lock
title: "The Clip Viewer's bone rows have an eye and a lock, like the Scene tree"
area: editor
kind: fix
status: queued
date: 2026-12-19
tasks: [G774]
tags: [editor, animation, clip-viewer, usability]
what: "In the Clip Viewer a busy hand or face rig could not be thinned out: every joint was drawn and every click could land on a neighbour."
why: "LIST row G774 (14 Dec), next EDITOR row 19 Dec."
how: "ClipViewState keeps hiddenBones and lockedBones by name. Rows get eye and lock buttons. The overlay skips hidden bones and leaves hidden and locked joints out of the pick list. The row's limit marker became an angle, so a lock always means the pick lock."
purpose: "The same eye and lock work on every list of things in the editor."
proof: [engine/src/modules/EditorClipUi.cpp]
source: "EDITOR, LIST rows 19 Dec"
---

## How to check it

proof-recipe.md "Clip Viewer bone eye and lock (G774)".
