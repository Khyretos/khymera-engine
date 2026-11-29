# Procedural animation demo (demos/procedural_demo/README.md): creatures with
# no animation clips, walking on khy::ProceduralGait, hit reactions on Jolt
# joint motors (khy::ActiveRagdoll). Nothing to download: every creature is
# generated.
khy_add_game(procedural_demo src/main.cpp src/ProceduralDemoModule.cpp src/Tour.cpp)
target_link_libraries(procedural_demo PRIVATE khy_engine)
engine_copy_runtime_file(procedural_demo ${CMAKE_CURRENT_SOURCE_DIR}/game.json marketplace/procedural_demo/game.json)
engine_copy_runtime_file(procedural_demo ${CMAKE_CURRENT_SOURCE_DIR}/ui/tour_card.rml ui/tour_card.rml)
foreach(shader cube.vert cube.frag glow.frag shadow.vert shadow.frag)
    engine_add_shader(procedural_demo ${CMAKE_SOURCE_DIR}/engine/shaders/${shader})
endforeach()
khy_use_ui(procedural_demo)

# project layout (docs/PROJECTS.md): code in src/ and animation/, quoted includes resolve there
target_include_directories(procedural_demo PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/src)
