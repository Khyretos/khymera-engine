---
id: editor/clip-toolbar-wraps-and-code-models-hide
title: "Clip Viewer toolbar wraps instead of overlapping; the tree eye hides code-made models"
area: editor
kind: fix
status: queued
date: 2026-12-14
tasks: [G169]
tags: [editor, clip viewer, toolbar, scene tree, eye]
what: "At 1920x1080 the Clip Viewer's Taller panel icon was drawn over the Bones button text. Player #1's eye in the scene tree was greyed and did nothing, while its tooltip spoke of hiding a script-placed model."
why: "The toolbar used plain sameLine, so it ran to the edge, and the Taller button was pinned at a fixed right x on top of it. The tree eye was disabled for any model a script did not place, even though setItemHidden can hide those for the run."
how: "The toolbar toggles and the Save group use sameLineIfFits. The Taller button goes right only when the row leaves room, else on its own row. A code-made model's eye calls setItemHidden (this run, one undo step), with a tip that says so."
purpose: "Toolbars never draw one button over another at any width, and every model row's eye does what its tip says."
---
PC proof: G169-179adf965-bones-button-crop.png (before). Rerun the G169 Clip Viewer at 1920x1080 and Player #1's eye.
