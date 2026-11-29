# The world algorithms showcase (README.md, task 165): one scene per world-building algorithm, several
# small demos in each, every scene a Lua file that doubles as its docs example (scripts/). The player is
# the starter game's (games/template/src/PlayerModule.cpp and PlayerBody.cpp), built from there so it keeps
# every improvement the starter game gets; the city scene's generator is the crowd demo's town
# ("city", demos/crowd_demo/src/CityGen.cpp and its pure-data sources), the same files ./khy gen compiles.
set(GAME_NAME worlds_demo)

khy_add_game(${GAME_NAME} main.cpp WorldsCity.cpp
    ${CMAKE_SOURCE_DIR}/games/template/src/PlayerModule.cpp ${CMAKE_SOURCE_DIR}/games/template/animation/PlayerBody.cpp ${CMAKE_SOURCE_DIR}/games/template/animation/PlayerGestures.cpp ${CMAKE_SOURCE_DIR}/games/template/animation/PlayerFingers.cpp ${CMAKE_SOURCE_DIR}/games/template/animation/PlayerCrawl.cpp
    ${CMAKE_SOURCE_DIR}/demos/crowd_demo/src/CityGen.cpp
    ${CMAKE_SOURCE_DIR}/demos/crowd_demo/src/TownLayout.cpp
    ${CMAKE_SOURCE_DIR}/demos/crowd_demo/src/TownBlueprint.cpp
    ${CMAKE_SOURCE_DIR}/demos/crowd_demo/src/CityKit.cpp
    ${CMAKE_SOURCE_DIR}/demos/crowd_demo/src/TownKit.cpp
    ${CMAKE_SOURCE_DIR}/demos/crowd_demo/src/TownDresser.cpp
    ${CMAKE_SOURCE_DIR}/demos/crowd_demo/src/TownGrammar.cpp
    ${CMAKE_SOURCE_DIR}/demos/crowd_demo/src/FloorPlan.cpp
    ${CMAKE_SOURCE_DIR}/demos/crowd_demo/src/TownRules.cpp
    ${CMAKE_SOURCE_DIR}/demos/crowd_demo/src/TownValidate.cpp
    ${CMAKE_SOURCE_DIR}/demos/crowd_demo/src/TownRegional.cpp
    ${CMAKE_SOURCE_DIR}/demos/crowd_demo/src/KitUv.cpp
    ${CMAKE_SOURCE_DIR}/demos/crowd_demo/src/RoomClutter.cpp
    ${CMAKE_SOURCE_DIR}/demos/crowd_demo/src/TownLife.cpp
    ${CMAKE_SOURCE_DIR}/demos/crowd_demo/src/Interiors.cpp)
target_include_directories(${GAME_NAME} PRIVATE ${CMAKE_SOURCE_DIR}/games/template/src ${CMAKE_SOURCE_DIR}/games/template/animation ${CMAKE_SOURCE_DIR}/demos/crowd_demo/src)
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
# The demo's own models, scenes and moods (none yet), found by name like the scripts.
file(GLOB_RECURSE GAME_DATA_FILES CONFIGURE_DEPENDS ${CMAKE_CURRENT_SOURCE_DIR}/models/* ${CMAKE_CURRENT_SOURCE_DIR}/scenes/* ${CMAKE_CURRENT_SOURCE_DIR}/moods/*)
foreach(f ${GAME_DATA_FILES})
    file(RELATIVE_PATH rel ${CMAKE_CURRENT_SOURCE_DIR} ${f})
    engine_copy_runtime_file(${GAME_NAME} ${f} games/${GAME_NAME}/${rel})
endforeach()
foreach(font NotoSans-Regular.ttf NotoSans-Bold.ttf NotoSans-Italic.ttf NotoColorEmoji.ttf)
    engine_copy_runtime_file(${GAME_NAME} ${CMAKE_SOURCE_DIR}/assets/fonts/${font} assets/fonts/${font})
endforeach()
foreach(shader cube.vert cube.frag glow.frag terrain.vert terrain.frag shadow.vert shadow.frag model.vert model_instanced.vert impostor_card.vert impostor_card.frag shadow_instanced.vert shadow_cutout.vert shadow_cutout_instanced.vert shadow_cutout.frag model.frag
               rml_ui.vert rml_ui.frag rml_gradient.frag sky.vert
               # the flames, embers, dust and splinters (khy::ParticleEffects), glass (drawTranslucent),
               # the town's instanced copies (depth prepass)
               effect.vert effect_smoke.frag effect_spark.frag effect_glow.frag effect_flake.frag effect_ring.frag
               translucent_absorb.frag translucent_light.frag translucent_refract.frag
               depth_prepass_instanced.vert depth_prepass.frag)
    engine_add_shader(${GAME_NAME} ${CMAKE_SOURCE_DIR}/engine/shaders/${shader})
endforeach()
