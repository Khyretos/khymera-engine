#pragma once

#include "khy/Diagnostic.h"
#include "khy/LuaApi.h"

#include <glm/glm.hpp>
#include <nlohmann/json_fwd.hpp>

#include <chrono>
#include <cstdint>
#include <deque>
#include <functional>
#include <map>
#include <optional>
#include <string>
#include <utility>
#include <vector>

struct lua_State;

namespace khy {

// One sandboxed Lua 5.5 state for gameplay scripts, Garry's Mod style
// (docs/SCRIPTING.md): scripts register callbacks with hook.Add, schedule with
// timer.Simple / timer.Create, and call whatever the engine binds
// (physics.*, audio.*, input.*, ...). Pure logic, no GPU: tested in
// tests/test_script_vm.cpp. ScriptModule puts one in a game.
//
// Robust first, because creators will write broken scripts:
// - A failing hook is reported (file:line + traceback) and skipped; the
//   other hooks, the other scripts and the game keep running.
// - Runaway scripts (an infinite loop) are stopped after a per-call
//   instruction budget, for good: every call into Lua runs on its own
//   coroutine, and the budget check yields it away, past any pcall the
//   script wraps around its loop. The script is then unloaded (its hooks
//   and timers removed) until it's fixed and reloaded.
// - Each script has its own globals (a per-script _ENV); engine and
//   library tables are read-only views. Scripts share on purpose through
//   the `shared` table and hook.Run. (isolateScripts = false: GMod-style
//   shared globals.)
// - Memory is capped (default 64 MB); an allocation over the cap is a
//   normal Lua "not enough memory" error, not a crash.
// - The sandbox has no file, OS, process, debug or module-loading access:
//   base (minus dofile/loadfile/load), string (minus dump), table, math,
//   utf8, coroutine. Everything else comes from engine bindings.
// - Every hook and timer remembers the script that made it, so
//   reloadFile() replaces one script's behaviour without restarting.
//
// Lua is compiled as C++ here, so a Lua error unwinds C++ frames
// properly (no longjmp over destructors) inside bound functions.
class ScriptVM {
public:
    // What one VM may use: memory, instructions per call, script isolation, seed and collector.
    struct Limits {
        size_t memoryBytes = size_t{64} * 1024u * 1024u;
        uint64_t instructionsPerCall = 20'000'000; // ~0.05-0.3 s of Lua on one core
        bool isolateScripts = true;                // per-script globals (see above)
        // Seeds math.random (docs/DETERMINISM.md). Unset: derived from the
        // session seed (khy/Random.h), so KHY_SEED repeats a run's Lua too.
        std::optional<uint64_t> randomSeed;
        // Lua's garbage collector: false = incremental (Lua's default), true =
        // generational, made for many short-lived small tables (a script that
        // makes a vector or a table every frame). The developer switch
        // KHY_LUA_GC=generational or =incremental overrides this
        // (docs/SCRIPTING.md "The garbage collector").
        bool generationalGc = false;
    };
    // A script problem: where it came from, what it said and its kind.
    struct Error {
        std::string source;   // script path, "console", or "engine"
        std::string message;  // with file:line and a traceback when there is one
        // Where it happened (from the message's "file:line:", or where the
        // budget stopped a runaway script); line 0 when nobody knows.
        std::string file;
        int line = 0;
        // What went wrong: an error, a script that ran too long, no memory left or a bad yield.
        enum class Kind : uint8_t { Error, Runaway, OutOfMemory, BadYield } kind = Kind::Error;
    };
    // An error as the editor's Problems panel and code view show it
    // (khy/Diagnostic.h): source "lua-runtime", codes R001 runaway (stopped
    // by the instruction budget), R002 out of memory, R003 error, R004
    // coroutine.yield where there's no coroutine.
    static Diagnostic toDiagnostic(const Error& e);
    // Every error so far (errors()) as a Diagnostic.
    std::vector<Diagnostic> diagnostics() const;

    ScriptVM();
    // A Lua state under these limits (instructions per call, memory); the default constructor uses Limits{}.
    explicit ScriptVM(const Limits& limits);
    ~ScriptVM();
    ScriptVM(const ScriptVM&) = delete;
    ScriptVM& operator=(const ScriptVM&) = delete;

    // The Lua state (engine internal).
    lua_State* state() { return m_L; }
    // The collector in use: "incremental" or "generational".
    std::string collector() const;

    // Runs a file / a string as its own script `source`. False on a syntax
    // or runtime error (also recorded in errors()).
    bool runFile(const std::string& path);
    // Runs `code` as script `source` ("console" when not given).
    bool runString(const std::string& code, const std::string& source = "console");
    // Removes everything `path` registered (hooks, timers, and anything an
    // onUnload listener cleans up), then runs it again.
    bool reloadFile(const std::string& path);
    // The same for code that isn't a file (a node graph's generated Lua):
    // unloads `source` and runs `code` as it, even after a hard stop.
    bool reloadString(const std::string& code, const std::string& source);
    // Removes everything script `source` registered (hooks, timers, what onUnload frees) without running it again.
    void unload(const std::string& source);

    // hook.Run(event, ...) from C++. Numbers, strings and bools as args.
    template <typename... Args>
    void callHook(const std::string& event, const Args&... args) {
        beginHook(event);
        (pushArg(args), ...);
        endHook(int(sizeof...(Args)));
    }
    // For args that need building (tables): push them in `push`, return the count.
    void callHookWith(const std::string& event, const std::function<int(lua_State*)>& push);
    // How many hooks are added for that event now.
    size_t hookCount(const std::string& event) const;

    // Every hook and timer now, each with the script that made it and where
    // its function is written, and how many times each event has run since
    // the start (hook.Run, from C++ or a script): the editor's Scripts and
    // Events views (docs/EDITOR.md). Not from inside a script.
    struct HookInfo {
        std::string event, name, source; // hook.Add(event, name, fn) in script `source`
        std::string file;                // where fn is written, and its first line
        int line = 0;
    };
    // A timer: its name, script, line and when it fires next.
    struct TimerInfo {
        std::string name; // "" for timer.Simple
        std::string source, file;
        int line = 0;
        double at = 0.0, interval = 0.0; // the next time it fires (on now()), and how often
        int reps = 1;                    // left; 0 = for ever
    };
    // What the scripts have set up: hooks, timers and how often each fired.
    struct Listing {
        std::vector<HookInfo> hooks;   // by event, then script
        std::vector<TimerInfo> timers; // by script, then when
        std::map<std::string, uint64_t> fired;
        // event -> who ran it -> times: the script's path, or "" when the engine's C++ ran it (the editor's events graph).
        std::map<std::string, std::map<std::string, uint64_t>> firedBy;
        double now = 0.0;
    };
    // Lists the hooks and timers.
    Listing listing();

    // Fires due timers. `now` in seconds, monotonic.
    void updateTimers(double now);
    // The time updateTimers was last given, seconds.
    double now() const { return m_now; }

    // Binds `table.name` (table created on first use) to a C++ function.
    // The function gets the lua_State and returns how many values it pushed.
    using Fn = std::function<int(lua_State*)>;
    // Adds a function to a Lua table for scripts to call. A name released with releaseFunctions gets its new code in
    // the same slot, so a script that kept the function (`local aim = carry.aim`) calls the new one.
    void registerFunction(const std::string& table, const std::string& name, Fn fn);
    // Takes back every function registered into `table` ("carry"): until one is registered again it answers a Lua error
    // that names it. For a module whose code may go away, a hot module's reload (docs/HOT_RELOAD.md): call it in the
    // module's shutdown(), while its code is still loaded, because the function objects it made are destroyed here.
    // Returns how many were taken back.
    size_t releaseFunctions(const std::string& table);
    // While one lives, functions registered into the table `from` go to the table `to` instead (G517: players 2-4 on
    // one screen get the whole player.* API in their own tables from the code that makes player 1's).
    class TableRedirect {
    public:
        // Starts sending `from`'s registrations to `to` (the same name: nothing changes).
        TableRedirect(ScriptVM& vm, std::string from, std::string to);
        // Ends it.
        ~TableRedirect();
        TableRedirect(const TableRedirect&) = delete;
        TableRedirect& operator=(const TableRedirect&) = delete;

    private:
        ScriptVM& m_vm;
        std::string m_from;
    };
    // The same, documented (khy/LuaApi.h): what it takes and gives back,
    // for the node graph's library and other tools.
    void registerFunction(const ApiFunction& api, Fn fn);
    // Documents an event scripts can hook (the engine runs it with hook.Run).
    void describeEvent(const ApiEvent& event);
    // Every function registered with its documentation.
    const std::vector<ApiFunction>& apiFunctions() const { return m_apiFunctions; }
    // Every event describeEvent documented.
    const std::vector<ApiEvent>& apiEvents() const { return m_apiEvents; }
    // Called with the source whenever a script is unloaded (before a
    // reload, or unload()): engine bindings free what that script spawned.
    std::function<void(const std::string& source)> onUnload;
    // Which script is running right now ("" outside any script).
    const std::string& currentSource() const { return m_current; }
    // The same, copied: for a binding that calls back into Lua, which changes
    // the current source, and needs the caller's name after.
    std::string currentSourceCopy() const { return m_current; }
    // Pushes `source`'s global environment (its _ENV table) onto the stack;
    // the real global table when scripts aren't isolated.
    void pushEnv(const std::string& source);
    // Called when a runaway script was stopped and unloaded.
    std::function<void(const std::string& source)> onStopped;
    // Scripts stopped that way and not reloaded since.
    const std::vector<std::string>& stoppedScripts() const { return m_stopped; }
    // Wall time spent running each script's code, in seconds, since start
    // (the Scripts panel shows the per-frame difference).
    double cpuSeconds(const std::string& source) const;
    // cpuSeconds for every script, by source.
    const std::map<std::string, double>& cpuTimes() const { return m_cpuSeconds; }
    // G376: while on, every engine call made from Lua ("terrain.scatter") adds its own
    // wall time (engine calls made inside it taken out) to that call's total.
    void timeEngineCalls(bool on);
    // One engine call's total time and how often it was called.
    struct CallTime {
        std::string name; // "table.name"
        double seconds = 0.0;
        uint64_t calls = 0;
    };
    // The timed engine calls, slowest first.
    std::vector<CallTime> engineCallTimes() const;

    // Callbacks kept by bindings (ui.onClick, ...): ref() keeps the value at
    // `index` alive and returns a handle (0 for nil), unref() lets it go.
    // (Use the lua_State the binding was given: script code runs on
    // coroutines, not on state().) callRef() calls such a function as script `source` (its budget, its
    // errors, its CPU time), with the arguments `push` pushes.
    int ref(lua_State* L, int index);
    // Lets go of a handle ref() gave (0 is ignored).
    void unref(int ref);
    bool callRef(int ref, const std::string& source, const std::function<int(lua_State*)>& push = {});
    // The same, keeping what the function returns: `read` gets the state
    // with its first `nresults` values on top (missing ones are nil) and
    // must leave the stack as it found it. False when it errored (reported
    // like any other) or `ref` isn't a function; `read` isn't called then.
    bool callRefResults(int ref, const std::string& source, const std::function<int(lua_State*)>& push, int nresults,
                        const std::function<void(lua_State*)>& read);

    // A Lua value as bytes and back (net messages): nil, booleans, numbers,
    // strings and tables of those, nested up to 16 deep, at most `maxBytes`.
    // False with a reason for anything else (functions, cycles, too big),
    // or for bytes that aren't a valid encoding (they came off the network).
    [[nodiscard]] static bool encodeValue(lua_State* L, int index, std::string& out, std::string& error, size_t maxBytes = 1024);
    // Pushes the value encodeValue wrote; false with a reason (nothing pushed) for bad bytes.
    [[nodiscard]] static bool decodeValue(lua_State* L, const std::string& bytes, std::string& error);
    // A string as encodeValue writes it, without a Lua state.
    static std::string encodeString(const std::string& text);

    // print() and log output.
    std::function<void(const std::string& source, const std::string& text)> printSink;

    // The script problems so far.
    const std::vector<Error>& errors() const { return m_errors; }
    // Forgets the problems.
    void clearErrors() { m_errors.clear(); }
    // How much memory the scripts use, in bytes.
    size_t memoryUsed() const { return m_memUsed; }
    // The limits scripts run under.
    const Limits& limits() const { return m_limits; }
    // The seed math.random started from. math.randomseed() without
    // arguments reseeds from it too (the next of a fixed series), never
    // from the clock, so scripts stay reproducible.
    uint64_t randomSeed() const { return m_randomSeed; }
    // The next seed of that fixed series (math.randomseed() with no arguments).
    uint64_t nextReseed();

    // Vec(x, y, z) tables with + - * and :length() etc. (defined by the
    // bootstrap); these read/write them from C++. toVec3 also accepts {x,y,z}.
    static void pushVec3(lua_State* L, const glm::vec3& v);
    // Row 114 (Lua vectors without tables, parked 7 Dec until a game hands Lua about 1000 a frame): every Vec table pushVec3
    // made since the start, all VMs together. KHY_LUA_VECTOR_STATS=1 logs it per frame (ScriptModule); =where also counts
    // the Lua line that asked (countVectorSources), which costs a lua_getinfo per vector, so only for that measuring run.
    static uint64_t vectorsMade();
    // Turns the per-line count on or off (off by default: a lua_getinfo per vector while on).
    static void countVectorSources(bool on);
    // The `top` Lua lines that were handed the most vectors since countVectorSources(true), most first ("file:line", count).
    static std::vector<std::pair<std::string, uint64_t>> vectorSources(size_t top);
    // The Vec (or {x, y, z}) at `index`: `fallback` when it isn't a table, and fallback's part for any missing x, y or z.
    static glm::vec3 toVec3(lua_State* L, int index, const glm::vec3& fallback = glm::vec3(0.0f));
    // Field helpers for option tables: spawn{pos=..., size=...}.
    static float fieldNumber(lua_State* L, int table, const char* key, float fallback);
    // table[key] as a boolean, or `fallback` when it is nil.
    static bool fieldBool(lua_State* L, int table, const char* key, bool fallback);
    // table[key] as a Vec (a number n gives Vec(n, n, n)), else as toVec3 reads it with `fallback`.
    static glm::vec3 fieldVec3(lua_State* L, int table, const char* key, const glm::vec3& fallback);
    // table[key] as a string (a number as text), or `fallback` when it is neither.
    static std::string fieldString(lua_State* L, int table, const char* key, const std::string& fallback);
    // A Lua value as JSON, for data written as a Lua table (fx.define's
    // effects): a table with keys 1..n is an array, {x, y, z} or a Vec is
    // [x, y, z], any other table an object (keys as strings); a table
    // inside itself becomes null. Functions and userdata become null.
    static nlohmann::json toJson(lua_State* L, int index);
    // JSON as a Lua value on the stack, the other way round: an object is a table by key, an array a table from 1, a
    // string, number or true/false itself, null nil. An object's keys starting with "//" are notes for people and are
    // left out; deeper than 64 levels is nil. A game's data readers (cb.data, data.load) use it. With `vecs`, an object of
    // exactly numeric "x", "y" and "z" becomes a Vec (pushVec3), as data.load gives them.
    static void pushJson(lua_State* L, const nlohmann::json& j, bool vecs = false);
    // An object of exactly three numbers "x", "y" and "z": what pushJson(..., true) makes a Vec.
    static bool jsonIsVec(const nlohmann::json& j);

    // Used by the internals; public for the C trampolines.
    void reportError(const std::string& source, const std::string& message, Error::Kind kind = Error::Kind::Error);
    // Starts a new instruction budget for the next call and clears a pending stop.
    void resetBudget();
    // Spends n instructions of the budget; false once it is used up.
    bool chargeBudget(uint64_t n) { m_budgetUsed += n; return m_budgetUsed <= m_limits.instructionsPerCall; }
    // True while a runaway script is being stopped.
    bool stopping() const { return m_stopping; }
    // Marks the running script to be stopped.
    void beginStop() { m_stopping = true; }
    // Where the runaway script was when it was stopped, for the error.
    void stoppedAt(std::string file, int line) { m_stopFile = std::move(file); m_stopLine = line; }
    // Makes `source` the running script, adding the time so far to the last one's cpuSeconds.
    void switchSource(const std::string& source);
    // The memory counter the allocator updates.
    size_t& memUsedRef() { return m_memUsed; }

private:
    // Loads `code` as text only (no bytecode), gives it the script's own
    // environment and runs it; false (error reported) when it fails.
    bool runChunk(const std::string& code, const std::string& chunkName, const std::string& source);
    // Runs the function under its `nargs` arguments on a pooled coroutine with
    // a fresh budget, leaving `nresults` results; a budget stop, a stray yield
    // or an error is reported against the script that was running.
    bool resume(int nargs, int nresults, const std::string& source);
    // Reports "ran too long" at the file:line where the budget ran out.
    void stopScript(const std::string& source);
    // Pushes hook.Run and the event name; the hook's arguments follow.
    void beginHook(const std::string& event);
    // Runs the hook pushed by beginHook with its `nargs` arguments.
    void endHook(int nargs);
    // Pushes one hook argument (a Lua number).
    void pushArg(double v);
    void pushArg(float v) { pushArg(double(v)); } // as a double
    // Whole numbers go in as Lua integers: an id passed to a hook ("Break")
    // must satisfy the bindings' integer checks (breakable.pieces(id)).
    void pushArg(int v) { pushInteger(v); }
    void pushArg(uint32_t v) { pushInteger(static_cast<int64_t>(v)); } // as an integer
    void pushArg(uint64_t v) { pushInteger(static_cast<int64_t>(v)); } // as an integer (wraps past 2^63)
    // Pushes a whole number as a Lua integer.
    void pushInteger(int64_t v);
    void pushArg(bool v); // as a Lua boolean
    void pushArg(const std::string& v); // as a Lua string (bytes kept, zeros too)
    void pushArg(const char* v) { pushArg(std::string(v)); } // as a Lua string

    Limits m_limits;
    uint64_t m_randomSeed = 0;
    uint64_t m_reseeds = 0;
    lua_State* m_L = nullptr;
    size_t m_memUsed = 0;
    uint64_t m_budgetUsed = 0;
    double m_now = 0.0;
    bool m_stopping = false;
    std::string m_stopFile; // where the budget stopped the running script
    int m_stopLine = 0;
    std::string m_current;
    // determinism: ok (CPU time per script, for the profiler panel)
    std::chrono::steady_clock::time_point m_switchedAt = std::chrono::steady_clock::now();
    std::map<std::string, double> m_cpuSeconds;
    std::map<std::string, uint32_t> m_profileIds; // the Profiler zone of each script ("lua script: <file>"), made when a capture first sees it
    std::vector<std::string> m_stopped;
    std::vector<Error> m_errors;
    // An engine function Lua can call: what it runs, its name and its timing.
    struct Function {
        Fn fn;
        std::string name; // "table.name"
        double seconds = 0.0; // timed while timeEngineCalls is on
        uint64_t calls = 0;
    };
    std::deque<Function> m_functions; // stable addresses: Lua holds pointers to these
    std::map<std::string, std::string> m_redirect; // TableRedirect: table -> the table it goes to
    std::vector<ApiFunction> m_apiFunctions;
    std::vector<ApiEvent> m_apiEvents;
    int m_runHookRef = -1, m_timersRef = -1, m_unloadRef = -1, m_envRef = -1, m_runOfRef = -1;
    bool m_initFired = false; // Init has run: a script loaded or reloaded from now on gets its own Init at once
    // Runs `source`'s own Init hooks when it loads after Init already fired.
    void lateInit(const std::string& source);
    // Finished coroutines kept for the next call (registry refs): making one
    // per call was most of a hook call's cost (docs/OPTIMIZATION.md #55).
    std::vector<int> m_idleThreads;
};

} // namespace khy
