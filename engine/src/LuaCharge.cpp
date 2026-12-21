// Lua for a charged strike: see khy/LuaCharge.h.
#include "khy/LuaCharge.h"

#include <lua.h>

#include <cmath>

namespace khy {

namespace {

void number(lua_State* L, int t, const char* key, float& out) {
    lua_getfield(L, t, key);
    if (lua_isnumber(L, -1)) out = static_cast<float>(lua_tonumber(L, -1));
    lua_pop(L, 1);
}

// {a, b} or {min = a, max = b} / {from = a, to = b}
void pair(lua_State* L, int t, const char* key, const char* first, const char* second, float& a, float& b) {
    lua_getfield(L, t, key);
    if (lua_istable(L, -1)) {
        const int p = lua_gettop(L);
        lua_rawgeti(L, p, 1);
        if (lua_isnumber(L, -1)) a = static_cast<float>(lua_tonumber(L, -1));
        lua_pop(L, 1);
        lua_rawgeti(L, p, 2);
        if (lua_isnumber(L, -1)) b = static_cast<float>(lua_tonumber(L, -1));
        lua_pop(L, 1);
        number(L, p, first, a);
        number(L, p, second, b);
    }
    lua_pop(L, 1);
}

} // namespace

bool readChargeSettings(lua_State* L, int index, ChargeSettings& s, const char** why) {
    if (!lua_istable(L, index)) {
        if (why) *why = "a charge block is a table";
        return false;
    }
    const int t = lua_absindex(L, index);
    ChargeSettings n = s;
    number(L, t, "max_s", n.maxS);
    number(L, t, "wind_back", n.windBack);
    pair(L, t, "sweet", "from", "to", n.sweetFrom, n.sweetTo);
    number(L, t, "sweet_over_s", n.sweetOverS);
    number(L, t, "sweet_bonus", n.sweetBonus);
    pair(L, t, "force", "min", "max", n.forceMin, n.forceMax);
    number(L, t, "force_curve", n.forceCurve);
    pair(L, t, "radius", "min", "max", n.radiusMin, n.radiusMax);
    number(L, t, "tap_s", n.tapS);
    const bool ok = std::isfinite(n.maxS) && n.maxS > 0.0f && n.windBack >= 0.0f && n.windBack <= 1.0f && n.sweetFrom >= 0.0f &&
                    n.sweetTo <= 1.0f && n.sweetFrom <= n.sweetTo && n.sweetOverS >= 0.0f && n.sweetBonus >= 0.0f && n.forceMin >= 0.0f &&
                    n.forceMax >= n.forceMin && n.forceCurve > 0.0f && n.radiusMin >= 0.0f && n.radiusMax >= n.radiusMin && n.tapS >= 0.0f;
    if (!ok) {
        if (why) *why = "max_s above 0, wind_back 0..1, sweet {from <= to} in 0..1, force and radius {min <= max}, the rest 0 or more";
        return false;
    }
    s = n;
    return true;
}

void pushChargeState(lua_State* L, const ChargeState& st) {
    lua_createtable(L, 0, 10);
    lua_pushboolean(L, st.charging);
    lua_setfield(L, -2, "charging");
    lua_pushnumber(L, double(st.heldS));
    lua_setfield(L, -2, "held");
    lua_pushnumber(L, double(st.charge));
    lua_setfield(L, -2, "charge");
    lua_pushboolean(L, st.sweet);
    lua_setfield(L, -2, "sweet");
    lua_pushnumber(L, double(st.windBack));
    lua_setfield(L, -2, "windBack");
    lua_pushboolean(L, st.released);
    lua_setfield(L, -2, "released");
    lua_pushboolean(L, st.tap);
    lua_setfield(L, -2, "tap");
    lua_pushnumber(L, double(st.force));
    lua_setfield(L, -2, "force");
    lua_pushnumber(L, double(st.radius));
    lua_setfield(L, -2, "radius");
    lua_pushnumber(L, double(st.damage));
    lua_setfield(L, -2, "damage");
}

} // namespace khy
