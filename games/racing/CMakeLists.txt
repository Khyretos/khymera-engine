# Racing (games/racing/README.md): oval, drift and drag races on Jolt's
# vehicle physics (khy/Vehicle.h), with dents, smoke and sparks.
khy_add_game(racing src/main.cpp src/RacingModule.cpp src/Race.cpp src/Sound.cpp animation/Wheels.cpp src/Crumple.cpp src/Cameras.cpp src/Controllers.cpp src/Derby.cpp src/Driving.cpp src/Damage.cpp src/Lobby.cpp src/Net.cpp src/NetRace.cpp src/Hud.cpp src/Track.cpp src/Cars.cpp)
target_link_libraries(racing PRIVATE khy_engine)
engine_copy_runtime_file(racing ${CMAKE_CURRENT_SOURCE_DIR}/game.json marketplace/racing/game.json)
engine_copy_runtime_file(racing ${CMAKE_CURRENT_SOURCE_DIR}/ui/racing_hud.rml ui/racing_hud.rml)
# The tracks (Track.h): one data file each, read at startup.
file(GLOB RACING_TRACKS CONFIGURE_DEPENDS ${CMAKE_CURRENT_SOURCE_DIR}/tracks/*.yaml ${CMAKE_CURRENT_SOURCE_DIR}/tracks/*.yml
     ${CMAKE_CURRENT_SOURCE_DIR}/tracks/*.json)
foreach(track ${RACING_TRACKS})
    get_filename_component(track_name ${track} NAME)
    engine_copy_runtime_file(racing ${track} tracks/${track_name})
endforeach()
engine_copy_runtime_file(racing ${CMAKE_SOURCE_DIR}/demos/rmlui_demo/ui/theme.rcss ui/theme.rcss)
foreach(font NotoSans-Regular.ttf NotoSans-Bold.ttf NotoSans-Italic.ttf NotoColorEmoji.ttf)
    engine_copy_runtime_file(racing ${CMAKE_SOURCE_DIR}/assets/fonts/${font} assets/fonts/${font})
endforeach()
foreach(shader cube.vert cube.frag glow.frag shadow.vert shadow.frag model.vert model_instanced.vert impostor_card.vert impostor_card.frag shadow_instanced.vert shadow_cutout.vert shadow_cutout_instanced.vert shadow_cutout.frag model.frag
               rml_ui.vert rml_ui.frag rml_gradient.frag effect.vert effect_smoke.frag effect_spark.frag
               effect_glow.frag effect_flake.frag effect_ring.frag)
    engine_add_shader(racing ${CMAKE_SOURCE_DIR}/engine/shaders/${shader})
endforeach()
# The cars and props (Synty's POLYGON Street Racer) are found at runtime in
# assets/synty (or KHY_ASSETS_DIR); without them the cars are blocks.

# project layout (docs/PROJECTS.md): code in src/ and animation/, quoted includes resolve there
target_include_directories(racing PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/src ${CMAKE_CURRENT_SOURCE_DIR}/animation)
