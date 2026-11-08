#include "kke/LuaAux.h"

#include <cstdarg>
#include <cstddef>
#include <cstdio>
#include <cstdlib>

namespace kke {

void luaError(lua_State* L, const char* format, ...) {
    va_list args;
    va_start(args, format);
    va_list again;
    va_copy(again, args);
    const int length = std::vsnprintf(nullptr, 0, format, args);
    va_end(args);
    luaL_where(L, 1);
    if (length < 0) {
        lua_pushstring(L, format); // an encoding error: the format is still better than nothing
    } else {
        // Formatted straight into memory Lua owns, so nothing is left behind
        // when lua_error leaves this function, whichever way it unwinds.
        const size_t size = static_cast<size_t>(length);
        luaL_Buffer buffer;
        char* text = luaL_buffinitsize(L, &buffer, size + 1);
        std::vsnprintf(text, size + 1, format, again);
        luaL_pushresultsize(&buffer, size);
    }
    va_end(again);
    lua_concat(L, 2);
    lua_error(L);
    std::abort(); // not reached: lua_error doesn't return
}

} // namespace kke
