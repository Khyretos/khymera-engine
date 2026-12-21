// breakable.joint* (khy/ScriptJoints.h).
#include "khy/ScriptJoints.h"

#include "khy/JoinTouching.h"
#include "khy/RigidBreakables.h"
#include "khy/ScriptVM.h"

#include "khy/LuaAux.h"
#include <lua.h>

#include <algorithm>
#include <cmath>
#include <map>
#include <string>
#include <vector>

namespace khy {

namespace {

void pushJoint(lua_State* L, const RigidBreakables::JointInfo& j) {
    lua_createtable(L, 0, 10);
    lua_pushinteger(L, lua_Integer(j.id));
    lua_setfield(L, -2, "id");
    lua_pushstring(L, j.type.c_str());
    lua_setfield(L, -2, "type");
    lua_pushinteger(L, lua_Integer(j.partA) + 1);
    lua_setfield(L, -2, "a");
    lua_pushinteger(L, lua_Integer(j.partB) + 1);
    lua_setfield(L, -2, "b");
    ScriptVM::pushVec3(L, j.point);
    lua_setfield(L, -2, "pos");
    lua_pushnumber(L, double(j.count));
    lua_setfield(L, -2, "count");
    lua_pushnumber(L, double(j.pull));
    lua_setfield(L, -2, "pull");
    lua_pushnumber(L, double(j.shear));
    lua_setfield(L, -2, "shear");
    lua_pushboolean(L, j.surface);
    lua_setfield(L, -2, "surface");
}

void pushType(lua_State* L, const JointType& t) {
    lua_createtable(L, 0, 9);
    const auto str = [&](const char* k, const std::string& v) {
        lua_pushstring(L, v.c_str());
        lua_setfield(L, -2, k);
    };
    str("name", t.name);
    str("kind", t.kind == JointKind::Point ? "point" : "surface");
    str("model", t.model);
    lua_pushnumber(L, double(t.pull));
    lua_setfield(L, -2, "pull");
    lua_pushnumber(L, double(t.shear));
    lua_setfield(L, -2, "shear");
    str("undo", t.undo);
    str("tool", t.tool);
    str("tie", t.tie);
    str("tie_tool", t.tieTool);
}

// breakable.join_touching's parts (as breakable.structure takes them: pos, size, right, up, material) as boxes.
std::vector<JoinBox> joinBoxesFrom(lua_State* L, int index) {
    std::vector<JoinBox> out;
    const lua_Integer n = luaL_len(L, index);
    if (n > 4096) luaL_error(L, "breakable.join_touching: at most 4096 parts");
    out.reserve(size_t(std::max<lua_Integer>(n, 0)));
    for (lua_Integer i = 1; i <= n; ++i) {
        lua_rawgeti(L, index, i);
        JoinBox b;
        if (lua_istable(L, -1)) {
            const int at = lua_gettop(L);
            b.centre = ScriptVM::fieldVec3(L, at, "pos", b.centre);
            b.size = ScriptVM::fieldVec3(L, at, "size", b.size);
            b.right = ScriptVM::fieldVec3(L, at, "right", b.right);
            b.up = ScriptVM::fieldVec3(L, at, "up", b.up);
            b.material = ScriptVM::fieldString(L, at, "material", "");
            // a part without a place or a size ties nothing (as KD's own 02_joints.lua did)
            for (const char* need : { "pos", "size" }) {
                lua_getfield(L, at, need);
                if (lua_isnil(L, -1)) b.material.clear();
                lua_pop(L, 1);
            }
        }
        lua_pop(L, 1);
        out.push_back(std::move(b)); // a part that is not a table ties nothing, but keeps the numbering
    }
    return out;
}

// opts.map {["a|b"] = {"nail", ...} or "nail", ["*"] = ...}, opts.spacing {nail = m}, opts.gap m.
JoinRules joinRulesFrom(lua_State* L, int index) {
    JoinRules r;
    r.gap = ScriptVM::fieldNumber(L, index, "gap", r.gap);
    lua_getfield(L, index, "map");
    if (lua_istable(L, -1)) {
        const int map = lua_gettop(L);
        lua_pushnil(L);
        while (lua_next(L, map) != 0) {
            if (lua_type(L, -2) == LUA_TSTRING) {
                std::vector<std::string>& types = r.map[lua_tostring(L, -2)];
                if (lua_type(L, -1) == LUA_TSTRING) {
                    types.push_back(lua_tostring(L, -1));
                } else if (lua_istable(L, -1)) {
                    const int list = lua_gettop(L);
                    for (lua_Integer i = 1, n = luaL_len(L, list); i <= n; ++i) {
                        lua_rawgeti(L, list, i);
                        if (lua_type(L, -1) == LUA_TSTRING) types.push_back(lua_tostring(L, -1));
                        lua_pop(L, 1);
                    }
                }
            }
            lua_pop(L, 1);
        }
    }
    lua_pop(L, 1);
    lua_getfield(L, index, "spacing");
    if (lua_istable(L, -1)) {
        const int sp = lua_gettop(L);
        lua_pushnil(L);
        while (lua_next(L, sp) != 0) {
            if (lua_type(L, -2) == LUA_TSTRING && lua_type(L, -1) == LUA_TNUMBER) r.spacing[lua_tostring(L, -2)] = float(lua_tonumber(L, -1));
            lua_pop(L, 1);
        }
    }
    lua_pop(L, 1);
    return r;
}

} // namespace

void bindJoints(ScriptVM& vm, RigidBreakables& rigid) {
    // breakable.joint(id, {type = "nail", a, b, pos, count}) -> joint id, or nil and why: ties parts a and b (1-based, as
    // breakable.structure's list) of structure `id`. pos (Vec, world) is where a point joint sits; count scales it.
    vm.registerFunction("breakable", "joint", [&rigid](lua_State* L) {
        const uint32_t id = uint32_t(luaL_checkinteger(L, 1));
        luaL_checktype(L, 2, LUA_TTABLE);
        RigidBreakables::JointDesc d;
        d.type = ScriptVM::fieldString(L, 2, "type", "nail");
        const float a = ScriptVM::fieldNumber(L, 2, "a", 0.0f), b = ScriptVM::fieldNumber(L, 2, "b", 0.0f);
        if (a < 1.0f || b < 1.0f) return luaL_error(L, "breakable.joint: a and b are part numbers (1 = the first part)");
        if (!rigid.jointTypes().find(d.type)) return luaL_error(L, "breakable.joint: no joint type '%s' (breakable.joint_types lists them)", d.type.c_str());
        d.partA = uint32_t(a) - 1;
        d.partB = uint32_t(b) - 1;
        d.point = ScriptVM::fieldVec3(L, 2, "pos", d.point);
        d.count = std::clamp(ScriptVM::fieldNumber(L, 2, "count", 1.0f), 0.01f, 1000.0f);
        const RigidBreakables::JointId j = rigid.addJoint(id, d);
        if (j) {
            lua_pushinteger(L, lua_Integer(j));
            return 1;
        }
        // nil and why, so a game author sees what to change.
        lua_pushnil(L);
        const std::string why = rigid.whyNoJoint(id, d);
        lua_pushstring(L, why.c_str());
        return 2;
    });
    // breakable.join_touching(id, parts, {map, spacing, gap, origin}) -> made, {type = count}, {unknown type names}:
    // wherever two of the structure's parts touch, the joints the map gives their two materials (G326, khy/JoinTouching.h).
    // parts: the list breakable.structure was given (pos in its space); origin: where that space sits in the world.
    vm.registerFunction("breakable", "join_touching", [&rigid](lua_State* L) {
        const uint32_t id = uint32_t(luaL_checkinteger(L, 1));
        luaL_checktype(L, 2, LUA_TTABLE);
        luaL_checktype(L, 3, LUA_TTABLE);
        const std::vector<JoinBox> boxes = joinBoxesFrom(L, 2);
        const JoinRules rules = joinRulesFrom(L, 3);
        const glm::vec3 origin = ScriptVM::fieldVec3(L, 3, "origin", glm::vec3(0.0f));
        std::vector<std::string> unknown;
        const std::vector<JoinPlan> plan = planJoints(boxes, rules, rigid.jointTypes(), &unknown);
        lua_Integer made = 0;
        std::map<std::string, double> byType;
        for (const JoinPlan& p : plan) {
            RigidBreakables::JointDesc d;
            d.type = p.type;
            d.partA = p.a;
            d.partB = p.b;
            d.point = origin + p.point;
            d.count = p.count;
            if (rigid.addJoint(id, d)) {
                ++made;
                byType[p.type] += double(p.count);
            }
        }
        lua_pushinteger(L, made);
        lua_createtable(L, 0, int(byType.size()));
        for (const auto& [type, count] : byType) {
            if (count == std::floor(count) && count < 1e9) lua_pushinteger(L, lua_Integer(count)); // "nail 34", as KD's Lua counted
            else lua_pushnumber(L, count);
            lua_setfield(L, -2, type.c_str());
        }
        lua_createtable(L, int(unknown.size()), 0);
        for (size_t i = 0; i < unknown.size(); ++i) {
            lua_pushstring(L, unknown[i].c_str());
            lua_rawseti(L, -2, lua_Integer(i + 1));
        }
        return 3;
    });
    // breakable.unjoint(joint, motion [, force]) -> true when it let go: motion must be its type's undo ("pull", "twist",
    // "pry", "cut") unless force.
    vm.registerFunction("breakable", "unjoint", [&rigid](lua_State* L) {
        const RigidBreakables::JointId j = RigidBreakables::JointId(std::max<lua_Integer>(luaL_checkinteger(L, 1), 0));
        lua_pushboolean(L, rigid.unjoint(j, luaL_checkstring(L, 2), lua_toboolean(L, 3) != 0));
        return 1;
    });
    // breakable.joints(id [, part]) -> {{id, type, a, b, pos, count, pull, shear, surface}, ...}: the ones still holding
    vm.registerFunction("breakable", "joints", [&rigid](lua_State* L) {
        const uint32_t id = uint32_t(luaL_checkinteger(L, 1));
        const lua_Integer part = luaL_optinteger(L, 2, 0);
        const auto list = rigid.joints(id, part >= 1 ? uint32_t(part - 1) : UINT32_MAX);
        lua_createtable(L, int(list.size()), 0);
        for (size_t i = 0; i < list.size(); ++i) {
            pushJoint(L, list[i]);
            lua_rawseti(L, -2, lua_Integer(i + 1));
        }
        return 1;
    });
    // breakable.joint_get(joint) -> the same table, or nil when it has let go
    vm.registerFunction("breakable", "joint_get", [&rigid](lua_State* L) {
        RigidBreakables::JointInfo info;
        if (!rigid.joint(RigidBreakables::JointId(std::max<lua_Integer>(luaL_checkinteger(L, 1), 0)), info)) lua_pushnil(L);
        else pushJoint(L, info);
        return 1;
    });
    // breakable.joint_types() -> {{name, kind, model, pull, shear, undo, tool, tie, tie_tool}, ...}
    vm.registerFunction("breakable", "joint_types", [&rigid](lua_State* L) {
        const auto& types = rigid.jointTypes().types();
        lua_createtable(L, int(types.size()), 0);
        for (size_t i = 0; i < types.size(); ++i) {
            pushType(L, types[i]);
            lua_rawseti(L, -2, lua_Integer(i + 1));
        }
        return 1;
    });
    // breakable.joint_type{name, kind = "point"|"surface", model, pull, shear, undo, tool, tie, tie_tool}: adds a type or
    // changes the one with that name (only the fields given change); joints already made follow.
    vm.registerFunction("breakable", "joint_type", [&rigid](lua_State* L) {
        luaL_checktype(L, 1, LUA_TTABLE);
        const std::string name = ScriptVM::fieldString(L, 1, "name", "");
        JointType t;
        if (const JointType* old = rigid.jointTypes().find(name)) t = *old;
        t.name = name;
        const std::string kind = ScriptVM::fieldString(L, 1, "kind", t.kind == JointKind::Point ? "point" : "surface");
        if (kind != "point" && kind != "surface") return luaL_error(L, "breakable.joint_type: kind is point or surface");
        t.kind = kind == "point" ? JointKind::Point : JointKind::Surface;
        t.model = ScriptVM::fieldString(L, 1, "model", t.model);
        t.pull = ScriptVM::fieldNumber(L, 1, "pull", t.pull);
        t.shear = ScriptVM::fieldNumber(L, 1, "shear", t.shear);
        t.undo = ScriptVM::fieldString(L, 1, "undo", t.undo);
        t.tool = ScriptVM::fieldString(L, 1, "tool", t.tool);
        t.tie = ScriptVM::fieldString(L, 1, "tie", t.tie);
        t.tieTool = ScriptVM::fieldString(L, 1, "tie_tool", t.tieTool);
        std::string err;
        if (!rigid.jointTypes().set(t, &err)) return luaL_error(L, "breakable.joint_type: %s", err.c_str());
        rigid.jointTypesChanged();
        return 0;
    });
    // breakable.load_joint_types(path) -> ok, error: a joints.json (JointLibrary::loadJson), in the game folder
    vm.registerFunction("breakable", "load_joint_types", [&rigid](lua_State* L) {
        std::string err;
        const bool ok = rigid.jointTypes().loadJson(luaL_checkstring(L, 1), &err);
        if (ok) rigid.jointTypesChanged();
        lua_pushboolean(L, ok);
        lua_pushstring(L, err.c_str());
        return 2;
    });
    vm.registerFunction("breakable", "save_joint_types", [&rigid](lua_State* L) {
        std::string err;
        const bool ok = rigid.jointTypes().saveJson(luaL_checkstring(L, 1), &err);
        lua_pushboolean(L, ok);
        lua_pushstring(L, err.c_str());
        return 2;
    });
    // The JointLetGo(joint, info, reason) hook: info as breakable.joint_get gave it; reason "overload", "undo:<motion>"
    // or "broken" (a bond it sat on broke some other way).
    rigid.onJointLetGo = [&vm](const RigidBreakables::JointInfo& info, const std::string& reason) {
        vm.callHookWith("JointLetGo", [&info, &reason](lua_State* L) {
            lua_pushinteger(L, lua_Integer(info.id));
            pushJoint(L, info);
            lua_pushstring(L, reason.c_str());
            return 3;
        });
    };
}

} // namespace khy
