# The surf demo (README.md, S-1207 G369-G373): a beach with breaking waves that every player computes from the
# shared clock, surfers who paddle, pop up, carve and wipe out, and nearby voice chat. The beach is Lua
# (scripts/surf_beach.lua); the spot and the board are data files the editor's Surf spot view edits (surf/).
set(GAME_NAME surf_demo)

khy_add_game(${GAME_NAME} main.cpp)
target_link_libraries(${GAME_NAME} PRIVATE khy_engine)
# Scripts run straight from this folder while you develop (save a file and the running game reloads it); the copy
# next to the executable is used when this folder isn't there (a game you've shipped).
target_compile_definitions(${GAME_NAME} PRIVATE
    GAME_SCRIPTS_SOURCE="${CMAKE_CURRENT_SOURCE_DIR}/scripts"
    GAME_SCRIPTS_INSTALLED="games/${GAME_NAME}/scripts")

engine_copy_runtime_file(${GAME_NAME} ${CMAKE_CURRENT_SOURCE_DIR}/game.json marketplace/${GAME_NAME}/game.json)
file(GLOB GAME_SCRIPT_FILES CONFIGURE_DEPENDS ${CMAKE_CURRENT_SOURCE_DIR}/scripts/*)
foreach(f ${GAME_SCRIPT_FILES})
    get_filename_component(fname ${f} NAME)
    engine_copy_runtime_file(${GAME_NAME} ${f} games/${GAME_NAME}/scripts/${fname})
endforeach()
# The spot and the board (surf.load / surf.board read <game>/surf/).
file(GLOB GAME_SURF_FILES CONFIGURE_DEPENDS ${CMAKE_CURRENT_SOURCE_DIR}/surf/*)
foreach(f ${GAME_SURF_FILES})
    get_filename_component(fname ${f} NAME)
    engine_copy_runtime_file(${GAME_NAME} ${f} games/${GAME_NAME}/surf/${fname})
endforeach()
foreach(shader cube.vert cube.frag glow.frag shadow.vert shadow.frag ocean.vert ocean.frag sky.vert sky.frag
               model.vert model_instanced.vert impostor_card.vert impostor_card.frag shadow_instanced.vert shadow_cutout.vert
               shadow_cutout_instanced.vert shadow_cutout.frag model.frag
               # the spray (khy::ParticleEffects)
               effect.vert effect_smoke.frag effect_spark.frag effect_glow.frag effect_flake.frag effect_ring.frag)
    engine_add_shader(${GAME_NAME} ${CMAKE_SOURCE_DIR}/engine/shaders/${shader})
endforeach()
# khy_use_ui: the RmlUi shaders and the Noto fonts (lobby, shell, voice HUD).
khy_use_ui(${GAME_NAME})
