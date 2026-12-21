// hearing.* and door.* for Lua (task 210, khy/Hearing.h, khy/Door.h, docs/api/lua/hearing.yaml, door.yaml).
//
//   hearing.grid(rows, 4.0)                       -- zones and portals from the level's glyphs
//   hearing.listen(7, guardPos, { radius = 25 })  -- the guard listens over 25 m (a voice)
//   for _, h in ipairs(hearing.noise(doorPos, 105)) do ... h.id, h.level, h.from ... end
//   local d = door.add { hinge = Vec(0, 0, 4), yaw = 0, lock = "rusty" }
//   local f = door.step(d, { hold = true, stick = 1, player = player.pos }, dt)   -- f.say, f.noise
#include "khy/Door.h"
#include "khy/Hearing.h"
#include "khy/LuaAux.h"
#include "khy/ScriptVM.h"

#include <lua.h>

#include <algorithm>
#include <map>
#include <memory>
#include <string>

namespace khy::hearing {

namespace {

struct State {
    World world;
    std::map<int, Listener> listeners;
    std::map<int, Alert> alerts;
    std::map<int, door::Door> doors;
    int nextDoor = 1;
    std::function<float(const glm::vec3&, const glm::vec3&)> through;
};

void setNumber(lua_State* L, const char* key, double v) {
    lua_pushnumber(L, v);
    lua_setfield(L, -2, key);
}
void setBool(lua_State* L, const char* key, bool v) {
    lua_pushboolean(L, v ? 1 : 0);
    lua_setfield(L, -2, key);
}
void setString(lua_State* L, const char* key, const std::string& v) {
    lua_pushstring(L, v.c_str());
    lua_setfield(L, -2, key);
}
void setVec(lua_State* L, const char* key, const glm::vec3& v) {
    ScriptVM::pushVec3(L, v);
    lua_setfield(L, -2, key);
}

void pushHeard(lua_State* L, const Heard& h) {
    lua_createtable(L, 0, 7);
    lua_pushinteger(L, h.listener);
    lua_setfield(L, -2, "id");
    setNumber(L, "level", double(h.level));
    setNumber(L, "over", double(h.over));
    setVec(L, "from", h.from);
    setNumber(L, "path", double(h.path));
    lua_pushinteger(L, h.portals);
    lua_setfield(L, -2, "portals");
    setBool(L, "direct", h.direct);
}

PortalState stateArg(lua_State* L, int index, const char* what) {
    PortalState s = PortalState::Open;
    const char* name = luaL_checkstring(L, index);
    if (!parsePortalState(name, s)) luaError(L, "%s: '%s' is not a portal state (open, closed, window, sealed)", what, name);
    return s;
}

void pushDoor(lua_State* L, int id, const door::Door& d, const door::Settings& s) {
    lua_createtable(L, 0, 10);
    lua_pushinteger(L, id);
    lua_setfield(L, -2, "id");
    setNumber(L, "angle", double(d.angle));
    setBool(L, "passable", d.angle >= s.passableAngle);
    setString(L, "lock", door::toString(d.lock));
    lua_pushinteger(L, d.level);
    lua_setfield(L, -2, "level");
    setBool(L, "unlocked", d.unlocked);
    setBool(L, "broken", d.broken);
    setVec(L, "handle", door::handleAt(d));
    setVec(L, "middle", door::middleAt(d));
    setVec(L, "hinge", d.hinge);
    setNumber(L, "yaw", double(d.yaw));
    setNumber(L, "width", double(d.width));
}

} // namespace

void bindLua(ScriptVM& vm, std::function<float(const glm::vec3&, const glm::vec3&)> through) {
    auto st = std::make_shared<State>();
    st->through = std::move(through);

    // hearing.grid(rows, cell [, {open = "+", closed = "123456789&", window = "w!", sealed = "$="}]) -> zones, portals
    vm.registerFunction("hearing", "grid", [st](lua_State* L) {
        luaL_checktype(L, 1, LUA_TTABLE);
        std::vector<std::string> rows;
        const lua_Integer n = luaL_len(L, 1);
        for (lua_Integer i = 1; i <= n; ++i) {
            lua_rawgeti(L, 1, i);
            if (const char* r = lua_tostring(L, -1)) rows.emplace_back(r);
            lua_pop(L, 1);
        }
        const float cell = static_cast<float>(luaL_optnumber(L, 2, 4.0));
        if (!(cell > 0.0f)) luaError(L, "hearing.grid: cell must be > 0, got %g", static_cast<double>(cell));
        std::string open = "+", closed = "123456789&", window = "w!", sealed = "$=";
        if (lua_istable(L, 3)) {
            open = ScriptVM::fieldString(L, 3, "open", open);
            closed = ScriptVM::fieldString(L, 3, "closed", closed);
            window = ScriptVM::fieldString(L, 3, "window", window);
            sealed = ScriptVM::fieldString(L, 3, "sealed", sealed);
        }
        st->world = World::fromGrid(rows, cell, [&](char g, PortalState& s) {
            if (open.find(g) != std::string::npos) { s = PortalState::Open; return true; }
            if (closed.find(g) != std::string::npos) { s = PortalState::Closed; return true; }
            if (window.find(g) != std::string::npos) { s = PortalState::Window; return true; }
            if (sealed.find(g) != std::string::npos) { s = PortalState::Sealed; return true; }
            return false;
        });
        lua_pushinteger(L, static_cast<lua_Integer>(st->world.zones().size()));
        lua_pushinteger(L, static_cast<lua_Integer>(st->world.portals().size()));
        return 2;
    });
    // hearing.zone{lo = Vec, hi = Vec, name = ""} -> id: a box (a hand-made level).
    vm.registerFunction("hearing", "zone", [st](lua_State* L) {
        luaL_checktype(L, 1, LUA_TTABLE);
        Zone z;
        z.lo = ScriptVM::fieldVec3(L, 1, "lo", glm::vec3(0.0f));
        z.hi = ScriptVM::fieldVec3(L, 1, "hi", glm::vec3(0.0f));
        z.name = ScriptVM::fieldString(L, 1, "name", "");
        lua_pushinteger(L, st->world.addZone(z));
        return 1;
    });
    // hearing.portal{a = zone, b = zone, pos = Vec, state = "open", closedLoss = 35, windowLoss = 6} -> id
    vm.registerFunction("hearing", "portal", [st](lua_State* L) {
        luaL_checktype(L, 1, LUA_TTABLE);
        Portal p;
        p.a = static_cast<int>(ScriptVM::fieldNumber(L, 1, "a", -1.0f));
        p.b = static_cast<int>(ScriptVM::fieldNumber(L, 1, "b", -1.0f));
        const int zones = static_cast<int>(st->world.zones().size());
        if (p.a < 0 || p.b < 0 || p.a >= zones || p.b >= zones) luaError(L, "hearing.portal: a and b must be zones (0..%d)", zones - 1);
        p.pos = ScriptVM::fieldVec3(L, 1, "pos", glm::vec3(0.0f));
        const std::string s = ScriptVM::fieldString(L, 1, "state", "open");
        if (!parsePortalState(s, p.state)) luaError(L, "hearing.portal: '%s' is not a portal state (open, closed, window, sealed)", s.c_str());
        p.closedLoss = ScriptVM::fieldNumber(L, 1, "closedLoss", p.closedLoss);
        p.windowLoss = ScriptVM::fieldNumber(L, 1, "windowLoss", p.windowLoss);
        lua_pushinteger(L, st->world.addPortal(p));
        return 1;
    });
    // hearing.set(portal or pos, state): a door opened, closed, broken.
    vm.registerFunction("hearing", "set", [st](lua_State* L) {
        const PortalState s = stateArg(L, 2, "hearing.set");
        int portal = -1;
        if (lua_isinteger(L, 1)) {
            portal = static_cast<int>(lua_tointeger(L, 1));
        } else {
            const glm::vec3 at = ScriptVM::toVec3(L, 1, glm::vec3(NAN));
            float best = 1e9f;
            for (size_t i = 0; i < st->world.portals().size(); ++i) {
                const glm::vec3 d = st->world.portals()[i].pos - at;
                const float dd = d.x * d.x + d.z * d.z;
                if (dd < best) { best = dd; portal = static_cast<int>(i); }
            }
        }
        if (portal < 0 || static_cast<size_t>(portal) >= st->world.portals().size()) luaError(L, "hearing.set: no such portal");
        st->world.setState(portal, s);
        lua_pushinteger(L, portal);
        return 1;
    });
    // hearing.portals() -> {{pos, state, a, b}}
    vm.registerFunction("hearing", "portals", [st](lua_State* L) {
        lua_createtable(L, static_cast<int>(st->world.portals().size()), 0);
        for (size_t i = 0; i < st->world.portals().size(); ++i) {
            const Portal& p = st->world.portals()[i];
            lua_createtable(L, 0, 4);
            setVec(L, "pos", p.pos);
            setString(L, "state", toString(p.state));
            lua_pushinteger(L, p.a);
            lua_setfield(L, -2, "a");
            lua_pushinteger(L, p.b);
            lua_setfield(L, -2, "b");
            lua_rawseti(L, -2, static_cast<lua_Integer>(i) + 1);
        }
        return 1;
    });
    // hearing.zoneAt(pos) -> zone or nil
    vm.registerFunction("hearing", "zoneAt", [st](lua_State* L) {
        const int z = st->world.zoneAt(ScriptVM::toVec3(L, 1));
        if (z < 0) lua_pushnil(L);
        else lua_pushinteger(L, z);
        return 1;
    });
    // hearing.listen(id, pos [, {radius = 30} | {threshold = dB}]): a listener (call again to move it).
    vm.registerFunction("hearing", "listen", [st](lua_State* L) {
        const int id = static_cast<int>(luaL_checkinteger(L, 1));
        Listener& l = st->listeners[id];
        l.id = id;
        l.pos = ScriptVM::toVec3(L, 2);
        if (lua_istable(L, 3)) {
            const float radius = ScriptVM::fieldNumber(L, 3, "radius", -1.0f);
            if (radius > 0.0f) l.threshold = Listener::thresholdFor(radius);
            l.threshold = ScriptVM::fieldNumber(L, 3, "threshold", l.threshold);
        }
        return 0;
    });
    // hearing.forget(id)
    vm.registerFunction("hearing", "forget", [st](lua_State* L) {
        const int id = static_cast<int>(luaL_checkinteger(L, 1));
        st->listeners.erase(id);
        st->alerts.erase(id);
        return 0;
    });
    // hearing.noise(pos, dB [, {rays = true}]) -> {{id, level, over, from, path, portals, direct}}, loudest first.
    vm.registerFunction("hearing", "noise", [st](lua_State* L) {
        const glm::vec3 at = ScriptVM::toVec3(L, 1);
        const float db = static_cast<float>(luaL_checknumber(L, 2));
        const bool rays = !lua_istable(L, 3) || ScriptVM::fieldBool(L, 3, "rays", true);
        std::vector<Listener> ls;
        for (const auto& [id, l] : st->listeners) ls.push_back(l);
        const std::vector<Heard> heard = st->world.noise(at, db, ls, rays ? st->through : std::function<float(const glm::vec3&, const glm::vec3&)>{});
        lua_createtable(L, static_cast<int>(heard.size()), 0);
        for (size_t i = 0; i < heard.size(); ++i) {
            pushHeard(L, heard[i]);
            lua_rawseti(L, -2, static_cast<lua_Integer>(i) + 1);
        }
        return 1;
    });
    // hearing.alert(id, heard or nil, dt) -> state ("calm", "curious", "alerted"), level, lastHeard
    vm.registerFunction("hearing", "alert", [st](lua_State* L) {
        const int id = static_cast<int>(luaL_checkinteger(L, 1));
        Alert& a = st->alerts[id];
        Heard h;
        const bool got = lua_istable(L, 2);
        if (got) {
            h.over = ScriptVM::fieldNumber(L, 2, "over", 0.0f);
            h.from = ScriptVM::fieldVec3(L, 2, "from", a.lastHeard);
        }
        const float dt = static_cast<float>(luaL_optnumber(L, 3, 0.0));
        lua_pushstring(L, toString(update(a, got ? &h : nullptr, dt)));
        lua_pushnumber(L, double(a.level));
        ScriptVM::pushVec3(L, a.lastHeard);
        return 3;
    });
    // hearing.clear(): every zone, portal, listener and alert.
    vm.registerFunction("hearing", "clear", [st](lua_State*) {
        st->world.clear();
        st->listeners.clear();
        st->alerts.clear();
        return 0;
    });

    // door.add{hinge = Vec, yaw = 0, width = 1.2, handle = 1.0, maxAngle = 100, lock = "none"|"key"|"rusty"|"barred", level = 1} -> id
    vm.registerFunction("door", "add", [st](lua_State* L) {
        luaL_checktype(L, 1, LUA_TTABLE);
        door::Door d;
        d.hinge = ScriptVM::fieldVec3(L, 1, "hinge", glm::vec3(0.0f));
        d.yaw = ScriptVM::fieldNumber(L, 1, "yaw", 0.0f);
        d.width = ScriptVM::fieldNumber(L, 1, "width", d.width);
        d.handle = ScriptVM::fieldNumber(L, 1, "handle", d.handle);
        d.maxAngle = ScriptVM::fieldNumber(L, 1, "maxAngle", d.maxAngle);
        const std::string lock = ScriptVM::fieldString(L, 1, "lock", "none");
        if (!door::parseLock(lock, d.lock)) luaError(L, "door.add: '%s' is not a lock (none, key, rusty, barred)", lock.c_str());
        d.level = static_cast<int>(ScriptVM::fieldNumber(L, 1, "level", 1.0f));
        const int id = st->nextDoor++;
        st->doors[id] = d;
        lua_pushinteger(L, id);
        return 1;
    });
    // door.step(id, {hold, stick, player = Vec, velocity = Vec, keys = {1}, inside = false}, dt) -> feedback
    vm.registerFunction("door", "step", [st](lua_State* L) {
        const int id = static_cast<int>(luaL_checkinteger(L, 1));
        auto it = st->doors.find(id);
        if (it == st->doors.end()) luaError(L, "door.step: %d is not a door", id);
        luaL_checktype(L, 2, LUA_TTABLE);
        door::Input in;
        in.hold = ScriptVM::fieldBool(L, 2, "hold", false);
        in.stick = ScriptVM::fieldNumber(L, 2, "stick", 0.0f);
        in.player = ScriptVM::fieldVec3(L, 2, "player", glm::vec3(0.0f));
        in.velocity = ScriptVM::fieldVec3(L, 2, "velocity", glm::vec3(0.0f));
        in.fromOtherSide = ScriptVM::fieldBool(L, 2, "inside", false);
        lua_getfield(L, 2, "keys");
        if (lua_istable(L, -1)) {
            const lua_Integer n = luaL_len(L, -1);
            for (lua_Integer i = 1; i <= n; ++i) {
                lua_rawgeti(L, -1, i);
                if (lua_isnumber(L, -1)) in.keys.push_back(static_cast<int>(lua_tointeger(L, -1)));
                lua_pop(L, 1);
            }
        }
        lua_pop(L, 1);
        const float dt = static_cast<float>(luaL_optnumber(L, 3, 1.0 / 60.0));
        const door::Settings s;
        const door::Feedback f = door::step(it->second, in, dt, s);
        pushDoor(L, id, it->second, s);
        setBool(L, "reach", f.reach);
        setVec(L, "hand", f.hand);
        setBool(L, "pushSide", f.pushSide);
        setBool(L, "budge", f.budge);
        setString(L, "say", f.say);
        setNumber(L, "noise", double(f.noise));
        setBool(L, "bashed", f.bashed);
        setBool(L, "unlockedNow", f.unlockedNow);
        return 1;
    });
    // door.get(id) -> {angle, passable, lock, level, unlocked, broken, handle, middle, hinge, yaw, width} or nil
    vm.registerFunction("door", "get", [st](lua_State* L) {
        const int id = static_cast<int>(luaL_checkinteger(L, 1));
        auto it = st->doors.find(id);
        if (it == st->doors.end()) {
            lua_pushnil(L);
            return 1;
        }
        pushDoor(L, id, it->second, door::Settings{});
        return 1;
    });
    // door.open(id [, angle]): a script swings it (the guard from inside, a lever): default fully.
    vm.registerFunction("door", "open", [st](lua_State* L) {
        const int id = static_cast<int>(luaL_checkinteger(L, 1));
        auto it = st->doors.find(id);
        if (it == st->doors.end()) luaError(L, "door.open: %d is not a door", id);
        it->second.angle = std::clamp(static_cast<float>(luaL_optnumber(L, 2, double(it->second.maxAngle))), 0.0f, it->second.maxAngle);
        if (it->second.lock == door::Lock::Barred && it->second.angle > 0.0f) it->second.lock = door::Lock::None; // unbarred from inside
        return 0;
    });
    // door.remove(id), door.clear()
    vm.registerFunction("door", "remove", [st](lua_State* L) {
        st->doors.erase(static_cast<int>(luaL_checkinteger(L, 1)));
        return 0;
    });
    vm.registerFunction("door", "clear", [st](lua_State*) {
        st->doors.clear();
        st->nextDoor = 1;
        return 0;
    });
    // door.texts() -> {locked, rusty, barred, unlock}: the bubbles, for a game's own translation table.
    vm.registerFunction("door", "texts", [](lua_State* L) {
        lua_createtable(L, 0, 4);
        setString(L, "locked", door::lockedText());
        setString(L, "rusty", door::rustyText());
        setString(L, "barred", door::barredText());
        setString(L, "unlock", door::unlockText());
        return 1;
    });
}

} // namespace khy::hearing
