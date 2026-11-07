# luacheck, vendored

The Lua modules under `luacheck/` and `LICENSE` are copied unchanged from
<https://github.com/lunarmodules/luacheck> (version 1.2.0, commit
2f764bdcabe8b7c19deadf0e9bb2adc19df1a4c5, 2026-07-31), MIT licence.

Only the modules the checking itself needs are kept:
- the lexer, the parser and the check stages;
- the warning filter and the standards it uses.

The command line, file finding, caching, config files, multithreading and
output formatting (`main.lua`, `runner.lua`, `fs.lua`, `cache.lua`,
`config.lua`, `format.lua` and the rest) are left out. The engine has its
own front ends: `kke_lua_check` and the editor.

What it is for: the Lua script checker (docs/LUA_CHECK.md, kke/LuaCheck.h).
The modules are built into the engine as byte arrays
(cmake/embed_files.cmake, engine/CMakeLists.txt) and run in a Lua state of
their own, never a game's. The engine's rules on top of luacheck's
(engine/src/lua_check/kke_check.lua) call these modules and change none of
them. To update: copy the same files from a newer release, then run
tests/test_lua_check.cpp.
