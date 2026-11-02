#include "kke/ScriptWater.h"

#include "kke/Application.h"
#include "kke/OceanRenderer.h"
#include "kke/ScriptVM.h"

#include <lauxlib.h>
#include <lua.h>

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <vector>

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
        // A river's is its width: ripples, a fraction of it long.
        for (GerstnerWave& w : l.waves.waves()) {
            const float longest = l.river() ? std::max(0.3f, l.halfWidth * 0.5f) : std::max(0.5f, l.size * 0.2f);
            if (w.wavelength > longest) {
                w.amplitude *= longest / w.wavelength;
                w.wavelength = longest;
            }
        }
    }
    l.waves.seaLevel = level;
}

std::vector<glm::vec3> ScriptWater::smoothRiver(const std::vector<glm::vec3>& path) {
    std::vector<glm::vec3> p = path;
    // terrain.river walks cell to cell (steps of 45 degrees): a few passes
    // of neighbour averaging round the corners; the ends stay put.
    for (int pass = 0; pass < 4 && p.size() > 2; ++pass) {
        std::vector<glm::vec3> q = p;
        for (size_t i = 1; i + 1 < p.size(); ++i) {
            q[i].x = 0.25f * p[i - 1].x + 0.5f * p[i].x + 0.25f * p[i + 1].x;
            q[i].z = 0.25f * p[i - 1].z + 0.5f * p[i].z + 0.25f * p[i + 1].z;
        }
        p.swap(q);
    }
    for (size_t i = 1; i < p.size(); ++i) p[i].y = std::min(p[i].y, p[i - 1].y); // water never runs uphill
    return p;
}

glm::vec2 ScriptWater::riverFlow(const glm::vec3& a, const glm::vec3& b, float across, float flow) {
    glm::vec2 t(b.x - a.x, b.z - a.z);
    const float len = glm::length(t);
    if (len < 1e-6f || flow <= 0.0f) return glm::vec2(0.0f);
    const float slope = std::max(a.y - b.y, 0.0f) / len;
    const float steep = std::clamp(1.0f + 8.0f * slope, 1.0f, 2.5f);
    const float bank = 1.0f - 0.4f * std::min(across * across, 1.0f);
    return t / len * (flow * steep * bank);
}

ScriptWater::FlowBlend ScriptWater::flowBlend(float time) {
    const float c = time / kFlowPeriod;
    const float fa = c - std::floor(c), fb = (c + 0.5f) - std::floor(c + 0.5f);
    return { fa * kFlowPeriod, fb * kFlowPeriod, 1.0f - std::abs(2.0f * fa - 1.0f) };
}

void ScriptWater::riverSurface(const std::vector<glm::vec3>& path, float halfWidth, std::vector<glm::vec3>& positions,
                               std::vector<uint32_t>& indices, std::vector<glm::vec2>* velocity, float flow) {
    positions.clear();
    indices.clear();
    if (velocity) velocity->clear();
    if (path.size() < 2) return;
    constexpr int kAcross = 5;
    for (size_t i = 0; i < path.size(); ++i) {
        const glm::vec3 a = path[i > 0 ? i - 1 : 0], b = path[i + 1 < path.size() ? i + 1 : i];
        glm::vec2 t(b.x - a.x, b.z - a.z);
        const float len = glm::length(t);
        t = len > 1e-6f ? t / len : glm::vec2(1.0f, 0.0f);
        const glm::vec2 side(-t.y, t.x);
        for (int k = 0; k < kAcross; ++k) {
            const float u = float(k) / float(kAcross - 1) * 2.0f - 1.0f;
            positions.emplace_back(path[i].x + side.x * u * halfWidth, path[i].y, path[i].z + side.y * u * halfWidth);
            if (velocity) velocity->push_back(riverFlow(a, b, u, flow));
        }
    }
    for (uint32_t i = 0; i + 1 < uint32_t(path.size()); ++i)
        for (uint32_t k = 0; k + 1 < uint32_t(kAcross); ++k) {
            const uint32_t a = i * kAcross + k, b = a + 1, c = a + kAcross, d = c + 1;
            indices.insert(indices.end(), { a, c, b, b, c, d });
        }
}

bool ScriptWater::riverLevel(const std::vector<glm::vec3>& path, float halfWidth, const glm::vec2& xz, float& out, glm::vec2* velocity,
                             float flow) {
    float best = halfWidth * halfWidth;
    bool found = false;
    for (size_t i = 0; i + 1 < path.size(); ++i) {
        const glm::vec2 a(path[i].x, path[i].z), b(path[i + 1].x, path[i + 1].z), ab = b - a;
        const float l2 = glm::dot(ab, ab);
        const float t = l2 > 1e-12f ? std::clamp(glm::dot(xz - a, ab) / l2, 0.0f, 1.0f) : 0.0f;
        const glm::vec2 d = xz - (a + ab * t);
        const float d2 = glm::dot(d, d);
        if (d2 <= best) {
            best = d2;
            out = path[i].y + (path[i + 1].y - path[i].y) * t;
            if (velocity) *velocity = riverFlow(path[i], path[i + 1], std::sqrt(d2) / std::max(halfWidth, 1e-6f), flow);
            found = true;
        }
    }
    return found;
}

bool ScriptWater::height(const glm::vec2& xz, float& out) const {
    for (const auto& l : m_lakes) {
        if (l->river()) {
            float level = 0.0f;
            glm::vec2 v(0.0f);
            if (!riverLevel(l->path, l->halfWidth, xz, level, &v, l->flow)) continue;
            // The river's waves sit at level 0; flowing, read upstream as ocean.vert does.
            const FlowBlend f = flowBlend(m_time);
            const float ripple = glm::dot(v, v) > 0.0f
                                     ? f.weightA * l->waves.height(xz - v * f.a, m_time) + (1.0f - f.weightA) * l->waves.height(xz - v * f.b, m_time)
                                     : l->waves.height(xz, m_time);
            out = level + ripple;
            return true;
        }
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
        const glm::vec3 origin = l->river() ? glm::vec3(0.0f) : glm::vec3(l->centre.x, 0.0f, l->centre.y); // a river's vertices are in the world
        l->renderer->drawOcean(ctx, l->waves, m_time, origin);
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
    // water.river{path = {Vec, ...}, width, flow, ripples, wind, direction, choppiness} -> id
    // The path is terrain.river's (its points sit at the water's height).
    vm.registerFunction("water", "river", [this, &vm, read](lua_State* L) {
        luaL_checktype(L, 1, LUA_TTABLE);
        if (m_lakes.size() >= kMaxLakes) return luaL_error(L, "water.river: at most %d lakes and rivers", int(kMaxLakes));
        std::vector<glm::vec3> path;
        lua_getfield(L, 1, "path");
        if (!lua_istable(L, -1)) return luaL_error(L, "water.river: path = {Vec, Vec, ...} (terrain.river's) is needed");
        const lua_Integer n = lua_Integer(lua_rawlen(L, -1));
        for (lua_Integer i = 1; i <= n; ++i) {
            lua_rawgeti(L, -1, i);
            path.push_back(ScriptVM::toVec3(L, lua_gettop(L)));
            lua_pop(L, 1);
        }
        lua_pop(L, 1);
        if (path.size() < 2) return luaL_error(L, "water.river: the path needs at least 2 points");
        auto l = std::make_unique<Lake>();
        l->id = m_nextId++;
        l->owner = vm.currentSource();
        l->path = smoothRiver(path);
        // Under the banks a little: terrain.river's water line is about
        // 1.35 half widths out, the ribbon reaches 1.4 (the banks hide its edge).
        l->halfWidth = std::clamp(ScriptVM::fieldNumber(L, 1, "width", 6.0f), 0.5f, 200.0f) * 0.5f * 1.4f;
        l->wind = 1.0f;
        l->choppiness = 0.2f;
        l->flow = std::clamp(ScriptVM::fieldNumber(L, 1, "flow", 0.8f), 0.0f, 10.0f);
        l->ripples = std::clamp(ScriptVM::fieldNumber(L, 1, "ripples", 1.0f), 0.0f, 4.0f);
        read(L, 1, *l);
        l->waves.seaLevel = 0.0f; // the path holds the heights
        glm::vec3 lo = l->path.front(), hi = l->path.front();
        for (const glm::vec3& p : l->path) {
            lo = glm::min(lo, p);
            hi = glm::max(hi, p);
        }
        l->centre = glm::vec2(lo.x + hi.x, lo.z + hi.z) * 0.5f;
        l->size = std::max(hi.x - lo.x, hi.z - lo.z) + 2.0f * l->halfWidth;
        shape(*l);
        if (m_app) {
            std::vector<glm::vec3> positions;
            std::vector<uint32_t> indices;
            std::vector<glm::vec2> velocity;
            riverSurface(l->path, l->halfWidth, positions, indices, &velocity, l->flow);
            const float cell = l->halfWidth * 0.5f;
            std::vector<Vertex> vertices;
            vertices.reserve(positions.size());
            for (size_t i = 0; i < positions.size(); ++i)
                vertices.push_back(Vertex{ positions[i], glm::vec3(cell, l->ripples, 1.0f), { 0, 1, 0 }, velocity[i] }); // uv: the flow, g: ripples (ocean.vert)
            l->renderer = std::make_unique<OceanRenderer>(*m_app, vertices, indices, cell);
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
        if (l->river()) l->waves.seaLevel = 0.0f; // its path holds the heights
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
