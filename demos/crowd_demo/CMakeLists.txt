khy_add_game(crowd_demo src/main.cpp src/CrowdDemoModule.cpp src/CrowdDemoTown.cpp src/TownDresser.cpp src/TownKit.cpp src/TownBlueprint.cpp src/TownWalk.cpp src/TownGrammar.cpp src/FloorPlan.cpp src/RoomClutter.cpp src/TownRules.cpp src/TownValidate.cpp src/TownRegional.cpp src/KitUv.cpp src/TownLayout.cpp src/CityKit.cpp src/TownLife.cpp src/CrowdWorld.cpp src/Wildlife.cpp src/LimpKills.cpp src/Interiors.cpp)
target_link_libraries(crowd_demo PRIVATE khy_engine)
# The island and the sky (scripts/island.lua).
target_compile_definitions(crowd_demo PRIVATE
    GAME_SCRIPTS_SOURCE="${CMAKE_CURRENT_SOURCE_DIR}/scripts"
    GAME_SCRIPTS_INSTALLED="games/crowd_demo/scripts"
    CROWD_DATA_SOURCE="${CMAKE_CURRENT_SOURCE_DIR}/data"
    CROWD_DATA_INSTALLED="games/crowd_demo/data")
file(GLOB CROWD_SCRIPT_FILES CONFIGURE_DEPENDS ${CMAKE_CURRENT_SOURCE_DIR}/scripts/*)
foreach(f ${CROWD_SCRIPT_FILES})
    get_filename_component(fname ${f} NAME)
    engine_copy_runtime_file(crowd_demo ${f} games/crowd_demo/scripts/${fname})
endforeach()

# The edge's animals (data/wildlife.json: which models and clips from the Unity packs).
engine_copy_runtime_file(crowd_demo ${CMAKE_CURRENT_SOURCE_DIR}/data/wildlife.json games/crowd_demo/data/wildlife.json)
# The animals a sent copy draws: Quaternius' CC0 farm animals (cooked into the export with the packs' art).
engine_copy_runtime_file(crowd_demo ${CMAKE_CURRENT_SOURCE_DIR}/data/wildlife_shipped.json games/crowd_demo/data/wildlife_shipped.json)
engine_copy_runtime_file(crowd_demo ${CMAKE_CURRENT_SOURCE_DIR}/game.json marketplace/crowd_demo/game.json)
# What the furniture is for: its seats, beds and the staff behind its counters (khy/LifeSpots.h, row 31 step 2).
engine_copy_runtime_file(crowd_demo ${CMAKE_CURRENT_SOURCE_DIR}/interactions.json games/crowd_demo/interactions.json)
# The town's pieces (ModelModule) and the people (BigCrowdModule).
foreach(shader model.vert model_instanced.vert depth_prepass_instanced.vert depth_prepass.frag impostor_card.vert impostor_card.frag shadow_instanced.vert shadow_cutout.vert shadow_cutout_instanced.vert
               shadow_cutout.frag model.frag cube.vert cube.frag shadow.vert shadow.frag motion_objects.frag motion_instanced.vert
               crowd.vert crowd.frag crowd_card.vert crowd_card.frag crowd_shadow.vert crowd_motion.vert crowd_cull.comp crowd_sim.comp
               terrain.vert terrain.frag ocean.vert ocean.frag sky.vert sky.frag)
    engine_add_shader(crowd_demo ${CMAKE_SOURCE_DIR}/engine/shaders/${shader})
endforeach()
# POLYGON City is found at runtime (assets/synty/ or KHY_SYNTY_DIR), never
# copied or committed: it's licensed per user. Without it the animation
# library's mannequins walk a plain board.
khy_use_ui(crowd_demo)

# project layout (docs/PROJECTS.md): code in src/ and animation/, quoted includes resolve there
target_include_directories(crowd_demo PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/src)
