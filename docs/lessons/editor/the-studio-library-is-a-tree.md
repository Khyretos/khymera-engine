---
id: editor/the-studio-library-is-a-tree
title: "The Animation Studio library is a tree: folders, arrows and icons"
area: editor
kind: fix
status: queued
date: 2026-12-05
tasks: [rule]
tags: [editor, animation studio, library, tree, icons]
what: "Kees, 4 Dec: the Animation Studio library just expands on a click, with no tree, no arrow and no icons."
why: "The library was a flat list of paths; nothing showed that a row opens."
how: "Files are grouped under folder nodes (folder icon, open by default, forced open while searching). Each file row has an arrow (right closed, down open) and an icon (a film for an animation file, a person for a model); each clip a play icon."
purpose: "Every list in the editor that opens shows that it opens: an arrow, and an icon for the kind of thing."
kees: "Add a small icon in front of it ... like the arrow so you can see that it can expand."
source: "Unreal's Content Browser and Godot's FileSystem dock: folders as a tree, a type icon per asset."
related: [editor/tree-shows-where-it-is]
---

## Lesson

A row that opens shows an arrow, and every row shows what kind of thing it is.

## Proof

[theory] until the PC run: Animation Studio, Library section.
