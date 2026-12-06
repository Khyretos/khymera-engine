# The ropes and chains demo (README.md, task 153): hanging chains, a wrecking ball on a linked chain
# (the chain of task 144d), a rope bridge, a swing and crates tied with rope. Links are bodies held by
# joints (Lua physics.joint), so they collide with each other and the world. The scenes are Lua
# (scripts/ropes.lua); there is no player: the camera is the demo's or the drone camera (F4).
set(GAME_NAME ropes_demo)

khy_add_game(${GAME_NAME} main.cpp)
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
foreach(font NotoSans-Regular.ttf NotoSans-Bold.ttf NotoSans-Italic.ttf NotoColorEmoji.ttf)
    engine_copy_runtime_file(${GAME_NAME} ${CMAKE_SOURCE_DIR}/assets/fonts/${font} assets/fonts/${font})
endforeach()
foreach(shader cube.vert cube.frag glow.frag terrain.vert terrain.frag shadow.vert shadow.frag model.vert model_instanced.vert impostor_card.vert impostor_card.frag shadow_instanced.vert shadow_cutout.vert shadow_cutout_instanced.vert shadow_cutout.frag model.frag
               rml_ui.vert rml_ui.frag rml_gradient.frag sky.vert
               # the dust and sparks of a hit (khy::ParticleEffects)
               effect.vert effect_smoke.frag effect_spark.frag effect_glow.frag effect_flake.frag effect_ring.frag)
    engine_add_shader(${GAME_NAME} ${CMAKE_SOURCE_DIR}/engine/shaders/${shader})
endforeach()
