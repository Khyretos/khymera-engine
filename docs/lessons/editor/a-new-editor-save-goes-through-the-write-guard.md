---
id: editor/a-new-editor-save-goes-through-the-write-guard
title: "A new editor save goes through the write guard; a label buffer fits any number"
area: editor
kind: fix
status: queued
date: 2026-12-19
tasks: [G899, G901]
tags: [editor, isolation, warnings, build]
what: "BUILD round 1 (g1219) failed on two EDITOR commits: Town layout's Save wrote with a raw std::ofstream (IsolationWrites.NoRawWritersInTheEditor), and the snap-step buttons printed %g into a 24-byte label, which GCC's -Wformat-truncation warns about (zero-warning rule). Save now uses khy::isolation::ofstream; the label buffer is 40 bytes."
why: "BUILD round 1 report via coordinator, 19 Dec 16:10 NL."
how: "EditorTownUi.cpp includes khy/Isolation.h and opens the layout file with khy::isolation::ofstream (a refused write takes the existing 'Could not write' path). EditorViewport.cpp: char label[40], room for the longest %g (13 characters) plus ' m##snapStep'."
purpose: "Every file the editor saves stays inside the open game, and the engine builds with no warnings."
proof: [engine/src/modules/EditorTownUi.cpp, engine/src/modules/EditorViewport.cpp, tests/test_isolation.cpp]
source: "EDITOR, BUILD round 1 g1219"
---

## Lesson

Before sending a patch with a new editor file writer, grep it for `std::ofstream`: the editor's savers all go
through `khy::isolation::ofstream`. A `snprintf` into a fixed buffer needs room for the longest output of every
numeric directive, not just the values it is given today.
