#pragma once

// Include this instead of <lauxlib.h>: Lua's auxiliary library, plus two
// things it lacks (tools/ci/check_lua_formats.py keeps every file on it).
//
// 1. Format checking. Lua declares luaL_error and lua_pushfstring without a
//    format attribute, so the compiler can't see a "%d" given a lua_Integer
//    or a size_t (undefined behaviour). Redeclared here with one, -Wformat
//    checks every call. Lua's formatter knows only %s %d %c %f %p and %%
//    (plus %I and %U, which printf doesn't have, so the compiler rejects
//    them: cast to int or double instead). A printf-only one such as %g,
//    %u, %x or a width (%.2f) is not caught by the compiler but by the CI
//    check, because Lua would replace the whole message with
//    "invalid option '%g' to 'lua_pushfstring'".
//
// 2. kke::luaError: raise a Lua error with a full printf format (%g, %.2f
//    work) from code that can't `return luaL_error(...)`, such as a helper
//    that gives back a reference or a pointer. It is [[noreturn]], so the
//    compiler and the analyser know the line after it only runs on success.
//
//   if (!d) kke::luaError(L, "%s: %d is not a document this script opened", what, id);
//   return *d;

#include "kke/Printf.h"

#include <lauxlib.h>
#include <lua.h>

// Raises a Lua error with a formatted message.
int luaL_error(lua_State* L, const char* fmt, ...) KKE_PRINTF(2, 3);
// Pushes a formatted string onto the Lua stack.
const char* lua_pushfstring(lua_State* L, const char* fmt, ...) KKE_PRINTF(2, 3);

namespace kke {

// Like luaL_error (the message starts with the script's file and line), but
// it never returns and formats with vsnprintf, at any length.
[[noreturn]] void luaError(lua_State* L, const char* format, ...) KKE_PRINTF(2, 3);

} // namespace kke
