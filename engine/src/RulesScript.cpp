#include "khy/RulesScript.h"
#include "khy/LuaAux.h"

#include "khy/DataFile.h"

#if KHY_ENABLE_LUA
#include "khy/ScriptVM.h"

#include <lua.h>
#endif

#include <cmath>
#include <sstream>
#include <utility>

namespace khy {

namespace {

ApiParam param(std::string name, std::string type, std::string label, std::string fallback = {}) {
    return ApiParam{ std::move(name), std::move(type), std::move(label), std::move(fallback) };
}

ApiFunction fn(std::string name, std::string label, std::string doc, std::vector<ApiParam> params, ApiParam result = {}, bool pure = false) {
    ApiFunction f;
    f.table = "rules";
    f.name = std::move(name);
    f.label = std::move(label);
    f.category = "Rules";
    f.doc = std::move(doc);
    f.params = std::move(params);
    f.result = std::move(result);
    f.pure = pure;
    return f;
}

} // namespace

std::vector<ApiFunction> rulesApiFunctions() {
    using namespace api_type;
    return {
        fn("add", "Rule",
           "A rule of the game: when these are so (blank: always), these must be so too. \"fuel > 0, in_plane == 1\"; "
           "a rule with the same name is replaced",
           { param("name", Text, "Name", "\"flying needs fuel\""), param("when", Text, "When", "\"flying == 1\""),
             param("need", Text, "Must", "\"fuel > 0\"") }),
        fn("limit", "Keep between", "A fact must stay between Low and High (a rule)",
           { param("name", Text, "Name", "\"speed limit\""), param("fact", Text, "Fact", "\"speed\""), param("min", Number, "Low", "0"),
             param("max", Number, "High", "10") }),
        fn("set", "Set fact", "Says how things are now, for the rules (yes is 1, no is 0)",
           { param("fact", Text, "Fact", "\"flying\""), param("value", "any", "Value", "1") }),
        fn("fact", "Fact", "What a fact is now (0 if it was never set)", { param("fact", Text, "Fact", "\"flying\"") },
           param("value", Number, "Value"), true),
        fn("ok", "Rules kept?", "Yes if every rule holds for the facts as they are now", {}, param("ok", Bool, "Kept?"), true),
        fn("broken", "Broken rule", "The first rule that doesn't hold, and why (empty if they all do)", {},
           param("text", Text, "Broken"), true),
        fn("remove", "Drop rule", "Takes a rule away", { param("name", Text, "Name", "\"flying needs fuel\"") }),
        // Tables and JSON aren't something a node holds: Lua only.
        fn("check", "", "Checks these facts ({ flying = 1, fuel = 0 }): ok, { {rule=, detail=}, ... }", {}),
        fn("clear", "", "Forgets every rule and fact", {}),
        fn("json", "", "The rules as JSON (what game_rules.json holds)", {}),
        fn("load", "", "Replaces the rules with JSON or YAML text; false and why when it can't", {}),
    };
}

int loadGameRulesFile(ScriptRules& rules, const std::string& folder, std::string* error) {
    if (folder.empty() || !datafile::exists(folder, "game_rules")) return 0;
    datafile::Loaded loaded;
    if (!datafile::load(folder, "game_rules", loaded, error)) return -1;
    GameRules trial;
    if (!trial.loadJson(loaded.data.dump(), error)) {
        if (error) *error = loaded.file.string() + ": " + *error;
        return -1;
    }
    for (const Rule& r : trial.rules()) {
        rules.rules.remove(r.name);
        rules.rules.add(r);
        rules.owner.erase(r.name); // the game's: no script takes them away
    }
    return int(trial.rules().size());
}

#if KHY_ENABLE_LUA

namespace {

// "a == 1, b > 0" or { "a == 1", "b > 0" }; blank parts are skipped.
std::vector<std::string> conditionList(lua_State* L, int index) {
    std::vector<std::string> out;
    auto addText = [&](const std::string& text) {
        std::stringstream in(text);
        std::string part;
        while (std::getline(in, part, ',')) {
            const size_t a = part.find_first_not_of(" \t"), b = part.find_last_not_of(" \t");
            if (a != std::string::npos) out.push_back(part.substr(a, b - a + 1));
        }
    };
    if (lua_istable(L, index)) {
        const lua_Integer n = luaL_len(L, index);
        for (lua_Integer i = 1; i <= n; ++i) {
            lua_geti(L, index, i);
            if (lua_isstring(L, -1)) addText(lua_tostring(L, -1));
            lua_pop(L, 1);
        }
    } else if (!lua_isnoneornil(L, index)) {
        addText(luaL_checkstring(L, index));
    }
    return out;
}

double factValue(lua_State* L, int index) {
    if (lua_isboolean(L, index)) return lua_toboolean(L, index) ? 1.0 : 0.0;
    if (lua_type(L, index) == LUA_TSTRING) { // a node's value box: "yes" / "no"
        const std::string t = lua_tostring(L, index);
        if (t == "yes" || t == "true") return 1.0;
        if (t == "no" || t == "false") return 0.0;
    }
    const double v = luaL_checknumber(L, index);
    return std::isfinite(v) ? v : 0.0;
}

void pushViolations(lua_State* L, const std::vector<RuleViolation>& list) {
    lua_createtable(L, int(list.size()), 0);
    for (size_t i = 0; i < list.size(); ++i) {
        lua_createtable(L, 0, 2);
        lua_pushstring(L, list[i].rule.c_str());
        lua_setfield(L, -2, "rule");
        lua_pushstring(L, list[i].detail.c_str());
        lua_setfield(L, -2, "detail");
        lua_rawseti(L, -2, lua_Integer(i) + 1);
    }
}

} // namespace

void bindGameRules(ScriptVM& vm, ScriptRules& rules) {
    ScriptVM* v = &vm;
    ScriptRules* r = &rules;
    for (const ApiFunction& api : rulesApiFunctions()) {
        ScriptVM::Fn f;
        const std::string& n = api.name;
        if (n == "add") {
            f = [v, r](lua_State* L) {
                const std::string name = luaL_checkstring(L, 1);
                std::string error;
                GameRules trial; // parse first: a bad rule leaves the old one in place
                if (!trial.rule(name, conditionList(L, 2), conditionList(L, 3), &error))
                    return luaL_error(L, "rules.add(\"%s\"): %s", name.c_str(), error.empty() ? "a rule needs a name and something it must have" : error.c_str());
                r->rules.remove(name);
                r->rules.add(trial.rules().front());
                r->owner[name] = v->currentSource();
                return 0;
            };
        } else if (n == "limit") {
            f = [v, r](lua_State* L) {
                const std::string name = luaL_checkstring(L, 1);
                GameRules trial;
                if (!trial.limit(name, luaL_checkstring(L, 2), luaL_checknumber(L, 3), luaL_checknumber(L, 4)))
                    return luaL_error(L, "rules.limit(\"%s\"): the fact needs a name of letters, digits and _ and Low can't be more than High",
                                      name.c_str());
                r->rules.remove(name);
                r->rules.add(trial.rules().front());
                r->owner[name] = v->currentSource();
                return 0;
            };
        } else if (n == "set") {
            f = [r](lua_State* L) {
                r->facts[luaL_checkstring(L, 1)] = lua_isnoneornil(L, 2) ? 1.0 : factValue(L, 2);
                return 0;
            };
        } else if (n == "fact") {
            f = [r](lua_State* L) {
                auto it = r->facts.find(luaL_checkstring(L, 1));
                lua_pushnumber(L, it == r->facts.end() ? 0.0 : it->second);
                return 1;
            };
        } else if (n == "ok") {
            f = [r](lua_State* L) {
                lua_pushboolean(L, r->rules.check(r->facts));
                return 1;
            };
        } else if (n == "broken") {
            f = [r](lua_State* L) {
                std::vector<RuleViolation> broken;
                r->rules.check(r->facts, &broken);
                const std::string text = broken.empty() ? std::string() : broken.front().rule + ": " + broken.front().detail;
                lua_pushstring(L, text.c_str());
                return 1;
            };
        } else if (n == "remove") {
            f = [r](lua_State* L) {
                const std::string name = luaL_checkstring(L, 1);
                r->owner.erase(name);
                lua_pushboolean(L, r->rules.remove(name));
                return 1;
            };
        } else if (n == "check") {
            f = [r](lua_State* L) {
                luaL_checktype(L, 1, LUA_TTABLE);
                Facts facts;
                lua_pushnil(L);
                while (lua_next(L, 1) != 0) {
                    if (lua_type(L, -2) == LUA_TSTRING && (lua_isnumber(L, -1) || lua_isboolean(L, -1)))
                        facts[lua_tostring(L, -2)] = factValue(L, lua_gettop(L));
                    lua_pop(L, 1);
                }
                std::vector<RuleViolation> broken;
                lua_pushboolean(L, r->rules.check(facts, &broken));
                pushViolations(L, broken);
                return 2;
            };
        } else if (n == "clear") {
            f = [r](lua_State*) {
                r->rules.clear();
                r->facts.clear();
                r->owner.clear();
                return 0;
            };
        } else if (n == "json") {
            f = [r](lua_State* L) {
                lua_pushstring(L, r->rules.toJson().c_str());
                return 1;
            };
        } else if (n == "load") {
            f = [r](lua_State* L) {
                std::string error;
                const bool ok = r->rules.loadJson(luaL_checkstring(L, 1), &error);
                if (ok) r->owner.clear(); // loaded rules belong to the game, not to a script
                lua_pushboolean(L, ok);
                if (ok) return 1;
                lua_pushstring(L, error.c_str());
                return 2;
            };
        }
        if (f) vm.registerFunction(api, std::move(f));
    }
    // A script's rules go with it (reload, unload).
    auto previous = vm.onUnload;
    vm.onUnload = [r, previous](const std::string& source) {
        if (previous) previous(source);
        for (auto it = r->owner.begin(); it != r->owner.end();) {
            if (it->second == source) {
                r->rules.remove(it->first);
                it = r->owner.erase(it);
            } else {
                ++it;
            }
        }
    };
}

#endif

} // namespace khy
