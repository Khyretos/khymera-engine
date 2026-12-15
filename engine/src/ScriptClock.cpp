#include "khy/ScriptClock.h"
#include "khy/LuaAux.h"
#include "khy/Log.h"

#include "khy/Application.h"
#include "khy/Mood.h"
#include "khy/ScriptVM.h"

#include <lua.h>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>

namespace khy {

void ScriptClock::light(bool forceSky) {
    if (!m_app || !m_active) return;
    const DayNight::Look look = m_clock.look();
    const bool sky = forceSky || (m_sinceSky >= skyInterval && DayNight::skyChanged(look.sky, m_lastSky));
    DayNight::apply(look, m_app->lighting(), sky);
    if (sky) {
        m_lastSky = look.sky;
        m_sinceSky = 0.0f;
        ++m_skyUpdates;
    }
}

void ScriptClock::update(float dt, ScriptVM& vm) {
    if (!m_active) return;
    // Someone chose a mood (mood.set, a scene): that look wins.
    if (m_app && m_app->mood().name != m_mood) {
        m_active = false;
        m_clock.running = false;
        return;
    }
    m_sinceSky += dt;
    for (const DayNight::Crossed& c : m_clock.advance(dt)) {
        const char* name = c.event == DayNight::Event::Dawn ? "Dawn" : c.event == DayNight::Event::Dusk ? "Dusk" : "Hour";
        const int hour = c.hour;
        vm.callHookWith(name, [hour](lua_State* L) {
            lua_newtable(L);
            lua_pushinteger(L, hour);
            lua_setfield(L, -2, "hour");
            return 1;
        });
    }
    light(false);
}

ScriptClock::Sync ScriptClock::syncState() const {
    Sync s;
    s.hour = m_clock.hour;
    s.dayLength = m_clock.dayLengthSeconds;
    s.noon = m_clock.noonElevation;
    s.sunrise = m_clock.sunrise;
    s.sunset = m_clock.sunset;
    s.moon = m_clock.moonPhase;
    s.running = m_clock.running;
    s.active = m_active;
    return s;
}

void ScriptClock::applySync(const Sync& s, float tolerance) {
    if (!s.active) {
        if (m_active) {
            m_active = false;
            m_clock.running = false;
        }
        return;
    }
    const bool wasActive = m_active;
    float diff = std::fabs(s.hour - m_clock.hour);
    diff = std::min(diff, 24.0f - diff); // across midnight
    m_clock.dayLengthSeconds = s.dayLength;
    m_clock.noonElevation = s.noon;
    m_clock.sunrise = s.sunrise;
    m_clock.sunset = s.sunset;
    m_clock.moonPhase = s.moon;
    m_clock.running = s.running;
    if (!wasActive || diff > tolerance || !s.running) {
        // G857: a snap is rare (a join, a jump in time): say so, with both hours and the day length that came.
        if (s.running && wasActive)
            log::get("Scripts")->info("clock: took the host's time {:.2f} (ours {:.2f}), day length {:.0f} s", double(s.hour), double(m_clock.hour),
                                      double(s.dayLength));
        m_clock.hour = s.hour;
    }
    m_active = true;
    m_owner = "host"; // no local script owns it
    m_mood = m_app ? m_app->mood().name : std::string();
    light(!wasActive || diff > tolerance);
}

std::vector<uint8_t> ScriptClock::encode(const Sync& s) {
    std::vector<uint8_t> out(6 * 4 + 1);
    const float f[6] = { s.hour, s.dayLength, s.noon, s.sunrise, s.sunset, s.moon };
    std::memcpy(out.data(), f, sizeof f);
    out[24] = uint8_t((s.running ? 1 : 0) | (s.active ? 2 : 0));
    return out;
}

bool ScriptClock::decode(const std::vector<uint8_t>& bytes, Sync& out) {
    if (bytes.size() != 25) return false;
    float f[6];
    std::memcpy(f, bytes.data(), sizeof f);
    for (float v : f)
        if (!std::isfinite(v)) return false;
    if (f[0] < 0.0f || f[0] >= 24.0f || f[1] < 1.0f) return false;
    out.hour = f[0];
    out.dayLength = f[1];
    out.noon = std::clamp(f[2], 5.0f, 90.0f);
    out.sunrise = std::clamp(f[3], 0.0f, 23.0f);
    out.sunset = std::clamp(f[4], out.sunrise + 1.0f, 24.0f);
    out.moon = std::clamp(f[5], 0.0f, 1.0f);
    out.running = (bytes[24] & 1) != 0;
    out.active = (bytes[24] & 2) != 0;
    return true;
}

const char* ScriptClock::modeName(Mode mode) {
    return mode == Mode::Day ? "day" : mode == Mode::Night ? "night" : "cycle";
}

void ScriptClock::setMode(Mode mode) {
    m_mode = mode;
    if (mode == Mode::Cycle) return; // time passes again where clock.start / resume say so
    // The middle of the day, or the middle of the night, of this clock's own sunrise and sunset.
    const float noon = 0.5f * (m_clock.sunrise + m_clock.sunset);
    m_clock.hour = mode == Mode::Day ? noon : std::fmod(noon + 12.0f, 24.0f);
    m_clock.running = false;
    if (m_active) light(true);
}

void ScriptClock::release(const std::string& source) {
    if (m_active && m_owner == source) {
        m_active = false;
        m_clock.running = false;
    }
}

void ScriptClock::bind(ScriptVM& vm) {
    auto begin = [this, &vm]() {
        m_active = true;
        m_owner = vm.currentSource();
        m_mood = m_app ? m_app->mood().name : std::string();
        m_sinceSky = 0.0f;
    };
    auto hourArg = [](lua_State* L, int idx, const char* what) {
        const double h = luaL_checknumber(L, idx);
        if (!std::isfinite(h)) khy::luaError(L, "%s: the hour must be a number (0-24)", what);
        const float w = std::fmod(float(h), 24.0f);
        return w < 0.0f ? w + 24.0f : w;
    };
    // clock.start{hour, dayLength, noon, sunrise, sunset, moon, warmth}: time passes, the sun moves
    vm.registerFunction("clock", "start", [this, begin, hourArg](lua_State* L) {
        if (lua_istable(L, 1)) {
            lua_getfield(L, 1, "hour");
            if (!lua_isnil(L, -1)) m_clock.hour = hourArg(L, -1, "clock.start");
            lua_pop(L, 1);
            m_clock.dayLengthSeconds = std::clamp(ScriptVM::fieldNumber(L, 1, "dayLength", m_clock.dayLengthSeconds), 1.0f, 864000.0f);
            m_clock.noonElevation = std::clamp(ScriptVM::fieldNumber(L, 1, "noon", m_clock.noonElevation), 5.0f, 90.0f);
            m_clock.sunrise = std::clamp(ScriptVM::fieldNumber(L, 1, "sunrise", m_clock.sunrise), 0.0f, 23.0f);
            m_clock.sunset = std::clamp(ScriptVM::fieldNumber(L, 1, "sunset", m_clock.sunset), m_clock.sunrise + 1.0f, 24.0f);
            m_clock.moonPhase = std::clamp(ScriptVM::fieldNumber(L, 1, "moon", m_clock.moonPhase), 0.0f, 1.0f);
            m_clock.warmth = std::clamp(ScriptVM::fieldNumber(L, 1, "warmth", m_clock.warmth), 0.0f, 1.5f);
        }
        m_clock.running = true;
        begin();
        setMode(m_mode); // a fixed day or night keeps its hour and stands still
        light(true);
        return 0;
    });
    // clock.set(hour): jump there (frozen unless started)
    vm.registerFunction("clock", "set", [this, begin, hourArg](lua_State* L) {
        const float h = hourArg(L, 1, "clock.set");
        if (m_mode == Mode::Cycle) m_clock.hour = h; // (a fixed day or night keeps its hour)
        if (!m_active) begin();
        light(true);
        return 0;
    });
    // clock.pause() / clock.resume(): time stands still, the look stays
    vm.registerFunction("clock", "pause", [this](lua_State*) {
        m_clock.running = false;
        return 0;
    });
    vm.registerFunction("clock", "resume", [this, begin](lua_State*) {
        m_clock.running = m_mode == Mode::Cycle;
        if (!m_active) {
            begin();
            light(true);
        }
        return 0;
    });
    // clock.stop(): the clock lets go of the lighting (it stays as it was)
    vm.registerFunction("clock", "stop", [this](lua_State*) {
        m_clock.running = false;
        m_active = false;
        return 0;
    });
    // clock.mode([name]) -> name: "cycle" (time passes), "day" (always midday) or "night" (always midnight); a game offers it as its
    // own setting (settings.add) and calls clock.mode(settings.get(key)) (G539)
    vm.registerFunction("clock", "mode", [this, begin](lua_State* L) {
        if (lua_gettop(L) >= 1 && !lua_isnil(L, 1)) {
            const std::string name = luaL_checkstring(L, 1);
            Mode mode;
            if (name == "cycle") mode = Mode::Cycle;
            else if (name == "day") mode = Mode::Day;
            else if (name == "night") mode = Mode::Night;
            else khy::luaError(L, "clock.mode: '%s' is not cycle, day or night", name.c_str());
            if (!m_active) begin(); // lights the scene from now on, even when no script started the clock
            setMode(mode);
            if (mode == Mode::Cycle) m_clock.running = true;
            light(true);
        }
        lua_pushstring(L, modeName(m_mode));
        return 1;
    });
    vm.registerFunction("clock", "hour", [this](lua_State* L) {
        lua_pushnumber(L, static_cast<lua_Number>(m_clock.hour));
        return 1;
    });
    // clock.time() -> "07:30"
    vm.registerFunction("clock", "time", [this](lua_State* L) {
        const int minutes = int(std::floor(m_clock.hour * 60.0f)) % (24 * 60);
        char text[8];
        std::snprintf(text, sizeof text, "%02d:%02d", minutes / 60, minutes % 60);
        lua_pushstring(L, text);
        return 1;
    });
    vm.registerFunction("clock", "isDay", [this](lua_State* L) {
        lua_pushboolean(L, m_clock.isDay());
        return 1;
    });
    vm.registerFunction("clock", "running", [this](lua_State* L) {
        lua_pushboolean(L, m_clock.running && m_active);
        return 1;
    });
    // clock.sun() -> direction towards the sun, elevation in degrees
    vm.registerFunction("clock", "sun", [this](lua_State* L) {
        const DayNight::Look l = m_clock.look();
        ScriptVM::pushVec3(L, l.towardsSun);
        lua_pushnumber(L, static_cast<lua_Number>(l.sunElevation));
        return 2;
    });
    // clock.dayLength(seconds): how long a whole day takes
    // clock.moon([phase]) -> phase: 0 new, 0.25 first quarter, 0.5 full, 0.75 last quarter (ENG-F82)
    vm.registerFunction("clock", "moon", [this](lua_State* L) {
        if (lua_gettop(L) >= 1) m_clock.moonPhase = float(luaL_checknumber(L, 1)) - std::floor(float(lua_tonumber(L, 1)));
        lua_pushnumber(L, static_cast<lua_Number>(m_clock.moonPhase));
        return 1;
    });
    // clock.moonLight([scale]) -> scale: the moon's light on the scene, 0 none .. 1 the engine's .. 3 (task 133b)
    vm.registerFunction("clock", "moonLight", [this](lua_State* L) {
        if (lua_gettop(L) >= 1) m_clock.moonLight = std::clamp(float(luaL_checknumber(L, 1)), 0.0f, 3.0f);
        lua_pushnumber(L, static_cast<lua_Number>(m_clock.moonLight));
        return 1;
    });
    // clock.nightSaturation([amount]) -> amount: the colour left at night, 0 grey .. 1 the engine's look (default, no
    // grading) .. 1.5; below 1 the picture's saturation eases to it from dusk to deep night (G611)
    vm.registerFunction("clock", "nightSaturation", [this](lua_State* L) {
        if (lua_gettop(L) >= 1) m_clock.nightSaturation = std::clamp(float(luaL_checknumber(L, 1)), 0.0f, 1.5f);
        lua_pushnumber(L, static_cast<lua_Number>(m_clock.nightSaturation));
        return 1;
    });
    // clock.nightExposure([share]) -> share: how much of the night's exposure lift (2.2 at deep night) is kept, 0 none (lamps
    // and moon as they are) .. 1 the engine's look .. 1.5 (G593: CB's lamp-lit street washed out under the full lift)
    vm.registerFunction("clock", "nightExposure", [this](lua_State* L) {
        if (lua_gettop(L) >= 1) m_clock.nightExposure = std::clamp(float(luaL_checknumber(L, 1)), 0.0f, 1.5f);
        lua_pushnumber(L, static_cast<lua_Number>(m_clock.nightExposure));
        return 1;
    });
    // clock.moonSky([scale]) -> scale: the moonlit sky's glow in the shadows, 0 none .. 1 .. 3
    vm.registerFunction("clock", "moonSky", [this](lua_State* L) {
        if (lua_gettop(L) >= 1) m_clock.moonSky = std::clamp(float(luaL_checknumber(L, 1)), 0.0f, 3.0f);
        lua_pushnumber(L, static_cast<lua_Number>(m_clock.moonSky));
        return 1;
    });
    vm.registerFunction("clock", "dayLength", [this](lua_State* L) {
        if (lua_gettop(L) >= 1) m_clock.dayLengthSeconds = std::clamp(float(luaL_checknumber(L, 1)), 1.0f, 864000.0f);
        lua_pushnumber(L, static_cast<lua_Number>(m_clock.dayLengthSeconds));
        return 1;
    });
}

} // namespace khy
