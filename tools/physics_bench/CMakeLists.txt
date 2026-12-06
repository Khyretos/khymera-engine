# G261: the physics demo became this bench tool (no title, no menus, not in the demo list).
# The player is the starter game's (games/template/animation, the khy_player
# library), built from there so it keeps every improvement the
# starter game gets (task 135).
khy_add_game(khy_physics_bench src/main.cpp src/PhysicsDemoModule.cpp src/BodiesLab.cpp)
target_link_libraries(khy_physics_bench PRIVATE khy_player khy_engine)

# engine_copy_runtime_file is shared across every game's CMakeLists.txt
# — see its definition in the root CMakeLists.txt for why (a real
# Ninja "multiple rules generate the same output" conflict, found by
# hitting it, when this game and khy_demo_game each had their own
# separately-named copy of this same pattern).
foreach(font NotoSans-Regular.ttf NotoSans-Bold.ttf NotoSans-Italic.ttf NotoColorEmoji.ttf)
    engine_copy_runtime_file(khy_physics_bench ${CMAKE_SOURCE_DIR}/assets/fonts/${font} assets/fonts/${font})
endforeach()

# cube.vert/frag: reused directly by PhysicsModule for its own render
# bridge (see PhysicsModule.cpp's own comment on why — they already do
# exactly what a physics-driven mesh needs, no new shaders required).
# model*/shadow*: the player's mannequin (ModelModule), as in the starter game.
# rml_ui.vert/frag: UiModule's real Vulkan text rendering.
# debug.vert/frag: DebugDrawModule (the Bodies lab's scripted arm and arrows).
foreach(shader cube.vert cube.frag shadow.vert shadow.frag model.vert model_instanced.vert model.frag shadow_instanced.vert
               shadow_cutout.vert shadow_cutout_instanced.vert shadow_cutout.frag rml_ui.vert rml_ui.frag rml_gradient.frag
               debug.vert debug.frag)
    engine_add_shader(khy_physics_bench ${CMAKE_SOURCE_DIR}/engine/shaders/${shader})
endforeach()

# project layout (docs/PROJECTS.md): code in src/ and animation/, quoted includes resolve there
target_include_directories(khy_physics_bench PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/src)
