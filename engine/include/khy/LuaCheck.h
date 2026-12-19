#pragma once

#include "khy/Diagnostic.h"

#include <cstdint>
#include <filesystem>
#include <memory>
#include <string>
#include <string_view>
#include <vector>

struct lua_State;

namespace khy {

// The Lua script checker (docs/LUA_CHECK.md): finds mistakes in a game
// script before it runs, for the editor (squiggles, Problems, hover tips),
// for tools/lua_check and for CI.
//
// - Syntax, with Lua 5.5's own parser, so "it checks" means "it loads".
// - The engine API from the documented index (engine/api/khy_lua_api.json, made by
//   tools/api_index/lua_index.py): unknown tables and functions (with "did
//   you mean"), too few or too many arguments, unknown hook names,
//   deprecated and experimental functions, sandbox functions that are not
//   there (load, require, io, os, ...).
// - Lockups: loops that can never end (while true without break, return
//   or yield; a loop whose condition nothing in it changes; a for with
//   step 0) and functions that call themselves on every path. These are
//   what the ScriptVM's instruction budget would stop at run time
//   (khy/ScriptVM.h); the checker says so before it happens.
// - The usual Lua slips, from luacheck (MIT, third_party/luacheck): typo'd
//   globals, unused and shadowed locals, unreachable code, values set and
//   never used, unbalanced assignments.
//
// Pure logic (no GPU, no window): tested in tests/test_lua_check.cpp.
// One LuaChecker keeps its own Lua state with the checker loaded, so keep
// one around (the editor does) rather than making one per check.

// How to check: strict mode, hints and more.
struct LuaCheckOptions {
    // Warnings become errors (the editor's strict mode, CI).
    bool strict = false;
    // Also report hints (unused locals and the like). The editor shows them
    // faded; the CLI leaves them out unless asked.
    bool hints = true;
    // Formatting checks (trailing spaces, long lines), off by default.
    bool style = false;
    int maxLineLength = 120;          // with style on
    int maxCyclomaticComplexity = 0;  // 0 = no limit
    // Extra globals the script may read (another script's shared names).
    std::vector<std::string> globals;
    // Codes not to report ("L211", "K111"); a code prefix ("L2") turns off a group.
    std::vector<std::string> ignore;
};

// One coloured span for syntax highlighting (luaTokens).
enum class LuaTokenKind : uint8_t {
    Keyword,     // local, function, if, end, ...
    String,      // "..." '...' [[...]]
    Number,
    Comment,
    Operator,    // + == .. { } ( ) and the rest of the punctuation
    Local,       // a name declared in the script (local, parameter, for variable)
    Global,      // a Lua global the sandbox has (print, pairs, math, string, ...)
    ApiTable,    // an engine table: physics, audio, ...
    ApiFunction, // physics.box: `id` holds its index id, "lua:physics.box"
    HookName,    // the "Think" in hook.Add("Think", ...): `id` holds "lua-hook:Think"
    Deprecated,  // an engine function marked deprecated (draw struck through)
    Unknown,     // a global or engine field that does not exist
    Error,       // where the code stops parsing (an unfinished string, a stray symbol)
    Name,        // any other name (a field, a method)
};
std::string_view tokenKindName(LuaTokenKind k); // "keyword", "api_function", ...

// One piece of Lua text, with where it is and what it is.
struct LuaToken {
    int line = 0, col = 0; // 1-based, col in bytes
    int len = 0;           // bytes, on that line (a long string or comment gives one token per line)
    LuaTokenKind kind = LuaTokenKind::Name;
    std::string id;        // index id for ApiTable/ApiFunction/HookName/Deprecated ("" otherwise)
};

// Finds mistakes in a Lua script before it runs, using the engine's function list.
class LuaChecker {
public:
    // With the engine API index built into the engine (made from
    // engine/api/khy_lua_api.json at build time).
    LuaChecker();
    // With another index (a newer engine/api/khy_lua_api.json, a game's own).
    // Unreadable or invalid: the built-in index, and loadError() says why.
    explicit LuaChecker(const std::filesystem::path& apiIndexJson);
    ~LuaChecker();
    LuaChecker(const LuaChecker&) = delete;
    LuaChecker& operator=(const LuaChecker&) = delete;

    // Checks Lua source. `file` is what the diagnostics name (a path,
    // "console"). Sorted by position. Never throws; a checker failure is
    // reported as a diagnostic with code K000.
    std::vector<Diagnostic> check(std::string_view code, std::string_view file,
                                  const LuaCheckOptions& opts = {}) const;
    // Reads and checks a file. A file that cannot be read gives one error
    // (code K002) on line 0.
    std::vector<Diagnostic> checkFile(const std::filesystem::path& path, const LuaCheckOptions& opts = {}) const;

    // Highlighting for an editor: every token with its kind, in order.
    // Names are classified with the same scopes and index as check().
    std::vector<LuaToken> tokens(std::string_view code) const;

    // Both from one parse: what an editor calls after an edit (about half
    // the time of check() and tokens() one after the other).
    struct Analysis {
        std::vector<Diagnostic> diagnostics;
        std::vector<LuaToken> tokens;
    };
    // Checks a script and returns what it found.
    Analysis analyze(std::string_view code, std::string_view file, const LuaCheckOptions& opts = {}) const;

    // The tooltip for an index id ("lua:physics.box", "lua-hook:Think"):
    // signature + tip, or "" if the index has no such id.
    std::string hoverText(std::string_view id) const;

    // Global tables in a running VM that the index doesn't have: a game's
    // own bindings (the cookbook's `view`, `player`). Pass them as
    // LuaCheckOptions::globals so they aren't reported as unknown.
    std::vector<std::string> extraGlobals(lua_State* L) const;

    // Every code the checker can give, with its usual severity and tooltip
    // (docs/LUA_CHECK.md explains each with an example).
    struct Code {
        std::string code;
        Severity severity = Severity::Warning;
        std::string tip;
    };
    // The codes of the problems it can report.
    std::vector<Code> codes() const;

    // Why the engine function list could not be loaded, if it could not.
    const std::string& loadError() const { return m_loadError; }

private:
    struct State;
    std::unique_ptr<State> m_state;
    std::string m_loadError;
};

// Has a file changed since `stamp`? For re-checking on save: keep the stamp
// from the last check, call this from a timer or a file watcher. A stamp is
// the size and modification time; a missing file has stamp {}.
struct FileStamp {
    uintmax_t size = 0;
    int64_t mtimeNs = 0;
    bool exists = false;
    bool operator==(const FileStamp&) const = default;
};
// The time and size of a file, to see if it changed.
FileStamp fileStamp(const std::filesystem::path& path);

// A compiled node graph (khy/NodeGraph.h) as the editor shows it: the
// graph's own problems (graphDiagnostics) plus what the checker finds in
// the Lua it was compiled to, each moved onto the node that line came
// from (source "node-graph", nodeId set, the Lua line kept in `related`).
// Hints and tidiness codes in the generated Lua are left out: nobody
// writes that code by hand.
struct CompiledGraph;
// Checks a compiled graph and returns the problems.
std::vector<Diagnostic> checkCompiledGraph(const CompiledGraph& compiled, const std::string& graphName,
                                           const LuaCheckOptions& opts = {});

// One checker for the whole process, made on first use (thread-safe to
// get; check() itself must be called from one thread at a time).
LuaChecker& defaultLuaChecker();
// Checks Lua `code` (named `file` in the problems) with the default checker.
std::vector<Diagnostic> luaCheck(std::string_view code, std::string_view file, const LuaCheckOptions& opts = {});
// Reads and checks a Lua file with the default checker.
std::vector<Diagnostic> luaCheckFile(const std::filesystem::path& path, const LuaCheckOptions& opts = {});
// The code's tokens, as the default checker reads them.
std::vector<LuaToken> luaTokens(std::string_view code);

} // namespace khy
