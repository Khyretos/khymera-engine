---
id: editor/the-asset-grid-is-aligned-and-the-list-shows-pictures
title: "The asset grid is aligned, the list shows pictures, a search finds the game's models first"
area: editor
kind: fix
status: queued
date: 2026-12-05
tasks: [rule]
tags: [editor, assets, grid, thumbnails, search, textures, synty]
what: "Kees, 4 Dec: the Assets pictures were not an aligned grid; the list had no thumbnails; the search should first find the models already in the game; none of the imported Synty textures showed."
why: "Each tile was a group of a picture and its name as text, so a long name made its column wider and the next tile moved. The list was text only. The search ran over packs in catalog order. The Textures section listed only the game's own folders and the picked model's texture folder."
how: "Each tile is one fixed-size button (picture and name drawn into it) placed with the same gap: every column lines up. List rows start with a line-high picture and the hover tip adds a big one. A search puts an In this game group first (models whose file a live copy uses), then the matches by pack; the grid shows each once. The Textures section adds every installed pack's texture folders, with the picture on hover."
purpose: "A grid of tiles is fixed-size cells; anything that can grow (a name) is cut to the cell, never part of its layout."
kees: "They should just be aligned ... a list should have at least a little thumbnail ... I do not see anything about textures."
source: "Unity's Project window and Godot's FileSystem dock (fixed thumbnails, names cut with an ellipsis)."
related: [editor/show-what-it-is-made-of]
---

## Lesson

Lay tiles out as fixed cells, show a picture wherever a model is named, and search what the game uses first.

## Proof

[theory] until the PC run: Assets > Models > Pictures in a narrow and a wide panel; type "crate" with a crate placed.
