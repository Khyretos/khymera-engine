# The starter game (docs/tutorials/getting-started.md). tools/new_game copies
# this folder and changes GAME_NAME; nothing else here needs editing to
# start.
set(GAME_NAME kreative_destruction)

khy_add_game(${GAME_NAME} src/main.cpp src/CarryModule.cpp src/CartModule.cpp)
target_link_libraries(${GAME_NAME} PRIVATE khy_player khy_engine)
# KD's carry and cart C++ also as a hot library (src/hot/KdGameplay.cpp, docs/HOT_RELOAD.md): run the game with
# KHY_KD_HOT=1 and `cmake --build build --target kd_gameplay` swaps a change in while it runs (the held piece and
# the barrows carry on, G898; KHY_OPTION_KD_HOT_RESTART=1 starts the level again).
# The game keeps its own copy (the default); the library's classes are starter::hot (src/KdCode.h), so it runs its own code.
khy_add_hot_module(kd_gameplay PLAYER src/hot/KdGameplay.cpp src/CarryModule.cpp src/CartModule.cpp)
if(TARGET kd_gameplay)
    target_compile_definitions(kd_gameplay PRIVATE KHY_KD_HOT_COPY=1)
    target_include_directories(kd_gameplay PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/src ${CMAKE_CURRENT_SOURCE_DIR}/animation
        $<TARGET_PROPERTY:khy_player,INTERFACE_INCLUDE_DIRECTORIES>)
    add_dependencies(${GAME_NAME} kd_gameplay)
    target_compile_definitions(${GAME_NAME} PRIVATE KHY_KD_HOT_LIBRARY="$<TARGET_FILE:kd_gameplay>")
endif()
# Scripts run straight from this folder while you develop (save a file and
# the running game reloads it); the copy next to the executable is used
# when this folder isn't there (a game you've shipped).
target_compile_definitions(${GAME_NAME} PRIVATE
    GAME_SCRIPTS_SOURCE="${CMAKE_CURRENT_SOURCE_DIR}/scripts"
    GAME_SCRIPTS_INSTALLED="games/${GAME_NAME}/scripts")

engine_copy_runtime_file(${GAME_NAME} ${CMAKE_CURRENT_SOURCE_DIR}/game.json marketplace/${GAME_NAME}/game.json)
file(GLOB GAME_SCRIPT_FILES CONFIGURE_DEPENDS ${CMAKE_CURRENT_SOURCE_DIR}/scripts/*)
foreach(f ${GAME_SCRIPT_FILES})
    get_filename_component(fname ${f} NAME)
    engine_copy_runtime_file(${GAME_NAME} ${f} games/${GAME_NAME}/scripts/${fname})
endforeach()
# The game's data files (data.load: data/tools.json, 19 Dec), its own models, scenes, moods, levels (the site, B8) and interactions.json (its tools' grips, D-51; any
# subfolders): models.load, scene.load and mood.set find them by name, and
# the F4 scene editor and the live editor (F2) save into them here while
# you develop. Copied next to the executable like the scripts.
file(GLOB_RECURSE GAME_DATA_FILES CONFIGURE_DEPENDS ${CMAKE_CURRENT_SOURCE_DIR}/data/* ${CMAKE_CURRENT_SOURCE_DIR}/models/* ${CMAKE_CURRENT_SOURCE_DIR}/scenes/* ${CMAKE_CURRENT_SOURCE_DIR}/moods/* ${CMAKE_CURRENT_SOURCE_DIR}/levels/* ${CMAKE_CURRENT_SOURCE_DIR}/ui/* ${CMAKE_CURRENT_SOURCE_DIR}/interactions.json
    ${CMAKE_CURRENT_SOURCE_DIR}/prefabs/* ${CMAKE_CURRENT_SOURCE_DIR}/model_cuts.json)
foreach(f ${GAME_DATA_FILES})
    file(RELATIVE_PATH rel ${CMAKE_CURRENT_SOURCE_DIR} ${f})
    engine_copy_runtime_file(${GAME_NAME} ${f} games/${GAME_NAME}/${rel})
endforeach()
# The ground, wood and metal pictures and the mud decal (CC0, assets/README.md). Not in git; copied next to the game
# when this PC has them, so a play folder and a release show them instead of patterns. The same for the baked wreck
# (assets/baked/, G331): the Android app is packed from this build, so it needs the copy here.
file(GLOB_RECURSE GAME_PICTURE_FILES CONFIGURE_DEPENDS ${CMAKE_CURRENT_SOURCE_DIR}/assets/textures/* ${CMAKE_CURRENT_SOURCE_DIR}/assets/decals/*
    ${CMAKE_CURRENT_SOURCE_DIR}/assets/baked/*)
foreach(f ${GAME_PICTURE_FILES})
    file(RELATIVE_PATH rel ${CMAKE_CURRENT_SOURCE_DIR} ${f})
    engine_copy_runtime_file(${GAME_NAME} ${f} games/${GAME_NAME}/${rel})
endforeach()
foreach(font NotoSans-Regular.ttf NotoSans-Bold.ttf NotoSans-Italic.ttf NotoColorEmoji.ttf)
    engine_copy_runtime_file(${GAME_NAME} ${CMAKE_SOURCE_DIR}/assets/fonts/${font} assets/fonts/${font})
endforeach()
foreach(shader cube.vert cube.frag glow.frag terrain.vert terrain.frag shadow.vert shadow.frag model.vert model_instanced.vert depth_prepass_instanced.vert depth_prepass.frag impostor_card.vert impostor_card.frag shadow_instanced.vert shadow_cutout.vert shadow_cutout_instanced.vert shadow_cutout.frag model.frag
               rml_ui.vert rml_ui.frag rml_gradient.frag)
    engine_add_shader(${GAME_NAME} ${CMAKE_SOURCE_DIR}/engine/shaders/${shader})
endforeach()

# project layout (docs/PROJECTS.md): code in src/ and animation/, quoted includes resolve there
target_include_directories(${GAME_NAME} PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/src ${CMAKE_CURRENT_SOURCE_DIR}/animation)
