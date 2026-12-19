khy_add_game(sandbox main.cpp SandboxModule.cpp PlayScripting.cpp Toys.cpp Walker.cpp)
target_link_libraries(sandbox PRIVATE khy_player khy_engine) # Walk mode's body is the shared player (Walker.h)
engine_copy_runtime_file(sandbox ${CMAKE_CURRENT_SOURCE_DIR}/game.json marketplace/sandbox/game.json)
# G265: Build mode's big buttons as data (SandboxModule::loadBuildBar).
engine_copy_runtime_file(sandbox ${CMAKE_CURRENT_SOURCE_DIR}/build_bar.json sandbox_build_bar.json)
# effect*: flames, smoke, sparks and chips (khy::ParticleEffects).
foreach(shader model.vert model_instanced.vert impostor_card.vert impostor_card.frag shadow_instanced.vert shadow_cutout.vert shadow_cutout_instanced.vert shadow_cutout.frag model.frag shadow.vert shadow.frag debug.vert debug.frag cube.vert cube.frag
               effect.vert effect_smoke.frag effect_spark.frag effect_glow.frag effect_flake.frag effect_ring.frag)
    engine_add_shader(sandbox ${CMAKE_SOURCE_DIR}/engine/shaders/${shader})
endforeach()
# The palette, the node graph editor and the menus are RmlUi: its fonts.
khy_use_ui(sandbox)
# Blocks from files (docs/PLAY_TO_MAKE.md "Blocks from files"): the
# launcher, trampoline, goal and maker are data, read at start.
file(GLOB sandbox_block_files CONFIGURE_DEPENDS ${CMAKE_CURRENT_SOURCE_DIR}/blocks/*.json ${CMAKE_CURRENT_SOURCE_DIR}/blocks/*.yml)
foreach(f ${sandbox_block_files})
    get_filename_component(n ${f} NAME)
    engine_copy_runtime_file(sandbox ${f} play_blocks/${n})
endforeach()
