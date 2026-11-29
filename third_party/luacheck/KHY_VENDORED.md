# luacheck, vendored

The Lua modules under `luacheck/` and `LICENSE` are copied from
<https://github.com/lunarmodules/luacheck> (version 1.2.0, commit
2f764bdcabe8b7c19deadf0e9bb2adc19df1a4c5, 2026-07-31), MIT licence, with
the local changes listed below.

## Local changes (keep them when updating)

luacheck 1.2.0 is the newest release and knows the Lua 5.5 standard library
but not the 5.5 syntax. Two files are changed so the checker reads what the
engine's Lua 5.5 reads; every changed spot is marked `KHY`:

- `luacheck/parser.lua`
  - `global` declarations: `global a, b = ...`, `global <const> x`,
    `global *`, `global function f`. `global` stays an ordinary name unless
    `<`, a name, `*` or `function` follows, as in Lua built with
    `LUA_COMPAT_GLOBAL` (Lua's default, and the engine's). A declaration
    with a value becomes an assignment to globals for the checks; one
    without a value gives no statement.
  - an attribute in front of the names: `local <const> a, b`.
  - a named vararg: `function f(...name)`; the name is one more argument
    (reported when unused; the `...` next to it is not).
- `luacheck/core_utils.lua`: the "integer literals are floats in 5.1"
  conversion also runs on `Lua 5.5` (it listed 5.3 and 5.4 only).

Tests: `LuaCheck.ReadsLua55Syntax` in tests/test_lua_check.cpp. Drop a
change when an upstream release has it.

Only the modules the checking itself needs are kept:
- the lexer, the parser and the check stages;
- the warning filter and the standards it uses.

The command line, file finding, caching, config files, multithreading and
output formatting (`main.lua`, `runner.lua`, `fs.lua`, `cache.lua`,
`config.lua`, `format.lua` and the rest) are left out. The engine has its
own front ends: `khy_lua_check` and the editor.

What it is for: the Lua script checker (docs/LUA_CHECK.md, khy/LuaCheck.h).
The modules are built into the engine as byte arrays
(cmake/embed_files.cmake, engine/CMakeLists.txt) and run in a Lua state of
their own, never a game's. The engine's rules on top of luacheck's
(engine/src/lua_check/khy_check.lua) call these modules and change none of
them. To update: copy the same files from a newer release, put back the
local changes above that it still lacks, then run tests/test_lua_check.cpp.
