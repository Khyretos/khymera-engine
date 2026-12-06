khy_add_game(retarget_proof src/main.cpp animation/RetargetProofModule.cpp animation/AnimDemoModule.cpp)
target_link_libraries(retarget_proof PRIVATE khy_engine)
engine_copy_runtime_file(retarget_proof ${CMAKE_CURRENT_SOURCE_DIR}/game.json marketplace/retarget_proof/game.json)
foreach(shader model.vert model_instanced.vert impostor_card.vert impostor_card.frag shadow_instanced.vert shadow_cutout.vert shadow_cutout_instanced.vert shadow_cutout.frag model.frag cube.vert cube.frag glow.frag shadow.vert shadow.frag
               translucent_absorb.frag translucent_light.frag)
    engine_add_shader(retarget_proof ${CMAKE_SOURCE_DIR}/engine/shaders/${shader})
endforeach()
# The clips are found at runtime (assets/animations), never copied here. The one CC0 body comes along (as in
# jiggle_demo), so a copy without the other packs still has something to compare.
foreach(f vitruvian_voluptuous.glb LICENSE.txt)
    engine_copy_runtime_file(retarget_proof ${CMAKE_SOURCE_DIR}/assets/bodies/${f} assets/bodies/${f})
endforeach()
khy_use_ui(retarget_proof)

# project layout (docs/PROJECTS.md): code in src/ and animation/, quoted includes resolve there
target_include_directories(retarget_proof PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/src ${CMAKE_CURRENT_SOURCE_DIR}/animation)
