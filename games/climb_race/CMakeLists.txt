# Climb Race (games/climb_race/README.md): a generated mountain, climbed hold
# by hold (khy::ClimbWall, khy::Climber), against a rival.
khy_add_game(climb_race main.cpp ClimbRaceModule.cpp Body.cpp Hud.cpp Lobby.cpp Net.cpp NetRace.cpp Mountains.cpp Progress.cpp Modes.cpp Ghost.cpp)
target_link_libraries(climb_race PRIVATE khy_player khy_engine)
engine_copy_runtime_file(climb_race ${CMAKE_CURRENT_SOURCE_DIR}/game.json marketplace/climb_race/game.json)
engine_copy_runtime_file(climb_race ${CMAKE_CURRENT_SOURCE_DIR}/ui/climb_hud.rml ui/climb_hud.rml)
# The tour's mountains (Mountains.h): one data file each, read at startup.
file(GLOB CLIMB_MOUNTAINS CONFIGURE_DEPENDS ${CMAKE_CURRENT_SOURCE_DIR}/mountains/*.yaml ${CMAKE_CURRENT_SOURCE_DIR}/mountains/*.yml
     ${CMAKE_CURRENT_SOURCE_DIR}/mountains/*.json)
foreach(mountain ${CLIMB_MOUNTAINS})
    get_filename_component(mountain_name ${mountain} NAME)
    engine_copy_runtime_file(climb_race ${mountain} mountains/${mountain_name})
endforeach()
# The meadow's scenery as a level the editor opens (Level panel): pines, flowers, bunting, grass (G249).
engine_copy_runtime_file(climb_race ${CMAKE_CURRENT_SOURCE_DIR}/levels/meadow.level.json levels/meadow.level.json)
engine_copy_runtime_file(climb_race ${CMAKE_SOURCE_DIR}/assets/ui/theme.rcss ui/theme.rcss)
foreach(font NotoSans-Regular.ttf NotoSans-Bold.ttf NotoSans-Italic.ttf NotoColorEmoji.ttf)
    engine_copy_runtime_file(climb_race ${CMAKE_SOURCE_DIR}/assets/fonts/${font} assets/fonts/${font})
endforeach()
foreach(shader cube.vert cube.frag glow.frag shadow.vert shadow.frag model.vert model_instanced.vert impostor_card.vert impostor_card.frag shadow_instanced.vert shadow_cutout.vert shadow_cutout_instanced.vert shadow_cutout.frag model.frag
               rml_ui.vert rml_ui.frag rml_gradient.frag)
    engine_add_shader(climb_race ${CMAKE_SOURCE_DIR}/engine/shaders/${shader})
endforeach()
# The climbers' bodies and clips (Quaternius' Universal Animation Library,
# CC0) are found at runtime in assets/animations/ (or KHY_ANIMATIONS_DIR).
