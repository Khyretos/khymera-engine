# kke_input_smoke: plays a menu, a HUD, a text field, a tool panel and a pause menu the way a
# person does (real window events: mouse, keys, text, a pad) and says which of them heard it
# (main.cpp's top comment, docs/TEST_HARNESS.md "Input smoke test"). tools/ci/check_input_smoke.py
# runs it on a virtual display.
kke_add_game(kke_input_smoke main.cpp)
target_link_libraries(kke_input_smoke PRIVATE kke_engine)
# Next to the other tools, not among the games (the benchmark and the launcher list bin/games).
kke_set_program_kind(kke_input_smoke tools)
foreach(font NotoSans-Regular.ttf NotoSans-Bold.ttf NotoSans-Italic.ttf NotoColorEmoji.ttf)
    engine_copy_runtime_file(kke_input_smoke ${CMAKE_SOURCE_DIR}/assets/fonts/${font} assets/fonts/${font})
endforeach()
foreach(shader cube.vert cube.frag shadow.vert shadow.frag rml_ui.vert rml_ui.frag rml_gradient.frag)
    engine_add_shader(kke_input_smoke ${CMAKE_SOURCE_DIR}/engine/shaders/${shader})
endforeach()
