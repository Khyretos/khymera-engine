// dep.* for Lua scripts: check a dependency graph (task 211, kke/DepGraph.h, docs/api/lua/dep.yaml).
//
//   local r = dep.check({ goal = "boss", nodes = {...}, edges = {...} }, { players = 2 })
//   if not r.ok then print(r.text) end
#include "kke/DepGraph.h"
#include "kke/MissionGrammar.h"
#include "kke/MissionSpace.h"
#include "kke/RoomChoice.h"
#include "kke/DataFile.h"
#include "kke/LuaAux.h"
#include "kke/ScriptVM.h"

#include <lua.h>
#include <nlohmann/json.hpp>

#include <string>

namespace kke::dep {

namespace {

void pushJson(lua_State* L, const nlohmann::json& j, int depth = 0) {
    if (depth > 64) {
        lua_pushnil(L);
        return;
    }
    switch (j.type()) {
    case nlohmann::json::value_t::boolean: lua_pushboolean(L, j.get<bool>() ? 1 : 0); return;
    case nlohmann::json::value_t::number_integer:
    case nlohmann::json::value_t::number_unsigned: lua_pushinteger(L, static_cast<lua_Integer>(j.get<long long>())); return;
    case nlohmann::json::value_t::number_float: lua_pushnumber(L, j.get<double>()); return;
    case nlohmann::json::value_t::string: lua_pushstring(L, j.get_ref<const std::string&>().c_str()); return;
    case nlohmann::json::value_t::array:
        lua_createtable(L, static_cast<int>(j.size()), 0);
        for (size_t i = 0; i < j.size(); ++i) {
            pushJson(L, j[i], depth + 1);
            lua_rawseti(L, -2, static_cast<lua_Integer>(i) + 1);
        }
        return;
    case nlohmann::json::value_t::object:
        lua_createtable(L, 0, static_cast<int>(j.size()));
        for (const auto& [key, value] : j.items()) {
            pushJson(L, value, depth + 1);
            lua_setfield(L, -2, key.c_str());
        }
        return;
    default: lua_pushnil(L); return;
    }
}

// Argument `index`: a graph table, or JSON/YAML text. Options at index + 1 ({players = n}).
Graph readGraph(lua_State* L, const char* fn, int index) {
    nlohmann::json data;
    if (lua_type(L, index) == LUA_TSTRING) {
        std::string why;
        if (!datafile::parseAny(lua_tostring(L, index), data, &why)) luaL_error(L, "%s: the text is not JSON or YAML: %s", fn, why.c_str());
    } else if (lua_istable(L, index)) {
        data = ScriptVM::toJson(L, index);
        // An empty Lua table is an array in toJson; a graph is always an object.
        if (data.is_array() && data.empty()) data = nlohmann::json::object();
    } else {
        luaL_error(L, "%s: give a graph table or its JSON text", fn);
    }
    Graph g;
    std::string why;
    if (!fromJson(data, g, &why)) luaL_error(L, "%s: %s", fn, why.c_str());
    if (lua_istable(L, index + 1)) {
        lua_getfield(L, index + 1, "players");
        if (lua_isnumber(L, -1)) {
            const lua_Integer p = lua_tointeger(L, -1);
            if (p < 1 || p > 8) luaL_error(L, "%s: players is 1 to 8", fn);
            g.players = static_cast<int>(p);
        }
        lua_pop(L, 1);
    }
    return g;
}

} // namespace

void bindLua(ScriptVM& vm) {
    // dep.check(graph [, {players}]) -> report
    vm.registerFunction("dep", "check", [](lua_State* L) {
        const Graph g = readGraph(L, "dep.check", 1);
        const Report r = check(g);
        nlohmann::json j = r.toJson(g);
        j["text"] = r.text(g);
        pushJson(L, j);
        return 1;
    });
    // dep.dot(graph [, {players}]) -> Graphviz text, coloured by the check
    vm.registerFunction("dep", "dot", [](lua_State* L) {
        const Graph g = readGraph(L, "dep.dot", 1);
        const Report r = check(g);
        const std::string dot = toDot(g, &r);
        lua_pushlstring(L, dot.data(), dot.size());
        return 1;
    });
    // dep.json(graph) -> the graph as tidy JSON text (to save it)
    vm.registerFunction("dep", "json", [](lua_State* L) {
        const Graph g = readGraph(L, "dep.json", 1);
        const std::string text = toJson(g).dump(2);
        lua_pushlstring(L, text.data(), text.size());
        return 1;
    });
    // dep.choose(graph, slot, style [, {seed}]) -> {option, score, changed, rejected, graph}
    vm.registerFunction("dep", "choose", [](lua_State* L) {
        Graph g = readGraph(L, "dep.choose", 1);
        if (!lua_istable(L, 2)) luaL_error(L, "dep.choose: the slot is {node, type, options = {...}}");
        const nlohmann::json slot = ScriptVM::toJson(L, 2);
        const std::string node = slot.value("node", std::string());
        if (g.find(node) < 0) luaL_error(L, "dep.choose: the slot's node '%s' is not in the graph", node.c_str());
        std::vector<Option> options;
        if (slot.contains("options") && slot["options"].is_array()) {
            for (const auto& o : slot["options"]) {
                Option opt;
                opt.name = o.value("name", std::string());
                if (opt.name.empty()) luaL_error(L, "dep.choose: every option needs a name");
                if (o.contains("kind") && !parseNodeKind(o["kind"].get<std::string>(), opt.kind))
                    luaL_error(L, "dep.choose: option '%s' has an unknown kind", opt.name.c_str());
                opt.amount = o.value("amount", 0);
                opt.minutes = o.value("minutes", 0.0f);
                opt.relief = o.value("relief", std::string());
                if (o.contains("tags") && o["tags"].is_array()) for (const auto& t : o["tags"]) opt.tags.push_back(t.get<std::string>());
                if (o.contains("needs") && o["needs"].is_array()) for (const auto& t : o["needs"]) opt.needs.push_back(t.get<std::string>());
                options.push_back(std::move(opt));
            }
        }
        PlayerStyle style;
        if (lua_istable(L, 3)) {
            const nlohmann::json st = ScriptVM::toJson(L, 3);
            if (st.contains("health") && st["health"].is_number()) style.setHealth(st["health"].get<float>());
            if (st.contains("load") && st["load"].is_object())
                for (const auto& [tag, v] : st["load"].items()) if (v.is_number()) style.setLoad(tag, v.get<float>());
        }
        uint64_t seed = 1;
        if (lua_istable(L, 4)) {
            lua_getfield(L, 4, "seed");
            if (lua_isnumber(L, -1)) seed = static_cast<uint64_t>(lua_tointeger(L, -1));
            lua_pop(L, 1);
        }
        RoomResolver resolver(g, seed);
        resolver.addSlot(node, slot.value("type", std::string("obstacle")), options);
        const Choice c = resolver.enter(node, style);
        nlohmann::json out = {{"option", c.option}, {"score", c.score}, {"changed", c.changed},
                              {"rejected", nlohmann::json::array()}, {"graph", toJson(resolver.graph())}};
        for (const auto& [n, why] : c.rejected) out["rejected"].push_back({{"option", n}, {"why", why}});
        pushJson(L, out);
        return 1;
    });
    // dep.mission([opts]) -> {ok, error, attempts, levels, graph, tight, log, text}
    vm.registerFunction("dep", "mission", [](lua_State* L) {
        mission::Options opt;
        mission::SpaceOptions spaceOpt;
        bool withSpace = false;
        mission::Grammar grammar = mission::defaultGrammar();
        if (lua_istable(L, 1)) {
            const nlohmann::json o = ScriptVM::toJson(L, 1);
            opt.tier = o.value("tier", opt.tier);
            opt.players = o.value("players", 1);
            if (opt.players < 1 || opt.players > 8) luaL_error(L, "dep.mission: players is 1 to 8");
            opt.seed = o.value("seed", static_cast<uint64_t>(1));
            opt.target = o.value("target", 0);
            opt.tries = o.value("tries", 60);
            opt.sideRooms = o.value("sideRooms", 0);
            withSpace = o.value("space", false);
            spaceOpt.seed = o.value("seed", static_cast<uint64_t>(1));
            spaceOpt.loops = o.value("loops", 0.5f);
            spaceOpt.oneWays = o.value("oneWays", 0.0f);
            spaceOpt.minLoops = o.value("minLoops", 0);
            if (o.contains("grammar")) {
                nlohmann::json data = o["grammar"];
                if (data.is_string()) {
                    std::string why;
                    if (!datafile::parseAny(data.get<std::string>(), data, &why)) luaL_error(L, "dep.mission: the grammar text is not JSON or YAML: %s", why.c_str());
                }
                std::string why;
                if (!mission::fromJson(data, grammar, &why)) luaL_error(L, "dep.mission: %s", why.c_str());
            }
        }
        const mission::Mission m = mission::generate(grammar, opt);
        nlohmann::json out = {{"ok", m.ok}, {"error", m.error}, {"attempts", m.attempts}, {"levels", m.levels},
                              {"log", m.log}, {"tight", nlohmann::json::array()}};
        for (const auto& [a, b] : m.tight) out["tight"].push_back({{"from", a}, {"to", b}});
        if (m.ok) {
            out["graph"] = toJson(m.graph);
            out["text"] = m.report.text(m.graph);
            if (withSpace) {
                const mission::Space space = mission::mapMission(m, spaceOpt);
                out["space"] = space.toJson();
                out["space"]["error"] = space.error;
                out["ascii"] = space.ascii();
            }
        }
        pushJson(L, out);
        return 1;
    });
    // dep.kinds() -> {nodes = {...}, edges = {...}}
    vm.registerFunction("dep", "kinds", [](lua_State* L) {
        nlohmann::json j = {{"nodes", nlohmann::json::array()}, {"edges", nlohmann::json::array()}};
        for (int k = 0; k <= static_cast<int>(NodeKind::Button); ++k) j["nodes"].push_back(toString(static_cast<NodeKind>(k)));
        for (int k = 0; k <= static_cast<int>(EdgeKind::LeadsTo); ++k) j["edges"].push_back(toString(static_cast<EdgeKind>(k)));
        pushJson(L, j);
        return 1;
    });
}

} // namespace kke::dep
