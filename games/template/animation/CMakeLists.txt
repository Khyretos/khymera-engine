# khy_player: the mannequin player's body, shared by every game and demo that has it (README.md here). One copy, so a
# fix to how the player moves reaches them all. Games link it and include "PlayerBody.h" as before.
add_library(khy_player STATIC PlayerModule.cpp LocalPlayers.cpp PlayerBody.cpp PlayerGestures.cpp PlayerFingers.cpp PlayerCrawl.cpp)
target_link_libraries(khy_player PUBLIC khy_engine)
target_include_directories(khy_player PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
set_target_properties(khy_player PROPERTIES POSITION_INDEPENDENT_CODE ON) # (linked into a game's shared library on Android)
