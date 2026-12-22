#include "khy/Parse.h"
#include "khy/ScriptWater.h"
#include "khy/LuaAux.h"

#include "khy/Application.h"
#include "khy/DevTools.h"
#include "khy/OceanRenderer.h"
#include "khy/ScriptVM.h"

#include <lua.h>

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <vector>

namespace khy {

ScriptWater::Lake::Lake() = default;
ScriptWater::Lake::~Lake() = default;

ScriptWater::ScriptWater(Application* app) : m_app(app) {}
ScriptWater::~ScriptWater() = default;

void ScriptWater::update(float dt) {
    m_time += dt;
    if (m_app) setFlowSetting(std::isfinite(m_app->lighting().water.flow) ? m_app->lighting().water.flow : 1.0f);
    for (auto& l : m_lakes)
        if (l->river()) l->waves.speed = l->waveSpeed * m_flowSetting;
}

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
        // G629 (KD's pond, wind 1, BUILD B9 frames): OceanWaves::setWind keeps its waves at least 2 m long (shorter ones
        // can't be drawn on a lake's half-metre cells) and their height at a thirtieth of that, so under 2 m/s every lake
        // got the same 13 cm crest-to-trough swell: a 14 m pond drew sea waves. A lake in a light wind gets the height
        // the wind would give (0.5 wind^2 m long / 30), the same 2 m length. 2 m/s and over: as before.
        if (!l.river() && !l.sea) {
            const float calm = std::min(1.0f, 0.5f * l.wind * l.wind / 2.0f);
            for (GerstnerWave& w : l.waves.waves()) w.amplitude *= calm;
            // G945 (KD's lake on the phone, same as biomes' G477): the lake's grid can't draw a wave under about four of its
            // cells (ocean.vert fades it), so in a light wind only the 2 m wave was left, and one wave alone is even
            // parallel crests: light and dark bands across the whole lake. Every wave is kept drawable (at least 4.5
            // cells, each a little longer than the last) and they cross at wider angles, so no single direction wins.
            const float cell = l.size / float(std::clamp(int(l.size / 0.5f), 16, 200)); // as the lake's mesh below
            // G477 fix 2 (phone dbd4c24c8): four waves of nearly one length and one height crossed into an even grid of round
            // bumps (a polka-dot lake). Lengths far apart and not in step (no two near a whole ratio) and heights falling
            // with length's rank (one wave leads, the others break it up; the total stays as before).
            // G477 fix 5 (phone c4c650beb: the dots 4.5-6 m apart in a slanted lattice): fix 2's lengths left two near-equal
            // trains (4.5 and 4.1 m at wind 3) crossing at 72 degrees, the strongest pair: their sum is a lattice. Now the
            // four are 1.53 times apart (the longest first: 3.62, 2.37, 1.53, 1 x the shortest drawable), each as steep as
            // the others (height in step with length), so no pair leads and no train alone draws bands; spread round.
            static constexpr float kLonger[4] = { 3.62f, 2.37f, 1.53f, 1.0f };
            static constexpr float kShare[4] = { 3.62f, 2.37f, 1.53f, 1.0f };
            // G477 fix 6 (phone cbeb2c006, alpine lake: long even bands instead of dots): fix 5's turns put waves 2 and 3
            // (-0.85 and 2.45 rad, 189 degrees apart) on crest lines only 9 degrees from parallel, 1.53 times apart in
            // length: two near-parallel trains beat into long bands. Crest lines (direction mod 180 degrees) are now
            // spread round, at least 39 degrees from any other: 0, 47, 98 and 141 degrees.
            static constexpr float kTurn[4] = { 0.0f, 0.82f, 1.71f, -0.68f }; // radians from the wind's own direction
            const glm::vec2 wind = l.waves.waves().empty() ? glm::vec2(1.0f, 0.0f) : l.waves.waves()[0].direction;
            // No higher than before (G945 fix 1, phone 521b9f99a: with every wave drawn the crests added up, so a lake
            // 3 cm over the grass showed its bed in the troughs and lay on the grass at the crests): the heights are
            // scaled so they add up to what the grid drew before (ocean.vert's fade: whole from 4 cells, gone at 2).
            float drawnBefore = 0.0f, all = 0.0f;
            for (const GerstnerWave& w : l.waves.waves()) {
                all += w.amplitude;
                drawnBefore += w.amplitude * std::clamp((w.wavelength / cell - 2.0f) * 0.5f, 0.0f, 1.0f);
            }
            const float keep = all > 0.0f ? std::min(1.0f, drawnBefore / all) : 1.0f;
            const size_t shaped = std::min<size_t>(l.waves.waves().size(), 4);
            float shares = 0.0f, total = 0.0f;
            for (size_t i = 0; i < shaped; ++i) {
                shares += kShare[i];
                total += l.waves.waves()[i].amplitude;
            }
            // The shortest: the wind's own shortest wave, at least 4.5 cells; the longest no longer than a fifth of the lake
            // (unless the grid needs it longer).
            float shortest = 1e9f;
            for (size_t i = 0; i < shaped; ++i) shortest = std::min(shortest, l.waves.waves()[i].wavelength);
            const float unit = std::max(4.5f * cell, std::min(shortest, l.size * 0.2f / kLonger[0]));
            for (size_t i = 0; i < shaped; ++i) {
                GerstnerWave& w = l.waves.waves()[i];
                w.wavelength = unit * kLonger[i]; // fix 5: set, not raised: the lengths must stay apart
                w.amplitude = keep * total * kShare[i] / std::max(shares, 1e-6f); // the same total height, shared out unevenly
                const float c = std::cos(kTurn[i]), s = std::sin(kTurn[i]);
                w.direction = glm::vec2(wind.x * c - wind.y * s, wind.x * s + wind.y * c);
            }
            // Fix 6, for the phone with no new build: KHY_LAKE_WAVE_HEIGHTS=a,b,c,d scales each of the four waves' heights
            // (longest first; 1 = as shaped, 0 = that wave off), to tell which wave draws a pattern.
            if (const char* v = dev::env("KHY_LAKE_WAVE_HEIGHTS"); v && *v) {
                const char* at = v;
                for (size_t i = 0; i < shaped && *at; ++i) {
                    char* end = nullptr;
                    const float scale = std::strtof(at, &end);
                    if (end == at) break;
                    l.waves.waves()[i].amplitude *= std::clamp(scale, 0.0f, 4.0f);
                    at = *end == ',' ? end + 1 : end;
                }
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
                               std::vector<uint32_t>& indices, std::vector<glm::vec2>* velocity, float flow, int across) {
    positions.clear();
    indices.clear();
    if (velocity) velocity->clear();
    if (path.size() < 2) return;
    const int kAcross = std::max(2, across);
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
            const uint32_t a = i * static_cast<uint32_t>(kAcross) + k, b = a + 1, c = a + static_cast<uint32_t>(kAcross), d = c + 1;
            indices.insert(indices.end(), { a, c, b, b, c, d });
        }
}

float ScriptWater::riverFoam(const glm::vec3& before, const glm::vec3& here, const glm::vec3& after, float across, float flow) {
    glm::vec2 a(here.x - before.x, here.z - before.z), b(after.x - here.x, after.z - here.z);
    const float la = glm::length(a), lb = glm::length(b);
    float foam = 0.0f;
    if (la > 1e-4f && lb > 1e-4f) {
        a /= la;
        b /= lb;
        // Turning towards +side (riverSurface's side = (-t.z, t.x)): the outer bank is at across < 0.
        const float turn = std::atan2(a.x * b.y - a.y * b.x, glm::dot(a, b));
        const float perMetre = std::abs(turn) / (0.5f * (la + lb));
        const float outer = std::clamp(-across * (turn > 0.0f ? 1.0f : -1.0f), 0.0f, 1.0f);
        foam = std::clamp(perMetre * 7.0f, 0.0f, 1.0f) * outer * outer;
    }
    // Rapids: where it runs at more than about twice its flat speed (a steep stretch).
    if (flow > 0.0f) {
        const float ratio = glm::length(riverFlow(before, after, across, flow)) / flow;
        const float t = std::clamp((ratio - 1.6f) / 0.8f, 0.0f, 1.0f);
        foam = std::max(foam, t * t * (3.0f - 2.0f * t) * 0.8f);
    }
    return foam;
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
    const Lake* sea = nullptr;
    for (const auto& l : m_lakes) {
        if (l->sea) {
            sea = l.get(); // last: a lake or river over it wins
            continue;
        }
        if (l->river()) {
            float level = 0.0f;
            glm::vec2 v(0.0f);
            if (!riverLevel(l->path, l->halfWidth, xz, level, &v, l->flow * m_flowSetting)) continue;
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
    if (!sea) return false;
    out = sea->waves.height(xz, m_time);
    return true;
}

void ScriptWater::buildRiver(Lake& l) {
    if (!m_app) return;
    const float flow = l.flow * m_flowSetting;
    std::vector<glm::vec3> positions;
    std::vector<uint32_t> indices;
    std::vector<glm::vec2> velocity;
    // At 1 m/s, then scaled: never quite 0, so still water (flow or the setting at 0)
    // keeps its per-pixel ripples (ocean.vert reads a vertex with no velocity as the sea's).
    riverSurface(l.path, l.halfWidth, positions, indices, &velocity, 1.0f, kRiverAcross);
    for (glm::vec2& v : velocity) v *= std::max(flow, 1e-4f);
    // A cell is the ribbon's step across (for the waves' fade).
    const float cell = 2.0f * l.halfWidth / float(kRiverAcross - 1);
    std::vector<Vertex> vertices;
    vertices.reserve(positions.size());
    const size_t n = l.path.size();
    for (size_t i = 0; i < positions.size(); ++i) {
        const size_t at = i / size_t(kRiverAcross);
        const float u = float(i % size_t(kRiverAcross)) / float(kRiverAcross - 1) * 2.0f - 1.0f;
        const glm::vec3& before = l.path[at > 0 ? at - 1 : 0];
        const glm::vec3& after = l.path[at + 1 < n ? at + 1 : at];
        float ground = 0.0f;
        const bool shore = m_ground && m_ground(glm::vec2(positions[i].x, positions[i].z), ground);
        // normal: how deep, the shallows, extra foam (ocean.vert's fragShore); b: 2 + foam; g: ripples; uv: the flow.
        // The rapids' foam is where the water runs fast for this river, whatever the setting.
        const glm::vec3 edgeData(shore ? positions[i].y - ground : 1000.0f, shore ? l.shallows : 0.0f,
                                 riverFoam(before, l.path[at], after, u, l.flow));
        vertices.push_back(Vertex{ positions[i], glm::vec3(cell, l.ripples, 2.0f + l.foam), edgeData, velocity[i] });
    }
    if (l.renderer) l.renderer->setSurface(vertices, indices);
    else l.renderer = std::make_unique<OceanRenderer>(*m_app, vertices, indices, cell);
    l.builtFlow = flow;
}

void ScriptWater::eraseIf(const std::function<bool(const Lake&)>& gone) {
    for (auto& l : m_lakes)
        // Frames in flight may still draw it: its pipeline and buffers go once they are done.
        if (gone(*l) && l->renderer && m_app) m_app->retire(std::move(l->renderer));
    m_lakes.erase(std::remove_if(m_lakes.begin(), m_lakes.end(), [&](const std::unique_ptr<Lake>& l) { return gone(*l); }), m_lakes.end());
}

void ScriptWater::clear() {
    eraseIf([](const Lake&) { return true; });
}

void ScriptWater::release(const std::string& source) {
    eraseIf([&](const Lake& l) { return l.owner == source; });
}

void ScriptWater::render(const RenderContext& ctx) {
    for (auto& l : m_lakes) {
        if (!l->renderer) continue;
        // The flow is in the river's vertices: made again when it or the player's setting changed.
        if (l->river() && l->builtFlow != l->flow * m_flowSetting) buildRiver(*l);
        // Rivers' and lakes' vertices are in the world; the sea's grid follows the camera.
        l->renderer->drawOcean(ctx, l->waves, m_time, l->sea ? ctx.cameraPos : glm::vec3(0.0f));
    }
}

int ScriptWater::finishRiver(std::unique_ptr<Lake> l) {
    l->waves.seaLevel = 0.0f; // the path holds the heights
    glm::vec3 lo = l->path.front(), hi = l->path.front();
    for (const glm::vec3& p : l->path) {
        lo = glm::min(lo, p);
        hi = glm::max(hi, p);
    }
    l->centre = glm::vec2(lo.x + hi.x, lo.z + hi.z) * 0.5f;
    l->size = std::max(hi.x - lo.x, hi.z - lo.z) + 2.0f * l->halfWidth;
    shape(*l);
    if (m_onWater) {
        // The banks a little past the ribbon get wet too (and lose what grew there).
        const std::vector<glm::vec3> bankPath = l->path;
        const float reach = l->halfWidth + 2.5f;
        m_onWater(glm::vec2(lo.x, lo.z) - glm::vec2(reach), glm::vec2(hi.x, hi.z) + glm::vec2(reach), l->bank,
                  [bankPath, reach](const glm::vec2& xz, float& out) { return riverLevel(bankPath, reach, xz, out); });
    }
    buildRiver(*l);
    const int id = l->id;
    m_lakes.push_back(std::move(l));
    return id;
}

int ScriptWater::addRiver(const std::vector<glm::vec3>& path, float width, float flow, const std::string& owner) {
    if (m_lakes.size() >= kMaxLakes || path.size() < 2) return 0;
    auto l = std::make_unique<Lake>();
    l->id = m_nextId++;
    l->owner = owner;
    l->path = smoothRiver(path);
    l->halfWidth = std::clamp(width, 0.5f, 200.0f) * 0.5f * 1.4f; // under the banks a little, as water.river's
    l->wind = 1.0f;
    l->choppiness = 0.2f;
    l->flow = std::clamp(flow, 0.0f, 10.0f);
    l->waveSpeed = kRiverWaveSpeed;
    l->waves.speed = l->waveSpeed * m_flowSetting;
    return finishRiver(std::move(l));
}

void ScriptWater::bind(ScriptVM& vm) {
    // The settings water.lake and water.set share.
    auto read = [](lua_State* L, int t, Lake& l) {
        l.waves.seaLevel = ScriptVM::fieldNumber(L, t, "level", l.waves.seaLevel);
        l.wind = std::clamp(ScriptVM::fieldNumber(L, t, "wind", l.wind), 0.0f, 30.0f);
        l.direction = glm::radians(ScriptVM::fieldNumber(L, t, "direction", glm::degrees(l.direction)));
        l.choppiness = std::clamp(ScriptVM::fieldNumber(L, t, "choppiness", l.choppiness), 0.0f, 1.0f);
    };

    // The water's edge, set when it is made: foam (0..4), shallows (0..2), bank (m of wet ground above it).
    auto edge = [](lua_State* L, int t, Lake& l) {
        l.foam = std::clamp(ScriptVM::fieldNumber(L, t, "foam", l.foam), 0.0f, 4.0f);
        l.shallows = std::clamp(ScriptVM::fieldNumber(L, t, "shallows", l.shallows), 0.0f, 2.0f);
        l.bank = std::clamp(ScriptVM::fieldNumber(L, t, "bank", l.bank), 0.0f, 5.0f);
    };

    // water.lake{x, z, size, level, wind, direction, choppiness, foam, shallows, bank} -> id
    vm.registerFunction("water", "lake", [this, &vm, read, edge](lua_State* L) {
        luaL_checktype(L, 1, LUA_TTABLE);
        if (m_lakes.size() >= kMaxLakes) return luaL_error(L, "water.lake: at most %d lakes", int(kMaxLakes));
        auto l = std::make_unique<Lake>();
        l->id = m_nextId++;
        l->owner = vm.currentSource();
        l->centre = glm::vec2(ScriptVM::fieldNumber(L, 1, "x", 0.0f), ScriptVM::fieldNumber(L, 1, "z", 0.0f));
        l->size = std::clamp(ScriptVM::fieldNumber(L, 1, "size", 20.0f), 1.0f, 4096.0f);
        // G945: small ripples per pixel so a lake's few drawable waves don't read as even bands (0 = none, 2 = twice as rough).
        l->ripples = std::clamp(ScriptVM::fieldNumber(L, 1, "ripples", 0.6f), 0.0f, 4.0f);
        read(L, 1, *l);
        edge(L, 1, *l);
        // G477 fix 4: to tell which part draws a pattern on a lake (one phone run each, no new build):
        // KHY_LAKE_RIPPLES=0 takes the per-pixel ripples away, KHY_LAKE_WAVES=0 the waves (glass).
        if (const char* v = dev::env("KHY_LAKE_RIPPLES"); v && *v) l->ripples = std::clamp(khy::toFloat(v), 0.0f, 4.0f);
        if (const char* v = dev::env("KHY_LAKE_WAVES"); v && v[0] == '0') l->wind = 0.0f;
        shape(*l);
        const float level = l->waves.seaLevel, half = l->size * 0.5f;
        const glm::vec2 centre = l->centre;
        if (m_onWater)
            m_onWater(centre - glm::vec2(half), centre + glm::vec2(half), l->bank, [level](const glm::vec2&, float& out) {
                out = level;
                return true;
            });
        if (m_app) {
            // About half a metre a cell, 16 to 200 cells across, in the world (drawn from origin 0):
            // each vertex knows how deep the lake is there, for the foam and shallows at its shore.
            const int cells = std::clamp(int(l->size / 0.5f), 16, 200);
            const float cell = l->size / float(cells);
            std::vector<Vertex> vertices;
            std::vector<uint32_t> indices;
            vertices.reserve(size_t(cells + 1) * size_t(cells + 1));
            for (int z = 0; z <= cells; ++z)
                for (int x = 0; x <= cells; ++x) {
                    const glm::vec2 at = centre + glm::vec2(float(x) * cell - half, float(z) * cell - half);
                    float ground = 0.0f;
                    const bool shore = m_ground && m_ground(at, ground);
                    const float depth = shore ? level - ground : 1000.0f;
                    // g: 10 + the lake's ripples (ocean.vert: still water with g >= 10 is a lake, G945).
                    vertices.push_back(Vertex{ { at.x, 0.0f, at.y }, glm::vec3(cell, 10.0f + l->ripples, shore ? 2.0f + l->foam : 1.0f),
                                               { depth, shore ? l->shallows : 0.0f, 0.0f }, { 0, 0 } });
                }
            for (int z = 0; z < cells; ++z)
                for (int x = 0; x < cells; ++x) {
                    const uint32_t a = uint32_t(z * (cells + 1) + x), b = a + 1, c = a + uint32_t(cells + 1), d = c + 1;
                    indices.insert(indices.end(), { a, c, b, b, c, d });
                }
            l->renderer = std::make_unique<OceanRenderer>(*m_app, vertices, indices, cell);
        }
        lua_pushinteger(L, l->id);
        m_lakes.push_back(std::move(l));
        return 1;
    });
    // water.sea{level, wind, direction, choppiness, bank} -> id: the open sea, everywhere at `level`, to the
    // horizon round the camera (land above it hides it). One at a time: a second call replaces the first.
    vm.registerFunction("water", "sea", [this, &vm, read, edge](lua_State* L) {
        if (!lua_isnoneornil(L, 1)) luaL_checktype(L, 1, LUA_TTABLE);
        eraseIf([](const Lake& l) { return l.sea; });
        if (m_lakes.size() >= kMaxLakes) return luaL_error(L, "water.sea: at most %d lakes, rivers and seas", int(kMaxLakes));
        auto l = std::make_unique<Lake>();
        l->id = m_nextId++;
        l->owner = vm.currentSource();
        l->sea = true;
        l->size = 2.0f * kSeaFar;
        l->wind = 6.0f;
        l->choppiness = 0.5f;
        if (lua_istable(L, 1)) {
            read(L, 1, *l);
            edge(L, 1, *l);
        }
        shape(*l);
        const float level = l->waves.seaLevel;
        if (m_onWater)
            m_onWater(glm::vec2(-1.0e5f), glm::vec2(1.0e5f), l->bank, [level](const glm::vec2&, float& out) {
                out = level;
                return true;
            });
        if (m_app) l->renderer = std::make_unique<OceanRenderer>(*m_app, kSeaCells, kSeaNear, kSeaFar);
        lua_pushinteger(L, l->id);
        m_lakes.push_back(std::move(l));
        return 1;
    });
    // water.river{path = {Vec, ...}, width, flow, waveSpeed, ripples, wind, direction, choppiness, foam, shallows, bank} -> id
    // flow: m/s down the middle on flat ground (kRiverFlow); waveSpeed: how fast its waves
    // travel, times the sea's (kRiverWaveSpeed). The player's graphics.waterFlow scales both.
    // The path is terrain.river's (its points sit at the water's height).
    vm.registerFunction("water", "river", [this, &vm, read, edge](lua_State* L) {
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
        l->flow = std::clamp(ScriptVM::fieldNumber(L, 1, "flow", kRiverFlow), 0.0f, 10.0f);
        l->waveSpeed = std::clamp(ScriptVM::fieldNumber(L, 1, "waveSpeed", kRiverWaveSpeed), 0.0f, 2.0f);
        l->waves.speed = l->waveSpeed * m_flowSetting;
        l->ripples = std::clamp(ScriptVM::fieldNumber(L, 1, "ripples", 1.0f), 0.0f, 4.0f);
        read(L, 1, *l);
        edge(L, 1, *l);
        lua_pushinteger(L, finishRiver(std::move(l)));
        return 1;
    });
    // water.set(id, {level, wind, direction, choppiness}); a river's also {flow, waveSpeed}
    vm.registerFunction("water", "set", [this, read](lua_State* L) {
        Lake* l = find(int(luaL_checkinteger(L, 1)));
        if (!l) return luaL_error(L, "water.set: no lake %d", int(luaL_checkinteger(L, 1)));
        luaL_checktype(L, 2, LUA_TTABLE);
        read(L, 2, *l);
        if (l->river()) {
            l->waves.seaLevel = 0.0f; // its path holds the heights
            l->flow = std::clamp(ScriptVM::fieldNumber(L, 2, "flow", l->flow), 0.0f, 10.0f); // drawn again next frame
            l->waveSpeed = std::clamp(ScriptVM::fieldNumber(L, 2, "waveSpeed", l->waveSpeed), 0.0f, 2.0f);
            l->waves.speed = l->waveSpeed * m_flowSetting;
        }
        shape(*l);
        return 0;
    });
    // water.remove(id)
    vm.registerFunction("water", "remove", [this](lua_State* L) {
        const int id = int(luaL_checkinteger(L, 1));
        eraseIf([id](const Lake& l) { return l.id == id; });
        return 0;
    });
    // water.height(x, z) -> the surface's height there now, or nil (no lake)
    vm.registerFunction("water", "height", [this](lua_State* L) {
        float h = 0.0f;
        if (height(glm::vec2(float(luaL_checknumber(L, 1)), float(luaL_checknumber(L, 2))), h)) lua_pushnumber(L, static_cast<lua_Number>(h));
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
        if (height(glm::vec2(p.x, p.z), h)) lua_pushnumber(L, static_cast<lua_Number>(h - p.y));
        else lua_pushnil(L);
        return 1;
    });
    // water.lakes() -> how many there are
    vm.registerFunction("water", "lakes", [this](lua_State* L) {
        lua_pushinteger(L, lua_Integer(m_lakes.size()));
        return 1;
    });
}

} // namespace khy
