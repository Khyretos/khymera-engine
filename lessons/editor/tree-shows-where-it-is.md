---
id: editor/tree-shows-where-it-is
title: The scene tree shows where the picked thing is, in groups
area: editor
kind: fix
status: merged
date: 2026-11-14
tasks: [158]
tags: [editor, scene tree, selection, groups, folders, icons, models.group]
what: Picking something in the scene view left the tree where it was (Kees had to search a long list); there were no groups to file things in; icons overlapped the collapse arrows, the cube icon lost its left side and long names ran under the eye button.
why: "A scene with hundreds of things is only usable when the tree answers 'where is this?' at once and similar things fold together."
how: A new pick opens its groups, scrolls the tree to it (only when out of view) and flashes it once. Rows get folders - copies of one model file fold under its name, models.group / spawn{group=} and the editor's Put in group file them by name. Each row has fixed slots - arrow, icon centred by its width, name clipped before the eye.
purpose: Find anything picked in the scene in the tree, and keep big scenes tidy by naming groups in code or in the editor.
settings:
  - name: "models.group(inst, 'A/B')"
    default: ""
    range: "a name, slashes nest; '' takes it out"
    does: files the model under that folder in the scene tree (a name only, no cost to drawing)
  - name: "editor_placed.json 'groups'"
    default: none
    range: script key -> group name
    does: the editor's Put in group for models a script placed, kept by Save
  - name: auto fold
    default: 2 copies
    range: copies of one model file with no group
    does: fold under the file's name; folders start closed, kind groups open
  - name: flash
    default: 1.2 s
    range: seconds
    does: how long the picked row's outline glows after the tree moves to it
proof: [showcase/editor/task158-3/]
---

## What happened

Kees picked things in the scene and could not see them in the tree; the dungeon
lists hundreds of rows. Arrows and icons overlapped (both drawn at fixed offsets
from the row's left, the guide line ran into the icon), the cube glyph is wider
than its slot so its left edge was under the line, and labels ran under the eye.

## The fix

engine/src/modules/EditorShellUi.cpp `sceneTree`: the slots are [arrow 1.0] [icon
1.3, centred by the glyph's own width] [name from 2.6 font sizes, clipped before
the eye]; guide lines stop before the child's arrow or icon. The picked row is
always listed (even past the 400-row cap). `editor::buildTree` takes
`TreeRow::folder` ("Town/Shop 3") and nests folders (EditorShell.cpp).
`ModelModule::setGroup/group` keep names beside the instances; Lua
`models.group`, `models.spawn{group=}`, `editor.group`; Put in group / Take out of
group in a model row's right-click menu (one undo step).

## How to check it

`EditorShell.TreeFoldersNestRowsInsideTheirGroup`, the groups round trip in
`EditorEdits.SavedPlacementsReadBackAndABadFileIsRefused`. By hand: click a torch
in the dungeon's scene view; the tree opens Models, scrolls and flashes it.

## Lesson

A list that doesn't follow the selection makes people search. Follow the pick,
fold look-alikes, and let code name groups; draw every row from fixed slots so
nothing depends on how wide a glyph happens to be.

## Soucouyant result (2026-11-15)

Merged with 158-3 on soucouyant (PC batch 15, HEAD 679a709d, 2986 pass, 0 fail).
