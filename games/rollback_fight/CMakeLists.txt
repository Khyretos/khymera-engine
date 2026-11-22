# Rollback Fight (games/rollback_fight/README.md): one on one over the
# internet with rollback netcode (kke/net/RollbackLink.h).
kke_add_game(rollback_fight src/main.cpp src/RollbackFightModule.cpp src/Sim.cpp src/Draw.cpp src/Hud.cpp)
target_link_libraries(rollback_fight PRIVATE kke_engine)
engine_copy_runtime_file(rollback_fight ${CMAKE_CURRENT_SOURCE_DIR}/game.json marketplace/rollback_fight/game.json)
engine_copy_runtime_file(rollback_fight ${CMAKE_CURRENT_SOURCE_DIR}/ui/rbf_hud.rml ui/rbf_hud.rml)
engine_copy_runtime_file(rollback_fight ${CMAKE_SOURCE_DIR}/demos/rmlui_demo/ui/theme.rcss ui/theme.rcss)
foreach(font NotoSans-Regular.ttf NotoSans-Bold.ttf NotoSans-Italic.ttf NotoColorEmoji.ttf)
    engine_copy_runtime_file(rollback_fight ${CMAKE_SOURCE_DIR}/assets/fonts/${font} assets/fonts/${font})
endforeach()
foreach(shader cube.vert cube.frag shadow.vert shadow.frag model.vert model_instanced.vert shadow_instanced.vert shadow_cutout.vert shadow_cutout_instanced.vert shadow_cutout.frag model.frag
               rml_ui.vert rml_ui.frag rml_gradient.frag)
    engine_add_shader(rollback_fight ${CMAKE_SOURCE_DIR}/engine/shaders/${shader})
endforeach()
# Everything it shows is built from boxes in code; no assets needed.

# project layout (docs/PROJECTS.md): code in src/ and animation/, quoted includes resolve there
target_include_directories(rollback_fight PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/src)
