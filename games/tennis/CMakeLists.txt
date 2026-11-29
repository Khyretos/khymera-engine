# Tennis (games/tennis/README.md): singles and doubles with a FEMFX soft
# rubber ball, against the CPU, on one screen or online.
khy_add_game(tennis src/main.cpp src/TennisModule.cpp src/Play.cpp src/Scene.cpp src/Hud.cpp src/Lobby.cpp src/Center.cpp src/Net.cpp src/NetTennis.cpp src/Court.cpp src/Rules.cpp src/Shot.cpp animation/Swing.cpp src/Strings.cpp src/Replay.cpp src/Bench.cpp src/Marks.cpp src/Ball.cpp src/Bot.cpp animation/Body.cpp src/Netting.cpp)
target_link_libraries(tennis PRIVATE khy_engine)
engine_copy_runtime_file(tennis ${CMAKE_CURRENT_SOURCE_DIR}/game.json marketplace/tennis/game.json)
engine_copy_runtime_file(tennis ${CMAKE_CURRENT_SOURCE_DIR}/ui/tennis_hud.rml ui/tennis_hud.rml)
engine_copy_runtime_file(tennis ${CMAKE_CURRENT_SOURCE_DIR}/textures/tennis_ball.png textures/tennis_ball.png)
engine_copy_runtime_file(tennis ${CMAKE_SOURCE_DIR}/demos/rmlui_demo/ui/theme.rcss ui/theme.rcss)
foreach(font NotoSans-Regular.ttf NotoSans-Bold.ttf NotoSans-Italic.ttf NotoColorEmoji.ttf)
    engine_copy_runtime_file(tennis ${CMAKE_SOURCE_DIR}/assets/fonts/${font} assets/fonts/${font})
endforeach()
# cloth/translucent_*: the see-through net and windscreens (drawTranslucent).
foreach(shader cube.vert cube.frag glow.frag cloth.frag translucent_absorb.frag translucent_light.frag impostor.vert impostor.frag
               shadow.vert shadow.frag model.vert model_instanced.vert impostor_card.vert impostor_card.frag shadow_instanced.vert shadow_cutout.vert shadow_cutout_instanced.vert shadow_cutout.frag model.frag rml_ui.vert rml_ui.frag
               rml_gradient.frag)
    engine_add_shader(tennis ${CMAKE_SOURCE_DIR}/engine/shaders/${shader})
endforeach()
# The players' bodies and clips (Quaternius' Universal Animation Library,
# CC0) are found at runtime in assets/animations/ (or KHY_ANIMATIONS_DIR).

# project layout (docs/PROJECTS.md): code in src/ and animation/, quoted includes resolve there
target_include_directories(tennis PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/src ${CMAKE_CURRENT_SOURCE_DIR}/animation)
