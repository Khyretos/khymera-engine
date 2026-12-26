# Pet Companion (games/pet_companion/README.md): command a dog with the
# engine's orders (docs/COMMANDS.md).
khy_add_game(pet_companion src/main.cpp src/PetModule.cpp animation/DogBody.cpp src/Care.cpp src/Agility.cpp)
target_link_libraries(pet_companion PRIVATE khy_command_kit)
target_compile_definitions(pet_companion PRIVATE
    GAME_SCRIPTS_SOURCE="${CMAKE_CURRENT_SOURCE_DIR}/scripts"
    GAME_SCRIPTS_INSTALLED="games/pet_companion/scripts")
engine_copy_runtime_file(pet_companion ${CMAKE_CURRENT_SOURCE_DIR}/game.json marketplace/pet_companion/game.json)
engine_copy_runtime_file(pet_companion ${CMAKE_CURRENT_SOURCE_DIR}/scripts/pet.lua games/pet_companion/scripts/pet.lua)
engine_copy_runtime_file(pet_companion ${CMAKE_CURRENT_SOURCE_DIR}/scripts/daynight.lua games/pet_companion/scripts/daynight.lua)
command_kit_game(pet_companion)

# project layout (docs/PROJECTS.md): code in src/ and animation/, quoted includes resolve there
target_include_directories(pet_companion PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/src ${CMAKE_CURRENT_SOURCE_DIR}/animation)
