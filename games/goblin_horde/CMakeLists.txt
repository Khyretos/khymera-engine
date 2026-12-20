# Goblin Horde (games/goblin_horde/README.md): hold a ruined fort against
# waves of goblins; crowd AI on the engine AI core, melee on khy::Combat.
khy_add_game(goblin_horde src/main.cpp src/HordeModule.cpp src/Roster.cpp src/Art.cpp animation/Puppets.cpp src/Heroes.cpp src/Foes.cpp src/Shots.cpp src/Hud.cpp src/Net.cpp)
target_link_libraries(goblin_horde PRIVATE khy_player khy_engine) # G185: KHY_HORDE_BODY=shared draws a hero with the shared player body
engine_copy_runtime_file(goblin_horde ${CMAKE_CURRENT_SOURCE_DIR}/game.json marketplace/goblin_horde/game.json)
engine_copy_runtime_file(goblin_horde ${CMAKE_CURRENT_SOURCE_DIR}/ui/horde_hud.rml ui/horde_hud.rml)
foreach(data goblin.yml waves.yml foes.yml heroes.yml)
    engine_copy_runtime_file(goblin_horde ${CMAKE_CURRENT_SOURCE_DIR}/data/${data} data/${data})
endforeach()
# The fort's scenery as a level the editor opens, and the day-night script (G251).
engine_copy_runtime_file(goblin_horde ${CMAKE_CURRENT_SOURCE_DIR}/levels/fort.level.json levels/fort.level.json)
# Into the game's own script folder (GAME_SCRIPTS_INSTALLED), never the shared scripts/: there it
# replaced the showcase's daynight.lua (G857: online clients started at 17:00 on an 8 minute day).
engine_copy_runtime_file(goblin_horde ${CMAKE_CURRENT_SOURCE_DIR}/scripts/daynight.lua games/goblin_horde/scripts/daynight.lua)
target_compile_definitions(goblin_horde PRIVATE
    GAME_SCRIPTS_SOURCE="${CMAKE_CURRENT_SOURCE_DIR}/scripts"
    GAME_SCRIPTS_INSTALLED="games/goblin_horde/scripts")
engine_copy_runtime_file(goblin_horde ${CMAKE_SOURCE_DIR}/assets/ui/theme.rcss ui/theme.rcss)
foreach(font NotoSans-Regular.ttf NotoSans-Bold.ttf NotoSans-Italic.ttf NotoColorEmoji.ttf)
    engine_copy_runtime_file(goblin_horde ${CMAKE_SOURCE_DIR}/assets/fonts/${font} assets/fonts/${font})
endforeach()
foreach(shader cube.vert cube.frag glow.frag impostor.vert impostor.frag shadow.vert shadow.frag model.vert model_instanced.vert impostor_card.vert impostor_card.frag shadow_instanced.vert shadow_cutout.vert shadow_cutout_instanced.vert shadow_cutout.frag
               model.frag rml_ui.vert rml_ui.frag rml_gradient.frag effect.vert effect_smoke.frag effect_spark.frag)
    engine_add_shader(goblin_horde ${CMAKE_SOURCE_DIR}/engine/shaders/${shader})
endforeach()
# The goblins (Synty POLYGON Goblin War Camp and Dungeon), the bosses
# (POLYGON Fantasy Rivals), the players (POLYGON Fantasy Characters, or the
# UAL mannequin) and their animations (Quaternius UAL 1 and 2) are found at
# runtime under assets/ or KHY_ASSETS_DIR; never committed (docs/SCENES.md).

# project layout (docs/PROJECTS.md): code in src/ and animation/, quoted includes resolve there
target_include_directories(goblin_horde PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/src ${CMAKE_CURRENT_SOURCE_DIR}/animation)
