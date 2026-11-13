# Tracy (BSD-3, third_party/tracy): the live profiler viewer as a second view of
# kke::Profiler's zones, frames and plots (docs/PROFILING.md "Tracy").
# Off by default and never in a shipped game: the client opens a network port
# for the viewer while the game runs.
option(KKE_ENABLE_TRACY "Send profiler zones, frames and plots to the Tracy viewer (BSD-3, vendored). Development builds only." OFF)

if(KKE_ENABLE_TRACY AND KKE_SHIPPING)
    message(FATAL_ERROR "KKE_ENABLE_TRACY is a development tool and cannot be on in a shipping build (KKE_SHIPPING).")
endif()

if(KKE_ENABLE_TRACY)
    add_library(kke_tracy STATIC ${CMAKE_SOURCE_DIR}/third_party/tracy/public/TracyClient.cpp)
    target_include_directories(kke_tracy SYSTEM PUBLIC ${CMAKE_SOURCE_DIR}/third_party/tracy/public)
    # TRACY_ON_DEMAND: nothing is collected until a viewer connects, so a run
    # without one costs a check per zone. TRACY_ONLY_LOCALHOST: the port only
    # listens on this machine.
    target_compile_definitions(kke_tracy PUBLIC TRACY_ENABLE TRACY_ON_DEMAND TRACY_ONLY_LOCALHOST TRACY_NO_FRAME_IMAGE)
    set_target_properties(kke_tracy PROPERTIES POSITION_INDEPENDENT_CODE ON)
    if(NOT MSVC)
        target_compile_options(kke_tracy PRIVATE -w)
    endif()
    find_package(Threads REQUIRED)
    target_link_libraries(kke_tracy PUBLIC Threads::Threads ${CMAKE_DL_LIBS})
    if(WIN32)
        target_link_libraries(kke_tracy PUBLIC ws2_32 dbghelp)
    endif()
endif()
