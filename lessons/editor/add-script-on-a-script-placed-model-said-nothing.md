---
id: editor/add-script-on-a-script-placed-model-said-nothing
title: "Add Script on a model the game's code places did nothing on screen"
area: editor
kind: fix
status: queued
date: 2026-12-07
tasks: [G291]
tags: [editor, scene-tree, components, prefab, nothing-silent]
what: "PC check of G291: right-click a script-placed model (KD's Player) > Add Script: nothing happened; only the log said it can't take components."
why: "The tree's menu offered Add Script on every model and wrote addComponent's refusal to the log only, unlike + Add component, which shows it in the status bar."
how: "On a model the game's code places (no prefab, not an editor key) the item shows greyed with the reason and the way round it in its tooltip; any other refusal shows in the status bar for 10 s (EditorShellUi.cpp)."
purpose: "Nothing silent in the editor: an action that can't run here is shown disabled with why, and a refusal shows on screen, not only in the log."
---
Same rule as + Add component (EditorAddUi.cpp), which already greyed a component the prefab has and showed refusals.
