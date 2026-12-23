# Platoon (games/platoon/README.md): command a squad with the engine's
# orders (docs/COMMANDS.md); soldiers on both sides are AI core agents.
khy_add_game(platoon src/main.cpp src/PlatoonModule.cpp)
target_link_libraries(platoon PRIVATE khy_command_kit)
target_compile_definitions(platoon PRIVATE
    GAME_SCRIPTS_SOURCE="${CMAKE_CURRENT_SOURCE_DIR}/scripts"
    GAME_SCRIPTS_INSTALLED="games/platoon/scripts")
engine_copy_runtime_file(platoon ${CMAKE_CURRENT_SOURCE_DIR}/game.json marketplace/platoon/game.json)
engine_copy_runtime_file(platoon ${CMAKE_CURRENT_SOURCE_DIR}/levels/range.level.json levels/range.level.json)
engine_copy_runtime_file(platoon ${CMAKE_CURRENT_SOURCE_DIR}/levels/battle.level.json levels/battle.level.json) # G267: KHY_PLATOON_LEVEL=battle
engine_copy_runtime_file(platoon ${CMAKE_CURRENT_SOURCE_DIR}/scripts/platoon.lua games/platoon/scripts/platoon.lua)
engine_copy_runtime_file(platoon ${CMAKE_CURRENT_SOURCE_DIR}/scripts/daynight.lua games/platoon/scripts/daynight.lua)
command_kit_game(platoon)

# project layout (docs/PROJECTS.md): code in src/ and animation/, quoted includes resolve there
target_include_directories(platoon PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/src)
