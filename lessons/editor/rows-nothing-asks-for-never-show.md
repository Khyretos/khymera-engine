---
id: editor/rows-nothing-asks-for-never-show
title: Rows that nothing asks for never show in the Inspector
area: editor
kind: fix
status: queued
date: 2026-12-21
tasks: ["G876"]
tags: [editor, inspector, module, tuning, player, low spaces]
what: "G876 step 3 on 5367be345 (shadow desktop): the shared player's 16 \"Low spaces\" tuning rows were never in the editor. PlayerModule::tuningProps() made them, the README said they were there, but no code called it: the Player module's Inspector showed only Name, Panel shown, Starts and Needs."
why: "The editor (engine) cannot name a game library's class (khy_player), so it had no way to ask the player for rows, and the function was written and tested in isolation without a caller."
how: "Module::editorProps(out), a virtual with no rows by default; EditorInspector's Module rows call it after Needs, and PlayerModule overrides it with tuningProps(). Test LowGap.AModulesOwnRowsReachTheInspectorThroughTheModule calls it through the base class, as the editor holds it."
purpose: "Any engine-side screen that should show rows a game module makes: give the module a virtual on Module and call it from the screen, then check on a desktop that the row is really there, not that the function exists."
source: HARD tasks thread, G876 next round, 2026-12-21
---

## Check on a desktop

Editor, Modules list, pick Player: the Inspector shows Player, Walk, First person and Low spaces (16 rows: height, margin,
reach, the 4 rays, standRoom, duckRoom, crouchRoom, crouchCapsule, crawlCapsule, capsuleStep, proneRoom, proneCapsule,
proneRadius). Changing crouchRoom there changes the walk at once; Ctrl+Z puts it back.
