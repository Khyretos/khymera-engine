# Character creator: a realistic MakeHuman body made with sliders, saved,
# and shared as a short code (README.md, docs/HUMANS.md).
khy_add_game(character_creator src/main.cpp)
target_link_libraries(character_creator PRIVATE khy_engine)
engine_copy_runtime_file(character_creator ${CMAKE_CURRENT_SOURCE_DIR}/game.json marketplace/character_creator/game.json)
khy_use_character_creator(character_creator)

# project layout (docs/PROJECTS.md): code in src/ and animation/, quoted includes resolve there
target_include_directories(character_creator PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/src)
