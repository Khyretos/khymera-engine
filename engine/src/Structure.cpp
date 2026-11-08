// Structures made of boxes (kke::makeStructure, kke/RigidFracture.h).
#include "kke/RigidFracture.h"
#include "kke/VoronoiFracture.h"
#include "kke/VoxelTets.h"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <map>
#include <utility>

namespace kke {

bool structureMaterial(const std::string& name, RigidFracture::Material& out) {
    // name, density kg/m^3, hit strength N s/m^2, pressed / pulled / slid MPa.
    struct Row {
        const char* name;
        float density, strength, compression, tension, shear;
    };
    // Stone, concrete and brick are weak pulled (no rebar): a balcony or a
    // slab that loses a support snaps by bending. Brick joints (mortar)
    // are weaker still. Steel takes everything; wood bends well.
    static constexpr Row kRows[] = {
        { "stone", 2500.0f, 1500.0f, 20.0f, 1.0f, 2.0f },   { "concrete", 2400.0f, 1200.0f, 25.0f, 1.2f, 2.5f },
        { "brick", 1900.0f, 900.0f, 10.0f, 0.4f, 0.8f },    { "wood", 600.0f, 400.0f, 10.0f, 20.0f, 1.5f },
        { "steel", 7850.0f, 1.0e9f, 250.0f, 250.0f, 150.0f }, { "glass", 2500.0f, 120.0f, 50.0f, 3.0f, 3.0f },
    };
    for (const Row& r : kRows)
        if (name == r.name) {
            out.name = r.name;
            out.density = r.density;
            out.strength = r.strength;
            out.limits.compression = r.compression * 1e6f;
            out.limits.tension = r.tension * 1e6f;
            out.limits.shear = r.shear * 1e6f;
            return true;
        }
    return false;
}

namespace {

TetMeshData boxTets(const glm::vec3& size, float cell) {
    std::vector<glm::vec3> p;
    for (int i = 0; i < 8; ++i) p.push_back(glm::vec3(i & 1, (i >> 1) & 1, (i >> 2) & 1) * size - size * 0.5f);
    const std::vector<uint32_t> idx = { 0, 2, 1, 1, 2, 3, 4, 5, 6, 5, 7, 6, 0, 1, 4, 1, 5, 4, 2, 6, 3, 3, 6, 7, 0, 4, 2, 2, 4, 6, 1, 3, 5, 3, 7, 5 };
    const glm::vec3 n = glm::ceil(size / cell);
    const size_t cells = size_t(n.x) * size_t(n.y) * size_t(n.z);
    VoxelTetMesh vm = voxelizeToTets(p, idx, cell, std::min<size_t>(cells + 8, 40000));
    return std::move(vm.mesh);
}

// Where two boxes meet face to face: the axis, which side, and the plane.
struct Contact {
    int axis = -1;
    float plane = 0.0f;
};

Contact touching(const StructurePart& a, const StructurePart& b, float eps) {
    const glm::vec3 amin = a.centre - a.size * 0.5f, amax = a.centre + a.size * 0.5f;
    const glm::vec3 bmin = b.centre - b.size * 0.5f, bmax = b.centre + b.size * 0.5f;
    for (int k = 0; k < 3; ++k) {
        if (std::fabs(amax[k] - bmin[k]) > eps) continue;
        bool overlap = true;
        for (int o = 0; o < 3; ++o)
            if (o != k && std::min(amax[o], bmax[o]) - std::max(amin[o], bmin[o]) <= eps) overlap = false;
        if (overlap) return { k, amax[k] };
    }
    return {};
}

} // namespace

RigidFracture makeStructure(const std::vector<StructurePart>& parts, std::vector<RigidFracture::Material> materials, const StructureOptions& options) {
    RigidFracture out;
    if (materials.empty()) materials.emplace_back();
    std::vector<uint32_t> first(parts.size() + 1, 0);
    float cellOf = options.cell;
    for (size_t pi = 0; pi < parts.size(); ++pi) {
        const StructurePart& part = parts[pi];
        first[pi] = uint32_t(out.chunks.size());
        const float smallest = std::min({ part.size.x, part.size.y, part.size.z });
        const float cell = std::max(0.01f, std::min(options.cell, smallest * 0.5f));
        cellOf = std::min(cellOf, cell);
        TetMeshData mesh = boxTets(part.size, cell);
        std::vector<uint32_t> chunkOfTet(mesh.tets.size(), 0);
        if (part.chunk > 0.0f) {
            FractureSeedOptions o;
            o.pattern = FracturePattern::Voronoi;
            o.chunkSize = part.chunk;
            o.seed = part.seed;
            o.maxPieces = options.maxPiecesPerPart;
            BakedFracture baked = bakeFracture(mesh, o);
            mesh = std::move(baked.cut.mesh);
            chunkOfTet = std::move(baked.cut.chunkOfTet);
        }
        RigidFracture f = makeRigidFracture(mesh, chunkOfTet, 1.0f, options.shrink);
        const uint32_t base = uint32_t(out.chunks.size());
        const uint8_t mat = uint8_t(std::min<size_t>(part.material, materials.size() - 1));
        for (RigidFracture::Chunk& c : f.chunks) {
            for (glm::vec3& p : c.hull) p += part.centre;
            for (glm::vec3& p : c.crackFaces) p += part.centre;
            for (glm::vec3& p : c.outerFaces) p += part.centre;
            for (uint32_t& nb : c.crackFaceNeighbour) nb += base;
            c.centre += part.centre;
            c.material = mat;
            c.anchor = part.anchor;
            out.chunks.push_back(std::move(c));
        }
        for (RigidFracture::Bond b : f.bonds) {
            b.a += base;
            b.b += base;
            b.centre += part.centre;
            out.bonds.push_back(b);
        }
    }
    first[parts.size()] = uint32_t(out.chunks.size());

    // Bonds between boxes: each outside triangle of a piece of one box,
    // lying on the shared face, is bonded to the piece of the other box
    // whose outside triangle covers its middle.
    const float eps = 1e-3f + 0.25f * cellOf;
    for (size_t i = 0; i < parts.size(); ++i)
        for (size_t j = 0; j < parts.size(); ++j) {
            if (i == j) continue;
            const Contact c = touching(parts[i], parts[j], 1e-3f + 0.01f * cellOf);
            if (c.axis < 0) continue;
            const int u = (c.axis + 1) % 3, v = (c.axis + 2) % 3;
            struct Tri {
                glm::vec2 p[3];
                uint32_t chunk;
            };
            auto onPlane = [&](uint32_t chunk, float facing, auto&& visit) {
                const std::vector<glm::vec3>& f = out.chunks[chunk].outerFaces;
                for (size_t t = 0; t + 2 < f.size(); t += 3) {
                    if (std::fabs(f[t][c.axis] - c.plane) > eps || std::fabs(f[t + 1][c.axis] - c.plane) > eps || std::fabs(f[t + 2][c.axis] - c.plane) > eps)
                        continue;
                    const glm::vec3 n = glm::cross(f[t + 1] - f[t], f[t + 2] - f[t]);
                    if (n[c.axis] * facing <= 0.0f) continue;
                    visit(f[t], f[t + 1], f[t + 2]);
                }
            };
            std::vector<Tri> theirs;
            for (uint32_t cb = first[j]; cb < first[j + 1]; ++cb)
                onPlane(cb, -1.0f, [&](const glm::vec3& a, const glm::vec3& b, const glm::vec3& d) {
                    theirs.push_back({ { glm::vec2(a[u], a[v]), glm::vec2(b[u], b[v]), glm::vec2(d[u], d[v]) }, cb });
                });
            if (theirs.empty()) continue;
            std::map<std::pair<uint32_t, uint32_t>, std::pair<float, glm::vec3>> joined; // (mine, theirs) -> area, area x centre
            for (uint32_t ca = first[i]; ca < first[i + 1]; ++ca)
                onPlane(ca, 1.0f, [&](const glm::vec3& a, const glm::vec3& b, const glm::vec3& d) {
                    const glm::vec3 mid3 = (a + b + d) / 3.0f;
                    const glm::vec2 m(mid3[u], mid3[v]);
                    const float area = 0.5f * glm::length(glm::cross(b - a, d - a));
                    for (const Tri& t : theirs) {
                        // Barycentric test, a little generous so shared edges count.
                        const glm::vec2 e0 = t.p[1] - t.p[0], e1 = t.p[2] - t.p[0], q = m - t.p[0];
                        const float det = e0.x * e1.y - e0.y * e1.x;
                        if (std::fabs(det) < 1e-12f) continue;
                        const float s = (q.x * e1.y - q.y * e1.x) / det, r = (e0.x * q.y - e0.y * q.x) / det;
                        if (s < -1e-4f || r < -1e-4f || s + r > 1.0001f) continue;
                        auto& [sum, at] = joined[{ ca, t.chunk }];
                        sum += area;
                        at += mid3 * area;
                        break;
                    }
                });
            glm::vec3 normal(0.0f);
            normal[c.axis] = 1.0f;
            for (const auto& [pair, val] : joined) {
                RigidFracture::Bond b;
                b.a = std::min(pair.first, pair.second);
                b.b = std::max(pair.first, pair.second);
                b.area = val.first;
                b.centre = val.second / std::max(val.first, 1e-12f);
                b.normal = pair.first < pair.second ? normal : -normal;
                out.bonds.push_back(b);
            }
        }
    std::sort(out.bonds.begin(), out.bonds.end(), [](const RigidFracture::Bond& x, const RigidFracture::Bond& y) {
        return x.a != y.a ? x.a < y.a : x.b < y.b;
    });
    out.bondsOfChunk.assign(out.chunks.size(), {});
    for (uint32_t k = 0; k < out.bonds.size(); ++k) {
        out.bondsOfChunk[out.bonds[k].a].push_back(k);
        out.bondsOfChunk[out.bonds[k].b].push_back(k);
    }
    if (!out.bonds.empty()) {
        std::vector<float> areas;
        for (const RigidFracture::Bond& b : out.bonds) areas.push_back(b.area);
        std::nth_element(areas.begin(), areas.begin() + std::ptrdiff_t(areas.size() / 2), areas.end());
        out.minBondArea = 0.25f * areas[areas.size() / 2];
    }
    out.materials = std::move(materials);
    // A hit breaks a bond as easily as its weaker side.
    for (RigidFracture::Bond& b : out.bonds)
        b.health = std::min(out.materials[out.chunks[b.a].material].strength, out.materials[out.chunks[b.b].material].strength);
    return out;
}

} // namespace kke
