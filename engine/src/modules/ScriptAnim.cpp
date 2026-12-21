// Credit: see khy/MotionMatching.h.
// Credit: see khy/Inertialization.h.
// anim.*: khy::AnimPlayer for scripts (docs/ANIMATION_PLAYER.md, the
// "anim" section of docs/SCRIPTING.md). Clips played straight from a
// script with fades, layers, masks, mixers, parameters and events.

#include "khy/LuaAux.h"
#include "khy/Isolation.h"
#include "khy/Text.h"
#include "khy/modules/ScriptModule.h"

#include "khy/AnimPlayer.h"
#include "khy/AnimRig.h"
#include "khy/CharacterIk.h"
#include "khy/DevTools.h"
#include "khy/FaceCapture.h"
#include "khy/Log.h"
#include "khy/Morph.h"
#include "khy/MotionMatching.h"
#include "khy/ProceduralAnim.h"
#include "khy/ScriptVM.h"
#include "khy/modules/ModelModule.h"

#include <lua.h>

#include <algorithm>
#include <cstring>
#include <map>
#include <memory>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <optional>
#include <sstream>
#include <string>
#include <unordered_map>
#include <vector>

namespace khy {

namespace {

bool scriptPath(const std::string& path) {
    if (path.empty() || path.size() > 512) return false;
    const std::filesystem::path p(path);
    if (p.is_absolute() || p.has_root_name() || p.has_root_directory()) return false;
    for (const auto& part : p)
        if (part == "..") return false;
    return path.find('\\') == std::string::npos && path.find(':') == std::string::npos;
}

bool modeFromName(const std::string& s, FadeMode& out) {
    static const std::pair<const char*, FadeMode> names[] = {
        {"fixedSpeed", FadeMode::FixedSpeed},           {"fixedDuration", FadeMode::FixedDuration},
        {"fromStart", FadeMode::FromStart},             {"normalizedSpeed", FadeMode::NormalizedSpeed},
        {"normalizedDuration", FadeMode::NormalizedDuration}, {"normalizedFromStart", FadeMode::NormalizedFromStart},
    };
    for (const auto& [n, m] : names)
        if (s == n) {
            out = m;
            return true;
        }
    return false;
}

bool curveFromName(const std::string& s, FadeCurve& out) {
    static const std::pair<const char*, FadeCurve> names[] = {
        {"linear", FadeCurve::Linear}, {"smooth", FadeCurve::Smooth}, {"easeIn", FadeCurve::EaseIn}, {"easeOut", FadeCurve::EaseOut}};
    for (const auto& [n, c] : names)
        if (s == n) {
            out = c;
            return true;
        }
    return false;
}

std::optional<float> optNumber(lua_State* L, int table, const char* field) {
    lua_getfield(L, table, field);
    std::optional<float> v;
    if (lua_isnumber(L, -1)) v = float(lua_tonumber(L, -1));
    else if (!lua_isnil(L, -1)) khy::luaError(L, "anim: '%s' must be a number", field);
    lua_pop(L, 1);
    return v;
}

std::optional<bool> optBool(lua_State* L, int table, const char* field) {
    lua_getfield(L, table, field);
    std::optional<bool> v;
    if (lua_isboolean(L, -1)) v = bool(lua_toboolean(L, -1));
    else if (!lua_isnil(L, -1)) khy::luaError(L, "anim: '%s' must be true or false", field);
    lua_pop(L, 1);
    return v;
}

std::optional<std::string> optString(lua_State* L, int table, const char* field) {
    lua_getfield(L, table, field);
    std::optional<std::string> v;
    if (lua_type(L, -1) == LUA_TSTRING) v = std::string(lua_tostring(L, -1));
    else if (!lua_isnil(L, -1)) khy::luaError(L, "anim: '%s' must be a string", field);
    lua_pop(L, 1);
    return v;
}

// play()'s options: a number is the fade; a table {fade, mode, curve, layer, speed, loop, start, inertialize}.
AnimPlay playOptions(lua_State* L, int idx) {
    AnimPlay how;
    if (lua_isnumber(L, idx)) {
        how.fade = float(lua_tonumber(L, idx));
        return how;
    }
    if (lua_isnoneornil(L, idx)) return how;
    luaL_checktype(L, idx, LUA_TTABLE);
    if (auto v = optNumber(L, idx, "fade")) how.fade = std::max(0.0f, *v);
    if (auto v = optString(L, idx, "mode"))
        if (!modeFromName(*v, how.mode))
            khy::luaError(L, "anim.play: mode '%s' isn't one of fixedSpeed, fixedDuration, fromStart, normalizedSpeed, normalizedDuration, normalizedFromStart",
                       v->c_str());
    if (auto v = optString(L, idx, "curve"))
        if (!curveFromName(*v, how.curve)) khy::luaError(L, "anim.play: curve '%s' isn't one of linear, smooth, easeIn, easeOut", v->c_str());
    if (auto v = optNumber(L, idx, "layer")) {
        if (*v < 0.0f || *v > 31.0f) khy::luaError(L, "anim.play: layer must be 0 to 31");
        how.layer = int(*v);
    }
    how.speed = optNumber(L, idx, "speed");
    how.loop = optBool(L, idx, "loop");
    how.startTime = optNumber(L, idx, "start");
    how.inertialize = optBool(L, idx, "inertialize");
    return how;
}

void pushState(lua_State* L, const AnimState& s) {
    lua_createtable(L, 0, 12);
    lua_pushinteger(L, s.id());
    lua_setfield(L, -2, "id");
    lua_pushstring(L, s.key().c_str());
    lua_setfield(L, -2, "key");
    lua_pushnumber(L, static_cast<lua_Number>(s.time()));
    lua_setfield(L, -2, "time");
    lua_pushnumber(L, static_cast<lua_Number>(s.normalizedTime()));
    lua_setfield(L, -2, "normalized");
    lua_pushnumber(L, static_cast<lua_Number>(s.length()));
    lua_setfield(L, -2, "length");
    lua_pushnumber(L, static_cast<lua_Number>(s.weight()));
    lua_setfield(L, -2, "weight");
    lua_pushnumber(L, static_cast<lua_Number>(s.targetWeight()));
    lua_setfield(L, -2, "target");
    lua_pushnumber(L, static_cast<lua_Number>(s.speed));
    lua_setfield(L, -2, "speed");
    lua_pushboolean(L, s.loop);
    lua_setfield(L, -2, "loop");
    lua_pushboolean(L, s.isPlaying());
    lua_setfield(L, -2, "playing");
    lua_pushboolean(L, s.isFinished());
    lua_setfield(L, -2, "finished");
    lua_pushinteger(L, s.layer() ? s.layer()->index() : -1);
    lua_setfield(L, -2, "layer");
}

// Motion matching from a script (anim.match, task 46d): one per model instance, owned by the custom state that plays it,
// so it goes with the instance or the next anim.match. The editor's Matching tab sees it through khy/LiveWatch.h.
struct MatchRun {
    std::shared_ptr<AnimationSet> set;
    std::shared_ptr<const mm::Database> db;
    mm::Matcher matcher;
    glm::vec3 forward{ 0, 0, 1 }; // the model's front (khy::modelForward): character space's z
    ~MatchRun() { watch::remove(matcher); }
};
std::unordered_map<uint64_t, std::weak_ptr<MatchRun>>& matchRuns() {
    static std::unordered_map<uint64_t, std::weak_ptr<MatchRun>> runs;
    return runs;
}
// Databases by model and clip list: a crowd of the same character shares one.
std::map<std::string, std::weak_ptr<const mm::Database>>& matchDatabases() {
    static std::map<std::string, std::weak_ptr<const mm::Database>> dbs;
    return dbs;
}

} // namespace

void ScriptModule::bindAnim() {
    auto* models = m_app->getModule<ModelModule>();
    if (!models) return;
    ScriptVM& vm = *m_vm;

    // The instance's player: only models a script spawned, only skinned ones.
    auto player = [this, models](lua_State* L, int idx, const char* what) -> AnimPlayer& {
        if (!lua_isinteger(L, idx)) khy::luaError(L, "%s: expected a model instance id, got %s", what, luaL_typename(L, idx));
        const auto id = ModelModule::InstanceId(lua_tointeger(L, idx));
        if (std::none_of(m_models.begin(), m_models.end(), [&](const ModelInstance& m) { return m.id == id; }))
            khy::luaError(L, "%s: %d is not a model spawned by a script", what, int(id));
        AnimPlayer* p = models->animPlayer(id);
        if (!p) khy::luaError(L, "%s: model %d has no skeleton to animate", what, int(id));
        return *p;
    };
    // A state: its key (a string) or its id (from anim.play / anim.mixer).
    auto stateArg = [](lua_State* L, AnimPlayer& p, int idx, const char* what) -> AnimState& {
        AnimState* s = nullptr;
        if (lua_isinteger(L, idx)) s = p.get(int(lua_tointeger(L, idx)));
        else if (lua_type(L, idx) == LUA_TSTRING) s = p.find(lua_tostring(L, idx));
        else khy::luaError(L, "%s: expected a state (its name or id), got %s", what, luaL_typename(L, idx));
        if (!s) khy::luaError(L, "%s: no such state (play it first, or make it with anim.mixer)", what);
        return *s;
    };

    // anim.play(inst, what [, fade | {fade, mode, curve, layer, speed, loop, start, inertialize}]) -> state id
    //   what: a clip name (a part is enough: "Walk" finds "Walk_Loop"), a
    //   transition (anim.transitions), a mixer's name, or a state id.
    vm.registerFunction("anim", "play", [player](lua_State* L) {
        AnimPlayer& p = player(L, 1, "anim.play");
        const AnimPlay how = playOptions(L, 3);
        AnimState* s = nullptr;
        if (lua_isinteger(L, 2)) {
            AnimState* st = p.get(int(lua_tointeger(L, 2)));
            if (!st) return luaL_error(L, "anim.play: there is no state %d", int(lua_tointeger(L, 2)));
            s = p.play(*st, how);
            if (!s) return luaL_error(L, "anim.play: state %d is part of a mixer; play the mixer", int(lua_tointeger(L, 2)));
        } else {
            const std::string what = luaL_checkstring(L, 2);
            s = p.play(what, how); // a transition plays with its own settings
            if (!s) return luaL_error(L, "anim.play: '%s' is not a clip, transition or state of this model (see models.clips)", what.c_str());
        }
        lua_pushinteger(L, s->id());
        return 1;
    });
    // anim.inertialize(inst, on [, halfLife]): every play() that doesn't say
    // otherwise switches at once and lets the old motion die out
    // (khy/Inertialization.h); halfLife in seconds (default 0.1). Returns
    // the settings now: on, halfLife.
    vm.registerFunction("anim", "inertialize", [player](lua_State* L) {
        AnimPlayer& p = player(L, 1, "anim.inertialize");
        if (!lua_isnoneornil(L, 2)) p.inertialization.byDefault = lua_toboolean(L, 2) != 0;
        if (!lua_isnoneornil(L, 3)) {
            const double h = luaL_checknumber(L, 3);
            if (h < 0.01 || h > 2.0) return luaL_error(L, "anim.inertialize: halfLife must be 0.01 to 2 seconds");
            p.inertialization.halfLife = float(h);
        }
        lua_pushboolean(L, p.inertialization.byDefault ? 1 : 0);
        lua_pushnumber(L, double(p.inertialization.halfLife));
        return 2;
    });
    // anim.stop(inst [, layer, fade]): everything at once (rest pose), or fade one layer out.
    vm.registerFunction("anim", "stop", [player](lua_State* L) {
        AnimPlayer& p = player(L, 1, "anim.stop");
        if (lua_isnoneornil(L, 2)) p.stop();
        else p.stop(int(luaL_checkinteger(L, 2)), float(luaL_optnumber(L, 3, 0.0)));
        return 0;
    });
    // anim.layer(inst, n, {weight, fade, mask = {"spine_01"}, maskWeight, additive, fromRest, speed})
    vm.registerFunction("anim", "layer", [models, player](lua_State* L) {
        AnimPlayer& p = player(L, 1, "anim.layer");
        const lua_Integer n = luaL_checkinteger(L, 2);
        if (n < 0 || n > 31) return luaL_error(L, "anim.layer: layer must be 0 to 31");
        AnimLayer& l = p.layer(int(n));
        if (lua_isnoneornil(L, 3)) {
            lua_createtable(L, 0, 3);
            lua_pushnumber(L, static_cast<lua_Number>(l.weight()));
            lua_setfield(L, -2, "weight");
            lua_pushboolean(L, l.additive);
            lua_setfield(L, -2, "additive");
            lua_pushinteger(L, l.current() ? l.current()->id() : -1);
            lua_setfield(L, -2, "current");
            return 1;
        }
        luaL_checktype(L, 3, LUA_TTABLE);
        if (auto w = optNumber(L, 3, "weight")) l.fadeTo(*w, optNumber(L, 3, "fade").value_or(0.0f));
        if (auto v = optBool(L, 3, "additive")) l.additive = *v;
        if (auto v = optBool(L, 3, "fromRest")) l.additiveFromRest = *v;
        if (auto v = optNumber(L, 3, "speed")) l.speed = *v;
        lua_getfield(L, 3, "mask");
        if (lua_istable(L, -1)) {
            std::vector<std::string> roots;
            for (lua_Integer i = 1;; ++i) {
                lua_rawgeti(L, -1, i);
                if (lua_isnil(L, -1)) {
                    lua_pop(L, 1);
                    break;
                }
                if (lua_type(L, -1) != LUA_TSTRING) return luaL_error(L, "anim.layer: mask is a list of bone names");
                roots.emplace_back(lua_tostring(L, -1));
                lua_pop(L, 1);
            }
            const auto inst = ModelModule::InstanceId(lua_tointeger(L, 1));
            const ModelData* d = models->model(models->instanceModel(inst));
            l.mask = roots.empty() || !d ? std::vector<float>{} : boneMask(*d, roots, optNumber(L, 3, "maskWeight").value_or(1.0f));
            if (d && !roots.empty() && std::all_of(l.mask.begin(), l.mask.end(), [](float w) { return w == 0.0f; }))
                return luaL_error(L, "anim.layer: none of the mask's bones is in this model (see models.bones)");
        } else if (lua_toboolean(L, -1) == 0 && !lua_isnil(L, -1)) {
            l.mask.clear(); // mask = false: every bone
        }
        lua_pop(L, 1);
        return 0;
    });
    // anim.mixer(inst, name, {kind = "linear" | "2d" | "cartesian" | "manual", param, paramY,
    //   children = {{"Idle", 0}, {"Walk", 1.4}} | {{"Idle", 0, 0}, {"Walk", 0, 1.4}} | {"A", "B"}}) -> state id.
    //   A child may name another mixer (mixers of mixers) instead of a clip.
    vm.registerFunction("anim", "mixer", [player](lua_State* L) {
        AnimPlayer& p = player(L, 1, "anim.mixer");
        const std::string key = luaL_checkstring(L, 2);
        luaL_checktype(L, 3, LUA_TTABLE);
        const std::string kindName = optString(L, 3, "kind").value_or("linear");
        AnimState::Kind kind;
        bool polar = true;
        if (kindName == "linear") kind = AnimState::Kind::LinearMixer;
        else if (kindName == "2d") kind = AnimState::Kind::Mixer2D;
        else if (kindName == "cartesian") {
            kind = AnimState::Kind::Mixer2D;
            polar = false;
        } else if (kindName == "manual") kind = AnimState::Kind::ManualMixer;
        else return luaL_error(L, "anim.mixer: kind '%s' isn't linear, 2d, cartesian or manual", kindName.c_str());
        // Read the children before making anything, so a bad one changes nothing.
        struct Child { std::string name; float a = 0.0f, b = 0.0f; };
        std::vector<Child> children;
        lua_getfield(L, 3, "children");
        if (!lua_istable(L, -1)) return luaL_error(L, "anim.mixer: children = {...} is missing");
        for (lua_Integer i = 1;; ++i) {
            lua_rawgeti(L, -1, i);
            if (lua_isnil(L, -1)) {
                lua_pop(L, 1);
                break;
            }
            Child c;
            if (lua_type(L, -1) == LUA_TSTRING) {
                c.name = lua_tostring(L, -1);
                c.a = kind == AnimState::Kind::ManualMixer ? (i == 1 ? 1.0f : 0.0f) : float(i - 1);
            } else if (lua_istable(L, -1)) {
                lua_rawgeti(L, -1, 1);
                lua_rawgeti(L, -2, 2);
                lua_rawgeti(L, -3, 3);
                if (lua_type(L, -3) != LUA_TSTRING) return luaL_error(L, "anim.mixer: child %d: {name, value [, y]}", int(i));
                c.name = lua_tostring(L, -3);
                c.a = float(luaL_optnumber(L, -2, 0.0));
                c.b = float(luaL_optnumber(L, -1, 0.0));
                lua_pop(L, 3);
            } else {
                return luaL_error(L, "anim.mixer: child %d: a clip name or {name, value [, y]}", int(i));
            }
            lua_pop(L, 1); // the child
            if (c.name == key) return luaL_error(L, "anim.mixer: '%s' can't hold itself", key.c_str());
            if (!p.find(c.name) && p.findClip(c.name) < 0)
                return luaL_error(L, "anim.mixer: child '%s' is not a clip or state of this model", c.name.c_str());
            children.push_back(std::move(c));
        }
        lua_pop(L, 1);
        if (children.empty()) return luaL_error(L, "anim.mixer: a mixer needs at least one child");
        AnimState* m = p.mixer(kind, key);
        m->polar = polar;
        for (const Child& c : children) {
            if (AnimState* s = p.find(c.name)) {
                if (p.addChild(*m, *s, c.a, glm::vec2(c.a, c.b)) < 0) return luaL_error(L, "anim.mixer: '%s' can't go in '%s'", c.name.c_str(), key.c_str());
            } else {
                p.addClip(*m, p.findClip(c.name), c.a, glm::vec2(c.a, c.b));
            }
        }
        const auto param = optString(L, 3, "param");
        if (param) m->bindParameter(*param, optString(L, 3, "paramY").value_or(*param + "Y"));
        lua_pushinteger(L, m->id());
        return 1;
    });
    // anim.set(inst, name, value [, rate]): a parameter mixers follow; with
    // a rate, eased toward it (exponential, per second: 12 ~ a fifth of a second).
    vm.registerFunction("anim", "set", [player](lua_State* L) {
        AnimPlayer& p = player(L, 1, "anim.set");
        const std::string name = luaL_checkstring(L, 2);
        const float value = float(luaL_checknumber(L, 3));
        if (lua_isnoneornil(L, 4)) p.setParameter(name, value);
        else p.smoothParameter(name, value, float(luaL_checknumber(L, 4)));
        return 0;
    });
    // anim.get(inst, name) -> the parameter's value now.
    vm.registerFunction("anim", "get", [player](lua_State* L) {
        lua_pushnumber(L, static_cast<lua_Number>(player(L, 1, "anim.get").parameter(luaL_checkstring(L, 2))));
        return 1;
    });
    // anim.weight(inst, manualMixer, child, weight): a manual mixer's child (1-based).
    vm.registerFunction("anim", "weight", [player, stateArg](lua_State* L) {
        AnimPlayer& p = player(L, 1, "anim.weight");
        AnimState& m = stateArg(L, p, 2, "anim.weight");
        if (m.kind() != AnimState::Kind::ManualMixer) return luaL_error(L, "anim.weight: '%s' is not a manual mixer", m.key().c_str());
        const lua_Integer i = luaL_checkinteger(L, 3);
        if (i < 1 || i > m.childCount()) return luaL_error(L, "anim.weight: the mixer has %d children", m.childCount());
        m.setChildWeight(int(i - 1), float(luaL_checknumber(L, 4)));
        return 0;
    });
    // anim.state(inst, state) -> {id, key, time, normalized, length, weight, target, speed, loop, playing, finished, layer}, or nil.
    vm.registerFunction("anim", "state", [player](lua_State* L) {
        AnimPlayer& p = player(L, 1, "anim.state");
        AnimState* s = lua_isinteger(L, 2) ? p.get(int(lua_tointeger(L, 2))) : p.find(luaL_checkstring(L, 2));
        if (!s) {
            lua_pushnil(L);
            return 1;
        }
        pushState(L, *s);
        return 1;
    });
    // anim.time(inst, state, normalized [, fireEvents = false]): jump there.
    vm.registerFunction("anim", "time", [player, stateArg](lua_State* L) {
        AnimPlayer& p = player(L, 1, "anim.time");
        AnimState& s = stateArg(L, p, 2, "anim.time");
        const float t = float(luaL_checknumber(L, 3));
        if (lua_toboolean(L, 4)) s.moveTime(t * s.length());
        else s.setNormalizedTime(t);
        return 0;
    });
    // anim.speed(inst, state, speed): 0 pauses, negative plays backwards.
    vm.registerFunction("anim", "speed", [player, stateArg](lua_State* L) {
        AnimPlayer& p = player(L, 1, "anim.speed");
        stateArg(L, p, 2, "anim.speed").speed = float(luaL_checknumber(L, 3));
        return 0;
    });
    // anim.event(inst, state, at, name): the AnimEvent hook when the
    // state's normalized time passes `at` (0..1). anim.event(inst, state, nil) clears them.
    // anim.event(inst, state, "end", t): where the "end" event sits (default 1).
    vm.registerFunction("anim", "event", [player, stateArg](lua_State* L) {
        AnimPlayer& p = player(L, 1, "anim.event");
        AnimState& s = stateArg(L, p, 2, "anim.event");
        if (lua_isnoneornil(L, 3)) {
            s.clearEvents();
            return 0;
        }
        if (lua_type(L, 3) == LUA_TSTRING && std::string(lua_tostring(L, 3)) == "end") {
            s.endTime = float(luaL_checknumber(L, 4));
            return 0;
        }
        const float at = float(luaL_checknumber(L, 3));
        if (at < 0.0f || at > 1.0f) return luaL_error(L, "anim.event: 'at' is a fraction of the clip, 0 to 1");
        s.addEvent(at, luaL_checkstring(L, 4));
        return 0;
    });
    // anim.transitions(inst, file or JSON text) -> true, or nil + why.
    //   {"transitions": [{"name", "clip", "fade", "mode", "curve", "speed", "layer", "loop", "start", "inertialize", "end", "events": [{"at", "name"}]}],
    //    "fades": [{"from", "to", "fade", "mode"}]}
    vm.registerFunction("anim", "transitions", [this, player](lua_State* L) {
        AnimPlayer& p = player(L, 1, "anim.transitions");
        std::string text = luaL_checkstring(L, 2);
        const size_t first = text.find_first_not_of(" \t\r\n");
        if (first == std::string::npos || text[first] != '{') {
            if (!scriptPath(text)) return luaL_error(L, "anim.transitions: '%s' must be a file inside the game's folder", text.c_str());
            isolation::ifstream in(std::filesystem::path(gameFolder()) / text, std::ios::binary);
            if (!in) {
                lua_pushnil(L);
                lua_pushfstring(L, "can't read %s", text.c_str());
                return 2;
            }
            std::ostringstream ss;
            ss << in.rdbuf();
            text = ss.str();
        }
        std::string error;
        if (!p.loadTransitions(text, &error)) {
            lua_pushnil(L);
            lua_pushstring(L, error.c_str());
            return 2;
        }
        lua_pushboolean(L, 1);
        return 1;
    });
    // anim.rootMotion(inst) -> how far the clips moved the root during the
    // last frame, in the world (the instance's turn and scale applied).
    // Zero unless anim.extractRootMotion ran for the model.
    // anim.feetAboveFloor(inst [, on]) -> on (task 46d-e): with no `on`, says whether the instance's feet are kept above
    // the floor (on for everyone: a blend of two clips can't push a toe or heel under the ground); false turns it off
    // for one that hangs from a ledge, swims or places its own feet.
    vm.registerFunction("anim", "feetAboveFloor", [models](lua_State* L) {
        const auto inst = ModelModule::InstanceId(luaL_checkinteger(L, 1));
        if (!models->instanceModel(inst)) return luaL_error(L, "anim.feetAboveFloor: %d is not a model instance", int(inst));
        if (!lua_isnoneornil(L, 2)) models->setFeetAboveFloor(inst, lua_toboolean(L, 2) != 0);
        lua_pushboolean(L, models->feetAboveFloor(inst));
        return 1;
    });
    vm.registerFunction("anim", "rootMotion", [models, player](lua_State* L) {
        AnimPlayer& p = player(L, 1, "anim.rootMotion");
        const glm::mat4 t = models->transform(ModelModule::InstanceId(lua_tointeger(L, 1)));
        ScriptVM::pushVec3(L, glm::vec3(t * glm::vec4(p.rootMotion(), 0.0f)));
        return 1;
    });
    // anim.strikeAt(inst, clip, bone [, under]) -> seconds or nil (task 175b): a swing's strike, when
    // in the clip the bone (the weapon hand) is furthest forward while it moves (khy::boneStrikeAt).
    // under: the bone an upper-body layer's mask starts below (the hips, "pelvis"), so it is measured
    // as that layer plays it. A swing played at speed strikeAt / (windup + active / 2) has the blade
    // in the target while combat tests the hit. nil if the clip or bone isn't there.
    vm.registerFunction("anim", "strikeAt", [models, player](lua_State* L) {
        AnimPlayer& p = player(L, 1, "anim.strikeAt");
        const int clip = p.findClip(luaL_checkstring(L, 2));
        const ModelData* d = models->model(models->instanceModel(ModelModule::InstanceId(lua_tointeger(L, 1))));
        const int bone = d ? d->findBone(luaL_checkstring(L, 3)) : -1;
        const int under = d && lua_type(L, 4) == LUA_TSTRING ? d->findBone(lua_tostring(L, 4)) : -1;
        if (d && lua_type(L, 4) == LUA_TSTRING && under < 0) return luaL_error(L, "anim.strikeAt: the model has no bone '%s'", lua_tostring(L, 4));
        const float t = clip >= 0 && bone >= 0 ? boneStrikeAt(p.set(), *d, bone, clip, under) : -1.0f;
        if (t < 0.0f) lua_pushnil(L);
        else lua_pushnumber(L, static_cast<lua_Number>(t));
        return 1;
    });
    // anim.match(inst, {clips = {...}, fade, searchEvery, blend, halfLife, weights = {feet, footSpeed, hipSpeed, path,
    // facing}}) -> frames (task 46d): plays the instance by motion matching over those clips (khy/MotionMatching.h).
    // anim.matchGoal tells it where to go. The database is built once per model and clip list.
    vm.registerFunction("anim", "match", [models, player](lua_State* L) {
        AnimPlayer& p = player(L, 1, "anim.match");
        const auto inst = ModelModule::InstanceId(lua_tointeger(L, 1));
        luaL_checktype(L, 2, LUA_TTABLE);
        const ModelModule::ModelId model = models->instanceModel(inst);
        const ModelData* d = models->model(model);
        std::shared_ptr<AnimationSet> set = models->animationSet(model);
        if (!d || !set) return luaL_error(L, "anim.match: model %d has no skeleton to animate", int(inst));
        mm::DatabaseOptions opt;
        std::string key = std::to_string(model) + (set->hasRootMotion() ? ":rm" : ":") ;
        lua_getfield(L, 2, "clips");
        if (!lua_istable(L, -1)) return luaL_error(L, "anim.match: clips = {...} is missing (clip names, a part is enough)");
        for (int i = 1;; ++i) {
            lua_rawgeti(L, -1, i);
            if (lua_isnil(L, -1)) {
                lua_pop(L, 1);
                break;
            }
            const char* name = lua_tostring(L, -1);
            const int clip = name ? p.findClip(name) : -1;
            if (clip < 0) return luaL_error(L, "anim.match: '%s' is not a clip of this model (see models.clips)", name ? name : "?");
            opt.clips.push_back(clip);
            key += ":" + std::to_string(clip);
            lua_pop(L, 1);
        }
        lua_pop(L, 1);
        lua_getfield(L, 2, "weights");
        if (lua_istable(L, -1)) {
            const char* names[] = { "feet", "footSpeed", "hipSpeed", "path", "facing" };
            for (int g = 0; g < int(mm::Group::Count); ++g) {
                if (auto w = optNumber(L, lua_gettop(L), names[g])) opt.weights[size_t(g)] = std::max(0.0f, *w);
                key += ":" + khy::floatText(double(opt.weights[size_t(g)]));
            }
        }
        lua_pop(L, 1);
        std::shared_ptr<const mm::Database> db = matchDatabases()[key].lock();
        if (!db) {
            auto made = std::make_shared<mm::Database>();
            std::string error;
            if (!made->build(*set, *d, opt, error)) return luaL_error(L, "anim.match: %s", error.c_str());
            db = made;
            matchDatabases()[key] = db;
        }
        auto run = std::make_shared<MatchRun>();
        run->set = set;
        run->db = db;
        run->forward = modelForward(*d);
        if (auto v = optNumber(L, 2, "searchEvery")) run->matcher.searchEvery = std::clamp(*v, 0.0f, 1.0f);
        if (auto v = optNumber(L, 2, "blend")) run->matcher.blendHalfLife = std::clamp(*v, 0.01f, 1.0f);
        if (auto v = optNumber(L, 2, "halfLife")) run->matcher.halfLife = std::clamp(*v, 0.02f, 2.0f);
        run->matcher.start(*set, *db);
        watch::add("match #" + std::to_string(inst), run->matcher, uint64_t(inst));
        matchRuns()[uint64_t(inst)] = run;
        AnimState* st = p.customState(
            "match", [run](float dt, Pose& out) { run->matcher.update(dt, out); }, 1.0f, [run] { return run->matcher.travel(); });
        AnimPlay how;
        how.fade = optNumber(L, 2, "fade").value_or(0.25f);
        p.play(*st, how);
        lua_pushinteger(L, db->frameCount());
        return 1;
    });
    // anim.matchGoal(inst, velocity [, facing]): where the player wants to go, in the world (metres per second), and
    // which way to face (default: along the velocity once it moves). Read every frame by anim.match's matcher.
    vm.registerFunction("anim", "matchGoal", [models](lua_State* L) {
        const auto inst = uint64_t(luaL_checkinteger(L, 1));
        auto it = matchRuns().find(inst);
        std::shared_ptr<MatchRun> run = it != matchRuns().end() ? it->second.lock() : nullptr;
        if (!run) return luaL_error(L, "anim.matchGoal: model %d plays no anim.match", int(inst));
        // World -> model space (the instance's turn) -> character space (x right, z = the model's front).
        const glm::mat4 t = models->transform(ModelModule::InstanceId(inst));
        const glm::mat3 toModel = glm::inverse(glm::mat3(t));
        const glm::vec3 fwd = run->forward, right = glm::cross(fwd, glm::vec3(0, 1, 0));
        auto local = [&](glm::vec3 w) {
            const glm::vec3 m = toModel * w;
            return glm::vec2(glm::dot(m, right), glm::dot(m, fwd));
        };
        const glm::vec2 vel = local(ScriptVM::toVec3(L, 2));
        glm::vec2 face = lua_isnoneornil(L, 3) ? (glm::length(vel) > 0.1f ? vel : glm::vec2(0.0f)) : local(ScriptVM::toVec3(L, 3));
        run->matcher.setGoal(vel, face);
        return 0;
    });
    // anim.matchInfo(inst) -> {clip, time, cost, jumps, searches, frames, lift} or nil: what anim.match plays now; lift is
    // how far the body was raised last frame so no foot went under the floor (m).
    vm.registerFunction("anim", "matchInfo", [models](lua_State* L) {
        const auto inst = uint64_t(luaL_checkinteger(L, 1));
        auto it = matchRuns().find(inst);
        std::shared_ptr<MatchRun> run = it != matchRuns().end() ? it->second.lock() : nullptr;
        if (!run) {
            lua_pushnil(L);
            return 1;
        }
        const mm::Matcher& m = run->matcher;
        lua_createtable(L, 0, 7);
        lua_pushstring(L, m.clip() >= 0 ? run->set->clipName(m.clip()).c_str() : "");
        lua_setfield(L, -2, "clip");
        lua_pushnumber(L, lua_Number(m.time()));
        lua_setfield(L, -2, "time");
        lua_pushnumber(L, lua_Number(m.lastMatch().cost));
        lua_setfield(L, -2, "cost");
        lua_pushinteger(L, lua_Integer(m.jumps()));
        lua_setfield(L, -2, "jumps");
        lua_pushinteger(L, lua_Integer(m.searches()));
        lua_setfield(L, -2, "searches");
        lua_pushinteger(L, run->db->frameCount());
        lua_setfield(L, -2, "frames");
        lua_pushnumber(L, lua_Number(models->floorLift(ModelModule::InstanceId(inst)))); // ModelModule keeps the feet up (46d-e)
        lua_setfield(L, -2, "lift");
        return 1;
    });
    // anim.extractRootMotion(model [, bone = the first bone]): the root's
    // horizontal travel moves out of every clip of the model; clips play
    // in place and anim.rootMotion says how far to move the character.
    vm.registerFunction("anim", "extractRootMotion", [models](lua_State* L) {
        if (!lua_isinteger(L, 1)) return luaL_error(L, "anim.extractRootMotion: expected a model id");
        const auto model = ModelModule::ModelId(lua_tointeger(L, 1));
        const ModelData* d = models->model(model);
        if (!d) return luaL_error(L, "anim.extractRootMotion: %d is not a loaded model", int(model));
        int bone = 0;
        if (!lua_isnoneornil(L, 2)) {
            const std::string want = canonicalBoneName(luaL_checkstring(L, 2));
            bone = -1;
            for (size_t b = 0; b < d->bones.size(); ++b)
                if (canonicalBoneName(d->bones[b].name) == want) bone = int(b);
            if (bone < 0) return luaL_error(L, "anim.extractRootMotion: the model has no bone '%s'", lua_tostring(L, 2));
        }
        auto set = models->animationSet(model);
        if (!set) return luaL_error(L, "anim.extractRootMotion: model %d has no skeleton", int(model));
        set->extractRootMotion(*d, bone);
        return 0;
    });

    // models.front(model) -> degrees (task 175b): the yaw to add to a heading so the model's face
    // looks along it (khy::modelForward: UAL's mannequin faces -Z, so 180; Synty's +Z, so 0).
    // The sparring partner faced away from you because its yaw took +Z as the front.
    vm.registerFunction("models", "front", [models](lua_State* L) {
        if (!lua_isinteger(L, 1)) return luaL_error(L, "models.front: expected a model id");
        const ModelData* d = models->model(ModelModule::ModelId(lua_tointeger(L, 1)));
        if (!d) return luaL_error(L, "models.front: %d is not a loaded model", int(lua_tointeger(L, 1)));
        const glm::vec3 f = modelForward(*d);
        lua_pushnumber(L, static_cast<lua_Number>(-glm::degrees(std::atan2(f.x, f.z))));
        return 1;
    });

    // models.cutBones(instance, {"lowerarm_r", ...} | nil) (task 177): those bones and everything under each are drawn
    // cut off, the skin closing into the stump at each one's joint (khy/BoneCut.h). nil or {} puts them back.
    vm.registerFunction("models", "cutBones", [models](lua_State* L) {
        if (!lua_isinteger(L, 1)) return luaL_error(L, "models.cutBones: expected a model instance");
        const auto inst = ModelModule::InstanceId(lua_tointeger(L, 1));
        const ModelData* d = models->model(models->instanceModel(inst));
        if (!d) return luaL_error(L, "models.cutBones: %d is not a model instance", int(inst));
        std::vector<int> bones;
        if (lua_istable(L, 2)) {
            const lua_Integer n = luaL_len(L, 2);
            for (lua_Integer i = 1; i <= n; ++i) {
                lua_rawgeti(L, 2, i);
                const char* name = lua_tostring(L, -1);
                const int b = name ? d->findBone(name) : -1;
                lua_pop(L, 1);
                if (b < 0) return luaL_error(L, "models.cutBones: the model has no bone '%s'", name ? name : "?");
                bones.push_back(b);
            }
        } else if (!lua_isnoneornil(L, 2)) {
            return luaL_error(L, "models.cutBones: expected a list of bone names or nil");
        }
        models->setBoneCut(inst, std::move(bones));
        return 0;
    });
    // models.keepBones(instance, "lowerarm_r" | nil) (task 177): only that bone's branch is drawn, the rest shrunk to its
    // joint: a second copy of the body as the loose piece of a cut. nil draws the whole body again.
    vm.registerFunction("models", "keepBones", [models](lua_State* L) {
        if (!lua_isinteger(L, 1)) return luaL_error(L, "models.keepBones: expected a model instance");
        const auto inst = ModelModule::InstanceId(lua_tointeger(L, 1));
        const ModelData* d = models->model(models->instanceModel(inst));
        if (!d) return luaL_error(L, "models.keepBones: %d is not a model instance", int(inst));
        int b = -1;
        if (!lua_isnoneornil(L, 2)) {
            const std::string name = luaL_checkstring(L, 2);
            b = d->findBone(name);
            if (b < 0) return luaL_error(L, "models.keepBones: the model has no bone '%s'", name.c_str());
        }
        models->setBoneKeep(inst, b);
        return 0;
    });

    // models.boneNames(model, {["Hip_Ctrl"] = "pelvis", ...}): bones whose
    // names retargeting and mirroring can't place; nil clears.
    // models.boneNames(model) -> {file name = canonical name} for every bone,
    // and the list of bones nothing recognised, to see what needs naming.
    vm.registerFunction("models", "boneNames", [models](lua_State* L) {
        if (!lua_isinteger(L, 1)) return luaL_error(L, "models.boneNames: expected a model id");
        const auto model = ModelModule::ModelId(lua_tointeger(L, 1));
        const ModelData* d = models->model(model);
        if (!d) return luaL_error(L, "models.boneNames: %d is not a loaded model", int(model));
        if (lua_gettop(L) >= 2) {
            std::unordered_map<std::string, std::string> aliases;
            if (lua_istable(L, 2)) {
                lua_pushnil(L);
                while (lua_next(L, 2)) {
                    if (lua_type(L, -2) != LUA_TSTRING || lua_type(L, -1) != LUA_TSTRING)
                        return luaL_error(L, "models.boneNames: {file name = canonical name}, both strings");
                    const std::string from = lua_tostring(L, -2);
                    if (d->findBone(from) < 0) return luaL_error(L, "models.boneNames: the model has no bone '%s'", from.c_str());
                    aliases[from] = lua_tostring(L, -1);
                    lua_pop(L, 1);
                }
            } else if (!lua_isnil(L, 2)) {
                return luaL_error(L, "models.boneNames: expected a table or nil");
            }
            models->setBoneAliases(model, std::move(aliases));
            return 0;
        }
        const auto& aliases = models->boneAliases(model);
        lua_createtable(L, 0, int(d->bones.size()));
        lua_createtable(L, 0, 0);
        int unknown = 0;
        for (const ModelBone& b : d->bones) {
            const auto a = aliases.find(b.name);
            const std::string canon = canonicalBoneName(a != aliases.end() ? a->second : b.name);
            lua_pushstring(L, canon.c_str());
            lua_setfield(L, -3, b.name.c_str());
            if (canon == canonicalBoneName(b.name) && a == aliases.end() && !isHumanBoneName(canon)) {
                lua_pushstring(L, b.name.c_str());
                lua_rawseti(L, -2, ++unknown);
            }
        }
        return 2;
    });
    // models.mirror(model, clip [, name]) -> the mirrored clip's number:
    // the clip on the other side (a left-handed swing from a right-handed
    // one). Players of the model can play it at once (by name: the clip's
    // name + "_Mirror" unless `name` says otherwise).
    vm.registerFunction("models", "mirror", [models](lua_State* L) {
        if (!lua_isinteger(L, 1)) return luaL_error(L, "models.mirror: expected a model id");
        const auto model = ModelModule::ModelId(lua_tointeger(L, 1));
        const ModelData* d = models->model(model);
        if (!d) return luaL_error(L, "models.mirror: %d is not a loaded model", int(model));
        int clip = -1;
        if (lua_isinteger(L, 2)) clip = int(lua_tointeger(L, 2)) - 1;
        else {
            const std::string want = luaL_checkstring(L, 2);
            for (size_t k = 0; k < d->animations.size(); ++k)
                if (d->animations[k].name == want) clip = int(k);
            if (clip < 0) return luaL_error(L, "models.mirror: the model has no clip named '%s' (see models.clips)", want.c_str());
        }
        if (clip < 0 || clip >= int(d->animations.size())) return luaL_error(L, "models.mirror: clip %d doesn't exist", clip + 1);
        ModelAnimation m = mirrorAnimation(*d, d->animations[size_t(clip)], models->boneAliases(model));
        if (lua_type(L, 3) == LUA_TSTRING) m.name = lua_tostring(L, 3);
        std::vector<ModelAnimation> one;
        one.push_back(std::move(m));
        lua_pushinteger(L, models->addAnimations(model, std::move(one)) + 1);
        return 1;
    });
    // models.faceClip(model, file [, name [, table]]) -> the clip's number, or nil + why (G893): a face capture take
    // (*.face.csv, OpenXR or ARKit columns) moved onto the model's blend shapes, or a face clip the editor saved, added
    // to the model like any clip. `table`: a retarget table file (*.face-retarget.json); without one it is guessed
    // from the model's morph names.
    vm.registerFunction("models", "faceClip", [this, models](lua_State* L) {
        if (!lua_isinteger(L, 1)) return luaL_error(L, "models.faceClip: expected a model id");
        const auto model = ModelModule::ModelId(lua_tointeger(L, 1));
        const ModelData* d = models->model(model);
        if (!d) return luaL_error(L, "models.faceClip: %d is not a loaded model", int(model));
        auto readGameFile = [&](const std::string& path, std::string& text) {
            if (!scriptPath(path)) return false;
            isolation::ifstream in(std::filesystem::path(gameFolder()) / path, std::ios::binary);
            if (!in) return false;
            std::ostringstream ss;
            ss << in.rdbuf();
            text = ss.str();
            return true;
        };
        const std::string file = luaL_checkstring(L, 2);
        std::string text;
        if (!readGameFile(file, text)) {
            lua_pushnil(L);
            lua_pushfstring(L, "can't read %s (a file inside the game's folder)", file.c_str());
            return 2;
        }
        std::string name = std::filesystem::path(file).filename().string();
        for (const char* ending : { ".face.csv", ".csv" })
            if (name.size() > std::strlen(ending) && name.compare(name.size() - std::strlen(ending), std::string::npos, ending) == 0) {
                name.resize(name.size() - std::strlen(ending));
                break;
            }
        if (lua_type(L, 3) == LUA_TSTRING) name = lua_tostring(L, 3);
        std::string error;
        ModelAnimation clip;
        if (text.rfind("# khy face clip", 0) == 0) {
            if (!readFaceClip(text, *d, name, clip, &error)) {
                lua_pushnil(L);
                lua_pushstring(L, error.c_str());
                return 2;
            }
        } else {
            FaceTake take;
            if (!readFaceTake(text, take, &error)) {
                lua_pushnil(L);
                lua_pushstring(L, error.c_str());
                return 2;
            }
            holdUnconfidentFaceRegions(take);
            FaceRetarget table = guessFaceRetarget(morphNames(*d));
            if (lua_type(L, 4) == LUA_TSTRING) {
                const std::string tableFile = lua_tostring(L, 4);
                std::string json;
                if (!readGameFile(tableFile, json) || !readFaceRetarget(json, table, &error)) {
                    lua_pushnil(L);
                    lua_pushfstring(L, "%s: %s", tableFile.c_str(), error.empty() ? "can't read it" : error.c_str());
                    return 2;
                }
            }
            if (table.rows.empty()) {
                lua_pushnil(L);
                lua_pushstring(L, "the model has no blend shape a face take can move (see face.morphs)");
                return 2;
            }
            clip = faceClip(take, table, *d, name);
        }
        std::vector<ModelAnimation> one;
        one.push_back(std::move(clip));
        lua_pushinteger(L, models->addAnimations(model, std::move(one)) + 1);
        return 1;
    });
}

void ScriptModule::fireAnimHooks() {
    auto* models = m_app->getModule<ModelModule>();
    if (!models || m_models.empty() || m_vm->hookCount("AnimEvent") == 0) return;
    for (const ModelModule::PlayerEventHit& hit : models->playerEvents()) {
        if (std::none_of(m_models.begin(), m_models.end(), [&](const ModelInstance& m) { return m.id == hit.instance; })) continue;
        m_vm->callHookWith("AnimEvent", [&](lua_State* L) {
            lua_createtable(L, 0, 5);
            lua_pushinteger(L, lua_Integer(hit.instance));
            lua_setfield(L, -2, "instance");
            lua_pushstring(L, hit.key.c_str());
            lua_setfield(L, -2, "clip");
            lua_pushstring(L, hit.name.c_str());
            lua_setfield(L, -2, "name");
            lua_pushinteger(L, hit.state);
            lua_setfield(L, -2, "state");
            lua_pushboolean(L, hit.end);
            lua_setfield(L, -2, "isEnd");
            return 1;
        });
    }
}

std::filesystem::path ScriptModule::proceduralSettingsFile() const { return editsDir() / "editor_procedural.json"; }

void ScriptModule::updateProceduralSettings(float dt) {
    if ((m_ikScan -= double(dt)) <= 0.0 && (!m_ikFileRead || dev::kEnabled)) {
        m_ikScan = 0.5;
        m_ikFileRead = true;
        const std::filesystem::path file = proceduralSettingsFile();
        std::error_code ec;
        const auto time = std::filesystem::last_write_time(file, ec);
        if (ec) {
            m_ikFileText.clear(); // none (or taken away): the bodies keep what they have
            m_ikFileTime = {};
        } else if (time != m_ikFileTime) {
            m_ikFileTime = time;
            std::ifstream in(file, std::ios::binary);
            std::string text((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
            if (text != m_ikFileText) {
                m_ikFileText = std::move(text);
                m_ikGiven.clear(); // changed: every body gets it again
                std::string why;
                CharacterIk::Settings probe;
                if (!CharacterIk::settingsFromJson(m_ikFileText, probe, &why) || !why.empty())
                    log::get(name())->warn("{}: {}", file.generic_string(), why);
            }
        }
    }
    if (m_ikFileText.empty()) return;
    const std::vector<CharacterIk*> bodies = CharacterIk::live();
    std::erase_if(m_ikGiven, [&](const CharacterIk* b) { return std::find(bodies.begin(), bodies.end(), b) == bodies.end(); });
    for (CharacterIk* b : bodies) {
        // Once it has its bones (a body made empty and filled later, as the template's player is, gets it then).
        if (!b->valid() || std::find(m_ikGiven.begin(), m_ikGiven.end(), b) != m_ikGiven.end()) continue;
        (void)CharacterIk::settingsFromJson(m_ikFileText, b->settings()); // a bad file was said above
        m_ikGiven.push_back(b);
    }
}

} // namespace khy
