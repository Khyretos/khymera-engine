---
id: editor/level-files-open-in-the-level-panel
title: "A level file opened as text: nothing showed how to open a level"
area: editor
kind: fix
status: queued
date: 2026-12-12
tasks: [G549]
tags: [editor, levels, scenes, project]
kees: "How do I open a scene? I have no idea. Levels, base.level.json ... where are the scenes?"
what: "A game's levels/*.level.json were plain JSON in Project (A file of the game); the Level panel that draws them was only reachable through View, and the scene tree offered no level to open."
why: "The file kinds knew .scene.json and .prefab.json but not .level.json."
how: "A level is its own kind: the Inspector says what it is with Open in Level, a double-click opens it in the Level panel (Scene view), and a Levels button over the scene tree lists the game's levels and scene files to open with one click."
purpose: "Levels and scenes are visible and open with a click."
---
Proof: arena.level.json in the CB editor's Project before (A file of the game, double-click did nothing visible) and after (Open in Level, the Level panel opens on it), same base.
