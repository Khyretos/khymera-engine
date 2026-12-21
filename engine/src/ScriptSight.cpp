#include "khy/ScriptSight.h"

#include "khy/ScriptVM.h"

#include "khy/LuaAux.h"
#include <lua.h>

#include <chrono>
#include <cmath>

namespace khy {

namespace {
constexpr size_t kMaxWatched = 4096;
constexpr size_t kMaxCopies = 16; // a body and what it carries
// The script's own key: its name, then the key it gave (a number or a string).
std::string keyOf(ScriptVM& vm, lua_State* L, int index) {
    std::string key = vm.currentSource() + '\n' + luaL_tolstring(L, index, nullptr);
    lua_pop(L, 1);
    return key;
}
// Pushes whether `key` is hidden and how much of it shows.
int pushState(lua_State* L, const ai::Sightlines& lines, const std::string& key) {
    lua_pushboolean(L, lines.hidden(key));
    lua_pushnumber(L, lua_Number(lines.opacity(key)));
    return 2;
}
} // namespace

void ScriptSight::bind(ScriptVM& vm) {
    m_vm = &vm;
    // sight.setup{on, raysPerSecond, every, margin, eye, range, cone, near, fade, hidden, heights}: the tunables (G597).
    // Off until a game turns it on; fields left out keep what they were.
    vm.registerFunction("sight", "setup", [this, &vm](lua_State* L) {
        luaL_checktype(L, 1, LUA_TTABLE);
        ai::Sightlines::Settings s = m_lines.settings();
        s.on = ScriptVM::fieldBool(L, 1, "on", s.on);
        s.raysPerSecond = ScriptVM::fieldNumber(L, 1, "raysPerSecond", s.raysPerSecond);
        s.every = ScriptVM::fieldNumber(L, 1, "every", s.every);
        s.margin = ScriptVM::fieldNumber(L, 1, "margin", s.margin);
        s.eye = ScriptVM::fieldNumber(L, 1, "eye", s.eye);
        s.range = ScriptVM::fieldNumber(L, 1, "range", s.range);
        s.coneDegrees = ScriptVM::fieldNumber(L, 1, "cone", s.coneDegrees);
        s.near = ScriptVM::fieldNumber(L, 1, "near", s.near);
        s.fade = ScriptVM::fieldNumber(L, 1, "fade", s.fade);
        s.hiddenOpacity = ScriptVM::fieldNumber(L, 1, "hidden", s.hiddenOpacity);
        if (lua_getfield(L, 1, "heights") == LUA_TTABLE)
            for (int i = 0; i < int(s.heights.size()); ++i) {
                lua_rawgeti(L, -1, i + 1);
                if (lua_isnumber(L, -1)) s.heights[size_t(i)] = float(lua_tonumber(L, -1));
                lua_pop(L, 1);
            }
        lua_pop(L, 1);
        m_lines.setSettings(s);
        m_owner = vm.currentSource();
        return 0;
    });
    // sight.viewer(feet, facing [, look]): who sees this frame (the player's character: its feet, where its body faces,
    // where the camera looks). sight.viewer(false): nobody (split screen, a menu, dead): everything is shown.
    vm.registerFunction("sight", "viewer", [this, &vm](lua_State* L) {
        if (lua_isnoneornil(L, 1) || (lua_isboolean(L, 1) && !lua_toboolean(L, 1))) {
            m_lines.clearViewer();
            return 0;
        }
        ai::Sightlines::Viewer v;
        v.feet = ScriptVM::toVec3(L, 1);
        if (lua_istable(L, 2)) v.facing = ScriptVM::toVec3(L, 2);
        if (lua_istable(L, 3)) v.look = ScriptVM::toVec3(L, 3);
        if (!std::isfinite(v.feet.x + v.feet.y + v.feet.z)) return luaL_error(L, "sight.viewer: the feet are not a place");
        m_lines.setViewer(v);
        m_owner = vm.currentSource();
        return 0;
    });
    // sight.watch(key, feet [, instance | {instances}]) -> hidden, opacity: hide `key` (a foe) while the viewer can't see
    // it. Call it each frame with where its feet are; with its model copies (its body and what it carries, G620) the
    // engine fades them together. Not watched for a second: shown and forgotten. One key per script (a number or a string).
    vm.registerFunction("sight", "watch", [this, &vm](lua_State* L) {
        luaL_checkany(L, 1);
        const std::string key = keyOf(vm, L, 1);
        const glm::vec3 feet = ScriptVM::toVec3(L, 2);
        // its copies: one id, or a list (its body and what it carries, G620)
        uint32_t insts[kMaxCopies];
        size_t count = 0;
        if (lua_isinteger(L, 3)) {
            insts[count++] = uint32_t(lua_tointeger(L, 3));
        } else if (lua_istable(L, 3)) {
            const lua_Integer n = luaL_len(L, 3);
            if (n > lua_Integer(kMaxCopies)) return luaL_error(L, "sight.watch: at most %d copies a thing", int(kMaxCopies));
            for (lua_Integer i = 1; i <= n; ++i) {
                lua_rawgeti(L, 3, i);
                if (lua_isinteger(L, -1)) insts[count++] = uint32_t(lua_tointeger(L, -1));
                lua_pop(L, 1);
            }
        } else if (!lua_isnoneornil(L, 3)) {
            return luaL_error(L, "sight.watch: the copies are a model id or a list of them");
        }
        if (m_lines.watched() >= kMaxWatched && !m_lines.contains(key))
            return luaL_error(L, "sight.watch: %d things watched; forget some (sight.forget)", int(kMaxWatched));
        m_lines.watch(key, feet, insts, count, vm.now());
        return pushState(L, m_lines, key);
    });
    // sight.forget(key): stop watching it; its copy is shown again.
    vm.registerFunction("sight", "forget", [this, &vm](lua_State* L) {
        luaL_checkany(L, 1);
        m_lines.forget(keyOf(vm, L, 1));
        applyChanges();
        return 0;
    });
    // sight.hidden(key) -> hidden, opacity: whether the viewer can't see it now, and how much of it shows.
    vm.registerFunction("sight", "hidden", [this, &vm](lua_State* L) {
        luaL_checkany(L, 1);
        return pushState(L, m_lines, keyOf(vm, L, 1));
    });
    // sight.stats() -> {on, watched, rays, checks, raysPerSecond, ms}: what it costs (rays and ms over the last second).
    vm.registerFunction("sight", "stats", [this](lua_State* L) {
        lua_createtable(L, 0, 6);
        lua_pushboolean(L, m_lines.settings().on);
        lua_setfield(L, -2, "on");
        lua_pushinteger(L, lua_Integer(m_lines.watched()));
        lua_setfield(L, -2, "watched");
        lua_pushinteger(L, lua_Integer(m_lines.rays()));
        lua_setfield(L, -2, "rays");
        lua_pushinteger(L, lua_Integer(m_lines.checks()));
        lua_setfield(L, -2, "checks");
        lua_pushinteger(L, lua_Integer(m_raysLast));
        lua_setfield(L, -2, "raysPerSecond");
        lua_pushnumber(L, lua_Number(m_msLast));
        lua_setfield(L, -2, "ms");
        return 1;
    });
}

void ScriptSight::applyChanges() {
    if (m_opacity)
        for (const ai::Sightlines::Change& c : m_lines.changes()) m_opacity(c.instance, c.opacity);
    m_lines.clearChanges();
}

void ScriptSight::update(float dt) {
    if (m_lines.watched() == 0 && m_lines.changes().empty()) return;
    const auto t0 = std::chrono::steady_clock::now();
    const double now = m_vm ? m_vm->now() : 0.0;
    m_lines.update(dt, now, m_ray);
    applyChanges();
    m_msNow += std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count();
    if (m_windowStart < 0.0 || now < m_windowStart) { m_windowStart = now; m_raysAtWindow = m_lines.rays(); m_msNow = 0.0; }
    if (now - m_windowStart >= 1.0) {
        m_raysLast = m_lines.rays() - m_raysAtWindow;
        m_msLast = m_msNow;
        m_windowStart = now;
        m_raysAtWindow = m_lines.rays();
        m_msNow = 0.0;
    }
}

void ScriptSight::release(const std::string& source) {
    m_lines.forgetPrefix(source + '\n');
    if (!m_owner.empty() && source == m_owner) {
        ai::Sightlines::Settings s = m_lines.settings();
        s.on = false;
        m_lines.setSettings(s);
        m_lines.clearViewer();
        m_owner.clear();
    }
    applyChanges();
}

} // namespace khy
