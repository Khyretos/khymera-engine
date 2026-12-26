---
id: world/generated-towns-dress-their-kit-in-cpp
title: A generated town dresses its kit in C++, from one shared dresser
area: world
kind: fix
status: merged
date: 2026-11-15
tasks: [165b]
tags: [city, kit, synty, generator, instancing, model limit, lua, crowd demo, worlds demo]
what: "The worlds demo's city scene drew its buildings as coloured boxes and hit the per-script limit (this script already has 2000 models) 814 times in the 4 x 4 block town."
why: The generator's layout carries the buildings only as kit markers; the code that turns them into Synty pieces lived inside the crowd demo's module, and the street pieces alone were ~2800 Lua spawns against a 2000 limit.
how: The crowd demo's kit code moved to demos/crowd_demo/TownDresser (both demos use it); the city generator keeps each town's full kit pieces by its command (recentCityKit); the worlds demo's city.kit(layout.command) spawns them in C++, 1500 a frame; models.limit(n) lets a script that places a generated world own more than 2000 models.
purpose: Any generator whose output is markers for a kit; dress it once in C++ from shared code, not per piece in Lua and not twice in two demos.
settings:
  - name: city.kit perFrame
    default: 1500
    range: 50 to 100000
    does: Kit pieces spawned per frame, so a big town never costs one long frame.
  - name: models.limit
    default: "2000 (maxModelsPerScript)"
    range: 1 to 50000
    does: How many models one script may own; the worlds frame asks for 8000.
proof: [demos/crowd_demo/src/TownDresser.h, demos/crowd_demo/src/TownDresser.cpp, demos/crowd_demo/src/CityGen.cpp, demos/worlds_demo/WorldsCity.cpp, demos/worlds_demo/scripts/scene_10_city.lua, engine/src/modules/ScriptBindings.cpp]
---

## What happened

Task 165's city scene showed the grammar's decisions as boxes in each role's
colour (brick, blue window, wood door) and, in the full town, stopped placing
street pieces at 2000 models.

## The fix

1. `TownDresser` (demos/crowd_demo): each role's model from POLYGON Shops,
   Office, Town and Shopping Plaza, fitted to the 2.5 m x 3 m frame, glass left
   out, tiling surfaces seamless, the stand-in boxes, gable roofs, stairs and lift
   cars; and `piece(KitPiece)` for its model, transform and style tint. The
   crowd demo's own code moved there unchanged.
2. The "city" generator keeps the last three towns' `KitPiece` lists by their
   command (`recentCityKit`), since the layout's markers lack each piece's
   variant, style, size and facade kit.
3. `city.kit(layout.command, {storeys, inside, roofs})` in the worlds demo
   (WorldsCity.cpp) queues those pieces and spawns them in C++; the renderer
   instances the copies. The modules' merged boxes stay as invisible walls to
   walk against.
4. `models.limit(8000)` in worlds.lua for the street pieces, lamps and trees.

## How to check it

`KHY_OPTION_SCENE=city KHY_OPTION_DEMO=3 ./khy demo worlds`: the town's
buildings in their Synty walls, windows, shop fronts and roofs; the log says
"city kit: N pieces" and no maxModelsPerScript line.

## Lesson

A generator emits markers; dress them in one shared place in C++, and let the
scripts that place a whole generated world say how many models they need.

## Soucouyant result (2026-11-15)

Merged in PC batch 29 at d69d5d42 (3093 pass, 0 warnings): worlds_demo at 716 fps with 0 Vulkan validation errors, the tour closes by itself; one first-build hitch of 238 ms remains. Pictures /media/development/Software/khymera-engine/showcase/3d-gameplay/task165b/.
