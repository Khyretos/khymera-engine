// Credit: see kke/LuaCheck.h.
#include "kke/LuaCheck.h"
#include "kke/LuaAux.h"
#include "kke/NodeGraph.h"

// Not <lua.hpp>: our Lua is compiled as C++ (see ScriptVM.cpp).
#include <lua.h>
#include <lualib.h>
#include <nlohmann/json.hpp>

#include <algorithm>
#include <chrono>
#include <cstring>
#include <fstream>
#include <functional>
#include <map>
#include <sstream>
#include <system_error>

namespace kke {

// The checker's Lua (luacheck's modules, engine/src/lua_check/kke_check.lua)
// and the API index, embedded by build-setup/cmake/embed_files.cmake.
struct EmbeddedFile {
    const char* name;
    const unsigned char* data;
    std::size_t size;
};
extern const EmbeddedFile kLuaCheckFiles[];
extern const std::size_t kLuaCheckFilesCount;

namespace {

const EmbeddedFile* embedded(std::string_view name) {
    for (std::size_t i = 0; i < kLuaCheckFilesCount; ++i)
        if (name == kLuaCheckFiles[i].name) return &kLuaCheckFiles[i];
    return nullptr;
}

std::string_view textOf(const EmbeddedFile& f) { return {reinterpret_cast<const char*>(f.data), f.size}; }

constexpr const char* kTokenKinds[] = {"keyword", "string", "number", "comment", "operator", "local", "global",
                                       "api_table", "api_function", "hook_name", "deprecated", "unknown", "error", "name"};

LuaTokenKind kindFromName(std::string_view name) {
    for (std::size_t i = 0; i < std::size(kTokenKinds); ++i)
        if (name == kTokenKinds[i]) return static_cast<LuaTokenKind>(i);
    return LuaTokenKind::Name;
}

// Lua's "file:12: message" as a line number and the message.
int lineOfLuaError(const std::string& text, std::string& message) {
    // The chunk is named "=x", so the message starts "x:LINE: ".
    const std::size_t colon = text.find(':');
    if (colon != std::string::npos) {
        std::size_t end = colon + 1;
        while (end < text.size() && text[end] >= '0' && text[end] <= '9') ++end;
        if (end > colon + 1 && end < text.size() && text[end] == ':') {
            message = text.substr(end + 1);
            if (!message.empty() && message[0] == ' ') message.erase(0, 1);
            return std::stoi(text.substr(colon + 1, end - colon - 1));
        }
    }
    message = text;
    return 1;
}

int intField(lua_State* L, int index, const char* name, int fallback = 0) {
    lua_getfield(L, index, name);
    const int v = lua_isinteger(L, -1) ? static_cast<int>(lua_tointeger(L, -1))
                  : lua_isnumber(L, -1) ? static_cast<int>(lua_tonumber(L, -1))
                                        : fallback;
    lua_pop(L, 1);
    return v;
}

std::string stringField(lua_State* L, int index, const char* name) {
    lua_getfield(L, index, name);
    std::string v;
    if (lua_type(L, -1) == LUA_TSTRING) {
        size_t n = 0;
        const char* s = lua_tolstring(L, -1, &n);
        v.assign(s, n);
    }
    lua_pop(L, 1);
    return v;
}

void setString(lua_State* L, const char* key, const std::string& v) {
    lua_pushlstring(L, v.data(), v.size());
    lua_setfield(L, -2, key);
}

} // namespace

struct LuaChecker::State {
    lua_State* L = nullptr;
    int module = LUA_NOREF;                  // kke_check's table
    std::map<std::string, std::string, std::less<>> hover; // id -> signature + tip
    ~State() {
        if (L) lua_close(L);
    }
};

namespace {

// The index JSON as the table kke_check.setup takes (see kke_check.lua).
void pushApi(lua_State* L, const nlohmann::json& j, std::map<std::string, std::string, std::less<>>& hover) {
    lua_newtable(L); // api
    lua_newtable(L); // tables
    for (const auto& t : j.value("tables", nlohmann::json::array())) {
        const std::string tname = t.value("name", "");
        if (tname.empty()) continue;
        lua_newtable(L);
        setString(L, "id", t.value("id", ""));
        hover[t.value("id", "")] = tname + "\n" + t.value("tip", "");
        lua_newtable(L); // functions
        for (const auto& f : t.value("functions", nlohmann::json::array())) {
            const auto params = f.value("params", nlohmann::json::array());
            // The fewest arguments: the required ones. An optional one can sit
            // between them, timeline.bind(tl, target, property?, fn): a call
            // that leaves it out has one argument fewer, not a missing one.
            int min = 0;
            bool variadic = false;
            for (std::size_t i = 0; i < params.size(); ++i) {
                const std::string pname = params[i].value("name", "");
                if (pname == "...") variadic = true;
                else if (!params[i].value("optional", false)) ++min;
            }
            lua_newtable(L);
            setString(L, "id", f.value("id", ""));
            lua_pushinteger(L, min);
            lua_setfield(L, -2, "min");
            if (!variadic) {
                lua_pushinteger(L, static_cast<lua_Integer>(params.size()));
                lua_setfield(L, -2, "max");
            }
            const std::string review = f.value("review", "");
            lua_pushboolean(L, review == "draft" || review == "missing");
            lua_setfield(L, -2, "draft");
            setString(L, "stability", f.value("stability", "stable"));
            if (f.contains("deprecated") && !f["deprecated"].is_null() && f["deprecated"] != false) {
                if (f["deprecated"].is_string()) setString(L, "deprecated", f["deprecated"].get<std::string>());
                else {
                    lua_pushboolean(L, 1);
                    lua_setfield(L, -2, "deprecated");
                }
            }
            setString(L, "signature", f.value("signature", ""));
            setString(L, "tip", f.value("tip", ""));
            hover[f.value("id", "")] = f.value("signature", "") + "\n" + f.value("tip", "");
            lua_setfield(L, -2, f.value("name", "").c_str());
        }
        lua_setfield(L, -2, "functions");
        lua_setfield(L, -2, tname.c_str());
    }
    lua_setfield(L, -2, "tables");
    lua_newtable(L); // hooks
    for (const auto& h : j.value("hooks", nlohmann::json::array())) {
        const std::string name = h.value("name", "");
        if (name.empty()) continue;
        lua_newtable(L);
        setString(L, "id", h.value("id", ""));
        setString(L, "tip", h.value("tip", ""));
        hover[h.value("id", "")] = "hook \"" + name + "\" (" + h.value("side", "both") + ")\n" + h.value("tip", "");
        lua_setfield(L, -2, name.c_str());
    }
    lua_setfield(L, -2, "hooks");
}

void pushOptions(lua_State* L, const LuaCheckOptions& o) {
    lua_newtable(L);
    lua_pushboolean(L, o.strict);
    lua_setfield(L, -2, "strict");
    lua_pushboolean(L, o.hints);
    lua_setfield(L, -2, "hints");
    lua_pushboolean(L, o.style);
    lua_setfield(L, -2, "style");
    lua_pushinteger(L, o.maxLineLength);
    lua_setfield(L, -2, "max_line_length");
    lua_pushinteger(L, o.maxCyclomaticComplexity);
    lua_setfield(L, -2, "max_cyclomatic_complexity");
    auto list = [&](const char* key, const std::vector<std::string>& v) {
        lua_createtable(L, static_cast<int>(v.size()), 0);
        for (std::size_t i = 0; i < v.size(); ++i) {
            lua_pushlstring(L, v[i].data(), v[i].size());
            lua_rawseti(L, -2, lua_Integer(i) + 1);
        }
        lua_setfield(L, -2, key);
    };
    list("globals", o.globals);
    list("ignore", o.ignore);
}

// The list of diagnostic tables kke_check gives back, at `index`.
std::vector<Diagnostic> readDiagnostics(lua_State* L, int index, std::string_view file) {
    std::vector<Diagnostic> out;
    index = lua_absindex(L, index);
    const lua_Integer n = luaL_len(L, index);
    out.reserve(static_cast<std::size_t>(n));
    for (lua_Integer i = 1; i <= n; ++i) {
        lua_rawgeti(L, index, i);
        const int t = lua_gettop(L);
        Diagnostic d;
        d.source = "lua-check";
        d.file = std::string(file);
        d.code = stringField(L, t, "code");
        d.severity = severityFromName(stringField(L, t, "severity")).value_or(Severity::Warning);
        d.message = stringField(L, t, "message");
        d.tip = stringField(L, t, "tip");
        d.range = {intField(L, t, "line"), intField(L, t, "col"), intField(L, t, "end_line"), intField(L, t, "end_col")};
        lua_getfield(L, t, "fix");
        if (lua_istable(L, -1)) {
            const int f = lua_gettop(L);
            DiagnosticFix fix;
            fix.range = {intField(L, f, "line"), intField(L, f, "col"), intField(L, f, "end_line"), intField(L, f, "end_col")};
            fix.text = stringField(L, f, "text");
            fix.title = stringField(L, f, "title");
            d.fix = std::move(fix);
        }
        lua_pop(L, 1);
        lua_getfield(L, t, "related");
        if (lua_istable(L, -1)) {
            const int r = lua_gettop(L);
            const lua_Integer m = luaL_len(L, r);
            for (lua_Integer k = 1; k <= m; ++k) {
                lua_rawgeti(L, r, k);
                const int e = lua_gettop(L);
                d.related.push_back({std::string(file), intField(L, e, "line"), intField(L, e, "col"), stringField(L, e, "message")});
                lua_pop(L, 1);
            }
        }
        lua_pop(L, 1);
        lua_pop(L, 1); // the diagnostic
        out.push_back(std::move(d));
    }
    return out;
}

std::vector<LuaToken> readTokens(lua_State* L, int index) {
    std::vector<LuaToken> out;
    index = lua_absindex(L, index);
    const lua_Integer n = luaL_len(L, index);
    out.reserve(static_cast<std::size_t>(n));
    for (lua_Integer i = 1; i <= n; ++i) {
        lua_rawgeti(L, index, i);
        LuaToken t;
        lua_rawgeti(L, -1, 1);
        t.line = static_cast<int>(lua_tointeger(L, -1));
        lua_rawgeti(L, -2, 2);
        t.col = static_cast<int>(lua_tointeger(L, -1));
        lua_rawgeti(L, -3, 3);
        t.len = static_cast<int>(lua_tointeger(L, -1));
        lua_rawgeti(L, -4, 4);
        t.kind = kindFromName(lua_isstring(L, -1) ? lua_tostring(L, -1) : "");
        lua_rawgeti(L, -5, 5);
        if (lua_type(L, -1) == LUA_TSTRING) t.id = lua_tostring(L, -1);
        lua_pop(L, 6);
        out.push_back(std::move(t));
    }
    return out;
}

Diagnostic checkerFailed(std::string_view file, const std::string& why) {
    Diagnostic d;
    d.source = "lua-check";
    d.file = std::string(file);
    d.range = {1, 1, 1, 1};
    d.severity = Severity::Error;
    d.code = "K000";
    d.message = "the checker failed: " + why;
    d.tip = "The checker itself failed; the script may still be fine.";
    return d;
}

// Lua's own parser has the last word on syntax: what it rejects never runs.
// Compiles without running, in the checker's state (nothing of the script executes).
std::optional<Diagnostic> luaSyntax(lua_State* L, std::string_view code, std::string_view file) {
    const int top = lua_gettop(L);
    const int status = luaL_loadbufferx(L, code.data(), code.size(), "=x", "t");
    std::optional<Diagnostic> out;
    if (status != LUA_OK) {
        std::string msg;
        const int line = lineOfLuaError(lua_isstring(L, -1) ? lua_tostring(L, -1) : "syntax error", msg);
        Diagnostic d;
        d.source = "lua-check";
        d.file = std::string(file);
        d.range = {line, 1, line, 1};
        d.severity = Severity::Error;
        d.code = "K001";
        d.message = msg;
        d.tip = "Lua can't read this: fix the syntax and the rest gets checked.";
        out = std::move(d);
    }
    lua_settop(L, top);
    return out;
}

} // namespace

LuaChecker::LuaChecker() : LuaChecker(std::filesystem::path()) {}

LuaChecker::LuaChecker(const std::filesystem::path& apiIndexJson) : m_state(std::make_unique<State>()) {
    lua_State* L = luaL_newstate();
    if (!L) {
        m_loadError = "out of memory";
        return;
    }
    m_state->L = L;
    // The checker's own state: the standard libraries it needs, no io/os. It
    // only ever compiles the scripts it checks, never runs them.
    const luaL_Reg libs[] = {{LUA_GNAME, luaopen_base}, {LUA_LOADLIBNAME, luaopen_package}, {LUA_TABLIBNAME, luaopen_table},
                             {LUA_STRLIBNAME, luaopen_string}, {LUA_MATHLIBNAME, luaopen_math}, {LUA_UTF8LIBNAME, luaopen_utf8},
                             {LUA_COLIBNAME, luaopen_coroutine}, {LUA_DBLIBNAME, luaopen_debug}};
    for (const luaL_Reg& l : libs) {
        luaL_requiref(L, l.name, l.func, 1);
        lua_pop(L, 1);
    }
    // require finds the embedded modules only (package.preload), never a file.
    lua_getglobal(L, "package");
    lua_pushliteral(L, "");
    lua_setfield(L, -2, "path");
    lua_pushliteral(L, "");
    lua_setfield(L, -2, "cpath");
    lua_getfield(L, -1, "preload");
    for (std::size_t i = 0; i < kLuaCheckFilesCount; ++i) {
        const EmbeddedFile& f = kLuaCheckFiles[i];
        const std::string name = f.name;
        if (name.size() > 5 && name.compare(name.size() - 5, 5, ".json") == 0) continue;
        const std::string chunk = "@" + name;
        if (luaL_loadbufferx(L, reinterpret_cast<const char*>(f.data), f.size, chunk.c_str(), "t") != LUA_OK) {
            m_loadError = lua_tostring(L, -1);
            lua_pop(L, 3);
            return;
        }
        lua_setfield(L, -2, f.name);
    }
    lua_pop(L, 2); // preload, package

    lua_getglobal(L, "require");
    lua_pushliteral(L, "kke_check");
    if (lua_pcall(L, 1, 1, 0) != LUA_OK) {
        m_loadError = lua_tostring(L, -1);
        lua_pop(L, 1);
        return;
    }
    m_state->module = luaL_ref(L, LUA_REGISTRYINDEX);

    // The API index: the given file, else the one built in.
    nlohmann::json api;
    bool have = false;
    if (!apiIndexJson.empty()) {
        std::ifstream in(apiIndexJson, std::ios::binary);
        if (!in) m_loadError = "can't read " + apiIndexJson.string() + "; using the built-in index";
        else {
            try {
                api = nlohmann::json::parse(in);
                have = true;
            } catch (const std::exception& e) {
                m_loadError = apiIndexJson.string() + ": " + e.what() + "; using the built-in index";
            }
        }
    }
    if (!have) {
        if (const EmbeddedFile* f = embedded("api.json")) {
            try {
                const std::string_view text = textOf(*f);
                api = nlohmann::json::parse(text.begin(), text.end());
                have = true;
            } catch (const std::exception& e) {
                m_loadError = std::string("built-in index: ") + e.what();
            }
        }
    }
    lua_rawgeti(L, LUA_REGISTRYINDEX, m_state->module);
    lua_getfield(L, -1, "setup");
    if (have) pushApi(L, api, m_state->hover);
    else {
        lua_newtable(L);
        lua_newtable(L);
        lua_setfield(L, -2, "tables");
        lua_newtable(L);
        lua_setfield(L, -2, "hooks");
    }
    if (lua_pcall(L, 1, 0, 0) != LUA_OK) {
        m_loadError = lua_tostring(L, -1);
        lua_pop(L, 1);
    }
    lua_pop(L, 1);
}

LuaChecker::~LuaChecker() = default;

std::vector<Diagnostic> LuaChecker::check(std::string_view code, std::string_view file, const LuaCheckOptions& opts) const {
    return analyze(code, file, opts).diagnostics;
}

LuaChecker::Analysis LuaChecker::analyze(std::string_view code, std::string_view file, const LuaCheckOptions& opts) const {
    Analysis out;
    lua_State* L = m_state->L;
    if (!L || m_state->module == LUA_NOREF) {
        out.diagnostics.push_back(checkerFailed(file, m_loadError.empty() ? "not loaded" : m_loadError));
        return out;
    }
    const int top = lua_gettop(L);
    lua_rawgeti(L, LUA_REGISTRYINDEX, m_state->module);
    lua_getfield(L, -1, "analyze");
    lua_pushlstring(L, code.data(), code.size());
    pushOptions(L, opts);
    if (lua_pcall(L, 2, 2, 0) != LUA_OK) {
        out.diagnostics.push_back(checkerFailed(file, lua_isstring(L, -1) ? lua_tostring(L, -1) : "error"));
        lua_settop(L, top);
        return out;
    }
    out.diagnostics = readDiagnostics(L, -2, file);
    out.tokens = readTokens(L, -1);
    lua_settop(L, top);

    // Lua's parser and luacheck's must agree; Lua's wins.
    const std::optional<Diagnostic> lua = luaSyntax(L, code, file);
    bool luacheckSyntax = false;
    for (const Diagnostic& d : out.diagnostics) luacheckSyntax = luacheckSyntax || d.code == "K001";
    if (lua && !luacheckSyntax) {
        // Lua rejects what luacheck reads (a limit such as too many locals): Lua's message.
        out.diagnostics.insert(out.diagnostics.begin(), *lua);
    } else if (!lua && luacheckSyntax) {
        // luacheck rejects valid Lua: say the checker could not read it, not that the script is wrong.
        for (Diagnostic& d : out.diagnostics) {
            if (d.code != "K001") continue;
            d.code = "K000";
            d.severity = Severity::Info;
            d.message = "the checker can't read this (Lua can): " + d.message;
            d.tip = "The checker itself failed; the script may still be fine.";
        }
    }
    // Lua's own message for a syntax error is the familiar one; luacheck's position is better.
    if (lua && luacheckSyntax) {
        for (Diagnostic& d : out.diagnostics)
            if (d.code == "K001") d.message = lua->message;
    }
    return out;
}

std::vector<Diagnostic> LuaChecker::checkFile(const std::filesystem::path& path, const LuaCheckOptions& opts) const {
    std::ifstream in(path, std::ios::binary);
    if (!in) {
        Diagnostic d;
        d.source = "lua-check";
        d.file = path.generic_string();
        d.severity = Severity::Error;
        d.code = "K002";
        d.message = "can't read " + path.generic_string();
        d.tip = "The file could not be read.";
        return {d};
    }
    std::ostringstream s;
    s << in.rdbuf();
    return check(s.str(), path.generic_string(), opts);
}

std::vector<LuaToken> LuaChecker::tokens(std::string_view code) const {
    LuaCheckOptions o;
    o.hints = false;
    return analyze(code, "", o).tokens;
}

std::string LuaChecker::hoverText(std::string_view id) const {
    auto it = m_state->hover.find(id);
    return it == m_state->hover.end() ? std::string() : it->second;
}

std::vector<std::string> LuaChecker::extraGlobals(lua_State* vm) const {
    std::vector<std::string> out;
    lua_State* L = m_state->L;
    if (!vm || !L || m_state->module == LUA_NOREF) return out;
    lua_rawgeti(L, LUA_REGISTRYINDEX, m_state->module);
    lua_getfield(L, -1, "known");
    const int known = lua_gettop(L);
    lua_pushglobaltable(vm);
    lua_pushnil(vm);
    while (lua_next(vm, -2) != 0) {
        if (lua_type(vm, -2) == LUA_TSTRING && (lua_istable(vm, -1) || lua_isfunction(vm, -1))) {
            const std::string name = lua_tostring(vm, -2);
            lua_pushvalue(L, known);
            lua_pushlstring(L, name.data(), name.size());
            if (lua_pcall(L, 1, 1, 0) == LUA_OK && !lua_toboolean(L, -1)) out.push_back(name);
            lua_pop(L, 1);
        }
        lua_pop(vm, 1);
    }
    lua_pop(vm, 1);
    lua_pop(L, 2);
    std::sort(out.begin(), out.end());
    return out;
}

std::vector<LuaChecker::Code> LuaChecker::codes() const {
    std::vector<Code> out;
    lua_State* L = m_state->L;
    if (!L || m_state->module == LUA_NOREF) return out;
    lua_rawgeti(L, LUA_REGISTRYINDEX, m_state->module);
    lua_getfield(L, -1, "codes");
    lua_pushnil(L);
    while (lua_next(L, -2) != 0) {
        Code c;
        c.code = lua_tostring(L, -2);
        lua_rawgeti(L, -1, 1);
        c.severity = severityFromName(lua_tostring(L, -1)).value_or(Severity::Warning);
        lua_rawgeti(L, -2, 2);
        c.tip = lua_tostring(L, -1);
        lua_pop(L, 3);
        out.push_back(std::move(c));
    }
    lua_pop(L, 2);
    std::sort(out.begin(), out.end(), [](const Code& a, const Code& b) { return a.code < b.code; });
    return out;
}

std::string_view tokenKindName(LuaTokenKind k) {
    const auto i = static_cast<std::size_t>(k);
    return i < std::size(kTokenKinds) ? kTokenKinds[i] : "name";
}

FileStamp fileStamp(const std::filesystem::path& path) {
    std::error_code ec;
    FileStamp s;
    const auto size = std::filesystem::file_size(path, ec);
    if (ec) return s;
    const auto t = std::filesystem::last_write_time(path, ec);
    if (ec) return s;
    s.size = size;
    s.mtimeNs = std::chrono::duration_cast<std::chrono::nanoseconds>(t.time_since_epoch()).count();
    s.exists = true;
    return s;
}

std::vector<Diagnostic> checkCompiledGraph(const CompiledGraph& compiled, const std::string& graphName, const LuaCheckOptions& opts) {
    std::vector<Diagnostic> out = graphDiagnostics(compiled, graphName);
    if (compiled.lua.empty()) return out;
    LuaCheckOptions o = opts;
    o.hints = false;
    // The game nodes' helper table (kke/GameNodes.h) is made when a game loads, so the checker's list of the engine's
    // names does not hold it: a correct graph got a warning "undefined variable 'node'" for every node-made call (G76).
    if (std::find(o.globals.begin(), o.globals.end(), "node") == o.globals.end()) o.globals.push_back("node");
    for (Diagnostic d : defaultLuaChecker().check(compiled.lua, graphName, o)) {
        // Unused names, shadowing and unreachable code in machine-made Lua are not the creator's to fix.
        const bool tidiness = d.code.size() == 4 && d.code[0] == 'L' && d.code[1] >= '2' && d.code[1] <= '6';
        if (tidiness || d.severity == Severity::Hint || d.severity == Severity::Info) continue;
        const int line = d.range.line;
        const int node = (line >= 1 && line <= static_cast<int>(compiled.lineNode.size())) ? compiled.lineNode[static_cast<std::size_t>(line - 1)] : 0;
        d.related.push_back({graphName + " (Lua)", line, d.range.col, "in the Lua made from the graph (Show Lua)"});
        d.source = "node-graph";
        if (node) d.nodeId = node;
        d.range = {};
        d.fix.reset(); // a fix to generated Lua would be lost on the next compile
        out.push_back(std::move(d));
    }
    return out;
}

LuaChecker& defaultLuaChecker() {
    static LuaChecker checker;
    return checker;
}

std::vector<Diagnostic> luaCheck(std::string_view code, std::string_view file, const LuaCheckOptions& opts) {
    return defaultLuaChecker().check(code, file, opts);
}
std::vector<Diagnostic> luaCheckFile(const std::filesystem::path& path, const LuaCheckOptions& opts) {
    return defaultLuaChecker().checkFile(path, opts);
}
std::vector<LuaToken> luaTokens(std::string_view code) { return defaultLuaChecker().tokens(code); }

} // namespace kke
