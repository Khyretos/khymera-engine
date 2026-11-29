# Shared by the command demos (docs/COMMANDS.md): people (the UAL
# mannequin), input that turns into orders (mouse, controller, touch), the
# HUD with the radial wheel, and pack art when it is on this machine.
add_library(khy_command_kit STATIC animation/Humanoid.cpp src/Scenery.cpp src/CommandInput.cpp src/CommandHud.cpp)
target_include_directories(khy_command_kit PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/src ${CMAKE_CURRENT_SOURCE_DIR}/animation)
target_link_libraries(khy_command_kit PUBLIC khy_engine)

# Everything a command demo needs next to its executable.
function(command_kit_game target)
    engine_copy_runtime_file(${target} ${CMAKE_SOURCE_DIR}/games/command_kit/ui/command_hud.rml ui/command_hud.rml)
    engine_copy_runtime_file(${target} ${CMAKE_SOURCE_DIR}/demos/rmlui_demo/ui/theme.rcss ui/theme.rcss)
    foreach(font NotoSans-Regular.ttf NotoSans-Bold.ttf NotoColorEmoji.ttf)
        engine_copy_runtime_file(${target} ${CMAKE_SOURCE_DIR}/assets/fonts/${font} assets/fonts/${font})
    endforeach()
    foreach(shader cube.vert cube.frag glow.frag shadow.vert shadow.frag model.vert model_instanced.vert impostor_card.vert impostor_card.frag shadow_instanced.vert shadow_cutout.vert shadow_cutout_instanced.vert shadow_cutout.frag model.frag
                   rml_ui.vert rml_ui.frag rml_gradient.frag)
        engine_add_shader(${target} ${CMAKE_SOURCE_DIR}/engine/shaders/${shader})
    endforeach()
endfunction()
