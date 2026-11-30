# The starter game (docs/tutorials/getting-started.md). tools/new_game copies
# this folder and changes GAME_NAME; nothing else here needs editing to
# start.
set(GAME_NAME chaos_buddies)

khy_add_game(${GAME_NAME} src/main.cpp src/ChaosData.cpp src/Versus.cpp src/PlayerModule.cpp src/Online.cpp animation/PlayerBody.cpp animation/PlayerGestures.cpp animation/PlayerFingers.cpp animation/PlayerCrawl.cpp)
target_link_libraries(${GAME_NAME} PRIVATE khy_engine)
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
# The game's own models, scenes, moods, textures and interactions.json (the editor's grips; any
# subfolders): models.load, scene.load and mood.set find them by name, and
# the F4 scene editor and the live editor (F2) save into them here while
# you develop. Copied next to the executable like the scripts. The saved state machines (animation/*.fsm.json, the rival's plan) go too.
# levels/: the arena, the maps and the lobby rooms; ragdoll/: the knock-out tuning.
# fonts/: the menu faces of each lobby room's look (Versus.cpp, OFL/Apache, their licences beside them).
file(GLOB_RECURSE GAME_DATA_FILES CONFIGURE_DEPENDS ${CMAKE_CURRENT_SOURCE_DIR}/data/* ${CMAKE_CURRENT_SOURCE_DIR}/models/* ${CMAKE_CURRENT_SOURCE_DIR}/scenes/* ${CMAKE_CURRENT_SOURCE_DIR}/moods/* ${CMAKE_CURRENT_SOURCE_DIR}/levels/* ${CMAKE_CURRENT_SOURCE_DIR}/ragdoll/* ${CMAKE_CURRENT_SOURCE_DIR}/interactions.json ${CMAKE_CURRENT_SOURCE_DIR}/animation/*.fsm.json ${CMAKE_CURRENT_SOURCE_DIR}/fonts/* ${CMAKE_CURRENT_SOURCE_DIR}/textures/*)
foreach(f ${GAME_DATA_FILES})
    file(RELATIVE_PATH rel ${CMAKE_CURRENT_SOURCE_DIR} ${f})
    engine_copy_runtime_file(${GAME_NAME} ${f} games/${GAME_NAME}/${rel})
endforeach()
foreach(font NotoSans-Regular.ttf NotoSans-Bold.ttf NotoSans-Italic.ttf NotoColorEmoji.ttf)
    engine_copy_runtime_file(${GAME_NAME} ${CMAKE_SOURCE_DIR}/assets/fonts/${font} assets/fonts/${font})
endforeach()
foreach(shader cube.vert cube.frag glow.frag terrain.vert terrain.frag shadow.vert shadow.frag model.vert model_instanced.vert impostor_card.vert impostor_card.frag shadow_instanced.vert shadow_cutout.vert shadow_cutout_instanced.vert shadow_cutout.frag model.frag
               rml_ui.vert rml_ui.frag rml_gradient.frag)
    engine_add_shader(${GAME_NAME} ${CMAKE_SOURCE_DIR}/engine/shaders/${shader})
endforeach()

# project layout (docs/PROJECTS.md): code in src/ and animation/, quoted includes resolve there
target_include_directories(${GAME_NAME} PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/src ${CMAKE_CURRENT_SOURCE_DIR}/animation)
