#include "khy/ScriptDormancy.h"

#include "khy/LuaAux.h"
#include "khy/ScriptVM.h"

#include <lua.h>

#include <algorithm>

namespace khy {

void ScriptDormancy::bind(ScriptVM& vm) {
    m_vm = &vm;
    // dormancy.add{pos, radius, awake, wake = function(id), sleep = function(id, changed)} -> id
    vm.registerFunction("dormancy", "add", [this, &vm](lua_State* L) {
        luaL_checktype(L, 1, LUA_TTABLE);
        const glm::vec3 pos = ScriptVM::fieldVec3(L, 1, "pos", glm::vec3(0.0f));
        const float radius = ScriptVM::fieldNumber(L, 1, "radius", 5.0f);
        if (!(radius >= 0.0f && radius <= 1000.0f)) khy::luaError(L, "dormancy.add: radius is 0 to 1000 m");
        lua_getfield(L, 1, "awake");
        const bool awake = lua_toboolean(L, -1) != 0;
        lua_pop(L, 1);
        const int id = m_dormancy.add(pos, radius, awake);
        Entry e;
        e.source = vm.currentSource();
        auto fn = [&](const char* key) {
            lua_getfield(L, 1, key);
            const int ref = lua_isfunction(L, -1) ? vm.ref(L, lua_gettop(L)) : 0;
            lua_pop(L, 1);
            return ref;
        };
        e.onWake = fn("wake");
        e.onSleep = fn("sleep");
        m_entries[id] = std::move(e);
        lua_pushinteger(L, id);
        return 1;
    });
    auto known = [this](lua_State* L, const char* what) {
        const int id = static_cast<int>(luaL_checkinteger(L, 1));
        if (!m_entries.count(id)) khy::luaError(L, "%s: no building %d", what, id);
        return id;
    };
    vm.registerFunction("dormancy", "remove", [this, known](lua_State* L) {
        const int id = known(L, "dormancy.remove");
        auto it = m_entries.find(id);
        m_vm->unref(it->second.onWake);
        m_vm->unref(it->second.onSleep);
        m_entries.erase(it);
        m_dormancy.remove(id);
        return 0;
    });
    // dormancy.touch(id): a blow or a blast on it wakes it at the next frame, whoever is near.
    vm.registerFunction("dormancy", "touch", [this, known](lua_State* L) {
        m_dormancy.touch(known(L, "dormancy.touch"));
        return 0;
    });
    // dormancy.touchAt(pos, radius) -> how many: touches every building whose circle the point is in or near (a blast's reach).
    vm.registerFunction("dormancy", "touchAt", [this](lua_State* L) {
        const glm::vec3 at = ScriptVM::toVec3(L, 1);
        const float reach = static_cast<float>(luaL_optnumber(L, 2, 0.0));
        int n = 0;
        for (const auto& [id, e] : m_entries)
            if (m_dormancy.near(id, at, reach)) { m_dormancy.touch(id); ++n; }
        lua_pushinteger(L, n);
        return 1;
    });
    vm.registerFunction("dormancy", "changed", [this, known](lua_State* L) {
        m_dormancy.markChanged(known(L, "dormancy.changed"));
        return 0;
    });
    vm.registerFunction("dormancy", "rest", [this, known](lua_State* L) {
        const int id = known(L, "dormancy.rest");
        m_dormancy.setAtRest(id, lua_toboolean(L, 2) != 0);
        return 0;
    });
    vm.registerFunction("dormancy", "state", [this, known](lua_State* L) {
        lua_pushstring(L, m_dormancy.state(known(L, "dormancy.state")) == Dormancy::State::Awake ? "awake" : "dormant");
        return 1;
    });
    // dormancy.counts() -> awake, dormant
    vm.registerFunction("dormancy", "counts", [this](lua_State* L) {
        lua_pushinteger(L, static_cast<lua_Integer>(m_dormancy.awakeCount()));
        lua_pushinteger(L, static_cast<lua_Integer>(m_dormancy.dormantCount()));
        return 2;
    });
    // dormancy.config{wake, sleep, settle, sleepsPerFrame}: distances (m, from a building's edge), seconds and the most buildings put
    // to sleep in one frame (1; 0 = no limit); given values replace the settings.
    vm.registerFunction("dormancy", "config", [this](lua_State* L) {
        luaL_checktype(L, 1, LUA_TTABLE);
        Dormancy::Config c = m_dormancy.config();
        c.wakeDistance = ScriptVM::fieldNumber(L, 1, "wake", c.wakeDistance);
        c.sleepDistance = ScriptVM::fieldNumber(L, 1, "sleep", c.sleepDistance);
        c.settleSeconds = ScriptVM::fieldNumber(L, 1, "settle", c.settleSeconds);
        c.sleepsPerStep = static_cast<int>(ScriptVM::fieldNumber(L, 1, "sleepsPerFrame", static_cast<float>(c.sleepsPerStep)));
        if (!(c.wakeDistance >= 0.0f && c.wakeDistance <= 1000.0f && c.sleepDistance <= 1000.0f && c.settleSeconds >= 0.0f && c.settleSeconds <= 600.0f &&
              c.sleepsPerStep >= 0 && c.sleepsPerStep <= 1000))
            khy::luaError(L, "dormancy.config: wake and sleep are 0 to 1000 m, settle is 0 to 600 s, sleepsPerFrame 0 (no limit) to 1000");
        m_dormancy.setConfig(c);
        return 0;
    });
}

void ScriptDormancy::update(float dt, ScriptVM& vm, std::span<const glm::vec3> viewers) {
    if (m_entries.empty()) return;
    for (const Dormancy::Event& ev : m_dormancy.update(viewers, dt)) {
        auto it = m_entries.find(ev.id);
        if (it == m_entries.end()) continue;
        const int ref = ev.change == Dormancy::Change::Wake ? it->second.onWake : it->second.onSleep;
        if (!ref) continue;
        const std::string source = it->second.source;
        vm.callRef(ref, source, [&](lua_State* L) {
            lua_pushinteger(L, ev.id);
            if (ev.change == Dormancy::Change::Sleep) {
                lua_pushboolean(L, ev.changed ? 1 : 0);
                return 2;
            }
            return 1;
        });
    }
}

void ScriptDormancy::release(const std::string& source) {
    for (auto it = m_entries.begin(); it != m_entries.end();) {
        if (it->second.source == source) {
            if (m_vm) {
                m_vm->unref(it->second.onWake);
                m_vm->unref(it->second.onSleep);
            }
            m_dormancy.remove(it->first);
            it = m_entries.erase(it);
        } else {
            ++it;
        }
    }
}

} // namespace khy
