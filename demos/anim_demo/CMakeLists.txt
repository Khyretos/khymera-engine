kke_add_game(anim_demo src/main.cpp animation/AnimDemoModule.cpp)
target_link_libraries(anim_demo PRIVATE kke_engine)
engine_copy_runtime_file(anim_demo ${CMAKE_CURRENT_SOURCE_DIR}/game.json marketplace/anim_demo/game.json)
foreach(shader model.vert model_instanced.vert impostor_card.vert impostor_card.frag shadow_instanced.vert shadow_cutout.vert shadow_cutout_instanced.vert shadow_cutout.frag model.frag cube.vert cube.frag glow.frag shadow.vert shadow.frag
               translucent_absorb.frag translucent_light.frag)
    engine_add_shader(anim_demo ${CMAKE_SOURCE_DIR}/engine/shaders/${shader})
endforeach()
# The clips come from assets/animations/UAL1_Standard.fbx (and UAL2.fbx for
# the eight-way walk and run), found at runtime, never copied here.
kke_use_ui(anim_demo)

# project layout (docs/PROJECTS.md): code in src/ and animation/, quoted includes resolve there
target_include_directories(anim_demo PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/src ${CMAKE_CURRENT_SOURCE_DIR}/animation)
