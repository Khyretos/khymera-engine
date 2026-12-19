// Car bodies that dent like metal and tyres that flex (khy/VehicleFlex.h, task 200 step 1).
#include "khy/VehicleFlex.h"

#include "khy/VoxelTets.h"

#include <glm/gtc/constants.hpp>
#include <glm/gtc/quaternion.hpp>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <unordered_set>

namespace khy {

namespace {

// A corner of the soup: as made, and now (dented).
struct Corner {
    ModelVertex rest;
    glm::vec3 pos{ 0.0f }, nrm{ 0.0f, 1.0f, 0.0f };
};
struct Tri {
    Corner c[3];
};

// A corner's place to a hundredth of a millimetre: the soup's copies of one corner (a flat-shaded model keeps one per
// face) are one place.
std::array<int64_t, 3> placeOf(const glm::vec3& p) {
    return { int64_t(std::llround(double(p.x) * 1e5)), int64_t(std::llround(double(p.y) * 1e5)), int64_t(std::llround(double(p.z) * 1e5)) };
}

uint64_t mixBits(uint64_t h, uint64_t v) {
    h ^= v + 0x9e3779b97f4a7c15ull + (h << 6) + (h >> 2);
    h ^= h >> 31;
    h *= 0xbf58476d1ce4e5b9ull;
    return h ^ (h >> 29);
}

// An edge by its two ends' places, either way round. Two edges that hash the same only get one more cut: never a crack.
uint64_t edgeKey(const glm::vec3& a, const glm::vec3& b) {
    std::array<int64_t, 3> p = placeOf(a), q = placeOf(b);
    if (q < p) std::swap(p, q);
    uint64_t h = 0x84222325cbf29ce4ull;
    for (int64_t x : p) h = mixBits(h, uint64_t(x));
    for (int64_t x : q) h = mixBits(h, uint64_t(x));
    return h;
}

// The middle of an edge: its place the same from either end (so both faces that share it cut it at one point).
ModelVertex middle(const ModelVertex& a, const ModelVertex& b) {
    ModelVertex m = a;
    m.position = (a.position + b.position) * 0.5f;
    const glm::vec3 n = a.normal + b.normal;
    const float len = glm::length(n);
    m.normal = len > 1e-6f ? n / len : a.normal;
    m.uv = (a.uv + b.uv) * 0.5f;
    m.weights = (a.weights + b.weights) * 0.5f;
    return m;
}

float length2(const glm::vec3& v) { return glm::dot(v, v); }

Corner middleOf(const Corner& a, const Corner& b) {
    Corner m;
    m.rest = middle(a.rest, b.rest);
    m.pos = (a.pos + b.pos) * 0.5f; // on the edge as it is dented now
    const glm::vec3 n = a.nrm + b.nrm;
    const float len = glm::length(n);
    m.nrm = len > 1e-6f ? n / len : a.nrm;
    return m;
}

// One pass of splitting: each triangle split on any edge some face has split already (`cut`), else, when `inReach`, on
// its longest edge while that is longer than sqrt(`longest2`). `count` is the body's triangles: no new long edge is
// cut past `maxTriangles`. Edges are measured and named on the made shape, so the soup's copies of one edge (in any
// part) are split alike. True when anything was split.
template <typename InReach>
bool refinePass(std::vector<Tri>& work, InReach inReach, float longest2, size_t& count, size_t maxTriangles, std::unordered_set<uint64_t>& cut) {
    bool changed = false;
    std::vector<Tri> next;
    next.reserve(work.size() + work.size() / 2);
    for (const Tri& t : work) {
        int pick = -1;
        float pickLength = -1.0f;
        for (int e = 0; e < 3 && !cut.empty(); ++e) { // an edge a neighbour cut: cut it here too, or a dent opens a crack
            const glm::vec3& a = t.c[e].rest.position;
            const glm::vec3& b = t.c[(e + 1) % 3].rest.position;
            const float l = length2(b - a);
            if (l > 1e-12f && l > pickLength && cut.count(edgeKey(a, b))) {
                pick = e;
                pickLength = l;
            }
        }
        if (pick < 0 && count < maxTriangles && inReach(t)) { // else its longest edge, while it is too long
            for (int e = 0; e < 3; ++e) {
                const float l = length2(t.c[(e + 1) % 3].rest.position - t.c[e].rest.position);
                if (l > pickLength) {
                    pick = e;
                    pickLength = l;
                }
            }
            if (pickLength > longest2) cut.insert(edgeKey(t.c[pick].rest.position, t.c[(pick + 1) % 3].rest.position));
            else pick = -1;
        }
        if (pick < 0) {
            next.push_back(t);
            continue;
        }
        const Corner& a = t.c[pick];
        const Corner& b = t.c[(pick + 1) % 3];
        const Corner& c = t.c[(pick + 2) % 3];
        const Corner m = middleOf(a, b);
        next.push_back({ { a, m, c } }); // both halves wind as the triangle did
        next.push_back({ { m, b, c } });
        ++count;
        changed = true;
    }
    work.swap(next);
    return changed;
}

// The turn that takes unit `from` onto unit `to`.
glm::quat turnBetween(const glm::vec3& from, const glm::vec3& to) {
    const float c = std::clamp(glm::dot(from, to), -1.0f, 1.0f);
    if (c > 0.99999f) return glm::quat(1.0f, 0.0f, 0.0f, 0.0f);
    if (c < -0.99999f) {
        glm::vec3 side = glm::cross(from, glm::vec3(1.0f, 0.0f, 0.0f));
        if (length2(side) < 1e-6f) side = glm::cross(from, glm::vec3(0.0f, 1.0f, 0.0f));
        return glm::angleAxis(glm::pi<float>(), glm::normalize(side));
    }
    return glm::angleAxis(std::acos(c), glm::normalize(glm::cross(from, to)));
}

float smooth01(float x) {
    x = std::clamp(x, 0.0f, 1.0f);
    return x * x * (3.0f - 2.0f * x);
}

} // namespace

std::vector<ModelVertex> refineToSoup(const ModelMesh& mesh, float maxEdge, size_t maxTriangles) {
    std::vector<Tri> work;
    work.reserve(mesh.indices.size() / 3);
    for (size_t i = 0; i + 2 < mesh.indices.size(); i += 3) {
        const uint32_t a = mesh.indices[i], b = mesh.indices[i + 1], c = mesh.indices[i + 2];
        if (a >= mesh.vertices.size() || b >= mesh.vertices.size() || c >= mesh.vertices.size()) continue;
        Tri t;
        const uint32_t corner[3] = { a, b, c };
        for (int k = 0; k < 3; ++k) {
            t.c[k].rest = mesh.vertices[corner[k]];
            t.c[k].pos = t.c[k].rest.position;
            t.c[k].nrm = t.c[k].rest.normal;
        }
        work.push_back(t);
    }
    size_t count = work.size();
    std::unordered_set<uint64_t> cut;
    const float longest2 = maxEdge > 0.0f ? maxEdge * maxEdge : 1e30f;
    for (int pass = 0; pass < 64; ++pass)
        if (!refinePass(work, [](const Tri&) { return true; }, longest2, count, maxTriangles, cut)) break;
    std::vector<ModelVertex> soup;
    soup.reserve(work.size() * 3);
    for (const Tri& t : work) soup.insert(soup.end(), { t.c[0].rest, t.c[1].rest, t.c[2].rest });
    return soup;
}

size_t DentedBody::triangles() const {
    size_t n = 0;
    for (const std::vector<ModelVertex>& part : rest) n += part.size() / 3;
    return n;
}

DentedBody makeDentedBody(const ModelData& body) {
    DentedBody out;
    for (const ModelMesh& mesh : body.meshes) {
        std::vector<ModelVertex> soup = refineToSoup(mesh, 0.0f, 0); // its own triangles, unshared
        std::vector<glm::vec3> p, n;
        p.reserve(soup.size());
        n.reserve(soup.size());
        for (const ModelVertex& v : soup) {
            p.push_back(v.position);
            n.push_back(v.normal);
        }
        out.rest.push_back(std::move(soup));
        out.positions.push_back(std::move(p));
        out.normals.push_back(std::move(n));
        out.skinned.push_back(mesh.skinned ? 1 : 0);
    }
    return out;
}

size_t refineNear(DentedBody& body, const glm::vec3& point, float reach, float maxEdge, size_t maxTriangles) {
    if (maxEdge <= 0.0f || reach <= 0.0f) return 0;
    const size_t before = body.triangles();
    size_t count = before;
    const float near2 = (reach + maxEdge) * (reach + maxEdge);
    // In reach: any of the triangle (as dented now) within the dent's radius and an edge of it (a door of four corners
    // hit in its middle has no corner near the hit).
    auto inReach = [&](const Tri& t) { return length2(closestPointOnTriangle(point, t.c[0].pos, t.c[1].pos, t.c[2].pos) - point) <= near2; };
    // Every part (bar skinned ones) at once, passes over all of them sharing the cut edges: two parts that meet (paint
    // and trim) are split alike where they meet.
    std::vector<std::vector<Tri>> parts(body.rest.size());
    bool any = false;
    for (size_t p = 0; p < parts.size() && p < body.positions.size() && p < body.normals.size(); ++p) {
        if (p < body.skinned.size() && body.skinned[p]) continue;
        const size_t n = std::min({ body.rest[p].size(), body.positions[p].size(), body.normals[p].size() }) / 3 * 3;
        parts[p].resize(n / 3);
        for (size_t i = 0; i < n; ++i) parts[p][i / 3].c[i % 3] = { body.rest[p][i], body.positions[p][i], body.normals[p][i] };
        for (size_t t = 0; t < parts[p].size() && !any; ++t) any = inReach(parts[p][t]);
    }
    if (!any) return 0;
    std::unordered_set<uint64_t> cut;
    for (int pass = 0; pass < 64; ++pass) {
        bool changed = false;
        for (std::vector<Tri>& work : parts)
            if (!work.empty()) changed = refinePass(work, inReach, maxEdge * maxEdge, count, maxTriangles, cut) || changed;
        if (!changed) break;
    }
    for (size_t p = 0; p < parts.size(); ++p) {
        if (parts[p].empty()) continue;
        std::vector<ModelVertex>& rest = body.rest[p];
        std::vector<glm::vec3>& pos = body.positions[p];
        std::vector<glm::vec3>& nrm = body.normals[p];
        rest.clear();
        pos.clear();
        nrm.clear();
        for (const Tri& t : parts[p])
            for (const Corner& c : t.c) {
                rest.push_back(c.rest);
                pos.push_back(c.pos);
                nrm.push_back(c.nrm);
            }
    }
    return count - before;
}

float metalDentShape(float distance, float radius) {
    if (radius <= 0.0f || distance >= radius) return 0.0f;
    return smooth01((1.0f - distance / radius) / 0.6f);
}

bool dentMetal(DentedBody& body, const glm::vec3& point, const glm::vec3& direction, float depth, float radius, float maxDepth, float maxEdge,
               size_t maxTriangles) {
    if (radius <= 0.0f || depth <= 0.0f || length2(direction) < 1e-12f) return false;
    refineNear(body, point, radius, maxEdge, maxTriangles); // enough corners there to bend
    const glm::vec3 dir = glm::normalize(direction);
    bool any = false;
    for (size_t p = 0; p < body.positions.size() && p < body.rest.size(); ++p) {
        std::vector<glm::vec3>& pos = body.positions[p];
        const std::vector<ModelVertex>& rest = body.rest[p];
        std::vector<uint8_t> moved(pos.size(), 0);
        bool partMoved = false;
        for (size_t i = 0; i < pos.size() && i < rest.size(); ++i) {
            const float f = metalDentShape(glm::length(pos[i] - point), radius);
            if (f <= 0.0f) continue;
            glm::vec3 next = pos[i] + dir * (depth * f);
            const glm::vec3 off = next - rest[i].position; // metal stops giving: never past maxDepth from where it was made
            const float len = glm::length(off);
            if (maxDepth > 0.0f && len > maxDepth) next = rest[i].position + off * (maxDepth / len);
            pos[i] = next;
            moved[i] = 1;
            partMoved = true;
        }
        if (!partMoved) continue;
        any = true;
        // The faces that moved: their corners' normals turned as the face turned (smooth parts stay smooth).
        std::vector<glm::vec3>& normals = body.normals[p];
        for (size_t t = 0; t + 2 < pos.size() && t + 2 < rest.size(); t += 3) {
            if (!moved[t] && !moved[t + 1] && !moved[t + 2]) continue;
            const glm::vec3 was = glm::cross(rest[t + 1].position - rest[t].position, rest[t + 2].position - rest[t].position);
            const glm::vec3 now = glm::cross(pos[t + 1] - pos[t], pos[t + 2] - pos[t]);
            if (length2(was) < 1e-20f || length2(now) < 1e-20f) continue;
            const glm::quat turn = turnBetween(glm::normalize(was), glm::normalize(now));
            for (size_t k = t; k < t + 3; ++k) normals[k] = glm::normalize(turn * rest[k].normal);
        }
    }
    return any;
}

float tyreDeflection(const TyreFlex& flex, float load, float pressureBar, float radius) {
    if (load <= 0.0f || radius <= 0.0f) return 0.0f;
    const float k = flex.carcass + flex.stiffness * std::max(0.0f, pressureBar) / std::max(0.1f, flex.pressure);
    const float squash = load / std::max(1.0f, k) * std::max(0.0f, flex.scale);
    return std::min(squash, flex.most * radius * (1.0f - std::clamp(flex.rim, 0.0f, 1.0f)));
}

WheelShape measureWheel(const ModelData& wheel) {
    WheelShape s;
    for (const ModelMesh& mesh : wheel.meshes)
        for (const ModelVertex& v : mesh.vertices) {
            s.radius = std::max(s.radius, std::sqrt(v.position.y * v.position.y + v.position.z * v.position.z));
            s.halfWidth = std::max(s.halfWidth, std::fabs(v.position.x));
        }
    return s;
}

bool flexTyre(const ModelData& wheel, const WheelShape& shape, const TyreFlex& flex, const glm::vec3& down, float deflection,
              std::vector<std::vector<glm::vec3>>& positions) {
    positions.resize(wheel.meshes.size());
    for (size_t m = 0; m < wheel.meshes.size(); ++m) {
        positions[m].resize(wheel.meshes[m].vertices.size());
        for (size_t i = 0; i < positions[m].size(); ++i) positions[m][i] = wheel.meshes[m].vertices[i].position;
    }
    glm::vec3 dn(0.0f, down.y, down.z); // the road's way, across the axle
    const float dl = glm::length(dn);
    const float R = shape.radius;
    if (dl < 1e-6f || R <= 0.0f || deflection <= 1e-6f) return false;
    dn /= dl;
    const float d = std::min(deflection, 0.9f * R);
    const float rimR = std::clamp(flex.rim, 0.0f, 0.95f) * R;
    const float flat = R - d; // the road, from the wheel's middle
    // The squash reaches round the tread past the patch itself (about three times its half angle, 70 degrees at most).
    const float patch = std::acos(std::clamp(flat / R, -1.0f, 1.0f));
    const float reach = std::cos(std::min(glm::radians(70.0f), std::max(3.0f * patch, glm::radians(12.0f))));
    for (std::vector<glm::vec3>& part : positions)
        for (glm::vec3& p : part) {
            const glm::vec3 q(0.0f, p.y, p.z);
            const float r = glm::length(q);
            if (r <= rimR || r < 1e-6f) continue; // the rim keeps its shape
            const float s = glm::dot(q, dn);       // how far towards the road
            const float around = smooth01((s / r - reach) / std::max(1e-4f, 1.0f - reach));
            if (around <= 0.0f) continue;
            const float u = std::clamp((r - rimR) / std::max(1e-6f, R - rimR), 0.0f, 1.0f); // 0 at the rim .. 1 at the tread
            float sNow = s - d * around * u;
            sNow = std::min(sNow, flat); // nothing of it below the road: the patch lies flat
            p += dn * (sNow - s);
            // The sidewalls bulge out along the axle, the most halfway up them, where the tyre is squashed.
            if (shape.halfWidth > 1e-6f) p.x += (p.x / shape.halfWidth) * flex.bulge * d * around * 4.0f * u * (1.0f - u);
        }
    return true;
}

} // namespace khy
