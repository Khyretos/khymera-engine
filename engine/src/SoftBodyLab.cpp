#include "khy/SoftBodyLab.h"

#include <glm/gtc/matrix_transform.hpp>

#include <algorithm>
#include <cmath>

namespace khy::softlab {

namespace {

// Six tets per cell, the same split as PhysicsModule::buildGridBox (FEMFX
// accepts its orientation), on a grid indexed (x, y, z).
void addCellTets(std::vector<std::array<uint32_t, 4>>& tets, uint32_t v0, uint32_t v1, uint32_t v2, uint32_t v3, uint32_t v4,
                 uint32_t v5, uint32_t v6, uint32_t v7) {
    tets.push_back({ v0, v1, v2, v6 });
    tets.push_back({ v0, v2, v3, v6 });
    tets.push_back({ v0, v3, v7, v6 });
    tets.push_back({ v0, v7, v4, v6 });
    tets.push_back({ v0, v4, v5, v6 });
    tets.push_back({ v0, v5, v1, v6 });
}

// The elliptical grid mapping square -> disc (C. Fong, "Analytical methods for
// squaring the disc", 2014): smooth, keeps the grid's orientation.
glm::vec2 squareToDisc(float u, float v) {
    return { u * std::sqrt(std::max(0.0f, 1.0f - 0.5f * v * v)), v * std::sqrt(std::max(0.0f, 1.0f - 0.5f * u * u)) };
}

float smooth01(float s) {
    s = std::clamp(s, 0.0f, 1.0f);
    return s * s * (3.0f - 2.0f * s);
}

// Keeps only the tets `keep` says, drops vertices nothing uses, renumbers.
TetMeshData compact(const TetMeshData& in, const std::vector<bool>& keepTet, std::vector<uint32_t>* oldToNew) {
    std::vector<uint32_t> remap(in.vertices.size(), UINT32_MAX);
    TetMeshData out;
    for (size_t t = 0; t < in.tets.size(); ++t) {
        if (!keepTet[t]) continue;
        std::array<uint32_t, 4> tet{};
        for (int j = 0; j < 4; ++j) {
            const uint32_t o = in.tets[t][static_cast<size_t>(j)];
            if (remap[o] == UINT32_MAX) {
                remap[o] = static_cast<uint32_t>(out.vertices.size());
                out.vertices.push_back(in.vertices[o]);
            }
            tet[static_cast<size_t>(j)] = remap[o];
        }
        out.tets.push_back(tet);
    }
    if (oldToNew) *oldToNew = std::move(remap);
    return out;
}

} // namespace

std::vector<Segment> humanoidSegments(float height) {
    const float s = height / 1.8f;
    auto p = [s](float x, float y, float z) { return glm::vec3(x, y, z) * s; };
    // Left is +X (the body faces +Z, up is +Y).
    return {
        { "pelvis", p(0.0f, 0.92f, 0.0f), p(0.0f, 1.08f, 0.0f), 0.15f * s },
        { "chest", p(0.0f, 1.08f, 0.0f), p(0.0f, 1.44f, 0.0f), 0.16f * s },
        { "head", p(0.0f, 1.52f, 0.0f), p(0.0f, 1.76f, 0.0f), 0.1f * s },
        { "upper_arm_l", p(0.21f, 1.42f, 0.0f), p(0.25f, 1.14f, 0.04f), 0.05f * s },
        { "forearm_l", p(0.25f, 1.14f, 0.04f), p(0.23f, 1.17f, 0.32f), 0.042f * s },
        { "upper_arm_r", p(-0.21f, 1.42f, 0.0f), p(-0.24f, 1.13f, 0.0f), 0.05f * s },
        { "forearm_r", p(-0.24f, 1.13f, 0.0f), p(-0.26f, 0.87f, 0.02f), 0.042f * s },
        { "thigh_l", p(0.1f, 0.94f, 0.0f), p(0.11f, 0.52f, 0.0f), 0.075f * s },
        { "shin_l", p(0.11f, 0.52f, 0.0f), p(0.11f, 0.09f, 0.0f), 0.055f * s },
        { "thigh_r", p(-0.1f, 0.94f, 0.0f), p(-0.11f, 0.52f, 0.0f), 0.075f * s },
        { "shin_r", p(-0.11f, 0.52f, 0.0f), p(-0.11f, 0.09f, 0.0f), 0.055f * s },
    };
}

int findSegment(const std::vector<Segment>& segments, const std::string& name) {
    for (size_t i = 0; i < segments.size(); ++i)
        if (segments[i].name == name) return static_cast<int>(i);
    return -1;
}

glm::mat4 segmentFrame(const Segment& s) {
    const glm::vec3 y = glm::normalize(s.b - s.a);
    glm::vec3 ref(0.0f, 0.0f, 1.0f);
    if (std::fabs(glm::dot(y, ref)) > 0.9f) ref = glm::vec3(0.0f, 1.0f, 0.0f);
    const glm::vec3 z = glm::normalize(ref - y * glm::dot(y, ref));
    const glm::vec3 x = glm::cross(y, z); // right-handed: keeps the tets' orientation
    glm::mat4 m(1.0f);
    m[0] = glm::vec4(x, 0.0f);
    m[1] = glm::vec4(y, 0.0f);
    m[2] = glm::vec4(z, 0.0f);
    m[3] = glm::vec4(s.a, 1.0f);
    return m;
}

Cage buildMuscleCage(const Segment& s, const CageOptions& o) {
    Cage cage;
    const int cross = std::max(2, o.crossCells + (o.crossCells & 1));
    const float length = glm::length(s.b - s.a);
    // Cells along the bone at most ~2.5x as long as they are wide: longer
    // tets fail FEMFX's aspect-ratio check (FmFinishTetMeshInit returns -1).
    const float across = 2.0f * s.radius / static_cast<float>(cross);
    const float cell = std::min(std::max(0.01f, o.cellSize), 2.5f * across);
    const int along = std::max(2, static_cast<int>(std::lround(length / cell)));
    const int dim = cross + 1, dimY = along + 1;
    cage.restFrame = segmentFrame(s);
    auto index = [&](int x, int y, int z) { return static_cast<uint32_t>((z * dimY + y) * dim + x); };
    const float inner = std::clamp(o.boneFraction, 0.0f, 1.0f) + 1e-4f;
    for (int z = 0; z < dim; ++z)
        for (int y = 0; y < dimY; ++y)
            for (int x = 0; x < dim; ++x) {
                const float u = 2.0f * static_cast<float>(x) / static_cast<float>(cross) - 1.0f;
                const float v = 2.0f * static_cast<float>(z) / static_cast<float>(cross) - 1.0f;
                const glm::vec2 d = squareToDisc(u, v) * s.radius;
                const float w = length * static_cast<float>(y) / static_cast<float>(along);
                cage.mesh.vertices.push_back(glm::vec3(cage.restFrame * glm::vec4(d.x, w, d.y, 1.0f)));
                if (std::fabs(u) <= inner && std::fabs(v) <= inner) cage.pinned.push_back(index(x, y, z));
            }
    for (int cz = 0; cz < cross; ++cz)
        for (int cy = 0; cy < along; ++cy)
            for (int cx = 0; cx < cross; ++cx)
                addCellTets(cage.mesh.tets, index(cx, cy, cz), index(cx + 1, cy, cz), index(cx + 1, cy + 1, cz), index(cx, cy + 1, cz),
                            index(cx, cy, cz + 1), index(cx + 1, cy, cz + 1), index(cx + 1, cy + 1, cz + 1), index(cx, cy + 1, cz + 1));
    return cage;
}

HeldMesh buildSword(const SwordOptions& o) {
    HeldMesh out;
    const int nx = 2, ny = std::max(4, o.cellsAlong), nz = 1;
    const float total = o.gripLength + o.bladeLength;
    auto index = [&](int x, int y, int z) { return static_cast<uint32_t>((z * (ny + 1) + y) * (nx + 1) + x); };
    for (int z = 0; z <= nz; ++z)
        for (int y = 0; y <= ny; ++y)
            for (int x = 0; x <= nx; ++x) {
                const float fy = static_cast<float>(y) / static_cast<float>(ny);
                const float py = fy * total;
                // The blade narrows to a point over its last 15%.
                const float taper = py > o.gripLength + 0.85f * o.bladeLength
                                        ? std::max(0.15f, (total - py) / (0.15f * o.bladeLength))
                                        : (py < o.gripLength ? 0.6f : 1.0f);
                const float px = (static_cast<float>(x) / static_cast<float>(nx) - 0.5f) * o.width * taper;
                const float pz = (static_cast<float>(z) / static_cast<float>(nz) - 0.5f) * o.thickness;
                out.mesh.vertices.emplace_back(px, py, pz);
                if (py <= o.gripLength + 1e-4f) out.grip.push_back(index(x, y, z));
            }
    for (int cz = 0; cz < nz; ++cz)
        for (int cy = 0; cy < ny; ++cy)
            for (int cx = 0; cx < nx; ++cx)
                addCellTets(out.mesh.tets, index(cx, cy, cz), index(cx + 1, cy, cz), index(cx + 1, cy + 1, cz), index(cx, cy + 1, cz),
                            index(cx, cy, cz + 1), index(cx + 1, cy, cz + 1), index(cx + 1, cy + 1, cz + 1), index(cx, cy + 1, cz + 1));
    return out;
}

HeldMesh buildShield(const ShieldOptions& o) {
    const int n = std::max(4, o.cells);
    const float r = 0.5f * o.diameter;
    TetMeshData grid;
    auto index = [&](int x, int y, int z) { return static_cast<uint32_t>((z * (n + 1) + y) * (n + 1) + x); };
    for (int z = 0; z <= 1; ++z)
        for (int y = 0; y <= n; ++y)
            for (int x = 0; x <= n; ++x)
                grid.vertices.emplace_back((static_cast<float>(x) / static_cast<float>(n) - 0.5f) * o.diameter,
                                           (static_cast<float>(y) / static_cast<float>(n) - 0.5f) * o.diameter,
                                           (static_cast<float>(z) - 0.5f) * o.thickness);
    std::vector<bool> keep;
    for (int cy = 0; cy < n; ++cy)
        for (int cx = 0; cx < n; ++cx) {
            const glm::vec2 c((static_cast<float>(cx) + 0.5f) / static_cast<float>(n) - 0.5f,
                              (static_cast<float>(cy) + 0.5f) / static_cast<float>(n) - 0.5f);
            const bool in = glm::length(c * o.diameter) <= r;
            addCellTets(grid.tets, index(cx, cy, 0), index(cx + 1, cy, 0), index(cx + 1, cy + 1, 0), index(cx, cy + 1, 0), index(cx, cy, 1),
                        index(cx + 1, cy, 1), index(cx + 1, cy + 1, 1), index(cx, cy + 1, 1));
            for (int k = 0; k < 6; ++k) keep.push_back(in);
        }
    HeldMesh out;
    out.mesh = compact(grid, keep, nullptr);
    for (uint32_t i = 0; i < out.mesh.vertices.size(); ++i) {
        const glm::vec3& v = out.mesh.vertices[i];
        if (v.z < 0.0f && glm::length(glm::vec2(v.x, v.y)) <= o.gripRadius + 1e-4f) out.grip.push_back(i);
    }
    return out;
}

Resistance fleshResistance() { return {}; }
Resistance woodResistance() { return { 2500.0f, 0.5f, 3000.0f }; }

bool pointInTet(const glm::vec3& p, const glm::vec3& a, const glm::vec3& b, const glm::vec3& c, const glm::vec3& d, glm::vec4* weights) {
    const glm::mat3 m(b - a, c - a, d - a);
    const float det = glm::determinant(m);
    if (std::fabs(det) < 1e-15f) return false;
    const glm::vec3 l = glm::inverse(m) * (p - a);
    const float l0 = 1.0f - l.x - l.y - l.z;
    constexpr float eps = -1e-4f;
    if (l.x < eps || l.y < eps || l.z < eps || l0 < eps) return false;
    if (weights) *weights = glm::vec4(l0, l.x, l.y, l.z);
    return true;
}

void stepArrow(Arrow& a, float dt, const std::function<TissueHit(const glm::vec3&)>& query,
               const std::function<void(const glm::vec3&, const glm::vec3&, int)>& push, const ArrowStepOptions& o) {
    if (a.stuck || dt <= 0.0f) return;
    const int samples = std::max(2, o.samples);
    const float segment = a.length / static_cast<float>(samples);
    const int substeps = std::max(1, static_cast<int>(std::ceil(a.speed * dt / std::max(1e-4f, o.maxStep))));
    const float h = dt / static_cast<float>(substeps);
    struct Inside {
        glm::vec3 p;
        int object;
        float force;
    };
    std::vector<Inside> inside;
    for (int s = 0; s < substeps && !a.stuck; ++s) {
        glm::vec3 v = a.dir * a.speed;
        v.y -= o.gravity * h;
        a.speed = glm::length(v);
        if (a.speed > 1e-6f) a.dir = v / a.speed;

        inside.clear();
        float force = 0.0f;
        bool head = false;
        for (int k = 0; k < samples; ++k) {
            const glm::vec3 p = a.tip - a.dir * (segment * static_cast<float>(k));
            const TissueHit hit = query(p);
            if (hit.object < 0) continue;
            float f = hit.resistance.friction * segment;
            if (k == 0) {
                head = true;
                f += hit.resistance.cut + hit.resistance.quadratic * a.speed * a.speed;
            }
            inside.push_back({ p, hit.object, f });
            force += f;
        }
        if (head && a.entrySpeed < 0.0f) a.entrySpeed = a.speed;
        if (inside.empty() && a.shaftInside && a.exitSpeed < 0.0f) a.exitSpeed = a.speed;
        a.headInside = head;
        a.shaftInside = !inside.empty();

        const float dv = force / std::max(1e-6f, a.mass) * h;
        if (dv >= a.speed && !inside.empty()) {
            // Stops in here: all its momentum goes into the material.
            const float scale = a.mass * a.speed / std::max(1e-6f, force);
            for (const Inside& in : inside)
                if (push) push(in.p, a.dir * (in.force * scale), in.object);
            a.speed = 0.0f;
            a.stuck = true;
            a.stuckIn = inside.front().object;
            return;
        }
        for (const Inside& in : inside)
            if (push) push(in.p, a.dir * (in.force * h), in.object);
        a.speed -= dv;
        a.tip += a.dir * (a.speed * h);
        if (a.tip.y <= 0.0f || a.tip.z <= o.wallZ) {
            a.tip.y = std::max(a.tip.y, 0.0f);
            a.tip.z = std::max(a.tip.z, o.wallZ);
            a.speed = 0.0f;
            a.stuck = true;
            a.stuckIn = -1;
        }
    }
}

float Swing::angleAt(float t) const {
    if (t <= 0.0f) return startAngle;
    // Speeding up all the way to the stop, as a real cut: fastest where it lands.
    if (t < swingSeconds) return startAngle + (endAngle - startAngle) * std::pow(t / swingSeconds, 1.6f);
    t -= swingSeconds;
    if (t < holdSeconds) return endAngle;
    t -= holdSeconds;
    if (t < returnSeconds) return endAngle + (startAngle - endAngle) * smooth01(t / returnSeconds);
    return startAngle;
}

glm::mat4 Swing::gripAt(float t) const {
    const glm::vec3 toTarget = glm::normalize(target - shoulder);
    const glm::vec3 d = glm::vec3(glm::rotate(glm::mat4(1.0f), angleAt(t), axis) * glm::vec4(toTarget, 0.0f));
    const glm::vec3 y = glm::normalize(d);
    const glm::vec3 z = -glm::normalize(axis);
    const glm::vec3 x = glm::cross(y, z); // the edge that leads the swing
    glm::mat4 m(1.0f);
    m[0] = glm::vec4(x, 0.0f);
    m[1] = glm::vec4(y, 0.0f);
    m[2] = glm::vec4(z, 0.0f);
    m[3] = glm::vec4(shoulder + y * armLength, 1.0f);
    return m;
}

bool SleepTimer::feed(float maxSpeed, float dt, const SleepRule& rule) {
    if (m_slept) return false;
    m_still = maxSpeed < rule.speed ? m_still + dt : 0.0f;
    if (m_still < rule.seconds) return false;
    m_slept = true;
    return true;
}

} // namespace khy::softlab
