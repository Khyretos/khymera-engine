---
id: editor/roads-are-drawn-as-curves-and-baked-into-scene-models
title: "Roads are drawn as curves over the scene and baked into solid scene models"
area: editor
kind: technique
status: queued
date: 2026-12-19
tasks: [G781]
tags: [editor, paths, roads, spline, scene-content]
what: "A road, track or pavement is a path of points with widths and curve handles drawn in the Paths panel, kept beside the scene (paths/<scene>.paths.json), and baked into a road mesh that lies on the ground: a scene model with an exact collider. Level the ground is a terrain edit. The racing game's curve maths is the engine's catmullRomThrough."
why: "Only terrain comes from scripts (Kees 19 Dec): a road must be scene content the editor makes, selects and saves, and the KD street rebuild needs roads that follow the land. The engine had curves only inside the racing game."
how: "khy::Spline (Bezier, smooth handles from the neighbours, de Casteljau insert) samples by distance; splineRoadMesh lays a ribbon with edges on a ground callback asked near the curve; the editor's overlay drags points (on the ground), handles and width (on the flat at the point), each one undo step of the whole paths text; Bake writes .obj via hlodWriteObj and places it with an Exact body like Bake into scene."
purpose: "Draw a street by clicking the ground, bend and widen it by hand, and walk or drive on it at once, with no script and no rebuild."
proof: [engine/src/Spline.cpp, engine/src/modules/EditorPathsUi.cpp, tests/test_spline.cpp]
source: "EDITOR, LIST G781 19 Dec"
---

## How to check it

proof-recipe.md "G781 paths and roads". Tests Spline.* (the racing curve is checked to be exactly as before).

## Keep in mind

The paths file sits beside the scene, not in it: a scene's .kkb is made by flatc. A road baked again over an earlier
one writes over its mesh file, so undo brings the earlier copy back with the new mesh.
