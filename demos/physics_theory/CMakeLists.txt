khy_add_game(physics_theory src/main.cpp src/PhysicsTheoryModule.cpp src/TheoryShapes.cpp src/TheoryBench.cpp src/TheoryRaid.cpp)
target_link_libraries(physics_theory PRIVATE khy_engine)
engine_copy_runtime_file(physics_theory ${CMAKE_CURRENT_SOURCE_DIR}/game.json marketplace/physics_theory/game.json)
foreach(shader model.vert model_instanced.vert impostor_card.vert impostor_card.frag shadow_instanced.vert shadow_cutout.vert shadow_cutout_instanced.vert shadow_cutout.frag model.frag impostor.vert impostor.frag shadow.vert shadow.frag)
    engine_add_shader(physics_theory ${CMAKE_SOURCE_DIR}/engine/shaders/${shader})
endforeach()
khy_use_ui(physics_theory)

# project layout (docs/PROJECTS.md): code in src/, quoted includes resolve there
target_include_directories(physics_theory PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/src)
