# khy/LuaCheck.h

The Lua script checker (docs/LUA_CHECK.md): finds mistakes in a game script before it runs, for the editor (squiggles, Problems, hover tips), for tools/lua_check and for CI.

- `struct LuaCheckOptions`: How to check: strict mode, hints and more.
- `enum class LuaTokenKind : uint8_t`: One coloured span for syntax highlighting (luaTokens).
- `std::string_view tokenKindName(LuaTokenKind k)`: "keyword", "api_function", ...
- `struct LuaToken`: One piece of Lua text, with where it is and what it is.
- `class LuaChecker`: Finds mistakes in a Lua script before it runs, using the engine's function list.
- `std::vector<Diagnostic> check(std::string_view code, std::string_view file, const LuaCheckOptions& opts = {}) const`: Checks Lua source. `file` is what the diagnostics name (a path, "console"). Sorted by position. Never throws; a checker failure is reported as a diagnostic with code K000.
- `std::vector<Diagnostic> checkFile(const std::filesystem::path& path, const LuaCheckOptions& opts = {}) const`: Reads and checks a file. A file that cannot be read gives one error (code K002) on line 0.
- `std::vector<LuaToken> tokens(std::string_view code) const`: Highlighting for an editor: every token with its kind, in order. Names are classified with the same scopes and index as check().
- `struct Analysis`: Both from one parse: what an editor calls after an edit (about half the time of check() and tokens() one after the other).
- `Analysis analyze(std::string_view code, std::string_view file, const LuaCheckOptions& opts = {}) const`: Checks a script and returns what it found.
- `std::string hoverText(std::string_view id) const`: The tooltip for an index id ("lua:physics.box", "lua-hook:Think"): signature + tip, or "" if the index has no such id.
- `std::vector<std::string> extraGlobals(lua_State* L) const`: Global tables in a running VM that the index doesn't have: a game's own bindings (the cookbook's `view`, `player`). Pass them as LuaCheckOptions::globals so they aren't reported as unknown.
- `struct Code`: Every code the checker can give, with its usual severity and tooltip (docs/LUA_CHECK.md explains each with an example).
- `std::vector<Code> codes() const`: The codes of the problems it can report.
- `const std::string& loadError() const`: Why the engine function list could not be loaded, if it could not.
- `struct FileStamp`: Has a file changed since `stamp`? For re-checking on save: keep the stamp from the last check, call this from a timer or a file watcher. A stamp is the size and modification time; a missing file has stamp {}.
- `FileStamp fileStamp(const std::filesystem::path& path)`: The time and size of a file, to see if it changed.
- `std::vector<Diagnostic> checkCompiledGraph(const CompiledGraph& compiled, const std::string& graphName, const LuaCheckOptions& opts = {})`: Checks a compiled graph and returns the problems.
- `LuaChecker& defaultLuaChecker()`: One checker for the whole process, made on first use (thread-safe to get; check() itself must be called from one thread at a time).
- `std::vector<Diagnostic> luaCheck(std::string_view code, std::string_view file, const LuaCheckOptions& opts = {})`: Checks Lua `code` (named `file` in the problems) with the default checker.
- `std::vector<Diagnostic> luaCheckFile(const std::filesystem::path& path, const LuaCheckOptions& opts = {})`: Reads and checks a Lua file with the default checker.
- `std::vector<LuaToken> luaTokens(std::string_view code)`: The code's tokens, as the default checker reads them.
