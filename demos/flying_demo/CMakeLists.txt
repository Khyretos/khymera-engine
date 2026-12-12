# Flying (demos/flying_demo/README.md): stunt planes over a generated
# island, with gamepads, keyboard and mouse, or flight sticks.
khy_add_game(flying_demo src/main.cpp src/FlyingModule.cpp src/Flight.cpp src/Course.cpp src/Combat.cpp src/FlyNet.cpp src/Stunts.cpp src/World.cpp src/Planes.cpp src/Damage.cpp src/Players.cpp
              src/Net.cpp src/Hud.cpp src/Megastructures.cpp)
target_link_libraries(flying_demo PRIVATE khy_engine)
engine_copy_runtime_file(flying_demo ${CMAKE_CURRENT_SOURCE_DIR}/game.json marketplace/flying_demo/game.json)
engine_copy_runtime_file(flying_demo ${CMAKE_CURRENT_SOURCE_DIR}/levels/megastructures.level.json levels/megastructures.level.json)
engine_copy_runtime_file(flying_demo ${CMAKE_CURRENT_SOURCE_DIR}/ui/flying_hud.rml ui/flying_hud.rml)
engine_copy_runtime_file(flying_demo ${CMAKE_SOURCE_DIR}/assets/ui/theme.rcss ui/theme.rcss)
foreach(font NotoSans-Regular.ttf NotoSans-Bold.ttf NotoSans-Italic.ttf NotoColorEmoji.ttf)
    engine_copy_runtime_file(flying_demo ${CMAKE_SOURCE_DIR}/assets/fonts/${font} assets/fonts/${font})
endforeach()
foreach(shader cube.vert cube.frag glow.frag impostor.vert impostor.frag shadow.vert shadow.frag model.vert model_instanced.vert impostor_card.vert impostor_card.frag shadow_instanced.vert shadow_cutout.vert shadow_cutout_instanced.vert shadow_cutout.frag model.frag
               rml_ui.vert rml_ui.frag rml_gradient.frag effect.vert effect_smoke.frag effect_spark.frag
               effect_glow.frag effect_flake.frag effect_ring.frag)
    engine_add_shader(flying_demo ${CMAKE_SOURCE_DIR}/engine/shaders/${shader})
endforeach()
# The plane is Synty's POLYGON Stunt Plane pack, found at runtime in
# KHY_ASSETS_DIR (never committed); without it the planes are built from boxes.

# project layout (docs/PROJECTS.md): code in src/ and animation/, quoted includes resolve there
target_include_directories(flying_demo PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/src)
