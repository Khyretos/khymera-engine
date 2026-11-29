# khy_server: the headless game server (docs/SERVER_HOSTING.md). Needs the
# net layer; the physics role also needs Jolt.
add_executable(khy_server main.cpp)
target_link_libraries(khy_server PRIVATE khy_engine)
if(WIN32)
    target_sources(khy_server PRIVATE ${CMAKE_SOURCE_DIR}/assets/branding/generated/app.rc) # the engine's icon on the .exe
endif()
