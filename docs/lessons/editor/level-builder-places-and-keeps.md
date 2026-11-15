---
id: editor/level-builder-places-and-keeps
title: Building a level - drag in, land on surfaces, see it from above
area: editor
kind: technique
status: merged
date: 2026-11-15
tasks: [158]
tags: [editor, level builder, asset browser, drag and drop, snapping, duplicate, delete, blueprint, plans, top view]
what: The editor could move what a game placed but not add anything; there was no list of models to pick from and no way to see a level from above or the sides.
why: "Kees: continue with the level builder and placements of objects and the blueprint layout with different perspectives."
how: An Assets view lists every model of the game and the installed packs; drag a row into the scene (a ring shows where it lands) or press Place. It lands with its bottom on the surface under the mouse (physics ray, then model boxes, then the ground plane), grid-snapped. Ctrl+D copies, Del deletes, End drops onto the surface below, each one undo step. Blueprint layout splits the view into perspective plus Top, Front and Side plans that pick, drag (snapped) and frame. Save keeps added models in editor_placed.json under added.
purpose: Build or dress a level in the editor and have it come back next start, without writing a spawn per prop.
settings:
  - name: Land on surfaces
    default: "on"
    range: on / off (toolbar, saved in the editor prefs)
    does: placed models land on what is under the mouse; off puts them on the ground plane y = 0
  - name: Blueprint layout
    default: "off"
    range: on / off (toolbar, Ctrl+Shift+4)
    does: the scene view takes the top left quarter beside Top, Front and Side plans
  - name: "editor_placed.json 'added'"
    default: none
    range: "editor#N -> pack/model"
    does: models the editor placed, loaded after the scripts' Init, with their place in 'models'
  - name: plan box refresh
    default: 20 frames
    range: frames
    does: how often the plans re-read every model's box (cheap enough for crowds)
proof: [showcase/editor/task158-4/]
---

## What happened

The editor showed and moved what the game made, but a level could only grow by
writing `models.spawn` lines. Kees asked for a level builder and plan views.

## The fix

engine/src/modules/EditorBuilderUi.cpp: `assetsView` (filter, clipped list,
drag source `KKE_ASSET`), `builderOverlay` (the landing ring, drop on release),
`placeAsset` / `duplicateSelection` / `deleteSelection` /
`dropSelectionToSurface` (each an undo step), `surfaceHit` (physics, then model
boxes, then the ground), `blueprintPanes` (three orthographic plans).
`ScriptModule::addEditorModel` / `removeEditorModel` keep the added models;
`EditorOverrides::added` saves them. Lua: `editor.add`, `editor.duplicate`,
`editor.delete`, `editor.drop`.

## How to check it

`EditorEdits.SavedPlacementsReadBackAndABadFileIsRefused` round-trips `added`.
By hand: dungeon demo, F2, Assets, drag a barrel onto a table: it stands on the
table. Ctrl+D, Del, Ctrl+Z. Ctrl+S, quit, start again: the barrel is back.
Ctrl+Shift+4: the plans show it from above and the sides.

## Lesson

Placing is three questions answered on screen before the mouse is let go:
what (the list), where (a ring on the real surface) and how it lines up (the
grid). Plans from above and the sides answer what a perspective view hides:
whether things are in line.

## Soucouyant result (2026-11-15)

Merged with 158-4 (PC batch 18, HEAD d206162e, 3004 pass); editor audit 37 of 37 OK. Gaps sent back to the editor thread: smeared blueprint front and side plans, no pick highlight.
