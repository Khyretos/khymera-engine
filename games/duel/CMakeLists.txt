# Duel (games/duel/README.md): a one-on-one fist fight on khy::Combatant,
# against a sparring bot or a second player.
khy_add_game(duel src/main.cpp src/DuelModule.cpp src/SparringBot.cpp animation/Body.cpp src/Hud.cpp)
target_link_libraries(duel PRIVATE khy_player khy_engine)
engine_copy_runtime_file(duel ${CMAKE_CURRENT_SOURCE_DIR}/game.json marketplace/duel/game.json)
engine_copy_runtime_file(duel ${CMAKE_CURRENT_SOURCE_DIR}/ui/duel_hud.rml ui/duel_hud.rml)
engine_copy_runtime_file(duel ${CMAKE_CURRENT_SOURCE_DIR}/data/boxer.yml data/boxer.yml)
# The gym around the ring as a level the editor opens: crowd, lamps, banners, stools (G250).
engine_copy_runtime_file(duel ${CMAKE_CURRENT_SOURCE_DIR}/levels/gym.level.json levels/gym.level.json)
engine_copy_runtime_file(duel ${CMAKE_SOURCE_DIR}/assets/ui/theme.rcss ui/theme.rcss)
foreach(font NotoSans-Regular.ttf NotoSans-Bold.ttf NotoColorEmoji.ttf)
    engine_copy_runtime_file(duel ${CMAKE_SOURCE_DIR}/assets/fonts/${font} assets/fonts/${font})
endforeach()
foreach(shader cube.vert cube.frag shadow.vert shadow.frag model.vert model_instanced.vert impostor_card.vert impostor_card.frag shadow_instanced.vert shadow_cutout.vert shadow_cutout_instanced.vert shadow_cutout.frag model.frag
               rml_ui.vert rml_ui.frag rml_gradient.frag debug.vert debug.frag)
    engine_add_shader(duel ${CMAKE_SOURCE_DIR}/engine/shaders/${shader})
endforeach()
# The fighters (Quaternius' Universal Animation Library, CC0) are found at
# runtime in assets/animations/ (or KHY_ANIMATIONS_DIR); UAL 2's melee
# clips there too, or under KHY_ASSETS_DIR.

# project layout (docs/PROJECTS.md): code in src/ and animation/, quoted includes resolve there
target_include_directories(duel PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/src ${CMAKE_CURRENT_SOURCE_DIR}/animation)
