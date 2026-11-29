# khy_send_run: sends a saved replay to a khy_server's verified board and
# waits for the verdict (docs/SERVER_HOSTING.md "Verified runs").
add_executable(khy_send_run main.cpp)
target_link_libraries(khy_send_run PRIVATE khy_engine)
