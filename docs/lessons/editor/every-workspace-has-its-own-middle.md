---
id: editor/every-workspace-has-its-own-middle
title: "The Animation view fills its middle with its tools, the stage beside them"
area: editor
kind: fix
status: queued
date: 2026-12-06
tasks: [rule]
tags: [editor, workspace, animation, studio, procedural, layout]
what: "Kees 6 Dec: the Animation view listed the scene tree and assets and showed the scene in the middle, the same as the Scene view. Its tools sat in the bottom panel, closed, so the view looked like a duplicate. It was built that way (82d00f3bd, Nov 23), not broken later."
why: "A view that shows what another view shows has no purpose; every view needs its own job in the middle."
how: "Studio, State Machine, Clip Viewer, Weapon Styles and a new Procedural animation page are middle tools (EditorViews.cpp), picked from the side bar or the strip. The stage (the game) stays on the right; drag the line (prefs animationToolShare). Animation layers and the Timeline sit below."
purpose: "Opening Animation shows the animation tools front and centre, never a second Scene view."
---
Code: engine/src/modules/EditorViews.cpp (kWindows, openView, animationStageLine), EditorShellUi.cpp (sideLists, the middle's split),
EditorProceduralAnimUi.cpp (the layers in CharacterIk::apply order, live sliders, Code buttons). CharacterIk::live() (khy/LiveInstances.h)
lists every body; test CharacterIk.EveryLiveBodyIsListedForTheEditor.
Trap: the Studio's copy stands in the game world, so the stage must stay visible beside the tool, not under it.
