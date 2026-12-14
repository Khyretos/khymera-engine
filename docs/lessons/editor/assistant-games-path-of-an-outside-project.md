---
id: editor/assistant-games-path-of-an-outside-project
title: "Assistant: games/<project>/x for a project outside games/ is the project's own x"
area: editor
kind: fix
status: queued
date: 2026-12-14
tasks: [G286]
tags: [assistant, paths, projects, write]
what: "Asked to add notes/hello.md, the Opus assistant wrote games/proj/notes/hello.md, which landed in <project>/games/proj/notes/hello.md: the project sits outside the engine's games/ folder."
why: "The model names a game the way the engine's own games are named. The guard joined a path it could not find onto the project's folder as it was, so the games/<name>/ prefix became nested folders."
how: "khy_assistant.py in_project_form: a path that starts games/<project name>/ or demos/<project name>/, when the project is not that folder, is the project's own file (Guard.target and own_paths)."
purpose: "Files the assistant makes for a project outside the engine land where the person asked, whatever form of the path the model uses."
---
Test: test_khy_assistant.py GamesFolderFormOfAProjectOutside. Same family as the project/scripts nesting fix (NestedProjectName).
