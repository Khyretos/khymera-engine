---
id: editor/the-plain-editor-sends-a-game-to-its-own-program
title: "The editor on its own, started on a game, shows the launcher and says why"
area: editor
kind: fix
status: queued
date: 2026-12-07
tasks: [G351]
tags: [editor, launcher, projects]
what: "The panel audit (EP-7): khy_editor started with KHY_PROJECT_DIR on Kreative Destruction ran none of its scripts and showed an empty scene with no word why."
why: "The editor on its own has no script module: a game with scripts only runs in its own program, with the editor around it."
how: "When khy_editor has no ScriptModule and the project has a scripts folder, it opens the launcher with that game picked and a message: this is the editor on its own, press Open to edit the game in its own program."
purpose: "Opening a game the wrong way says so and offers the right way instead of showing an empty scene."
---
Code: engine/src/modules/EditorStartUi.cpp (the start check).
