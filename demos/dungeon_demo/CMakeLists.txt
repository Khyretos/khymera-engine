# The dungeon by torchlight demo (README.md, task 133c): a Synty
# POLYGON_Dungeon cellar in near-total darkness, lit by the torch you
# carry. The level and its rules are Lua (scripts/dungeon.lua); the player
# is the starter game's (games/template/src/PlayerModule.cpp and PlayerBody.cpp),
# built from there so it keeps every improvement the starter game gets.
set(GAME_NAME dungeon_demo)

khy_add_game(${GAME_NAME} src/main.cpp src/Coop.cpp src/Online.cpp
    ${CMAKE_SOURCE_DIR}/games/template/src/PlayerModule.cpp ${CMAKE_SOURCE_DIR}/games/template/animation/PlayerBody.cpp ${CMAKE_SOURCE_DIR}/games/template/animation/PlayerGestures.cpp ${CMAKE_SOURCE_DIR}/games/template/animation/PlayerFingers.cpp ${CMAKE_SOURCE_DIR}/games/template/animation/PlayerCrawl.cpp)
target_include_directories(${GAME_NAME} PRIVATE ${CMAKE_SOURCE_DIR}/games/template/src ${CMAKE_SOURCE_DIR}/games/template/animation)
target_link_libraries(${GAME_NAME} PRIVATE khy_engine)
# Scripts run straight from this folder while you develop (save a file and
# the running game reloads it); the copy next to the executable is used
# when this folder isn't there (a game you've shipped).
target_compile_definitions(${GAME_NAME} PRIVATE
    GAME_SCRIPTS_SOURCE="${CMAKE_CURRENT_SOURCE_DIR}/scripts"
    GAME_SCRIPTS_INSTALLED="games/${GAME_NAME}/scripts")

engine_copy_runtime_file(${GAME_NAME} ${CMAKE_CURRENT_SOURCE_DIR}/game.json marketplace/${GAME_NAME}/game.json)
file(GLOB GAME_SCRIPT_FILES CONFIGURE_DEPENDS ${CMAKE_CURRENT_SOURCE_DIR}/scripts/*)
foreach(f ${GAME_SCRIPT_FILES})
    get_filename_component(fname ${f} NAME)
    engine_copy_runtime_file(${GAME_NAME} ${f} games/${GAME_NAME}/scripts/${fname})
endforeach()
# The demo's own mood (moods/dungeon.yaml), found by name like the scripts.
file(GLOB_RECURSE GAME_DATA_FILES CONFIGURE_DEPENDS ${CMAKE_CURRENT_SOURCE_DIR}/models/* ${CMAKE_CURRENT_SOURCE_DIR}/scenes/* ${CMAKE_CURRENT_SOURCE_DIR}/moods/* ${CMAKE_CURRENT_SOURCE_DIR}/prefabs/* ${CMAKE_CURRENT_SOURCE_DIR}/interactions.json)
foreach(f ${GAME_DATA_FILES})
    file(RELATIVE_PATH rel ${CMAKE_CURRENT_SOURCE_DIR} ${f})
    engine_copy_runtime_file(${GAME_NAME} ${f} games/${GAME_NAME}/${rel})
endforeach()
foreach(font NotoSans-Regular.ttf NotoSans-Bold.ttf NotoSans-Italic.ttf NotoColorEmoji.ttf)
    engine_copy_runtime_file(${GAME_NAME} ${CMAKE_SOURCE_DIR}/assets/fonts/${font} assets/fonts/${font})
endforeach()
foreach(shader cube.vert cube.frag glow.frag terrain.vert terrain.frag shadow.vert shadow.frag model.vert model_instanced.vert impostor_card.vert impostor_card.frag shadow_instanced.vert shadow_cutout.vert shadow_cutout_instanced.vert shadow_cutout.frag model.frag
               rml_ui.vert rml_ui.frag rml_gradient.frag sky.vert
               # the flames, embers and splinters (khy::ParticleEffects)
               effect.vert effect_smoke.frag effect_spark.frag effect_glow.frag effect_flake.frag effect_ring.frag)
    engine_add_shader(${GAME_NAME} ${CMAKE_SOURCE_DIR}/engine/shaders/${shader})
endforeach()

# project layout (docs/PROJECTS.md): code in src/ and animation/, quoted includes resolve there
target_include_directories(${GAME_NAME} PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/src)
