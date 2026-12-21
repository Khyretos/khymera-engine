// Credit: see khy/FellingWorld.h.

// felling.* (khy/ScriptFelling.h).
#include "khy/ScriptFelling.h"

#include "khy/FellingWorld.h"
#include "khy/ScriptVM.h"

#include "khy/LuaAux.h"
#include <lua.h>

#include <algorithm>
#include <string>

namespace khy {

namespace {

void pushTree(lua_State* L, const FellingWorld::Tree& t) {
    const TreeSection s = t.felling.section();
    const Trunk& trunk = t.felling.trunk();
    lua_createtable(L, 0, 20);
    lua_pushboolean(L, t.felling.standing());
    lua_setfield(L, -2, "standing");
    lua_pushboolean(L, t.felling.notched());
    lua_setfield(L, -2, "notched");
    lua_pushinteger(L, lua_Integer(t.felling.chops()));
    lua_setfield(L, -2, "chops");
    lua_pushnumber(L, double(t.felling.cutHeight()));
    lua_setfield(L, -2, "cut_height");
    lua_pushnumber(L, s.full > 0.0f ? double(s.area / s.full) : double(0.0f));
    lua_setfield(L, -2, "share");
    lua_pushnumber(L, double(s.weightMoment));
    lua_setfield(L, -2, "weight_moment");
    lua_pushnumber(L, double(s.holdMoment));
    lua_setfield(L, -2, "hold_moment");
    lua_pushnumber(L, double(trunk.height));
    lua_setfield(L, -2, "height");
    lua_pushnumber(L, double(2.0f * trunk.radius));
    lua_setfield(L, -2, "width");
    lua_pushnumber(L, double(trunk.mass()));
    lua_setfield(L, -2, "mass");
    lua_pushboolean(L, t.fallen);
    lua_setfield(L, -2, "fallen");
    lua_pushnumber(L, double(t.tipped));
    lua_setfield(L, -2, "tipped");
    lua_pushboolean(L, t.hinge != 0);
    lua_setfield(L, -2, "hinged");
    lua_pushstring(L, t.cut.stumpClass.c_str());
    lua_setfield(L, -2, "stump_class");
    lua_pushstring(L, t.cut.topClass.c_str());
    lua_setfield(L, -2, "top_class");
    lua_pushnumber(L, double(t.cut.stumpVolume));
    lua_setfield(L, -2, "stump_volume");
    lua_pushnumber(L, double(t.cut.topVolume));
    lua_setfield(L, -2, "top_volume");
    lua_pushinteger(L, lua_Integer(t.topInstance));
    lua_setfield(L, -2, "top");
    lua_pushinteger(L, lua_Integer(t.stumpInstance));
    lua_setfield(L, -2, "stump");
    // Step 2: down and in pieces (logs to buck, branches that snapped off): {inst, log, class, volume, from, to}.
    lua_pushboolean(L, t.landed);
    lua_setfield(L, -2, "landed");
    lua_createtable(L, int(t.pieces.size()), 0);
    for (size_t i = 0; i < t.pieces.size(); ++i) {
        const FellingWorld::Tree::Piece& p = t.pieces[i];
        lua_createtable(L, 0, 6);
        lua_pushinteger(L, lua_Integer(p.instance));
        lua_setfield(L, -2, "inst");
        lua_pushboolean(L, p.log);
        lua_setfield(L, -2, "log");
        lua_pushstring(L, p.pieceClass.c_str());
        lua_setfield(L, -2, "class");
        lua_pushnumber(L, double(p.volume));
        lua_setfield(L, -2, "volume");
        lua_pushnumber(L, double(p.from));
        lua_setfield(L, -2, "from");
        lua_pushnumber(L, double(p.to));
        lua_setfield(L, -2, "to");
        lua_rawseti(L, -2, lua_Integer(i) + 1);
    }
    lua_setfield(L, -2, "pieces");
}

FellingWorld::TreeId treeAt(lua_State* L, int index) { return FellingWorld::TreeId(std::max<lua_Integer>(luaL_checkinteger(L, index), 0)); }

} // namespace

void bindFelling(ScriptVM& vm, FellingWorld& felling) {
    // felling.tree(inst) -> id, or nil when inst is not a placed model: the tree can now be cut and felled
    vm.registerFunction("felling", "tree", [&vm, &felling](lua_State* L) {
        const auto inst = uint32_t(std::max<lua_Integer>(luaL_checkinteger(L, 1), 0));
        const FellingWorld::TreeId id = felling.add(inst, vm.currentSourceCopy());
        if (!id) lua_pushnil(L);
        else lua_pushinteger(L, lua_Integer(id));
        return 1;
    });
    // felling.of(inst) -> id, or nil: the tree a model is (the tree itself, or its stump or top once cut)
    vm.registerFunction("felling", "of", [&felling](lua_State* L) {
        const FellingWorld::TreeId id = felling.treeOf(uint32_t(std::max<lua_Integer>(luaL_checkinteger(L, 1), 0)));
        if (!id) lua_pushnil(L);
        else lua_pushinteger(L, lua_Integer(id));
        return 1;
    });
    // felling.chop(id, pos, dir, energy) -> {cut, removed, depth, share, falls, bucked}: a blade moving along dir hits at pos
    // (on a tree that is down: across one of its logs, bucked in two once through)
    vm.registerFunction("felling", "chop", [&felling](lua_State* L) {
        const FellingWorld::TreeId id = treeAt(L, 1);
        if (!felling.tree(id)) return luaL_error(L, "felling.chop: %d is not a tree (use felling.tree)", int(id));
        const glm::vec3 at = ScriptVM::toVec3(L, 2), dir = ScriptVM::toVec3(L, 3);
        const float energy = std::clamp(float(luaL_checknumber(L, 4)), 0.0f, 1.0e6f);
        const ChopResult r = felling.chop(id, at, dir, energy);
        lua_createtable(L, 0, 6);
        lua_pushboolean(L, r.cut);
        lua_setfield(L, -2, "cut");
        lua_pushnumber(L, double(r.removed));
        lua_setfield(L, -2, "removed");
        lua_pushnumber(L, double(r.depth));
        lua_setfield(L, -2, "depth");
        lua_pushnumber(L, double(r.share));
        lua_setfield(L, -2, "share");
        lua_pushboolean(L, r.falls);
        lua_setfield(L, -2, "falls");
        lua_pushboolean(L, r.bucked);
        lua_setfield(L, -2, "bucked");
        return 1;
    });
    // felling.get(id) -> {standing, notched, chops, cut_height, share, ..., stump_class, top_class, top, stump}, or nil
    vm.registerFunction("felling", "get", [&felling](lua_State* L) {
        const FellingWorld::Tree* t = felling.tree(treeAt(L, 1));
        if (!t) lua_pushnil(L);
        else pushTree(L, *t);
        return 1;
    });
    // The TreeFall(id, t) hook: t as felling.get gives it.
    felling.onFall = [&vm](FellingWorld::TreeId id, const FellingWorld::Tree& t) {
        vm.callHookWith("TreeFall", [id, &t](lua_State* L) {
            lua_pushinteger(L, lua_Integer(id));
            pushTree(L, t);
            return 2;
        });
    };
    // The TreeLand(id, t) hook (step 2): its top is down; t.pieces has the log and the branches that snapped off.
    felling.onLand = [&vm](FellingWorld::TreeId id, const FellingWorld::Tree& t) {
        vm.callHookWith("TreeLand", [id, &t](lua_State* L) {
            lua_pushinteger(L, lua_Integer(id));
            pushTree(L, t);
            return 2;
        });
    };
}

} // namespace khy
