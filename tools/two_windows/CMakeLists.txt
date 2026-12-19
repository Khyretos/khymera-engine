# khy_two_windows: G640's proof, one game drawing two OS windows with a camera each (main.cpp's top comment).
khy_add_game(khy_two_windows main.cpp)
target_link_libraries(khy_two_windows PRIVATE khy_engine)
# Next to the other tools, not among the games (the benchmark and the launcher list bin/games).
khy_set_program_kind(khy_two_windows tools)
foreach(shader grid.vert grid.frag debug.vert debug.frag)
    engine_add_shader(khy_two_windows ${CMAKE_SOURCE_DIR}/engine/shaders/${shader})
endforeach()
