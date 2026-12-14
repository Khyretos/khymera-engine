---
id: editor/a-panel-first-drawn-later-is-checked-then
title: "The Animation panel from an old layout covered the Animation view's tools"
area: editor
kind: fix
status: queued
date: 2026-12-14
tasks: [G348]
tags: [editor, layout, docking]
what: "Windows PC on e9955afe5: opening the Animation view showed the Animation (layers) panel over the whole middle, the Studio and its tool tabs hidden, until View > Reset Layout."
why: "A saved layout had the panel tabbed in the game's own node. The layout check runs on frame 2 and only moved Problems/Output; the Animation panel is first drawn when its view opens, so no check ever saw it there."
how: "EditorModule: the first frame each bottom panel (Animation, State Machine, Clips, Look, Cloth) exists, one docked in the middle node goes in with Problems, or into a new bottom split under the middle."
purpose: "An old layout never hides the Animation view's tools."
---
Proof: the G348 run on the Windows PC's own layout (no reset): the five tool tabs show, Animation sits in the bottom panel, and the log says "was a tab in the game's own place: back in the bottom panel".
