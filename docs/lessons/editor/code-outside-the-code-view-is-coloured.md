---
id: editor/code-outside-the-code-view-is-coloured
title: "Code shown outside the Code view has its colours and says its language"
area: editor
kind: fix
status: queued
date: 2026-12-06
tasks: [rule]
tags: [editor, code, inspector, source-control, json, lua, colours]
what: "Kees 6 Dec: the Inspector showed a .json file's first lines as plain white text, and Source Control's diffs had only green and red lines, so it was not clear that it was code."
why: "Text in the Code view's colours, with its language named, tells anyone at a glance that it is code and what kind."
how: "codeBadge(path) draws a code icon and the language (JSON, Lua); codeLines(path, lines, diff) draws lines with code::highlightLine and the Code view's token colours, on its darker ground. Both are in EditorCodeUi.cpp and used by the Inspector's file preview and Source Control's diff."
purpose: "Every code view in the editor reads like the Code view."
---
Code: engine/src/modules/EditorCode.h (codeBadge, codeLines), EditorFilesUi.cpp (fileInspector), EditorSourceControlUi.cpp (the diff).
A click on a changed file in Source Control now opens it the way its kind opens (openByKind): a model in Assets, not as text.
