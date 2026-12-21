// fastener.* (khy/ScriptFasteners.h).
#include "khy/ScriptFasteners.h"

#include "khy/Fasteners.h"
#include "khy/ScriptVM.h"

#include "khy/LuaAux.h"
#include <lua.h>

#include <algorithm>
#include <string>

namespace khy {

namespace {

void pushFastener(lua_State* L, const Fastener& f) {
    lua_createtable(L, 0, 9);
    lua_pushstring(L, fastenerKindName(f.kind));
    lua_setfield(L, -2, "kind");
    ScriptVM::pushVec3(L, f.position);
    lua_setfield(L, -2, "pos");
    ScriptVM::pushVec3(L, f.axis);
    lua_setfield(L, -2, "axis");
    lua_pushnumber(L, double(f.pullOut));
    lua_setfield(L, -2, "pull");
    lua_pushnumber(L, double(f.load));
    lua_setfield(L, -2, "load");
    lua_pushnumber(L, double(f.strength));
    lua_setfield(L, -2, "strength");
    lua_pushnumber(L, double(f.shear));
    lua_setfield(L, -2, "shear");
    lua_pushboolean(L, !f.loose);
    lua_setfield(L, -2, "holding");
    lua_pushboolean(L, f.intoWorld);
    lua_setfield(L, -2, "into_world");
}

Fasteners::Id idAt(lua_State* L, int index) { return Fasteners::Id(std::max<lua_Integer>(luaL_checkinteger(L, index), 0)); }

} // namespace

void bindFasteners(ScriptVM& vm, Fasteners& fasteners) {
    // fastener.add{kind, pos, axis, strength, shear, length, pull, reach} -> id, or nil when no breakable piece is there
    vm.registerFunction("fastener", "add", [&fasteners](lua_State* L) {
        luaL_checktype(L, 1, LUA_TTABLE);
        FastenerDesc d;
        const std::string kind = ScriptVM::fieldString(L, 1, "kind", "nail");
        if (!fastenerKindFromName(kind, d.kind)) return luaL_error(L, "fastener.add: kind '%s' is not nail, screw, bolt, strap or glue", kind.c_str());
        d.position = ScriptVM::fieldVec3(L, 1, "pos", d.position);
        d.axis = ScriptVM::fieldVec3(L, 1, "axis", d.axis);
        d.strength = std::max(ScriptVM::fieldNumber(L, 1, "strength", 0.0f), 0.0f);
        d.shear = std::max(ScriptVM::fieldNumber(L, 1, "shear", 0.0f), 0.0f);
        d.length = std::clamp(ScriptVM::fieldNumber(L, 1, "length", 0.0f), 0.0f, 2.0f);
        d.pullOut = std::clamp(ScriptVM::fieldNumber(L, 1, "pull", 0.0f), 0.0f, 1.0f);
        d.reach = std::clamp(ScriptVM::fieldNumber(L, 1, "reach", d.reach), 0.01f, 2.0f);
        const Fasteners::Id id = fasteners.add(d);
        if (!id) lua_pushnil(L);
        else lua_pushinteger(L, lua_Integer(id));
        return 1;
    });
    // fastener.near(pos, radius = 0.25) -> {id, ...}: the ones still holding, nearest first
    vm.registerFunction("fastener", "near", [&fasteners](lua_State* L) {
        const glm::vec3 at = ScriptVM::toVec3(L, 1);
        const float radius = std::clamp(float(luaL_optnumber(L, 2, 0.25)), 0.0f, 100.0f);
        const std::vector<Fasteners::Id> ids = fasteners.near(at, radius);
        lua_createtable(L, int(ids.size()), 0);
        for (size_t i = 0; i < ids.size(); ++i) {
            lua_pushinteger(L, lua_Integer(ids[i]));
            lua_rawseti(L, -2, lua_Integer(i) + 1);
        }
        return 1;
    });
    // fastener.get(id) -> {kind, pos, axis, pull, load, strength, shear, holding, into_world}, or nil
    vm.registerFunction("fastener", "get", [&fasteners](lua_State* L) {
        const Fastener* f = fasteners.get(idAt(L, 1));
        if (!f) lua_pushnil(L);
        else pushFastener(L, *f);
        return 1;
    });
    // fastener.pull(id, amount) -> true when that pulled it out (it lets go)
    vm.registerFunction("fastener", "pull", [&fasteners](lua_State* L) {
        lua_pushboolean(L, fasteners.pull(idAt(L, 1), std::clamp(float(luaL_checknumber(L, 2)), 0.0f, 1.0f)));
        return 1;
    });
    // fastener.release(id) -> true when it was holding (a cut strap, a dissolved glue)
    vm.registerFunction("fastener", "release", [&fasteners](lua_State* L) {
        lua_pushboolean(L, fasteners.release(idAt(L, 1)));
        return 1;
    });
    // fastener.remove(id): gone, without the FastenerLetGo hook
    vm.registerFunction("fastener", "remove", [&fasteners](lua_State* L) {
        fasteners.remove(idAt(L, 1));
        return 0;
    });
    // The FastenerLetGo(id, f) hook: f as fastener.get gives it.
    fasteners.onLetGo = [&vm](Fasteners::Id id, const Fastener& f) {
        vm.callHookWith("FastenerLetGo", [id, &f](lua_State* L) {
            lua_pushinteger(L, lua_Integer(id));
            pushFastener(L, f);
            return 2;
        });
    };
}

} // namespace khy
