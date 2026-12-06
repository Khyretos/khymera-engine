---
id: editor/a-games-words-are-settings-too
title: "A game's words (a model's file, a slot, a clip) are editor settings too"
area: editor
kind: fix
status: queued
date: 2026-12-06
tasks: [G293]
tags: [editor, tune, settings, inspector, data, text]
what: "KD moved every tool number into tune.number so it shows in Inspector > Game settings, but a tool's model file, its holster slot and its clip names had no way into the editor: tune did only numbers and flags."
why: "Words were left in Lua tables, which the editor cannot show or change, so part of every tool stayed hard-coded."
how: "tune.text(key, default, label, hint, choices) declares a text setting: a box to type in (the game gets it on Enter or leaving the box, never half a file name), or a pick list when choices are given. Saved in tuning.json beside the numbers; a saved word that is not a choice gives the default."
purpose: "Every setting of a game, numbers, switches and words, can be changed in the editor while it runs."
---
Test: TuneScript.TextSettingsTypedOrPickedAndKept.
Not yet seen on the PC; needs an Inspector shot of Game settings with a text box and a pick list.
