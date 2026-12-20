---
id: editor/the-level-views-show-the-scene-and-a-grab-keeps-its-offset
title: "Level views show scene pieces, a grab keeps its offset, the snap logs its find"
area: editor
kind: fix
status: queued
date: 2026-12-20
tasks: [G934]
tags: [editor, level, blockout, snap, synty]
what: "G934 step 5 on cbeb2c006: Snap to pieces did not put a shape's side on a Synty ExteriorWall (only grid values 5.0 and 5.5, with the snap on or off). The Level panel's Top, Front and Side views did not draw scene pieces, so the wall could not be seen while dragging. A shape grabbed 0.9 m off its centre jumped its centre to the mouse (z 0 to -1)."
why: "Shadow desktop on cbeb2c006, 20 Dec (G934 step 5 PARTIAL, SEEN G934-a, G934-b)."
how: "The flat views now draw every visible scene model (not the level's own baked copy, nothing 200 m or bigger) as a dim box under the shapes. A move keeps the offset from the mouse to the centre taken at the click (entities too). The cause of the missed snap was not found by reading: the side and reach maths agree with the drag. So every drag with the snap on now logs 'level snap: N piece(s) within 3 m of the shape, the nearest side X m from it (reach R m, M scene models)'. That says whether the wall was in the list and how close the side came."
purpose: "A snap target must be seen where the snapping happens, and a snap that fails must say what it had."
proof: [engine/src/modules/EditorLevelUi.cpp]
source: "EDITOR, proof-run finding 20 Dec"
---

## How to check it

Template scratch copy with the Synty wall at x 5.5 (as in G934 step 5): the Top view shows the wall as a dim box beside the room. Grab the room's wall shape near one end and move it: it keeps where it was grabbed. Pull its +x face towards the wall with Snap to pieces on: PASS when the face stops on the wall's side (5.40). If it does not, send the "level snap:" log lines. Not run here.

## The lesson

Draw what a tool snaps to in the view where it snaps, and log what the snap found, so a failed snap can be read rather than guessed.
