# Khymera Crowds: src/

The C++ of Khymera Crowds. It uses only the engine's API (`khy/...`); no SDL, RmlUi, ImGui or Vulkan header is included here
(`python3 tools/ci/check_layer.py` checks that). Quoted includes resolve across `src/` and `animation/`.

- `CityGen.cpp`: The crowd demo's town as a world generator (CityGen.h, task 170).
- `CityGen.h`: The crowd demo's town as a world generator (task 170, khy/Gen.h, docs/WORLD_GENERATORS.md):
- `CityKit.cpp`: The town's street pieces by kit tag (CityKit.h, task 171).
- `CityKit.h`: The town's street pieces by kit tag (task 171, docs/KITS.md): the roads, pavements, lamps,
- `CrowdDemoModule.cpp`: (no summary line yet)
- `CrowdDemoModule.h`: Crowds (demos/crowd_demo/README.md, docs/BIG_CROWDS.md): thousands of
- `CrowdDemoTown.cpp`: The crowd demo's modular buildings and its lights at night (task 133,
- `CrowdWorld.cpp`: (no summary line yet)
- `CrowdWorld.h`: The crowd demo's world (demos/crowd_demo/README.md "World"): the big crowd's
- `FloorPlan.cpp`: (no summary line yet)
- `FloorPlan.h`: Floor plans for the town's houses and flats (task 156c, docs/LIVING_TOWN.md "Floor plans";
- `Interiors.cpp`: (no summary line yet)
- `Interiors.h`: Furnished rooms for the crowd demo (docs/LIVING_TOWN.md "Interiors"):
- `KitUv.cpp`: (no summary line yet)
- `KitUv.h`: Task 156f: walls that read as one surface. Kees 2026-11-15: "you can see seams between placed walls".
- `RoomClutter.cpp`: (no summary line yet)
- `RoomClutter.h`: Task 156d: the small things that make a room lived in (and a garden used), placed by Wave Function
- `TownBlueprint.cpp`: (no summary line yet)
- `TownBlueprint.h`: The town's inside walls as the one building model (task 158-9b, khy/Blueprint.h): what the floor plans
- `TownDresser.cpp`: The town kit's models (TownDresser.h): moved from CrowdDemoTown.cpp (task 165b) so the crowd
- `TownDresser.h`: The town kit's models (TownKit.h): each kit role's piece from the Synty packs (POLYGON Shops,
- `TownGrammar.cpp`: (no summary line yet)
- `TownGrammar.h`: The town's building grammar (task 156b, docs/LIVING_TOWN.md "Varied buildings and the suburb";
- `TownKit.cpp`: (no summary line yet)
- `TownKit.h`: Buildings made from a modular kit (docs/LIVING_TOWN.md "Buildings"): the
- `TownLayout.cpp`: (no summary line yet)
- `TownLayout.h`: The crowd demo's town (demos/crowd_demo/README.md): a grid of city blocks
- `TownLife.cpp`: (no summary line yet)
- `TownLife.h`: The crowd demo's town as khy::LifeSim sees it (docs/LIVING_TOWN.md): every
- `TownRules.cpp`: (no summary line yet)
- `TownRules.h`: The town's rule sets (task 156e, docs/LIVING_TOWN.md "Rules per kind"): one per kind of generation,
- `TownStream.h`: (no summary line yet)
- `TownValidate.cpp`: (no summary line yet)
- `TownValidate.h`: What every generated building must pass, whatever rules made it (task 156e, docs/LIVING_TOWN.md
- `TownWalk.cpp`: (no summary line yet)
- `TownWalk.h`: Task 156k: walking through a building without passing through its walls
- `Wildlife.cpp`: (no summary line yet)
- `Wildlife.h`: The wild edge of the crowd demo's island (docs/WILDLIFE.md): a ring of
- `main.cpp`: Crowds: thousands of POLYGON City people in a small town, and a plane of
