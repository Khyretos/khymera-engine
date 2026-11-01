#include "kke/ScriptWater.h"

#include "kke/Application.h"
#include "kke/OceanRenderer.h"
#include "kke/ScriptVM.h"

#include <lauxlib.h>
#include <lua.h>

#include <algorithm>
#include <cmath>

namespace kke {

ScriptWater::Lake::Lake() = default;
ScriptWater::Lake::~Lake() = default;

ScriptWater::ScriptWater(Application* app) : m_app(app) {}
ScriptWater::~ScriptWater() = default;

ScriptWater::Lake* ScriptWater::find(int id) {
    for (auto& l : m_lakes)
        if (l->id == id) return l.get();
    return nullptr;
}

void ScriptWater::shape(Lake& l) {
    const float level = l.waves.seaLevel;
    if (l.wind <= 0.0f) {
        l.waves.waves().clear(); // glass
    } else {
        l.waves.setWind(l.wind, l.direction, l.choppiness);
        // A lake's fetch is short: no ocean swell longer than a fifth of it.
        for (GerstnerWave& w : l.waves.waves()) {
            const float longest = std::max(0.5f, l.size * 0.2f);
            if (w.wavelength > longest) {
                w.amplitude *= longest / w.wavelength;
                w.wavelength = longest;
            }
        }
    }
    l.waves.seaLevel = level;
}

bool ScriptWater::height(const glm::vec2& xz, float& out) const {
    for (const auto& l : m_lakes) {
        const glm::vec2 d = glm::abs(xz - l->centre);
        if (d.x > l->size * 0.5f || d.y > l->size * 0.5f) continue;
        out = l->waves.height(xz, m_time);
        return true;
    }
    return false;
}

void ScriptWater::release(const std::string& source) {
    m_lakes.erase(std::remove_if(m_lakes.begin(), m_lakes.end(), [&](const std::unique_ptr<Lake>& l) { return l->owner == source; }),
                  m_lakes.end());
}

void ScriptWater::render(const RenderContext& ctx) {
    for (auto& l : m_lakes) {
        if (!l->renderer) continue;
        l->renderer->drawOcean(ctx, l->waves, m_time, glm::vec3(l->centre.x, 0.0f, l->centre.y));
    }
}

void ScriptWater::bind(ScriptVM& vm) {
    // The settings water.lake and water.set share.
    auto read = [](lua_State* L, int t, Lake& l) {
        l.waves.seaLevel = ScriptVM::fieldNumber(L, t, "level", l.waves.seaLevel);
        l.wind = std::clamp(ScriptVM::fieldNumber(L, t, "wind", l.wind), 0.0f, 30.0f);
        l.direction = glm::radians(ScriptVM::fieldNumber(L, t, "direction", glm::degrees(l.direction)));
        l.choppiness = std::clamp(ScriptVM::fieldNumber(L, t, "choppiness", l.choppiness), 0.0f, 1.0f);
    };

    // water.lake{x, z, size, level, wind, direction, choppiness} -> id
    vm.registerFunction("water", "lake", [this, &vm, read](lua_State* L) {
        luaL_checktype(L, 1, LUA_TTABLE);
        if (m_lakes.size() >= kMaxLakes) return luaL_error(L, "water.lake: at most %d lakes", int(kMaxLakes));
        auto l = std::make_unique<Lake>();
        l->id = m_nextId++;
        l->owner = vm.currentSource();
        l->centre = glm::vec2(ScriptVM::fieldNumber(L, 1, "x", 0.0f), ScriptVM::fieldNumber(L, 1, "z", 0.0f));
        l->size = std::clamp(ScriptVM::fieldNumber(L, 1, "size", 20.0f), 1.0f, 4096.0f);
        read(L, 1, *l);
        shape(*l);
        if (m_app) {
            // About half a metre a cell, 16 to 200 cells across.
            const int cells = std::clamp(int(l->size / 0.5f), 16, 200);
            l->renderer = std::make_unique<OceanRenderer>(*m_app, cells, l->size);
        }
        lua_pushinteger(L, l->id);
        m_lakes.push_back(std::move(l));
        return 1;
    });
    // water.set(id, {level, wind, direction, choppiness})
    vm.registerFunction("water", "set", [this, read](lua_State* L) {
        Lake* l = find(int(luaL_checkinteger(L, 1)));
        if (!l) return luaL_error(L, "water.set: no lake %d", int(luaL_checkinteger(L, 1)));
        luaL_checktype(L, 2, LUA_TTABLE);
        read(L, 2, *l);
        shape(*l);
        return 0;
    });
    // water.remove(id)
    vm.registerFunction("water", "remove", [this](lua_State* L) {
        const int id = int(luaL_checkinteger(L, 1));
        m_lakes.erase(std::remove_if(m_lakes.begin(), m_lakes.end(), [id](const std::unique_ptr<Lake>& l) { return l->id == id; }),
                      m_lakes.end());
        return 0;
    });
    // water.height(x, z) -> the surface's height there now, or nil (no lake)
    vm.registerFunction("water", "height", [this](lua_State* L) {
        float h = 0.0f;
        if (height(glm::vec2(float(luaL_checknumber(L, 1)), float(luaL_checknumber(L, 2))), h)) lua_pushnumber(L, h);
        else lua_pushnil(L);
        return 1;
    });
    // water.depth(pos) or water.depth(x, y, z) -> metres under the surface
    // (negative above it), or nil (no lake there)
    vm.registerFunction("water", "depth", [this](lua_State* L) {
        const glm::vec3 p = lua_type(L, 1) == LUA_TNUMBER
                                ? glm::vec3(float(luaL_checknumber(L, 1)), float(luaL_checknumber(L, 2)), float(luaL_checknumber(L, 3)))
                                : ScriptVM::toVec3(L, 1);
        float h = 0.0f;
        if (height(glm::vec2(p.x, p.z), h)) lua_pushnumber(L, h - p.y);
        else lua_pushnil(L);
        return 1;
    });
    // water.lakes() -> how many there are
    vm.registerFunction("water", "lakes", [this](lua_State* L) {
        lua_pushinteger(L, lua_Integer(m_lakes.size()));
        return 1;
    });
}

} // namespace kke
