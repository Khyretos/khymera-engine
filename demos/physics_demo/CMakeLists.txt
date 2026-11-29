# The player is the starter game's (games/template/src/PlayerModule.cpp and
# PlayerBody.cpp), built from there so it keeps every improvement the
# starter game gets (task 135).
khy_add_game(physics_demo src/main.cpp src/PhysicsDemoModule.cpp src/BodiesLab.cpp
    ${CMAKE_SOURCE_DIR}/games/template/src/PlayerModule.cpp ${CMAKE_SOURCE_DIR}/games/template/animation/PlayerBody.cpp ${CMAKE_SOURCE_DIR}/games/template/animation/PlayerGestures.cpp ${CMAKE_SOURCE_DIR}/games/template/animation/PlayerFingers.cpp ${CMAKE_SOURCE_DIR}/games/template/animation/PlayerCrawl.cpp)
target_include_directories(physics_demo PRIVATE ${CMAKE_SOURCE_DIR}/games/template/src ${CMAKE_SOURCE_DIR}/games/template/animation)
target_link_libraries(physics_demo PRIVATE khy_engine)

# engine_copy_runtime_file is shared across every game's CMakeLists.txt
# — see its definition in the root CMakeLists.txt for why (a real
# Ninja "multiple rules generate the same output" conflict, found by
# hitting it, when this game and khy_demo_game each had their own
# separately-named copy of this same pattern).
foreach(font NotoSans-Regular.ttf NotoSans-Bold.ttf NotoSans-Italic.ttf NotoColorEmoji.ttf)
    engine_copy_runtime_file(physics_demo ${CMAKE_SOURCE_DIR}/assets/fonts/${font} assets/fonts/${font})
endforeach()
engine_copy_runtime_file(physics_demo ${CMAKE_CURRENT_SOURCE_DIR}/game.json marketplace/physics_demo/game.json)

# cube.vert/frag: reused directly by PhysicsModule for its own render
# bridge (see PhysicsModule.cpp's own comment on why — they already do
# exactly what a physics-driven mesh needs, no new shaders required).
# model*/shadow*: the player's mannequin (ModelModule), as in the starter game.
# rml_ui.vert/frag: UiModule's real Vulkan text rendering.
# debug.vert/frag: DebugDrawModule (the Bodies lab's scripted arm and arrows).
foreach(shader cube.vert cube.frag shadow.vert shadow.frag model.vert model_instanced.vert model.frag shadow_instanced.vert
               shadow_cutout.vert shadow_cutout_instanced.vert shadow_cutout.frag rml_ui.vert rml_ui.frag rml_gradient.frag
               debug.vert debug.frag)
    engine_add_shader(physics_demo ${CMAKE_SOURCE_DIR}/engine/shaders/${shader})
endforeach()

# project layout (docs/PROJECTS.md): code in src/ and animation/, quoted includes resolve there
target_include_directories(physics_demo PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/src)
