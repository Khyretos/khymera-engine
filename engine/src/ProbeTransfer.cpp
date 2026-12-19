// Credit: see khy/LightProbes.h.
#include "khy/ProbeTransfer.h"
#include "khy/Index.h"
#include "khy/SpotLight.h"

#include <algorithm>
#include <cmath>
#include <unordered_map>
#include <utility>

namespace khy {

namespace {

constexpr float kPi = 3.14159265358979f;
// As LightProbes.cpp: a ray that hits within this of where it started began inside a solid.
constexpr float kInsideDistance = 0.02f;

// The nine real spherical harmonics (bands 0-2) at a unit direction; the first four are the ones
// the probes keep (c0, y, z, x), in the order and with the constants LightProbes.cpp uses.
std::array<float, 9> sh9(const glm::vec3& d) {
    return { 0.282095f,
             0.488603f * d.y,
             0.488603f * d.z,
             0.488603f * d.x,
             1.092548f * d.x * d.y,
             1.092548f * d.y * d.z,
             0.315392f * (3.0f * d.z * d.z - 1.0f),
             1.092548f * d.x * d.z,
             0.546274f * (d.x * d.x - d.y * d.y) };
}

float luma(const glm::vec3& v) { return v.r * 0.2126f + v.g * 0.7152f + v.b * 0.0722f; }

// A patch's key: its cell of patchSize and the side it faces (the normal's biggest axis and sign).
uint64_t patchKey(const glm::vec3& p, const glm::vec3& n, float size) {
    const glm::ivec3 c = glm::ivec3(glm::floor(p / size));
    const glm::vec3 a = glm::abs(n);
    const int axis = a.x >= a.y && a.x >= a.z ? 0 : (a.y >= a.z ? 1 : 2);
    const uint64_t face = khy::toIndex(axis * 2 + (n[axis] < 0.0f ? 1 : 0));
    const auto field = [](int v) { return static_cast<uint64_t>(static_cast<uint32_t>(v + (1 << 19)) & 0xFFFFFu); };
    return (field(c.x) << 43) | (field(c.y) << 23) | (field(c.z) << 3) | face;
}

} // namespace

void ProbeTransfer::weigh(const LightProbeGrid& grid, Patch& p) {
    std::array<size_t, 8> probes{};
    grid.weights(p.position + p.normal * 0.05f, &p.normal, probes, p.weights);
    for (size_t k = 0; k < 8; ++k) p.probes[k] = static_cast<uint32_t>(probes[k]);
}

bool ProbeTransfer::matches(const LightProbeGrid& grid) const {
    return !empty() && grid.dims() == m_dims && grid.min() == m_min && grid.cell() == m_cell;
}

size_t ProbeTransfer::bytes() const {
    return m_patches.size() * sizeof(Patch) + m_samples.size() * sizeof(glm::vec3) + m_probeLinks.size() * sizeof(uint32_t) +
           m_links.size() * sizeof(Link) + m_sky.size() * sizeof(m_sky[0]) + m_inside.size() + m_fills.size() * sizeof(Fill) +
           m_fillFrom.size() * sizeof(uint32_t) + m_sunSeen.size() * sizeof(float) * 2;
}

ProbeTransfer ProbeTransfer::build(const LightProbeGrid& grid, const ProbeScene& scene, const ProbeBakeSettings& s,
                                   const ProbeTransferSettings& t) {
    ProbeTransfer out;
    out.begin(grid, scene, s, t);
    out.buildMore(grid, scene, grid.probes().size());
    return out;
}

void ProbeTransfer::begin(const LightProbeGrid& grid, const ProbeScene& scene, const ProbeBakeSettings& s, const ProbeTransferSettings& t) {
    *this = ProbeTransfer{};
    if (grid.empty()) return;
    m_dims = grid.dims();
    m_min = grid.min();
    m_cell = grid.cell();
    m_geometry = scene.geometry;
    m_bake = s;
    m_maxDistance = s.maxDistance;
    m_rays = std::max(s.rays, 1);
    m_dirs = LightProbeGrid::directions(m_rays);
    m_patchSize = std::max(t.patchSize, 0.05f);
    m_patchReach = m_patchSize;
    m_maxSamples = static_cast<uint32_t>(std::clamp(t.shadowSamples, 1, 16));
    m_sunTurnDegrees = std::max(t.sunTurnDegrees, 0.0f);
    m_sunRayBudget = std::max(t.sunRayBudget, 0);
    m_lampMoveTolerance = std::max(t.lampMoveTolerance, 0.0f);
    m_buildProbes = grid.probes().size();
    m_next = 0;
    m_probeLinks.assign(m_buildProbes + 1, 0);
    m_sky.assign(m_buildProbes, {});
    m_inside.assign(m_buildProbes, 0);
}

bool ProbeTransfer::buildMore(const LightProbeGrid& grid, const ProbeScene& scene, size_t count) {
    if (!building()) return true;
    if (grid.dims() != m_dims || grid.min() != m_min || grid.cell() != m_cell) { // another grid now: start over for it
        begin(grid, scene, m_bake);
    }
    const std::vector<glm::vec3>& dirs = m_dirs;
    const ProbeBakeSettings& s = m_bake;
    const float weight = 4.0f * kPi / static_cast<float>(dirs.size());
    std::vector<std::pair<uint32_t, std::array<float, 4>>> hits; // this probe's rays, by patch
    const size_t last = std::min(m_buildProbes, m_next + count);
    for (size_t i = m_next; i < last; ++i) {
        const glm::ivec3 q(static_cast<int>(i % static_cast<size_t>(m_dims.x)), static_cast<int>((i / static_cast<size_t>(m_dims.x)) % static_cast<size_t>(m_dims.y)),
                           static_cast<int>(i / (static_cast<size_t>(m_dims.x) * static_cast<size_t>(m_dims.y))));
        const glm::vec3 origin = grid.probePosition(q.x, q.y, q.z);
        hits.clear();
        std::array<float, 36> sky{};
        int inside = 0;
        for (size_t r = 0; r < dirs.size(); ++r) {
            const glm::vec3& d = dirs[r];
            const std::array<float, 9> basis = sh9(d);
            const ProbeHit h = scene.trace ? scene.trace(origin, d, s.maxDistance) : ProbeHit{};
            if (!h.hit) {
                for (size_t k = 0; k < 4; ++k)
                    for (size_t j = 0; j < 9; ++j) sky[k * 9 + j] += basis[k] * basis[j] * weight;
                continue;
            }
            if (h.distance < kInsideDistance) {
                ++inside;
                continue;
            }
            const glm::vec3 p = origin + d * h.distance;
            const glm::vec3 n = glm::normalize(h.normal);
            auto [it, fresh] = m_byKey.emplace(patchKey(p, n, m_patchSize), static_cast<uint32_t>(m_building.size()));
            if (fresh) m_building.emplace_back();
            Building& b = m_building[it->second];
            b.position += p;
            b.normal += n;
            b.albedo += h.albedo.x < 0.0f ? glm::vec3(s.albedo) : h.albedo;
            b.emissive += h.emissive;
            b.count += 1.0f;
            // Shadow points spread over the patch: a hit far enough from the ones kept so far.
            if (b.samples.size() < m_maxSamples) {
                const float apart = m_patchSize * 0.3f;
                bool far = true;
                for (const glm::vec3& o : b.samples) far = far && glm::dot(o - p, o - p) > apart * apart;
                if (far) b.samples.push_back(p);
            }
            std::array<float, 4> y{};
            for (size_t k = 0; k < 4; ++k) y[k] = basis[k] * weight;
            hits.emplace_back(it->second, y);
        }
        m_inside[i] = inside * 4 > static_cast<int>(dirs.size()) ? 1 : 0;
        if (!m_inside[i]) { // a probe inside a solid takes its neighbours' light (m_fills)
            m_sky[i] = sky;
            std::sort(hits.begin(), hits.end(), [](const auto& a, const auto& b) { return a.first < b.first; });
            for (size_t h = 0; h < hits.size();) {
                Link l;
                l.patch = hits[h].first;
                for (; h < hits.size() && hits[h].first == l.patch; ++h)
                    for (size_t k = 0; k < 4; ++k) l.y[k] += hits[h].second[k];
                m_links.push_back(l);
            }
        }
        m_probeLinks[i + 1] = static_cast<uint32_t>(m_links.size());
    }
    m_next = last;
    if (building()) return false;
    finishBuild(grid);
    return true;
}

void ProbeTransfer::finishBuild(const LightProbeGrid& grid) {
    const size_t probes = m_buildProbes;
    m_patches.resize(m_building.size());
    for (size_t p = 0; p < m_building.size(); ++p) {
        const Building& b = m_building[p];
        Patch& patch = m_patches[p];
        patch.position = b.position / b.count;
        patch.normal = glm::length(b.normal) > 1e-6f ? glm::normalize(b.normal) : glm::vec3(0.0f, 1.0f, 0.0f);
        patch.albedo = b.albedo / b.count;
        patch.emissive = b.emissive / b.count;
        patch.firstSample = static_cast<uint32_t>(m_samples.size());
        patch.samples = static_cast<uint32_t>(b.samples.size());
        m_samples.insert(m_samples.end(), b.samples.begin(), b.samples.end());
        weigh(grid, patch);
    }
    m_weightsVisibility = grid.useVisibility() && grid.hasVisibility();
    m_building = {};
    m_byKey = {};

    // Probes inside solids take the mean of their filled neighbours, a ring at a time (as finishBounce).
    std::vector<uint8_t> filled(probes);
    for (size_t i = 0; i < probes; ++i) filled[i] = m_inside[i] ? 0 : 1;
    const bool anyValid = std::find(filled.begin(), filled.end(), uint8_t{ 1 }) != filled.end();
    for (bool changed = anyValid; changed;) {
        changed = false;
        std::vector<uint8_t> next = filled;
        for (size_t i = 0; i < probes; ++i) {
            if (filled[i]) continue;
            const glm::ivec3 q(static_cast<int>(i % static_cast<size_t>(m_dims.x)), static_cast<int>((i / static_cast<size_t>(m_dims.x)) % static_cast<size_t>(m_dims.y)),
                               static_cast<int>(i / (static_cast<size_t>(m_dims.x) * static_cast<size_t>(m_dims.y))));
            Fill f;
            f.probe = static_cast<uint32_t>(i);
            f.first = static_cast<uint32_t>(m_fillFrom.size());
            const glm::ivec3 o[6] = { { 1, 0, 0 }, { -1, 0, 0 }, { 0, 1, 0 }, { 0, -1, 0 }, { 0, 0, 1 }, { 0, 0, -1 } };
            for (const glm::ivec3& d : o) {
                const glm::ivec3 n = q + d;
                if (n.x < 0 || n.y < 0 || n.z < 0 || n.x >= m_dims.x || n.y >= m_dims.y || n.z >= m_dims.z) continue;
                const size_t j = grid.index(n.x, n.y, n.z);
                if (!filled[j]) continue;
                m_fillFrom.push_back(static_cast<uint32_t>(j));
                ++f.count;
            }
            if (f.count == 0) continue;
            m_fills.push_back(f);
            next[i] = 1;
            changed = true;
        }
        filled = std::move(next);
    }
    m_sunSeen.assign(m_patches.size(), 1.0f);
    m_sunNext = m_patches.size();
}

float ProbeTransfer::sunSeen(const ProbeScene& scene, uint32_t p, const glm::vec3& toSun, size_t& rays) const {
    const Patch& patch = m_patches[p];
    if (patch.samples == 0 || !scene.trace) return 1.0f;
    int seen = 0;
    for (uint32_t k = 0; k < patch.samples; ++k) {
        const glm::vec3& at = m_samples[patch.firstSample + k];
        ++rays;
        if (!scene.trace(at + patch.normal * 0.02f, toSun, m_maxDistance).hit) ++seen;
    }
    return static_cast<float>(seen) / static_cast<float>(patch.samples);
}

float ProbeTransfer::lampSeen(const ProbeScene& scene, uint32_t p, const glm::vec3& lamp, float range, bool inverseSquare, size_t& rays,
                              uint16_t& seen) const {
    // The lamp's light on the patch for unit intensity: the mean over its
    // points of falloff x facing / pi, each point's shadow ray tested (as the bake lights a hit).
    const Patch& patch = m_patches[p];
    seen = 0xFFFF;
    if (patch.samples == 0) return 0.0f;
    float sum = 0.0f;
    for (uint32_t k = 0; k < patch.samples; ++k) {
        const glm::vec3& at = m_samples[patch.firstSample + k];
        const glm::vec3 to = lamp - at;
        const float dist = glm::length(to);
        if (dist < 1e-4f || (range > 0.0f && dist >= range)) continue;
        const glm::vec3 l = to / dist;
        const float ndl = glm::dot(patch.normal, l);
        if (ndl <= 0.0f) continue;
        const float falloff = lampFalloff(dist, range, inverseSquare); // as LightProbes.cpp
        if (scene.trace) {
            ++rays;
            if (scene.trace(at + patch.normal * 0.02f, l, dist - 0.05f).hit) {
                seen = static_cast<uint16_t>(seen & ~(1u << k));
                continue;
            }
        }
        sum += falloff * ndl / kPi;
    }
    return sum / static_cast<float>(patch.samples);
}

float ProbeTransfer::lampWeigh(uint32_t p, const glm::vec3& lamp, float range, bool inverseSquare, uint16_t seen) const {
    // lampSeen without the rays: the points last found in shadow stay in shadow.
    const Patch& patch = m_patches[p];
    if (patch.samples == 0) return 0.0f;
    float sum = 0.0f;
    for (uint32_t k = 0; k < patch.samples; ++k) {
        if (!(seen & (1u << k))) continue;
        const glm::vec3 to = lamp - m_samples[patch.firstSample + k];
        const float dist = glm::length(to);
        if (dist < 1e-4f || (range > 0.0f && dist >= range)) continue;
        const float ndl = glm::dot(patch.normal, to) / dist;
        if (ndl <= 0.0f) continue;
        sum += lampFalloff(dist, range, inverseSquare) * ndl / kPi;
    }
    return sum / static_cast<float>(patch.samples);
}

void ProbeTransfer::update(LightProbeGrid& grid, const ProbeScene& scene) {
    m_lastRays = 0;
    if (!matches(grid)) return;
    const size_t probes = grid.m_probes.size();
    const size_t patches = m_patches.size();
    if (grid.m_sunShare.size() != probes) grid.m_sunShare.assign(probes, 0.0f);

    // The bounce weights follow probe visibility being switched (they were made with the grid's setting).
    const bool vis = grid.useVisibility() && grid.hasVisibility();
    if (vis != m_weightsVisibility) {
        for (Patch& p : m_patches) weigh(grid, p);
        m_weightsVisibility = vis;
    }

    // The sun's shadows: all at once the first time, then again a slice an update once it has turned.
    const bool sunOn = glm::dot(scene.sun, glm::vec3(1.0f)) > 0.0f && patches > 0;
    const glm::vec3 toSun = glm::length(scene.toSun) > 1e-6f ? glm::normalize(scene.toSun) : glm::vec3(0.0f, 1.0f, 0.0f);
    if (sunOn) {
        if (glm::dot(m_sunDir, m_sunDir) == 0.0f) {
            for (uint32_t p = 0; p < patches; ++p) m_sunSeen[p] = sunSeen(scene, p, toSun, m_lastRays);
            m_sunDir = toSun;
        } else if (!sunCatchingUp() && glm::dot(m_sunDir, toSun) < std::cos(glm::radians(m_sunTurnDegrees))) {
            m_sunTarget = toSun;
            m_sunNew.assign(patches, 1.0f);
            m_sunNext = 0;
        }
        if (sunCatchingUp()) {
            const size_t budget = m_sunRayBudget > 0 ? static_cast<size_t>(m_sunRayBudget) : ~size_t{ 0 };
            const size_t start = m_lastRays;
            while (m_sunNext < patches && m_lastRays - start < budget) {
                m_sunNew[m_sunNext] = sunSeen(scene, static_cast<uint32_t>(m_sunNext), m_sunTarget, m_lastRays);
                ++m_sunNext;
            }
            if (m_sunNext >= patches) {
                m_sunSeen.swap(m_sunNew);
                m_sunDir = m_sunTarget;
            }
        }
    }

    // The lamps' shadows: traced again only for a lamp that moved further than lampMoveTolerance
    // (or changed its reach); a smaller move weighs its light again at the new place, no rays.
    if (m_lamps.size() > scene.lamps.size()) m_lamps.resize(scene.lamps.size());
    const float tolerance2 = m_lampMoveTolerance * m_lampMoveTolerance;
    for (size_t l = 0; l < scene.lamps.size(); ++l) {
        const ProbeScene::Lamp& lamp = scene.lamps[l];
        if (l >= m_lamps.size()) m_lamps.emplace_back();
        LampShadow& cache = m_lamps[l];
        const auto dist2 = [](const glm::vec3& a, const glm::vec3& b) { return glm::dot(a - b, a - b); };
        const bool same = cache.range == lamp.range && cache.inverseSquare == lamp.inverseSquare;
        if (same && dist2(cache.weighedAt, lamp.position) < 1e-6f) continue;
        if (same && dist2(cache.position, lamp.position) < std::max(tolerance2, 1e-6f)) {
            cache.weighedAt = lamp.position;
            cache.lit.clear();
            for (const auto& [p, bits] : cache.seen) {
                const float g = lampWeigh(p, lamp.position, lamp.range, lamp.inverseSquare, bits);
                if (g > 0.0f) cache.lit.emplace_back(p, g);
            }
            continue;
        }
        cache.position = cache.weighedAt = lamp.position;
        cache.range = lamp.range;
        cache.inverseSquare = lamp.inverseSquare;
        cache.lit.clear();
        cache.seen.clear();
        // The reach of the place it was traced from, a tolerance wider: the weighing after a small
        // move finds the patches it then reaches in `seen`.
        const float reach = lamp.range > 0.0f ? lamp.range + m_patchReach + m_lampMoveTolerance : -1.0f;
        for (uint32_t p = 0; p < patches; ++p) {
            const glm::vec3 to = lamp.position - m_patches[p].position;
            if (reach > 0.0f && glm::dot(to, to) > reach * reach) continue;
            if (glm::dot(to, m_patches[p].normal) <= -(m_patchReach + m_lampMoveTolerance)) continue; // wholly behind it
            uint16_t bits = 0xFFFF;
            const float g = lampSeen(scene, p, lamp.position, lamp.range, lamp.inverseSquare, m_lastRays, bits);
            cache.seen.emplace_back(p, bits);
            if (g > 0.0f) cache.lit.emplace_back(p, g);
        }
    }

    // Each patch's light: the sun and lamps on it, and the bounce from the probes around it.
    m_light.assign(patches, glm::vec3(0.0f));
    m_sunLight.assign(patches, glm::vec3(0.0f));
    if (sunOn)
        for (uint32_t p = 0; p < patches; ++p) {
            const float ndl = glm::dot(m_patches[p].normal, toSun);
            if (ndl > 0.0f) m_sunLight[p] = scene.sun * (ndl / kPi * m_sunSeen[p]);
        }
    for (size_t l = 0; l < scene.lamps.size(); ++l)
        for (const auto& [p, g] : m_lamps[l].lit) {
            // G837: a spot's cone, at the patch's middle (the traced shares stay as they are when the lamp only turns)
            const glm::vec3 away = m_patches[p].position - scene.lamps[l].position;
            const float len = glm::length(away);
            const float cone = len > 1e-6f ? spotShare(scene.lamps[l].cone, away / len) : 1.0f;
            m_light[p] += scene.lamps[l].light * (g * cone);
        }
    const std::vector<LightProbeGrid::Coeffs>& old = grid.m_probes;
    const std::vector<float>& oldShare = grid.m_sunShare;
    m_rad.resize(patches);
    m_sunLuma.resize(patches);
    const float glow = std::max(scene.emissive, 0.0f);
    for (uint32_t p = 0; p < patches; ++p) {
        const Patch& patch = m_patches[p];
        LightProbeGrid::Coeffs c{};
        float share = 0.0f;
        for (size_t k = 0; k < 8; ++k) {
            const float w = patch.weights[k];
            const LightProbeGrid::Coeffs& o = old[patch.probes[k]];
            for (size_t j = 0; j < 4; ++j) c[j] += o[j] * w;
            share += oldShare[patch.probes[k]] * w;
        }
        const glm::vec3 bounced = LightProbeGrid::evaluate(c, patch.normal);
        const glm::vec3 sunLight = m_sunLight[p] + bounced * share;
        m_rad[p] = patch.albedo * (m_light[p] + m_sunLight[p] + bounced) + patch.emissive * glow;
        m_sunLuma[p] = luma(patch.albedo * sunLight);
    }

    // The sky's nine coefficients, from the same directions the probes' rays took.
    std::array<glm::vec3, 9> sky{};
    if (scene.sky) {
        const float weight = 4.0f * kPi / static_cast<float>(m_dirs.size());
        for (const glm::vec3& d : m_dirs) {
            const glm::vec3 radiance = scene.sky(d) * weight;
            const std::array<float, 9> b = sh9(d);
            for (size_t j = 0; j < 9; ++j) sky[j] += radiance * b[j];
        }
    }

    // Every probe: its sky and its patches.
    for (size_t i = 0; i < probes; ++i) {
        if (m_inside[i]) continue;
        glm::vec3 L[4] = { glm::vec3(0.0f), glm::vec3(0.0f), glm::vec3(0.0f), glm::vec3(0.0f) };
        const std::array<float, 36>& m = m_sky[i];
        for (size_t k = 0; k < 4; ++k)
            for (size_t j = 0; j < 9; ++j) L[k] += sky[j] * m[k * 9 + j];
        float sunPart = 0.0f;
        for (uint32_t li = m_probeLinks[i]; li < m_probeLinks[i + 1]; ++li) {
            const Link& link = m_links[li];
            const glm::vec3& r = m_rad[link.patch];
            L[0] += r * link.y[0];
            L[1] += r * link.y[1];
            L[2] += r * link.y[2];
            L[3] += r * link.y[3];
            sunPart += m_sunLuma[link.patch] * link.y[0];
        }
        const float total = luma(L[0]);
        grid.m_sunShare[i] = total > 1e-6f ? std::clamp(sunPart / total, 0.0f, 1.0f) : 0.0f;
        grid.m_probes[i] = LightProbeGrid::Coeffs{ L[0], L[1] * (2.0f / 3.0f), L[2] * (2.0f / 3.0f), L[3] * (2.0f / 3.0f) };
    }
    for (const Fill& f : m_fills) {
        LightProbeGrid::Coeffs sum{};
        float share = 0.0f;
        for (uint32_t k = 0; k < f.count; ++k) {
            const uint32_t j = m_fillFrom[f.first + k];
            for (size_t c = 0; c < 4; ++c) sum[c] += grid.m_probes[j][c];
            share += grid.m_sunShare[j];
        }
        const float inv = 1.0f / static_cast<float>(f.count);
        for (size_t c = 0; c < 4; ++c) grid.m_probes[f.probe][c] = sum[c] * inv;
        grid.m_sunShare[f.probe] = share * inv;
    }
}

} // namespace khy
