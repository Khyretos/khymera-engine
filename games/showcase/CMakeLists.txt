# khy_demo: the walkable showcase (docs/ACTION_PLAN.md P1).
khy_add_game(khy_demo src/main.cpp src/ShowcaseModule.cpp src/StressTest.cpp src/SplitScreen.cpp src/Stations.cpp src/LavaStation.cpp src/Hud.cpp
    src/Geometry.cpp src/Spawner.cpp src/Carry.cpp src/Items.cpp src/InventoryScreen.cpp src/World.cpp src/Guns.cpp src/Range.cpp src/Vehicles.cpp src/Nature.cpp src/Parkour.cpp src/Online.cpp src/Weather.cpp src/Shots.cpp
    ${CMAKE_SOURCE_DIR}/demos/flying_demo/src/Flight.cpp) # the plane flies on the Flying demo's flight model
target_include_directories(khy_demo PRIVATE ${CMAKE_SOURCE_DIR}/demos/flying_demo/src)
target_link_libraries(khy_demo PRIVATE khy_engine)
engine_copy_runtime_file(khy_demo ${CMAKE_CURRENT_SOURCE_DIR}/game.json marketplace/showcase/game.json)
# The kinds of item (khy::ItemCatalog): names, sizes in the bag, weights, slots.
engine_copy_runtime_file(khy_demo ${CMAKE_CURRENT_SOURCE_DIR}/data/items.json data/items.json)
# Lua scripts (ScriptModule). The copy in bin/runtime/scripts/ is what runs; set
# KHY_SCRIPTS_DIR=<repo>/games/showcase/scripts to edit the originals live.
if(ENGINE_ENABLE_LUA)
    engine_copy_runtime_file(khy_demo ${CMAKE_CURRENT_SOURCE_DIR}/scripts/toys.lua scripts/toys.lua)
    # Day and night (9:00, a 15 minute day); the host sends its clock to every client (ScriptClock).
    engine_copy_runtime_file(khy_demo ${CMAKE_CURRENT_SOURCE_DIR}/scripts/daynight.lua scripts/daynight.lua)
    # The firing range's middle lane on Jolt (builds without FEMFX): glass, a plank, stone walls.
    engine_copy_runtime_file(khy_demo ${CMAKE_CURRENT_SOURCE_DIR}/scripts/range_breakables.lua scripts/range_breakables.lua)
    # Break the targets (G248: a section of the showcase), started at its stand at the range. Its files stay in
    # games/first_lua_game/scripts, the "your first game in Lua" project the manual, tools and profile suite run.
    foreach(f targets.lua targets_hud.rml)
        engine_copy_runtime_file(khy_demo ${CMAKE_SOURCE_DIR}/games/first_lua_game/scripts/${f} scripts/${f})
    endforeach()
endif()
# RmlUi (UiModule): script documents (ui.* in Lua) and the HUD.
foreach(font NotoSans-Regular.ttf NotoSans-Bold.ttf NotoSans-Italic.ttf NotoColorEmoji.ttf)
    engine_copy_runtime_file(khy_demo ${CMAKE_SOURCE_DIR}/assets/fonts/${font} assets/fonts/${font})
endforeach()
foreach(shader rml_ui.vert rml_ui.frag rml_gradient.frag)
    engine_add_shader(khy_demo ${CMAKE_SOURCE_DIR}/engine/shaders/${shader})
endforeach()
foreach(shader model.vert model_instanced.vert impostor_card.vert impostor_card.frag shadow_instanced.vert shadow_cutout.vert shadow_cutout_instanced.vert shadow_cutout.frag model.frag shadow.vert shadow.frag cube.vert cube.frag glow.frag terrain.vert terrain.frag ocean.vert ocean.frag sky.vert sky.frag impostor.vert impostor.frag fluid_depth.frag fluid_particle.vert fluid_particle_wide.vert fluid_blur.comp fluid_composite.frag fluid_thickness.frag fluid_water.frag
               effect.vert effect_smoke.frag effect_spark.frag effect_glow.frag effect_flake.frag effect_ring.frag # effect_*: particles (guns, blasts)
               translucent_absorb.frag translucent_light.frag) # sphere impostors (khy/SphereImpostors.h): the editor opens any project, so it has them too
    engine_add_shader(khy_demo ${CMAKE_SOURCE_DIR}/engine/shaders/${shader})
endforeach()
# Character animations (Quaternius' Universal Animation Library, CC0) are
# found at runtime in assets/animations/ (see ShowcaseModule::setupPlayer).
# RmlUi HUD and pause menu, with the UI showcase's theme.
foreach(f showcase_hud.rml showcase_spawn.rml showcase_inventory.rml showcase_map.rml) # prefixed: other games ship a hud.rml in the same ui/
    engine_copy_runtime_file(khy_demo ${CMAKE_CURRENT_SOURCE_DIR}/ui/${f} ui/${f})
endforeach()
engine_copy_runtime_file(khy_demo ${CMAKE_SOURCE_DIR}/assets/ui/theme.rcss ui/theme.rcss)
# Synty art around the stations: a scene placed on the course itself. It
# names pack assets only; without the packs the course stays plain.
engine_copy_runtime_file(khy_demo ${CMAKE_CURRENT_SOURCE_DIR}/course_art.scene.json course/course_art.scene.json)
# The shared scenes (Farm, Forest trail, Town block) next to the game, so a
# packaged game or a macOS .app has them without the repository around it.
file(GLOB khy_demo_scenes CONFIGURE_DEPENDS ${CMAKE_SOURCE_DIR}/assets/scenes/*.scene.json)
foreach(f ${khy_demo_scenes})
    get_filename_component(name ${f} NAME)
    engine_copy_runtime_file(khy_demo ${f} scenes/${name})
endforeach()

# project layout (docs/PROJECTS.md): code in src/ and animation/, quoted includes resolve there
target_include_directories(khy_demo PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/src)
