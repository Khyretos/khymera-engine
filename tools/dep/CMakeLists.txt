# khy_dep: checks a game's dependency graph (task 211, khy/DepGraph.h, docs/DEPENDENCY_GRAPHS.md).
# `./khy dep check samples/dungeon-good.json` runs it; the samples are copied next to bin/tools.
add_executable(khy_dep main.cpp)
target_link_libraries(khy_dep PRIVATE khy_engine)
add_custom_command(TARGET khy_dep POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E make_directory ${KHY_BIN_DIR}/samples
    COMMAND ${CMAKE_COMMAND} -E copy_if_different
            ${CMAKE_CURRENT_SOURCE_DIR}/samples/dungeon-good.json
            ${CMAKE_CURRENT_SOURCE_DIR}/samples/dungeon-broken.json
            ${KHY_BIN_DIR}/samples/
    VERBATIM)
