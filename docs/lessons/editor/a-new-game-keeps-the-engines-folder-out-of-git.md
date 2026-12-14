---
id: editor/a-new-game-keeps-the-engines-folder-out-of-git
title: "A new game keeps the engine's .khy folder out of its Git repository"
area: editor
kind: fix
status: queued
date: 2026-12-14
tasks: [G151]
tags: [editor, git, source control, template, gitignore]
what: "Windows proof on a8252948f: in a game made from games/template with its own Git repository, the editor's .khy/ folder showed as an uncommitted change."
why: "Turn on Git writes a .gitignore with .khy/ only when the folder has none, and the template shipped no .gitignore, so a repository made any other way (git init by hand) saw the editor's notes, history and caches."
how: "games/template/.gitignore holds the same list as khy::git::defaultIgnore (.khy/, build/, exports/, *.tmp). New game (tools/new_game.cmake) and the installed editor's New project both copy it."
purpose: "The editor's working files never make a game's repository look changed."
proof: [games/template/.gitignore, engine/src/GitRepo.cpp]
source: "Windows proof G135-G83-G122-G145-G146-G151 a8252948f, also seen"
related: []
---

## How to check it

Make a new game from the template, run `git init` in it, open it in the editor and move something: `git status` does not
list `.khy/`.

## Lesson

A default that a tool writes only in one path (Turn on Git) belongs in the template too, so every path gets it.
