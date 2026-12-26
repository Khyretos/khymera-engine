// Credit: see khy/VoronoiFracture.h. Wood grain learned from Pfaff, Narain, de Joya and O'Brien 2014, "Adaptive Tearing and
// Cracking of Thin Sheets" (ACM TOG 33(4)): anisotropy, cracks weighted along a direction; idea only.
// Structures made of boxes (khy::makeStructure, khy/RigidFracture.h).
#include "khy/Parse.h"
#include "khy/RigidFracture.h"
#include "khy/BuildCommit.h"
#include "khy/DevTools.h"
#include "khy/Log.h"
#include "khy/ModelCache.h"
#include "khy/Profiler.h"
#include "khy/ImpactFracture.h"
#include "khy/MaterialLibrary.h"
#include "khy/VoronoiFracture.h"
#include "khy/VoxelTets.h"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <array>
#include <bit>
#include <cstdint>
#include <atomic>
#include <chrono>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <cstdlib>
#include <map>
#include <mutex>
#include <optional>
#include <system_error>
#include <thread>
#include <limits>
#include <utility>
#include <vector>

namespace khy {

bool structureMaterial(const MaterialInfo& m, RigidFracture::Material& out) {
    out.name = m.id;
    out.density = m.density;
    out.strength = m.hitStrength;
    out.limits.compression = m.compression * 1e6f;
    out.limits.tension = m.tension * 1e6f;
    out.limits.shear = m.shear * 1e6f;
    // How a hit cuts it: splinters along the grain, a web round the hit (glass that holds together), else shards.
    out.pattern = m.breaks == BreakStyle::Splinter                                  ? ImpactPatternKind::Splinters
                  : m.breaks == BreakStyle::Crack || m.breaks == BreakStyle::Shatter ? ImpactPatternKind::Web
                                                                                    : ImpactPatternKind::Shards;
    out.young = m.young * 1e9f;
    out.poisson = m.poisson;
    out.crushEnergy = m.crushEnergy * 1e6f;
    out.cellSpread = m.cellSpread;
    out.friction = m.rubbleFriction;
    out.restitution = m.rubbleBounce;
    out.spinLoss = m.rubbleSpinLoss;
    out.weight = m.rubbleWeight;
    out.burst = m.breaks == BreakStyle::Burst;
    out.grain = m.breaks == BreakStyle::Splinter ? std::max(1.0f, m.grain) : 1.0f;
    out.laminated = m.breaks == BreakStyle::Crack;
    out.bend = 0.0f;
    // Steel and aluminium frames bend where a big hit lands or the weight gets too much, and give only when bent far
    // (task 27): a bond between two pieces of it has the bend strength for health (makeStructure), and a used-up one
    // is a hinge (RigidBreakables), not a break. Its bonds to other things keep its hit strength: lowered to the bend
    // strength too, the brick round a Chaos Buddies wall's steel came away less (ScriptBreakables C4 and hammer tests).
    if (m.bendStrength > 0.0f && (m.breaks == BreakStyle::Bend || m.breaks == BreakStyle::Tear)) out.bend = m.bendStrength;
    return true;
}

bool structureMaterial(const std::string& name, RigidFracture::Material& out) {
    // The shared materials (khy/MaterialLibrary.h, task 220): stone, concrete, brick, wood, steel, glass and the rest.
    const MaterialInfo* m = MaterialLibrary::shared().find(name);
    return m && structureMaterial(*m, out);
}

namespace {

TetMeshData boxTets(const glm::vec3& size, float cell) {
    std::vector<glm::vec3> p;
    p.reserve(static_cast<size_t>(8));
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

// A box's outside, cut at `cell`, is two triangles per voxel face: a
// metre of wall face at 4 cm is 1250 triangles, and a building of them is
// a million vertices to move and send to the GPU every frame it falls.
// Where both triangles of a grid square on a flat face belong to the
// piece, the squares are merged into rectangles (greedy, row by row),
// two triangles each. The surface is the same; what can't be merged (a
// square the cut went across) stays as it was.
void mergeFlatFaces(std::vector<glm::vec3>& faces) {
    struct Group {
        int axis = 0;
        float plane = 0.0f, sign = 1.0f;
        std::vector<size_t> tris;
    };
    std::map<std::array<int64_t, 3>, Group> groups;
    std::vector<glm::vec3> kept;
    for (size_t t = 0; t + 2 < faces.size(); t += 3) {
        const glm::vec3 n = glm::cross(faces[t + 1] - faces[t], faces[t + 2] - faces[t]);
        const float len = glm::length(n);
        int axis = -1;
        for (int a = 0; a < 3 && len > 0.0f; ++a)
            if (std::fabs(n[a]) > 0.9999f * len) axis = a;
        if (axis < 0 || std::fabs(faces[t][axis] - faces[t + 1][axis]) > 1e-5f || std::fabs(faces[t][axis] - faces[t + 2][axis]) > 1e-5f) {
            kept.insert(kept.end(), faces.begin() + std::ptrdiff_t(t), faces.begin() + std::ptrdiff_t(t + 3));
            continue;
        }
        const float sign = n[axis] > 0.0f ? 1.0f : -1.0f;
        Group& g = groups[{ axis, int64_t(sign), int64_t(std::llround(double(faces[t][axis]) * 1e4)) }];
        g.axis = axis;
        g.plane = faces[t][axis];
        g.sign = sign;
        g.tris.push_back(t);
    }
    if (groups.empty()) return;
    for (auto& [key, g] : groups) {
        const int u = (g.axis + 1) % 3, v = (g.axis + 2) % 3;
        // Squares: two right triangles with the same box on the face that
        // leave out opposite corners of it (they share its diagonal).
        struct Square {
            float u0, v0, u1, v1;
        };
        std::vector<Square> squares;
        std::map<std::array<int64_t, 4>, std::pair<size_t, uint8_t>> half; // box -> (triangle, corner it leaves out)
        std::vector<size_t> loose;
        auto q = [](float f) { return int64_t(std::llround(double(f) * 1e5)); };
        for (size_t t : g.tris) {
            float u0 = faces[t][u], u1 = u0, v0 = faces[t][v], v1 = v0;
            for (int k = 1; k < 3; ++k) {
                u0 = std::min(u0, faces[t + size_t(k)][u]);
                u1 = std::max(u1, faces[t + size_t(k)][u]);
                v0 = std::min(v0, faces[t + size_t(k)][v]);
                v1 = std::max(v1, faces[t + size_t(k)][v]);
            }
            uint8_t used = 0;
            bool corners = u1 - u0 > 1e-5f && v1 - v0 > 1e-5f;
            for (int k = 0; k < 3 && corners; ++k) {
                const float a = faces[t + size_t(k)][u], b = faces[t + size_t(k)][v];
                const int cu = std::fabs(a - u0) < 1e-5f ? 0 : std::fabs(a - u1) < 1e-5f ? 1 : -1;
                const int cv = std::fabs(b - v0) < 1e-5f ? 0 : std::fabs(b - v1) < 1e-5f ? 1 : -1;
                if (cu < 0 || cv < 0) corners = false;
                else used = uint8_t(used | (1u << (cu + 2 * cv)));
            }
            if (!corners || std::popcount(unsigned(used)) != 3) {
                loose.push_back(t);
                continue;
            }
            const uint8_t gone = uint8_t(~used & 15u);
            const std::array<int64_t, 4> box = { q(u0), q(v0), q(u1), q(v1) };
            const auto it = half.find(box);
            if (it == half.end()) {
                half.emplace(box, std::make_pair(t, gone));
            } else if ((it->second.second | gone) == 9u || (it->second.second | gone) == 6u) {
                squares.push_back({ u0, v0, u1, v1 });
                half.erase(it);
            } else {
                loose.push_back(t);
            }
        }
        for (const auto& [box, h] : half) loose.push_back(h.first);
        std::sort(loose.begin(), loose.end()); // the same order on every machine
        for (size_t t : loose) kept.insert(kept.end(), faces.begin() + std::ptrdiff_t(t), faces.begin() + std::ptrdiff_t(t + 3));
        if (squares.empty()) continue;
        // The grid of the squares' sides (the voxel grid, where the cut left it whole).
        std::vector<float> us, vs;
        for (const Square& sq : squares) {
            us.insert(us.end(), { sq.u0, sq.u1 });
            vs.insert(vs.end(), { sq.v0, sq.v1 });
        }
        auto unique = [](std::vector<float>& x) {
            std::sort(x.begin(), x.end());
            std::vector<float> out;
            for (float f : x)
                if (out.empty() || f - out.back() > 1e-5f) out.push_back(f);
            x.swap(out);
        };
        unique(us);
        unique(vs);
        auto index = [](const std::vector<float>& x, float f) { return int(std::lower_bound(x.begin(), x.end(), f - 1e-5f) - x.begin()); };
        const int nu = int(us.size()) - 1, nv = int(vs.size()) - 1;
        std::vector<char> full(size_t(nu) * size_t(nv), 0);
        for (const Square& sq : squares) {
            const int i0 = index(us, sq.u0), i1 = index(us, sq.u1), j0 = index(vs, sq.v0), j1 = index(vs, sq.v1);
            for (int j = j0; j < j1; ++j)
                for (int i = i0; i < i1; ++i) full[size_t(j) * size_t(nu) + size_t(i)] = 1;
        }
        auto at = [&](int i, int j) {
            glm::vec3 p(0.0f);
            p[g.axis] = g.plane;
            p[u] = us[size_t(i)];
            p[v] = vs[size_t(j)];
            return p;
        };
        for (int j = 0; j < nv; ++j)
            for (int i = 0; i < nu; ++i) {
                if (!full[size_t(j) * size_t(nu) + size_t(i)]) continue;
                int w = 1;
                while (i + w < nu && full[size_t(j) * size_t(nu) + size_t(i + w)]) ++w;
                int h = 1;
                for (bool grow = true; grow && j + h < nv;) {
                    for (int k = 0; k < w; ++k)
                        if (!full[size_t(j + h) * size_t(nu) + size_t(i + k)]) grow = false;
                    if (grow) ++h;
                }
                for (int b = 0; b < h; ++b)
                    for (int k = 0; k < w; ++k) full[size_t(j + b) * size_t(nu) + size_t(i + k)] = 0;
                const glm::vec3 p00 = at(i, j), p10 = at(i + w, j), p01 = at(i, j + h), p11 = at(i + w, j + h);
                // u x v is along +axis: wound that way for a face looking along +axis.
                if (g.sign > 0.0f) kept.insert(kept.end(), { p00, p10, p11, p00, p11, p01 });
                else kept.insert(kept.end(), { p00, p11, p10, p00, p01, p11 });
            }
    }
    faces.swap(kept);
}


// One box cut exactly (StructureOptions::exact): Voronoi cells of seeds
// thrown into it at least half a piece apart, each the box clipped by the
// planes half way to the other seeds. Pieces are convex solids with flat
// faces: their crack faces are those planes, and two pieces are bonded
// over the face they share.
// A part left whole: chunk 0 and not held by the world. It is cut as its box (exactPart: 12 triangles), not voxels (a
// town tree's 4 x 5 x 4 m crown at 10 cm: 40 000 voxels, 92 ms). Anchored ones (CB's footings) keep the voxel cut and its
// bonds: as boxes bonded by face overlap their houses came down less in the same smash (blue 70-72% -> 66%, BUILD
// 24e0bcc6a), and they never fall, so they cost only once.
bool leftWhole(const StructurePart& part) { return part.chunk <= 0.0f && !part.anchor; }

RigidFracture exactPart(const StructurePart& part, size_t maxPieces, float grain) {
    RigidFracture out;
    // Grain (wood): the cells are cut in a box squeezed `grain` times along the grain and stretched back after, so
    // each piece comes out that many times longer that way (a squeeze keeps flat faces flat).
    const int axis = std::clamp(part.grainAxis, 0, 2);
    glm::vec3 stretch(1.0f);
    stretch[axis] = std::max(1.0f, grain);
    const glm::vec3 half = part.size * 0.5f / stretch;
    const ConvexSolid box = boxSolid(-half, half, 0);
    std::vector<glm::vec3> seeds;
    if (part.chunk > 0.0f) {
        const float vol = part.size.x * part.size.y * part.size.z / stretch[axis];
        const size_t want = std::clamp<size_t>(size_t(std::lround(vol / (part.chunk * part.chunk * part.chunk))), 2, std::max<size_t>(2, maxPieces));
        uint32_t s = part.seed * 2654435761u + 0x68e31da4u;
        if (!s) s = 1;
        auto next = [&s]() {
            s ^= s << 13;
            s ^= s >> 17;
            s ^= s << 5;
            return float(s >> 8) * (1.0f / float(1u << 24));
        };
        for (int round = 0;; ++round) {
            const float gap = 0.5f * part.chunk * std::pow(0.8f, float(round)); // the spacing shrinks a fifth each round
            if (seeds.size() >= want || gap <= 0.05f * part.chunk) break;
            for (size_t t = 0; t < want * 30 && seeds.size() < want; ++t) {
                const glm::vec3 q = (glm::vec3(next(), next(), next()) * 2.0f - 1.0f) * half;
                if (std::all_of(seeds.begin(), seeds.end(), [&](const glm::vec3& p) { return glm::length(p - q) >= gap; })) seeds.push_back(q);
            }
        }
    }
    std::vector<ConvexSolid> cells;
    std::vector<uint32_t> seedOf;
    if (seeds.size() >= 2) cells = voronoiCells(box, seeds, seedOf);
    if (cells.empty()) {
        cells.push_back(box);
        seedOf.push_back(0);
    }
    if (stretch[axis] > 1.0f)
        for (ConvexSolid& c : cells)
            for (ConvexPolygon& f : c.faces)
                for (glm::vec3& p : f.corners) p *= stretch;
    std::vector<uint32_t> chunkOfSeed(std::max<size_t>(seeds.size(), 1), UINT32_MAX);
    for (size_t k = 0; k < cells.size(); ++k) chunkOfSeed[seedOf[k]] = uint32_t(k);
    std::map<std::pair<uint32_t, uint32_t>, std::pair<float, glm::vec3>> joined;
    std::map<std::pair<uint32_t, uint32_t>, glm::vec3> normals;
    for (size_t k = 0; k < cells.size(); ++k) {
        RigidFracture::Chunk c;
        c.volume = cells[k].volume();
        c.centre = cells[k].centre();
        for (const ConvexPolygon& f : cells[k].faces) {
            const bool cut = (f.tag & kSiblingTag) != 0;
            const uint32_t other = cut ? chunkOfSeed[f.tag & ~kSiblingTag] : UINT32_MAX;
            std::vector<glm::vec3>& to = cut ? c.crackFaces : c.outerFaces;
            for (size_t i = 1; i + 1 < f.corners.size(); ++i) {
                to.insert(to.end(), { f.corners[0], f.corners[i], f.corners[i + 1] });
                if (cut) c.crackFaceNeighbour.push_back(other == UINT32_MAX ? uint32_t(k) : other);
            }
            if (cut && other != UINT32_MAX && other > k) {
                auto& [area, at] = joined[{ uint32_t(k), other }];
                const float a = polygonArea(f.corners);
                area += a;
                at += polygonCentre(f.corners) * a;
                normals[{ uint32_t(k), other }] = glm::normalize(glm::cross(f.corners[1] - f.corners[0], f.corners[2] - f.corners[0]));
            }
        }
        c.hull = cells[k].corners();
        out.chunks.push_back(std::move(c));
    }
    for (const auto& [pair, val] : joined) {
        RigidFracture::Bond b;
        b.a = pair.first;
        b.b = pair.second;
        b.area = val.first;
        b.centre = val.second / std::max(val.first, 1e-12f);
        b.normal = normals[pair];
        out.bonds.push_back(b);
    }
    return out;
}

} // namespace

namespace {

// A part of a bending material (steel) is cut across its length into slices about `chunk` long, each one piece,
// instead of into Voronoi pieces: a beam bends at a cross-section, and slivers of it joined round in loops by hinges
// shook the beam apart (cloud test, task 27). Its neighbours bond to the slices the usual way, where faces touch.
std::vector<StructurePart> sliceBending(const std::vector<StructurePart>& parts, const std::vector<RigidFracture::Material>& materials,
                                        std::vector<uint32_t>& givenOf) {
    std::vector<StructurePart> out;
    out.reserve(parts.size());
    givenOf.clear();
    for (const StructurePart& part : parts) {
        const uint32_t given = uint32_t(&part - parts.data());
        const RigidFracture::Material& m = materials[std::min<size_t>(part.material, materials.size() - 1)];
        const int axis = part.size.x >= part.size.y && part.size.x >= part.size.z ? 0 : part.size.y >= part.size.z ? 1 : 2;
        const size_t n = part.chunk > 0.0f && m.bend > 0.0f ? size_t(std::clamp(std::lround(part.size[axis] / part.chunk), 1L, 64L)) : 1;
        if (n < 2) {
            out.push_back(part);
            givenOf.push_back(given);
            if (m.bend > 0.0f) out.back().chunk = 0.0f;
            continue;
        }
        const float length = part.size[axis] / float(n);
        for (size_t i = 0; i < n; ++i) {
            StructurePart slice = part;
            slice.chunk = 0.0f;
            slice.size[axis] = length;
            glm::vec3 along(0.0f); // along its own (turned) axis
            along[axis] = -0.5f * part.size[axis] + (float(i) + 0.5f) * length;
            slice.centre = part.centre + part.rotation * along;
            out.push_back(slice);
            givenOf.push_back(given);
        }
    }
    return out;
}

// ---- the parts' pieces: worker threads, and kept between builds
// What a part's pieces depend on (its own frame: no place, turn or material colour).
struct PartKey {
    std::array<float, 9> f{};
    std::array<uint32_t, 3> u{};
    auto operator<=>(const PartKey&) const = default;
};

PartKey partKey(const StructurePart& part, float cell, const StructureOptions& options, float grain) {
    PartKey k;
    // leftWhole: a loose chunk-0 part is cut as its box, an anchored one as voxels: the same size, two cuts (r3: the
    // anchored build took the loose box kept just before it). Old kept records hold 0 there, the voxel cut's way.
    k.f = { part.size.x, part.size.y, part.size.z, part.chunk, cell, options.shrink, options.exact ? grain : 0.0f,
            !options.exact && leftWhole(part) ? 1.0f : 0.0f, 0.0f };
    k.u = { part.seed, uint32_t(options.maxPiecesPerPart), uint32_t(options.exact ? 1 + std::clamp(part.grainAxis, 0, 2) : 0) };
    return k;
}

// Kept pieces: about the parts of a few maps' bases; all of them go when the count passes that.
constexpr size_t kKeptParts = 4096;
std::mutex g_keptLock;
std::map<PartKey, RigidFracture> g_kept;
// When each kept part was last asked for or cut in this run (g_keptLock): a full file is written again with the
// ones used last (G7xx, Windows 13 Dec: at its 256 MB cap the file only stopped growing, so every start cut town 1's
// gardens again, 2.4 s a garden).
std::map<PartKey, uint64_t> g_lastUse;
uint64_t g_useTick = 0;

// KHY_STRUCTURE_KEEP=0 (developer builds): nothing kept, every build cuts again (the before of a load-time comparison).
bool keepingParts() {
    static const bool on = [] { const char* v = dev::env("KHY_STRUCTURE_KEEP"); return !(v && *v == '0'); }();
    return on;
}

// ---- kept parts on disk (CB load time 2026-12-07): the next start reuses them instead of cutting again (1.7 s of
// the 4-base field's 3 s build in the cloud). An append-only file next to the model cache: a header (the format's
// version and the engine commit, so a changed cutter never reuses old pieces), then one record per part. A file that
// does not match starts over; a torn last record (two games writing) ends the read there. The file stops growing at
// keptPartsBytes() (256 MB; KHY_STRUCTURE_KEEP_MB): parts past it are cut again at each start, the rest stay kept.
// (It used to be deleted at the next start once over 160 MB: CB's ring writes ~173 MB in one run, so every second
// start was cold again, 965 parts cut, arena.lua 3.7 s against 2.6 s; G-row from the Windows helper's G610 run.)
constexpr char kPartsMagic[8] = { 'K', 'H', 'Y', 'P', 'A', 'R', 'T', 'S' };
constexpr uint32_t kPartsVersion = 1; // bump when the pieces a PartKey makes change, or the record below does

// How big the kept-parts file may grow (bytes): 256 MB, or KHY_STRUCTURE_KEEP_MB (at least 16).
size_t keptPartsBytes() {
    static const size_t bytes = [] {
        const char* v = dev::env("KHY_STRUCTURE_KEEP_MB");
        const long mb = v && *v ? std::max(16L, static_cast<long>(khy::toInt64(v))) : 256L;
        return size_t(mb) << 20;
    }();
    return bytes;
}

std::string partsFile() {
    const std::string models = modelcache::folder();
    if (models.empty()) return {};
    return (std::filesystem::path(models).parent_path() / "structure-parts.bin").string();
}

// The engine the kept files were made by: its commit, and when built from no git tree ("unknown") or with changes
// ("+changes") also when this file was compiled, so another build of it never reads the old pieces (Windows 13 Dec: a
// file from an older "unknown" build matched the new one's header, loaded nothing and was kept for ever).
std::string cutterStamp() {
    std::string commit = khy::buildCommit();
    if (commit == "unknown" || commit.find('+') != std::string::npos) commit += std::string(" ") + __DATE__ + " " + __TIME__;
    return commit;
}

std::string partsHeader() {
    std::string h(kPartsMagic, sizeof kPartsMagic);
    h.append(reinterpret_cast<const char*>(&kPartsVersion), sizeof kPartsVersion);
    const std::string commit = cutterStamp();
    const uint32_t n = uint32_t(commit.size());
    h.append(reinterpret_cast<const char*>(&n), sizeof n);
    h += commit;
    return h;
}

struct PartWriter {
    std::string b;
    template <class T>
    void pod(const T& v) { b.append(reinterpret_cast<const char*>(&v), sizeof v); }
    template <class T>
    void list(const std::vector<T>& v) {
        pod(uint32_t(v.size()));
        if (!v.empty()) b.append(reinterpret_cast<const char*>(v.data()), v.size() * sizeof(T));
    }
};

struct PartReader {
    const char* p;
    const char* end;
    template <class T>
    bool pod(T& v) {
        if (size_t(end - p) < sizeof v) return false;
        std::memcpy(&v, p, sizeof v);
        p += sizeof v;
        return true;
    }
    template <class T>
    bool list(std::vector<T>& v) {
        uint32_t n = 0;
        if (!pod(n) || n > (1u << 20) || size_t(end - p) < size_t(n) * sizeof(T)) return false;
        v.resize(n);
        if (n) std::memcpy(v.data(), p, size_t(n) * sizeof(T));
        p += size_t(n) * sizeof(T);
        return true;
    }
};

void writePart(PartWriter& w, const PartKey& key, const RigidFracture& f) {
    w.pod(key);
    w.pod(uint32_t(f.chunks.size()));
    for (const RigidFracture::Chunk& c : f.chunks) {
        w.list(c.hull);
        w.pod(c.centre);
        w.pod(c.volume);
        w.list(c.crackFaces);
        w.list(c.crackFaceNeighbour);
        w.list(c.outerFaces);
        w.pod(c.material);
        w.pod(uint8_t(c.anchor ? 1 : 0));
        w.pod(c.parent);
    }
    w.pod(uint32_t(f.bonds.size()));
    for (const RigidFracture::Bond& b : f.bonds) {
        w.pod(b.a);
        w.pod(b.b);
        w.pod(b.area);
        w.pod(b.centre);
        w.pod(b.health);
        w.pod(b.normal);
    }
}

bool readPart(PartReader& r, PartKey& key, RigidFracture& f) {
    uint32_t chunks = 0, bonds = 0;
    if (!r.pod(key) || !r.pod(chunks) || chunks > (1u << 16)) return false;
    f.chunks.resize(chunks);
    for (RigidFracture::Chunk& c : f.chunks) {
        uint8_t anchor = 0;
        if (!r.list(c.hull) || !r.pod(c.centre) || !r.pod(c.volume) || !r.list(c.crackFaces) || !r.list(c.crackFaceNeighbour) ||
            !r.list(c.outerFaces) || !r.pod(c.material) || !r.pod(anchor) || !r.pod(c.parent))
            return false;
        c.anchor = anchor != 0;
    }
    if (!r.pod(bonds) || bonds > (1u << 20)) return false;
    f.bonds.resize(bonds);
    for (RigidFracture::Bond& b : f.bonds)
        if (!r.pod(b.a) || !r.pod(b.b) || !r.pod(b.area) || !r.pod(b.centre) || !r.pod(b.health) || !r.pod(b.normal) || b.a >= chunks || b.b >= chunks) return false;
    return true;
}

// A part the reader takes back (readPart's limits): one past them was written and then stopped every later read.
bool partFitsFile(const RigidFracture& f) {
    constexpr size_t kList = size_t(1) << 20;
    if (f.chunks.size() > (size_t(1) << 16) || f.bonds.size() > kList) return false;
    for (const RigidFracture::Chunk& c : f.chunks)
        if (c.hull.size() > kList || c.crackFaces.size() > kList || c.crackFaceNeighbour.size() > kList || c.outerFaces.size() > kList) return false;
    return true;
}

// Once, before the first lookup: what earlier starts cut (g_keptLock held by the caller).
void loadKeptFromDisk() {
    static bool done = false;
    if (done) return;
    done = true;
    const std::string file = partsFile();
    if (file.empty()) return;
    std::error_code ec;
    const auto size = std::filesystem::file_size(file, ec);
    if (ec || size == 0) return;
    // (over the cap, from an older engine or a smaller KHY_STRUCTURE_KEEP_MB: the parts up to it are read, the rest
    // ends like a torn record)
    std::ifstream in(file, std::ios::binary);
    std::string bytes(std::min(size_t(size), keptPartsBytes()), '\0');
    if (!in.read(bytes.data(), std::streamsize(bytes.size()))) return;
    const std::string header = partsHeader();
    if (bytes.compare(0, header.size(), header) != 0) {
        std::filesystem::remove(file, ec); // another engine build cut them
        return;
    }
    PartReader r{ bytes.data() + header.size(), bytes.data() + bytes.size() };
    int n = 0;
    const char* good = r.p; // the end of the last whole record
    bool torn = false;
    while (r.p < r.end && g_kept.size() < kKeptParts) {
        PartKey key;
        RigidFracture f;
        if (!readPart(r, key, f)) {
            torn = true;
            break;
        }
        good = r.p;
        g_kept.emplace(key, std::move(f));
        ++n;
    }
    if (n) log::get("Breakables")->info("structure: {} cut part(s) kept from earlier starts ({})", n, file);
    // A record that can't be read (torn by two games writing, or one the reader refuses) ends the read: whatever is past it
    // can never be read again, so it is cut off, and a file with nothing readable starts over (it was only appended to).
    if (torn && bytes.size() == size_t(size)) {
        const size_t keep = size_t(good - bytes.data());
        if (n == 0) std::filesystem::remove(file, ec);
        else std::filesystem::resize_file(file, keep, ec);
        log::get("Breakables")->info("structure: kept parts file {} unreadable after {} part(s): {}", file, n, n == 0 ? "started over" : "cut there");
    }
}

// After a build: the parts it cut, added to the file.
void keepOnDisk(const std::vector<std::pair<PartKey, const RigidFracture*>>& cut) {
    if (cut.empty() || !keepingParts()) return;
    const std::string file = partsFile();
    if (file.empty()) return;
    std::error_code ec;
    std::filesystem::create_directories(std::filesystem::path(file).parent_path(), ec);
    const bool fresh = !std::filesystem::exists(file, ec) || std::filesystem::file_size(file, ec) == 0;
    const size_t have = fresh ? 0 : size_t(std::filesystem::file_size(file, ec));
    PartWriter w;
    if (fresh) w.b = partsHeader();
    // up to the cap, whole records only (and only ones the reader takes back)
    bool full = false;
    for (const auto& [key, f] : cut) {
        if (!partFitsFile(*f)) continue;
        const size_t before = w.b.size();
        writePart(w, key, *f);
        if (have + w.b.size() > keptPartsBytes()) {
            w.b.resize(before);
            full = true;
            break;
        }
    }
    // Full: once a run, the file is written again with the parts used last (asked for or cut in this run, newest first),
    // up to the cap; parts no start has used lately go. (Before, a full file stopped growing and everything cut after it
    // was cut again at every start.)
    static std::atomic<bool> rewritten{ false };
    if (full && !rewritten.exchange(true)) {
        std::vector<std::pair<uint64_t, PartKey>> used;
        PartWriter all;
        all.b = partsHeader();
        {
            std::lock_guard lock(g_keptLock);
            for (const auto& [key, tick] : g_lastUse) used.emplace_back(tick, key);
            std::sort(used.begin(), used.end(), [](const auto& x, const auto& y) { return x.first > y.first; });
            for (const auto& [tick, key] : used) {
                const auto it = g_kept.find(key);
                if (it == g_kept.end() || !partFitsFile(it->second)) continue;
                const size_t before = all.b.size();
                writePart(all, key, it->second);
                if (all.b.size() > keptPartsBytes()) {
                    all.b.resize(before);
                    break;
                }
            }
        }
        const std::string tmp = file + ".new";
        {
            std::ofstream out(tmp, std::ios::binary | std::ios::trunc);
            out.write(all.b.data(), std::streamsize(all.b.size()));
            if (!out) return;
        }
        std::filesystem::remove(file, ec);
        std::filesystem::rename(tmp, file, ec);
        log::get("Breakables")->info("structure: kept parts file full, written again with the {} part(s) used last ({} MB)", used.size(),
                                     all.b.size() >> 20);
        return;
    }
    if (w.b.size() <= (fresh ? partsHeader().size() : 0)) return; // nothing fits
    std::ofstream out(file, std::ios::binary | std::ios::app);
    out.write(w.b.data(), std::streamsize(w.b.size()));
}

std::optional<RigidFracture> keptPart(const PartKey& key) {
    if (!keepingParts()) return std::nullopt;
    std::lock_guard lock(g_keptLock);
    loadKeptFromDisk();
    const auto it = g_kept.find(key);
    if (it == g_kept.end()) return std::nullopt;
    g_lastUse[key] = ++g_useTick;
    return it->second;
}

void keepPart(const PartKey& key, const RigidFracture& f) {
    if (!keepingParts()) return;
    std::lock_guard lock(g_keptLock);
    if (g_kept.size() >= kKeptParts) {
        g_kept.clear();
        g_lastUse.clear();
    }
    g_kept.emplace(key, f);
    g_lastUse[key] = ++g_useTick;
}

// ---- kept bonds between parts (CB start, G376): the bonds a structure's parts make with each other (faces that lie
// on each other, joins asked for) were found again at every start (120 ms of CB's 4 base builds in the cloud). Kept
// by a hash of everything they come from: the parts, the options and every piece's place, size and face count. A
// file of its own next to the parts: a header (format, version, engine commit) and records (hash, bonds).
constexpr char kBondsMagic[8] = { 'K', 'H', 'Y', 'B', 'O', 'N', 'D', 'S' };
constexpr uint32_t kBondsVersion = 2; // bump when the bonds the same pieces make change, or the record does
constexpr size_t kKeptBondSets = 256;
std::map<uint64_t, std::vector<RigidFracture::Bond>> g_keptBonds;

std::string bondsFile() {
    const std::string parts = partsFile();
    return parts.empty() ? std::string() : (std::filesystem::path(parts).parent_path() / "structure-bonds.bin").string();
}

std::string bondsHeader() {
    std::string h(kBondsMagic, sizeof kBondsMagic);
    h.append(reinterpret_cast<const char*>(&kBondsVersion), sizeof kBondsVersion);
    const std::string commit = cutterStamp();
    const uint32_t n = uint32_t(commit.size());
    h.append(reinterpret_cast<const char*>(&n), sizeof n);
    h += commit;
    return h;
}

struct BondHash {
    uint64_t h = 0xcbf29ce484222325ull;
    void bytes(const void* p, size_t n) {
        const auto* c = static_cast<const unsigned char*>(p);
        for (size_t i = 0; i < n; ++i) h = (h ^ c[i]) * 0x100000001b3ull;
    }
    template <class T>
    void pod(const T& v) { bytes(&v, sizeof v); }
};

uint64_t bondsKey(const std::vector<StructurePart>& given, const std::vector<StructurePart>& parts, const std::vector<uint32_t>& givenOf,
                  const RigidFracture& out, float cellOf, const StructureOptions& options) {
    BondHash k;
    k.pod(kBondsVersion);
    k.pod(cellOf);
    k.pod(options.exact);
    k.pod(uint64_t(given.size()));
    for (const StructurePart& g : given) {
        k.pod(g.joinArea);
        k.pod(uint64_t(g.joins.size()));
        for (uint32_t j : g.joins) k.pod(j);
    }
    k.pod(uint64_t(parts.size()));
    for (size_t i = 0; i < parts.size(); ++i) {
        k.pod(parts[i].centre);
        k.pod(parts[i].size);
        k.pod(parts[i].rotation);
        k.pod(givenOf[i]);
    }
    k.pod(uint64_t(out.chunks.size()));
    for (const RigidFracture::Chunk& c : out.chunks) {
        k.pod(c.centre);
        k.pod(c.volume);
        k.pod(uint32_t(c.hull.size()));
        k.pod(uint32_t(c.outerFaces.size()));
    }
    k.pod(uint64_t(out.bonds.size())); // the bonds inside each part, already there
    return k.h;
}

// Once, before the first lookup: the bonds earlier starts found (g_keptLock held by the caller).
void loadKeptBondsFromDisk() {
    static bool done = false;
    if (done) return;
    done = true;
    const std::string file = bondsFile();
    if (file.empty()) return;
    std::error_code ec;
    const auto size = std::filesystem::file_size(file, ec);
    if (ec || size == 0) return;
    if (size > (64u << 20)) {
        std::filesystem::remove(file, ec);
        return;
    }
    std::ifstream in(file, std::ios::binary);
    std::string bytes(size_t(size), '\0');
    if (!in.read(bytes.data(), std::streamsize(bytes.size()))) return;
    const std::string header = bondsHeader();
    if (bytes.compare(0, header.size(), header) != 0) {
        std::filesystem::remove(file, ec); // another engine build found them
        return;
    }
    PartReader r{ bytes.data() + header.size(), bytes.data() + bytes.size() };
    while (r.p < r.end && g_keptBonds.size() < kKeptBondSets) {
        uint64_t key = 0;
        uint32_t n = 0;
        if (!r.pod(key) || !r.pod(n) || n > (1u << 22)) break;
        std::vector<RigidFracture::Bond> bonds(n);
        bool ok = true;
        for (RigidFracture::Bond& b : bonds)
            if (!r.pod(b.a) || !r.pod(b.b) || !r.pod(b.area) || !r.pod(b.centre) || !r.pod(b.health) || !r.pod(b.normal)) {
                ok = false;
                break;
            }
        if (!ok) break;
        g_keptBonds[key] = std::move(bonds);
    }
}

bool keptBonds(uint64_t key, std::vector<RigidFracture::Bond>& into) {
    if (!keepingParts()) return false;
    std::lock_guard lock(g_keptLock);
    loadKeptBondsFromDisk();
    const auto it = g_keptBonds.find(key);
    if (it == g_keptBonds.end()) return false;
    into.insert(into.end(), it->second.begin(), it->second.end());
    return true;
}

void keepBonds(uint64_t key, const std::vector<RigidFracture::Bond>& bonds) {
    if (!keepingParts()) return;
    {
        std::lock_guard lock(g_keptLock);
        if (g_keptBonds.size() >= kKeptBondSets) g_keptBonds.clear();
        g_keptBonds[key] = bonds;
    }
    const std::string file = bondsFile();
    if (file.empty()) return;
    std::error_code ec;
    std::filesystem::create_directories(std::filesystem::path(file).parent_path(), ec);
    const bool fresh = !std::filesystem::exists(file, ec) || std::filesystem::file_size(file, ec) == 0;
    PartWriter w;
    if (fresh) w.b = bondsHeader();
    w.pod(key);
    w.pod(uint32_t(bonds.size()));
    for (const RigidFracture::Bond& b : bonds) {
        w.pod(b.a);
        w.pod(b.b);
        w.pod(b.area);
        w.pod(b.centre);
        w.pod(b.health);
        w.pod(b.normal);
    }
    std::ofstream out(file, std::ios::binary | std::ios::app);
    out.write(w.b.data(), std::streamsize(w.b.size()));
}

// fn(0..n-1) on up to 8 threads (the hardware's less one), each taking the next index; on this thread below 8 parts.
// KHY_STRUCTURE_THREADS=N (developer builds): at most N (1: all on this thread, as before).
template <class Fn>
void forEachPart(size_t n, Fn&& fn) {
    const size_t hw = std::max(1u, std::thread::hardware_concurrency());
    static const size_t most = [] { const char* v = dev::env("KHY_STRUCTURE_THREADS"); return v && *v ? size_t(std::max(1, khy::toInt(v))) : size_t(8); }();
    const size_t threads = std::min<size_t>({ n / 4, hw > 1 ? hw - 1 : 1, most });
    if (threads <= 1) {
        for (size_t i = 0; i < n; ++i) fn(i);
        return;
    }
    std::atomic<size_t> next{ 0 };
    auto work = [&] {
        for (size_t i = next++; i < n; i = next++) fn(i);
    };
    std::vector<std::thread> pool;
    pool.reserve(threads - 1);
    for (size_t t = 1; t < threads; ++t) pool.emplace_back(work);
    work();
    for (std::thread& t : pool) t.join();
}

} // namespace

RigidFracture makeStructure(const std::vector<StructurePart>& given, std::vector<RigidFracture::Material> materials, const StructureOptions& options) {
    // Named in a capture (KD f520, 13 Dec: 124 ms of a prop's wake showed as its script, with no zone of its own)
    KHY_PROFILE_SCOPE("Structure.make");
    RigidFracture out;
    if (materials.empty()) materials.emplace_back();
    if (!options.bend)
        for (RigidFracture::Material& m : materials) m.bend = 0.0f; // steel holds, as before task 27 (StructureOptions::bend)
    std::vector<uint32_t> givenOf; // per sliced part: the part it was given as
    const std::vector<StructurePart> parts = sliceBending(given, materials, givenOf);
    std::vector<uint8_t> grainOf; // per piece: the way its part's grain runs
    // A turned part's pieces' outside faces in its own frame, kept for the merge at the end (G710): merged in the world
    // they never were (mergeFlatFaces merges faces square to the world's axes), so one piece of a turned 2 cm board,
    // cut at 1 cm, kept every voxel face: 43 200 corners, 4.2 s for its first mesh on the main thread.
    std::vector<std::vector<glm::vec3>> ownFrameFaces;
    std::vector<uint32_t> partOfPiece; // per piece: its sliced part (for the turn back into the world after the merge)
    std::vector<uint32_t> first(parts.size() + 1, 0);
    float cellOf = options.cell;
    for (const StructurePart& part : parts) {
        const float smallest = std::min({ part.size.x, part.size.y, part.size.z });
        cellOf = std::min(cellOf, std::max(0.01f, std::min(options.cell, smallest * 0.5f)));
    }
    // Each part's pieces, in its own frame: on worker threads, and kept for the next build with the same part (a match
    // that loads again, a sandbox base that stands up again, the lobby's map built again: Kees 2026-12-06 n89 "Quick game
    // takes more than 10 seconds"; the 285 parts of two Chaos Buddies bases took 5 s on one thread in the cloud).
    std::vector<RigidFracture> local(parts.size());
    const auto cutFrom = std::chrono::steady_clock::now(); // determinism: ok (timing for the log only)
    std::atomic<int> keptCount{ 0 };
    std::vector<std::optional<PartKey>> cutKey(parts.size()); // the parts this build cut (for the file)
    {
    KHY_PROFILE_SCOPE("Structure.cut");
    forEachPart(parts.size(), [&](size_t pi) {
        const StructurePart& part = parts[pi];
        const float smallest = std::min({ part.size.x, part.size.y, part.size.z });
        const float cell = std::max(0.01f, std::min(options.cell, smallest * 0.5f));
        const RigidFracture::Material& pm = materials[std::min<size_t>(part.material, materials.size() - 1)];
        const PartKey key = partKey(part, cell, options, pm.grain);
        if (std::optional<RigidFracture> kept = keptPart(key)) {
            local[pi] = std::move(*kept);
            ++keptCount;
            cutKey[pi].reset();
            return;
        }
        RigidFracture& f = local[pi];
        // A part that stays one piece (chunk 0) is its box as it is: voxelizing it only to keep it whole cost a town tree's
        // crown (a 4 x 5 x 4 m box at 10 cm, 40 000 voxels) 55 ms of cut and ~35 ms more bonding and merging its voxel
        // faces (KD f520, ea95a8fbd: Structure.make 92 ms for a 2-part tree).
        if (options.exact || leftWhole(part)) {
            f = exactPart(part, options.maxPiecesPerPart, pm.grain);
            // Pulled in a little, as makeRigidFracture does.
            for (RigidFracture::Chunk& c : f.chunks)
                for (glm::vec3& p : c.hull) {
                    const glm::vec3 in = c.centre - p;
                    const float len = glm::length(in);
                    if (len > 2.0f * options.shrink) p += in / len * options.shrink;
                }
        } else {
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
            f = makeRigidFracture(mesh, chunkOfTet, 1.0f, options.shrink);
        }
        keepPart(key, f);
        cutKey[pi] = key;
    });
    }
    {
        std::vector<std::pair<PartKey, const RigidFracture*>> cut;
        for (size_t pi = 0; pi < parts.size(); ++pi)
            if (cutKey[pi]) cut.emplace_back(*cutKey[pi], &local[pi]);
        keepOnDisk(cut);
    }
    if (parts.size() >= 8)
        log::get("Breakables")->info("structure: {} part(s) in {:.0f} ms ({} kept from before, {} cut)", parts.size(),
                                     std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - cutFrom).count(),
                                     keptCount.load(), int(parts.size()) - keptCount.load());
    for (size_t pi = 0; pi < parts.size(); ++pi) {
        const StructurePart& part = parts[pi];
        first[pi] = uint32_t(out.chunks.size());
        RigidFracture f = std::move(local[pi]);
        const uint32_t base = uint32_t(out.chunks.size());
        const uint8_t mat = uint8_t(std::min<size_t>(part.material, materials.size() - 1));
        const glm::quat& rot = part.rotation;
        const bool turned = std::abs(rot.w) < 0.999999f;
        auto place = [&](glm::vec3& p) { p = (turned ? rot * p : p) + part.centre; };
        for (RigidFracture::Chunk& c : f.chunks) {
            ownFrameFaces.emplace_back(turned ? c.outerFaces : std::vector<glm::vec3>{});
            partOfPiece.push_back(uint32_t(pi));
            for (glm::vec3& p : c.hull) place(p);
            for (glm::vec3& p : c.crackFaces) place(p);
            for (glm::vec3& p : c.outerFaces) place(p);
            for (uint32_t& nb : c.crackFaceNeighbour) nb += base;
            place(c.centre);
            c.material = mat;
            c.anchor = part.anchor;
            out.chunks.push_back(std::move(c));
            grainOf.push_back(uint8_t(std::clamp(part.grainAxis, 0, 2)));
        }
        for (RigidFracture::Bond b : f.bonds) {
            b.a += base;
            b.b += base;
            place(b.centre);
            if (turned) b.normal = rot * b.normal;
            out.bonds.push_back(b);
        }
    }
    first[parts.size()] = uint32_t(out.chunks.size());
    const auto bondFrom = std::chrono::steady_clock::now(); // determinism: ok (timing for the log only)
    out.partTouching.assign(given.size(), 0);
    for (size_t gi = 0; gi < given.size(); ++gi) out.partTouching[gi] = given[gi].touching ? 1 : 0;
    out.partOfChunk.assign(out.chunks.size(), 0);
    for (size_t pi = 0; pi < parts.size(); ++pi)
        for (uint32_t c = first[pi]; c < first[pi + 1]; ++c) out.partOfChunk[c] = givenOf[pi];

    // Kept from an earlier start when every part and piece is the same (keptBonds).
    const uint64_t bondKey = bondsKey(given, parts, givenOf, out, cellOf, options);
    const size_t bondsInside = out.bonds.size();
    const bool bondsKept = keptBonds(bondKey, out.bonds);
    out.partsKept = uint32_t(keptCount.load());
    out.bondsKept = bondsKept;
    if (!bondsKept) {
        // Bonds between boxes: each outside triangle of a piece of one box,
        // lying on the shared face, is bonded to the piece of the other box
        // whose outside triangle covers its middle.
        const float eps = 1e-3f + 0.25f * cellOf;
        // Joins asked for (StructurePart::joins): the two parts' pieces that come nearest, bonded by joinArea.
        for (size_t gi = 0; gi < given.size(); ++gi)
            for (uint32_t gj : given[gi].joins) {
                if (gj >= given.size() || gj == gi) continue;
                uint32_t bestA = UINT32_MAX, bestB = UINT32_MAX;
                float best = std::numeric_limits<float>::max();
                for (size_t pi = 0; pi < parts.size(); ++pi) {
                    if (givenOf[pi] != gi) continue;
                    for (size_t pj = 0; pj < parts.size(); ++pj) {
                        if (givenOf[pj] != gj) continue;
                        for (uint32_t ca = first[pi]; ca < first[pi + 1]; ++ca)
                            for (uint32_t cb = first[pj]; cb < first[pj + 1]; ++cb) {
                                // the nearest two corners of their hulls
                                float d = std::numeric_limits<float>::max();
                                for (const glm::vec3& a : out.chunks[ca].hull)
                                    for (const glm::vec3& b : out.chunks[cb].hull) d = std::min(d, glm::dot(a - b, a - b));
                                if (d < best) {
                                    best = d;
                                    bestA = ca;
                                    bestB = cb;
                                }
                            }
                    }
                }
                if (bestA == UINT32_MAX) continue;
                RigidFracture::Bond b;
                b.a = std::min(bestA, bestB);
                b.b = std::max(bestA, bestB);
                b.area = std::max(1e-5f, given[gi].joinArea);
                b.centre = 0.5f * (out.chunks[bestA].centre + out.chunks[bestB].centre);
                const glm::vec3 d = out.chunks[b.b].centre - out.chunks[b.a].centre;
                b.normal = glm::length(d) > 1e-6f ? glm::normalize(d) : glm::vec3(0.0f, 1.0f, 0.0f);
                out.bonds.push_back(b);
            }
        // Two parts turned the same way (a whole house turned on its plot: G499) are bonded like square-on boxes, in
        // their shared frame (the fast face grid below); only parts turned differently take the any-angle face search.
        auto sameTurn = [&](size_t a, size_t b) { return std::abs(glm::dot(parts[a].rotation, parts[b].rotation)) > 0.999999f; };
        auto reach = [&](size_t k) { return 0.5f * glm::length(parts[k].size); };
        // The any-angle search below looks at a pair of faces only when their boxes meet (G710: a 30-part garden of
        // turned boards took 172-194 s on the main thread with every face against every face). Per part, made when
        // first asked for: each outside triangle's normal and a box round it, padded by how far the other face may
        // be projected (near + a fifth of its longest edge: their normals are within 11.5 degrees), in a grid.
        // The pairs found are the ones the full scan found, visited in the same order, so the bonds are the same.
        struct AnyFace {
            glm::vec3 n;      // unit, outward
            glm::vec3 lo, hi; // the triangle's box, padded
            uint32_t chunk;
            uint32_t at;      // its first corner in the chunk's outerFaces
        };
        struct AnyGrid {
            bool made = false;
            std::vector<AnyFace> faces; // by chunk, then by triangle: the scan's order
            glm::vec3 lo{ 0.0f }, cell{ 1.0f };
            glm::ivec3 dim{ 1 };
            std::vector<std::vector<uint32_t>> cells;
        };
        const float anyNear = 1e-3f + 0.25f * cellOf;
        std::vector<float> chunkReach(out.chunks.size(), -1.0f);
        auto reachOfChunk = [&](uint32_t c) {
            if (chunkReach[c] < 0.0f) {
                float r = 0.0f;
                for (const glm::vec3& q : out.chunks[c].hull) r = std::max(r, glm::length(q - out.chunks[c].centre));
                chunkReach[c] = r;
            }
            return chunkReach[c];
        };
        std::vector<AnyGrid> anyGrids(parts.size());
        auto anyGridOf = [&](size_t p) -> const AnyGrid& {
            AnyGrid& g = anyGrids[p];
            if (g.made) return g;
            g.made = true;
            glm::vec3 lo(std::numeric_limits<float>::max()), hi(-std::numeric_limits<float>::max());
            for (uint32_t c = first[p]; c < first[p + 1]; ++c) {
                const std::vector<glm::vec3>& f = out.chunks[c].outerFaces;
                for (size_t t = 0; t + 2 < f.size(); t += 3) {
                    const glm::vec3 n = glm::cross(f[t + 1] - f[t], f[t + 2] - f[t]);
                    const float l = glm::length(n);
                    if (l < 1e-12f) continue;
                    const float edge = std::max({ glm::length(f[t + 1] - f[t]), glm::length(f[t + 2] - f[t + 1]), glm::length(f[t] - f[t + 2]) });
                    const float pad = anyNear + 0.2f * edge;
                    AnyFace a;
                    a.n = n / l;
                    a.lo = glm::min(glm::min(f[t], f[t + 1]), f[t + 2]) - pad;
                    a.hi = glm::max(glm::max(f[t], f[t + 1]), f[t + 2]) + pad;
                    a.chunk = c;
                    a.at = uint32_t(t);
                    lo = glm::min(lo, a.lo);
                    hi = glm::max(hi, a.hi);
                    g.faces.push_back(a);
                }
            }
            if (g.faces.empty()) return g;
            const glm::vec3 span = glm::max(hi - lo, glm::vec3(1e-3f));
            const float side = std::max(std::cbrt(span.x * span.y * span.z / float(g.faces.size())) * 2.0f, 1e-3f);
            g.dim = glm::clamp(glm::ivec3(glm::ceil(span / side)), glm::ivec3(1), glm::ivec3(64));
            g.lo = lo;
            g.cell = span / glm::vec3(g.dim);
            g.cells.assign(size_t(g.dim.x) * size_t(g.dim.y) * size_t(g.dim.z), {});
            for (uint32_t k = 0; k < g.faces.size(); ++k) {
                const glm::ivec3 a = glm::clamp(glm::ivec3(glm::floor((g.faces[k].lo - lo) / g.cell)), glm::ivec3(0), g.dim - 1);
                const glm::ivec3 b = glm::clamp(glm::ivec3(glm::floor((g.faces[k].hi - lo) / g.cell)), glm::ivec3(0), g.dim - 1);
                for (int z = a.z; z <= b.z; ++z)
                    for (int y = a.y; y <= b.y; ++y)
                        for (int x = a.x; x <= b.x; ++x) g.cells[(size_t(z) * size_t(g.dim.y) + size_t(y)) * size_t(g.dim.x) + size_t(x)].push_back(k);
            }
            return g;
        };
        std::vector<uint32_t> anySeen, anyFound; // the grid's faces met for this face of mine (stamp), in scan order
        uint32_t anyStamp = 0;
        // Parts turned differently from each other take this search: named in a capture, and said in the log when it is
        // slow (twice on 13 Dec a turned prop cost 100+ ms of a frame: give such parts the same turn, or square boxes).
        size_t anyPairs = 0;
        const auto anyFrom = std::chrono::steady_clock::now(); // determinism: ok (timing for the log only)
        {
        KHY_PROFILE_SCOPE("Structure.anyAngleBonds");
        for (size_t i = 0; i < parts.size(); ++i)
            for (size_t j = i + 1; j < parts.size(); ++j) {
                if (sameTurn(i, j)) continue;
                if (glm::length(parts[i].centre - parts[j].centre) > reach(i) + reach(j) + 1e-3f + 0.25f * cellOf) continue; // far apart
                // A turned part: its pieces' outer faces against the other's, wherever two lie on each other facing
                // opposite ways (Müller 2013 §3: coplanar faces with opposite normals), bonded by how much they overlap.
                const float near = anyNear;
                ++anyPairs;
                const AnyGrid& theirs = anyGridOf(j);
                if (theirs.faces.empty()) continue;
                anySeen.assign(theirs.faces.size(), 0);
                anyStamp = 0;
                std::map<std::pair<uint32_t, uint32_t>, std::pair<float, glm::vec3>> joined;
                std::map<std::pair<uint32_t, uint32_t>, glm::vec3> facing; // area x my face's way out (a -> b)
                for (uint32_t ca = first[i]; ca < first[i + 1]; ++ca) {
                    const RigidFracture::Chunk& A = out.chunks[ca];
                    const std::vector<glm::vec3>& fa = A.outerFaces;
                    for (size_t s = 0; s + 2 < fa.size(); s += 3) {
                        glm::vec3 na = glm::cross(fa[s + 1] - fa[s], fa[s + 2] - fa[s]);
                        const float la = glm::length(na);
                        if (la < 1e-12f) continue;
                        na /= la;
                        const glm::vec3 lo = glm::min(glm::min(fa[s], fa[s + 1]), fa[s + 2]) - near;
                        const glm::vec3 hi = glm::max(glm::max(fa[s], fa[s + 1]), fa[s + 2]) + near;
                        const glm::ivec3 a(glm::floor((lo - theirs.lo) / theirs.cell)), b(glm::floor((hi - theirs.lo) / theirs.cell));
                        if (b.x < 0 || b.y < 0 || b.z < 0 || a.x >= theirs.dim.x || a.y >= theirs.dim.y || a.z >= theirs.dim.z) continue;
                        const glm::ivec3 a0 = glm::max(a, glm::ivec3(0)), b0 = glm::min(b, theirs.dim - 1);
                        if (++anyStamp == 0) { // wrapped: start the stamps again
                            std::fill(anySeen.begin(), anySeen.end(), 0u);
                            anyStamp = 1;
                        }
                        anyFound.clear();
                        for (int z = a0.z; z <= b0.z; ++z)
                            for (int y = a0.y; y <= b0.y; ++y)
                                for (int x = a0.x; x <= b0.x; ++x)
                                    for (uint32_t k : theirs.cells[(size_t(z) * size_t(theirs.dim.y) + size_t(y)) * size_t(theirs.dim.x) + size_t(x)]) {
                                        if (anySeen[k] == anyStamp) continue;
                                        anySeen[k] = anyStamp;
                                        const AnyFace& f = theirs.faces[k];
                                        if (f.lo.x > hi.x || f.lo.y > hi.y || f.lo.z > hi.z || f.hi.x < lo.x || f.hi.y < lo.y || f.hi.z < lo.z) continue;
                                        if (glm::dot(na, f.n) > -0.98f) continue;
                                        anyFound.push_back(k);
                                    }
                        std::sort(anyFound.begin(), anyFound.end()); // the scan's order: by their piece, then triangle
                        for (uint32_t k : anyFound) {
                            const AnyFace& f = theirs.faces[k];
                            const uint32_t cb = f.chunk;
                            // Far apart: no faces to look at (as the scan's piece test).
                            if (glm::length(A.centre - out.chunks[cb].centre) > reachOfChunk(ca) + reachOfChunk(cb) + near) continue;
                            const std::vector<glm::vec3>& fb = out.chunks[cb].outerFaces;
                            const size_t t = f.at;
                            if (std::abs(glm::dot(fb[t] - fa[s], na)) > near) continue;
                            // Theirs onto my face's plane, then what of mine lies over it.
                            glm::vec3 q[3];
                            for (int m = 0; m < 3; ++m) q[m] = fb[t + size_t(m)] - na * glm::dot(fb[t + size_t(m)] - fa[s], na);
                            const std::vector<glm::vec3> o = overlapOnTriangle({ fa[s], fa[s + 1], fa[s + 2] }, q[0], q[1], q[2]);
                            const float area = polygonArea(o);
                            if (area <= 1e-10f) continue;
                            auto& [sum, at] = joined[{ ca, cb }];
                            sum += area;
                            at += polygonCentre(o) * area;
                            facing[{ ca, cb }] += na * area;
                        }
                    }
                }
                for (const auto& [pair, val] : joined) {
                    RigidFracture::Bond b;
                    b.a = pair.first; // a part's pieces come before a later part's: a < b
                    b.b = pair.second;
                    b.area = val.first;
                    b.centre = val.second / std::max(val.first, 1e-12f);
                    const glm::vec3 n = facing[pair];
                    b.normal = glm::length(n) > 1e-12f ? glm::normalize(n) : glm::vec3(0.0f);
                    out.bonds.push_back(b);
                }
            }
        }
        if (const double anyMs = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - anyFrom).count(); anyMs > 20.0)
            log::get("Breakables")->warn("structure: {} pair(s) of parts turned differently took the any-angle face search, {:.0f} ms "
                                         "({} parts): give touching parts the same turn, or square boxes", anyPairs, anyMs, parts.size());
        // A turned part's pieces' outer faces in its own frame (turned back), made when first asked for.
        std::vector<std::vector<glm::vec3>> unturnedFaces(out.chunks.size());
        std::vector<uint8_t> unturnedMade(out.chunks.size(), 0);
        for (size_t i = 0; i < parts.size(); ++i)
            for (size_t j = 0; j < parts.size(); ++j) {
                if (i == j || !sameTurn(i, j)) continue;
                const glm::quat turn = parts[i].rotation;
                const bool turnedPair = std::abs(turn.w) < 0.999999f;
                const glm::quat back = glm::inverse(turn);
                StructurePart pi = parts[i], pj = parts[j]; // their boxes in the shared frame: square-on there
                if (turnedPair) {
                    pi.centre = back * pi.centre;
                    pj.centre = back * pj.centre;
                }
                const Contact c = touching(pi, pj, 1e-3f + 0.01f * cellOf);
                if (c.axis < 0) continue;
                auto facesOf = [&](uint32_t chunk) -> const std::vector<glm::vec3>& {
                    if (!turnedPair) return out.chunks[chunk].outerFaces;
                    if (!unturnedMade[chunk]) {
                        unturnedMade[chunk] = 1;
                        unturnedFaces[chunk] = out.chunks[chunk].outerFaces;
                        for (glm::vec3& q : unturnedFaces[chunk]) q = back * q;
                    }
                    return unturnedFaces[chunk];
                };
                const int u = (c.axis + 1) % 3, v = (c.axis + 2) % 3;
                struct Tri {
                    glm::vec2 p[3];
                    uint32_t chunk;
                };
                auto onPlane = [&](uint32_t chunk, float facing, auto&& visit) {
                    const std::vector<glm::vec3>& f = facesOf(chunk);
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
                // A part left whole (chunk 0) is its box (cut above): its faces are two triangles a side, too big for the
                // middle test below (two boxes side by side, half over each other, may have no middle on the other), so
                // a pair with one is bonded by how much their faces overlap, as exact pieces are.
                if (options.exact || leftWhole(parts[i]) || leftWhole(parts[j])) {
                    // Exact pieces: bonded by as much as their faces overlap.
                    for (uint32_t ca = first[i]; ca < first[i + 1]; ++ca)
                        onPlane(ca, 1.0f, [&](const glm::vec3& a, const glm::vec3& b, const glm::vec3& d) {
                            for (uint32_t cb = first[j]; cb < first[j + 1]; ++cb)
                                onPlane(cb, -1.0f, [&](const glm::vec3& x, const glm::vec3& y, const glm::vec3& z) {
                                    glm::vec3 xs = x, ys = y, zs = z; // onto this side's plane
                                    xs[c.axis] = ys[c.axis] = zs[c.axis] = a[c.axis];
                                    const std::vector<glm::vec3> o = overlapOnTriangle({ a, b, d }, xs, ys, zs);
                                    const float area = polygonArea(o);
                                    if (area <= 1e-10f) return;
                                    auto& [sum, at] = joined[{ ca, cb }];
                                    sum += area;
                                    at += polygonCentre(o) * area;
                                });
                        });
                } else {
                using Joined = std::map<std::pair<uint32_t, uint32_t>, std::pair<float, glm::vec3>>;
                // Each triangle of mine whose middle a triangle of `over` covers bonds my piece to that one (keyed (i's piece,
                // j's piece) either way round: flip when mine are j's).
                auto cover = [&](const std::vector<Tri>& over, uint32_t mineFirst, uint32_t mineLast, float mineFacing, bool flip, Joined& into) {
                    // Their triangles in a grid over the shared face, so each of mine looks only at the few that can cover its
                    // middle (a wall's sheets on its studs: thousands of triangles a side, all against all took minutes). Each
                    // cell keeps them in the order given, so the first that covers it is the same one a scan of all finds.
                    glm::vec2 lo(std::numeric_limits<float>::max()), hi(-std::numeric_limits<float>::max());
                    for (const Tri& t : over)
                        for (const glm::vec2& q : t.p) {
                            lo = glm::min(lo, q);
                            hi = glm::max(hi, q);
                        }
                    const float pad = 1e-3f;
                    lo -= pad;
                    hi += pad;
                    const glm::vec2 span = glm::max(hi - lo, glm::vec2(1e-4f));
                    const float cellSide = std::max(std::sqrt(span.x * span.y / float(over.size())) * 2.0f, 1e-3f);
                    const int gx = std::clamp(int(std::ceil(span.x / cellSide)), 1, 512), gy = std::clamp(int(std::ceil(span.y / cellSide)), 1, 512);
                    const glm::vec2 toCell(float(gx) / span.x, float(gy) / span.y);
                    std::vector<std::vector<uint32_t>> grid(size_t(gx) * size_t(gy));
                    auto cellOfPoint = [&](const glm::vec2& q) {
                        return glm::ivec2(std::clamp(int((q.x - lo.x) * toCell.x), 0, gx - 1), std::clamp(int((q.y - lo.y) * toCell.y), 0, gy - 1));
                    };
                    for (uint32_t k = 0; k < over.size(); ++k) {
                        const Tri& t = over[k];
                        const glm::ivec2 a = cellOfPoint(glm::min(glm::min(t.p[0], t.p[1]), t.p[2]) - pad);
                        const glm::ivec2 b = cellOfPoint(glm::max(glm::max(t.p[0], t.p[1]), t.p[2]) + pad);
                        for (int y = a.y; y <= b.y; ++y)
                            for (int x = a.x; x <= b.x; ++x) grid[size_t(y) * size_t(gx) + size_t(x)].push_back(k);
                    }
                    for (uint32_t ca = mineFirst; ca < mineLast; ++ca)
                        onPlane(ca, mineFacing, [&](const glm::vec3& a, const glm::vec3& b, const glm::vec3& d) {
                            const glm::vec3 mid3 = (a + b + d) / 3.0f;
                            const glm::vec2 m(mid3[u], mid3[v]);
                            if (m.x < lo.x || m.y < lo.y || m.x > hi.x || m.y > hi.y) return;
                            const float area = 0.5f * glm::length(glm::cross(b - a, d - a));
                            const glm::ivec2 at = cellOfPoint(m);
                            for (uint32_t k : grid[size_t(at.y) * size_t(gx) + size_t(at.x)]) {
                                const Tri& t = over[k];
                                // Barycentric test, a little generous so shared edges count.
                                const glm::vec2 e0 = t.p[1] - t.p[0], e1 = t.p[2] - t.p[0], q = m - t.p[0];
                                const float det = e0.x * e1.y - e0.y * e1.x;
                                if (std::fabs(det) < 1e-12f) continue;
                                const float s = (q.x * e1.y - q.y * e1.x) / det, r = (e0.x * q.y - e0.y * q.x) / det;
                                if (s < -1e-4f || r < -1e-4f || s + r > 1.0001f) continue;
                                auto& [sum, centre] = into[flip ? std::make_pair(t.chunk, ca) : std::make_pair(ca, t.chunk)];
                                sum += area;
                                centre += mid3 * area;
                                break;
                            }
                        });
                };
                cover(theirs, first[i], first[i + 1], 1.0f, false, joined);
                // And the other way round (G710 r3): where the two meet on less than one of i's triangles (a fence rail's
                // last 5 cm on a post cut at 10 cm), none of i's middles may lie on j, and the pieces were left unbonded.
                // Pieces only j's triangles find are bonded by those; pieces both find keep i's area as before.
                std::vector<Tri> mine;
                for (uint32_t ca = first[i]; ca < first[i + 1]; ++ca)
                    onPlane(ca, 1.0f, [&](const glm::vec3& a, const glm::vec3& b, const glm::vec3& d) {
                        mine.push_back({ { glm::vec2(a[u], a[v]), glm::vec2(b[u], b[v]), glm::vec2(d[u], d[v]) }, ca });
                    });
                if (!mine.empty()) {
                    Joined backHere;
                    cover(mine, first[j], first[j + 1], -1.0f, true, backHere);
                    for (const auto& [pair, val] : backHere) joined.emplace(pair, val); // only where i's found none
                }
                }
                glm::vec3 normal(0.0f);
                normal[c.axis] = 1.0f;
                if (turnedPair) normal = turn * normal; // back to the world
                for (const auto& [pair, val] : joined) {
                    RigidFracture::Bond b;
                    b.a = std::min(pair.first, pair.second);
                    b.b = std::max(pair.first, pair.second);
                    b.area = val.first;
                    b.centre = val.second / std::max(val.first, 1e-12f);
                    if (turnedPair) b.centre = turn * b.centre;
                    b.normal = pair.first < pair.second ? normal : -normal;
                    out.bonds.push_back(b);
                }
            }
        keepBonds(bondKey, std::vector<RigidFracture::Bond>(out.bonds.begin() + std::ptrdiff_t(bondsInside), out.bonds.end()));
    }
    const double bondMs = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - bondFrom).count();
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
        areas.reserve(out.bonds.size());
        for (const RigidFracture::Bond& b : out.bonds) areas.push_back(b.area);
        std::nth_element(areas.begin(), areas.begin() + std::ptrdiff_t(areas.size() / 2), areas.end());
        out.minBondArea = 0.25f * areas[areas.size() / 2];
    }
    if (options.mergeFaces && !options.exact)
        forEachPart(out.chunks.size(), [&](size_t k) { // each piece alone: on workers (inside Structure.make)
            std::vector<glm::vec3>& own = ownFrameFaces[k];
            if (own.empty()) {
                mergeFlatFaces(out.chunks[k].outerFaces);
                return;
            }
            // A turned part's piece: merged square to its own axes, then turned and moved into the world as it was.
            const StructurePart& part = parts[partOfPiece[k]];
            mergeFlatFaces(own);
            for (glm::vec3& p : own) p = part.rotation * p + part.centre;
            out.chunks[k].outerFaces = std::move(own);
        });
    out.materials = std::move(materials);
    // A hit breaks a bond as easily as its weaker side. Per-cell strength (MaterialInfo::cellSpread): each bond is a
    // little stronger or weaker, the same every time for the same building, so a wall gives at its weak spots first.
    for (RigidFracture::Bond& b : out.bonds) {
        const RigidFracture::Material& ma = out.materials[out.chunks[b.a].material];
        const RigidFracture::Material& mb = out.materials[out.chunks[b.b].material];
        b.health = ma.bend > 0.0f && mb.bend > 0.0f ? std::min(ma.bend, mb.bend) : std::min(ma.strength, mb.strength);
        const float spread = std::max(ma.cellSpread, mb.cellSpread);
        if (spread > 0.0f) {
            uint32_t h = b.a * 0x9e3779b1u ^ (b.b + 0x7f4a7c15u) * 0x85ebca6bu;
            h ^= h >> 15;
            h *= 0x2c1b3c6du;
            h ^= h >> 12;
            const float unit = float(h & 0xffffu) / 65535.0f * 2.0f - 1.0f; // -1..1
            b.health *= 1.0f + spread * unit;
        }
        // Grain (wood): a bond facing along the grain joins a splinter end to end and takes `grain` times what a bond
        // facing across it does (two splinters side by side), so a hit splits it along the grain into long pieces.
        // Learned from Pfaff, Narain, de Joya and O'Brien 2014, "Adaptive Tearing and Cracking of Thin Sheets" (ACM TOG
        // 33(4), §"Anisotropy"): cracks made more or less likely along a direction by weighting the stress across it.
        const float grain = std::max(ma.grain, mb.grain);
        if (grain > 1.0f) {
            glm::vec3 n = b.normal;
            if (glm::dot(n, n) < 1e-12f) n = out.chunks[b.b].centre - out.chunks[b.a].centre;
            const float len = glm::length(n);
            const float along = len > 1e-9f ? std::fabs(n[grainOf[b.a]]) / len : 0.0f;
            b.health *= glm::mix(1.0f / std::sqrt(grain), std::sqrt(grain), along * along);
        }
    }
    if (parts.size() >= 8)
        log::get("Breakables")->info("structure: {} part(s) built in {:.0f} ms, of that bonds between the parts {:.0f} ms{}", parts.size(),
                                     std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - cutFrom).count(),
                                     bondMs, bondsKept ? " (kept from before)" : "");
    return out;
}

} // namespace khy
