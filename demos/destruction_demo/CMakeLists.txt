# The destruction demo (README.md), made from the starter template.
set(GAME_NAME destruction_demo)

# The player is the starter game's (games/template), built from there so it keeps every improvement the
# starter game gets; the tools use its hooks for the hands, the spine and the camera.
khy_add_game(${GAME_NAME} main.cpp DestructionDemoModule.cpp Demolition.cpp Arsenal.cpp Tools.cpp Sledge.cpp
    ${CMAKE_SOURCE_DIR}/games/template/src/PlayerModule.cpp ${CMAKE_SOURCE_DIR}/games/template/animation/PlayerBody.cpp ${CMAKE_SOURCE_DIR}/games/template/animation/PlayerGestures.cpp ${CMAKE_SOURCE_DIR}/games/template/animation/PlayerFingers.cpp ${CMAKE_SOURCE_DIR}/games/template/animation/PlayerCrawl.cpp)
target_include_directories(${GAME_NAME} PRIVATE ${CMAKE_CURRENT_SOURCE_DIR} ${CMAKE_SOURCE_DIR}/games/template/src ${CMAKE_SOURCE_DIR}/games/template/animation)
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
# The game's own models, scenes and moods (models/, assets/scenes/ and moods/, any
# subfolders): models.load, scene.load and mood.set find them by name, and
# the F4 scene editor and the live editor (F2) save into them here while
# you develop. Copied next to the executable like the scripts.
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
               # dust and sparks (khy::ParticleEffects), glass (drawTranslucent)
               impostor.vert impostor.frag
               effect.vert effect_smoke.frag effect_spark.frag effect_glow.frag effect_flake.frag effect_ring.frag
               translucent_absorb.frag translucent_light.frag translucent_refract.frag)
    engine_add_shader(${GAME_NAME} ${CMAKE_SOURCE_DIR}/engine/shaders/${shader})
endforeach()
