khy_add_game(jiggle_demo src/main.cpp src/JiggleDemoModule.cpp)
target_link_libraries(jiggle_demo PRIVATE khy_engine)
engine_copy_runtime_file(jiggle_demo ${CMAKE_CURRENT_SOURCE_DIR}/game.json marketplace/jiggle_demo/game.json)
foreach(shader model.vert model_instanced.vert impostor_card.vert impostor_card.frag shadow_instanced.vert shadow_cutout.vert shadow_cutout_instanced.vert shadow_cutout.frag model.frag cube.vert cube.frag glow.frag translucent_absorb.frag translucent_light.frag impostor.vert impostor.frag shadow.vert shadow.frag hair.vert hair.frag hair_shadow.vert hair_points.comp hair_card.vert hair_card.frag)
    engine_add_shader(jiggle_demo ${CMAKE_SOURCE_DIR}/engine/shaders/${shader})
endforeach()
# The body: our CC0 Vitruvian woman, copied next to the executable with its licence note
# (the demo finds it with khy::findAssetFolder("assets/bodies")). The clips,
# assets/animations/UAL1_Standard.fbx, are copied by the engine library. The jelly scene needs nothing.
foreach(f vitruvian_voluptuous.glb LICENSE.txt)
    engine_copy_runtime_file(jiggle_demo ${CMAKE_SOURCE_DIR}/assets/bodies/${f} assets/bodies/${f})
endforeach()
# G262 r2: Quaternius' Universal Base Characters woman (CC0), the body the demo shows by default (r3: her eyes' and
# eyebrows' pictures too; the FBX names them, found next to it).
foreach(f Superhero_Female_FullBody.fbx T_Superhero_Female_Dark_BaseColor.png T_Eye_Brown.png T_Hair_2_BaseColor.png LICENSE.txt)
    engine_copy_runtime_file(jiggle_demo ${CMAKE_SOURCE_DIR}/assets/bodies/ubc_female/${f} assets/bodies/ubc_female/${f})
endforeach()
khy_use_ui(jiggle_demo)

# project layout (docs/PROJECTS.md): code in src/ and animation/, quoted includes resolve there
target_include_directories(jiggle_demo PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/src)
