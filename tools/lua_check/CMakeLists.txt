# kke_lua_check: the Lua script checker on the command line (docs/LUA_CHECK.md).
add_executable(kke_lua_check main.cpp)
target_link_libraries(kke_lua_check PRIVATE kke_engine)
