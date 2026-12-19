// data.* for Lua scripts (khy/ScriptGameData.h, khy/GameData.h, docs/api/lua/data.yaml).
#include "khy/ScriptGameData.h"

#include "khy/GameData.h"
#include "khy/LuaAux.h"
#include "khy/ScriptVM.h"

#include <lua.h>

#include <algorithm>
#include <cmath>
#include <string>
#include <utility>
#include <vector>

namespace khy {

namespace {

constexpr int kGameDataDepth = 64; // deeper than any sane data file; a table inside itself stops here

// {"x": n, "y": n, "z": n} and nothing else: a Vec.
bool gameDataIsVec(const nlohmann::json& j) {
    if (!j.is_object() || j.size() != 3) return false;
    for (const char* k : { "x", "y", "z" }) {
        const auto it = j.find(k);
        if (it == j.end() || !it->is_number()) return false;
    }
    return true;
}

// A table with a metatable and numeric x, y and z: a Vec (or something Vec-like a script made).
bool gameDataLuaIsVec(lua_State* L, int index) {
    index = lua_absindex(L, index);
    if (!lua_istable(L, index) || !lua_getmetatable(L, index)) return false;
    lua_pop(L, 1);
    bool all = true;
    for (const char* k : { "x", "y", "z" }) {
        lua_getfield(L, index, k);
        all = all && lua_type(L, -1) == LUA_TNUMBER;
        lua_pop(L, 1);
    }
    return all;
}

nlohmann::json gameDataNumber(lua_State* L, int index) {
    if (lua_isinteger(L, index)) return static_cast<long long>(lua_tointeger(L, index));
    const double v = lua_tonumber(L, index);
    if (std::isfinite(v) && v == std::floor(v) && std::abs(v) < 1e15) return static_cast<long long>(v); // 3.0 -> 3
    return std::isfinite(v) ? nlohmann::json(v) : nlohmann::json(nullptr);
}

nlohmann::json gameDataToJson(lua_State* L, int index, int depth) {
    index = lua_absindex(L, index);
    switch (lua_type(L, index)) {
    case LUA_TBOOLEAN: return lua_toboolean(L, index) != 0;
    case LUA_TNUMBER: return gameDataNumber(L, index);
    case LUA_TSTRING: {
        size_t n = 0;
        const char* s = lua_tolstring(L, index, &n);
        return std::string(s, n);
    }
    case LUA_TTABLE: break;
    default: return nullptr; // functions, userdata: not data
    }
    if (depth > kGameDataDepth) return nullptr;
    if (gameDataLuaIsVec(L, index)) {
        nlohmann::json v = nlohmann::json::object();
        for (const char* k : { "x", "y", "z" }) {
            lua_getfield(L, index, k);
            v[k] = gameDataNumber(L, -1);
            lua_pop(L, 1);
        }
        return v;
    }
    // A list: keys 1..n and nothing else (an empty table is an empty list).
    const lua_Integer n = static_cast<lua_Integer>(lua_rawlen(L, index));
    size_t keys = 0;
    lua_pushnil(L);
    while (lua_next(L, index) != 0) {
        ++keys;
        lua_pop(L, 1);
    }
    if (keys == static_cast<size_t>(n)) {
        nlohmann::json a = nlohmann::json::array();
        for (lua_Integer i = 1; i <= n; ++i) {
            lua_rawgeti(L, index, i);
            a.push_back(gameDataToJson(L, -1, depth + 1));
            lua_pop(L, 1);
        }
        return a;
    }
    nlohmann::json o = nlohmann::json::object();
    lua_pushnil(L);
    while (lua_next(L, index) != 0) {
        std::string key;
        if (lua_type(L, -2) == LUA_TSTRING) key = lua_tostring(L, -2);
        else if (lua_isinteger(L, -2)) key = std::to_string(lua_tointeger(L, -2));
        if (!key.empty()) {
            nlohmann::json v = gameDataToJson(L, -1, depth + 1);
            if (!v.is_null()) o[key] = std::move(v);
        }
        lua_pop(L, 1);
    }
    return o;
}

void gameDataPush(lua_State* L, const nlohmann::json& j, int depth) {
    if (depth > kGameDataDepth) {
        lua_pushnil(L);
        return;
    }
    switch (j.type()) {
    case nlohmann::json::value_t::boolean: lua_pushboolean(L, j.get<bool>() ? 1 : 0); return;
    case nlohmann::json::value_t::number_integer:
    case nlohmann::json::value_t::number_unsigned: lua_pushinteger(L, static_cast<lua_Integer>(j.get<long long>())); return;
    case nlohmann::json::value_t::number_float: lua_pushnumber(L, j.get<double>()); return;
    case nlohmann::json::value_t::string: {
        const std::string& s = j.get_ref<const std::string&>();
        lua_pushlstring(L, s.data(), s.size());
        return;
    }
    case nlohmann::json::value_t::array:
        lua_createtable(L, static_cast<int>(j.size()), 0);
        for (size_t i = 0; i < j.size(); ++i) {
            gameDataPush(L, j[i], depth + 1);
            lua_rawseti(L, -2, static_cast<lua_Integer>(i) + 1);
        }
        return;
    case nlohmann::json::value_t::object:
        if (gameDataIsVec(j)) {
            ScriptVM::pushVec3(L, glm::vec3(j["x"].get<float>(), j["y"].get<float>(), j["z"].get<float>()));
            return;
        }
        lua_createtable(L, 0, static_cast<int>(j.size()));
        for (const auto& [k, v] : j.items()) {
            if (v.is_null()) continue;
            gameDataPush(L, v, depth + 1);
            lua_setfield(L, -2, k.c_str());
        }
        return;
    default: lua_pushnil(L); return;
    }
}

// The value at the top of the stack (the old one) and `j` (the new one): change the old in place when both are
// containers of the same kind, else replace it. Pops nothing; leaves the value to store on top (the old table, or
// the new value pushed over it), and says whether it must be stored again.
void gameDataApply(lua_State* L, int index, const nlohmann::json& j, int depth);

bool gameDataInPlace(lua_State* L, int old, const nlohmann::json& j, int depth) {
    if (!lua_istable(L, old)) return false;
    if (gameDataIsVec(j)) {
        if (!gameDataLuaIsVec(L, old)) return false;
        for (const char* k : { "x", "y", "z" }) {
            lua_pushnumber(L, j[k].get<double>());
            lua_setfield(L, old, k);
        }
        return true;
    }
    if (!(j.is_object() || j.is_array()) || gameDataLuaIsVec(L, old)) return false;
    gameDataApply(L, old, j, depth + 1);
    return true;
}

void gameDataApply(lua_State* L, int index, const nlohmann::json& j, int depth) {
    index = lua_absindex(L, index);
    if (depth > kGameDataDepth) return;
    // The keys the table has now; those the new data lacks go.
    std::vector<std::pair<std::string, lua_Integer>> keys; // (name, 0) or ("", index)
    lua_pushnil(L);
    while (lua_next(L, index) != 0) {
        if (lua_type(L, -2) == LUA_TSTRING) keys.emplace_back(lua_tostring(L, -2), 0);
        else if (lua_isinteger(L, -2)) keys.emplace_back(std::string(), lua_tointeger(L, -2));
        lua_pop(L, 1);
    }
    for (const auto& [name, i] : keys) {
        const bool keep = j.is_array() ? (name.empty() && i >= 1 && static_cast<size_t>(i) <= j.size())
                                       : (!name.empty() && j.contains(name) && !j[name].is_null());
        if (keep) continue;
        lua_pushnil(L);
        if (name.empty()) lua_rawseti(L, index, i);
        else lua_setfield(L, index, name.c_str());
    }
    auto put = [&](const nlohmann::json& v, auto&& get, auto&& set) {
        get();
        const int old = lua_gettop(L);
        if (gameDataInPlace(L, old, v, depth)) {
            lua_pop(L, 1);
            return;
        }
        lua_pop(L, 1);
        gameDataPush(L, v, depth + 1);
        set();
    };
    if (j.is_array()) {
        for (size_t k = 0; k < j.size(); ++k) {
            const lua_Integer i = static_cast<lua_Integer>(k) + 1;
            put(j[k], [&] { lua_rawgeti(L, index, i); }, [&] { lua_rawseti(L, index, i); });
        }
    } else if (j.is_object()) {
        for (const auto& [k, v] : j.items()) {
            if (v.is_null()) continue;
            put(v, [&] { lua_getfield(L, index, k.c_str()); }, [&] { lua_setfield(L, index, k.c_str()); });
        }
    }
}

std::string gameDataName(lua_State* L, int arg, const char* what) {
    std::string name = luaL_checkstring(L, arg);
    if (!GameData::validName(name)) khy::luaError(L, "%s: '%s' is not a data name (letters, digits, _ and -, parts split by /)", what, name.c_str());
    return name;
}

} // namespace

void ScriptGameData::push(lua_State* L, const nlohmann::json& j) { gameDataPush(L, j, 0); }
nlohmann::json ScriptGameData::toJson(lua_State* L, int index) { return gameDataToJson(L, index, 0); }
void ScriptGameData::apply(lua_State* L, int index, const nlohmann::json& j) { gameDataApply(L, index, j, 0); }

void ScriptGameData::bind(ScriptVM& vm) {
    m_vm = &vm;
    // data.load(name) -> table: data/<name>.json (or .yml); the same table on every call, kept up to date
    vm.registerFunction("data", "load", [this](lua_State* L) {
        const std::string name = gameDataName(L, 1, "data.load");
        if (const auto it = m_refs.find(name); it != m_refs.end()) {
            lua_rawgeti(L, LUA_REGISTRYINDEX, it->second);
            return 1;
        }
        nlohmann::json j;
        std::string why;
        if (!m_store.load(name, j, &why)) khy::luaError(L, "data.load: %s", why.c_str());
        if (!j.is_object() && !j.is_array()) khy::luaError(L, "data.load: data/%s holds no table (an object {} or a list [])", name.c_str());
        gameDataPush(L, j, 0);
        lua_pushvalue(L, -1);
        m_refs[name] = luaL_ref(L, LUA_REGISTRYINDEX);
        return 1;
    });
    // data.save(name [, t]) -> true | nil, why: writes t (else the table data.load gave) to data/<name>.json
    vm.registerFunction("data", "save", [this](lua_State* L) {
        const std::string name = gameDataName(L, 1, "data.save");
        nlohmann::json j;
        if (lua_istable(L, 2)) {
            j = gameDataToJson(L, 2, 0);
        } else {
            const auto it = m_refs.find(name);
            if (it == m_refs.end()) khy::luaError(L, "data.save: give a table, or data.load('%s') first", name.c_str());
            lua_rawgeti(L, LUA_REGISTRYINDEX, it->second);
            j = gameDataToJson(L, -1, 0);
            lua_pop(L, 1);
        }
        std::string why;
        if (!m_store.save(name, j, &why)) {
            lua_pushnil(L);
            lua_pushstring(L, why.c_str());
            return 2;
        }
        // A table given for a name already loaded: the loaded table takes it too (one table per name)
        if (lua_istable(L, 2))
            if (const auto it = m_refs.find(name); it != m_refs.end()) {
                lua_rawgeti(L, LUA_REGISTRYINDEX, it->second);
                if (!lua_rawequal(L, -1, 2)) gameDataApply(L, -1, j, 0);
                lua_pop(L, 1);
            }
        lua_pushboolean(L, 1);
        return 1;
    });
    // data.list() -> { names }: every data file of the game, sorted
    vm.registerFunction("data", "list", [this](lua_State* L) {
        const std::vector<std::string> names = m_store.list();
        lua_createtable(L, static_cast<int>(names.size()), 0);
        for (size_t i = 0; i < names.size(); ++i) {
            lua_pushstring(L, names[i].c_str());
            lua_rawseti(L, -2, static_cast<lua_Integer>(i) + 1);
        }
        return 1;
    });
    // data.exists(name) -> bool
    vm.registerFunction("data", "exists", [this](lua_State* L) {
        const std::string name = luaL_checkstring(L, 1);
        lua_pushboolean(L, GameData::validName(name) && m_store.exists(name) ? 1 : 0);
        return 1;
    });
}

std::vector<std::string> ScriptGameData::sync() {
    std::vector<std::string> done;
    if (!m_vm) return done;
    lua_State* L = m_vm->state();
    for (const std::string& name : m_store.changed()) {
        const auto it = m_refs.find(name);
        if (it == m_refs.end()) continue;
        nlohmann::json j;
        std::string why;
        if (!m_store.load(name, j, &why) || !(j.is_object() || j.is_array())) continue; // a half-typed file: keep what it was
        lua_rawgeti(L, LUA_REGISTRYINDEX, it->second);
        gameDataApply(L, -1, j, 0);
        lua_pop(L, 1);
        done.push_back(name);
    }
    for (const std::string& name : done) m_vm->callHook("DataChanged", name);
    return done;
}

} // namespace khy
