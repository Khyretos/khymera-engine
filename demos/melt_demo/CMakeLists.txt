khy_add_game(melt_demo src/main.cpp src/MeltDemoModule.cpp)
target_link_libraries(melt_demo PRIVATE khy_engine)
engine_copy_runtime_file(melt_demo ${CMAKE_CURRENT_SOURCE_DIR}/game.json marketplace/melt_demo/game.json)
# The blocks as data (G263): the demo reads games/melt_demo/data/melt_presets.json beside the program.
engine_copy_runtime_file(melt_demo ${CMAKE_CURRENT_SOURCE_DIR}/data/melt_presets.json games/melt_demo/data/melt_presets.json)
foreach(shader cube.vert glow.frag impostor.vert impostor.frag shadow.vert shadow.frag sky.vert fluid_depth.frag fluid_particle.vert fluid_particle_wide.vert fluid_blur.comp fluid_composite.frag fluid_thickness.frag fluid_water.frag)
    engine_add_shader(melt_demo ${CMAKE_SOURCE_DIR}/engine/shaders/${shader})
endforeach()
khy_use_ui(melt_demo)

# project layout (docs/PROJECTS.md): code in src/ and animation/, quoted includes resolve there
target_include_directories(melt_demo PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/src)
