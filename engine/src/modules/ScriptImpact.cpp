// impact.*: how a hit feels (khy/ImpactFeedback.h, docs/IMPACT.md): shake by force, hit-stop, speed lines, a flash,
// particles and a sound from one call per hit, tuned per kind of hit by each game.
#include "khy/Accessibility.h"
#include "khy/Application.h"
#include "khy/LuaAux.h"
#include "khy/modules/ScriptModule.h"
#include "khy/modules/UiModule.h"

#include <lua.h>
#include <lauxlib.h>

#include <algorithm>
#include <cmath>
#include <string>

namespace khy {

namespace {
constexpr int kLines = 28; // speed lines round the screen

// fn(tbl.name)(...) with the arguments pushed by push; errors are logged, not thrown (a missing fx or sound is fine).
template <class Push>
void callLua(lua_State* L, const char* table, const char* name, int args, Push push) {
    lua_getglobal(L, table);
    if (!lua_istable(L, -1)) { lua_pop(L, 1); return; }
    lua_getfield(L, -1, name);
    lua_remove(L, -2);
    if (!lua_isfunction(L, -1)) { lua_pop(L, 1); return; }
    push();
    if (lua_pcall(L, args, 0, 0) != 0) lua_pop(L, 1);
}

void readKind(lua_State* L, int t, ImpactFeedback::Kind& k) {
    k.shake = ScriptVM::fieldNumber(L, t, "shake", k.shake);
    k.shakeSeconds = ScriptVM::fieldNumber(L, t, "shake_seconds", k.shakeSeconds);
    k.hitStop = ScriptVM::fieldNumber(L, t, "hit_stop", k.hitStop);
    k.hitStopScale = ScriptVM::fieldNumber(L, t, "hit_stop_speed", k.hitStopScale);
    k.hitStopFrom = ScriptVM::fieldNumber(L, t, "hit_stop_from", k.hitStopFrom);
    k.lines = ScriptVM::fieldNumber(L, t, "lines", k.lines);
    k.linesSeconds = ScriptVM::fieldNumber(L, t, "lines_seconds", k.linesSeconds);
    k.flash = ScriptVM::fieldNumber(L, t, "flash", k.flash);
    k.flashRange = ScriptVM::fieldNumber(L, t, "flash_range", k.flashRange);
    lua_getfield(L, t, "fx");
    if (lua_isstring(L, -1)) k.fx = lua_tostring(L, -1); else if (lua_isboolean(L, -1) && !lua_toboolean(L, -1)) k.fx.clear();
    lua_pop(L, 1);
    lua_getfield(L, t, "sound");
    if (lua_isstring(L, -1)) k.sound = lua_tostring(L, -1); else if (lua_isboolean(L, -1) && !lua_toboolean(L, -1)) k.sound.clear();
    lua_pop(L, 1);
    if (k.shake < 0.0f || k.shake > 1.0f) khy::luaError(L, "impact.define: shake %f is outside 0..1", static_cast<double>(k.shake));
    if (k.hitStop < 0.0f || k.hitStop > 0.5f) khy::luaError(L, "impact.define: hit_stop %f is outside 0..0.5 seconds", static_cast<double>(k.hitStop));
    if (k.lines < 0.0f || k.lines > 1.0f) khy::luaError(L, "impact.define: lines %f is outside 0..1", static_cast<double>(k.lines));
}

void pushKind(lua_State* L, const ImpactFeedback::Kind& k) {
    lua_newtable(L);
    auto num = [L](const char* n, float v) { lua_pushnumber(L, v); lua_setfield(L, -2, n); };
    num("shake", k.shake); num("shake_seconds", k.shakeSeconds); num("hit_stop", k.hitStop); num("hit_stop_speed", k.hitStopScale);
    num("hit_stop_from", k.hitStopFrom); num("lines", k.lines); num("lines_seconds", k.linesSeconds); num("flash", k.flash);
    num("flash_range", k.flashRange);
    lua_pushstring(L, k.fx.c_str()); lua_setfield(L, -2, "fx");
    lua_pushstring(L, k.sound.c_str()); lua_setfield(L, -2, "sound");
}
} // namespace

void ScriptModule::impactLines(float strength, float seconds) {
    if (strength <= 0.0f || seconds <= 0.0f || Accessibility::get().reduceMotion()) return;
    if (strength >= m_linesStrength * (m_linesSeconds > 0.0f ? m_linesLeft / m_linesSeconds : 0.0f)) {
        m_linesStrength = std::min(1.0f, strength);
        m_linesSeconds = m_linesLeft = seconds;
    }
}

void ScriptModule::updateImpact(float dt) {
    // dt is game time; the hit-stop and the lines run on real time.
    const float scale = m_app ? m_app->timeScale() : 1.0f;
    const float real = scale > 0.0f ? dt / scale : dt;
    if (m_hitStopLeft > 0.0f) {
        m_hitStopLeft -= real;
        if (m_hitStopLeft <= 0.0f) {
            m_hitStopLeft = 0.0f;
            if (m_app && std::abs(m_app->timeScale() - m_hitStopSpeed) < 1e-4f) m_app->setTimeScale(m_hitStopRestore);
        }
    }
    if (m_linesLeft <= 0.0f && !m_linesShown) return;
    auto* ui = m_app ? m_app->getModule<UiModule>() : nullptr;
    if (!ui) return;
    if (!m_linesDoc) {
        // Lines from the screen's edges toward the middle, each a thin bar turned about the middle (the middle stays clear).
        std::string rml = R"(<rml><head><style>
  body { width: 100%; height: 100%; pointer-events: none; }
  div { display: block; }
  .l { position: absolute; left: 50%; top: 50%; width: 60%; height: 4dp; background-color: #ffffff; transform-origin: 0% 50%; }
</style></head><body>)";
        for (int i = 0; i < kLines; ++i) {
            // uneven angles and lengths, so it reads as motion and not as a sun
            const float a = 360.0f * (static_cast<float>(i) + 0.37f * std::sin(static_cast<float>(i) * 2.3f)) / kLines;
            const float in = 34.0f + 10.0f * (0.5f + 0.5f * std::sin(static_cast<float>(i) * 5.1f));
            rml += "<div class=\"l\" id=\"l" + std::to_string(i) + "\" style=\"transform: rotate(" + std::to_string(a) + "deg) translateX(" +
                   std::to_string(in) + "%);\"></div>";
        }
        rml += "</body></rml>";
        m_linesDoc = ui->loadText(rml, "impact-lines.rml");
        if (!m_linesDoc) return;
    }
    if (m_linesLeft > 0.0f) m_linesLeft = std::max(0.0f, m_linesLeft - real);
    const float k = m_linesSeconds > 0.0f ? m_linesLeft / m_linesSeconds : 0.0f;
    const float alpha = m_linesStrength * k * k * 0.85f; // in at once, out fast
    if (alpha <= 0.01f) {
        m_linesDoc.hide();
        m_linesShown = false;
        return;
    }
    for (int i = 0; i < kLines; ++i)
        if (ui::Element e = m_linesDoc.find("l" + std::to_string(i))) {
            // each line flickers a little, as drawn ones do
            const float a = alpha * (0.6f + 0.4f * std::abs(std::sin(static_cast<float>(i) * 1.7f + m_linesLeft * 40.0f)));
            e.setProperty("opacity", std::to_string(a));
        }
    m_linesDoc.show();
    m_linesDoc.toFront();
    m_linesShown = true;
}

void ScriptModule::bindImpact() {
    ScriptVM& vm = *m_vm;
    // impact.hit{at, normal, force = 0..1, kind = "blunt"} -> the shake, hit-stop, lines, flash, fx and sound of that hit.
    vm.registerFunction("impact", "hit", [this](lua_State* L) {
        luaL_checktype(L, 1, LUA_TTABLE);
        const glm::vec3 at = ScriptVM::fieldVec3(L, 1, "at", glm::vec3(0.0f));
        const glm::vec3 normal = ScriptVM::fieldVec3(L, 1, "normal", glm::vec3(0.0f, 1.0f, 0.0f));
        const float force = ScriptVM::fieldNumber(L, 1, "force", 0.5f);
        lua_getfield(L, 1, "kind");
        const std::string kind = lua_isstring(L, -1) ? lua_tostring(L, -1) : "blunt";
        lua_pop(L, 1);
        lua_getfield(L, 1, "fx");
        const bool fxOn = !(lua_isboolean(L, -1) && !lua_toboolean(L, -1));
        lua_pop(L, 1);
        lua_getfield(L, 1, "sound");
        const bool soundOn = !(lua_isboolean(L, -1) && !lua_toboolean(L, -1));
        lua_pop(L, 1);
        const ImpactFeedback::Result r = m_impact.hit(kind, force);
        if (r.shake > 0.0f) m_director.shake(r.shake, r.shakeSeconds);
        if (r.hitStop > 0.0f && m_app) {
            // a stop already running is only made longer; the speed to go back to is the one before the first
            if (m_hitStopLeft <= 0.0f) m_hitStopRestore = m_app->timeScale();
            m_hitStopSpeed = std::min(r.hitStopScale, m_hitStopRestore);
            m_hitStopLeft = std::max(m_hitStopLeft, r.hitStop);
            m_app->setTimeScale(m_hitStopSpeed);
        }
        impactLines(r.lines, r.linesSeconds);
        if (fxOn && !r.fx.empty())
            callLua(L, "fx", "play", 3, [&] {
                lua_pushstring(L, r.fx.c_str());
                ScriptVM::pushVec3(L, at);
                lua_newtable(L);
                ScriptVM::pushVec3(L, normal);
                lua_setfield(L, -2, "normal");
                lua_pushnumber(L, r.fxScale);
                lua_setfield(L, -2, "scale");
            });
        if (soundOn && !r.sound.empty())
            callLua(L, "audio", "event", 2, [&] {
                lua_pushstring(L, r.sound.c_str());
                lua_newtable(L);
                ScriptVM::pushVec3(L, at);
                lua_setfield(L, -2, "pos");
                lua_pushnumber(L, std::clamp(force, 0.0f, 1.0f));
                lua_setfield(L, -2, "intensity");
            });
        if (r.flash > 0.0f)
            callLua(L, "light", "flash", 1, [&] {
                lua_newtable(L);
                ScriptVM::pushVec3(L, at + normal * 0.3f);
                lua_setfield(L, -2, "pos");
                lua_pushnumber(L, r.flash);
                lua_setfield(L, -2, "intensity");
                lua_pushnumber(L, r.flashRange);
                lua_setfield(L, -2, "range");
                lua_pushnumber(L, 0.15);
                lua_setfield(L, -2, "seconds");
            });
        lua_newtable(L); // what it did, for tests and tuning
        lua_pushnumber(L, r.shake); lua_setfield(L, -2, "shake");
        lua_pushnumber(L, r.hitStop); lua_setfield(L, -2, "hit_stop");
        lua_pushnumber(L, r.lines); lua_setfield(L, -2, "lines");
        lua_pushnumber(L, r.flash); lua_setfield(L, -2, "flash");
        return 1;
    });
    // impact.define(kind, {shake, shake_seconds, hit_stop, hit_stop_speed, hit_stop_from, lines, lines_seconds, flash,
    // flash_range, fx, sound}): changes (or adds) a kind of hit; fields left out keep their value.
    vm.registerFunction("impact", "define", [this](lua_State* L) {
        const std::string name = luaL_checkstring(L, 1);
        luaL_checktype(L, 2, LUA_TTABLE);
        ImpactFeedback::Kind k = m_impact.kinds.count(name) ? m_impact.kinds[name] : m_impact.kind("blunt");
        readKind(L, 2, k);
        m_impact.kinds[name] = k;
        return 0;
    });
    // impact.get(kind) -> its fields (nil for an unknown kind); impact.kinds() -> the names.
    vm.registerFunction("impact", "get", [this](lua_State* L) {
        const std::string name = luaL_checkstring(L, 1);
        auto it = m_impact.kinds.find(name);
        if (it == m_impact.kinds.end()) { lua_pushnil(L); return 1; }
        pushKind(L, it->second);
        return 1;
    });
    vm.registerFunction("impact", "kinds", [this](lua_State* L) {
        lua_newtable(L);
        int i = 1;
        for (const auto& [n, k] : m_impact.kinds) { lua_pushstring(L, n.c_str()); lua_rawseti(L, -2, i++); }
        return 1;
    });
    // impact.scale{shake, hit_stop, lines, flash, fx} (each 0..2, x every kind) -> the scales now. For a game's own
    // "screen shake" setting; the player's Reduce motion already turns shake and lines off.
    vm.registerFunction("impact", "scale", [this](lua_State* L) {
        ImpactFeedback::Scales& s = m_impact.scales;
        if (lua_istable(L, 1)) {
            auto rd = [L](const char* n, float& v) {
                v = ScriptVM::fieldNumber(L, 1, n, v);
                if (v < 0.0f || v > 2.0f) khy::luaError(L, "impact.scale: %s %f is outside 0..2", n, static_cast<double>(v));
            };
            rd("shake", s.shake); rd("hit_stop", s.hitStop); rd("lines", s.lines); rd("flash", s.flash); rd("fx", s.fx);
        }
        lua_newtable(L);
        lua_pushnumber(L, s.shake); lua_setfield(L, -2, "shake");
        lua_pushnumber(L, s.hitStop); lua_setfield(L, -2, "hit_stop");
        lua_pushnumber(L, s.lines); lua_setfield(L, -2, "lines");
        lua_pushnumber(L, s.flash); lua_setfield(L, -2, "flash");
        lua_pushnumber(L, s.fx); lua_setfield(L, -2, "fx");
        return 1;
    });
    // impact.lines(strength 0..1, seconds = 0.25): speed lines on their own (a throw, a dash, a slide).
    vm.registerFunction("impact", "lines", [this](lua_State* L) {
        const float strength = static_cast<float>(luaL_checknumber(L, 1));
        const float seconds = static_cast<float>(luaL_optnumber(L, 2, 0.25));
        impactLines(std::clamp(strength, 0.0f, 1.0f) * m_impact.scales.lines, std::clamp(seconds, 0.0f, 5.0f));
        return 0;
    });
}

} // namespace khy
