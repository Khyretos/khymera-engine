---
id: editor/the-assistant-points-at-panels-and-scene-rows-and-a-game-keeps-its-name
title: "The Assistant points at panels and Scene tree rows; an opened game keeps its name"
area: editor
kind: fix
status: queued
date: 2026-12-19
tasks: [rule]
tags: [editor, assistant, launcher, discoverability]
what: "The Assistant's point tool found only buttons and fields with a tooltip: a panel and a thing's Scene tree row could not be pointed at. A Lua game opened from the launcher whose game.json was missing or broken was still called Starter Game, the program it runs in."
why: "U2 (open since 6 Dec): the Assistant points at the part the person means; opening a folder never ends in the starter game (the 24 Nov Blank runs)."
how: "ui::tabTips registers each panel's tab by its name and the whole panel as '<name> panel' with the pointer (no scrolling for them); ui::pointable lets the Scene tree register every row by its name. currentProjectManifest titles a KHY_PROJECT_DIR project with its folder's name when game.json can't be read."
purpose: "The Assistant can show the panel or the scene thing it talks about, and a game is never named after its host program."
proof: [engine/src/backends/imgui/EditorUi.cpp, engine/src/GameManifest.cpp, tests/test_game_manifest.cpp]
source: "EDITOR, LIST U2 19 Dec"
---

## How to check it

proof-recipe.md "U2 rest" (item 14). Test GameManifest.AnOpenedGameWithABrokenGameJsonIsCalledByItsFolder.
