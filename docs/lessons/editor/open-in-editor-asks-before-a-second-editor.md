---
id: editor/open-in-editor-asks-before-a-second-editor
title: "Open in editor asks before starting a second editor on a game"
area: editor
kind: fix
status: queued
date: 2026-12-19
tasks: [G899]
tags: [editor, projects, saves, usability]
what: "Projects > Open in editor always started another editor window: the first stayed open with its unsaved changes and no question, and two editors on one game folder could overwrite each other's saves."
why: "Tester usability log 19 Dec row 33."
how: "khy/EditorOpenLock.h: an editor notes its game in <game>/.khy/editor-open.json (process number, dead ones count as free). The Projects page asks: Switch (Save and switch / without saving), Open beside, Cancel; the game open here is not started again."
purpose: "Changing project never loses work by surprise, and one game is edited in one window."
proof: [engine/src/EditorOpenLock.cpp, engine/src/modules/EditorProjectsUi.cpp, tests/test_editor_open_lock.cpp]
source: "EDITOR, tester usability log 19 Dec"
---

## How to check it

proof-recipe.md "Second editor (row 33)". Tests EditorOpenLock.*.
