# khy_storm: the network storm test (row 80, docs/NETWORKING.md "Storm test"):
# hosts servers and reports their tick times, runs thousands of headless bot
# players, and sends bad traffic. Needs the net layer over UDP.
add_executable(khy_storm main.cpp)
target_link_libraries(khy_storm PRIVATE khy_engine)
