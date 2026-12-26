# khy/LuaAux.h

Include this instead of <lauxlib.h>: Lua's auxiliary library, plus two things it lacks (tools/ci/check_lua_formats.py keeps every file on it).

- `int luaL_error(lua_State* L, const char* fmt, ...) KHY_PRINTF(2, 3)`: Raises a Lua error with a formatted message.
- `const char* lua_pushfstring(lua_State* L, const char* fmt, ...) KHY_PRINTF(2, 3)`: Pushes a formatted string onto the Lua stack.
- `[[noreturn]] void luaError(lua_State* L, const char* format, ...) KHY_PRINTF(2, 3)`: Like luaL_error (the message starts with the script's file and line), but it never returns and formats with vsnprintf, at any length.
