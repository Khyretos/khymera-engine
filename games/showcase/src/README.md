# Khymera Showcase: src/

The C++ of Khymera Showcase. It uses only the engine's API (`khy/...`); no SDL, RmlUi, ImGui or Vulkan header is included here
(`python3 tools/ci/check_layer.py` checks that). Quoted includes resolve across `src/` and `animation/`.

- `Carry.cpp`: Picking things up in khy_demo (Kees, 2026-09-28: "id like to be able to
- `Geometry.cpp`: the level's meshes (floor, walls, ramps, the trick course)
- `Geometry.h`: Plain shapes for khy_demo's level and props, vertex-coloured (the
- `Guns.cpp`: Guns, grenades and explosions in khy_demo (Kees, 2026-10-03: "a gun to
- `Hud.cpp`: khy_demo's RmlUi HUD (docs/ACTION_PLAN.md 1.4, issue #12) and its rows in the
- `InventoryScreen.cpp`: khy_demo's bag (Kees, 2026-09-28: "a grid like escape from tarkof or
- `Items.cpp`: Items in khy_demo (Kees, 2026-09-28: "an inventory something akin to a
- `LavaStation.cpp`: the lava basin: a melting block under pouring lava
- `LavaStation.h`: LavaStation: the basin and its block
- `Layout.h`: Where khy_demo's stations are (one place, so the level, the stress
- `Nature.cpp`: The nature park and the snow field (Kees, 2026-10-03: "a Synty nature
- `NetEvents.h`: khy_demo's game events and spawned-object descriptions (NetModule
- `Online.cpp`: Spawning and carrying online (Kees's showcase list: "online for
- `Parkour.cpp`: The parkour park (layout::kZones[1], north of the yard): Kees, 2026-10-03,
- `Parts.h`: the shared bits of the showcase's parts (small structs the .cpp files use)
- `Range.cpp`: The firing range (Kees, 2026-10-03: "a gun to shoot things and see
- `ShowcaseModule.cpp`: the module: character, camera, input, the frame, and the F1 developer panel (khy::ui::Panel)
- `ShowcaseModule.h`: ShowcaseModule: every system the showcase touches, as members
- `Spawner.cpp`: khy_demo's spawn menu (Kees, 2026-09-28: "rb spawns boxes but i cannot
- `SplitScreen.cpp`: Split screen (docs/ACTION_PLAN.md 1.3): up to four players on one machine,
- `Stations.cpp`: khy_demo's stations (docs/ACTION_PLAN.md 1.4, issue #12). The lava basin
- `StressTest.cpp`: The end-user stress test (docs/ACTION_PLAN.md 1.7). Same script on every
- `Vehicles.cpp`: Cars and the plane (Kees, 2026-10-03: "drivable cars, flyable planes").
- `Weather.cpp`: khy_demo's weather and ground mist (Kees, 2026-11-12: "a demo with a
- `World.cpp`: khy_demo's open world (Kees, 2026-09-28: "this demo is a complete
- `main.cpp`: khy_demo: the executable and its module list
