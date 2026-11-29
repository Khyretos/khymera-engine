# web_net_probe: the engine's online code in a browser, joining a PC host or
# khy_server over WebSocket (docs/WEB.md "Online play"). Web preset only.
add_executable(web_net_probe main.cpp)
target_link_libraries(web_net_probe PRIVATE khy_engine)
target_link_options(web_net_probe PRIVATE -lembind -sEXIT_RUNTIME=0)
set_target_properties(web_net_probe PROPERTIES SUFFIX ".html")
