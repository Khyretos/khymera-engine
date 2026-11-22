# Sea (demos/sea_demo/README.md): Synty pirate ships, cannon battles, a
# wooden fort and sailing online.
kke_add_game(sea_demo src/main.cpp src/SeaDemoModule.cpp src/Ships.cpp src/Battle.cpp src/Effects.cpp src/World.cpp src/SeaNet.cpp)
target_link_libraries(sea_demo PRIVATE kke_engine)
engine_copy_runtime_file(sea_demo ${CMAKE_CURRENT_SOURCE_DIR}/game.json marketplace/sea_demo/game.json)
engine_copy_runtime_file(sea_demo ${CMAKE_SOURCE_DIR}/demos/rmlui_demo/ui/theme.rcss ui/theme.rcss)
foreach(shader cube.vert cube.frag glow.frag impostor.vert impostor.frag shadow.vert shadow.frag ocean.vert ocean.frag sky.vert sky.frag
               model.vert model_instanced.vert impostor_card.vert impostor_card.frag shadow_instanced.vert shadow_cutout.vert shadow_cutout_instanced.vert shadow_cutout.frag model.frag effect.vert effect_smoke.frag effect_spark.frag)
    engine_add_shader(sea_demo ${CMAKE_SOURCE_DIR}/engine/shaders/${shader})
endforeach()
# kke_use_ui: the RmlUi shaders and the Noto fonts (lobby, shell, panel).
kke_use_ui(sea_demo)
# The ships are Synty's POLYGON Pirates pack, found at runtime in
# KKE_ASSETS_DIR (never committed); without it the ships are built from boxes.

# project layout (docs/PROJECTS.md): code in src/ and animation/, quoted includes resolve there
target_include_directories(sea_demo PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/src)
