---
id: process/a-sent-game-shows-no-maker-notes
title: "A sent game talks to the friend, the export window talks to the maker"
area: process
kind: fix
status: queued
date: 2026-11-26
tasks: [223]
tags: [export, hud, warnings, controls]
what: "An exported voxel demo told its player to open the editor's Voxels view, the Controls menu offered a Developer panels key that does nothing there, and a dungeon game with no dungeon was exported without a word to its maker."
why: "A friend has no editor: a note meant for the maker confuses them, and a missing level is only worth saying to the person who can still fix it."
how: "Scripts leave maker notes out when khy.exported() is true; the Controls menu drops \"panels\" unless khy::debugToolsAllowed(); export_game.py prints \"!! NO LEVEL YET\" when scripts ask twod.dungeon(name) and twod_project.json has none, and the export window shows every \"!! \" line with the results."
purpose: "Maker-facing text goes to the maker: on screen only in the editor or the export window."
kees: "The editor needs to be able to open any game and edit any game, and export it for friends"
source: "nine-game export rerun, 2026-11-26"
proof: [tools/packaging/test_export_game.py, tests/test_game_shell.cpp, tests/test_agent_link.cpp]
---

## What happened

The Windows and AppImage pictures of the exported voxel demo showed "Every setting: the editor's Voxels view" in the
game's own panel.

## The fix

`khy.exported()` in scripts, `khy::debugToolsAllowed()` in the engine's menus, and `!! ` lines from the export tool.

## How to check it

Export a dungeon kit that has no dungeon: the window says NO LEVEL YET. Export the voxel demo: its panel has no
editor line, and Controls has no Developer panels row.
