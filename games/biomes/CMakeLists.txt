# Biome showcase (games/biomes/README.md, ENG-F87): Lua only, on the
# engine's terrain, with Synty's NatureBiomes packs from assets/synty/.
set(GAME_NAME biomes)

khy_add_game(${GAME_NAME} main.cpp)
target_link_libraries(${GAME_NAME} PRIVATE khy_engine)
target_compile_definitions(${GAME_NAME} PRIVATE
    GAME_SCRIPTS_SOURCE="${CMAKE_CURRENT_SOURCE_DIR}/scripts"
    GAME_SCRIPTS_INSTALLED="games/${GAME_NAME}/scripts")

engine_copy_runtime_file(${GAME_NAME} ${CMAKE_CURRENT_SOURCE_DIR}/game.json marketplace/${GAME_NAME}/game.json)
# Subfolders too (scripts/hlod, scripts/timelines).
file(GLOB_RECURSE GAME_SCRIPT_FILES CONFIGURE_DEPENDS ${CMAKE_CURRENT_SOURCE_DIR}/scripts/*)
foreach(f ${GAME_SCRIPT_FILES})
    file(RELATIVE_PATH rel ${CMAKE_CURRENT_SOURCE_DIR} ${f})
    engine_copy_runtime_file(${GAME_NAME} ${f} games/${GAME_NAME}/${rel})
endforeach()
foreach(font NotoSans-Regular.ttf NotoSans-Bold.ttf NotoSans-Italic.ttf NotoColorEmoji.ttf)
    engine_copy_runtime_file(${GAME_NAME} ${CMAKE_SOURCE_DIR}/assets/fonts/${font} assets/fonts/${font})
endforeach()
foreach(shader cube.vert cube.frag glow.frag shadow.vert shadow.frag model.vert model_instanced.vert shadow_instanced.vert shadow_cutout.vert shadow_cutout_instanced.vert shadow_cutout.frag model.frag impostor_card.vert impostor_card.frag
               rml_ui.vert rml_ui.frag rml_gradient.frag)
    engine_add_shader(${GAME_NAME} ${CMAKE_SOURCE_DIR}/engine/shaders/${shader})
endforeach()
