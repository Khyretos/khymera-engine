#include "khy/ScriptVM.h"
#include "khy/GameNodes.h"
#include "khy/Isolation.h"
#include "khy/Text.h"
#include "khy/DevTools.h"
#include "khy/LuaAux.h"
#include "khy/Random.h"
#include "khy/Profiler.h"

// Not <lua.hpp>: that wraps the headers in extern "C", and our Lua is
// compiled as C++ (see CMakeLists.txt), so its symbols are C++ ones.
#include <lua.h>
#include <lualib.h>
#include <nlohmann/json.hpp>

#include <algorithm>
#include <atomic>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <mutex>
#include <set>
#include <sstream>
#include <tuple>
#include <unordered_map>

namespace khy {

namespace {

// The Lua half of the scripting layer: hook, timer, Vec. Kept in Lua
// because it's easier to read and change there, and it's what a Garry's
// Mod scripter would expect to find (GMod's own hook.lua / timer.lua are
// Lua too). It receives its privileged helpers as arguments and keeps
// them as locals, so scripts can't reach them.
const char* kBootstrap = R"LUA(
local report, budgetReset, traceback, setCurrent, getCurrent, isolate = ...
local G = _G
local hooks = {}   -- event -> array of { name, fn, source }
local timers = {}  -- key -> { at, interval, reps, fn, source, name }
local now = 0

-- No table per call: the results pass straight through.
local function finish(source, prev, ok, ...)
  setCurrent(prev)
  if not ok then report(source, tostring((...))) return nil end
  return ...
end
local function call(source, fn, ...)
  local prev = getCurrent()
  setCurrent(source)
  budgetReset()
  return finish(source, prev, xpcall(fn, traceback, ...))
end

hook = {}
function hook.Add(event, name, fn)
  assert(type(event) == "string", "hook.Add: event must be a string")
  assert(type(fn) == "function", "hook.Add: fn must be a function")
  -- A list is never changed once made: Add and Remove make a new one, so
  -- hook.Run can walk the one it started with without copying it each time.
  local list = table.move(hooks[event] or {}, 1, #(hooks[event] or {}), 1, {})
  local entry = { name = name, fn = fn, source = getCurrent() }
  local replaced = false
  for i, h in ipairs(list) do
    if h.name == name then list[i] = entry replaced = true break end
  end
  if not replaced then list[#list + 1] = entry end
  hooks[event] = list
end
function hook.Remove(event, name)
  local old = hooks[event]
  if not old then return end
  for i, h in ipairs(old) do
    if h.name == name then
      local list = table.move(old, 1, #old, 1, {})
      table.remove(list, i)
      hooks[event] = list
      return
    end
  end
end
function hook.GetTable()
  local t = {}
  for e, list in pairs(hooks) do
    t[e] = {}
    for _, h in ipairs(list) do t[e][h.name] = h.fn end
  end
  return t
end
-- Like GMod: the first hook that returns something stops the rest and
-- that value is the result.
local fired = {}  -- event -> how many times hook.Run ran it (the editor's Events view)
local firedBy = {} -- event -> { script that ran it ("" for the engine) -> times } (the editor's events graph)
function hook.Run(event, ...)
  fired[event] = (fired[event] or 0) + 1
  local who = getCurrent() or ""
  local by = firedBy[event]
  if not by then by = {} firedBy[event] = by end
  by[who] = (by[who] or 0) + 1
  local list = hooks[event]
  if not list then return nil end
  for i = 1, #list do
    local h = list[i]
    local a, b, c = call(h.source, h.fn, ...)
    if a ~= nil then return a, b, c end
  end
end

timer = {}
function timer.Simple(delay, fn)
  timers[{}] = { at = now + (tonumber(delay) or 0), interval = 0, reps = 1, fn = fn, source = getCurrent() }
end
function timer.Create(name, delay, reps, fn)
  assert(type(fn) == "function", "timer.Create: fn must be a function")
  delay = tonumber(delay) or 0
  timers[name] = { at = now + delay, interval = delay, reps = tonumber(reps) or 1, fn = fn, source = getCurrent(), name = name }
end
function timer.Remove(name) timers[name] = nil end
function timer.Exists(name) return timers[name] ~= nil end

local function tick(t)
  now = t
  local due = {}
  for k, tm in pairs(timers) do if tm.at <= now then due[#due + 1] = k end end
  table.sort(due, function(a, b) return timers[a].at < timers[b].at end)
  for _, k in ipairs(due) do
    local tm = timers[k]
    if tm then
      if tm.reps == 1 then timers[k] = nil
      else
        if tm.reps > 1 then tm.reps = tm.reps - 1 end
        tm.at = tm.at + math.max(tm.interval, 0.001)
        if tm.at < now then tm.at = now + math.max(tm.interval, 0.001) end
      end
      call(tm.source, tm.fn)
    end
  end
end

-- Per-script environments (docs/SCRIPTING.md "Safety"): each script's globals
-- live in its own table, so one script can't read or clobber another's.
-- Engine and library tables (hook, physics, string, ...) are seen through
-- read-only views: a script can't replace physics.box for everyone else.
-- Scripts share data on purpose through `shared` and hook.Run.
local envs = {}
shared = {}
local function readonly(t, name)
  return setmetatable({}, {
    __index = t,
    __newindex = function(_, k)
      error(name .. "." .. tostring(k) .. ": engine tables are read-only (keep your data in a local, or in shared)", 2)
    end,
    -- (a walker of its own: `next, t` handed the script the real table, which it could then change for everyone: review R10)
    __pairs = function() return function(_, k) return next(t, k) end, nil, nil end,
    __len = function() return #t end,
    __metatable = "read-only",
  })
end
local function envFor(source)
  if not isolate then return G end
  local e = envs[source]
  if e then return e end
  local views = {}
  e = setmetatable({}, {
    __index = function(_, k)
      local v = G[k]
      if type(v) ~= "table" or v == shared then return v end
      local view = views[k]
      if not view or view.of ~= v then
        view = { of = v, t = readonly(v, tostring(k)) }
        views[k] = view
      end
      return view.t
    end,
    __metatable = "environment",
  })
  rawset(e, "_G", e)
  envs[source] = e
  return e
end

local function unload(source)
  for event, list in pairs(hooks) do
    local kept = {}
    for _, h in ipairs(list) do if h.source ~= source then kept[#kept + 1] = h end end
    if #kept ~= #list then hooks[event] = kept end -- a new list (see hook.Add); assigning a field that exists is fine mid-pairs
  end
  for k, tm in pairs(timers) do if tm.source == source then timers[k] = nil end end
  envs[source] = nil
end

local function count(event)
  local list = hooks[event]
  return list and #list or 0
end

-- Vec(x, y, z): the vector type every binding takes and returns.
local V = {}
V.__index = V
function Vec(x, y, z) return setmetatable({ x = x or 0, y = y or 0, z = z or 0 }, V) end
V.__add = function(a, b) return Vec(a.x + b.x, a.y + b.y, a.z + b.z) end
V.__sub = function(a, b) return Vec(a.x - b.x, a.y - b.y, a.z - b.z) end
V.__unm = function(a) return Vec(-a.x, -a.y, -a.z) end
V.__mul = function(a, b)
  if type(a) == "number" then return Vec(a * b.x, a * b.y, a * b.z) end
  if type(b) == "number" then return Vec(a.x * b, a.y * b, a.z * b) end
  return Vec(a.x * b.x, a.y * b.y, a.z * b.z)
end
V.__div = function(a, b) return Vec(a.x / b, a.y / b, a.z / b) end
V.__eq = function(a, b) return a.x == b.x and a.y == b.y and a.z == b.z end
V.__tostring = function(a) return string.format("Vec(%.3f, %.3f, %.3f)", a.x, a.y, a.z) end
function V:length() return math.sqrt(self.x * self.x + self.y * self.y + self.z * self.z) end
function V:normalized() local l = self:length() if l < 1e-9 then return Vec(0, 0, 0) end return self / l end
function V:dot(o) return self.x * o.x + self.y * o.y + self.z * o.z end
function V:cross(o) return Vec(self.y * o.z - self.z * o.y, self.z * o.x - self.x * o.z, self.x * o.y - self.y * o.x) end
-- Shared metatables are locked: a script can't change + on every Vec, or
-- string methods, for the other scripts.
V.__metatable = "Vec"
getmetatable("").__metatable = "string"

-- The editor's Scripts and Events views (ScriptVM::listing): every hook and
-- timer with its script, and how often each event ran.
local function listing() return hooks, timers, fired, now, firedBy end

-- The hooks one script added for an event, run once: a script loaded or reloaded after Init gets its Init now, so what
-- it sets up (sky, sounds, spawned things) applies at once, without restarting the game (ScriptVM::runFile).
local function runOf(event, source)
  for _, h in ipairs(hooks[event] or {}) do
    if h.source == source then call(h.source, h.fn) end
  end
end

return hook.Run, tick, unload, V, count, envFor, listing, runOf
)LUA";

// The VM is the user data of the allocator it gave lua_newstate (allocate
// below), the same for every coroutine of that state.
ScriptVM* vmOf(lua_State* L) {
    void* ud = nullptr;
    lua_getallocf(L, &ud);
    return static_cast<ScriptVM*>(ud);
}

void* allocate(void* ud, void* ptr, size_t osize, size_t nsize) {
    auto* vm = static_cast<ScriptVM*>(ud);
    size_t& used = vm->memUsedRef();
    const size_t old = ptr ? osize : 0;
    if (nsize == 0) {
        std::free(ptr);
        used -= old;
        return nullptr;
    }
    if (nsize > old && used - old + nsize > vm->limits().memoryBytes) return nullptr; // Lua raises "not enough memory"
    void* p = std::realloc(ptr, nsize);
    if (p) used = used - old + nsize;
    return p;
}

// Runs every 1000 instructions. Over budget, the script is stopped for
// good: every call into Lua runs on its own coroutine (ScriptVM::resume),
// and yielding it from here unwinds straight past any pcall the script
// wrapped around its loop. Where yielding isn't possible (inside a C
// function such as table.sort's comparator) it raises an error instead;
// the next check after that, back in plain Lua, yields.
void countHook(lua_State* L, lua_Debug*) {
    ScriptVM* vm = vmOf(L);
    if (vm->chargeBudget(1000) && !vm->stopping()) return;
    if (!vm->stopping()) {
        // Where the loop is, for the report (the editor jumps there).
        lua_Debug ar;
        if (lua_getstack(L, 0, &ar) && lua_getinfo(L, "Sl", &ar) && ar.source && ar.source[0] == '@')
            vm->stoppedAt(ar.source + 1, ar.currentline);
        else
            vm->stoppedAt({}, 0);
    }
    vm->beginStop();
    if (lua_isyieldable(L)) {
        lua_yield(L, 0);
        return;
    }
    khy::luaError(L, "script ran too long (an endless loop?) and was stopped after %llu instructions",
                  static_cast<unsigned long long>(vm->limits().instructionsPerCall));
}

int luaReport(lua_State* L) {
    vmOf(L)->reportError(luaL_checkstring(L, 1), luaL_checkstring(L, 2));
    return 0;
}
int luaBudgetReset(lua_State* L) {
    vmOf(L)->resetBudget();
    return 0;
}
int luaSetCurrent(lua_State* L) {
    vmOf(L)->switchSource(luaL_optstring(L, 1, ""));
    return 0;
}
int luaGetCurrent(lua_State* L) {
    lua_pushstring(L, vmOf(L)->currentSource().c_str());
    return 1;
}
int luaPrint(lua_State* L) {
    const int n = lua_gettop(L);
    std::string out;
    for (int i = 1; i <= n; ++i) {
        size_t len = 0;
        const char* s = luaL_tolstring(L, i, &len);
        if (i > 1) out += '\t';
        out.append(s, len);
        lua_pop(L, 1);
    }
    ScriptVM* vm = vmOf(L);
    if (vm->printSink) vm->printSink(vm->currentSource(), out);
    return 0;
}
// math.randomseed with the engine's seed: called with numbers it seeds
// with them as before (reproducible); called bare, Lua would take the
// clock and an address, so the next seed of the VM's own series is used.
int luaRandomSeed(lua_State* L) {
    const int n = lua_gettop(L);
    lua_pushvalue(L, lua_upvalueindex(1)); // Lua's own randomseed
    if (n == 0) {
        const uint64_t seed = vmOf(L)->nextReseed();
        lua_pushinteger(L, static_cast<lua_Integer>(seed));
        lua_pushinteger(L, static_cast<lua_Integer>(splitmix64(seed)));
    } else {
        for (int i = 1; i <= n; ++i) lua_pushvalue(L, i);
    }
    lua_call(L, n == 0 ? 2 : n, 2);
    return 2;
}
int tracebackOf(lua_State* L) {
    luaL_traceback(L, lua_tothread(L, 1), lua_tostring(L, 2), 0);
    return 1;
}
// G376: engine call timing (ScriptVM::timeEngineCalls). Scripts run on one thread.
bool g_timeCalls = false;
std::vector<double> g_childSeconds; // per open timed call: time spent in engine calls inside it
// Lua is built as C++, so its protected call catches every C++ exception with catch (...) and raises an error with no message
// ("nil": water.river on a phone). An engine call that throws now raises a Lua error with the exception's text.
int callGuarded(ScriptVM::Fn& fn, lua_State* L) {
    // Released (ScriptVM::releaseFunctions): its module's code is gone or on its way back (a hot module reloading).
    if (!fn) return luaL_error(L, "this engine function is not there now: the C++ module that made it was unloaded (or is reloading)");
    std::string what;
    try {
        return fn(L);
    } catch (const std::exception& e) {
        what = e.what();
        if (what.empty()) what = "engine error";
    }
    return luaL_error(L, "%s", what.c_str()); // outside the handler: the exception is gone before Lua unwinds
}

int trampoline(lua_State* L) {
    auto* fn = static_cast<ScriptVM::Fn*>(lua_touserdata(L, lua_upvalueindex(1)));
    if (!g_timeCalls) return callGuarded(*fn, L);
    auto* seconds = static_cast<double*>(lua_touserdata(L, lua_upvalueindex(2)));
    auto* calls = static_cast<uint64_t*>(lua_touserdata(L, lua_upvalueindex(3)));
    // determinism: ok (start-up profiling only, never feeds game state)
    struct Timer {
        double* seconds;
        uint64_t* calls;
        std::chrono::steady_clock::time_point start = std::chrono::steady_clock::now();
        Timer(double* s, uint64_t* c) : seconds(s), calls(c) { g_childSeconds.push_back(0.0); }
        ~Timer() { // also on a Lua error thrown through here
            const double all = std::chrono::duration<double>(std::chrono::steady_clock::now() - start).count();
            *seconds += all - g_childSeconds.back();
            ++*calls;
            g_childSeconds.pop_back();
            if (!g_childSeconds.empty()) g_childSeconds.back() += all;
        }
    } timer(seconds, calls);
    return callGuarded(*fn, L);
}

} // namespace

std::string ScriptVM::collector() const {
    if (!m_L) return "incremental";
    // lua_gc answers with the mode it had before; switch to incremental and back to read it.
    const int before = lua_gc(m_L, LUA_GCINC);
    if (before == LUA_GCGEN) lua_gc(m_L, LUA_GCGEN);
    return before == LUA_GCGEN ? "generational" : "incremental";
}

ScriptVM::ScriptVM() : ScriptVM(Limits{}) {}

ScriptVM::ScriptVM(const Limits& limits) : m_limits(limits) {
    // math.random starts from the engine's seed, never Lua's clock-based one.
    m_randomSeed = m_limits.randomSeed ? *m_limits.randomSeed : deriveSeed(sessionSeed(), "lua");
    // Lua 5.5 takes the seed of its string hashing from the host (5.4 made one
    // up from the clock and addresses). It comes from the same series, so the
    // order pairs() walks string keys in is the same for the same seed, run
    // after run and in a replay. (Keys that are tables or userdata still hash
    // by address: sort, or keep a list, where the order matters.)
    const auto hashSeed = static_cast<unsigned>(splitmix64(m_randomSeed ^ 0x6c75612e68617368ull) >> 32); // "lua.hash"
    m_L = lua_newstate(allocate, this, hashSeed);
    if (!m_L) return;
    // Incremental is Lua's own default; the generational mode is for scripts that make many short-lived tables.
    bool generational = m_limits.generationalGc;
    if (const char* gc = dev::env("KHY_LUA_GC"); gc && *gc) generational = std::strcmp(gc, "generational") == 0;
    if (generational) lua_gc(m_L, LUA_GCGEN);

    // The safe standard libraries only.
    const luaL_Reg libs[] = {{LUA_GNAME, luaopen_base},       {LUA_TABLIBNAME, luaopen_table}, {LUA_STRLIBNAME, luaopen_string},
                             {LUA_MATHLIBNAME, luaopen_math}, {LUA_UTF8LIBNAME, luaopen_utf8}, {LUA_COLIBNAME, luaopen_coroutine}};
    for (const luaL_Reg& l : libs) {
        luaL_requiref(m_L, l.name, l.func, 1);
        lua_pop(m_L, 1);
    }
    lua_getglobal(m_L, LUA_MATHLIBNAME);
    lua_getfield(m_L, -1, "randomseed");
    lua_pushvalue(m_L, -1);
    lua_pushinteger(m_L, static_cast<lua_Integer>(m_randomSeed));
    lua_pushinteger(m_L, static_cast<lua_Integer>(splitmix64(m_randomSeed)));
    lua_call(m_L, 2, 0);
    lua_pushcclosure(m_L, luaRandomSeed, 1);
    lua_setfield(m_L, -2, "randomseed");
    lua_pop(m_L, 1);
    for (const char* name : {"dofile", "loadfile", "load", "require"}) {
        lua_pushnil(m_L);
        lua_setglobal(m_L, name);
    }
    lua_getglobal(m_L, "string");
    lua_pushnil(m_L);
    lua_setfield(m_L, -2, "dump");
    lua_pop(m_L, 1);
    lua_pushcfunction(m_L, luaPrint);
    lua_setglobal(m_L, "print");
    // debug.traceback only, kept in the registry; the debug library itself
    // never becomes a global.
    luaL_requiref(m_L, "debug", luaopen_debug, 0);
    lua_getfield(m_L, -1, "traceback");
    lua_setfield(m_L, LUA_REGISTRYINDEX, "khy.traceback");
    lua_pop(m_L, 1);

    lua_sethook(m_L, countHook, LUA_MASKCOUNT, 1000);

    if (luaL_loadbufferx(m_L, kBootstrap, std::strlen(kBootstrap), "=khy_bootstrap", "t") != LUA_OK) {
        reportError("engine", lua_tostring(m_L, -1));
        lua_pop(m_L, 1);
        return;
    }
    lua_pushcfunction(m_L, luaReport);
    lua_pushcfunction(m_L, luaBudgetReset);
    lua_getfield(m_L, LUA_REGISTRYINDEX, "khy.traceback");
    lua_pushcfunction(m_L, luaSetCurrent);
    lua_pushcfunction(m_L, luaGetCurrent);
    lua_pushboolean(m_L, m_limits.isolateScripts);
    if (lua_pcall(m_L, 6, 8, 0) != LUA_OK) {
        reportError("engine", lua_tostring(m_L, -1));
        lua_pop(m_L, 1);
        return;
    }
    // Stack: runHook, tick, unload, V, count, envFor, listing, runOf
    m_runOfRef = luaL_ref(m_L, LUA_REGISTRYINDEX);
    lua_setfield(m_L, LUA_REGISTRYINDEX, "khy.listing");
    m_envRef = luaL_ref(m_L, LUA_REGISTRYINDEX);
    lua_setfield(m_L, LUA_REGISTRYINDEX, "khy.hookCount");
    lua_setfield(m_L, LUA_REGISTRYINDEX, "khy.Vec");
    m_unloadRef = luaL_ref(m_L, LUA_REGISTRYINDEX);
    m_timersRef = luaL_ref(m_L, LUA_REGISTRYINDEX);
    m_runHookRef = luaL_ref(m_L, LUA_REGISTRYINDEX);
    // The helpers behind the game nodes (`node.*`), in the VM's own globals: scripts see them read-only.
    const char* prelude = gameNodePrelude();
    if (luaL_loadbufferx(m_L, prelude, std::strlen(prelude), "=khy_nodes", "t") != LUA_OK || lua_pcall(m_L, 0, 0, 0) != LUA_OK) {
        reportError("engine", lua_tostring(m_L, -1));
        lua_pop(m_L, 1);
    }
}

uint64_t ScriptVM::nextReseed() {
    return splitmix64(m_randomSeed + 0x9e3779b97f4a7c15ull * ++m_reseeds);
}

ScriptVM::~ScriptVM() {
    if (m_L) lua_close(m_L);
    m_idleThreads.clear();
}

namespace {

// "path/to/x.lua:12: attempt to ..." -> path, 12. Lua puts the chunk's name
// first; the first ":<digits>:" on the first line ends it (so a Windows
// "C:\\..." path still works).
bool locationOf(const std::string& message, std::string& file, int& line) {
    const std::size_t eol = std::min(message.find('\n'), message.size());
    for (std::size_t i = 0; i < eol; ++i) {
        if (message[i] != ':' || i == 0) continue;
        std::size_t j = i + 1;
        while (j < eol && message[j] >= '0' && message[j] <= '9') ++j;
        if (j > i + 1 && j < eol && message[j] == ':') {
            file = message.substr(0, i);
            line = std::stoi(message.substr(i + 1, j - i - 1));
            return true;
        }
    }
    return false;
}

} // namespace

void ScriptVM::reportError(const std::string& source, const std::string& message, Error::Kind kind) {
    if (m_errors.size() >= 200) m_errors.erase(m_errors.begin()); // a hook failing every frame mustn't grow forever
    Error e{source, message, {}, 0, kind};
    if (!locationOf(message, e.file, e.line)) e.file = source;
    m_errors.push_back(e);
    if (printSink) printSink(source, "ERROR: " + message);
}

Diagnostic ScriptVM::toDiagnostic(const Error& e) {
    Diagnostic d;
    d.source = "lua-runtime";
    d.file = e.file.empty() ? e.source : e.file;
    d.range = {e.line, e.line > 0 ? 1 : 0, e.line, e.line > 0 ? 1 : 0};
    d.severity = Severity::Error;
    // The first line says it; the traceback goes in related places.
    const std::size_t eol = e.message.find('\n');
    d.message = e.message.substr(0, eol);
    if (std::string f; e.line > 0 && locationOf(d.message, f, d.range.line)) {
        const std::size_t cut = d.message.find(':', f.size() + 1);
        if (cut != std::string::npos) d.message = d.message.substr(cut + 1);
        if (!d.message.empty() && d.message[0] == ' ') d.message.erase(0, 1);
    }
    switch (e.kind) {
    case Error::Kind::Runaway:
        d.code = "R001";
        d.tip = "Ran too long and was stopped: look for a loop that never ends.";
        break;
    case Error::Kind::OutOfMemory:
        d.code = "R002";
        d.tip = "The script used up its memory and was stopped.";
        break;
    case Error::Kind::BadYield:
        d.code = "R004";
        d.tip = "coroutine.yield only works inside a coroutine (coroutine.wrap).";
        break;
    case Error::Kind::Error:
        d.code = "R003";
        d.tip = "The script stopped with an error here.";
        break;
    }
    if (eol != std::string::npos) {
        // traceback lines: "\tpath:12: in function 'f'"
        std::size_t at = eol + 1;
        while (at < e.message.size()) {
            std::size_t end = e.message.find('\n', at);
            if (end == std::string::npos) end = e.message.size();
            std::string l = e.message.substr(at, end - at);
            while (!l.empty() && (l[0] == '\t' || l[0] == ' ')) l.erase(0, 1);
            std::string f;
            int ln = 0;
            if (locationOf(l, f, ln) && f != "[C]") {
                const std::size_t cut = l.find(':', f.size() + 1);
                std::string what = cut == std::string::npos ? l : l.substr(cut + 1);
                if (!what.empty() && what[0] == ' ') what.erase(0, 1);
                d.related.push_back({f, ln, 1, what});
            }
            at = end + 1;
        }
    }
    return d;
}

std::vector<Diagnostic> ScriptVM::diagnostics() const {
    std::vector<Diagnostic> out;
    out.reserve(m_errors.size());
    for (const Error& e : m_errors) out.push_back(toDiagnostic(e));
    return out;
}

void ScriptVM::switchSource(const std::string& source) {
    const auto t = std::chrono::steady_clock::now(); // determinism: ok (each script's CPU time, for display)
    if (!m_current.empty()) {
        const double seconds = std::chrono::duration<double>(t - m_switchedAt).count();
        m_cpuSeconds[m_current] += seconds;
        // While a capture runs (KHY_PROFILE), each script's time shows as "lua script: <file>" next to the modules (which Lua file a
        // long Scripts.update frame was spent in; the phone's 10.7 ms a frame had no names).
        if (Profiler& p = Profiler::get(); p.capturing()) {
            auto it = m_profileIds.find(m_current);
            if (it == m_profileIds.end()) it = m_profileIds.emplace(m_current, p.intern("lua script: " + m_current)).first;
            p.addModuleTime(it->second, seconds * 1000.0);
        }
    }
    m_switchedAt = t;
    m_current = source;
}

void ScriptVM::resetBudget() {
    m_budgetUsed = 0;
    m_stopping = false;
}

double ScriptVM::cpuSeconds(const std::string& source) const {
    auto it = m_cpuSeconds.find(source);
    return it == m_cpuSeconds.end() ? 0.0 : it->second;
}

// Every entry into script code comes through here. The function and its
// arguments are moved onto a fresh coroutine and resumed; a yield out of it
// can only be the instruction-budget hook stopping a runaway script (or a
// script yielding where there is no coroutine of its own, an error). Leaves
// exactly `nresults` values on m_L when it returns true, nothing otherwise.
bool ScriptVM::resume(int nargs, int nresults, const std::string& source) {
    const std::string prev = m_current;
    switchSource(source);
    resetBudget();
    // A coroutine left over from an earlier call, reset, or a new one. A call
    // made from inside a call (a script calling engine code that runs a hook)
    // takes another, so they nest as before.
    int coRef = LUA_NOREF;
    lua_State* co = nullptr;
    if (!m_idleThreads.empty()) {
        coRef = m_idleThreads.back();
        m_idleThreads.pop_back();
        lua_rawgeti(m_L, LUA_REGISTRYINDEX, coRef); // m_L: ... fn args co
        co = lua_tothread(m_L, -1);
    } else {
        co = lua_newthread(m_L);                    // m_L: ... fn args co
        lua_pushvalue(m_L, -1);
        coRef = luaL_ref(m_L, LUA_REGISTRYINDEX);
    }
    lua_insert(m_L, -(nargs + 2));        // m_L: ... co fn args
    lua_xmove(m_L, co, nargs + 1);        // m_L: ... co      co: fn args
    int nres = 0;
    const int status = lua_resume(co, m_L, nargs, &nres);
    bool ok = false;
    if (status == LUA_OK) {
        lua_settop(co, nresults);         // drops extras, pads with nil
        lua_xmove(co, m_L, nresults);     // m_L: ... co results
        lua_remove(m_L, -(nresults + 1));
        ok = true;
    } else if (status == LUA_YIELD) {
        // Budget stop: m_current is the script that was running (hook.Run
        // and timers switch to each callback's own script).
        const std::string culprit = m_current.empty() ? source : m_current;
        if (m_stopping) {
            stopScript(culprit);
        } else {
            reportError(culprit, "coroutine.yield() outside a coroutine (make one with coroutine.wrap)", Error::Kind::BadYield);
        }
        lua_pop(m_L, 1);
    } else {
        const char* msg = lua_tostring(co, -1);
        std::string text = msg ? msg : "(error object is not a string)";
        // The traceback needs memory too: build it under pcall, and not at
        // all when memory is what ran out (the message says enough then).
        if (status != LUA_ERRMEM) {
            lua_pushcfunction(m_L, tracebackOf);
            lua_pushvalue(m_L, -2);       // co
            lua_pushlstring(m_L, text.data(), text.size());
            if (lua_pcall(m_L, 2, 1, 0) == LUA_OK && lua_isstring(m_L, -1)) text = lua_tostring(m_L, -1);
            lua_pop(m_L, 1);
        }
        reportError(m_current.empty() ? source : m_current, text,
                    status == LUA_ERRMEM ? Error::Kind::OutOfMemory : Error::Kind::Error);
        lua_pop(m_L, 1);                  // co
    }
    // A call that returned left nothing behind (its to-be-closed variables
    // closed on the way out): the coroutine is reused as it is, stack and
    // all. One that failed or was stopped is reset first, which also frees
    // what it held and runs its to-be-closed variables now rather than
    // whenever the GC gets to it.
    if (ok) lua_settop(co, 0);
    else lua_closethread(co, m_L);
    if (m_idleThreads.size() < 8) m_idleThreads.push_back(coRef);
    else luaL_unref(m_L, LUA_REGISTRYINDEX, coRef);
    switchSource(prev);
    m_stopping = false;
    return ok;
}

void ScriptVM::stopScript(const std::string& source) {
    // "file:line: " first, where the budget ran out: the editor's Problems
    // panel (and any log reader) jumps to the loop.
    const std::string where = m_stopFile.empty() ? std::string() : m_stopFile + ":" + std::to_string(m_stopLine) + ": ";
    reportError(source, where + "ran too long (over " + std::to_string(m_limits.instructionsPerCall) +
                            " instructions in one call: an endless loop?) and was stopped. Its hooks and timers "
                            "were removed; fix it and save (or Reload) to run it again.", Error::Kind::Runaway);
    m_stopFile.clear();
    m_stopLine = 0;
    const std::string prev = m_current;
    m_current.clear();
    unload(source);
    m_current = prev;
    m_stopped.push_back(source);
    if (onStopped) onStopped(source);
}

bool ScriptVM::runChunk(const std::string& code, const std::string& chunkName, const std::string& source) {
    if (!m_L) return false;
    // "t": text only. Precompiled bytecode can crash the VM on purpose.
    if (luaL_loadbufferx(m_L, code.data(), code.size(), ("@" + chunkName).c_str(), "t") != LUA_OK) {
        reportError(source, lua_tostring(m_L, -1));
        lua_pop(m_L, 1);
        return false;
    }
    // The chunk's _ENV (its first upvalue) is the script's own environment.
    pushEnv(source);
    if (!lua_setupvalue(m_L, -2, 1)) lua_pop(m_L, 1);
    return resume(0, 0, source);
}

void ScriptVM::pushEnv(const std::string& source) {
    lua_rawgeti(m_L, LUA_REGISTRYINDEX, m_envRef);
    lua_pushstring(m_L, source.c_str());
    if (lua_pcall(m_L, 1, 1, 0) != LUA_OK) {
        reportError("engine", lua_tostring(m_L, -1));
        lua_pop(m_L, 1);
        lua_pushglobaltable(m_L);
    }
}

bool ScriptVM::runFile(const std::string& path) {
    isolation::ifstream in(path, std::ios::binary);
    if (!in) {
        reportError(path, "cannot open file");
        return false;
    }
    std::stringstream ss;
    ss << in.rdbuf();
    const bool ok = runChunk(ss.str(), path, path);
    if (ok) lateInit(path);
    return ok;
}

void ScriptVM::lateInit(const std::string& source) {
    if (!m_initFired || m_runOfRef < 0) return; // Init has not run yet: this script's runs with everyone's
    lua_rawgeti(m_L, LUA_REGISTRYINDEX, m_runOfRef);
    lua_pushstring(m_L, "Init");
    lua_pushstring(m_L, source.c_str());
    resume(2, 0, "");
}

bool ScriptVM::runString(const std::string& code, const std::string& source) { return runChunk(code, source, source); }

void ScriptVM::unload(const std::string& source) {
    if (!m_L || m_unloadRef < 0) return;
    lua_rawgeti(m_L, LUA_REGISTRYINDEX, m_unloadRef);
    lua_pushstring(m_L, source.c_str());
    if (lua_pcall(m_L, 1, 0, 0) != LUA_OK) {
        reportError("engine", lua_tostring(m_L, -1));
        lua_pop(m_L, 1);
    }
    if (onUnload) onUnload(source);
}

bool ScriptVM::reloadString(const std::string& code, const std::string& source) {
    unload(source);
    m_stopped.erase(std::remove(m_stopped.begin(), m_stopped.end(), source), m_stopped.end());
    const bool ok = runString(code, source);
    if (ok) lateInit(source);
    return ok;
}

bool ScriptVM::reloadFile(const std::string& path) {
    unload(path);
    m_stopped.erase(std::remove(m_stopped.begin(), m_stopped.end(), path), m_stopped.end());
    return runFile(path);
}

void ScriptVM::beginHook(const std::string& event) {
    if (event == "Init") m_initFired = true;
    lua_rawgeti(m_L, LUA_REGISTRYINDEX, m_runHookRef);
    lua_pushstring(m_L, event.c_str());
}

void ScriptVM::endHook(int nargs) { resume(nargs + 1, 0, ""); }

void ScriptVM::callHookWith(const std::string& event, const std::function<int(lua_State*)>& push) {
    if (!m_L || m_runHookRef < 0) return;
    beginHook(event);
    endHook(push(m_L));
}

namespace {
// Where a Lua function was written: its file (the chunk name without '@' or '=') and first line.
void whereDefined(lua_State* L, int index, std::string& file, int& line) {
    lua_pushvalue(L, index);
    lua_Debug ar{};
    if (lua_getinfo(L, ">S", &ar)) {
        file = ar.source ? ar.source : "";
        if (!file.empty() && (file[0] == '@' || file[0] == '=')) file.erase(0, 1);
        line = ar.linedefined;
    }
}
} // namespace

ScriptVM::Listing ScriptVM::listing() {
    Listing out;
    if (!m_L || !m_current.empty()) return out; // not from inside a script
    resetBudget(); // a few instructions of its own: never the last script's leftover budget
    lua_State* L = m_L;
    const int top = lua_gettop(L);
    lua_getfield(L, LUA_REGISTRYINDEX, "khy.listing");
    if (!lua_isfunction(L, -1) || lua_pcall(L, 0, 5, 0) != LUA_OK) {
        lua_settop(L, top);
        return out;
    }
    // Stack: hooks, timers, fired, now, firedBy
    const int hooks = top + 1, timers = top + 2, fired = top + 3, firedBy = top + 5;
    out.now = lua_tonumber(L, top + 4);
    lua_pushnil(L);
    while (lua_next(L, hooks) != 0) { // event -> { {name, fn, source}, ... }
        if (lua_type(L, -2) == LUA_TSTRING && lua_istable(L, -1)) {
            const std::string event = lua_tostring(L, -2);
            const lua_Integer n = luaL_len(L, -1);
            for (lua_Integer i = 1; i <= n; ++i) {
                lua_rawgeti(L, -1, i);
                if (lua_istable(L, -1)) {
                    HookInfo h;
                    h.event = event;
                    lua_getfield(L, -1, "name");
                    if (lua_type(L, -1) == LUA_TSTRING) h.name = lua_tostring(L, -1);
                    else if (lua_type(L, -1) == LUA_TNUMBER) h.name = khy::floatText(lua_tonumber(L, -1));
                    else h.name = std::string("(") + luaL_typename(L, -1) + ")";
                    lua_pop(L, 1);
                    lua_getfield(L, -1, "source");
                    if (lua_isstring(L, -1)) h.source = lua_tostring(L, -1);
                    lua_pop(L, 1);
                    lua_getfield(L, -1, "fn");
                    if (lua_isfunction(L, -1)) {
                        whereDefined(L, -1, h.file, h.line);
                    }
                    lua_pop(L, 1);
                    out.hooks.push_back(std::move(h));
                }
                lua_pop(L, 1);
            }
        }
        lua_pop(L, 1);
    }
    lua_pushnil(L);
    while (lua_next(L, timers) != 0) { // key -> {at, interval, reps, fn, source, name}
        if (lua_istable(L, -1)) {
            TimerInfo t;
            lua_getfield(L, -1, "name");
            if (lua_isstring(L, -1)) t.name = lua_tostring(L, -1);
            lua_pop(L, 1);
            lua_getfield(L, -1, "source");
            if (lua_isstring(L, -1)) t.source = lua_tostring(L, -1);
            lua_pop(L, 1);
            lua_getfield(L, -1, "at");
            t.at = lua_tonumber(L, -1);
            lua_pop(L, 1);
            lua_getfield(L, -1, "interval");
            t.interval = lua_tonumber(L, -1);
            lua_pop(L, 1);
            lua_getfield(L, -1, "reps");
            t.reps = int(lua_tointeger(L, -1));
            lua_pop(L, 1);
            lua_getfield(L, -1, "fn");
            if (lua_isfunction(L, -1)) whereDefined(L, -1, t.file, t.line);
            lua_pop(L, 1);
            out.timers.push_back(std::move(t));
        }
        lua_pop(L, 1);
    }
    lua_pushnil(L);
    while (lua_next(L, fired) != 0) {
        if (lua_type(L, -2) == LUA_TSTRING) out.fired[lua_tostring(L, -2)] = uint64_t(lua_tointeger(L, -1));
        lua_pop(L, 1);
    }
    lua_pushnil(L);
    while (lua_next(L, firedBy) != 0) { // event -> { who -> times }
        if (lua_type(L, -2) == LUA_TSTRING && lua_istable(L, -1)) {
            auto& by = out.firedBy[lua_tostring(L, -2)];
            lua_pushnil(L);
            while (lua_next(L, -2) != 0) {
                if (lua_type(L, -2) == LUA_TSTRING) by[lua_tostring(L, -2)] = uint64_t(lua_tointeger(L, -1));
                lua_pop(L, 1);
            }
        }
        lua_pop(L, 1);
    }
    lua_settop(L, top);
    std::sort(out.hooks.begin(), out.hooks.end(), [](const HookInfo& a, const HookInfo& b) { return std::tie(a.event, a.source, a.name) < std::tie(b.event, b.source, b.name); });
    std::sort(out.timers.begin(), out.timers.end(), [](const TimerInfo& a, const TimerInfo& b) { return std::tie(a.source, a.at) < std::tie(b.source, b.at); });
    return out;
}

size_t ScriptVM::hookCount(const std::string& event) const {
    if (!m_L) return 0;
    lua_getfield(m_L, LUA_REGISTRYINDEX, "khy.hookCount");
    lua_pushstring(m_L, event.c_str());
    size_t n = 0;
    if (lua_pcall(m_L, 1, 1, 0) == LUA_OK) n = size_t(lua_tointeger(m_L, -1));
    lua_pop(m_L, 1);
    return n;
}

void ScriptVM::pushArg(double v) { lua_pushnumber(m_L, v); }
void ScriptVM::pushInteger(int64_t v) { lua_pushinteger(m_L, static_cast<lua_Integer>(v)); }
void ScriptVM::pushArg(bool v) { lua_pushboolean(m_L, v); }
void ScriptVM::pushArg(const std::string& v) { lua_pushlstring(m_L, v.data(), v.size()); }

void ScriptVM::updateTimers(double now) {
    m_now = now;
    if (!m_L || m_timersRef < 0) return;
    lua_rawgeti(m_L, LUA_REGISTRYINDEX, m_timersRef);
    lua_pushnumber(m_L, now);
    resume(1, 0, "");
}

int ScriptVM::ref(lua_State* L, int index) {
    if (!L || lua_isnoneornil(L, index)) return 0;
    lua_pushvalue(L, index);
    return luaL_ref(L, LUA_REGISTRYINDEX);
}

void ScriptVM::unref(int r) {
    if (m_L && r > 0) luaL_unref(m_L, LUA_REGISTRYINDEX, r);
}

bool ScriptVM::callRef(int r, const std::string& source, const std::function<int(lua_State*)>& push) {
    if (!m_L || r <= 0) return false;
    lua_rawgeti(m_L, LUA_REGISTRYINDEX, r);
    if (!lua_isfunction(m_L, -1)) {
        lua_pop(m_L, 1);
        return false;
    }
    const int nargs = push ? push(m_L) : 0;
    return resume(nargs, 0, source);
}

bool ScriptVM::callRefResults(int r, const std::string& source, const std::function<int(lua_State*)>& push, int nresults,
                              const std::function<void(lua_State*)>& read) {
    if (!m_L || r <= 0) return false;
    lua_rawgeti(m_L, LUA_REGISTRYINDEX, r);
    if (!lua_isfunction(m_L, -1)) {
        lua_pop(m_L, 1);
        return false;
    }
    const int nargs = push ? push(m_L) : 0;
    if (!resume(nargs, nresults, source)) return false;
    if (read) read(m_L);
    lua_pop(m_L, nresults);
    return true;
}

namespace {

constexpr int kMaxEncodeDepth = 16;
enum : uint8_t { kTagNil, kTagFalse, kTagTrue, kTagNumber, kTagInteger, kTagString, kTagTable };

bool encodeAt(lua_State* L, int index, std::string& out, std::string& error, size_t maxBytes, int depth) {
    index = lua_absindex(L, index);
    if (out.size() > maxBytes) {
        error = "message too big (over " + std::to_string(maxBytes) + " bytes)";
        return false;
    }
    switch (lua_type(L, index)) {
    case LUA_TNIL: out.push_back(char(kTagNil)); return true;
    case LUA_TBOOLEAN: out.push_back(char(lua_toboolean(L, index) ? kTagTrue : kTagFalse)); return true;
    case LUA_TNUMBER:
        if (lua_isinteger(L, index)) {
            const int64_t v = lua_tointeger(L, index);
            out.push_back(char(kTagInteger));
            out.append(reinterpret_cast<const char*>(&v), sizeof v);
        } else {
            const double v = lua_tonumber(L, index);
            out.push_back(char(kTagNumber));
            out.append(reinterpret_cast<const char*>(&v), sizeof v);
        }
        return true;
    case LUA_TSTRING: {
        size_t len = 0;
        const char* str = lua_tolstring(L, index, &len);
        const auto n = uint32_t(len);
        out.push_back(char(kTagString));
        out.append(reinterpret_cast<const char*>(&n), sizeof n);
        out.append(str, len);
        return true;
    }
    case LUA_TTABLE: {
        if (depth >= kMaxEncodeDepth) {
            error = "tables nested too deep (or a table that contains itself)";
            return false;
        }
        const size_t countAt = out.size() + 1;
        out.push_back(char(kTagTable));
        uint32_t n = 0;
        out.append(reinterpret_cast<const char*>(&n), sizeof n);
        lua_pushnil(L);
        while (lua_next(L, index)) {
            if (!encodeAt(L, -2, out, error, maxBytes, depth + 1) || !encodeAt(L, -1, out, error, maxBytes, depth + 1)) {
                lua_pop(L, 2);
                return false;
            }
            lua_pop(L, 1);
            ++n;
        }
        std::memcpy(&out[countAt], &n, sizeof n);
        return true;
    }
    default:
        error = std::string("can't send a ") + luaL_typename(L, index) + " (only nil, booleans, numbers, strings and tables)";
        return false;
    }
}

bool decodeAt(lua_State* L, const std::string& in, size_t& pos, std::string& error, int depth) {
    auto need = [&](size_t n) {
        if (in.size() - pos < n) {
            error = "message cut short";
            return false;
        }
        return true;
    };
    if (!need(1)) return false;
    const auto tag = uint8_t(in[pos++]);
    switch (tag) {
    case kTagNil: lua_pushnil(L); return true;
    case kTagFalse: lua_pushboolean(L, 0); return true;
    case kTagTrue: lua_pushboolean(L, 1); return true;
    case kTagNumber: {
        double v = 0.0;
        if (!need(sizeof v)) return false;
        std::memcpy(&v, in.data() + pos, sizeof v);
        pos += sizeof v;
        lua_pushnumber(L, v);
        return true;
    }
    case kTagInteger: {
        int64_t v = 0;
        if (!need(sizeof v)) return false;
        std::memcpy(&v, in.data() + pos, sizeof v);
        pos += sizeof v;
        lua_pushinteger(L, lua_Integer(v));
        return true;
    }
    case kTagString: {
        uint32_t n = 0;
        if (!need(sizeof n)) return false;
        std::memcpy(&n, in.data() + pos, sizeof n);
        pos += sizeof n;
        if (!need(n)) return false;
        lua_pushlstring(L, in.data() + pos, n);
        pos += n;
        return true;
    }
    case kTagTable: {
        if (depth >= kMaxEncodeDepth) {
            error = "tables nested too deep";
            return false;
        }
        uint32_t n = 0;
        if (!need(sizeof n)) return false;
        std::memcpy(&n, in.data() + pos, sizeof n);
        pos += sizeof n;
        if (n > in.size() - pos) { // every pair takes at least 2 bytes: a count this big is a lie
            error = "message cut short";
            return false;
        }
        luaL_checkstack(L, 3, "decoding a message");
        lua_createtable(L, 0, int(std::min<uint32_t>(n, 64)));
        for (uint32_t k = 0; k < n; ++k) {
            if (!decodeAt(L, in, pos, error, depth + 1)) {
                lua_pop(L, 1);
                return false;
            }
            if (!decodeAt(L, in, pos, error, depth + 1)) {
                lua_pop(L, 2);
                return false;
            }
            if (lua_isnil(L, -2) || (lua_type(L, -2) == LUA_TNUMBER && lua_tonumber(L, -2) != lua_tonumber(L, -2))) {
                lua_pop(L, 3);
                error = "a table key is nil or NaN";
                return false;
            }
            lua_rawset(L, -3);
        }
        return true;
    }
    default:
        error = "not a message (unknown value tag " + std::to_string(tag) + ")";
        return false;
    }
}

} // namespace

bool ScriptVM::encodeValue(lua_State* L, int index, std::string& out, std::string& error, size_t maxBytes) {
    out.clear();
    luaL_checkstack(L, 2 * kMaxEncodeDepth + 4, "encoding a message");
    if (!encodeAt(L, index, out, error, maxBytes, 0)) return false;
    if (out.size() > maxBytes) {
        error = "message too big (" + std::to_string(out.size()) + " bytes, at most " + std::to_string(maxBytes) + ")";
        return false;
    }
    return true;
}

std::string ScriptVM::encodeString(const std::string& text) {
    std::string out(1, char(kTagString));
    const auto n = uint32_t(text.size());
    out.append(reinterpret_cast<const char*>(&n), sizeof n);
    out += text;
    return out;
}

bool ScriptVM::decodeValue(lua_State* L, const std::string& bytes, std::string& error) {
    size_t pos = 0;
    if (!decodeAt(L, bytes, pos, error, 0)) return false;
    if (pos != bytes.size()) {
        lua_pop(L, 1);
        error = "extra bytes after the message";
        return false;
    }
    return true;
}

void ScriptVM::registerFunction(const ApiFunction& api, Fn fn) {
    registerFunction(api.table, api.name, std::move(fn));
    std::erase_if(m_apiFunctions, [&](const ApiFunction& f) { return f.table == api.table && f.name == api.name; });
    m_apiFunctions.push_back(api);
}

void ScriptVM::timeEngineCalls(bool on) {
    g_timeCalls = on;
    if (!on) g_childSeconds.clear();
}

std::vector<ScriptVM::CallTime> ScriptVM::engineCallTimes() const {
    std::map<std::string, CallTime> byName; // a function registered again keeps one row
    for (const Function& f : m_functions) {
        if (f.calls == 0) continue;
        CallTime& t = byName[f.name];
        t.name = f.name;
        t.seconds += f.seconds;
        t.calls += f.calls;
    }
    std::vector<CallTime> out;
    out.reserve(byName.size());
    for (auto& [name, t] : byName) out.push_back(std::move(t));
    std::sort(out.begin(), out.end(), [](const CallTime& a, const CallTime& b) { return a.seconds > b.seconds; });
    return out;
}

void ScriptVM::describeEvent(const ApiEvent& event) {
    std::erase_if(m_apiEvents, [&](const ApiEvent& e) { return e.name == event.name; });
    m_apiEvents.push_back(event);
}

ScriptVM::TableRedirect::TableRedirect(ScriptVM& vm, std::string from, std::string to) : m_vm(vm), m_from(std::move(from)) {
    if (to != m_from) m_vm.m_redirect[m_from] = std::move(to);
}

ScriptVM::TableRedirect::~TableRedirect() { m_vm.m_redirect.erase(m_from); }

void ScriptVM::registerFunction(const std::string& tableAsked, const std::string& name, Fn fn) {
    if (!m_L) return;
    const auto to = m_redirect.find(tableAsked);
    const std::string& table = to == m_redirect.end() ? tableAsked : to->second;
    const std::string full = table + "." + name;
    // Released before (a hot module reloading): the same slot takes the new code, so closures Lua kept call it.
    Function* reused = nullptr;
    for (Function& f : m_functions)
        if (!f.fn && f.name == full) reused = &f;
    if (reused) reused->fn = std::move(fn);
    else m_functions.push_back({std::move(fn), full});
    lua_getglobal(m_L, table.c_str());
    if (!lua_istable(m_L, -1)) {
        lua_pop(m_L, 1);
        lua_newtable(m_L);
        lua_pushvalue(m_L, -1);
        lua_setglobal(m_L, table.c_str());
    }
    Function& f = reused ? *reused : m_functions.back();
    lua_pushlightuserdata(m_L, &f.fn);
    lua_pushlightuserdata(m_L, &f.seconds);
    lua_pushlightuserdata(m_L, &f.calls);
    lua_pushcclosure(m_L, trampoline, 3);
    lua_setfield(m_L, -2, name.c_str());
    lua_pop(m_L, 1);
}

size_t ScriptVM::releaseFunctions(const std::string& table) {
    const std::string prefix = table + ".";
    size_t n = 0;
    for (Function& f : m_functions)
        if (f.fn && f.name.compare(0, prefix.size(), prefix) == 0) {
            f.fn = nullptr; // destroyed now, while the code that made it is still loaded
            ++n;
        }
    return n;
}

namespace {
std::atomic<uint64_t> g_vectorsMade{ 0 };
std::atomic<bool> g_countVectorSources{ false };
std::mutex g_vectorSourcesLock;
std::unordered_map<std::string, uint64_t> g_vectorSources; // "file:line" -> vectors (KHY_LUA_VECTOR_STATS=where only)
} // namespace

uint64_t ScriptVM::vectorsMade() { return g_vectorsMade.load(std::memory_order_relaxed); }

void ScriptVM::countVectorSources(bool on) { g_countVectorSources.store(on, std::memory_order_relaxed); }

std::vector<std::pair<std::string, uint64_t>> ScriptVM::vectorSources(size_t top) {
    std::vector<std::pair<std::string, uint64_t>> out;
    {
        const std::lock_guard<std::mutex> hold(g_vectorSourcesLock);
        out.assign(g_vectorSources.begin(), g_vectorSources.end());
    }
    std::sort(out.begin(), out.end(), [](const auto& a, const auto& b) { return a.second != b.second ? a.second > b.second : a.first < b.first; });
    if (out.size() > top) out.resize(top);
    return out;
}

void ScriptVM::pushVec3(lua_State* L, const glm::vec3& v) {
    g_vectorsMade.fetch_add(1, std::memory_order_relaxed);
    if (g_countVectorSources.load(std::memory_order_relaxed)) {
        // Level 0 is the engine function that pushes the vector, level 1 the Lua line that called it.
        lua_Debug ar{};
        std::string where = "(engine)";
        if (lua_getstack(L, 1, &ar) && lua_getinfo(L, "Sl", &ar)) where = std::string(ar.short_src) + ":" + std::to_string(ar.currentline);
        const std::lock_guard<std::mutex> hold(g_vectorSourcesLock);
        ++g_vectorSources[where];
    }
    lua_createtable(L, 0, 3);
    lua_pushnumber(L, static_cast<lua_Number>(v.x));
    lua_setfield(L, -2, "x");
    lua_pushnumber(L, static_cast<lua_Number>(v.y));
    lua_setfield(L, -2, "y");
    lua_pushnumber(L, static_cast<lua_Number>(v.z));
    lua_setfield(L, -2, "z");
    lua_getfield(L, LUA_REGISTRYINDEX, "khy.Vec");
    lua_setmetatable(L, -2);
}

glm::vec3 ScriptVM::toVec3(lua_State* L, int index, const glm::vec3& fallback) {
    index = lua_absindex(L, index);
    if (!lua_istable(L, index)) return fallback;
    glm::vec3 v = fallback;
    const char* named[3] = {"x", "y", "z"};
    for (int i = 0; i < 3; ++i) {
        lua_getfield(L, index, named[i]);
        if (lua_isnumber(L, -1)) v[i] = float(lua_tonumber(L, -1));
        else {
            lua_pop(L, 1);
            lua_rawgeti(L, index, i + 1);
            if (lua_isnumber(L, -1)) v[i] = float(lua_tonumber(L, -1));
        }
        lua_pop(L, 1);
    }
    return v;
}

float ScriptVM::fieldNumber(lua_State* L, int table, const char* key, float fallback) {
    if (!lua_istable(L, table)) return fallback;
    lua_getfield(L, table, key);
    const float v = lua_isnumber(L, -1) ? float(lua_tonumber(L, -1)) : fallback;
    lua_pop(L, 1);
    return v;
}

bool ScriptVM::fieldBool(lua_State* L, int table, const char* key, bool fallback) {
    if (!lua_istable(L, table)) return fallback;
    lua_getfield(L, table, key);
    const bool v = lua_isnil(L, -1) ? fallback : bool(lua_toboolean(L, -1));
    lua_pop(L, 1);
    return v;
}

glm::vec3 ScriptVM::fieldVec3(lua_State* L, int table, const char* key, const glm::vec3& fallback) {
    if (!lua_istable(L, table)) return fallback;
    table = lua_absindex(L, table);
    lua_getfield(L, table, key);
    const glm::vec3 v = lua_isnumber(L, -1) ? glm::vec3(float(lua_tonumber(L, -1))) : toVec3(L, -1, fallback);
    lua_pop(L, 1);
    return v;
}

namespace {
nlohmann::json luaToJson(lua_State* L, int index, std::set<const void*>& path) {
    index = lua_absindex(L, index);
    switch (lua_type(L, index)) {
    case LUA_TBOOLEAN: return lua_toboolean(L, index) != 0;
    case LUA_TNUMBER:
        if (lua_isinteger(L, index)) return static_cast<int64_t>(lua_tointeger(L, index));
        return lua_tonumber(L, index);
    case LUA_TSTRING: return std::string(lua_tostring(L, index));
    case LUA_TTABLE: break;
    default: return nullptr;
    }
    const void* self = lua_topointer(L, index);
    if (!path.insert(self).second) return nullptr; // inside itself
    const lua_Integer n = static_cast<lua_Integer>(lua_rawlen(L, index));
    lua_Integer keys = 0;
    lua_pushnil(L);
    while (lua_next(L, index)) {
        ++keys;
        lua_pop(L, 1);
    }
    // A Vec or {x, y, z}: exactly those three numbers.
    nlohmann::json out;
    if (keys == 3 && n == 0) {
        lua_getfield(L, index, "x");
        lua_getfield(L, index, "y");
        lua_getfield(L, index, "z");
        if (lua_isnumber(L, -3) && lua_isnumber(L, -2) && lua_isnumber(L, -1))
            out = nlohmann::json::array({ lua_tonumber(L, -3), lua_tonumber(L, -2), lua_tonumber(L, -1) });
        lua_pop(L, 3);
        if (!out.is_null()) {
            path.erase(self);
            return out;
        }
    }
    if (n > 0 && keys == n) {
        out = nlohmann::json::array();
        for (lua_Integer i = 1; i <= n; ++i) {
            lua_rawgeti(L, index, i);
            out.push_back(luaToJson(L, -1, path));
            lua_pop(L, 1);
        }
    } else {
        out = nlohmann::json::object();
        lua_pushnil(L);
        while (lua_next(L, index)) {
            lua_pushvalue(L, -2); // a copy of the key: lua_tostring would change a number key in place
            const char* key = lua_tostring(L, -1);
            if (key) out[key] = luaToJson(L, -2, path);
            lua_pop(L, 2);
        }
    }
    path.erase(self);
    return out;
}
} // namespace

nlohmann::json ScriptVM::toJson(lua_State* L, int index) {
    std::set<const void*> path;
    return luaToJson(L, index, path);
}

namespace {
void pushJsonAt(lua_State* L, const nlohmann::json& j, int depth, bool vecs) {
    luaL_checkstack(L, 3, "ScriptVM::pushJson"); // a table and its value at every level
    if (depth > 64) {
        lua_pushnil(L);
        return;
    }
    switch (j.type()) {
    case nlohmann::json::value_t::boolean: lua_pushboolean(L, j.get<bool>() ? 1 : 0); break;
    case nlohmann::json::value_t::number_integer:
    case nlohmann::json::value_t::number_unsigned: lua_pushinteger(L, j.get<lua_Integer>()); break;
    case nlohmann::json::value_t::number_float: lua_pushnumber(L, j.get<double>()); break;
    case nlohmann::json::value_t::string: {
        const std::string& s = j.get_ref<const std::string&>();
        lua_pushlstring(L, s.data(), s.size());
        break;
    }
    case nlohmann::json::value_t::array: {
        lua_createtable(L, static_cast<int>(j.size()), 0);
        lua_Integer i = 1;
        for (const nlohmann::json& v : j) {
            pushJsonAt(L, v, depth + 1, vecs);
            lua_rawseti(L, -2, i++);
        }
        break;
    }
    case nlohmann::json::value_t::object: {
        if (vecs && ScriptVM::jsonIsVec(j)) {
            ScriptVM::pushVec3(L, glm::vec3(j["x"].get<float>(), j["y"].get<float>(), j["z"].get<float>()));
            break;
        }
        lua_createtable(L, 0, static_cast<int>(j.size()));
        for (auto it = j.begin(); it != j.end(); ++it) {
            if (it.key().rfind("//", 0) == 0) continue; // "// what": a note for people
            pushJsonAt(L, it.value(), depth + 1, vecs);
            lua_setfield(L, -2, it.key().c_str());
        }
        break;
    }
    default: lua_pushnil(L); break;
    }
}
} // namespace

void ScriptVM::pushJson(lua_State* L, const nlohmann::json& j, bool vecs) {
    pushJsonAt(L, j, 0, vecs);
}

bool ScriptVM::jsonIsVec(const nlohmann::json& j) {
    if (!j.is_object() || j.size() != 3) return false;
    for (const char* k : { "x", "y", "z" }) {
        const auto it = j.find(k);
        if (it == j.end() || !it->is_number()) return false;
    }
    return true;
}

std::string ScriptVM::fieldString(lua_State* L, int table, const char* key, const std::string& fallback) {
    if (!lua_istable(L, table)) return fallback;
    lua_getfield(L, table, key);
    std::string v = lua_isstring(L, -1) ? std::string(lua_tostring(L, -1)) : fallback;
    lua_pop(L, 1);
    return v;
}

} // namespace khy
