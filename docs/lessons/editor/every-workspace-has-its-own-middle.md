---
id: editor/every-workspace-has-its-own-middle
title: "The Animation and Assets views fill the middle with their own tools, the stage beside"
area: editor
kind: fix
status: queued
date: 2026-12-06
tasks: [G348, G351]
tags: [editor, workspace, animation, studio, procedural, layout]
what: "Kees 6 Dec: the Animation view showed the scene tree, the assets and the scene, the same as the Scene view, its tools closed in the bottom panel. The Assets view repeated Scene too. Built that way (82d00f3bd, Nov 23), not broken later."
why: "A view that shows what another view shows has no purpose; every view needs its own job in the middle."
how: "Animation: Studio, State Machine, Clip Viewer, Weapon Styles and a Procedural animation page fill the middle. Assets: the Asset studio (browser, the picked model turnable, how it loads, materials). The stage (the game) stays beside, picking and handles work there; drag the line (prefs stageToolShare)."
purpose: "Opening Animation shows the animation tools front and centre, never a second Scene view."
---
Code: engine/src/modules/EditorViews.cpp (kWindows, openView, stageView, stageLine), EditorAssetStudioUi.cpp, EditorShellUi.cpp (sideLists, the middle's split),
EditorProceduralAnimUi.cpp (the layers in CharacterIk::apply order, live sliders, Code buttons). CharacterIk::live() (khy/LiveInstances.h)
lists every body; test CharacterIk.EveryLiveBodyIsListedForTheEditor.
Trap: the Studio's copy stands in the game world, so the stage must stay visible beside the tool, not under it.
