---
id: destruction/a-low-poly-panel-needs-more-corners-where-it-dents
title: A low-poly panel needs more corners where it dents, cut alike on both sides of every seam
area: destruction
kind: fix
status: queued
date: 2026-12-19
tasks: [200, G438]
tags: [vehicles, dents, metal, synty, mesh, refine, tyres, crack]
purpose: Car crashes look like bent metal on any low-poly model, without remaking the art.
what: "Kees 2026-11-15 (racing): crashes do not dent like metal and the wheels do not flex like tyres. The engine already pressed G438's dents into the drawn body, but a Synty door is four corners: moving the vertices near a hit showed nothing."
why: "A dent can only bend the corners a mesh has. Cutting a model finer everywhere costs memory on every car (a 4.5 m body at 10 cm edges is 24,000 triangles, three corners each); cutting each triangle on its own leaves T-junctions that open as cracks once the corners move."
how: "khy/VehicleFlex.h: refineNear cuts only triangles within the dent's reach (any of the triangle, not its corners: a door hit in its middle has no corner near the hit) on their longest edge, and any triangle on an edge some face already cut cuts it too, across mesh parts, so every seam stays closed (edges named by their ends' places, the soup's copies of a corner being one place). Then dentMetal pushes with a flat bottom and steep rim, normals turned with each face. Tyres: tyreDeflection from load and air, flexTyre flattens the tread on the road and bulges the sidewalls, the wheel drawn lower by the squash."
source: engine/src/VehicleFlex.cpp; tests/test_vehicle_flex.cpp; engine/src/modules/ScriptVehicles.cpp
---

Before/after on one car: KHY_VEHICLE_METAL=0 (old) against the default, the same crash. Untested until the PC gate and film.
