---
id: editor/count-list-room-in-the-rows-it-draws
title: "A list's room is counted in the rows it draws, not in frame heights"
area: editor
kind: fix
status: queued
date: 2026-12-14
tasks: [G794, G839]
tags: [editor, clip viewer, layout, list, filter]
what: "Windows dfa439c21: a 580 px narrow Clip Viewer with a clip picked showed 6 clip names, not the 9 promised; and Filter clips 'a' kept Idle_Loop and ClimbUp_1m."
why: "The layout gave the lists 12.5 frame heights, but each name row was a frame height plus the full item spacing (39 px for 30), and the timeline kept 6 frame heights. The filter read the clip's full name, which starts with the rig's 'Armature|'."
how: "Name rows are list rows (font + frame padding, 2 px apart, clipRowHeight); the timeline keeps its transport, ruler, marks and one lane; the room is counted from those numbers and logged ('clip viewer narrow: panel, timeline, lists, N name rows'). findClips matches the part after the last '|'. [theory: not built]"
purpose: "Layout math uses the sizes the drawing code uses, so a promise like '9 names' holds on every theme and scale."
proof: [engine/src/modules/EditorClipUi.cpp, engine/src/EditorAnim.cpp, tests/test_editor_anim.cpp]
source: "Windows proof G794-dfa439c21-lines.txt"
related: [editor/bars-fit-their-labels-and-names-yield-to-badges]
---

## How to check it

1920x1080, the Clip Viewer narrow and about 580 px tall, Idle_Loop picked: 9 or more clip names show under the timeline,
and the log has a "clip viewer narrow:" line with the panel, timeline and list heights. Type "a" in Filter clips: only
names with an "a" of their own stay. Test: EditorAnim.FindClipsLooksOnlyAtTheNameAfterTheRig.

## Lesson

Count room in the units that are drawn: a row's pitch is its height plus the spacing between rows.
