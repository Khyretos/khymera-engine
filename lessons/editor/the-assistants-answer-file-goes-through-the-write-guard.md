---
id: editor/the-assistants-answer-file-goes-through-the-write-guard
title: "The assistant's answer file is written through the write guard, never a raw ofstream"
area: editor
kind: fix
status: queued
date: 2026-12-05
tasks: [rule]
tags: [editor, assistant, isolation, files, tests]
what: "IsolationWrites.NoRawWritersInTheEditor failed: EditorAssistantUi.cpp wrote the saved answer with std::ofstream and create_directories."
why: "Every editor write goes through khy::isolation so a project can never write outside the folders it was given; one raw writer breaks that promise."
how: "writeAnswer uses isolation::makeFolders and isolation::ofstream. The file the person picked in the save dialog is allowed with isolation::allowWritesIn(its folder) first, with a warning in the log."
purpose: "Editor: nothing the editor writes escapes the project's allowed folders unseen."
---
The test reads every editor source for raw writers; run it after adding any file write to the editor.
