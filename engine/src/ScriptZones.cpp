#include "khy/ScriptZones.h"

#include "khy/LuaAux.h"
#include "khy/ScriptVM.h"

#include <lua.h>

#include <algorithm>
#include <utility>

namespace khy {

namespace {

// The table a callback or a hook gets for a thing: {zone = id, name = "gate", kind = "player", id = 1}.
void pushWho(lua_State* L, int zone, const std::string& name, const std::string& kind, uint32_t id) {
    lua_createtable(L, 0, 4);
    lua_pushinteger(L, zone);
    lua_setfield(L, -2, "zone");
    lua_pushstring(L, name.c_str());
    lua_setfield(L, -2, "name");
    lua_pushstring(L, kind.c_str());
    lua_setfield(L, -2, "kind");
    lua_pushinteger(L, lua_Integer(id));
    lua_setfield(L, -2, "id");
}

// Reads zone fields from table `idx` over `z`: a field that is missing keeps what `z` had.
void readFields(lua_State* L, int idx, ZoneDesc& z) {
    z.name = ScriptVM::fieldString(L, idx, "name", z.name);
    const std::string shape = ScriptVM::fieldString(L, idx, "shape", zoneShapeName(z.shape));
    if (!zoneShapeFromName(shape, z.shape)) khy::luaError(L, "zone: shape must be \"box\", \"sphere\" or \"capsule\", not \"%s\"", shape.c_str());
    z.position = ScriptVM::fieldVec3(L, idx, "pos", z.position);
    z.size = ScriptVM::fieldVec3(L, idx, "size", z.size);
    z.radius = std::max(ScriptVM::fieldNumber(L, idx, "radius", z.radius), 0.01f);
    z.height = std::max(ScriptVM::fieldNumber(L, idx, "height", z.height), 0.02f);
    z.yaw = ScriptVM::fieldNumber(L, idx, "yaw", z.yaw);
    z.who = ScriptVM::fieldString(L, idx, "who", z.who);
}

} // namespace

void ScriptZones::setEdits(ZoneEdits edits) {
    m_edits = std::move(edits);
    // Zones the editor made: replace the ones from the last load, add the new ones.
    for (auto it = m_entries.begin(); it != m_entries.end();) {
        if (it->second.source.empty()) {
            m_set.remove(it->first);
            it = m_entries.erase(it);
        } else {
            ++it;
        }
    }
    for (const ZoneDesc& z : m_edits.added)
        if (const int id = m_set.add(z)) m_entries[id] = Entry{};
    // A script's zone with an edited name takes the edit now, too.
    for (auto& [id, e] : m_entries) {
        if (e.source.empty()) continue;
        if (const ZoneDesc* d = m_set.get(id)) {
            ZoneDesc next = *d;
            if (m_edits.apply(next)) m_set.set(id, next);
        }
    }
}

int ScriptZones::addEditorZone(ZoneDesc desc) {
    const int id = m_set.add(desc);
    if (!id) return 0;
    m_entries[id] = Entry{};
    m_edits.added.push_back(std::move(desc));
    return id;
}

int ScriptZones::addOwnedZone(ZoneDesc desc, const std::string& source) {
    const int id = m_set.add(std::move(desc));
    if (!id) return 0;
    Entry e;
    e.source = source;
    m_entries[id] = std::move(e);
    return id;
}

bool ScriptZones::removeOwnedZone(int id) {
    const auto e = m_entries.find(id);
    if (e == m_entries.end()) return false;
    m_set.remove(id);
    m_entries.erase(e);
    return true;
}

bool ScriptZones::changeZone(int id, const ZoneDesc& desc) {
    const auto e = m_entries.find(id);
    if (e == m_entries.end() || !m_set.set(id, desc)) return false;
    if (e->second.source.empty()) { // the editor's own: find it in `added` by order and update it
        size_t n = 0;
        for (const auto& [other, entry] : m_entries) {
            if (!entry.source.empty()) continue;
            if (other == id) break;
            ++n;
        }
        if (n < m_edits.added.size()) m_edits.added[n] = desc;
    } else if (!desc.name.empty()) {
        m_edits.changed[desc.name] = desc;
    }
    return true;
}

namespace {
bool sameZone(const ZoneDesc& a, const ZoneDesc& b) {
    const auto near = [](float x, float y) { return !(x < y) && !(y < x); };
    return a.shape == b.shape && a.name == b.name && a.position == b.position && a.size == b.size && near(a.radius, b.radius) &&
           near(a.height, b.height) && near(a.yaw, b.yaw) && a.who == b.who && a.enabled == b.enabled;
}
} // namespace

ScriptZones::State ScriptZones::state() const {
    State s;
    s.edits = m_edits;
    for (const auto& [id, e] : m_entries)
        if (const ZoneDesc* d = e.source.empty() ? nullptr : m_set.get(id)) s.scripts[id] = *d;
    return s;
}

void ScriptZones::put(const State& to, const State& from) {
    // The editor's own zones, in the order of their ids: those that stay the same keep their id; from the first one that
    // was added or taken away on, they are made again.
    std::vector<int> ids;
    for (const auto& [id, e] : m_entries)
        if (e.source.empty()) ids.push_back(id);
    const std::vector<ZoneDesc> now = m_edits.added;
    const std::vector<ZoneDesc>& want = to.edits.added;
    size_t same = 0;
    while (same < now.size() && same < want.size() && sameZone(now[same], want[same])) ++same;
    if (now.size() == want.size() && ids.size() == now.size()) {
        for (size_t i = same; i < want.size(); ++i)
            if (!sameZone(now[i], want[i])) m_set.set(ids[i], want[i]);
        m_edits.added = want;
    } else {
        for (size_t i = ids.size(); i-- > same;) removeZone(ids[i]);
        m_edits.added.resize(std::min(m_edits.added.size(), same));
        for (size_t i = same; i < want.size(); ++i) addEditorZone(want[i]);
    }
    m_edits.changed = to.edits.changed;
    for (const auto& [id, d] : to.scripts) {
        const auto was = from.scripts.find(id);
        if (was == from.scripts.end() || sameZone(was->second, d)) continue;
        const auto e = m_entries.find(id);
        const ZoneDesc* live = e == m_entries.end() || e->second.source.empty() ? nullptr : m_set.get(id);
        if (live && live->name == was->second.name) m_set.set(id, d);
        else if (const int other = was->second.name.empty() ? 0 : m_set.find(was->second.name); other && !sourceOf(other).empty())
            m_set.set(other, d); // the script made its zone again since
    }
}

bool ScriptZones::removeZone(int id) {
    const auto e = m_entries.find(id);
    if (e == m_entries.end()) return false;
    if (e->second.source.empty()) {
        size_t n = 0;
        for (const auto& [other, entry] : m_entries) {
            if (!entry.source.empty()) continue;
            if (other == id) break;
            ++n;
        }
        if (n < m_edits.added.size()) m_edits.added.erase(m_edits.added.begin() + long(n));
    }
    if (m_vm) {
        m_vm->unref(e->second.onEnter);
        m_vm->unref(e->second.onLeave);
        m_vm->unref(e->second.inside);
    }
    m_set.remove(id);
    m_entries.erase(e);
    return true;
}

std::string ScriptZones::sourceOf(int id) const {
    const auto it = m_entries.find(id);
    return it == m_entries.end() ? std::string() : it->second.source;
}

uint64_t ScriptZones::entered(int id) const {
    const auto it = m_entries.find(id);
    return it == m_entries.end() ? 0 : it->second.entered;
}

void ScriptZones::tracked(ScriptVM& vm, std::vector<ZoneSubject>& out) {
    for (const Tracked& t : m_tracked) {
        glm::vec3 pos{ 0.0f };
        bool ok = false;
        vm.callRefResults(t.ref, t.source, {}, 1, [&](lua_State* L) {
            if (lua_istable(L, -1) || lua_isuserdata(L, -1)) {
                pos = ScriptVM::toVec3(L, -1);
                ok = true;
            }
        });
        if (ok) out.push_back({ t.kind, t.id, pos });
    }
}

void ScriptZones::release(const std::string& source) {
    for (auto it = m_tracked.begin(); it != m_tracked.end();) {
        if (it->source == source) {
            if (m_vm) m_vm->unref(it->ref);
            it = m_tracked.erase(it);
        } else {
            ++it;
        }
    }
    for (auto it = m_entries.begin(); it != m_entries.end();) {
        if (!source.empty() && it->second.source == source) {
            if (m_vm) {
                m_vm->unref(it->second.onEnter);
                m_vm->unref(it->second.onLeave);
                m_vm->unref(it->second.inside);
            }
            m_set.remove(it->first);
            it = m_entries.erase(it);
        } else {
            ++it;
        }
    }
}

void ScriptZones::update(float dt, ScriptVM& vm, std::span<const ZoneSubject> subjects) {
    if (m_set.size() == 0) return;
    const std::vector<ZoneEvent> events = m_set.update(subjects);
    for (const ZoneEvent& e : events) {
        const auto it = m_entries.find(e.zone);
        const ZoneDesc* d = m_set.get(e.zone);
        if (it == m_entries.end() || !d) continue; // a zone a callback removed
        const std::string name = d->name;
        const std::string source = it->second.source;
        const int zone = e.zone;
        if (e.type != ZoneEvent::Type::Stay && onEvent) onEvent(zone, name, e.type, e.kind, e.id);
        auto who = [&](lua_State* L) {
            pushWho(L, zone, name, e.kind, e.id);
            return 1;
        };
        if (e.type == ZoneEvent::Type::Enter) {
            ++it->second.entered;
            if (it->second.onEnter) vm.callRef(it->second.onEnter, source, who);
            vm.callHookWith("ZoneEnter", who);
        } else if (e.type == ZoneEvent::Type::Leave) {
            if (it->second.onLeave) vm.callRef(it->second.onLeave, source, who);
            vm.callHookWith("ZoneLeave", who);
        } else if (it->second.inside) {
            vm.callRef(it->second.inside, source, [&](lua_State* L) {
                pushWho(L, zone, name, e.kind, e.id);
                lua_pushnumber(L, double(dt));
                return 2;
            });
        }
    }
}

void ScriptZones::bind(ScriptVM& vm) {
    m_vm = &vm;
    // zone.add{ name, shape, pos, size, radius, height, yaw, who, onEnter, onLeave, inside } -> id
    vm.registerFunction("zone", "add", [this, &vm](lua_State* L) {
        luaL_checktype(L, 1, LUA_TTABLE);
        ZoneDesc z;
        readFields(L, 1, z);
        m_edits.apply(z);
        const int id = m_set.add(z);
        if (!id) {
            lua_pushnil(L);
            lua_pushstring(L, "there are too many zones");
            return 2;
        }
        Entry e;
        e.source = vm.currentSource();
        auto fn = [&](const char* key) {
            lua_getfield(L, 1, key);
            const int ref = lua_isfunction(L, -1) ? vm.ref(L, lua_gettop(L)) : 0;
            lua_pop(L, 1);
            return ref;
        };
        e.onEnter = fn("onEnter");
        e.onLeave = fn("onLeave");
        e.inside = fn("inside");
        m_entries[id] = std::move(e);
        lua_pushinteger(L, id);
        return 1;
    });
    // zone.set(id, { pos = ..., size = ... }): changes what the table names, keeps the rest.
    vm.registerFunction("zone", "set", [this](lua_State* L) {
        const int id = int(luaL_checkinteger(L, 1));
        luaL_checktype(L, 2, LUA_TTABLE);
        const ZoneDesc* d = m_set.get(id);
        if (!d) khy::luaError(L, "zone.set: no zone %d", id);
        ZoneDesc next = *d;
        readFields(L, 2, next);
        m_set.set(id, next);
        return 0;
    });
    vm.registerFunction("zone", "remove", [this](lua_State* L) {
        const int id = int(luaL_checkinteger(L, 1));
        const auto it = m_entries.find(id);
        if (it == m_entries.end() || it->second.source != m_vm->currentSource()) khy::luaError(L, "zone.remove: not a zone this script made");
        removeZone(id);
        return 0;
    });
    vm.registerFunction("zone", "find", [this](lua_State* L) {
        const int id = m_set.find(luaL_checkstring(L, 1));
        if (id) lua_pushinteger(L, id);
        else lua_pushnil(L);
        return 1;
    });
    vm.registerFunction("zone", "list", [this](lua_State* L) {
        const std::vector<int> ids = m_set.ids();
        lua_createtable(L, int(ids.size()), 0);
        for (size_t i = 0; i < ids.size(); ++i) {
            lua_pushinteger(L, ids[i]);
            lua_rawseti(L, -2, lua_Integer(i) + 1);
        }
        return 1;
    });
    // zone.inside(id) -> { {kind = "player", id = 1}, ... }
    vm.registerFunction("zone", "inside", [this](lua_State* L) {
        const int id = int(luaL_checkinteger(L, 1));
        const auto in = m_set.inside(id);
        lua_createtable(L, int(in.size()), 0);
        for (size_t i = 0; i < in.size(); ++i) {
            pushWho(L, id, m_set.get(id) ? m_set.get(id)->name : std::string(), in[i].first, in[i].second);
            lua_rawseti(L, -2, lua_Integer(i) + 1);
        }
        return 1;
    });
    // zone.track(kind, id, function() return position end): a thing of your own the zones should watch
    // ("player" for the player of a Lua-only game). Asked every frame; zone.untrack stops.
    vm.registerFunction("zone", "track", [this, &vm](lua_State* L) {
        const std::string kind = luaL_checkstring(L, 1);
        const uint32_t id = uint32_t(luaL_checkinteger(L, 2));
        luaL_checktype(L, 3, LUA_TFUNCTION);
        if (kind.empty()) khy::luaError(L, "zone.track: kind is empty");
        for (Tracked& t : m_tracked)
            if (t.kind == kind && t.id == id) {
                vm.unref(t.ref);
                t.ref = vm.ref(L, 3);
                t.source = vm.currentSource();
                return 0;
            }
        if (m_tracked.size() >= 1024) khy::luaError(L, "zone.track: too many things are tracked (1024)");
        m_tracked.push_back({ kind, id, vm.currentSource(), vm.ref(L, 3) });
        return 0;
    });
    vm.registerFunction("zone", "untrack", [this, &vm](lua_State* L) {
        const std::string kind = luaL_checkstring(L, 1);
        const uint32_t id = uint32_t(luaL_checkinteger(L, 2));
        for (auto it = m_tracked.begin(); it != m_tracked.end(); ++it)
            if (it->kind == kind && it->id == id) {
                vm.unref(it->ref);
                m_tracked.erase(it);
                break;
            }
        return 0;
    });
    vm.registerFunction("zone", "count", [this](lua_State* L) {
        lua_pushinteger(L, lua_Integer(m_set.insideCount(int(luaL_checkinteger(L, 1)))));
        return 1;
    });
    // zone.has(id, kind, thingId)
    vm.registerFunction("zone", "has", [this](lua_State* L) {
        lua_pushboolean(L, m_set.isInside(int(luaL_checkinteger(L, 1)), luaL_checkstring(L, 2), uint32_t(luaL_optinteger(L, 3, 1))));
        return 1;
    });
}

} // namespace khy
