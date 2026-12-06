# The wildlife farm (demos/farm_demo/README.md): you are a dog, the animals
# run on the AI core (khy::ai, docs/AI.md).
khy_add_game(farm_demo src/main.cpp src/FarmModule.cpp)
target_link_libraries(farm_demo PRIVATE khy_engine)
# scripts/farm.lua paints the land (G259): run from this folder while you develop (save and the farm repaints),
# from the copy next to the executable in a shipped game.
target_compile_definitions(farm_demo PRIVATE
    GAME_SCRIPTS_SOURCE="${CMAKE_CURRENT_SOURCE_DIR}/scripts"
    GAME_SCRIPTS_INSTALLED="games/farm_demo/scripts")
file(GLOB FARM_SCRIPT_FILES CONFIGURE_DEPENDS ${CMAKE_CURRENT_SOURCE_DIR}/scripts/*)
foreach(f ${FARM_SCRIPT_FILES})
    get_filename_component(fname ${f} NAME)
    engine_copy_runtime_file(farm_demo ${f} games/farm_demo/scripts/${fname})
endforeach()
engine_copy_runtime_file(farm_demo ${CMAKE_CURRENT_SOURCE_DIR}/game.json marketplace/farm_demo/game.json)
engine_copy_runtime_file(farm_demo ${CMAKE_CURRENT_SOURCE_DIR}/levels/farm.level.json levels/farm.level.json)
engine_copy_runtime_file(farm_demo ${CMAKE_SOURCE_DIR}/assets/scenes/farm.scene.json scenes/farm.scene.json)
# Quaternius' CC0 livestock (docs/DEPENDENCIES.md): the animals where the packs are not there, a web build say.
foreach(f Cow.fbx Horse.fbx Pig.fbx Sheep.fbx LICENSE.txt)
    engine_copy_runtime_file(farm_demo ${CMAKE_SOURCE_DIR}/assets/animals/quaternius/${f} assets/animals/quaternius/${f})
endforeach()
foreach(shader terrain.vert terrain.frag grass.vert grass.frag model.vert model_instanced.vert impostor_card.vert impostor_card.frag shadow_instanced.vert shadow_cutout.vert shadow_cutout_instanced.vert shadow_cutout.frag model.frag cube.vert cube.frag glow.frag impostor.vert impostor.frag shadow.vert shadow.frag)
    engine_add_shader(farm_demo ${CMAKE_SOURCE_DIR}/engine/shaders/${shader})
endforeach()
# The farm, the animals and the dog come from POLYGON Farm, POLYGON Dogs
# and Quaternius' Farm Animals, found at runtime (assets/synty/ or
# KHY_ASSETS_DIR); none of them is in the repository.
khy_use_ui(farm_demo)

# project layout (docs/PROJECTS.md): code in src/ and animation/, quoted includes resolve there
target_include_directories(farm_demo PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/src)
