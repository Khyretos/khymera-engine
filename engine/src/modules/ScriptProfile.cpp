// profile.*: zones and captures for the profiler (khy/Profiler.h, docs/PROFILING.md).
#include "khy/LuaAux.h"
#include "khy/Profiler.h"
#include "khy/modules/ScriptModule.h"

#include <lua.h>

#include <algorithm>
#include <memory>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace khy {

void ScriptModule::bindProfile(ScriptVM& vm) {

    // profile.capture([seconds [, path]]): records zones, frame times, GPU
    // time and memory for `seconds` (5 by default), then writes a trace
    // Perfetto opens. Returns the file's path, or nil and why not.
    vm.registerFunction("profile", "capture", [](lua_State* L) {
        const double seconds = luaL_optnumber(L, 1, 5.0);
        if (seconds <= 0.0 || seconds > 600.0) return luaL_error(L, "profile.capture: seconds %f is outside 0..600", seconds);
        Profiler::CaptureOptions options;
        options.seconds = seconds;
        options.path = lua_isstring(L, 2) ? lua_tostring(L, 2) : Profiler::newCapturePath();
        std::string error;
        if (!Profiler::get().startCapture(options, &error)) {
            lua_pushnil(L);
            lua_pushstring(L, error.c_str());
            return 2;
        }
        lua_pushstring(L, options.path.c_str());
        return 1;
    });

    // profile.stop(): ends a capture now and saves it. Returns the path, or
    // nil and why not.
    vm.registerFunction("profile", "stop", [](lua_State* L) {
        std::string error;
        if (!Profiler::get().stopCapture(&error)) {
            lua_pushnil(L);
            lua_pushstring(L, error.c_str());
            return 2;
        }
        const std::string path = Profiler::get().lastCapturePath();
        if (path.empty()) lua_pushnil(L);
        else lua_pushstring(L, path.c_str());
        return 1;
    });

    // profile.active(): is a capture running.
    vm.registerFunction("profile", "active", [](lua_State* L) {
        lua_pushboolean(L, Profiler::get().capturing());
        return 1;
    });

    // profile.push(name) ... profile.pop(): a zone round some of your script,
    // shown in a capture next to the engine's own, and always timed like a
    // module call: profile.modules() and the Performance panel list it as
    // "lua: name" (task 162e: a long Scripts.update frame says which part of
    // the script it was). Two clock reads per zone.
    auto stack = std::make_shared<std::vector<std::pair<uint32_t, double>>>();
    vm.registerFunction("profile", "push", [stack](lua_State* L) {
        const char* name = luaL_checkstring(L, 1);
        if (stack->size() >= 64) return luaL_error(L, "profile.push: more than 64 zones open (a missing profile.pop?)");
        Profiler& p = Profiler::get();
        stack->emplace_back(p.intern(std::string("lua: ") + name), p.nowUs());
        return 0;
    });
    vm.registerFunction("profile", "pop", [stack](lua_State* L) {
        if (stack->empty()) return luaL_error(L, "profile.pop: no profile.push is open");
        const auto [id, start] = stack->back();
        stack->pop_back();
        Profiler& p = Profiler::get();
        p.addModuleTime(id, (p.nowUs() - start) / 1000.0); // also the capture's zone, when one runs
        return 0;
    });

    // profile.modules([limit [, "last"]]): the slowest modules' CPU time over the last
    // 120 frames, slowest first: { {name="Physics.update", avg=1.2, max=3.4, last=1.1}, ... } (ms).
    // "last" orders them by the latest frame instead (what made that frame long).
    vm.registerFunction("profile", "modules", [](lua_State* L) {
        const int limit = std::max(1, std::min(static_cast<int>(luaL_optinteger(L, 1, 8)), 64));
        const char* order = luaL_optstring(L, 2, "avg");
        const bool byLast = std::string_view(order) == "last";
        if (!byLast && std::string_view(order) != "avg") return luaL_error(L, "profile.modules: the order is \"avg\" or \"last\", not \"%s\"", order);
        auto stats = Profiler::get().moduleStats(byLast ? 100000 : static_cast<size_t>(limit));
        if (byLast) {
            std::sort(stats.begin(), stats.end(), [](const Profiler::ModuleStat& a, const Profiler::ModuleStat& b) { return a.lastMs > b.lastMs; });
            if (stats.size() > static_cast<size_t>(limit)) stats.resize(static_cast<size_t>(limit));
        }
        lua_createtable(L, static_cast<int>(stats.size()), 0);
        int i = 1;
        for (const Profiler::ModuleStat& s : stats) {
            lua_createtable(L, 0, 4);
            lua_pushstring(L, s.name.c_str());
            lua_setfield(L, -2, "name");
            lua_pushnumber(L, s.avgMs);
            lua_setfield(L, -2, "avg");
            lua_pushnumber(L, s.maxMs);
            lua_setfield(L, -2, "max");
            lua_pushnumber(L, s.lastMs);
            lua_setfield(L, -2, "last");
            lua_rawseti(L, -2, i++);
        }
        return 1;
    });

    // profile.gpu([limit]): the slowest GPU passes over the last 120 frames, slowest first:
    // { {name="post and overlay", avg=0.8, max=1.1, last=0.7}, {name="Water.render", ...} } (ms).
    vm.registerFunction("profile", "gpu", [](lua_State* L) {
        const int limit = static_cast<int>(luaL_optinteger(L, 1, 8));
        const auto stats = Profiler::get().gpuStats(static_cast<size_t>(std::max(1, std::min(limit, 64))));
        lua_createtable(L, static_cast<int>(stats.size()), 0);
        int i = 1;
        for (const Profiler::ModuleStat& s : stats) {
            lua_createtable(L, 0, 4);
            lua_pushstring(L, s.name.size() > 5 ? s.name.c_str() + 5 : s.name.c_str()); // without "gpu: "
            lua_setfield(L, -2, "name");
            lua_pushnumber(L, s.avgMs);
            lua_setfield(L, -2, "avg");
            lua_pushnumber(L, s.maxMs);
            lua_setfield(L, -2, "max");
            lua_pushnumber(L, s.lastMs);
            lua_setfield(L, -2, "last");
            lua_rawseti(L, -2, i++);
        }
        return 1;
    });

    // profile.allocations([on]): turns counting on or off when given, then returns this frame's
    // average { count=, bytes=, worst= } and the modules that allocate most, as
    // { {name="Ai.update", count=12, bytes=3400}, ... } (averages over 120 frames).
    vm.registerFunction("profile", "allocations", [](lua_State* L) {
        Profiler& p = Profiler::get();
        if (lua_gettop(L) >= 1 && !lua_isnil(L, 1)) p.setAllocationTracking(lua_toboolean(L, 1) != 0);
        const Profiler::AllocationStat frame = p.frameAllocations();
        lua_createtable(L, 0, 3);
        lua_pushnumber(L, frame.avgCount);
        lua_setfield(L, -2, "count");
        lua_pushnumber(L, frame.avgBytes);
        lua_setfield(L, -2, "bytes");
        lua_pushinteger(L, static_cast<lua_Integer>(frame.maxCount));
        lua_setfield(L, -2, "worst");
        const auto modules = p.moduleAllocations(16);
        lua_createtable(L, static_cast<int>(modules.size()), 0);
        int i = 1;
        for (const Profiler::AllocationStat& a : modules) {
            lua_createtable(L, 0, 3);
            lua_pushstring(L, a.name.c_str());
            lua_setfield(L, -2, "name");
            lua_pushnumber(L, a.avgCount);
            lua_setfield(L, -2, "count");
            lua_pushnumber(L, a.avgBytes);
            lua_setfield(L, -2, "bytes");
            lua_rawseti(L, -2, i++);
        }
        return 2;
    });

    // profile.frame(): the frame time over the last 120 frames, in ms:
    // avg, worst, then the latest frame's, then the latest GPU frame's (a
    // few frames late; nil until the GPU has timed one).
    vm.registerFunction("profile", "frame", [](lua_State* L) {
        const Profiler& p = Profiler::get();
        lua_pushnumber(L, p.averageFrameMs());
        lua_pushnumber(L, p.worstFrameMs());
        lua_pushnumber(L, p.lastFrameMs());
        if (p.gpuFrameMs() >= 0.0) lua_pushnumber(L, p.gpuFrameMs());
        else lua_pushnil(L);
        return 4;
    });
}

} // namespace khy
