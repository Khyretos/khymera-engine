# kke_send_run: sends a saved replay to a kke_server's verified board and
# waits for the verdict (docs/SERVER_HOSTING.md "Verified runs").
add_executable(kke_send_run main.cpp)
target_link_libraries(kke_send_run PRIVATE kke_engine)
