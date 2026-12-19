khy_add_game(cloth_demo src/main.cpp src/ClothDemoModule.cpp)
target_link_libraries(cloth_demo PRIVATE khy_engine)
engine_copy_runtime_file(cloth_demo ${CMAKE_CURRENT_SOURCE_DIR}/game.json marketplace/cloth_demo/game.json)
foreach(shader cube.vert cube.frag glow.frag cloth.frag impostor.vert impostor.frag shadow.vert shadow.frag hair.vert hair.frag hair_shadow.vert hair_points.comp hair_card.vert hair_card.frag)
    engine_add_shader(cloth_demo ${CMAKE_SOURCE_DIR}/engine/shaders/${shader})
endforeach()
# Needs no assets: every scene is built from cloth, hair and simple shapes.
khy_use_ui(cloth_demo)

# project layout (docs/PROJECTS.md): code in src/ and animation/, quoted includes resolve there
target_include_directories(cloth_demo PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/src)
