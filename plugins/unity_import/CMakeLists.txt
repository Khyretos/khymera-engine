khy_add_game(unity_import src/main.cpp src/UnityImportDemoModule.cpp src/UnityStore.cpp src/CloseUp.cpp)
target_link_libraries(unity_import PRIVATE khy_engine)
foreach(shader model.vert model_instanced.vert impostor_card.vert impostor_card.frag shadow_instanced.vert shadow_cutout.vert shadow_cutout_instanced.vert shadow_cutout.frag model.frag cube.vert cube.frag glow.frag shadow.vert shadow.frag
               sky.vert effect.vert effect_smoke.frag effect_spark.frag effect_glow.frag effect_flake.frag effect_ring.frag effect_trail.vert effect_trail.frag)
    engine_add_shader(unity_import ${CMAKE_SOURCE_DIR}/engine/shaders/${shader})
endforeach()
# The packs come from assets/unity-store (Kees's Unity Asset Store library,
# paid, git-ignored), found at runtime, never copied here. The mannequin is
# assets/animations/UAL1_Standard.fbx (CC0).
khy_use_ui(unity_import)

# project layout (docs/PROJECTS.md): code in src/ and animation/, quoted includes resolve there
target_include_directories(unity_import PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/src)
