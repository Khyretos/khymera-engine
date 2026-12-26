# The headless benchmark suite (docs/BENCHMARKS.md). khy_bench links the
# engine library only for its pure-logic code; it never opens a window.
add_executable(khy_bench khy_bench/main.cpp)
target_link_libraries(khy_bench PRIVATE khy_engine)
target_include_directories(khy_bench PRIVATE ${CMAKE_SOURCE_DIR}/tests) # KontactHeap.h: the Kontact heap (G806)

# The benchmark anyone can run (docs/BENCHMARKS.md "Benchmark for
# everyone"): plays every demo next to it and writes one results file.
# It lives in its own folder, bin/benchmark/, with the suite next to it as
# benchmark_suite.yaml, and finds the demos in bin/games/ and bin/demos/
# (or one folder up, in a flat download).
# On Android (khy_add_game makes it a library) the app runs the demos and
# calls it with --collect; the suite ships in the APK (build-setup/android/).
khy_add_game(khy_benchmark khy_benchmark/main.cpp)
target_link_libraries(khy_benchmark PRIVATE khy_engine khy_render_vulkan)
target_include_directories(khy_benchmark PRIVATE ${CMAKE_SOURCE_DIR}/engine/src) # TestHarness.h is engine-internal
if(WIN32)
    # A console program, unlike the games (KHY_WINDOWS_GUI): a double-click opens the window that asks to leave the mouse
    # alone and says which demo is running. The demos it starts open no console of their own.
    set_target_properties(khy_benchmark PROPERTIES WIN32_EXECUTABLE FALSE)
endif()
if(NOT ANDROID)
    set_target_properties(khy_benchmark PROPERTIES RUNTIME_OUTPUT_DIRECTORY ${KHY_BIN_DIR}/benchmark)
    add_custom_command(TARGET khy_benchmark POST_BUILD
        COMMAND ${CMAKE_COMMAND} -E copy_if_different ${CMAKE_CURRENT_SOURCE_DIR}/suite.yaml $<TARGET_FILE_DIR:khy_benchmark>/benchmark_suite.yaml
        VERBATIM)
    # Windows looks for DLLs next to the program: give it its own copies
    # (khy_set_program_kind, through khy_add_game, does it in a build by kind).
    if(WIN32 AND NOT KHY_BIN_BY_KIND)
        add_custom_command(TARGET khy_benchmark POST_BUILD
            COMMAND ${CMAKE_COMMAND} -E copy_if_different $<TARGET_RUNTIME_DLLS:khy_benchmark> $<TARGET_FILE_DIR:khy_benchmark>
            COMMAND_EXPAND_LISTS VERBATIM)
    endif()
endif()
