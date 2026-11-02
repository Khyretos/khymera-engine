#include "kke/LightProbes.h"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <fstream>
#include <utility>

namespace kke {

namespace {

constexpr float kPi = 3.14159265358979f;
constexpr char kMagic[8] = { 'K', 'K', 'P', 'R', 'O', 'B', 'E', '1' };
// A ray that hits within this of where it started began inside a solid.
constexpr float kInsideDistance = 0.02f;

} // namespace

std::vector<glm::vec3> LightProbeGrid::directions(int count) {
    std::vector<glm::vec3> out;
    const int n = std::max(count, 1);
    out.reserve(static_cast<size_t>(n));
    const float golden = kPi * (3.0f - std::sqrt(5.0f));
    for (int i = 0; i < n; ++i) {
        const float y = 1.0f - 2.0f * (static_cast<float>(i) + 0.5f) / static_cast<float>(n);
        const float r = std::sqrt(std::max(0.0f, 1.0f - y * y));
        const float phi = golden * static_cast<float>(i);
        out.emplace_back(r * std::cos(phi), y, r * std::sin(phi));
    }
    return out;
}

LightProbeGrid LightProbeGrid::layout(const ProbeBakeSettings& s) {
    LightProbeGrid g;
    const glm::vec3 lo = glm::min(s.min, s.max), hi = glm::max(s.min, s.max);
    const glm::vec3 size = hi - lo;
    float spacing = std::max(s.spacing, 0.05f);
    glm::ivec3 dims;
    for (;;) {
        dims = glm::ivec3(glm::floor(size / spacing)) + 1;
        if (static_cast<long long>(dims.x) * dims.y * dims.z <= ProbeBakeSettings::kMaxProbes) break;
        spacing *= 1.25f;
    }
    g.m_dims = dims;
    g.m_min = lo;
    for (int a = 0; a < 3; ++a) g.m_cell[a] = dims[a] > 1 ? size[a] / static_cast<float>(dims[a] - 1) : spacing;
    g.m_probes.assign(static_cast<size_t>(dims.x) * static_cast<size_t>(dims.y) * static_cast<size_t>(dims.z), Coeffs{});
    g.m_inside.assign(g.m_probes.size(), 0);
    g.m_sunShare.assign(g.m_probes.size(), 0.0f);
    return g;
}

LightProbeGrid::Coeffs LightProbeGrid::traceProbe(size_t i, const ProbeScene& scene, const ProbeBakeSettings& s, const std::vector<glm::vec3>& dirs,
                                                  int bounce, const LightProbeGrid* previous, bool& insideSolid, float& sunShare,
                                                  const std::atomic<bool>* cancel, bool* cancelled) const {
    const float weight = 4.0f * kPi / static_cast<float>(dirs.size()); // each direction's share of the sphere
    const float sunStrength = glm::dot(scene.sun, glm::vec3(1.0f));
    const int x = static_cast<int>(i % static_cast<size_t>(m_dims.x));
    const int y = static_cast<int>((i / static_cast<size_t>(m_dims.x)) % static_cast<size_t>(m_dims.y));
    const int z = static_cast<int>(i / (static_cast<size_t>(m_dims.x) * static_cast<size_t>(m_dims.y)));
    const glm::vec3 origin = probePosition(x, y, z);
    glm::vec3 L[4] = { glm::vec3(0.0f), glm::vec3(0.0f), glm::vec3(0.0f), glm::vec3(0.0f) };
    int inside = 0;
    float sunPart = 0.0f; // the constant term's share that came from the key light, as luminance
    const auto luma = [](const glm::vec3& v) { return v.r * 0.2126f + v.g * 0.7152f + v.b * 0.0722f; };
    for (const glm::vec3& d : dirs) {
        if (cancel && cancel->load(std::memory_order_relaxed)) {
            if (cancelled) *cancelled = true;
            return Coeffs{};
        }
        glm::vec3 radiance(0.0f);
        const ProbeHit h = scene.trace ? scene.trace(origin, d, s.maxDistance) : ProbeHit{};
        if (!h.hit) {
            radiance = scene.sky ? scene.sky(d) : glm::vec3(0.0f);
        } else if (h.distance < kInsideDistance) {
            ++inside;
        } else {
            const glm::vec3 p = origin + d * h.distance;
            const glm::vec3 n = glm::normalize(h.normal);
            const glm::vec3 albedo = h.albedo.x < 0.0f ? glm::vec3(s.albedo) : h.albedo;
            glm::vec3 light(0.0f); // what reaches the surface, over pi (SkySH's irradiance)
            glm::vec3 sunLight(0.0f); // the part of it from the key light
            const float ndl = glm::dot(n, scene.toSun);
            if (sunStrength > 0.0f && ndl > 0.0f && scene.trace && !scene.trace(p + n * 0.02f, scene.toSun, s.maxDistance).hit)
                sunLight += scene.sun * (ndl / kPi);
            light += sunLight;
            for (const ProbeScene::Lamp& lamp : scene.lamps) {
                const glm::vec3 to = lamp.position - p;
                const float dist = glm::length(to);
                if (dist < 1e-4f || (lamp.range > 0.0f && dist >= lamp.range)) continue;
                const glm::vec3 l = to / dist;
                const float ndlLamp = glm::dot(n, l);
                if (ndlLamp <= 0.0f) continue;
                float falloff = 1.0f; // kke::Light::falloffAt, as the shaders light with it
                if (lamp.range > 0.0f) {
                    const float t = dist / lamp.range;
                    const float w = std::clamp(1.0f - t * t * t * t, 0.0f, 1.0f);
                    falloff = w * w;
                }
                if (scene.trace && scene.trace(p + n * 0.02f, l, dist - 0.05f).hit) continue;
                light += lamp.light * (falloff * ndlLamp / kPi);
            }
            if (bounce > 0 && previous && !previous->empty()) {
                const glm::vec3 bounced = previous->irradiance(p + n * 0.05f, n);
                light += bounced;
                sunLight += bounced * previous->sunShareAt(p + n * 0.05f);
            }
            radiance = albedo * light;
            sunPart += luma(albedo * sunLight) * (0.282095f * weight);
        }
        L[0] += radiance * (0.282095f * weight);
        L[1] += radiance * (0.488603f * d.y * weight);
        L[2] += radiance * (0.488603f * d.z * weight);
        L[3] += radiance * (0.488603f * d.x * weight);
    }
    insideSolid = inside * 4 > static_cast<int>(dirs.size());
    const float total = luma(L[0]);
    sunShare = total > 1e-6f ? std::clamp(sunPart / total, 0.0f, 1.0f) : 0.0f;
    // Convolved with the clamped cosine and over pi, as SkySH::project.
    return Coeffs{ L[0], L[1] * (2.0f / 3.0f), L[2] * (2.0f / 3.0f), L[3] * (2.0f / 3.0f) };
}

void LightProbeGrid::bakeRange(const ProbeScene& scene, const ProbeBakeSettings& s, int bounce, const LightProbeGrid* previous, size_t first,
                               size_t count) {
    const std::vector<glm::vec3> dirs = directions(s.rays);
    const size_t last = std::min(first + count, m_probes.size());
    for (size_t i = first; i < last; ++i) {
        bool inside = false;
        float share = 0.0f;
        m_probes[i] = traceProbe(i, scene, s, dirs, bounce, previous, inside, share);
        m_sunShare[i] = share;
        m_inside[i] = inside ? 1 : 0;
    }
}

size_t LightProbeGrid::relightRange(const ProbeScene& scene, const ProbeBakeSettings& s, size_t first, size_t count, float keep,
                                    const std::atomic<bool>* cancel) {
    if (m_probes.empty()) return 0;
    if (m_inside.size() != m_probes.size()) m_inside.assign(m_probes.size(), 0);
    if (m_sunShare.size() != m_probes.size()) m_sunShare.assign(m_probes.size(), 0.0f);
    if (m_dirs.size() != static_cast<size_t>(std::max(s.rays, 1))) m_dirs = directions(s.rays);
    const std::vector<glm::vec3>& dirs = m_dirs;
    keep = std::clamp(keep, 0.0f, 0.99f);
    const size_t last = std::min(first + count, m_probes.size());
    size_t relit = 0;
    for (size_t i = first; i < last; ++i, ++relit) {
        bool inside = false, cancelled = false;
        float share = 0.0f;
        const Coeffs fresh = traceProbe(i, scene, s, dirs, 1, this, inside, share, cancel, &cancelled);
        if (cancelled) return relit;
        m_inside[i] = inside ? 1 : 0;
        if (!inside) {
            for (size_t k = 0; k < 4; ++k) m_probes[i][k] = glm::mix(fresh[k], m_probes[i][k], keep);
            m_sunShare[i] = glm::mix(share, m_sunShare[i], keep);
            continue;
        }
        // In a solid: its neighbours' light as they are now (a closed door's far side, a wall moved onto it).
        const int x = static_cast<int>(i % static_cast<size_t>(m_dims.x));
        const int y = static_cast<int>((i / static_cast<size_t>(m_dims.x)) % static_cast<size_t>(m_dims.y));
        const int z = static_cast<int>(i / (static_cast<size_t>(m_dims.x) * static_cast<size_t>(m_dims.y)));
        Coeffs sum{};
        float shareSum = 0.0f;
        int n = 0;
        const glm::ivec3 o[6] = { { 1, 0, 0 }, { -1, 0, 0 }, { 0, 1, 0 }, { 0, -1, 0 }, { 0, 0, 1 }, { 0, 0, -1 } };
        for (const glm::ivec3& d : o) {
            const glm::ivec3 q = glm::ivec3(x, y, z) + d;
            if (q.x < 0 || q.y < 0 || q.z < 0 || q.x >= m_dims.x || q.y >= m_dims.y || q.z >= m_dims.z) continue;
            const size_t j = index(q.x, q.y, q.z);
            if (m_inside[j]) continue;
            for (size_t k = 0; k < 4; ++k) sum[k] += m_probes[j][k];
            shareSum += m_sunShare[j];
            ++n;
        }
        if (n > 0) {
            for (size_t k = 0; k < 4; ++k) m_probes[i][k] = sum[k] / static_cast<float>(n);
            m_sunShare[i] = shareSum / static_cast<float>(n);
        }
    }
    return relit;
}

void LightProbeGrid::finishBounce() {
    m_invalid = 0;
    for (uint8_t v : m_inside) m_invalid += v;
    if (m_invalid == 0 || m_invalid == static_cast<int>(m_probes.size())) return;
    // Grow the valid light into the probes inside solids, a ring at a time.
    std::vector<uint8_t> filled(m_inside.size());
    for (size_t i = 0; i < filled.size(); ++i) filled[i] = m_inside[i] ? 0 : 1;
    for (bool changed = true; changed;) {
        changed = false;
        std::vector<uint8_t> next = filled;
        for (int z = 0; z < m_dims.z; ++z)
            for (int y = 0; y < m_dims.y; ++y)
                for (int x = 0; x < m_dims.x; ++x) {
                    const size_t i = index(x, y, z);
                    if (filled[i]) continue;
                    Coeffs sum{};
                    float shareSum = 0.0f;
                    int n = 0;
                    const glm::ivec3 o[6] = { { 1, 0, 0 }, { -1, 0, 0 }, { 0, 1, 0 }, { 0, -1, 0 }, { 0, 0, 1 }, { 0, 0, -1 } };
                    for (const glm::ivec3& d : o) {
                        const glm::ivec3 q = glm::ivec3(x, y, z) + d;
                        if (q.x < 0 || q.y < 0 || q.z < 0 || q.x >= m_dims.x || q.y >= m_dims.y || q.z >= m_dims.z) continue;
                        const size_t j = index(q.x, q.y, q.z);
                        if (!filled[j]) continue;
                        for (int k = 0; k < 4; ++k) sum[static_cast<size_t>(k)] += m_probes[j][static_cast<size_t>(k)];
                        shareSum += m_sunShare[j];
                        ++n;
                    }
                    if (n == 0) continue;
                    for (int k = 0; k < 4; ++k) m_probes[i][static_cast<size_t>(k)] = sum[static_cast<size_t>(k)] / static_cast<float>(n);
                    m_sunShare[i] = shareSum / static_cast<float>(n);
                    next[i] = 1;
                    changed = true;
                }
        filled = std::move(next);
    }
}

LightProbeGrid LightProbeGrid::bake(const ProbeScene& scene, const ProbeBakeSettings& settings) {
    LightProbeGrid previous;
    for (int b = 0; b < std::max(settings.bounces, 1); ++b) {
        LightProbeGrid g = layout(settings);
        g.bakeRange(scene, settings, b, b > 0 ? &previous : nullptr, 0, g.m_probes.size());
        g.finishBounce();
        previous = std::move(g);
    }
    return previous;
}

glm::vec3 LightProbeGrid::evaluate(const Coeffs& c, const glm::vec3& n) {
    const glm::vec3 r = c[0] * 0.282095f + (c[1] * n.y + c[2] * n.z + c[3] * n.x) * 0.488603f;
    return glm::max(r, glm::vec3(0.0f));
}

glm::vec3 LightProbeGrid::irradiance(const glm::vec3& position, const glm::vec3& normal) const {
    if (m_probes.empty()) return glm::vec3(0.0f);
    const glm::vec3 t = glm::clamp((position - m_min) / m_cell, glm::vec3(0.0f), glm::vec3(m_dims - 1));
    const glm::ivec3 base = glm::min(glm::ivec3(glm::floor(t)), glm::max(m_dims - 2, glm::ivec3(0)));
    const glm::vec3 f = glm::clamp(t - glm::vec3(base), glm::vec3(0.0f), glm::vec3(1.0f));
    Coeffs c{};
    for (int k = 0; k < 8; ++k) {
        const glm::ivec3 o(k & 1, (k >> 1) & 1, (k >> 2) & 1);
        const glm::ivec3 q = glm::min(base + o, m_dims - 1);
        const float w = (o.x ? f.x : 1.0f - f.x) * (o.y ? f.y : 1.0f - f.y) * (o.z ? f.z : 1.0f - f.z);
        const Coeffs& p = at(q.x, q.y, q.z);
        for (size_t j = 0; j < 4; ++j) c[j] += p[j] * w;
    }
    return evaluate(c, normal);
}

float LightProbeGrid::sunShareAt(const glm::vec3& position) const {
    if (m_probes.empty() || m_sunShare.size() != m_probes.size()) return 0.0f;
    const glm::vec3 t = glm::clamp((position - m_min) / m_cell, glm::vec3(0.0f), glm::vec3(m_dims - 1));
    const glm::ivec3 base = glm::min(glm::ivec3(glm::floor(t)), glm::max(m_dims - 2, glm::ivec3(0)));
    const glm::vec3 f = glm::clamp(t - glm::vec3(base), glm::vec3(0.0f), glm::vec3(1.0f));
    float s = 0.0f;
    for (int k = 0; k < 8; ++k) {
        const glm::ivec3 o(k & 1, (k >> 1) & 1, (k >> 2) & 1);
        const glm::ivec3 q = glm::min(base + o, m_dims - 1);
        const float w = (o.x ? f.x : 1.0f - f.x) * (o.y ? f.y : 1.0f - f.y) * (o.z ? f.z : 1.0f - f.z);
        s += m_sunShare[index(q.x, q.y, q.z)] * w;
    }
    return s;
}

bool LightProbeGrid::save(const std::string& path) const {
    std::ofstream f(path, std::ios::binary);
    if (!f || m_probes.empty()) return false;
    f.write(kMagic, sizeof(kMagic));
    const int32_t dims[3] = { m_dims.x, m_dims.y, m_dims.z };
    const float box[6] = { m_min.x, m_min.y, m_min.z, m_cell.x, m_cell.y, m_cell.z };
    f.write(reinterpret_cast<const char*>(dims), sizeof(dims));
    f.write(reinterpret_cast<const char*>(box), sizeof(box));
    f.write(reinterpret_cast<const char*>(m_probes.data()), static_cast<std::streamsize>(m_probes.size() * sizeof(Coeffs)));
    // Since the living sky: each probe's sun share after them. Older readers stop before it.
    if (m_sunShare.size() == m_probes.size())
        f.write(reinterpret_cast<const char*>(m_sunShare.data()), static_cast<std::streamsize>(m_sunShare.size() * sizeof(float)));
    return static_cast<bool>(f);
}

bool LightProbeGrid::load(const std::string& path) {
    std::ifstream f(path, std::ios::binary);
    char magic[sizeof(kMagic)] = {};
    int32_t dims[3] = {};
    float box[6] = {};
    if (!f.read(magic, sizeof(magic)) || std::memcmp(magic, kMagic, sizeof(kMagic)) != 0) return false;
    if (!f.read(reinterpret_cast<char*>(dims), sizeof(dims)) || !f.read(reinterpret_cast<char*>(box), sizeof(box))) return false;
    if (dims[0] < 1 || dims[1] < 1 || dims[2] < 1 || static_cast<long long>(dims[0]) * dims[1] * dims[2] > ProbeBakeSettings::kMaxProbes) return false;
    for (float v : box)
        if (!std::isfinite(v)) return false;
    std::vector<Coeffs> probes(static_cast<size_t>(dims[0]) * static_cast<size_t>(dims[1]) * static_cast<size_t>(dims[2]));
    if (!f.read(reinterpret_cast<char*>(probes.data()), static_cast<std::streamsize>(probes.size() * sizeof(Coeffs)))) return false;
    m_dims = glm::ivec3(dims[0], dims[1], dims[2]);
    m_min = glm::vec3(box[0], box[1], box[2]);
    m_cell = glm::max(glm::vec3(box[3], box[4], box[5]), glm::vec3(1e-3f));
    // The sun shares (files from before the living sky have none: 0, cloud shadows leave their light alone).
    std::vector<float> shares(probes.size(), 0.0f);
    if (!f.read(reinterpret_cast<char*>(shares.data()), static_cast<std::streamsize>(shares.size() * sizeof(float)))) shares.assign(probes.size(), 0.0f);
    for (float& v : shares) v = std::isfinite(v) ? std::clamp(v, 0.0f, 1.0f) : 0.0f;
    m_probes = std::move(probes);
    m_sunShare = std::move(shares);
    m_inside.assign(m_probes.size(), 0);
    m_invalid = 0;
    return true;
}

} // namespace kke
