---
id: editor/world-blueprint-three-panes
title: World Blueprint - graph, grid and 3D of one generated world, picked and edited together
area: editor
kind: technique
status: merged
date: 2026-11-16
tasks: [174]
tags: [editor, world blueprint, generator, graph, grid, navmesh, colliders, stage slider, playtest, gen]
what: A generated world could be seen only as pieces in the scene or as a printed map; its room graph, its walls and its colliders and navmesh were never seen together, and nothing showed it being built stage by stage.
why: "Kees: the blueprint editing of worlds where you can see the buildings and the collisions and everything together, working together and generating as well."
how: "kke/WorldBlueprint.h turns one layout plus its hand edits into a graph (nodes by depth, hand-edit counts, links a removed wall opened), 3D boxes (floors, blueprint walls and doors, items, colliders) and navmesh input. EditorWorldBlueprintUi.cpp runs the generator up to the slider's stage and builds the navmesh on a worker (std::async), and draws the three panes with one shared pick (room, cell, wall key). Edits go through the same blueprint edits as 158-9 (the scene's world when placed, else the file). worldview::setGraphSource is the hook for kke::dep."
purpose: See and fix a generated world's structure, walls and walkability in one place while it generates.
settings:
  - name: navmesh cell
    default: "layout cell / 12 (at least 0.2 m)"
    range: "EditorWorldBlueprintUi.cpp dress()"
    does: fine enough that a wall stays a wall in the navmesh
  - name: play stages step
    default: "0.8 s"
    range: "worldBlueprintPlayStages"
    does: how long each stage shows while Play stages runs
proof: [showcase/editor/task174/]
---

## What happened

Task 170 gave every generator stages and a stop-after, 158-9 gave the
dungeon and WFC generators a blueprint, but there was no place to see a
world's graph, plan and 3D side by side, or to watch it being built.

## The fix

`kke/WorldBlueprint.h` / `WorldBlueprint.cpp` (graph, boxes, navmesh
input, stage names, the kke::dep hook), `EditorWorldBlueprintUi.cpp` (the
window, its bar and three panes), palette commands `view.worldBlueprint`
and `worldBlueprint.*`, and `ScriptModule::blueprintEditsOnDisk` /
`saveBlueprintEditsOnDisk` for worlds that are not placed.

## How to check it

`WorldBlueprint.*` tests. By hand:
`KKE_OPTION_GENERATED=1 KKE_EDITOR=1 ./kke demo dungeon_demo`, then
View > World Blueprint: all three panes show the same dungeon; Play stages
builds it step by step; Alt+click a wall in the grid and it goes from the
3D pane and the scene, and its room in the graph says "1 hand edit".

## Lesson

Give every view of a generated world one source (the layout plus the hand
edits) and one shared pick, and rebuild the derived parts (boxes, graph,
navmesh) from it on a worker after each change. The panes then cannot
disagree, and the editor never waits for the generator.
