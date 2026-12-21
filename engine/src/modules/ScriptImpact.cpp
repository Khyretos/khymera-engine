// impact.*: how a hit feels (khy/ImpactFeedback.h, docs/IMPACT.md): shake by force, hit-stop, speed lines, a flash,
// particles and a sound from one call per hit, tuned per kind of hit by each game.
#include "khy/Text.h"
#include "khy/Accessibility.h"
#include "khy/Application.h"
#include "khy/LuaAux.h"
#include "khy/modules/ScriptModule.h"
#include "khy/modules/UiModule.h"

#include <lua.h>

#include <algorithm>
#include <cmath>
#include <string>
#include <vector>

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
    k.kick = ScriptVM::fieldNumber(L, t, "kick", k.kick);
    k.kickSeconds = ScriptVM::fieldNumber(L, t, "kick_seconds", k.kickSeconds);
    k.fovPunch = ScriptVM::fieldNumber(L, t, "fov_punch", k.fovPunch);
    lua_getfield(L, t, "fx");
    if (lua_isstring(L, -1)) k.fx = lua_tostring(L, -1); else if (lua_isboolean(L, -1) && !lua_toboolean(L, -1)) k.fx.clear();
    lua_pop(L, 1);
    lua_getfield(L, t, "sound");
    if (lua_isstring(L, -1)) k.sound = lua_tostring(L, -1); else if (lua_isboolean(L, -1) && !lua_toboolean(L, -1)) k.sound.clear();
    lua_pop(L, 1);
    if (k.shake < 0.0f || k.shake > 1.0f) khy::luaError(L, "impact.define: shake %f is outside 0..1", static_cast<double>(k.shake));
    if (k.hitStop < 0.0f || k.hitStop > 0.5f) khy::luaError(L, "impact.define: hit_stop %f is outside 0..0.5 seconds", static_cast<double>(k.hitStop));
    if (k.lines < 0.0f || k.lines > 1.0f) khy::luaError(L, "impact.define: lines %f is outside 0..1", static_cast<double>(k.lines));
    if (k.kick < 0.0f || k.kick > 15.0f) khy::luaError(L, "impact.define: kick %f is outside 0..15 degrees", static_cast<double>(k.kick));
    if (k.kickSeconds < 0.02f || k.kickSeconds > 2.0f) khy::luaError(L, "impact.define: kick_seconds %f is outside 0.02..2", static_cast<double>(k.kickSeconds));
    if (k.fovPunch < 0.0f || k.fovPunch > 20.0f) khy::luaError(L, "impact.define: fov_punch %f is outside 0..20 degrees", static_cast<double>(k.fovPunch));
}

void pushKind(lua_State* L, const ImpactFeedback::Kind& k) {
    lua_newtable(L);
    auto num = [L](const char* n, float v) { lua_pushnumber(L, double(v)); lua_setfield(L, -2, n); };
    num("shake", k.shake); num("shake_seconds", k.shakeSeconds); num("hit_stop", k.hitStop); num("hit_stop_speed", k.hitStopScale);
    num("hit_stop_from", k.hitStopFrom); num("lines", k.lines); num("lines_seconds", k.linesSeconds); num("flash", k.flash);
    num("flash_range", k.flashRange); num("kick", k.kick); num("kick_seconds", k.kickSeconds); num("fov_punch", k.fovPunch);
    lua_pushstring(L, k.fx.c_str()); lua_setfield(L, -2, "fx");
    lua_pushstring(L, k.sound.c_str()); lua_setfield(L, -2, "sound");
}
} // namespace

namespace {
// The views impact.* draws on now: split screen's (at most ImpactViews::kMax), or 1 for the whole screen.
int viewCount(Application* app) {
    const size_t n = app ? app->views().size() : 0;
    return n > 1 ? static_cast<int>(std::min<size_t>(n, ImpactViews::kMax)) : 1;
}

// The lines page: lines from the edges toward the middle, each a thin bar turned about the middle (the middle stays clear).
std::string linesRml() {
    std::string rml = R"(<rml><head><style>
  body { position: absolute; left: 0%; top: 0%; width: 100%; height: 100%; overflow: hidden; pointer-events: none; }
  div { display: block; }
  .l { position: absolute; left: 50%; top: 50%; width: 60%; height: 4dp; background-color: #ffffff; transform-origin: 0% 50%; }
</style></head><body>)";
    for (int i = 0; i < kLines; ++i) {
        // uneven angles and lengths, so it reads as motion and not as a sun
        const float a = 360.0f * (static_cast<float>(i) + 0.37f * std::sin(static_cast<float>(i) * 2.3f)) / kLines;
        const float in = 34.0f + 10.0f * (0.5f + 0.5f * std::sin(static_cast<float>(i) * 5.1f));
        rml += "<div class=\"l\" id=\"l" + std::to_string(i) + "\" style=\"transform: rotate(" + khy::floatText(double(a)) + "deg) translateX(" +
               khy::floatText(double(in)) + "%);\"></div>";
    }
    return rml + "</body></rml>";
}

std::string percent(float f) { return khy::floatText(double(f * 100.0f)) + "%"; }

// Line i's turn (degrees) and where it starts, as a part of the way from the middle to the view's edge.
float lineAngle(int i) { return 360.0f * (static_cast<float>(i) + 0.37f * std::sin(static_cast<float>(i) * 2.3f)) / kLines; }
float lineStart(int i) { return 0.55f + 0.15f * (0.5f + 0.5f * std::sin(static_cast<float>(i) * 5.1f)); }

// Each line from its start to the edge of a w x h pixel view, so none reaches into a neighbouring view
// (a transformed element is not clipped by overflow).
void fitLines(ui::Document& doc, float w, float h) {
    for (int i = 0; i < kLines; ++i) {
        ui::Element e = doc.find("l" + std::to_string(i));
        if (!e) continue;
        const float a = glm::radians(lineAngle(i));
        const float c = std::abs(std::cos(a)), s = std::abs(std::sin(a));
        const float edge = std::min(c > 1e-4f ? 0.5f * w / c : 1e9f, s > 1e-4f ? 0.5f * h / s : 1e9f);
        const float from = edge * lineStart(i);
        e.setProperty("width", khy::floatText(double(std::max(1.0f, edge - from))) + "px");
        e.setProperty("transform", "rotate(" + khy::floatText(double(lineAngle(i))) + "deg) translateX(" + khy::floatText(double(from)) + "px)");
    }
}

// impact.hit's / impact.lines' `viewer`: a player number or a list of them -> the views it reaches (none given: all).
unsigned viewerMask(lua_State* L, int index) {
    int players[ImpactViews::kMax] = {};
    int n = 0;
    if (lua_isnumber(L, index)) {
        players[n++] = static_cast<int>(lua_tointeger(L, index));
    } else if (lua_istable(L, index)) {
        const int len = static_cast<int>(lua_rawlen(L, index));
        for (int i = 1; i <= len && n < ImpactViews::kMax; ++i) {
            lua_rawgeti(L, index, i);
            if (lua_isnumber(L, -1)) players[n++] = static_cast<int>(lua_tointeger(L, -1));
            lua_pop(L, 1);
        }
    }
    return ImpactViews::mask(players, n);
}
} // namespace

void ScriptModule::shakeViews(float dt) {
    if (!m_app) return;
    std::vector<Application::View>& views = m_app->views();
    if (views.size() < 2) return;
    for (size_t i = 0; i < views.size() && i < m_viewShake.size(); ++i) m_viewShake[i].update(dt, views[i].camera);
}

void ScriptModule::updateImpact(float dt) {
    // dt is game time; the hit-stops and the lines run on real time.
    const float scale = m_app ? m_app->timeScale() : 1.0f;
    const float real = scale > 0.0f ? dt / scale : dt;
    if (m_hitStopLeft > 0.0f) {
        m_hitStopLeft -= real;
        if (m_hitStopLeft <= 0.0f) {
            m_hitStopLeft = 0.0f;
            if (m_app && std::abs(m_app->timeScale() - m_hitStopSpeed) < 1e-4f) m_app->setTimeScale(m_hitStopRestore);
        }
    }
    m_impactViews.tick(real);
    const int count = viewCount(m_app);
    const bool reduce = Accessibility::get().reduceMotion();
    auto* ui = m_app ? m_app->getModule<UiModule>() : nullptr;
    for (int v = 0; v < ImpactViews::kMax; ++v) {
        const size_t vi = static_cast<size_t>(v);
        const float alpha = (v < count && !reduce) ? m_impactViews.linesAlpha(v) : 0.0f;
        if (alpha <= 0.01f) {
            if (m_linesShown[vi]) m_linesDocs[vi].hide();
            m_linesShown[vi] = false;
            continue;
        }
        if (!ui) continue;
        ui::Document& doc = m_linesDocs[vi];
        if (!doc) {
            doc = ui->loadText(linesRml(), "impact-lines-" + std::to_string(v + 1) + ".rml");
            if (!doc) continue;
        }
        // its player's part of the window (split screen), or all of it
        ViewRect r;
        if (count > 1) r = m_app->viewInMain(m_app->views()[vi]); // an extra window's view: beside the main one (G640)
        doc.setProperty("left", percent(r.x));
        doc.setProperty("top", percent(r.y));
        doc.setProperty("width", percent(r.w));
        doc.setProperty("height", percent(r.h));
        const glm::vec2 px = doc.viewSize();
        fitLines(doc, px.x * r.w, px.y * r.h);
        const float left = m_impactViews.views[vi].linesLeft;
        for (int i = 0; i < kLines; ++i)
            if (ui::Element e = doc.find("l" + std::to_string(i))) {
                // each line flickers a little, as drawn ones do
                const float a = alpha * (0.6f + 0.4f * std::abs(std::sin(static_cast<float>(i) * 1.7f + left * 40.0f)));
                e.setProperty("opacity", khy::floatText(double(a)));
            }
        doc.show();
        doc.toFront();
        m_linesShown[vi] = true;
    }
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
        lua_getfield(L, 1, "viewer");
        const unsigned reach = viewerMask(L, -1);
        lua_pop(L, 1);
        const ImpactFeedback::Result r = m_impact.hit(kind, force);
        const int views = viewCount(m_app);
        if (views > 1) {
            // split screen: only the views of the players it names shake, show lines and stop; the others play on
            for (int v = 0; v < views; ++v) {
                if (!(reach & (1u << v))) continue;
                if (r.shake > 0.0f) m_viewShake[static_cast<size_t>(v)].shake(r.shake, r.shakeSeconds);
                if (r.kick > 0.0f || r.fovPunch > 0.0f) m_viewShake[static_cast<size_t>(v)].kick(normal, r.kick, r.kickSeconds, r.fovPunch);
                m_impactViews.stop(v, r.hitStop, r.hitStopScale);
                m_impactViews.lines(v, r.lines, r.linesSeconds);
            }
        } else {
            if (r.shake > 0.0f) m_director.shake(r.shake, r.shakeSeconds);
            // the jolt: away from the face it hit, along its normal (a hammer bouncing off a wall throws the view back)
            if (r.kick > 0.0f || r.fovPunch > 0.0f) m_director.kick(normal, r.kick, r.kickSeconds, r.fovPunch);
            if (r.hitStop > 0.0f && m_app) {
                // a stop already running is only made longer; the speed to go back to is the one before the first
                if (m_hitStopLeft <= 0.0f) m_hitStopRestore = m_app->timeScale();
                m_hitStopSpeed = std::min(r.hitStopScale, m_hitStopRestore);
                m_hitStopLeft = std::max(m_hitStopLeft, r.hitStop);
                m_app->setTimeScale(m_hitStopSpeed);
            }
            m_impactViews.lines(0, r.lines, r.linesSeconds);
        }
        if (fxOn && !r.fx.empty())
            callLua(L, "fx", "play", 3, [&] {
                lua_pushstring(L, r.fx.c_str());
                ScriptVM::pushVec3(L, at);
                lua_newtable(L);
                ScriptVM::pushVec3(L, normal);
                lua_setfield(L, -2, "normal");
                lua_pushnumber(L, double(r.fxScale));
                lua_setfield(L, -2, "scale");
            });
        if (soundOn && !r.sound.empty())
            callLua(L, "audio", "event", 2, [&] {
                lua_pushstring(L, r.sound.c_str());
                lua_newtable(L);
                ScriptVM::pushVec3(L, at);
                lua_setfield(L, -2, "pos");
                lua_pushnumber(L, double(std::clamp(force, 0.0f, 1.0f)));
                lua_setfield(L, -2, "intensity");
            });
        if (r.flash > 0.0f)
            callLua(L, "light", "flash", 1, [&] {
                lua_newtable(L);
                ScriptVM::pushVec3(L, at + normal * 0.3f);
                lua_setfield(L, -2, "pos");
                lua_pushnumber(L, double(r.flash));
                lua_setfield(L, -2, "intensity");
                lua_pushnumber(L, double(r.flashRange));
                lua_setfield(L, -2, "range");
                lua_pushnumber(L, 0.15);
                lua_setfield(L, -2, "seconds");
            });
        lua_newtable(L); // what it did, for tests and tuning
        lua_pushnumber(L, double(r.shake)); lua_setfield(L, -2, "shake");
        lua_pushnumber(L, double(r.hitStop)); lua_setfield(L, -2, "hit_stop");
        lua_pushnumber(L, double(r.kick)); lua_setfield(L, -2, "kick");
        lua_pushnumber(L, double(r.lines)); lua_setfield(L, -2, "lines");
        lua_pushnumber(L, double(r.flash)); lua_setfield(L, -2, "flash");
        return 1;
    });
    // impact.define(kind, {shake, shake_seconds, hit_stop, hit_stop_speed, hit_stop_from, lines, lines_seconds, flash,
    // flash_range, kick, kick_seconds, fov_punch, fx, sound}): changes (or adds) a kind of hit; fields left out keep
    // their value. kick: degrees the view jolts away from the face hit (along impact.hit's normal) and springs back.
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
        lua_pushnumber(L, double(s.shake)); lua_setfield(L, -2, "shake");
        lua_pushnumber(L, double(s.hitStop)); lua_setfield(L, -2, "hit_stop");
        lua_pushnumber(L, double(s.lines)); lua_setfield(L, -2, "lines");
        lua_pushnumber(L, double(s.flash)); lua_setfield(L, -2, "flash");
        lua_pushnumber(L, double(s.fx)); lua_setfield(L, -2, "fx");
        return 1;
    });
    // impact.lines(strength 0..1, seconds = 0.25, viewer = all): speed lines on their own (a throw, a dash, a slide);
    // viewer: a player number or a list of them (split screen).
    vm.registerFunction("impact", "lines", [this](lua_State* L) {
        const float strength = std::clamp(static_cast<float>(luaL_checknumber(L, 1)), 0.0f, 1.0f) * m_impact.scales.lines;
        const float seconds = std::clamp(static_cast<float>(luaL_optnumber(L, 2, 0.25)), 0.0f, 5.0f);
        const unsigned reach = viewerMask(L, 3);
        const int views = viewCount(m_app);
        for (int v = 0; v < views; ++v)
            if (views == 1 || (reach & (1u << v))) m_impactViews.lines(v, strength, seconds);
        return 0;
    });
    // impact.speed(player = 1) -> that player's speed now: 1, or a split-screen hit-stop's speed (a game's player code
    // multiplies its animation and movement by it; with one view the hit-stop slows the whole game instead).
    vm.registerFunction("impact", "speed", [this](lua_State* L) {
        lua_pushnumber(L, double(impactSpeed(static_cast<int>(luaL_optinteger(L, 1, 1)))));
        return 1;
    });
}

} // namespace khy
