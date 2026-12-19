---
id: editor/the-games-levels-are-listed-by-name-with-play-from-here
title: "The game's levels are listed by name, with Play from here and the scripts that build them"
area: editor
kind: direction
status: queued
date: 2026-12-19
tasks: [G899]
tags: [editor, scenes, levels, play]
what: "KD's levels (site, yard, town 1) are built by scripts from level files, so Open Scene listed none of them and the user couldn't find or start them. File > Open Scene and the Scene tree's Levels button now list game.json \"levels\" by label, each with Open, Play from here (sets the level's KHY_OPTION, reloads, plays) and Built by."
why: "User 19 Dec 16:21 NL: 'I have no idea how you get to those scenes or how you actually open them'."
how: "KD's GameManifest::levels (game.json \"levels\": name, label, file, builtBy, option). EditorScenesUi gameLevelsItems reads it (every 2 s at most), playFromLevel sets KHY_OPTION_<NAME> (clears the others'), ScriptModule::reloadAll, startPlaying."
purpose: "Every level of a game, also one a script builds, is named where scenes are opened, one click from playing it."
proof: [engine/src/modules/EditorScenesUi.cpp, engine/src/modules/EditorShellUi.cpp, docs/EDITOR.md]
source: "EDITOR, user message 19 Dec 16:21 NL; coordinator 15:34Z (on KD's kd-manifest-levels.patch)"
---

## How to check it

See docs/EDITOR.md "Scenes: which one is open, tabs, open and save" (The game's levels), and proof-recipe.md "Levels list".
