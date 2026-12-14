---
id: editor/empty-path-tooltip-says-the-box-is-empty
title: "A greyed Open with an empty path box says the box is empty"
area: editor
kind: fix
status: queued
date: 2026-12-14
tasks: [G782]
tags: [editor, tooltips, dependencies, process]
what: "The Dependencies panel's greyed Open said 'No file at  yet' when its path box was empty; the Process panel's had the same text."
why: "The tooltip pasted the path box into a fixed sentence without looking whether it held anything."
how: "EditorDependenciesUi and EditorProcessUi: an empty path box gets its own tip ('the path box is empty: type a path, then Save writes it and Open reads it back')."
purpose: "A tooltip built from a value never reads as broken text when the value is empty."
---
Found on 5d4b9a34d. Check: open the Dependencies panel in a fresh project, clear the path box, hover Open.
