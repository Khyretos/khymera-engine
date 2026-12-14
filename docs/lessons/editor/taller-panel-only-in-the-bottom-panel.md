---
id: editor/taller-panel-only-in-the-bottom-panel
title: "Clip Viewer: Taller panel only in the bottom panel; lists keep rows over an empty timeline"
area: editor
kind: fix
status: queued
date: 2026-12-14
tasks: [G793, G794, G169]
tags: [editor, clip viewer, docking, layout]
what: "With the Clip Viewer in the middle, Taller panel grew the bottom panel under it and pushed its lists off screen, and a second press didn't restore them. Its bone list also showed about 3 rows while an empty timeline kept about 200 px."
why: "Taller resized the first docked node among a list that put the Animation tools before Problems, and the button showed wherever the viewer was docked. The narrow layout gave the timeline at least 45% of the height, even with no clip to show."
how: "The button and the automatic taller step show only when the viewer shares Problems' dock; applyTallPanel resizes Problems' or Output's node first. Narrow, the timeline takes 3 lines with no clip; with one, the lists keep at least 9 rows."
purpose: "A panel's buttons act on the panel they sit in, and an empty part never takes room from a full one."
---
Windows 5d4b9a34d finds 1 and 2: G793 (Taller), G794 (narrow lists).
