# kke_dep: checks a game's dependency graph (task 211, kke/DepGraph.h, docs/DEPENDENCY_GRAPHS.md).
# `./kke dep check samples/dungeon-good.json` runs it; the samples are copied next to bin/tools.
add_executable(kke_dep main.cpp)
target_link_libraries(kke_dep PRIVATE kke_engine)
add_custom_command(TARGET kke_dep POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E make_directory ${KKE_BIN_DIR}/samples
    COMMAND ${CMAKE_COMMAND} -E copy_if_different
            ${CMAKE_CURRENT_SOURCE_DIR}/samples/dungeon-good.json
            ${CMAKE_CURRENT_SOURCE_DIR}/samples/dungeon-broken.json
            ${KKE_BIN_DIR}/samples/
    VERBATIM)
