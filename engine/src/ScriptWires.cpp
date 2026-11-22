#include "kke/ScriptWires.h"

#include "kke/LuaAux.h"
#include "kke/ScriptVM.h"
#include "kke/ScriptZones.h"

#include <lua.h>
#include <lauxlib.h>

#include <algorithm>
#include <utility>

namespace kke {

namespace {
// The table "Wire" hooks and listeners get: {from, output, to, input, arg}.
void pushWireEvent(lua_State* L, const std::string& from, const std::string& output, const std::string& to, const std::string& input, const std::string& arg) {
    lua_createtable(L, 0, 5);
    auto set = [&](const char* key, const std::string& v) {
        lua_pushstring(L, v.c_str());
        lua_setfield(L, -2, key);
    };
    set("from", from);
    set("output", output);
    set("to", to);
    set("input", input);
    set("arg", arg);
}
} // namespace

void ScriptWires::setWires(WireSet wires) { m_bus.setWires(std::move(wires)); }

void ScriptWires::release(const std::string& source) {
    if (source.empty()) return;
    m_bus.removeFrom(source);
    for (auto it = m_listeners.begin(); it != m_listeners.end();) {
        if (it->source == source) {
            if (m_vm) m_vm->unref(it->ref);
            it = m_listeners.erase(it);
        } else {
            ++it;
        }
    }
}

void ScriptWires::zoneFired(const std::string& zone, const std::string& output, const std::string& kind, uint32_t) {
    if (zone.empty() || !m_vm) return;
    for (Listener& l : m_listeners) {
        if (l.thing != zone || l.output != output || l.spent) continue;
        if (l.once) l.spent = true;
        m_vm->callRef(l.ref, l.source, [&](lua_State* L) {
            lua_pushstring(L, kind.c_str());
            return 1;
        });
    }
    m_bus.fire(zone, output, kind);
}

void ScriptWires::update(float dt, ScriptVM& vm, ScriptZones& zones) {
    m_vm = &vm;
    // Zones with a name are things to wire: register the new ones, follow the moved ones, forget the gone ones.
    ZoneSet& set = zones.set();
    std::map<int, std::string> now;
    for (int id : set.ids()) {
        const ZoneDesc* d = set.get(id);
        if (!d || d->name.empty()) continue;
        now[id] = d->name;
        const auto known = m_zoneThings.find(id);
        if (known == m_zoneThings.end() || known->second != d->name) {
            if (known != m_zoneThings.end()) m_bus.removeThing(known->second);
            WireThing t;
            t.name = d->name;
            t.outputs = { "onEnter", "onLeave" };
            auto enable = [&zones, id](bool on) {
                return [&zones, id, on](const std::string&) {
                    if (const ZoneDesc* z = zones.set().get(id)) {
                        ZoneDesc n = *z;
                        n.enabled = on;
                        zones.set().set(id, n);
                    }
                };
            };
            m_bus.addThing(std::move(t), { { "enable", enable(true) }, { "disable", enable(false) } });
        }
        m_bus.setPosition(d->name, d->position);
    }
    for (const auto& [id, name] : m_zoneThings)
        if (!now.count(id) || now[id] != name) m_bus.removeThing(name);
    m_zoneThings = std::move(now);
    m_bus.update(dt);
}

void ScriptWires::bind(ScriptVM& vm, ScriptZones& zones) {
    m_vm = &vm;
    m_zones = &zones;
    zones.onEvent = [this](int, const std::string& name, ZoneEvent::Type type, const std::string& kind, uint32_t id) {
        zoneFired(name, type == ZoneEvent::Type::Enter ? "onEnter" : "onLeave", kind, id);
    };
    // What no thing handles reaches the scripts as the "Wire" hook: e = {from, output, to, input, arg}.
    m_bus.unhandled = [this](const std::string& to, const std::string& input, const std::string& arg, const std::string& from, const std::string& output) {
        if (!m_vm || m_vm->hookCount("Wire") == 0) return false;
        m_vm->callHookWith("Wire", [&](lua_State* L) {
            pushWireEvent(L, from, output, to, input, arg);
            return 1;
        });
        return true;
    };
    // wire.thing{ name, pos, outputs = {"onPress"}, inputs = { open = function(arg) end } }
    vm.registerFunction("wire", "thing", [this, &vm](lua_State* L) {
        luaL_checktype(L, 1, LUA_TTABLE);
        WireThing t;
        t.name = ScriptVM::fieldString(L, 1, "name", "");
        if (t.name.empty()) kke::luaError(L, "wire.thing: name is missing");
        t.source = vm.currentSource();
        lua_getfield(L, 1, "pos");
        if (!lua_isnil(L, -1)) {
            t.position = ScriptVM::toVec3(L, -1);
            t.hasPosition = true;
        }
        lua_pop(L, 1);
        lua_getfield(L, 1, "outputs");
        if (lua_istable(L, -1))
            for (int i = 1;; ++i) {
                lua_rawgeti(L, -1, i);
                if (!lua_isstring(L, -1)) {
                    lua_pop(L, 1);
                    break;
                }
                t.outputs.push_back(lua_tostring(L, -1));
                lua_pop(L, 1);
            }
        lua_pop(L, 1);
        std::map<std::string, WireBus::Handler> handlers;
        const std::string source = t.source;
        lua_getfield(L, 1, "inputs");
        if (lua_istable(L, -1)) {
            lua_pushnil(L);
            while (lua_next(L, -2)) {
                if (lua_type(L, -2) == LUA_TSTRING && lua_isfunction(L, -1)) {
                    const std::string input = lua_tostring(L, -2);
                    const int ref = vm.ref(L, lua_gettop(L));
                    handlers[input] = [this, ref, source](const std::string& arg) {
                        if (m_vm)
                            m_vm->callRef(ref, source, [&](lua_State* S) {
                                lua_pushstring(S, arg.c_str());
                                return 1;
                            });
                    };
                }
                lua_pop(L, 1);
            }
        }
        lua_pop(L, 1);
        m_bus.addThing(std::move(t), std::move(handlers));
        return 0;
    });
    // wire.fire(thing, output [, arg]) -> how many wires and listeners it reached
    vm.registerFunction("wire", "fire", [this](lua_State* L) {
        const std::string thing = luaL_checkstring(L, 1), output = luaL_checkstring(L, 2), arg = luaL_optstring(L, 3, "");
        int n = m_bus.fire(thing, output, arg);
        for (Listener& l : m_listeners) {
            if (l.thing != thing || l.output != output || l.spent) continue;
            if (l.once) l.spent = true;
            ++n;
            m_vm->callRef(l.ref, l.source, [&](lua_State* S) {
                lua_pushstring(S, arg.c_str());
                return 1;
            });
        }
        lua_pushinteger(L, n);
        return 1;
    });
    // wire.send(thing, input [, arg]) -> whether something took it
    vm.registerFunction("wire", "send", [this](lua_State* L) {
        lua_pushboolean(L, m_bus.send(luaL_checkstring(L, 1), luaL_checkstring(L, 2), luaL_optstring(L, 3, "")));
        return 1;
    });
    // wire.on(thing, output, function(arg) end [, { once = true }])
    vm.registerFunction("wire", "on", [this, &vm](lua_State* L) {
        Listener l;
        l.thing = luaL_checkstring(L, 1);
        l.output = luaL_checkstring(L, 2);
        luaL_checktype(L, 3, LUA_TFUNCTION);
        l.source = vm.currentSource();
        if (lua_istable(L, 4)) l.once = ScriptVM::fieldBool(L, 4, "once", false);
        l.ref = vm.ref(L, 3);
        m_listeners.push_back(std::move(l));
        return 0;
    });
    vm.registerFunction("wire", "things", [this](lua_State* L) {
        const std::vector<std::string> names = m_bus.thingNames();
        lua_createtable(L, int(names.size()), 0);
        for (size_t i = 0; i < names.size(); ++i) {
            lua_pushstring(L, names[i].c_str());
            lua_rawseti(L, -2, lua_Integer(i + 1));
        }
        return 1;
    });
    // wire.list() -> { {from, output, to, input, delay, once, sent}, ... } the project's wires.json
    vm.registerFunction("wire", "list", [this](lua_State* L) {
        const auto& ws = m_bus.wires().wires;
        lua_createtable(L, int(ws.size()), 0);
        for (size_t i = 0; i < ws.size(); ++i) {
            pushWireEvent(L, ws[i].from, ws[i].output, ws[i].to, ws[i].input, ws[i].arg);
            lua_pushnumber(L, double(ws[i].delay));
            lua_setfield(L, -2, "delay");
            lua_pushboolean(L, ws[i].once);
            lua_setfield(L, -2, "once");
            lua_pushinteger(L, lua_Integer(m_bus.sent(i)));
            lua_setfield(L, -2, "sent");
            lua_rawseti(L, -2, lua_Integer(i + 1));
        }
        return 1;
    });
}

} // namespace kke
