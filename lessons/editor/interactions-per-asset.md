---
id: editor/interactions-per-asset
title: Interactions - tags, grab points with a hand shape, sit areas and use zones per asset
area: editor
kind: technique
status: merged
date: 2026-11-15
tasks: [158]
tags: [editor, interactions, tags, grab point, hand shape, ghost hand, sit area, use zone, player.hold, interact]
what: Scripts guessed where a hand holds a thing (player.hold's grip fraction), where to sit and where to stand to use it, and had no way to ask what a thing is (a pickup, garbage, sittable).
why: "Kees (editor vision, 158-6): per asset tags (interactable, pickup, inventory item, garbage, sittable), shapes drawn and moved with gizmos: sit area, use zone, grab points with a hand-shape preset and a ghost hand to preview the wrap; any shape works on any object."
how: "One file per game, interactions.json: asset key (pack/model, game path, or prefab:<name>) -> tags and shapes (grab, sit, use) in the model's own space with half sizes; a grab has a hand shape (power, pinch, two_hands, by_leg, by_handle, trigger) and which hands. The inspector's Interactions section toggles tags, lists shapes, puts the picked one on the gizmo, adds shapes placed for the model's size; the scene view draws boxes and planes with a facing arrow and a ghost hand whose fingers wrap the handle as far as the shape curls them. For a weapon or tool the Held in a hand block has a Grip dropdown (Power, Pinch, Trigger: index finger out) and Grip blocks (boxes the fingers stop on, drawn in the scene view and moved or sized with the handles; 'grip_blocks' in the file). Lua: interact.points/has/tags/inside/near. player.hold and player.pickUp take the first grab point when no grip is given."
purpose: Mark up props once in the editor and have every copy pick-up-able, sittable or usable in the right spot, read by name from scripts.
settings:
  - name: re-read interval (dev builds)
    default: 0.5 s
    range: seconds
    does: how often interactions.json is checked for changes made by hand
  - name: interact.near results
    default: 64
    range: kMaxNear
    does: at most this many instances come back, nearest first
  - name: sit plane reach
    default: 0.3 m
    range: metres above a plane sit area
    does: how far above a seat plane a point still counts as on it (interact.inside)
  - name: ghost hand size
    default: palm 9 x 8 cm, fingers 8.5 cm
    range: fixed (an adult hand)
    does: the preview's scale, so a handle too thick or thin for a hand shows at once
  - name: KHY_OPTION_INTERACT
    default: unset
    range: "1"
    does: dungeon demo only, a torch in front of the camera with its grip picked and framed (pictures)
proof: [showcase/editor/task158-6/]
---

## What happened

`player.hold(model, {grip = 0.3})` held a torch a third of the way up because
the script said so; every new prop needed its own number, and nothing told a
script which props could be taken, sat on or used. Kees's editor vision asked
for interaction authoring with hand shapes and a ghost hand.

## The fix

`engine/include/khy/Interactions.h` + `engine/src/Interactions.cpp`: the file
format (a bad shape refuses the whole file with the reason; a typo while the
game runs keeps the last good entries) and `interact::Table` (re-read by file
time; entries the editor put are kept until the file itself changes).
`engine/src/modules/ScriptInteractions.cpp`: the lookup per instance (prefab
copy, then its model, else the asset key; the asset key per model id is
cached because finding it scans the catalog) and `interact.*`.
`engine/src/modules/EditorInteractUi.cpp`: the inspector section, the gizmo
on a shape, the boxes and the ghost hand. `games/template/animation/PlayerModule.cpp`:
`player.hold` / `player.pickUp` without `grip` use the first grab point.
Also `editor.run(command)` and `editor.shape(name)` for pictures and tests.

## How to check it

`Interactions.*` tests: the file round-trips, bad files are refused with the
reason, a plane seat and a use zone on a turned and scaled copy know what is
inside, the table keeps unsaved entries and survives a broken file. By hand:
`KHY_OPTION_INTERACT=1 KHY_EDITOR=1 ./khy demo dungeon_demo`: the Interactions
section shows interactable and pickup lit and the grip picked; the scene shows
the ghost hand round the handle; the log says `grip grab ... hand power,
pickup true`.

## Lesson

Store what a body needs from a thing as named shapes in the thing's own space,
per asset, and let every system (the hold, scripts, the editor) read the same
entry: one markup per prop, and the numbers stop living in scripts. Preview it
at human scale (a ghost hand of real size) so a wrong handle radius shows
before anyone animates against it.

## Soucouyant result (2026-11-15)

Merged in PC batch 29 at d69d5d42: per-asset interactions (tags, grab points with hand shapes, sit areas, use zones); editor audit 39/39. Picture /media/development/Software/khymera-engine/showcase/editor/task158-6/interact-grip.png.
