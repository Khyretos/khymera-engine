// Credit: see khy/VoronoiFracture.h.
#include "khy/Log.h"
#include "khy/Profiler.h"
#include "khy/ScriptBreakables.h"
#include "khy/ScriptBodySpawn.h"
#include "khy/ScriptBullets.h"
#include "khy/ShellTets.h"
#include "khy/BreakablePin.h"
#include "khy/BreakableBake.h"
#include "khy/ScriptJoints.h"
#include "khy/LuaAux.h"

#include "khy/DevTools.h"
#include "khy/EditorWatch.h"
#include "khy/FracturePattern.h"
#include "khy/MaterialLibrary.h"
#include "khy/Fasteners.h"
#include "khy/Profiler.h"
#include "khy/TriangleBvh.h"
#include "khy/PropMaterials.h"
#include "khy/ScriptFasteners.h"
#include "khy/TextureStyle.h"
#include "khy/RigidFracture.h"
#include "khy/RigidWorld.h"
#include "khy/ScriptVM.h"
#include "khy/VoronoiFracture.h"
#include "khy/VoxelTets.h"

#include <lua.h>

#include <nlohmann/json.hpp>
#include <glm/gtc/matrix_transform.hpp>
#include <glm/gtc/quaternion.hpp>

#include <algorithm>
#include <atomic>
#include <chrono>
#include <climits>
#include <cmath>
#include <cstdint>
#include <array>
#include <cstdlib>
#include <iterator>
#include <limits>
#include <map>
#include <numeric>
#include <string_view>
#include <thread>
#include <tuple>
#include <unordered_map>
#include <utility>
#include <unordered_set>
#include <vector>

#include <glm/gtc/quaternion.hpp>

namespace khy {

namespace {

struct Look {
    const char* name;
    float density;
    float strength;      // N s per m^2 of bond
    FracturePattern pattern;
    float chunk;         // piece size, m
    glm::vec3 color;     // sRGB
    bool glass;
};
// The same materials as the FEMFX breakable.box (stone first: the default).
constexpr Look kLooks[] = {
    { "stone", 2500.0f, 1500.0f, FracturePattern::Voronoi, 0.3f, { 0.55f, 0.53f, 0.5f }, false },
    { "glass", 2500.0f, 120.0f, FracturePattern::Radial, 0.45f, { 0.75f, 0.9f, 0.95f }, true },
    { "wood", 600.0f, 400.0f, FracturePattern::Splinters, 0.35f, { 0.55f, 0.38f, 0.22f }, false },
    { "ice", 920.0f, 200.0f, FracturePattern::Shards, 0.2f, { 0.8f, 0.92f, 1.0f }, true },
    { "iron", 7800.0f, 1e12f, FracturePattern::Solid, 1.0f, { 0.35f, 0.35f, 0.37f }, false },
};

// What a structure's pieces look like, by material (sRGB): the shared material's colour (khy/MaterialLibrary.h).
glm::vec3 structureColor(const std::string& name) {
    const MaterialInfo* m = MaterialLibrary::shared().find(name);
    return m ? m->color : glm::vec3(0.55f, 0.53f, 0.5f);
}

// materials.get's table: every field of the material, with the data files' names.
void pushMaterial(lua_State* L, const MaterialInfo& m) {
    lua_createtable(L, 0, 25);
    auto text = [&](const char* k, const std::string& v) {
        lua_pushlstring(L, v.data(), v.size());
        lua_setfield(L, -2, k);
    };
    auto number = [&](const char* k, float v) {
        lua_pushnumber(L, lua_Number(v));
        lua_setfield(L, -2, k);
    };
    text("id", m.id);
    text("label", m.label);
    text("about", m.about);
    text("sign", m.sign());
    number("density", m.density);
    number("compression", m.compression);
    number("tension", m.tension);
    number("shear", m.shear);
    number("hit_strength", m.hitStrength);
    number("young", m.young);
    number("poisson", m.poisson);
    number("crush_energy", m.crushEnergy);
    text("breaks", breakStyleName(m.breaks));
    number("cell_spread", m.cellSpread);
    number("piece", m.piece);
    number("grain", m.grain);
    number("dent", m.dent);
    number("stretch", m.stretch);
    number("crease", m.crease);
    number("fold_give", m.foldGive);
    number("shell", m.shell);
    number("bullet_resistance", m.bulletResistance);
    number("bullet_limit", m.bulletLimit);
    number("ricochet", m.ricochet);
    number("crack_strength", m.crackStrength);
    number("crack_run", m.crackRun);
    number("tear_strain", m.tearStrain);
    number("contact_time", m.contactTime);
    number("bend_strength", m.bendStrength);
    number("rubble_friction", m.rubbleFriction);
    number("rubble_bounce", m.rubbleBounce);
    number("rubble_spin_loss", m.rubbleSpinLoss);
    number("rubble_weight", m.rubbleWeight);
    ScriptVM::pushVec3(L, m.color);
    lua_setfield(L, -2, "color");
    text("texture", m.texture);
    number("texture_size", m.textureSize);
    ScriptVM::pushVec3(L, m.textureTint);
    lua_setfield(L, -2, "texture_tint");
    number("metallic", m.metallic);
    number("roughness", m.roughness);
    text("sound", m.sound);
    text("particles", m.particles);
    lua_pushboolean(L, m.indestructible());
    lua_setfield(L, -2, "indestructible");
}

// A shared material (khy/MaterialLibrary.h) as a breakable.box look: its density, hit strength, piece size, colour, and
// the fracture pattern its BreakStyle calls for. `net` is the nearest of the five network looks (other players see that).
Look lookOf(const MaterialInfo& m, uint8_t& net) {
    FracturePattern pattern = FracturePattern::Voronoi;
    net = 0; // stone
    switch (m.breaks) {
    case BreakStyle::Shatter:
    case BreakStyle::Burst: pattern = FracturePattern::Shards; net = 3; break;
    case BreakStyle::Crack: pattern = FracturePattern::Radial; net = 1; break;
    case BreakStyle::Splinter: pattern = FracturePattern::Splinters; net = 2; break;
    case BreakStyle::Crumble:
    case BreakStyle::Tear: pattern = FracturePattern::Voronoi; break;
    case BreakStyle::Bend:
    case BreakStyle::None: pattern = FracturePattern::Solid; net = 4; break;
    }
    const bool glass = (m.breaks == BreakStyle::Shatter || m.breaks == BreakStyle::Burst || m.breaks == BreakStyle::Crack) && m.roughness < 0.2f;
    return Look{ m.id.c_str(), m.density, m.indestructible() ? 1e12f : m.hitStrength, pattern, m.piece, m.color, glass };
}

// breakable.box's material: one of the five looks, or any shared material id ("cardboard", "concrete", ...).
Look lookArg(lua_State* L, int table, const char* what, uint8_t& net, std::string& id) {
    // Left out: "" (stone, or what a model's asset is made of: make() asks khy::PropMaterials).
    id = ScriptVM::fieldString(L, table, "material", "");
    if (id.empty()) {
        net = 0;
        return kLooks[0];
    }
    for (const Look& l : kLooks)
        if (id == l.name) {
            net = uint8_t(&l - kLooks);
            return l;
        }
    if (const MaterialInfo* m = MaterialLibrary::shared().find(id)) return lookOf(*m, net);
    khy::luaError(L, "%s: unknown material '%s' (glass, stone, wood, ice, iron, or any id materials.names() lists)", what, id.c_str());
}

// A box's tets: about one cell per 12 cm along its longest side, at least 3 cm.
TetMeshData boxTets(const glm::vec3& size) {
    std::vector<glm::vec3> p;
    p.reserve(8);
    for (int i = 0; i < 8; ++i) p.push_back(glm::vec3(i & 1, (i >> 1) & 1, (i >> 2) & 1) * size - size * 0.5f);
    const std::vector<uint32_t> idx = { 0, 2, 1, 1, 2, 3, 4, 5, 6, 5, 7, 6, 0, 1, 4, 1, 5, 4, 2, 6, 3, 3, 6, 7, 0, 4, 2, 2, 4, 6, 1, 3, 5, 3, 7, 5 };
    const float longest = std::max({ size.x, size.y, size.z });
    return voxelizeToTets(p, idx, std::max(0.03f, std::min(0.12f, longest / 6.0f)), 2500).mesh;
}

void appendFaces(const std::vector<glm::vec3>& faces, const glm::mat4& m, const glm::vec3& color, std::vector<Vertex>& v, std::vector<uint32_t>& idx) {
    const glm::mat3 r(m);
    for (size_t i = 0; i + 2 < faces.size(); i += 3) {
        const glm::vec3 n = glm::normalize(r * glm::cross(faces[i + 1] - faces[i], faces[i + 2] - faces[i]));
        const uint32_t base = uint32_t(v.size());
        for (int k = 0; k < 3; ++k) {
            Vertex x{};
            x.position = glm::vec3(m * glm::vec4(faces[i + size_t(k)], 1.0f));
            x.color = color;
            x.normal = n;
            x.uv = glm::vec2(0.0f);
            v.push_back(x);
        }
        idx.insert(idx.end(), { base, base + 1, base + 2 });
    }
}

// How much darker a painted material's broken faces are than its outside: a touch, so the cut reads as fresh without the
// hole going dark (0.82 read dark on the PC, 2026-11-30; the hole's own shadow darkens it as well).
constexpr float kBrokenFaceShade = 0.94f;

// The pieces' outer faces (and broken faces) with a picture on them: a box mapping in the object's rest frame (each
// face by its main axis, upright on walls), `size` metres a repeat, so the picture runs on across the pieces and stays on them.
// breakable.char: a piece's colours (plain and pictured) darkened toward charcoal by how burnt it is (0..1). Only
// multiplied, never mixed with a flat colour: the picture's grain and the lighting's shading stay (a flat charcoal mix
// drew the PC n135 wreck as a black blob), and char fades to the wood's own brown away from the fire.
constexpr float kCharStart = 0.05f, kCharFull = 0.7f; // breakable.char: scorched from the first, charred at the second
constexpr float kCharKeep = 0.2f;                       // how much of its colour a fully charred piece keeps

void burnPiece(float burnt, std::vector<Vertex>& plain, std::vector<std::pair<uint8_t, std::vector<Vertex>>>& pictured) {
    if (burnt <= 0.0f) return;
    // (Straight from the stored char the wood stayed brown to the fire's middle, PC n133: it climbs faster, eased.)
    const float k = glm::smoothstep(kCharStart, kCharFull, burnt);
    const glm::vec3 soot(0.78f, 0.7f, 0.62f); // charred wood goes a little warm grey-black, not blue-black
    const glm::vec3 mul = glm::mix(glm::vec3(1.0f), soot * kCharKeep, k);
    auto burn = [&](Vertex& x) { x.color *= mul; };
    for (Vertex& x : plain) burn(x);
    for (auto& [slot, list] : pictured)
        for (Vertex& x : list) burn(x);
}

void appendTextured(const std::vector<glm::vec3>& faces, const glm::mat4& m, const glm::vec3& tint, float size, std::vector<Vertex>& v) {
    const glm::mat3 r(m);
    for (size_t i = 0; i + 2 < faces.size(); i += 3) {
        const glm::vec3 rest = glm::cross(faces[i + 1] - faces[i], faces[i + 2] - faces[i]);
        const glm::vec3 a = glm::abs(rest);
        const glm::vec3 n = glm::normalize(r * rest);
        for (int k = 0; k < 3; ++k) {
            const glm::vec3& p = faces[i + size_t(k)];
            const glm::vec2 uv = a.x >= a.y && a.x >= a.z ? glm::vec2(rest.x > 0.0f ? -p.z : p.z, -p.y)
                                 : a.y >= a.z              ? glm::vec2(p.x, rest.y > 0.0f ? p.z : -p.z)
                                                           : glm::vec2(rest.z > 0.0f ? p.x : -p.x, -p.y);
            Vertex x{};
            x.position = glm::vec3(m * glm::vec4(p, 1.0f));
            x.color = tint;
            x.normal = n;
            x.uv = uv / size;
            v.push_back(x);
        }
    }
}

// The triangle of a model (`model`: its corners scaled to the breakable) nearest a piece's face: its middle, and facing
// its way. The tree only skips branches too far to win, so the answer is the one a look at every triangle gives
// (G475: that look, for every face of every piece, was 1.3 s of KD's first frame).
// Without the tree (tree false, KHY_PIECE_TREE=0): every triangle in turn, the lowest score, ties the lowest index.
uint32_t nearestModelTriangle(const TriangleBvh& model, const glm::vec3& at, const glm::vec3& normal, bool tree = true) {
    const auto score = [&](uint32_t t) {
        const glm::vec3* p = model.corners(t);
        const glm::vec3 n = glm::cross(p[1] - p[0], p[2] - p[0]);
        const float len = glm::length(n);
        if (len < 1e-10f) return std::numeric_limits<float>::infinity();
        // Facing away or across costs as much as 5 cm of distance: an edge's face takes the side it faces.
        return glm::distance(at, closestPointOnTriangle(at, p[0], p[1], p[2])) + 0.05f * (1.0f - std::max(0.0f, glm::dot(n / len, normal)));
    };
    if (tree) return model.nearest(at, score, 0u);
    uint32_t best = 0u;
    float bestScore = std::numeric_limits<float>::infinity();
    for (uint32_t t = 0; t < uint32_t(model.triangles()); ++t) {
        const float s = score(t);
        if (s < bestScore) { bestScore = s; best = t; }
    }
    return best;
}

// Where `p` is on the picture of the model's triangle `t`: the picture's place at the triangle's point nearest p, so
// a face never reaches past its own part of an atlas.
glm::vec2 modelUv(const BreakableLook& look, const glm::vec3& fit, uint32_t t, const glm::vec3& p) {
    const size_t i = size_t(t) * 3;
    const glm::vec3 a = look.corners[i].position * fit, b = look.corners[i + 1].position * fit, c = look.corners[i + 2].position * fit;
    const glm::vec3 q = closestPointOnTriangle(p, a, b, c);
    const glm::vec3 e0 = b - a, e1 = c - a, d = q - a;
    const float d00 = glm::dot(e0, e0), d01 = glm::dot(e0, e1), d11 = glm::dot(e1, e1), d20 = glm::dot(d, e0), d21 = glm::dot(d, e1);
    const float denom = d00 * d11 - d01 * d01;
    if (std::abs(denom) < 1e-14f) return look.uv[i];
    const float v = (d11 * d20 - d01 * d21) / denom, w = (d00 * d21 - d01 * d20) / denom;
    return look.uv[i] * (1.0f - v - w) + look.uv[i + 1] * v + look.uv[i + 2] * w;
}

// The model's triangles (look's corners scaled by `fit`) inside a convex piece whose surface is `outer` and `crack`
// (triangles, outward), each clipped to it (Sutherland-Hodgman against each face's plane). A triangle lying on a face
// counts as inside (2 mm), so a board's carved front comes with it.
// Without the tree (tree false, KHY_PIECE_TREE=0) every triangle of the model is tested against the piece's bounds in turn.
std::vector<BreakableOwnTriangle> modelInsidePiece(const TriangleBvh& model, const std::vector<glm::vec3>& outer, const std::vector<glm::vec3>& crack,
                                                   bool tree = true) {
    std::vector<BreakableOwnTriangle> out;
    struct Plane { glm::vec3 n; float d; };
    std::vector<Plane> planes;
    glm::vec3 lo(1e30f), hi(-1e30f);
    const auto addPlanes = [&](const std::vector<glm::vec3>& tris) {
        for (size_t i = 0; i + 2 < tris.size(); i += 3) {
            const glm::vec3 n0 = glm::cross(tris[i + 1] - tris[i], tris[i + 2] - tris[i]);
            const float len = glm::length(n0);
            for (size_t k = i; k < i + 3; ++k) { lo = glm::min(lo, tris[k]); hi = glm::max(hi, tris[k]); }
            if (len < 1e-10f) continue;
            const Plane p{ n0 / len, glm::dot(n0 / len, tris[i]) };
            bool same = false;
            for (const Plane& q : planes) same = same || (glm::dot(q.n, p.n) > 0.9999f && std::abs(q.d - p.d) < 1e-4f);
            if (!same) planes.push_back(p);
        }
    };
    addPlanes(outer);
    addPlanes(crack);
    if (planes.empty()) return out;
    constexpr float kOn = 0.002f;
    lo -= glm::vec3(kOn);
    hi += glm::vec3(kOn);
    std::vector<glm::vec3> poly, next;
    std::vector<uint32_t> near; // only the triangles whose bounds meet the piece's, in the model's order
    if (tree) {
        model.overlapping(lo, hi, near);
    } else { // the same bounds test, triangle by triangle
        near.clear();
        for (uint32_t t = 0; t < uint32_t(model.triangles()); ++t) {
            const glm::vec3* abc = model.corners(t);
            const glm::vec3 tlo = glm::min(abc[0], glm::min(abc[1], abc[2])), thi = glm::max(abc[0], glm::max(abc[1], abc[2]));
            if (glm::all(glm::lessThanEqual(tlo, hi)) && glm::all(glm::lessThanEqual(lo, thi))) near.push_back(t);
        }
    }
    for (const uint32_t t : near) {
        const glm::vec3* abc = model.corners(t);
        poly.assign({ abc[0], abc[1], abc[2] });
        for (const Plane& p : planes) {
            next.clear();
            for (size_t i = 0; i < poly.size(); ++i) {
                const glm::vec3& u = poly[i];
                const glm::vec3& v = poly[(i + 1) % poly.size()];
                const float du = glm::dot(p.n, u) - p.d - kOn, dv = glm::dot(p.n, v) - p.d - kOn;
                if (du <= 0.0f) next.push_back(u);
                if ((du <= 0.0f) != (dv <= 0.0f)) next.push_back(u + (v - u) * (du / (du - dv)));
            }
            poly.swap(next);
            if (poly.size() < 3) break;
        }
        for (size_t i = 1; i + 1 < poly.size(); ++i) out.push_back({ { poly[0], poly[i], poly[i + 1] }, t });
    }
    return out;
}

// The outer faces of a piece (triangles, outward, in the item's space) that the model's own triangles inside it do not
// lie on: a Synty board's ends and edges, or a piece of the wood between a wall's two skins. A face counts as covered
// where model surface facing its way runs within 2 cm of it (a board's carved lines); a face only partly covered is
// moved `in` metres inside, under the model, so the model still shows where it is.
// `outlinedOnly` (a whole part's piece, G678): an uncovered face is kept only where the model outlines it (outlinedShare).
std::vector<glm::vec3> uncoveredFaces(const std::vector<glm::vec3>& faces, const std::vector<BreakableOwnTriangle>& own, float in,
                                      bool outlinedOnly = false) {
    constexpr float kNear = 0.02f;
    std::vector<glm::vec3> out;
    for (size_t i = 0; i + 2 < faces.size(); i += 3) {
        const glm::vec3 n0 = glm::cross(faces[i + 1] - faces[i], faces[i + 2] - faces[i]);
        const float len = glm::length(n0);
        if (len < 1e-10f) continue;
        const glm::vec3 n = n0 / len;
        const glm::vec3 mid = (faces[i] + faces[i + 1] + faces[i + 2]) / 3.0f;
        const glm::vec3 samples[4] = { mid, glm::mix(mid, faces[i], 0.8f), glm::mix(mid, faces[i + 1], 0.8f), glm::mix(mid, faces[i + 2], 0.8f) };
        int covered = 0;
        for (const glm::vec3& s : samples) {
            for (const BreakableOwnTriangle& o : own) {
                const glm::vec3 m0 = glm::cross(o.p[1] - o.p[0], o.p[2] - o.p[0]);
                const float ml = glm::length(m0);
                if (ml < 1e-10f) continue;
                const glm::vec3 m = m0 / ml;
                if (glm::dot(m, n) < 0.7f || std::abs(glm::dot(s - o.p[0], m)) > kNear) continue;
                if (glm::distance(s, closestPointOnTriangle(s, o.p[0], o.p[1], o.p[2])) < kNear) {
                    ++covered;
                    break;
                }
            }
        }
        if (covered == 4) continue;
        if (outlinedOnly && outlinedShare(faces[i], faces[i + 1], faces[i + 2], own) < kOutlinedFace) continue;
        const glm::vec3 shift = covered > 0 ? -n * in : glm::vec3(0.0f);
        for (size_t k = i; k < i + 3; ++k) out.push_back(faces[k] + shift);
    }
    return out;
}

// A part's model placed where it stands in the structure, kept only inside the part's box (breakable.structure part.cut).
struct PartCut {
    bool on = false;
    glm::mat4 place{1.0f};
};

// One look for a structure whose parts each have a model (breakable.structure part.model): each part's model fitted into
// its box (its size along the part's turned axes; the model's own x, y, z go along the part's right, up and their cross)
// and moved to its place, all in the structure's own space, after the whole structure's model if it has one. The
// pieces then draw it as they draw one model: whole while nothing has broken, each piece its share once it has.
std::shared_ptr<const BreakableLook> mergedPartLook(const BreakableLook* whole, const std::vector<StructurePart>& parts,
                                                    const std::vector<std::shared_ptr<const BreakableLook>>& partModels,
                                                    const std::vector<PartCut>& cuts) {
    auto out = std::make_shared<BreakableLook>();
    glm::vec3 lo(1e30f), hi(-1e30f);
    const auto textureIndex = [&](const BreakableLook& from, uint16_t t) -> uint16_t {
        if (t == 0 || size_t(t) > from.textures.size()) return 0;
        const std::string& name = from.textures[size_t(t) - 1];
        const auto it = std::find(out->textures.begin(), out->textures.end(), name);
        if (it != out->textures.end()) return uint16_t(it - out->textures.begin() + 1);
        out->textures.push_back(name);
        return uint16_t(out->textures.size());
    };
    // keep (a cut): only what lies inside this box (the part's, in the structure's space), each triangle clipped to it.
    struct Keep { glm::vec3 centre; glm::quat rotation; glm::vec3 half; };
    const auto add = [&](const BreakableLook& from, const glm::mat4& place, const Keep* keep) {
        const glm::mat3 normals = glm::transpose(glm::inverse(glm::mat3(place)));
        const bool pictured = from.pictured();
        std::vector<std::pair<glm::vec3, glm::vec2>> poly, next;
        for (size_t t = 0; t + 2 < from.corners.size(); t += 3) {
            Vertex v[3];
            for (int k = 0; k < 3; ++k) {
                v[k] = from.corners[t + size_t(k)];
                v[k].position = glm::vec3(place * glm::vec4(v[k].position, 1.0f));
                const glm::vec3 n = normals * v[k].normal;
                v[k].normal = glm::dot(n, n) > 1e-12f ? glm::normalize(n) : glm::vec3(0.0f, 1.0f, 0.0f);
            }
            poly.clear();
            for (int k = 0; k < 3; ++k) poly.emplace_back(v[k].position, pictured ? from.uv[t + size_t(k)] : glm::vec2(0.0f));
            if (keep) { // Sutherland-Hodgman against the box's six faces (2 mm slack: a hinge's face on the wall comes along)
                const glm::mat3 axes = glm::mat3_cast(keep->rotation);
                for (int a = 0; a < 3 && poly.size() >= 3; ++a)
                    for (float sign : { 1.0f, -1.0f }) {
                        const glm::vec3 n = axes[a] * sign;
                        const float d = glm::dot(n, keep->centre) + keep->half[a] + 0.002f;
                        next.clear();
                        for (size_t i = 0; i < poly.size(); ++i) {
                            const auto& u = poly[i];
                            const auto& w = poly[(i + 1) % poly.size()];
                            const float du = glm::dot(n, u.first) - d, dw = glm::dot(n, w.first) - d;
                            if (du <= 0.0f) next.push_back(u);
                            if ((du <= 0.0f) != (dw <= 0.0f)) {
                                const float s = du / (du - dw);
                                next.emplace_back(u.first + (w.first - u.first) * s, u.second + (w.second - u.second) * s);
                            }
                        }
                        poly.swap(next);
                        if (poly.size() < 3) break;
                    }
                if (poly.size() < 3) continue;
            }
            const uint16_t tex = pictured ? textureIndex(from, from.triangleTexture[t / 3]) : uint16_t(0);
            const glm::vec3 tint = t / 3 < from.triangleTint.size() ? from.triangleTint[t / 3] : glm::vec3(1.0f);
            for (size_t i = 1; i + 1 < poly.size(); ++i)
                for (size_t k : { size_t(0), i, i + 1 }) {
                    Vertex x = v[0];
                    x.position = poly[k].first;
                    lo = glm::min(lo, x.position);
                    hi = glm::max(hi, x.position);
                    out->corners.push_back(x);
                    out->uv.push_back(poly[k].second);
                    if (k == i + 1) {
                        out->triangleTexture.push_back(tex);
                        out->triangleTint.push_back(tint);
                    }
                }
        }
    };
    if (whole) add(*whole, glm::mat4(1.0f), nullptr);
    for (size_t i = 0; i < parts.size() && i < partModels.size(); ++i) {
        const BreakableLook* m = partModels[i].get();
        if (!m) continue;
        if (i < cuts.size() && cuts[i].on) {
            const Keep keep{ parts[i].centre, parts[i].rotation, parts[i].size * 0.5f };
            const size_t had = out->corners.size();
            add(*m, cuts[i].place, &keep);
            // (G677, BUILD 322e12fe7: a woken town tree drew as a plain dark green box: a cut that keeps nothing of its
            // model leaves the part with no look of its own. Said once per run, with where the model landed.)
            static bool told = false;
            if (out->corners.size() == had && !told) {
                told = true;
                const glm::vec3 at = glm::vec3(cuts[i].place[3]);
                khy::log::get("Breakables")->warn("structure: part {}'s cut keeps none of its model's {} triangles (model middle at ({:.2f}, {:.2f}, "
                                                  "{:.2f}), box middle ({:.2f}, {:.2f}, {:.2f}) half ({:.2f}, {:.2f}, {:.2f}), model size ({:.2f}, "
                                                  "{:.2f}, {:.2f})): it draws as a plain box",
                                                  i + 1, m->corners.size() / 3, at.x, at.y, at.z, keep.centre.x, keep.centre.y, keep.centre.z,
                                                  keep.half.x, keep.half.y, keep.half.z, m->size.x, m->size.y, m->size.z);
            }
            continue;
        }
        const glm::vec3 fit = parts[i].size / glm::max(m->size, glm::vec3(1e-4f));
        add(*m, glm::translate(glm::mat4(1.0f), parts[i].centre) * glm::mat4_cast(parts[i].rotation) * glm::scale(glm::mat4(1.0f), fit), nullptr);
    }
    if (out->corners.empty()) return nullptr;
    out->size = hi - lo;
    out->centre = glm::vec3(0.0f); // the structure's own space: its corners are where its parts are
    if (whole) out->asset = whole->asset;
    return out;
}

// The picture's list of `tex` for slot `slot`.
std::vector<Vertex>& picturedList(std::vector<std::pair<uint8_t, std::vector<Vertex>>>& tex, uint8_t slot) {
    for (auto& [s, v] : tex)
        if (s == slot) return v;
    return tex.emplace_back(slot, std::vector<Vertex>()).second;
}

// breakable.ball's look: a UV sphere 1 m across (8 rings, 12 segments), scaled to the ball.
const std::shared_ptr<const BreakableLook>& ballLook() {
    static const std::shared_ptr<const BreakableLook> ball = [] {
        auto b = std::make_shared<BreakableLook>();
        const int rings = 8, segs = 12;
        auto at = [&](int i, int j) {
            const float th = 3.14159265f * float(i) / float(rings), ph = 6.28318531f * float(j) / float(segs);
            return glm::vec3(std::sin(th) * std::cos(ph), std::cos(th), std::sin(th) * std::sin(ph)) * 0.5f;
        };
        auto corner = [&](const glm::vec3& p) {
            Vertex v{};
            v.position = p;
            v.normal = glm::normalize(p);
            b->corners.push_back(v);
        };
        for (int i = 0; i < rings; ++i)
            for (int j = 0; j < segs; ++j) {
                const glm::vec3 a = at(i, j), c = at(i + 1, j), d = at(i + 1, j + 1), e = at(i, j + 1);
                if (i > 0) { corner(a); corner(d); corner(c); }
                if (i < rings - 1) { corner(a); corner(e); corner(d); }
            }
        b->size = glm::vec3(1.0f);
        return b;
    }();
    return ball;
}

// Moves a tet mesh's outside corners (those of faces only one tet has) onto the ball of `radius` round its origin.
void roundOntoBall(TetMeshData& tets, float radius) {
    std::map<std::array<uint32_t, 3>, int> faces;
    static constexpr int kFace[4][3] = { { 0, 1, 2 }, { 0, 1, 3 }, { 0, 2, 3 }, { 1, 2, 3 } };
    for (const auto& t : tets.tets)
        for (const auto& f : kFace) {
            std::array<uint32_t, 3> k = { t[size_t(f[0])], t[size_t(f[1])], t[size_t(f[2])] };
            std::sort(k.begin(), k.end());
            ++faces[k];
        }
    std::vector<bool> outside(tets.vertices.size(), false);
    for (const auto& [k, n] : faces)
        if (n == 1)
            for (uint32_t v : k) outside[v] = true;
    for (size_t v = 0; v < tets.vertices.size(); ++v) {
        const float len = glm::length(tets.vertices[v]);
        if (outside[v] && len > 1e-6f) tets.vertices[v] *= radius / len;
    }
}

// A convex solid as its faces (convex polygons, counter-clockwise seen
// from outside), each on the object's outside or a crack: what crumble()
// cuts with Voronoi planes. Exact, and microseconds per piece.
// Kept apart from khy::clipSolid (ImpactFracture.h) on purpose: that one
// drops repeated corners and slivers, which changes the crumbs and how fast
// the implosion rubble goes quiet (Demolition tests, task 132b).
struct CrumbleFace {
    std::vector<glm::vec3> corners;
    bool outside = false;
};
using CrumbleSolid = std::vector<CrumbleFace>;

// What's left of `solid` where dot(n, x) <= d: each face clipped
// (Sutherland-Hodgman), the cut closed with a new inside face.
CrumbleSolid clipCrumble(const CrumbleSolid& solid, const glm::vec3& n, float d) {
    CrumbleSolid out;
    std::vector<glm::vec3> cut;
    for (const CrumbleFace& f : solid) {
        CrumbleFace kept;
        kept.outside = f.outside;
        for (size_t i = 0; i < f.corners.size(); ++i) {
            const glm::vec3& a = f.corners[i];
            const glm::vec3& b = f.corners[(i + 1) % f.corners.size()];
            const float da = glm::dot(n, a) - d, db = glm::dot(n, b) - d;
            if (da <= 0.0f) kept.corners.push_back(a);
            if ((da < 0.0f && db > 0.0f) || (da > 0.0f && db < 0.0f)) {
                const glm::vec3 x = a + (b - a) * (da / (da - db));
                kept.corners.push_back(x);
                cut.push_back(x);
            } else if (da == 0.0f) {
                cut.push_back(a);
            }
        }
        if (kept.corners.size() >= 3) out.push_back(std::move(kept));
    }
    if (cut.size() >= 3 && !out.empty()) {
        // The cap: the cut points in order round their middle, facing n.
        glm::vec3 mid(0.0f);
        for (const glm::vec3& p : cut) mid += p;
        mid /= float(cut.size());
        const glm::vec3 u = glm::normalize(std::fabs(n.x) < 0.9f ? glm::cross(n, glm::vec3(1, 0, 0)) : glm::cross(n, glm::vec3(0, 1, 0)));
        const glm::vec3 v = glm::cross(n, u);
        std::sort(cut.begin(), cut.end(), [&](const glm::vec3& a, const glm::vec3& b) {
            return std::atan2(glm::dot(a - mid, v), glm::dot(a - mid, u)) < std::atan2(glm::dot(b - mid, v), glm::dot(b - mid, u));
        });
        CrumbleFace cap;
        for (const glm::vec3& p : cut)
            if (cap.corners.empty() || (glm::length(p - cap.corners.back()) > 1e-6f && glm::length(p - cap.corners.front()) > 1e-6f)) cap.corners.push_back(p);
        if (cap.corners.size() >= 3) out.push_back(std::move(cap));
    }
    return out;
}

// Volume and centre of volume: tets from the first corner to every face's fan.
float solidVolume(const CrumbleSolid& solid) {
    if (solid.empty()) return 0.0f;
    const glm::vec3 o = solid[0].corners[0];
    float v = 0.0f;
    for (const CrumbleFace& f : solid)
        for (size_t i = 1; i + 1 < f.corners.size(); ++i) v += glm::dot(f.corners[0] - o, glm::cross(f.corners[i] - o, f.corners[i + 1] - o)) / 6.0f;
    return v;
}
glm::vec3 solidCentre(const CrumbleSolid& solid) {
    const glm::vec3 o = solid[0].corners[0];
    glm::vec3 c(0.0f);
    float v = 0.0f;
    for (const CrumbleFace& f : solid)
        for (size_t i = 1; i + 1 < f.corners.size(); ++i) {
            const float t = glm::dot(f.corners[0] - o, glm::cross(f.corners[i] - o, f.corners[i + 1] - o)) / 6.0f;
            c += t * (o + f.corners[0] + f.corners[i] + f.corners[i + 1]) * 0.25f;
            v += t;
        }
    return v > 1e-12f ? c / v : o;
}
bool insideSolid(const CrumbleSolid& solid, const glm::vec3& p) {
    for (const CrumbleFace& f : solid) {
        // Newell's normal: sound even when three corners are nearly in a line.
        glm::vec3 n(0.0f);
        for (size_t i = 0; i < f.corners.size(); ++i) n += glm::cross(f.corners[i], f.corners[(i + 1) % f.corners.size()]);
        if (glm::dot(n, p - f.corners[0]) > 0.0f) return false;
    }
    return true;
}

// Settling rubble creeps by hundredths of a millimetre for seconds before
// Jolt puts it to sleep: drawn where it was until it has moved half a
// millimetre (or turned about as much at its far side), it costs nothing.
bool moved(const glm::mat4& now, const glm::mat4& drawn) {
    for (int k = 0; k < 3; ++k)
        if (glm::length(glm::vec3(now[k] - drawn[k])) > 1e-3f) return true;
    return glm::length(glm::vec3(now[3] - drawn[3])) > 5e-4f;
}

} // namespace

ScriptBreakables::ScriptBreakables(RigidWorld& world) : m_rigid(world), m_fasteners(std::make_unique<Fasteners>(m_rigid)) {
    if constexpr (dev::kEnabled) editor::watch::addBreakables(this); // the editor's "Soft and breakable"
}

ScriptBreakables::~ScriptBreakables() {
    m_fasteners.reset(); // its joints, before the pieces they hold
    if constexpr (dev::kEnabled) editor::watch::removeBreakables(this);
}

void ScriptBreakables::bind(ScriptVM& vm) {
    bindBreakablePins(vm, m_rigid); // breakable.pin / pinned / unpin (khy/BreakablePin.h)
    bindBreakableBake(vm, *this);   // breakable.save / load: a baked wreck (khy/BreakableBake.h)
    bindBullets(vm, *this);         // bullet.fire / made (khy/ScriptBullets.h)
    bindFasteners(vm, *m_fasteners); // fastener.* (khy/ScriptFasteners.h)
    bindJoints(vm, m_rigid);         // breakable.joint* (khy/ScriptJoints.h)
    // The shared materials (khy/MaterialLibrary.h, task 220, docs/MATERIALS.md).
    // materials.get(id) -> {id, label, about, sign, density, compression, tension, shear, hit_strength, young, poisson,
    // crush_energy, breaks, cell_spread, piece, grain, dent, color, metallic, roughness, sound, particles, indestructible} or nil
    vm.registerFunction("materials", "get", [](lua_State* L) {
        const MaterialInfo* m = MaterialLibrary::shared().find(luaL_checkstring(L, 1));
        if (!m) {
            lua_pushnil(L);
            return 1;
        }
        pushMaterial(L, *m);
        return 1;
    });
    // materials.stylize(pattern, {strength, soften, levels, step_softness, saturation, tint = Vec or {r, g, b}, tint_amount})
    // or nil: colour pictures whose path matches `pattern` (* = any run of characters, "*" every one) load stylised
    // (khy/TextureStyle.h): flatter and more cartoony. A material id instead of a pattern styles that material's texture.
    // Set it before the pictures load (the top of a script); materials.styles() -> {pattern = style, ...}.
    vm.registerFunction("materials", "stylize", [](lua_State* L) {
        std::string pattern = luaL_checkstring(L, 1);
        if (const MaterialInfo* m = MaterialLibrary::shared().find(pattern); m && !m->texture.empty()) pattern = m->texture;
        if (lua_isnoneornil(L, 2)) {
            TextureStyles::shared().remove(pattern);
            return 0;
        }
        luaL_checktype(L, 2, LUA_TTABLE);
        TextureStyle st;
        st.strength = std::clamp(ScriptVM::fieldNumber(L, 2, "strength", st.strength), 0.0f, 1.0f);
        st.soften = std::clamp(ScriptVM::fieldNumber(L, 2, "soften", st.soften), 0.0f, 1.0f);
        st.levels = std::clamp(int(ScriptVM::fieldNumber(L, 2, "levels", float(st.levels))), 0, 32);
        st.stepSoftness = std::clamp(ScriptVM::fieldNumber(L, 2, "step_softness", st.stepSoftness), 0.0f, 1.0f);
        st.saturation = std::clamp(ScriptVM::fieldNumber(L, 2, "saturation", st.saturation), 0.0f, 3.0f);
        st.tint = glm::clamp(ScriptVM::fieldVec3(L, 2, "tint", st.tint), glm::vec3(0.0f), glm::vec3(1.0f));
        st.tintAmount = std::clamp(ScriptVM::fieldNumber(L, 2, "tint_amount", st.tintAmount), 0.0f, 1.0f);
        TextureStyles::shared().set(pattern, st);
        return 0;
    });
    vm.registerFunction("materials", "styles", [](lua_State* L) {
        const auto& rules = TextureStyles::shared().rules();
        lua_createtable(L, 0, int(rules.size()));
        for (const TextureStyles::Rule& r : rules) {
            const TextureStyle& st = r.style;
            lua_createtable(L, 0, 7);
            lua_pushnumber(L, double(st.strength));
            lua_setfield(L, -2, "strength");
            lua_pushnumber(L, double(st.soften));
            lua_setfield(L, -2, "soften");
            lua_pushinteger(L, st.levels);
            lua_setfield(L, -2, "levels");
            lua_pushnumber(L, double(st.stepSoftness));
            lua_setfield(L, -2, "step_softness");
            lua_pushnumber(L, double(st.saturation));
            lua_setfield(L, -2, "saturation");
            ScriptVM::pushVec3(L, st.tint);
            lua_setfield(L, -2, "tint");
            lua_pushnumber(L, double(st.tintAmount));
            lua_setfield(L, -2, "tint_amount");
            lua_setfield(L, -2, r.pattern.c_str());
        }
        return 1;
    });
    // materials.of("Pack/SM_Prop_...") -> what that prop is made of (PropMaterials), or nil
    vm.registerFunction("materials", "of", [](lua_State* L) {
        const std::string made = PropMaterials::shared().of(luaL_checkstring(L, 1));
        if (made.empty()) lua_pushnil(L);
        else lua_pushlstring(L, made.data(), made.size());
        return 1;
    });
    // materials.names() -> {"stone", "concrete", ...}: every material, the built-in ones first
    // materials.impact(id, {mass, radius, speed, thickness, size}) -> {kind, radius, depth, energy, force}: what one
    // blow does to it (MaterialInfo::impact): kind "none", "chip", "break", "shatter", "dent" or "tear"; nil for an unknown id.
    vm.registerFunction("materials", "impact", [](lua_State* L) {
        const MaterialInfo* m = MaterialLibrary::shared().find(luaL_checkstring(L, 1));
        if (!m) return 0;
        luaL_checktype(L, 2, LUA_TTABLE);
        MaterialInfo::Impact b;
        b.mass = ScriptVM::fieldNumber(L, 2, "mass", b.mass);
        b.radius = ScriptVM::fieldNumber(L, 2, "radius", b.radius);
        b.speed = ScriptVM::fieldNumber(L, 2, "speed", b.speed);
        b.thickness = ScriptVM::fieldNumber(L, 2, "thickness", b.thickness);
        b.size = ScriptVM::fieldNumber(L, 2, "size", b.size);
        const MaterialInfo::Response r = m->impact(b);
        static const char* kKinds[] = { "none", "chip", "break", "shatter", "dent", "tear" };
        lua_createtable(L, 0, 5);
        lua_pushstring(L, kKinds[int(r.kind)]);
        lua_setfield(L, -2, "kind");
        lua_pushnumber(L, double(r.radius));
        lua_setfield(L, -2, "radius");
        lua_pushnumber(L, double(r.depth));
        lua_setfield(L, -2, "depth");
        lua_pushnumber(L, double(r.energy));
        lua_setfield(L, -2, "energy");
        lua_pushnumber(L, double(r.force));
        lua_setfield(L, -2, "force");
        return 1;
    });
    vm.registerFunction("materials", "names", [](lua_State* L) {
        const std::vector<std::string> names = MaterialLibrary::shared().names();
        lua_createtable(L, int(names.size()), 0);
        for (size_t i = 0; i < names.size(); ++i) {
            lua_pushlstring(L, names[i].data(), names[i].size());
            lua_rawseti(L, -2, lua_Integer(i + 1));
        }
        return 1;
    });
    // materials.define{ id = {label, density, breaks, like = "brick", ...} }: adds materials or changes them, for
    // every script and the engine (the fields of docs/MATERIALS.md). Returns true, or nil and what is wrong.
    vm.registerFunction("materials", "define", [](lua_State* L) {
        luaL_checktype(L, 1, LUA_TTABLE);
        std::string error;
        if (!MaterialLibrary::shared().add(ScriptVM::toJson(L, 1), &error)) {
            lua_pushnil(L);
            lua_pushlstring(L, error.data(), error.size());
            return 2;
        }
        lua_pushboolean(L, 1);
        return 1;
    });
    // breakable.box{pos, size, material = "stone", pattern, chunk, arm = 3, velocity, strength, yaw | rot | quat} -> id
    // (turned like physics.box: yaw degrees about up, rot = Vec of Euler degrees, or quat = {x, y, z, w})
    vm.registerFunction("breakable", "box", [this, &vm](lua_State* L) {
        luaL_checktype(L, 1, LUA_TTABLE);
        const std::string src = vm.currentSourceCopy(); // it changes when Lua calls back
        size_t mine = 0;
        for (const Item& i : m_items) mine += i.source == src;
        if (mine >= maxPerScript) return luaL_error(L, "breakable.box: this script already has %d breakables", int(maxPerScript));
        uint8_t netLook = 0;
        std::string materialId;
        const Look look = lookArg(L, 1, "breakable.box", netLook, materialId);
        script_net::RigidBoxSpawn d;
        d.look = netLook;
        d.size = glm::clamp(ScriptVM::fieldVec3(L, 1, "size", glm::vec3(1.0f)), glm::vec3(0.02f), glm::vec3(20.0f));
        d.pattern = int(look.pattern);
        const std::string pat = ScriptVM::fieldString(L, 1, "pattern", "");
        if (!pat.empty()) {
            const std::pair<const char*, FracturePattern> names[] = { { "shards", FracturePattern::Shards }, { "voronoi", FracturePattern::Voronoi },
                                                                      { "splinters", FracturePattern::Splinters }, { "radial", FracturePattern::Radial },
                                                                      { "solid", FracturePattern::Solid } };
            bool found = false;
            for (const auto& [n, f] : names)
                if (pat == n) {
                    d.pattern = int(f);
                    found = true;
                }
            if (!found) return luaL_error(L, "breakable.box: unknown pattern '%s' (shards, voronoi, splinters, radial, solid)", pat.c_str());
        }
        d.chunk = std::clamp(ScriptVM::fieldNumber(L, 1, "chunk", look.chunk), 0.05f, 20.0f);
        d.seed = uint32_t(ScriptVM::fieldNumber(L, 1, "seed", 1.0f));
        d.strength = std::max(1.0f, ScriptVM::fieldNumber(L, 1, "strength", look.strength));
        d.armSeconds = std::clamp(ScriptVM::fieldNumber(L, 1, "arm", 3.0f), 0.0f, 600.0f);
        d.position = ScriptVM::fieldVec3(L, 1, "pos", glm::vec3(0, 1, 0));
        d.velocity = ScriptVM::fieldVec3(L, 1, "velocity", glm::vec3(0.0f));
        d.rotation = script_body::readRotation(L, 1);
        // model = the id models.load gave: drawn instead of the box while it is whole, fitted to the box, and its
        // pieces keep its pictures on their outer faces. Not sent to other players: they see the box.
        std::shared_ptr<const BreakableLook> model;
        lua_getfield(L, 1, "model");
        if (!lua_isnil(L, -1)) {
            if (!lua_isnumber(L, -1)) return luaL_error(L, "breakable.box: model must be the id models.load gave");
            if (modelLook) model = modelLook(static_cast<long long>(lua_tointeger(L, -1)));
            if (!model) return luaL_error(L, "breakable.box: model %d is not a loaded model", int(lua_tointeger(L, -1)));
        }
        lua_pop(L, 1);
        // tune = {toughness, pierce, shatter, bend, thickness, hollow = "auto"|"solid"|"hollow"}: this one's own physics.
        MaterialTuning tuning;
        lua_getfield(L, 1, "tune");
        if (lua_istable(L, -1)) {
            const int t = lua_gettop(L);
            tuning.toughness = ScriptVM::fieldNumber(L, t, "toughness", 1.0f);
            tuning.pierce = ScriptVM::fieldNumber(L, t, "pierce", 1.0f);
            tuning.shatter = ScriptVM::fieldNumber(L, t, "shatter", 1.0f);
            tuning.bend = ScriptVM::fieldNumber(L, t, "bend", 1.0f);
            tuning.thickness = std::max(ScriptVM::fieldNumber(L, t, "thickness", 0.0f), 0.0f);
            const std::string hollow = ScriptVM::fieldString(L, t, "hollow", "auto");
            if (!MaterialTuning::hollowFromName(hollow, tuning.hollow)) return luaL_error(L, "breakable.box: tune.hollow '%s' is not auto, solid or hollow", hollow.c_str());
            // Through the data form, so Lua and files clamp the same way.
            std::string why;
            if (!MaterialTuning::fromJson(tuning.toJson(), tuning, &why)) return luaL_error(L, "breakable.box: tune: %s", why.c_str());
        }
        lua_pop(L, 1);
        const uint32_t id = make(d, src, false, model, materialId, tuning);
        if (!id) {
            lua_pushnil(L);
            lua_pushstring(L, "the physics world is full");
            return 2;
        }
        if (model) {
            Item& made = m_items.back();
            made.model = model;
            made.modelScale = d.size / glm::max(model->size, glm::vec3(1e-4f));
        }
        lua_pushinteger(L, lua_Integer(id));
        return 1;
    });
    // breakable.femfx() -> false: no FEMFX here, every breakable is rigid pieces (a game with FEMFX answers true, and
    // makes box/ball{femfx = true} there; femfx = true here is ignored).
    vm.registerFunction("breakable", "femfx", [](lua_State* L) {
        lua_pushboolean(L, 0);
        return 1;
    });
    // breakable.ball{pos, radius = 0.15, velocity, material = "iron", seed, arm = 0} -> id: a ball that can break things and
    // be broken (G384: the same call as on FEMFX). A sphere of triangles voxelised into the breakable, as box{model=}.
    vm.registerFunction("breakable", "ball", [this, &vm](lua_State* L) {
        luaL_checktype(L, 1, LUA_TTABLE);
        const std::string src = vm.currentSourceCopy();
        size_t mine = 0;
        for (const Item& i : m_items) mine += i.source == src;
        if (mine >= maxPerScript) return luaL_error(L, "breakable.ball: this script already has %d breakables", int(maxPerScript));
        lua_getfield(L, 1, "material");
        const bool hasMaterial = !lua_isnil(L, -1);
        lua_pop(L, 1);
        if (!hasMaterial) {
            lua_pushstring(L, "iron");
            lua_setfield(L, 1, "material");
        }
        uint8_t netLook = 0;
        std::string materialId;
        const Look look = lookArg(L, 1, "breakable.ball", netLook, materialId);
        const float r = std::clamp(ScriptVM::fieldNumber(L, 1, "radius", 0.15f), 0.03f, 2.0f);
        const std::shared_ptr<const BreakableLook>& unitBall = ballLook();
        script_net::RigidBoxSpawn d;
        d.look = netLook;
        d.size = glm::vec3(2.0f * r);
        d.pattern = int(look.pattern);
        d.chunk = std::clamp(ScriptVM::fieldNumber(L, 1, "chunk", std::min(look.chunk, r)), 0.05f, 20.0f);
        d.seed = uint32_t(ScriptVM::fieldNumber(L, 1, "seed", 1.0f));
        d.strength = std::max(1.0f, ScriptVM::fieldNumber(L, 1, "strength", look.strength));
        d.armSeconds = std::clamp(ScriptVM::fieldNumber(L, 1, "arm", 0.0f), 0.0f, 600.0f);
        d.position = ScriptVM::fieldVec3(L, 1, "pos", glm::vec3(0, 1, 0));
        d.velocity = ScriptVM::fieldVec3(L, 1, "velocity", glm::vec3(0.0f));
        const uint32_t id = make(d, src, false, unitBall, materialId, MaterialTuning{});
        if (!id) {
            lua_pushnil(L);
            lua_pushstring(L, "the physics world is full");
            return 2;
        }
        lua_pushinteger(L, lua_Integer(id));
        return 1;
    });
    auto owned = [this](lua_State* L, int idx, const char* what) -> Item& {
        const auto id = uint32_t(luaL_checkinteger(L, idx));
        for (Item& i : m_items)
            if (i.id == id) return i;
        khy::luaError(L, "%s: %d is not a breakable made by a script", what, int(id));
        return m_items.front();
    };
    vm.registerFunction("breakable", "remove", [this, owned](lua_State* L) {
        remove(owned(L, 1, "breakable.remove").id);
        return 0;
    });
    vm.registerFunction("breakable", "broken", [this, owned](lua_State* L) {
        lua_pushboolean(L, m_rigid.bodyCount(owned(L, 1, "breakable.broken").id) > 1);
        return 1;
    });
    vm.registerFunction("breakable", "pieces", [this, owned](lua_State* L) {
        lua_pushinteger(L, lua_Integer(m_rigid.bodyCount(owned(L, 1, "breakable.pieces").id)));
        return 1;
    });
    // breakable.char(id, pos, radius, amount) -> pieces darkened: burnt round pos (a fire that went through it), drawn
    // into the pieces' colours and kept by breakable.save. breakable.char(id) -> how many of its pieces are burnt (0.3+).
    vm.registerFunction("breakable", "char", [this, owned](lua_State* L) {
        Item& item = owned(L, 1, "breakable.char");
        if (lua_isnoneornil(L, 2)) {
            const RigidFracture* f = m_rigid.fracture(item.id);
            lua_Integer n = 0;
            for (uint32_t c = 0; f && c < f->chunks.size(); ++c)
                n += m_rigid.bodyOf(item.id, c) != RigidWorld::kNoBody && charOf(item, *f, c) >= 0.3f;
            lua_pushinteger(L, n);
            return 1;
        }
        const glm::vec3 pos = ScriptVM::toVec3(L, 2);
        const float radius = float(luaL_checknumber(L, 3));
        const float amount = float(luaL_optnumber(L, 4, 1.0));
        lua_pushinteger(L, lua_Integer(charRound(item.id, pos, radius, amount)));
        return 1;
    });
    // breakable.sleep(id) -> bodies stopped: every piece of it (and the crumbs made from it) asleep where it lies now,
    // until something touches it (a wreck set up by a simulated blow, then kept as it settled).
    vm.registerFunction("breakable", "sleep", [this, owned](lua_State* L) {
        lua_pushinteger(L, lua_Integer(m_rigid.sleep(owned(L, 1, "breakable.sleep").id)));
        return 1;
    });
    // breakable.atRest(ids) -> at rest, awake: true when no body of them (one id or a list) or of their crumbs is awake, and
    // how many are (G487: a wrecked house goes back to its static stand-in once it has settled; ids no script made count 0).
    vm.registerFunction("breakable", "atRest", [this, owned](lua_State* L) {
        size_t awake = 0;
        if (lua_istable(L, 1)) {
            for (lua_Integer k = 1; k <= luaL_len(L, 1); ++k) {
                lua_rawgeti(L, 1, k);
                const bool isId = lua_isinteger(L, -1) != 0;
                const lua_Integer id = isId ? lua_tointeger(L, -1) : 0;
                lua_pop(L, 1);
                if (!isId) khy::luaError(L, "breakable.atRest: ids must be breakable ids");
                awake += m_rigid.awakeBodies(uint32_t(id));
            }
        } else {
            awake = m_rigid.awakeBodies(owned(L, 1, "breakable.atRest").id);
        }
        lua_pushboolean(L, awake == 0 ? 1 : 0);
        lua_pushinteger(L, lua_Integer(awake));
        return 2;
    });
    // breakable.plate{pos, size, material = "steel", rotation = Vec(pitch, yaw, roll) degrees, color} -> body: a plate
    // (size.z thick) that dents where things land on it and bullets hit it, by its material (MaterialInfo::impact).
    vm.registerFunction("breakable", "plate", [this, &vm](lua_State* L) {
        luaL_checktype(L, 1, LUA_TTABLE);
        const std::string material = ScriptVM::fieldString(L, 1, "material", "steel");
        const MaterialInfo* m = MaterialLibrary::shared().find(material);
        if (!m) return luaL_error(L, "breakable.plate: unknown material '%s' (materials.names() lists them)", material.c_str());
        const glm::vec3 size = glm::clamp(ScriptVM::fieldVec3(L, 1, "size", glm::vec3(1.0f, 1.0f, 0.002f)), glm::vec3(0.001f), glm::vec3(20.0f));
        const glm::vec3 turn = glm::radians(ScriptVM::fieldVec3(L, 1, "rotation", glm::vec3(0.0f)));
        const glm::vec3 color = ScriptVM::fieldVec3(L, 1, "color", m->color);
        const RigidWorld::BodyId body = addPlate(ScriptVM::fieldVec3(L, 1, "pos", glm::vec3(0.0f)), size, glm::quat(turn), material, color,
                                                 vm.currentSource());
        if (body == RigidWorld::kNoBody) return 0;
        lua_pushinteger(L, lua_Integer(body));
        return 1;
    });
    // breakable.dented(body) -> how deep a plate is dented at its deepest, m (0 for no plate).
    vm.registerFunction("breakable", "dented", [this](lua_State* L) {
        lua_pushnumber(L, double(plateDeepest(RigidWorld::BodyId(luaL_checkinteger(L, 1)))));
        return 1;
    });
    vm.registerFunction("breakable", "count", [this](lua_State* L) {
        lua_pushinteger(L, lua_Integer(m_items.size()));
        return 1;
    });
    // breakable.release(id, part [, push]) -> {body, ...}: part `part` (1 = the first of breakable.structure's parts)
    // comes off whole: every bond to the other parts breaks, its own stay, the world no longer holds it, and its
    // bodies get `push` (Vec, m/s). The last nail out frees the plank (RigidBreakables::releasePart).
    vm.registerFunction("breakable", "release", [this](lua_State* L) {
        const uint32_t id = uint32_t(luaL_checkinteger(L, 1));
        const lua_Integer part = luaL_checkinteger(L, 2);
        const glm::vec3 push = lua_isnoneornil(L, 3) ? glm::vec3(0.0f) : ScriptVM::toVec3(L, 3);
        std::vector<RigidWorld::BodyId> bodies;
        if (part >= 1) bodies = m_rigid.releasePart(id, uint32_t(part - 1), push);
        lua_createtable(L, int(bodies.size()), 0);
        for (size_t i = 0; i < bodies.size(); ++i) {
            lua_pushinteger(L, lua_Integer(bodies[i]));
            lua_rawseti(L, -2, lua_Integer(i + 1));
        }
        return 1;
    });
    // breakable.partOf(id, body [, pos]) -> part (1-based, as breakable.structure's list), or nil: the part the piece
    // of `body` nearest `pos` (its middle without one) came from; and held: the body is still held up in the structure
    // (static, joined to an anchor; false for a loose piece, however it stands).
    vm.registerFunction("breakable", "partOf", [this](lua_State* L) {
        const uint32_t id = uint32_t(luaL_checkinteger(L, 1));
        const RigidWorld::BodyId body = RigidWorld::BodyId(luaL_checkinteger(L, 2));
        const glm::vec3 at = lua_isnoneornil(L, 3) ? m_rigid.world().position(body) : ScriptVM::toVec3(L, 3);
        const uint32_t part = m_rigid.partOfBody(id, body, at);
        if (part == UINT32_MAX) lua_pushnil(L);
        else lua_pushinteger(L, lua_Integer(part) + 1);
        lua_pushboolean(L, part != UINT32_MAX && m_rigid.bodyHeld(id, body));
        return 2;
    });
    // breakable.structure{pos, parts = {{pos, size, material, chunk, anchor, seed, grain, rotation | right + up, joins, joinArea}...}, ground = true, arm = 1, sturdiness = 1, slowestHit = 0, grip = 1.5,
    //                    fracture = false, smallest = 0.04, growth = 0.45} -> id
    vm.registerFunction("breakable", "structure", [this, &vm](lua_State* L) {
        KHY_PROFILE_SCOPE("Breakables.structure"); // the whole call (looks, cut, bodies), named in a capture
        luaL_checktype(L, 1, LUA_TTABLE);
        const std::string& src = vm.currentSource();
        size_t mine = 0;
        for (const Item& i : m_items) mine += i.source == src;
        if (mine >= maxPerScript) return luaL_error(L, "breakable.structure: this script already has %d breakables", int(maxPerScript));
        lua_getfield(L, 1, "parts");
        if (!lua_istable(L, -1)) return luaL_error(L, "breakable.structure: parts must be a list of boxes");
        const int partsAt = lua_gettop(L);
        const lua_Integer n = luaL_len(L, partsAt);
        if (n < 1 || n > 1024) return luaL_error(L, "breakable.structure: 1 to 1024 parts");
        // Materials in the order the parts first name them.
        std::vector<RigidFracture::Material> materials;
        std::vector<StructurePart> parts;
        // model = the id models.load gave, per part: that part is drawn as this model (a Synty plank, post or iron sheet)
        // fitted into its box along its turned axes, and each piece it breaks into shows the model's own triangles inside
        // it. A structure built from separate models looks the same whole and broken: no swap to boxes (KD shed, 2026-11-30).
        std::vector<std::shared_ptr<const BreakableLook>> partModels;
        std::vector<PartCut> partCuts;
        for (lua_Integer i = 1; i <= n; ++i) {
            lua_rawgeti(L, partsAt, i);
            if (!lua_istable(L, -1)) return luaL_error(L, "breakable.structure: part %d is not a table", int(i));
            const int t = lua_gettop(L);
            StructurePart part;
            part.centre = ScriptVM::fieldVec3(L, t, "pos", glm::vec3(0.0f));
            // At least 12 mm a side (thinner hulls jitter in Jolt, as a shell's wall). It was 5 cm: a 3 cm board was
            // made 5 cm thick round its centre, sank into the post it lay on, shared no face with it and took no nail (G390).
            part.size = glm::clamp(ScriptVM::fieldVec3(L, t, "size", glm::vec3(1.0f)), glm::vec3(0.012f), glm::vec3(40.0f));
            const std::string name = ScriptVM::fieldString(L, t, "material", "stone");
            size_t m = 0;
            while (m < materials.size() && materials[m].name != name) ++m;
            if (m == materials.size()) {
                RigidFracture::Material mat;
                if (!structureMaterial(name, mat))
                    return luaL_error(L, "breakable.structure: unknown material '%s' (materials.names() lists them)", name.c_str());
                materials.push_back(mat);
            }
            part.material = uint8_t(m);
            part.chunk = std::clamp(ScriptVM::fieldNumber(L, t, "chunk", 0.0f), 0.0f, 20.0f);
            if (part.chunk > 0.0f) part.chunk = std::max(part.chunk, 0.1f);
            part.anchor = ScriptVM::fieldBool(L, t, "anchor", false);
            part.seed = uint32_t(ScriptVM::fieldNumber(L, t, "seed", float(i)));
            // grain = "x", "y" or "z": the way a wooden part's grain runs (a plank's length); it splits along it.
            const std::string grain = ScriptVM::fieldString(L, t, "grain", "y");
            if (grain == "x") part.grainAxis = 0;
            else if (grain == "y") part.grainAxis = 1;
            else if (grain == "z") part.grainAxis = 2;
            else return luaL_error(L, "breakable.structure: part %d grain must be \"x\", \"y\" or \"z\"", int(i));
            // Turned: rotation = Vec(pitch, yaw, roll) degrees, or its own axes right and up (models.islands gives them):
            // size.x along right, size.y along up.
            lua_getfield(L, t, "right");
            const bool hasAxes = !lua_isnil(L, -1);
            lua_pop(L, 1);
            if (hasAxes) {
                const glm::vec3 r = ScriptVM::fieldVec3(L, t, "right", glm::vec3(1.0f, 0.0f, 0.0f));
                const glm::vec3 u0 = ScriptVM::fieldVec3(L, t, "up", glm::vec3(0.0f, 1.0f, 0.0f));
                if (glm::length(r) < 1e-6f || glm::length(glm::cross(r, u0)) < 1e-6f)
                    return luaL_error(L, "breakable.structure: part %d right and up must be two different directions", int(i));
                const glm::vec3 x = glm::normalize(r), z = glm::normalize(glm::cross(x, u0)), y = glm::cross(z, x);
                part.rotation = glm::normalize(glm::quat_cast(glm::mat3(x, y, z)));
            } else {
                part.rotation = glm::quat(glm::radians(ScriptVM::fieldVec3(L, t, "rotation", glm::vec3(0.0f))));
            }
            // joins = {k, ...}: joined to those parts (1-based, this list) where they come nearest, joinArea m^2 (a sloping
            // roof sheet on a wall's top edge: no face touches, khy::StructurePart::joins).
            lua_getfield(L, t, "joins");
            if (lua_istable(L, -1))
                for (lua_Integer k = 1; k <= luaL_len(L, -1); ++k) {
                    lua_rawgeti(L, -1, k);
                    const lua_Integer j = lua_tointeger(L, -1);
                    lua_pop(L, 1);
                    if (j < 1 || j > n) return luaL_error(L, "breakable.structure: part %d joins %d, not a part", int(i), int(j));
                    part.joins.push_back(uint32_t(j - 1));
                }
            lua_pop(L, 1);
            part.joinArea = std::clamp(ScriptVM::fieldNumber(L, t, "joinArea", part.joinArea), 1e-5f, 10.0f);
            // touching = true: only touches its neighbours, held by breakable.joint ties alone (a board with no nails falls).
            part.touching = ScriptVM::fieldBool(L, t, "touching", false);
            lua_getfield(L, t, "model");
            std::shared_ptr<const BreakableLook> partModel;
            if (!lua_isnil(L, -1)) {
                if (!lua_isnumber(L, -1)) return luaL_error(L, "breakable.structure: part %d model must be the id models.load gave", int(i));
                if (modelLook) partModel = modelLook(static_cast<long long>(lua_tointeger(L, -1)));
                if (!partModel) return luaL_error(L, "breakable.structure: part %d model %d is not a loaded model", int(i), int(lua_tointeger(L, -1)));
            }
            lua_pop(L, 1);
            // cut = { pos, right, up, scale }: the model is not fitted into the box but stands where it does in the
            // structure (its bounds' middle at pos, its own x and y along right and up, its own size times scale: a
            // number or a Vec, default 1), and the part keeps only the triangles inside its box: a hinge or a handle
            // cut out of a whole Synty shed, a trunk and a crown cut out of a town tree spawned at 1.1 (G677).
            PartCut cut;
            lua_getfield(L, t, "cut");
            if (lua_istable(L, -1)) {
                const int ct = lua_gettop(L);
                if (!partModel) return luaL_error(L, "breakable.structure: part %d has cut but no model", int(i));
                const glm::vec3 r = ScriptVM::fieldVec3(L, ct, "right", glm::vec3(1.0f, 0.0f, 0.0f));
                const glm::vec3 u0 = ScriptVM::fieldVec3(L, ct, "up", glm::vec3(0.0f, 1.0f, 0.0f));
                if (glm::length(r) < 1e-6f || glm::length(glm::cross(r, u0)) < 1e-6f)
                    return luaL_error(L, "breakable.structure: part %d cut right and up must be two different directions", int(i));
                const glm::vec3 x = glm::normalize(r), z = glm::normalize(glm::cross(x, u0)), y = glm::cross(z, x);
                cut.on = true;
                const glm::vec3 scale = ScriptVM::fieldVec3(L, ct, "scale", glm::vec3(1.0f));
                if (!(glm::all(glm::greaterThanEqual(scale, glm::vec3(0.01f))) && glm::all(glm::lessThanEqual(scale, glm::vec3(100.0f)))))
                    return luaL_error(L, "breakable.structure: part %d cut scale must be 0.01 to 100", int(i));
                cut.place = glm::translate(glm::mat4(1.0f), ScriptVM::fieldVec3(L, ct, "pos", glm::vec3(0.0f))) * glm::mat4(glm::mat3(x, y, z)) *
                            glm::scale(glm::mat4(1.0f), scale);
            }
            lua_pop(L, 1);
            partCuts.push_back(cut);
            partModels.push_back(std::move(partModel));
            parts.push_back(part);
            lua_pop(L, 1);
        }
        lua_pop(L, 1);
        if (materials.size() > 255) return luaL_error(L, "breakable.structure: too many materials");
        // model = the id models.load gave: the parts are in its own space (models.islands), it is drawn as the model while
        // whole, and its pieces wear its pictures on their outer faces (the Synty shed rebuilt piece by piece).
        std::shared_ptr<const BreakableLook> model;
        lua_getfield(L, 1, "model");
        if (!lua_isnil(L, -1)) {
            if (!lua_isnumber(L, -1)) return luaL_error(L, "breakable.structure: model must be the id models.load gave");
            if (modelLook) model = modelLook(static_cast<long long>(lua_tointeger(L, -1)));
            if (!model) return luaL_error(L, "breakable.structure: model %d is not a loaded model", int(lua_tointeger(L, -1)));
        }
        lua_pop(L, 1);
        if (model)
            for (StructurePart& part : parts) part.centre -= model->centre; // around the model's middle, as its corners are
        const bool wholeModel = model != nullptr;
        // The structure stands where its model's middle is; a merged part look is drawn around 0, so keep this one's.
        const glm::vec3 modelCentre = model ? model->centre : glm::vec3(0.0f);
        // G376 r2 (PC 13 Dec: breakable.structure 1.7 s of a cold CB start over 16 calls): each stage's time in the log line
        // below, so the next round goes after the biggest (part looks, the cut into pieces, or the physics bodies)
        const auto lookStart = std::chrono::steady_clock::now();
        if (std::any_of(partModels.begin(), partModels.end(), [](const auto& pm) { return pm != nullptr; }))
            model = mergedPartLook(model.get(), parts, partModels, partCuts);
        // (G677: a piece draws its model only when the look has pictures (BreakableLook::pictured) and pieces are textured;
        // otherwise it is a plain box in its material's colour, as a woken town tree's crown was. Said once per run.)
        {
            static bool told = false;
            const bool anyPartModel = std::any_of(partModels.begin(), partModels.end(), [](const auto& pm) { return pm != nullptr; });
            if (anyPartModel && !told && (!model || !model->pictured() || !textured)) {
                told = true;
                khy::log::get("Breakables")->warn("structure: its part models give {} (textures {}, corners {}, pieces textured {}): its pieces draw as "
                                                  "plain boxes", model ? "a look without pictures" : "no look", model ? model->textures.size() : 0,
                                                  model ? model->corners.size() : 0, textured);
            }
        }
        const double lookMs = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - lookStart).count();
        StructureOptions so;
        so.cell = std::clamp(ScriptVM::fieldNumber(L, 1, "cell", 0.1f), 0.03f, 0.5f);
        so.maxPiecesPerPart = 64;
        // exact: pieces cut along the Voronoi planes themselves (task 144), and wood's pieces come out long along its grain.
        so.exact = ScriptVM::fieldBool(L, 1, "exact", false);
        // bend: steel parts with a chunk bend where a big hit lands instead of holding (task 27, StructureOptions::bend).
        so.bend = ScriptVM::fieldBool(L, 1, "bend", false);
        RigidBreakables::Options ro;
        ro.structural = true;
        // fracture: a hard hit or blast cuts the pieces round it by the material (splinters in wood, shards in glass).
        ro.fracture.enabled = ScriptVM::fieldBool(L, 1, "fracture", false);
        // smallest / growth: the pieces a hit cuts are `smallest` m at the hit and `growth` m bigger per m away
        // from it (KD B20: concrete slab chunks, not gravel). The defaults are RigidBreakables::Options::Fracture's.
        ro.fracture.smallest = std::clamp(ScriptVM::fieldNumber(L, 1, "smallest", ro.fracture.smallest), 0.01f, 1.0f);
        ro.fracture.growth = std::clamp(ScriptVM::fieldNumber(L, 1, "growth", ro.fracture.growth), 0.0f, 3.0f);
        ro.anchorBottom = ScriptVM::fieldBool(L, 1, "ground", true) ? 0.05f : -1.0f;
        ro.armAfterSeconds = std::clamp(ScriptVM::fieldNumber(L, 1, "arm", 1.0f), 0.0f, 600.0f);
        ro.strengthScale = std::clamp(ScriptVM::fieldNumber(L, 1, "sturdiness", 1.0f), 1e-3f, 1e3f);
        // slowestHit: m/s; slower touches (settling rubble) break nothing (Options::minHitSpeed)
        ro.minHitSpeed = std::clamp(ScriptVM::fieldNumber(L, 1, "slowestHit", 0.0f), 0.0f, 50.0f);
        ro.mixedGrip = std::clamp(ScriptVM::fieldNumber(L, 1, "grip", 1.5f), 0.1f, 100.0f);
        std::vector<glm::vec3> colors;
        // A structure made only of glass (shatters, smooth: lookOf) draws see-through like a glass box (KD's double
        // glazing, Kees 2026-12-07: "make the glass look like glass"); one with any other material draws solid.
        bool allGlass = !materials.empty();
        for (const RigidFracture::Material& mat : materials) {
            uint8_t net = 0;
            const MaterialInfo* info = MaterialLibrary::shared().find(mat.name);
            if (!info || !lookOf(*info, net).glass) { allGlass = false; break; }
        }
        const auto cutStart = std::chrono::steady_clock::now();
        RigidFracture f = khy::makeStructure(parts, materials, so);
        const double cutMs = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - cutStart).count();
        colors.reserve(f.chunks.size());
        for (const RigidFracture::Chunk& c : f.chunks) colors.push_back(structureColor(f.materials[c.material].name));
        const glm::vec3 at = ScriptVM::fieldVec3(L, 1, "pos", glm::vec3(0.0f)) + modelCentre;
        const auto addStart = std::chrono::steady_clock::now();
        const size_t chunkCount = f.chunks.size();
        const uint32_t partsKept = f.partsKept;
        const bool bondsKept = f.bondsKept;
        const uint32_t id = makeStructure(std::move(f), at, ro, std::move(colors), src);
        // Whether the cut came from the kept parts: a first start (or KHY_STRUCTURE_KEEP=0, or a new build) cuts every
        // part, a later start reads them back, so two runs' ms only compare with the same kept counts.
        khy::log::get("Breakables")->info("structure: {} piece(s) into the world in {:.0f} ms ({} parts: looks {:.0f} ms, cut {:.0f} ms; "
                                          "{} part cut(s) kept from before, bonds {})",
                                     chunkCount, std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - addStart).count(),
                                     parts.size(), lookMs, cutMs, partsKept, bondsKept ? "kept" : "found");
        if (id && allGlass)
            for (Item& i : m_items)
                if (i.id == id) i.glass = true;
        if (id && model)
            for (Item& i : m_items)
                if (i.id == id) {
                    i.model = model;
                    i.modelScale = glm::vec3(1.0f);
                    for (const auto& pm : partModels) i.partModelled.push_back(pm ? 1 : wholeModel ? 0 : 2);
                }
        if (!id) {
            lua_pushnil(L);
            lua_pushstring(L, "the physics world is full");
            return 2;
        }
        // layers = physics.layer("Walls"): what the camera's see-through may hide (layersOf)
        if (const float layers = ScriptVM::fieldNumber(L, 1, "layers", 1.0f); layers >= 1.0f)
            for (Item& i : m_items)
                if (i.id == id) i.layers = uint32_t(layers);
        lua_pushinteger(L, lua_Integer(id));
        return 1;
    });
    // breakable.setLayers(id, layers): which layers it is on for the camera's see-through (physics.layer("Walls"), a
    // mask): only what is on the see-through's layers may be hidden between the camera and the player (layersOf).
    vm.registerFunction("breakable", "setLayers", [this, owned](lua_State* L) {
        const uint32_t id = owned(L, 1, "breakable.setLayers").id;
        const lua_Integer layers = luaL_checkinteger(L, 2);
        if (layers < 0 || layers > lua_Integer(0xffffffffu)) return luaL_error(L, "breakable.setLayers: a layer mask (physics.layer(name))");
        for (Item& i : m_items)
            if (i.id == id) i.layers = uint32_t(layers);
        return 0;
    });
    // breakable.sturdiness(id, x): x its weight limits (a fire weakening it, a game's knob)
    vm.registerFunction("breakable", "sturdiness", [this, owned](lua_State* L) {
        const uint32_t id = owned(L, 1, "breakable.sturdiness").id;
        const float x = float(luaL_checknumber(L, 2));
        if (!(x > 0.0f)) return luaL_error(L, "breakable.sturdiness: must be above 0");
        m_rigid.setStrengthScale(id, std::min(x, 1000.0f));
        return 0;
    });
    // breakable.slowestHit(id [, mps]) -> mps: touches slower than this break nothing (settling rubble); 0 = all count
    vm.registerFunction("breakable", "slowestHit", [this, owned](lua_State* L) {
        const uint32_t id = owned(L, 1, "breakable.slowestHit").id;
        if (!lua_isnoneornil(L, 2)) {
            const float v = float(luaL_checknumber(L, 2));
            if (!(v >= 0.0f)) return luaL_error(L, "breakable.slowestHit: must be 0 or more");
            m_rigid.setMinHitSpeed(id, std::min(v, 50.0f));
        }
        lua_pushnumber(L, double(m_rigid.minHitSpeed(id)));
        return 1;
    });
    // breakable.stress(id) -> how close its worst joint is to giving under weight (1 = gives)
    vm.registerFunction("breakable", "stress", [this, owned](lua_State* L) {
        const std::vector<float> s = m_rigid.chunkStress(owned(L, 1, "breakable.stress").id);
        lua_pushnumber(L, s.empty() ? 0.0 : double(*std::max_element(s.begin(), s.end())));
        return 1;
    });
    // breakable.gravity([times]) -> times: gravity times this for the loose pieces of every breakable made from now on (1 =
    // the world's; RigidBreakables::setPieceGravity). Above 1 rubble drops and settles faster and reads heavier (KD, Kees
    // 2026-12-05: "feel less floaty"). The editor's Watch panel shows it on a breakable's row.
    vm.registerFunction("breakable", "gravity", [](lua_State* L) {
        if (lua_isnumber(L, 1)) RigidBreakables::setPieceGravity(float(lua_tonumber(L, 1)));
        lua_pushnumber(L, lua_Number(RigidBreakables::pieceGravity()));
        return 1;
    });
    // breakable.supportedSleep([on]) -> on: G298, rubble sleeps only with something under it, and a sleeping piece left in
    // the air is woken and falls (RigidBreakables::supportedSleep; off by default). Every breakable, now.
    vm.registerFunction("breakable", "supportedSleep", [this](lua_State* L) {
        if (lua_isboolean(L, 1)) m_rigid.supportedSleep = lua_toboolean(L, 1) != 0;
        lua_pushboolean(L, m_rigid.supportedSleep ? 1 : 0);
        return 1;
    });
    // breakable.steadyLoads([kg]) -> kg, pieces, most: G697, bodies at least kg heavy resting on or leaning on a structure's
    // fixed pieces push on them as long as they touch (RigidBreakables::sustainedLoadMass; 0 off, default 100; for pieces
    // made after it is set), and after the last step how many pieces were pushed and the largest push (N).
    vm.registerFunction("breakable", "steadyLoads", [this](lua_State* L) {
        if (lua_isnumber(L, 1)) m_rigid.sustainedLoadMass = std::max(0.0f, float(lua_tonumber(L, 1)));
        lua_pushnumber(L, lua_Number(m_rigid.sustainedLoadMass));
        lua_pushinteger(L, lua_Integer(m_rigid.sustainedLoadsLastStep()));
        lua_pushnumber(L, lua_Number(m_rigid.sustainedLoadMostLastStep()));
        return 3;
    });
    // breakable.hanging() -> now, woken: sleeping loose pieces with nothing under them now (every piece checked; for logs
    // and tests), and how many supportedSleep has woken so far.
    vm.registerFunction("breakable", "hanging", [this](lua_State* L) {
        lua_pushinteger(L, lua_Integer(m_rigid.hangingNow()));
        lua_pushinteger(L, lua_Integer(m_rigid.hangingWoken()));
        return 2;
    });
    // breakable.standing(id) -> standing, total (m^3): the volume of its pieces still there and held up (in a static
    // body joined to an anchor), and the volume it was made with. standing / total: how much of a base still stands.
    vm.registerFunction("breakable", "standing", [this, owned](lua_State* L) {
        const uint32_t id = owned(L, 1, "breakable.standing").id;
        double standing = 0.0, total = 0.0;
        if (const RigidFracture* f = m_rigid.fracture(id)) {
            for (uint32_t c = 0; c < f->chunks.size(); ++c) {
                const RigidFracture::Chunk& ch = f->chunks[c];
                if (ch.parent == UINT32_MAX) total += double(ch.volume);
                if (m_rigid.chunkHeld(id, c)) standing += double(ch.volume);
            }
        }
        lua_pushnumber(L, standing);
        lua_pushnumber(L, total);
        return 2;
    });
    // breakable.blast(pos, radius [, impulse = 400 [, push = 0]]) -> bonds broken; push (m/s) throws the loose pieces away
    vm.registerFunction("breakable", "blast", [this](lua_State* L) {
        const glm::vec3 at = ScriptVM::toVec3(L, 1);
        const float radius = float(luaL_checknumber(L, 2));
        if (!(radius > 0.0f) || radius > 100.0f) return luaL_error(L, "breakable.blast: radius must be above 0 (metres)");
        const float push = std::clamp(float(luaL_optnumber(L, 4, 0.0)), 0.0f, 100.0f);
        // dir (optional): the way what it frees goes (a hammer's swing); without, out of the object.
        RigidBreakables::Blast blast{ at, float(luaL_optnumber(L, 3, 400.0)), radius, push };
        // 5th: dir as a Vec, or a table {dir = Vec, reach = m} (reach: how near the object must be for the
        // charge to burst it, RigidBreakables::chargeReach; default 0.65 x radius).
        auto has = [L](const char* key) {
            lua_getfield(L, 5, key);
            const bool there = !lua_isnil(L, -1);
            lua_pop(L, 1);
            return there;
        };
        if (lua_istable(L, 5) && (has("reach") || has("dir"))) {
            blast.dir = ScriptVM::fieldVec3(L, 5, "dir", glm::vec3(0.0f));
            blast.reach = float(ScriptVM::fieldNumber(L, 5, "reach", -1.0f));
            if (blast.reach > 100.0f) return luaL_error(L, "breakable.blast: reach %f is over 100 metres", double(blast.reach));
        } else if (!lua_isnoneornil(L, 5)) {
            blast.dir = ScriptVM::toVec3(L, 5);
        }
        if (!(glm::dot(blast.dir, blast.dir) < 1e12f)) blast.dir = glm::vec3(0.0f); // NaN or huge: none
        // Whole cardboard (creasing) models in reach cave in where the blast meets them first: its impulse on the
        // object's own mass, from the blast's side.
        for (Item& item : m_items) {
            if (!item.dents || m_rigid.bodyCount(item.id) > 1) continue;
            const RigidWorld::BodyId body = m_rigid.bodyOf(item.id, 0);
            const glm::vec3 centre = m_rigid.world().position(body);
            glm::vec3 way = blast.dir != glm::vec3(0.0f) ? glm::normalize(blast.dir) : centre - at;
            const float far = glm::length(centre - at);
            if (far > radius + 1.0f) continue;
            if (glm::dot(way, way) < 1e-8f) way = glm::vec3(0.0f, -1.0f, 0.0f);
            way = glm::normalize(way);
            const float mass = std::max(m_rigid.world().mass(body), 0.1f);
            const float share = std::clamp(1.0f - far / (radius + 1.0f), 0.2f, 1.0f);
            const RigidWorld::RayHit hit = m_rigid.world().raycast(at - way * 0.5f, way, far + 2.0f);
            const glm::vec3 spot = hit.hit && hit.body == body ? hit.point : centre - way * 0.2f;
            dentItem(item, spot, way * (blast.impulse * share / mass), mass, std::max(radius * 0.5f, 0.05f));
        }
        lua_pushinteger(L, lua_Integer(m_rigid.blast(std::vector<RigidBreakables::Blast>{ blast })));
        return 1;
    });
    // breakable.hit(pos, dir [, impulse = 5e5 [, reach = 0.5]]) -> {hits, depth, through, cut, cracked, flew, spalled, breakable} or nil:
    // a blow that cracks what it lands on for real, more with every hit on the same spot, and once the crack is
    // through, breaks its pieces out along dir (a sledgehammer, a pickaxe). Tune it with breakable.crack{...}.
    vm.registerFunction("breakable", "hit", [this](lua_State* L) {
        const glm::vec3 at = ScriptVM::toVec3(L, 1);
        const glm::vec3 dir = ScriptVM::toVec3(L, 2);
        if (!(glm::dot(dir, dir) > 1e-8f) || !(glm::dot(dir, dir) < 1e12f)) return luaL_error(L, "breakable.hit: dir must be a direction (into what is hit)");
        const float impulse = std::clamp(float(luaL_optnumber(L, 3, 5e5)), 0.0f, 1e9f);
        const float reach = std::clamp(float(luaL_optnumber(L, 4, 0.5)), 0.0f, 10.0f);
        const RigidBreakables::CrackHit h = m_rigid.crackHit(at, dir, impulse, reach);
        if (!h.object) {
            lua_pushnil(L);
            return 1;
        }
        lua_createtable(L, 0, 7);
        lua_pushinteger(L, h.hits);
        lua_setfield(L, -2, "hits");
        lua_pushnumber(L, double(h.depth));
        lua_setfield(L, -2, "depth");
        lua_pushboolean(L, h.through);
        lua_setfield(L, -2, "through");
        lua_pushinteger(L, lua_Integer(h.cut));
        lua_setfield(L, -2, "cut");
        lua_pushinteger(L, lua_Integer(h.cracked));
        lua_setfield(L, -2, "cracked");
        lua_pushinteger(L, lua_Integer(h.flew));
        lua_setfield(L, -2, "flew");
        lua_pushinteger(L, lua_Integer(h.spalled));
        lua_setfield(L, -2, "spalled");
        lua_pushinteger(L, lua_Integer(h.object));
        lua_setfield(L, -2, "breakable");
        return 1;
    });
    // breakable.crack([{spot, width, widen, hits, open, tilt, burst, spall, cut, maxThrough}]) -> the settings now, each
    // {value, label, hint, min, max}: how breakable.hit cracks things, for every script (values outside the range are an error).
    vm.registerFunction("breakable", "crack", [this](lua_State* L) {
        const auto& fields = RigidBreakables::crackFields();
        if (lua_istable(L, 1)) {
            lua_pushnil(L);
            while (lua_next(L, 1)) {
                lua_pop(L, 1);
                const char* key = lua_type(L, -1) == LUA_TSTRING ? lua_tostring(L, -1) : "?";
                if (std::none_of(fields.begin(), fields.end(), [key](const RigidBreakables::CrackField& f) { return std::string_view(f.key) == key; }))
                    return luaL_error(L, "breakable.crack: no setting '%s' (spot, width, widen, hits, open, tilt, burst, spall, cut, maxThrough)", key);
            }
            for (const RigidBreakables::CrackField& f : fields) {
                lua_getfield(L, 1, f.key);
                if (!lua_isnil(L, -1)) {
                    const float v = float(luaL_checknumber(L, -1));
                    if (!(v >= f.min && v <= f.max)) return luaL_error(L, "breakable.crack: %s must be %f to %f", f.key, double(f.min), double(f.max));
                    m_rigid.crack.*f.value = v;
                }
                lua_pop(L, 1);
            }
        } else if (!lua_isnoneornil(L, 1)) {
            return luaL_error(L, "breakable.crack: give a table of settings, or nothing to read them");
        }
        lua_createtable(L, 0, int(fields.size()));
        for (const RigidBreakables::CrackField& f : fields) {
            lua_createtable(L, 0, 5);
            lua_pushnumber(L, double(m_rigid.crack.*f.value));
            lua_setfield(L, -2, "value");
            lua_pushstring(L, f.label);
            lua_setfield(L, -2, "label");
            lua_pushstring(L, f.hint);
            lua_setfield(L, -2, "hint");
            lua_pushnumber(L, double(f.min));
            lua_setfield(L, -2, "min");
            lua_pushnumber(L, double(f.max));
            lua_setfield(L, -2, "max");
            lua_setfield(L, -2, f.key);
        }
        return 1;
    });
    // breakable.flying([minSpeed [, resting]]) -> the broken pieces flying faster than minSpeed m/s (default 4), each
    // {pos, velocity, speed, mass, radius, breakable}: for what isn't a physics character (an AI walking a
    // nav mesh) to be hit by them. Physics characters get hooks "DebrisHit" and "BreakableHit" from the engine.
    vm.registerFunction("breakable", "flying", [this](lua_State* L) {
        const float minSpeed = std::max(0.0f, float(luaL_optnumber(L, 1, 4.0)));
        const std::vector<RigidBreakables::Flying> f = m_rigid.flying(minSpeed, lua_toboolean(L, 2) != 0);
        lua_createtable(L, int(std::min<size_t>(f.size(), 1024)), 0);
        for (size_t i = 0; i < f.size() && i < 1024; ++i) {
            lua_createtable(L, 0, 6);
            ScriptVM::pushVec3(L, f[i].point);
            lua_setfield(L, -2, "pos");
            ScriptVM::pushVec3(L, f[i].velocity);
            lua_setfield(L, -2, "velocity");
            lua_pushnumber(L, static_cast<lua_Number>(glm::length(f[i].velocity)));
            lua_setfield(L, -2, "speed");
            lua_pushnumber(L, static_cast<lua_Number>(f[i].mass));
            lua_setfield(L, -2, "mass");
            lua_pushnumber(L, static_cast<lua_Number>(f[i].radius));
            lua_setfield(L, -2, "radius");
            lua_pushinteger(L, lua_Integer(f[i].object));
            lua_setfield(L, -2, "breakable");
            lua_rawseti(L, -2, lua_Integer(i + 1));
        }
        return 1;
    });
}

uint32_t ScriptBreakables::make(const script_net::RigidBoxSpawn& d, const std::string& source, bool standing, const std::shared_ptr<const BreakableLook>& model,
                                const std::string& material, const MaterialTuning& ownTuning) {
    Look look = kLooks[std::min<size_t>(d.look, std::size(kLooks) - 1)];
    // No material given: what the model is made of (its asset's name, or the project's choice in the Inspector).
    const std::string made = !material.empty() || !model || model->asset.empty() ? material : PropMaterials::shared().of(model->asset);
    const MaterialInfo* info = made.empty() ? nullptr : MaterialLibrary::shared().find(made);
    // Its own physics (Kees 2026-11-29: "a multiplier per type of item"): the asset's tuning (Inspector), then this
    // copy's (Lua tune = {...}), on a copy of the material that everything below reads.
    const MaterialTuning tuning = (model && !model->asset.empty() ? PropMaterials::shared().tuning(model->asset) : MaterialTuning{}).then(ownTuning);
    std::shared_ptr<const MaterialInfo> tuned;
    if (info && !tuning.isDefault()) {
        tuned = std::make_shared<const MaterialInfo>(tuning.apply(*info));
        info = tuned.get();
    }
    if (info && std::none_of(std::begin(kLooks), std::end(kLooks), [&](const Look& l) { return made == l.name; })) {
        uint8_t net = 0;
        look = lookOf(*info, net);
    }
    const std::string lookName = info ? info->id : std::string(look.name);
    const auto pattern = FracturePattern(std::min(d.pattern, int(FracturePattern::Solid)));
    // A model's own shape when there is one (its triangles voxelized, so the pieces are bits of the vase), else the box.
    const glm::vec3 fit = model ? d.size / glm::max(model->size, glm::vec3(1e-4f)) : glm::vec3(1.0f);
    TetMeshData tets;
    // A hollow material made from a model (cardboard, a plastic barrel, MaterialInfo::shell): its wall as prisms, cut
    // into flat pieces along the surface (khy::shellTets), not voxels (whose 3 cm steps showed as slats). The physics
    // wall is at least 12 mm (thinner hulls jitter in Jolt); its density is scaled so it weighs what the real wall does.
    const bool shellCut = model && info && info->shell > 0.0f && pattern != FracturePattern::Solid;
    ShellCut shell;
    float densityScale = 1.0f;
    if (shellCut) {
        std::vector<glm::vec3> p;
        std::vector<uint32_t> idx;
        p.reserve(model->corners.size());
        for (const Vertex& v : model->corners) {
            idx.push_back(uint32_t(p.size()));
            p.push_back(v.position * fit);
        }
        const float wall = std::max(info->shell, 0.012f);
        densityScale = info->shell / wall;
        shell = shellTets(p, idx, wall, std::max(d.chunk, 0.05f), 64, d.seed);
        tets = shell.mesh;
    }
    if (tets.tets.empty() && model) {
        std::vector<glm::vec3> p;
        std::vector<uint32_t> idx;
        p.reserve(model->corners.size());
        for (const Vertex& v : model->corners) {
            idx.push_back(uint32_t(p.size()));
            p.push_back(v.position * fit);
        }
        const float longest = std::max({ d.size.x, d.size.y, d.size.z });
        tets = voxelizeToTets(p, idx, std::max(0.03f, std::min(0.12f, longest / 10.0f)), 4000).mesh;
        // A hollow material (MaterialInfo::shell: cardboard, a plastic barrel): only the walls, so it is a box you can
        // put things in and it caves in where it is hit, not a block of cardboard.
        if (info && info->shell > 0.0f && !tets.tets.empty()) keepShell(tets, p, idx, std::max(info->shell, 0.03f));
        if (tets.tets.empty()) tets = boxTets(d.size); // an open or empty mesh: the box after all
        // A ball: the voxels' outside corners moved out onto the sphere, so it rolls (G384). Left stepped, it landed on
        // the flat faces the voxels leave at its poles and rocked to a stop like a box (0.29 m against a box's 0.33).
        if (model == ballLook()) roundOntoBall(tets, 0.5f * std::min({ d.size.x, d.size.y, d.size.z }));
    } else if (tets.tets.empty()) {
        tets = boxTets(d.size);
    }
    RigidFracture fracture;
    if (shellCut && !shell.mesh.tets.empty()) {
        fracture = makeRigidFracture(shell.mesh, shell.chunkOfTet, look.strength, 0.001f);
    } else if (pattern == FracturePattern::Solid) {
        fracture = makeRigidFracture(tets, std::vector<uint32_t>(tets.tets.size(), 0u), look.strength);
    } else {
        FractureSeedOptions o;
        o.pattern = pattern;
        o.chunkSize = d.chunk;
        o.seed = d.seed;
        const BakedFracture baked = bakeFracture(tets, o);
        fracture = makeRigidFracture(baked.cut.mesh, baked.cut.chunkOfTet, look.strength);
    }
    // Its pieces say what they are made of (a carry prompt, a price, a sound read this, not the Item).
    if (fracture.materials.empty()) fracture.materials.emplace_back();
    for (RigidFracture::Material& m : fracture.materials) {
        m.name = lookName;
        m.density = look.density * densityScale;
        if (info) { // its loose pieces move as the material says (G542)
            m.friction = info->rubbleFriction;
            m.restitution = info->rubbleBounce;
            m.spinLoss = info->rubbleSpinLoss;
            m.weight = info->rubbleWeight;
        }
    }
    RigidBreakables::Options ro;
    ro.density = look.density * densityScale;
    ro.strength = d.strength;
    ro.armAfterSeconds = d.armSeconds;
    ro.restitution = look.glass ? 0.2f : 0.1f;
    if (standing) {
        ro.structural = true;
        ro.anchorBottom = 0.05f;
        ro.breakThrough = 0.7f; // what breaks a pane or a plank wall goes on through it
        RigidFracture::Material m;
        if (structureMaterial(lookName, m)) ro.limits = m.limits; // ice and iron keep the defaults
    }
    const uint32_t id = m_rigid.add(std::move(fracture), d.position, standing ? glm::quat(1.0f, 0.0f, 0.0f, 0.0f) : d.rotation, ro, standing ? glm::vec3(0.0f) : d.velocity);
    if (!id) return 0;
    // A standing one isn't offered to the network (the description doesn't carry it).
    Item fresh;
    fresh.id = id;
    fresh.source = source;
    fresh.home = homeKey(source, d.position, m_rigid.fracture(id));
    fresh.color = look.color;
    fresh.glass = look.glass;
    if (!standing) fresh.netDesc = script_net::encode(d);
    fresh.material = lookName;
    fresh.tuned = tuned;
    m_items.push_back(std::move(fresh));
    // Cardboard and other creasing shells dent and fold where they are hit while whole (Kees 2026-11-28: "the box is
    // paper and should ... bend like cardboard").
    if (model && info && info->shell > 0.0f && (info->crease > 0.0f || info->dent > 0.0f)) {
        std::vector<glm::vec3> p;
        std::vector<uint32_t> idx;
        p.reserve(model->corners.size());
        for (const Vertex& v : model->corners) {
            idx.push_back(uint32_t(p.size()));
            p.push_back(v.position * fit);
        }
        auto dents = std::make_shared<Dents>(std::move(p), std::move(idx));
        dents->maxDepth = info->dent > 0.0f ? info->dent : 0.05f;
        m_items.back().dents = std::move(dents);
    }
    if (model) {
        // Each piece takes the colour of the model's surface nearest its middle (mean of the few nearest corners).
        Item& madeHere = m_items.back();
        madeHere.model = model;
        madeHere.modelScale = fit;
        if (const RigidFracture* f = m_rigid.fracture(id)) {
            madeHere.chunkColors.reserve(f->chunks.size());
            for (const RigidFracture::Chunk& chunk : f->chunks) {
                float best[4] = { 1e30f, 1e30f, 1e30f, 1e30f };
                glm::vec3 col[4] = { madeHere.color, madeHere.color, madeHere.color, madeHere.color };
                for (const Vertex& v : model->corners) {
                    const float dist = glm::dot(v.position * fit - chunk.centre, v.position * fit - chunk.centre);
                    int worst = 0;
                    for (int k = 1; k < 4; ++k) if (best[k] > best[worst]) worst = k;
                    if (dist < best[worst]) { best[worst] = dist; col[worst] = v.color; }
                }
                madeHere.chunkColors.push_back((col[0] + col[1] + col[2] + col[3]) * 0.25f);
            }
        }
    }
    offer(m_items.back());
    return id;
}

uint32_t ScriptBreakables::layersOf(uint32_t id) const {
    for (const Item& i : m_items)
        if (i.id == id) return i.layers;
    return 0u;
}

float ScriptBreakables::charOf(const Item& item, const RigidFracture& f, uint32_t chunk) const {
    if (item.chunkChar.empty()) return 0.0f;
    uint32_t from = chunk;
    while (from >= item.chunkChar.size() && from < f.chunks.size() && f.chunks[from].parent < from) from = f.chunks[from].parent;
    return from < item.chunkChar.size() ? item.chunkChar[from] : 0.0f;
}

size_t ScriptBreakables::charRound(uint32_t id, const glm::vec3& pos, float radius, float amount) {
    const RigidFracture* f = m_rigid.fracture(id);
    auto it = std::find_if(m_items.begin(), m_items.end(), [id](const Item& i) { return i.id == id; });
    if (!f || it == m_items.end() || radius <= 0.0f || amount <= 0.0f) return 0;
    Item& item = *it;
    // numbered as the pieces are now: the ones cut since the last charring take their parent's burn first
    const size_t had = item.chunkChar.size();
    std::vector<float> now(f->chunks.size(), 0.0f);
    for (uint32_t c = 0; c < now.size(); ++c) now[c] = c < had ? item.chunkChar[c] : charOf(item, *f, c);
    size_t darker = 0;
    for (uint32_t c = 0; c < now.size(); ++c) {
        if (m_rigid.bodyOf(id, c) == RigidWorld::kNoBody) continue; // gone
        const glm::vec3 at = glm::vec3(m_rigid.chunkTransform(id, c) * glm::vec4(f->chunks[c].centre, 1.0f));
        const float d = glm::length(at - pos);
        if (d >= radius) continue;
        const float want = std::clamp(amount, 0.0f, 1.0f) * (1.0f - d / radius); // charcoal at the middle, scorched at the edge
        if (want > now[c] + 0.01f) { now[c] = want; ++darker; }
    }
    item.chunkChar = std::move(now);
    if (darker) ++item.charStamp;
    return darker;
}

std::string ScriptBreakables::materialOf(uint32_t id) const {
    for (const Item& i : m_items)
        if (i.id == id) return i.material;
    return {};
}

uint32_t ScriptBreakables::makeStructure(RigidFracture fracture, const glm::vec3& position, const RigidBreakables::Options& options,
                                         std::vector<glm::vec3> chunkColors, const std::string& source) {
    const uint32_t id = m_rigid.add(std::move(fracture), position, glm::quat(1.0f, 0.0f, 0.0f, 0.0f), options);
    if (!id) return 0;
    Item item;
    item.id = id;
    item.source = source;
    item.home = homeKey(source, position, m_rigid.fracture(id));
    item.color = chunkColors.empty() ? glm::vec3(0.55f) : chunkColors.front();
    item.chunkColors = std::move(chunkColors);
    m_items.push_back(std::move(item)); // no network description: not offered
    return id;
}

void ScriptBreakables::offer(Item& item) {
    if (item.netDesc.empty()) return; // a structure: local for now
    if (!item.netId && onMade) item.netId = onMade(item.id, item.source, item.netDesc);
}

void ScriptBreakables::remove(uint32_t id) {
    for (const Item& i : m_items)
        if (i.id == id) {
            if (i.netId && onGone) onGone(i.netId);
            if (onRemoved) onRemoved(id);
        }
    m_rigid.remove(id);
    std::erase_if(m_items, [id](const Item& i) { return i.id == id; });
}

void ScriptBreakables::removeAtRest(const std::vector<uint32_t>& ids) {
    std::vector<uint32_t> resting; // RigidWorld::remove wakes what rests round a body it takes away
    for (const Item& i : m_items)
        if (!i.physicsOut && std::find(ids.begin(), ids.end(), i.id) == ids.end() && m_rigid.asleep(i.id)) resting.push_back(i.id);
    for (const uint32_t id : ids)
        if (id) remove(id);
    for (const uint32_t id : resting)
        if (!m_rigid.asleep(id)) m_rigid.sleep(id);
}

uint32_t ScriptBreakables::idOfNet(uint16_t netId) const {
    for (const Item& i : m_items)
        if (netId && i.netId == netId) return i.id;
    return 0;
}

void ScriptBreakables::replicateAll() {
    for (Item& i : m_items) offer(i);
}

void ScriptBreakables::forgetNetIds() {
    for (Item& i : m_items) i.netId = 0;
}

void ScriptBreakables::setNetId(uint32_t id, uint16_t netId) {
    for (Item& i : m_items)
        if (i.id == id) i.netId = netId;
}

const std::vector<uint8_t>* ScriptBreakables::descOf(uint32_t id) const {
    for (const Item& i : m_items)
        if (i.id == id) return i.netDesc.empty() ? nullptr : &i.netDesc; // a structure has none (local)
    return nullptr;
}

std::string ScriptBreakables::describe(uint32_t id) const {
    for (const Item& i : m_items) {
        if (i.id != id) continue;
        std::string what = i.model && !i.model->asset.empty() ? i.model->asset : (i.material.empty() ? std::string("breakable") : i.material);
        if (const size_t slash = what.find_last_of("/\\"); slash != std::string::npos) what = what.substr(slash + 1);
        std::string out = what + " (breakable " + std::to_string(id);
        if (!i.source.empty()) out += ", " + i.source;
        return out + ")";
    }
    return {};
}

std::string ScriptBreakables::sourceOf(uint32_t id) const {
    for (const Item& i : m_items)
        if (i.id == id) return i.source;
    return {};
}

void ScriptBreakables::setBroken(uint32_t id) {
    for (Item& i : m_items)
        if (i.id == id) i.broken = true;
}

std::vector<std::pair<uint32_t, uint16_t>> ScriptBreakables::netIds() const {
    std::vector<std::pair<uint32_t, uint16_t>> out;
    for (const Item& i : m_items)
        if (i.netId) out.emplace_back(i.id, i.netId);
    return out;
}

uint32_t ScriptBreakables::crumble(uint32_t id, uint32_t chunk, float pieceSize, float spread, const glm::vec3& push) {
    const RigidFracture* f = m_rigid.fracture(id);
    if (!f || chunk >= f->chunks.size() || !m_rigid.chunkPresent(id, chunk)) return 0;
    const RigidFracture::Chunk& c = f->chunks[chunk];
    pieceSize = std::max(pieceSize, 0.02f);
    glm::vec3 lo(1e30f), hi(-1e30f);
    for (const glm::vec3& p : c.hull) {
        lo = glm::min(lo, p);
        hi = glm::max(hi, p);
    }
    const glm::vec3 ext = hi - lo;
    if (std::max({ ext.x, ext.y, ext.z }) < 1.5f * pieceSize) return 0; // already about that small
    // The piece as a convex solid (its hull, what it collides with), each
    // face marked outside (on the object's surface) or inside (a crack).
    std::vector<glm::vec3> hullTris = convexHullTriangles(c.hull, 1e-4f);
    if (hullTris.size() < 12) return 0;
    struct Plane {
        glm::vec3 n;
        float d;
    };
    const float tol = std::max(0.004f, pieceSize * 0.1f);
    std::vector<Plane> outside;
    for (size_t t = 0; t + 2 < c.outerFaces.size(); t += 3) {
        const glm::vec3 x = glm::cross(c.outerFaces[t + 1] - c.outerFaces[t], c.outerFaces[t + 2] - c.outerFaces[t]);
        if (glm::length(x) < 1e-12f) continue;
        const glm::vec3 n = glm::normalize(x);
        const float d = glm::dot(n, c.outerFaces[t]);
        if (std::none_of(outside.begin(), outside.end(), [&](const Plane& q) { return glm::dot(q.n, n) > 0.99f && std::fabs(q.d - d) < tol * 0.5f; }))
            outside.push_back({ n, d });
    }
    CrumbleSolid solid;
    for (size_t t = 0; t + 2 < hullTris.size(); t += 3) {
        const glm::vec3 x = glm::cross(hullTris[t + 1] - hullTris[t], hullTris[t + 2] - hullTris[t]);
        if (glm::length(x) < 1e-12f) continue;
        const glm::vec3 n = glm::normalize(x);
        const glm::vec3 g = (hullTris[t] + hullTris[t + 1] + hullTris[t + 2]) / 3.0f;
        const bool out = std::any_of(outside.begin(), outside.end(), [&](const Plane& q) { return glm::dot(q.n, n) > 0.9f && std::fabs(glm::dot(q.n, g) - q.d) < tol; });
        solid.push_back({ { hullTris[t], hullTris[t + 1], hullTris[t + 2] }, out });
    }
    // Voronoi seeds inside it, about one per pieceSize^3 (2 to 24).
    const float hullVolume = solidVolume(solid);
    const int want = std::clamp(int(std::lround(hullVolume / (pieceSize * pieceSize * pieceSize))), 2, 24);
    uint32_t rng = id * 2654435761u + chunk * 40503u + 1u;
    auto next = [&rng]() {
        rng = rng * 1664525u + 1013904223u;
        return float(rng >> 8) / float(1u << 24);
    };
    std::vector<glm::vec3> seeds;
    for (int tries = 0; int(seeds.size()) < want && tries < want * 40; ++tries) {
        const glm::vec3 q = lo + glm::vec3(next(), next(), next()) * ext;
        if (insideSolid(solid, q)) seeds.push_back(q);
    }
    if (seeds.size() < 2) return 0;
    RigidFracture pieces;
    for (size_t k = 0; k < seeds.size(); ++k) {
        CrumbleSolid cellSolid = solid;
        for (size_t j = 0; j < seeds.size() && !cellSolid.empty(); ++j)
            if (j != k) {
                const glm::vec3 n = glm::normalize(seeds[j] - seeds[k]);
                cellSolid = clipCrumble(cellSolid, n, glm::dot(n, (seeds[j] + seeds[k]) * 0.5f));
            }
        const float v = solidVolume(cellSolid);
        if (cellSolid.size() < 4 || v < 1e-9f) continue;
        RigidFracture::Chunk p;
        p.volume = v;
        p.centre = solidCentre(cellSolid);
        for (const CrumbleFace& face : cellSolid) {
            std::vector<glm::vec3>& to = face.outside ? p.outerFaces : p.crackFaces;
            for (size_t i = 1; i + 1 < face.corners.size(); ++i) to.insert(to.end(), { face.corners[0], face.corners[i], face.corners[i + 1] });
            for (const glm::vec3& q : face.corners)
                if (std::none_of(p.hull.begin(), p.hull.end(), [&](const glm::vec3& h) { return glm::length(h - q) < 1e-5f; })) p.hull.push_back(q);
        }
        // Pulled in a little so neighbouring hulls don't start overlapping
        // (as makeRigidFracture does).
        for (glm::vec3& h : p.hull) {
            const glm::vec3 in = p.centre - h;
            const float len = glm::length(in);
            if (len > 0.01f) h += in / len * 0.004f;
        }
        pieces.chunks.push_back(std::move(p));
    }
    if (pieces.chunks.size() < 2) return 0;
    // Every inside face shows (the pieces are loose): "next to" another piece.
    for (uint32_t k = 0; k < pieces.chunks.size(); ++k)
        pieces.chunks[k].crackFaceNeighbour.assign(pieces.chunks[k].crackFaces.size() / 3, (k + 1) % uint32_t(pieces.chunks.size()));
    // Loose from the start: no bonds, each piece its own body.
    pieces.bonds.clear();
    pieces.bondsOfChunk.assign(pieces.chunks.size(), {});
    if (!f->materials.empty()) {
        pieces.materials = { f->materials[std::min<size_t>(c.material, f->materials.size() - 1)] };
        for (RigidFracture::Chunk& p : pieces.chunks) p.material = 0;
    }
    // Where the piece is now and how it moves.
    const glm::mat4 m = m_rigid.chunkTransform(id, chunk);
    const RigidWorld::BodyId body = m_rigid.bodyOf(id, chunk);
    RigidWorld& w = m_rigid.world();
    const glm::vec3 centreWorld = glm::vec3(m * glm::vec4(c.centre, 1.0f));
    const glm::vec3 vel = w.pointVelocity(body, centreWorld);
    const glm::vec3 spin = w.angularVelocity(body);
    glm::vec3 color(0.55f);
    float burnt = 0.0f;
    bool glass = false;
    std::string source = "crumbs";
    std::string material;
    for (const Item& i : m_items)
        if (i.id == id) {
            uint32_t from = chunk;
            while (from >= i.chunkColors.size() && f->chunks[from].parent < from) from = f->chunks[from].parent;
            color = from < i.chunkColors.size() ? i.chunkColors[from] : i.color;
            burnt = charOf(i, *f, chunk);
            glass = i.glass;
            material = i.material;
            source = i.source; // released with what they came from
        }
    std::vector<glm::vec3> centres;
    centres.reserve(pieces.chunks.size());
    for (const RigidFracture::Chunk& p : pieces.chunks) centres.push_back(p.centre);
    const size_t count = pieces.chunks.size();
    RigidBreakables::Options o;
    o.armAfterSeconds = 0.0f;
    o.debris = true; // G450: crumbs of a break count against the live-piece cap
    const uint32_t made = m_rigid.add(std::move(pieces), glm::vec3(m[3]), glm::quat_cast(glm::mat3(m)), o, vel);
    if (!made) return 0;
    m_rigid.passOnBurst(body, id, made);
    m_rigid.takeChunk(id, chunk);
    for (uint32_t k = 0; k < count; ++k) {
        const RigidWorld::BodyId b = m_rigid.bodyOf(made, k);
        if (b == RigidWorld::kNoBody) continue;
        const glm::vec3 out = glm::vec3(m * glm::vec4(centres[k], 1.0f)) - centreWorld;
        const float len = glm::length(out);
        w.setVelocity(b, vel + (len > 1e-4f ? out / len : glm::vec3(0.0f)) * spread + push);
        w.setAngularVelocity(b, spin);
    }
    Item item;
    item.id = made;
    item.source = source;
    item.color = color;
    item.glass = glass;
    item.material = material; // crumbs are what they came off
    item.chunkColors.assign(count, color);
    if (burnt > 0.0f) item.chunkChar.assign(count, burnt); // crumbs of a burnt piece are burnt
    item.crumbs = true;
    item.broken = true;
    m_items.push_back(std::move(item));
    // The oldest crumbs go past the cap.
    size_t crumbs = 0;
    for (const Item& i : m_items) crumbs += i.crumbs;
    while (crumbs > maxCrumbles) {
        auto oldest = std::find_if(m_items.begin(), m_items.end(), [](const Item& i) { return i.crumbs; });
        if (onRemoved) onRemoved(oldest->id);
        m_rigid.remove(oldest->id);
        m_items.erase(oldest);
        --crumbs;
    }
    return made;
}

namespace {
// G610 r4: splits ScriptBreakables::update into rolling module timings (profile.modules, the PERF line), one name a
// part, each lap the time since the last. Main thread only, like Profiler::addModuleTime.
struct BreakUpdateLaps {
    Profiler& p = Profiler::get();
    double at = p.nowUs();
    void lap(uint32_t zone) {
        const double now = p.nowUs();
        p.addModuleTime(zone, (now - at) / 1000.0);
        at = now;
    }
};
} // namespace

std::vector<uint32_t> ScriptBreakables::update(float dt, const std::vector<RigidWorld::Contact>& contacts) {
    m_rigid.step(dt, contacts); // its own parts: Scripts.breakables.hits/landing/settle/rest/rubble/fallen/stress/debris
    static const uint32_t zFasteners = Profiler::get().intern("Scripts.breakables.fasteners");
    static const uint32_t zDents = Profiler::get().intern("Scripts.breakables.dents");
    static const uint32_t zCrumble = Profiler::get().intern("Scripts.breakables.crumble");
    static const uint32_t zSweep = Profiler::get().intern("Scripts.breakables.sweep");
    BreakUpdateLaps laps;
    {
        KHY_PROFILE_SCOPE("Fasteners.update"); // G467: nails/plaster joints, named in a capture
        m_fasteners->update(dt);
    }
    laps.lap(zFasteners);
    m_time += dt;
    if (!m_plates.empty()) platesFromContacts(contacts);
    // Whole creasing models (cardboard) dent and fold where something lands on them or they land.
    // G610 r4: only the items that dent are asked, once each, not every item for every contact (8 bases: ~2x the
    // contacts times ~2x the items).
    std::vector<Item*> denting;
    for (Item& item : m_items)
        if (item.dents && m_rigid.bodyCount(item.id) <= 1) denting.push_back(&item);
    for (const RigidWorld::Contact& c : contacts) {
        if (denting.empty()) break;
        if (c.speed < plateSpeed) continue;
        for (Item* dentable : denting) {
            Item& item = *dentable;
            const RigidWorld::BodyId mine = m_rigid.bodyOf(item.id, 0);
            if (mine == RigidWorld::kNoBody || (c.a != mine && c.b != mine)) continue;
            const RigidWorld::BodyId other = c.a == mine ? c.b : c.a;
            float& last = item.lastBlow[other];
            if (last > 0.0f && m_time - last < plateHitEvery) continue;
            last = m_time;
            // Into it: the normal points from a to b. What hits it: the other (or, landing on the fixed world, itself).
            const glm::vec3 into = c.a == mine ? -c.normal : c.normal;
            const float otherMass = m_rigid.world().mass(other);
            const float mass = otherMass > 0.0f ? otherMass : m_rigid.world().mass(mine);
            dentItem(item, c.point, into * c.speed, mass, 0.1f);
        }
    }
    laps.lap(zDents);
    // Pieces on their own hitting something hard crumble.
    if (crumbleSpeed > 0.0f) {
        size_t done = 0;
        std::vector<RigidWorld::BodyId> seen;
        for (const RigidWorld::Contact& k : contacts) {
            if (done >= crumblePerUpdate) break;
            if (k.speed < crumbleSpeed) continue;
            for (const RigidWorld::BodyId b : { k.a, k.b }) {
                const uint32_t owner = m_rigid.ownerOf(b);
                if (!owner || std::find(seen.begin(), seen.end(), b) != seen.end()) continue;
                seen.push_back(b);
                const RigidFracture* f = m_rigid.fracture(owner);
                if (!f) continue;
                // The body's piece, if it is one on its own.
                uint32_t only = UINT32_MAX;
                size_t n = 0;
                for (uint32_t c = 0; c < f->chunks.size() && n < 2; ++c)
                    if (m_rigid.bodyOf(owner, c) == b) {
                        only = c;
                        ++n;
                    }
                if (n != 1 || m_rigid.anchored(owner, only)) continue;
                glm::vec3 lo(1e30f), hi(-1e30f);
                for (const glm::vec3& p : f->chunks[only].hull) {
                    lo = glm::min(lo, p);
                    hi = glm::max(hi, p);
                }
                const float size = std::max({ hi.x - lo.x, hi.y - lo.y, hi.z - lo.z });
                if (size < 2.0f * crumbleSmallest) continue;
                if (crumble(owner, only, std::max(crumbleSmallest, size / 3.0f), 0.15f * (k.speed - crumbleSpeed))) ++done;
                break;
            }
        }
    }
    laps.lap(zCrumble);
    // Crumbs whose pieces have all gone (trimmed as debris) go too.
    for (size_t i = 0; i < m_items.size();) {
        if (m_items[i].crumbs && m_rigid.bodyCount(m_items[i].id) == 0) {
            if (onRemoved) onRemoved(m_items[i].id);
            m_rigid.remove(m_items[i].id);
            m_items.erase(m_items.begin() + std::ptrdiff_t(i));
        } else {
            ++i;
        }
    }
    std::vector<uint32_t> broke;
    for (Item& i : m_items)
        if (!i.broken && m_rigid.bodyCount(i.id) > 1) {
            i.broken = true;
            broke.push_back(i.id);
        }
    laps.lap(zSweep);
    return broke;
}

// Each piece's world-space triangles are kept from the last frame and
// only made again when the piece moved (see moved()) or which of its crack
// faces are open changed (the object split next to it). Each piece is in
// one of four lists: held (joined to an anchor: a road, a standing wall;
// it only changes when something breaks off it), loose and moving, loose
// at rest (rubble asleep or still) and see-through (glass). A list is put together again only when
// one of its pieces changed, so a street of 130 000 vertices standing still
// under a few moving lumps sends only the lumps (task 132c).
const TriangleBvh& ScriptBreakables::modelTree(const std::shared_ptr<const BreakableLook>& look, const glm::vec3& fit) const {
    // One tree a model and size, made the first time a piece of it is drawn and kept while a breakable uses it.
    for (ModelTree& known : m_modelTrees)
        if (known.look == look && known.fit == fit) return *known.tree;
    std::erase_if(m_modelTrees, [](const ModelTree& t) { return t.look.use_count() == 1; }); // no breakable left with it
    std::vector<glm::vec3> corners;
    corners.reserve(look->corners.size());
    for (const Vertex& v : look->corners) corners.push_back(v.position * fit);
    auto tree = std::make_unique<TriangleBvh>();
    tree->build(std::move(corners));
    m_modelTrees.push_back({ look, fit, std::move(tree) });
    return *m_modelTrees.back().tree;
}

uint8_t ScriptBreakables::partKindOf(const Item& item, const RigidFracture& f, uint32_t c) {
    if (item.partModelled.empty()) return 0;
    uint32_t orig = c;
    while (orig >= f.partOfChunk.size() && f.chunks[orig].parent < orig) orig = f.chunks[orig].parent;
    return orig < f.partOfChunk.size() && f.partOfChunk[orig] < item.partModelled.size() ? item.partModelled[f.partOfChunk[orig]] : uint8_t(0);
}

bool ScriptBreakables::pieceTreesFromEnvironment() {
    const char* v = std::getenv("KHY_PIECE_TREE");
    return !(v && std::string(v) == "0");
}

float outlinedShare(const glm::vec3& a, const glm::vec3& b, const glm::vec3& c, const std::vector<BreakableOwnTriangle>& own) {
    constexpr float kNear = 0.02f;
    const glm::vec3 n0 = glm::cross(b - a, c - a);
    const float area2 = glm::length(n0);
    const float perimeter = glm::distance(a, b) + glm::distance(b, c) + glm::distance(c, a);
    if (area2 < 1e-10f || perimeter < 1e-6f) return 0.0f;
    const glm::vec3 n = n0 / area2;
    // within the face triangle, grown by kNear (an edge along the face's own edge counts)
    const auto inside = [&](const glm::vec3& p) { return glm::distance(p, closestPointOnTriangle(p, a, b, c)) <= kNear; };
    float length = 0.0f;
    for (const BreakableOwnTriangle& o : own)
        for (int k = 0; k < 3; ++k) {
            const glm::vec3& p = o.p[k];
            const glm::vec3& q = o.p[(k + 1) % 3];
            if (std::abs(glm::dot(p - a, n)) > kNear || std::abs(glm::dot(q - a, n)) > kNear) continue; // not in the plane
            if (!inside(p) || !inside(q) || !inside(0.5f * (p + q))) continue;
            length += glm::distance(p, q);
        }
    // (an edge two model triangles share is counted twice: a seam's outline is drawn by one side triangle per edge, so
    // the share is capped at 1 rather than halved)
    return std::min(1.0f, length / perimeter);
}

// G678: a piece that is still the whole of its part (the part's only piece as built, not cut by a hit) is no cut through
// its model, so none of its faces are an opening to fill: it shows its model alone. A town tree's crown (chunk 0, its
// box 4-8 m) is leaves on cards that cover almost none of the box, and filling the uncovered faces drew it as a dark
// green box (BUILD 1bad4bd02, G678 top right and bottom left; the G676 "green block" too).
namespace {
bool wholeModelledPart(const RigidFracture& f, uint32_t c) {
    if (c >= f.partOfChunk.size()) return false; // cut off by a hit: its faces may be breaks through the model
    const uint32_t part = f.partOfChunk[c];
    for (uint32_t o = 0; o < f.partOfChunk.size(); ++o)
        if (o != c && f.partOfChunk[o] == part) return false;
    return true;
}
} // namespace

void ScriptBreakables::findPieceLook(const Item& item, const RigidFracture& f, ItemMesh& im, uint32_t c, const TriangleBvh& model, bool trees) {
    const std::vector<glm::vec3>& faces = f.chunks[c].outerFaces;
    // Each outer face wears the picture of the model's surface nearest it.
    std::vector<uint32_t>& source = im.source[c];
    if (source.size() != faces.size() / 3) {
        KHY_PROFILE_SCOPE("Breakables.pieceColours");
        source.clear();
        for (size_t i = 0; i + 2 < faces.size(); i += 3) {
            const glm::vec3 n = glm::cross(faces[i + 1] - faces[i], faces[i + 2] - faces[i]);
            source.push_back(nearestModelTriangle(model, (faces[i] + faces[i + 1] + faces[i + 2]) / 3.0f,
                                                  glm::length(n) > 0.0f ? glm::normalize(n) : glm::vec3(0.0f, 1.0f, 0.0f), trees));
        }
    }
    // The model's own surface inside this piece, drawn over its faces, which go 3 mm in beneath it: a board keeps its
    // carved lines, the door its planks and trim.
    if (!im.ownDone[c]) {
        KHY_PROFILE_SCOPE("Breakables.modelInsidePiece");
        im.ownDone[c] = 1;
        im.own[c] = modelInsidePiece(model, faces, f.chunks[c].crackFaces, trees);
        // (A whole part's piece still caps the faces its model is cut through or open at: a wall cut out of a Synty shed at
        // its part's box (part.cut), a board whose ends the model leaves out; only faces the model does not outline, such as
        // a crown's box sides between its leaf cards, stay unfilled. Without that the shed's chunk-0 walls and beams showed
        // see-through slits at their cut ends once apart.)
        if (partKindOf(item, f, c) == 1) im.caps[c] = uncoveredFaces(faces, im.own[c], 0.003f, wholeModelledPart(f, c));
    }
}

void ScriptBreakables::prepareLooks(const Item& item, const RigidFracture& f, ItemMesh& im) const {
    if (!textured || !item.model || item.glass || !item.model->pictured()) return;
    std::vector<uint32_t> todo;
    for (uint32_t c = 0; c < f.chunks.size(); ++c)
        if (partKindOf(item, f, c) != 2 && (!im.ownDone[c] || im.source[c].size() != f.chunks[c].outerFaces.size() / 3)) todo.push_back(c);
    if (todo.size() < kLookWorkerMin) return; // a few cut pieces: found as they are drawn
    KHY_PROFILE_SCOPE("Breakables.prepareLooks");
    const TriangleBvh& model = modelTree(item.model, item.modelScale); // built here, read by every worker
    const size_t hw = std::max(1u, std::thread::hardware_concurrency());
    const size_t threads = std::clamp<size_t>(todo.size() / kLookWorkerMin, 1, std::max<size_t>(1, hw - 1));
    std::atomic<size_t> next{ 0 };
    const bool trees = pieceTrees;
    // Each piece's own entries only: no two workers touch the same one.
    auto work = [&] {
        for (size_t i = next++; i < todo.size(); i = next++) findPieceLook(item, f, im, todo[i], model, trees);
    };
    std::vector<std::thread> pool;
    for (size_t t = 1; t < threads; ++t) pool.emplace_back(work);
    work();
    for (std::thread& t : pool) t.join();
}

void ScriptBreakables::prepareMeshes() const {
    if (!textured) return;
    KHY_PROFILE_SCOPE("Breakables.prepareMeshes");
    for (const Item& item : m_items) {
        const RigidFracture* f = m_rigid.fracture(item.id);
        if (!f || !item.model) continue;
        ItemMesh& im = m_meshes[item.id];
        if (im.source.size() > f->chunks.size()) continue; // fewer pieces than drawn: refreshMeshes starts it again
        im.source.resize(f->chunks.size());
        im.own.resize(f->chunks.size());
        im.ownDone.resize(f->chunks.size(), 0);
        im.caps.resize(f->chunks.size());
        prepareLooks(item, *f, im);
    }
}

std::vector<std::string> ScriptBreakables::pictures(size_t firstItem) const {
    std::vector<std::string> out;
    if (!textured) return out;
    const MaterialLibrary& library = MaterialLibrary::shared();
    std::unordered_set<std::string> asked;
    auto ask = [&](const std::string& path) {
        if (!path.empty() && asked.insert(path).second) out.push_back(path);
    };
    for (size_t i = firstItem; i < m_items.size(); ++i) {
        const Item& item = m_items[i];
        const RigidFracture* f = m_rigid.fracture(item.id);
        if (!f) continue;
        const bool pictured = item.model && !item.glass && item.model->pictured();
        if (pictured) { // the model's pictures its triangles use (refreshMeshes' modelSlot)
            std::vector<uint8_t> used(item.model->textures.size(), 0);
            for (uint16_t t : item.model->triangleTexture)
                if (t && size_t(t) <= used.size()) used[size_t(t) - 1] = 1;
            for (size_t t = 0; t < used.size(); ++t)
                if (used[t]) ask(item.model->textures[t]);
        }
        if (item.glass) continue;
        // A material's picture: a piece without a look wears it outside, a modelled piece on its broken faces.
        for (uint32_t c = 0; c < f->chunks.size(); ++c)
            if (const MaterialInfo* info = library.find(materialOfPiece(item, *f, c)); info && !info->texture.empty()) ask(info->texture);
    }
    return out;
}

unsigned ScriptBreakables::refreshMeshes() const {
    KHY_PROFILE_SCOPE("Breakables.refreshMeshes");
    std::vector<uint32_t> scratch;
    // meshBuckets: a piece's bucket changed (it moved, opened, or went to another list).
    const bool buckets = m_bucketsUsed;
    auto mark = [&](uint32_t id, uint8_t list, uint32_t piece, const std::vector<std::pair<uint8_t, std::vector<Vertex>>>& pictured) {
        if (!buckets || list == kNoList) return;
        m_bucketDirty.insert(bucketKey(id, list, piece));
        for (const auto& [slot, verts] : pictured) m_bucketDirty.insert(bucketKey(id, list, piece, slot));
    };
    auto markAll = [&](uint32_t id, size_t pieces) { // every bucket the breakable may have had
        if (!buckets) return;
        for (uint8_t l = 0; l < kLists; ++l)
            for (size_t c = 0; c < pieces; c += kBucketPieces)
                for (size_t t = 0; t <= m_textures.size(); ++t) m_bucketDirty.insert(bucketKey(id, l, uint32_t(c), uint8_t(t)));
    };
    // A material changed (a picture put on it, from a script or the editor): every piece made again.
    const MaterialLibrary& library = MaterialLibrary::shared();
    const bool materialsChanged = textured && m_materialsSeen != library.revision();
    if (materialsChanged) m_materialsSeen = library.revision();
    unsigned dirty = m_drawn.fresh || m_drawn.items.size() != m_items.size() ? kAllLists : 0u;
    m_drawn.fresh = false;
    m_drawn.items.resize(m_items.size());
    for (size_t n = 0; n < m_items.size(); ++n) {
        const Item& item = m_items[n];
        const RigidFracture* f = m_rigid.fracture(item.id);
        const uint64_t version = f ? m_rigid.version(item.id) : 0;
        if (m_drawn.items[n] != std::make_pair(item.id, version)) {
            if (m_drawn.items[n].first != item.id) dirty = kAllLists; // a new or another item at this place
            m_drawn.items[n] = { item.id, version };
        }
        if (!f) continue;
        if (item.takenOut) { // deleted in the editor: its pictures go; put back, they are made again from nothing
            if (const auto it = m_meshes.find(item.id); it != m_meshes.end()) {
                markAll(item.id, it->second.at.size());
                m_meshes.erase(it);
                dirty = kAllLists;
            }
            continue;
        }
        ItemMesh& im = m_meshes[item.id];
        if (im.at.size() != f->chunks.size()) {
            // Pieces are only ever added (real fracture cuts new ones): keep what was drawn.
            if (im.at.size() > f->chunks.size()) {
                markAll(item.id, im.at.size());
                im.at.clear();
                im.verts.clear();
                im.open.clear();
                im.local.clear();
                im.list.clear();
                im.tex.clear();
                im.source.clear();
                im.own.clear();
                im.ownDone.clear();
                im.caps.clear();
            }
            im.at.resize(f->chunks.size(), glm::mat4(0.0f));
            im.verts.resize(f->chunks.size());
            im.open.resize(f->chunks.size(), 0);
            im.local.resize(f->chunks.size(), 0);
            im.list.resize(f->chunks.size(), kNoList);
            im.tex.resize(f->chunks.size());
            im.source.resize(f->chunks.size());
            im.own.resize(f->chunks.size());
            im.ownDone.resize(f->chunks.size(), 0);
            im.caps.resize(f->chunks.size());
            prepareLooks(item, *f, im); // new pieces: what each wears, found now on workers, not on the frame it breaks
        }
        if (materialsChanged) {
            std::fill(im.at.begin(), im.at.end(), glm::mat4(0.0f));
            im.version = ~uint64_t(0);
            im.awake = true;
        }
        // Nothing of it awake now or last time, and the same version: none of its pieces can have moved, opened or
        // changed list, so they aren't looked at one by one (CB soak 2026-11-26: 3 700 pieces a frame, 1.5-2 ms in
        // the cloud, for a few loose stones elsewhere). A body woken by a script's push is awake.
        const bool awakeNow = m_rigid.anyAwake(item.id);
        if (!awakeNow && !im.awake && im.version == version && im.dentStamp == item.dentStamp && im.charStamp == item.charStamp) continue;
        im.awake = awakeNow;
        // A split changes which crack faces are open, but only on the
        // pieces along it: the rest of a house keeps what it had.
        const bool split = im.version != version;
        im.version = version;
        // A box with a model is its model while it is whole (one body), its pieces once it breaks.
        // (Part models: each piece is always its own share of its part's model, so whole and broken look the same.)
        const bool asModel = item.model && item.partModelled.empty() && m_rigid.bodyCount(item.id) <= 1 && item.chunkHidden.empty(); // (a hidden piece: its pieces)
        const bool charredNow = im.charStamp != item.charStamp; // breakable.char since: every piece drawn again
        if (asModel != im.wasModel || charredNow) {
            im.wasModel = asModel;
            im.charStamp = item.charStamp;
            std::fill(im.at.begin(), im.at.end(), glm::mat4(0.0f)); // everything drawn again
            markAll(item.id, im.at.size());
            dirty = kAllLists;
        }
        std::vector<uint8_t> openNow;
        // The slot of each of the model's pictures, asked once for the item rather than for every triangle of every
        // piece (a quarter of a dense model's first frame went on asking).
        std::vector<int16_t> modelSlots(item.model ? item.model->textures.size() : 0, int16_t(-1));
        const auto modelSlot = [&](uint16_t texture) -> uint8_t { // texture: the look's triangleTexture (index + 1, 0 none)
            if (!texture) return 0;
            int16_t& known = modelSlots[size_t(texture) - 1];
            if (known < 0) known = textureSlot(item.model->textures[size_t(texture) - 1]);
            return uint8_t(known);
        };
        for (uint32_t c = 0; c < f->chunks.size(); ++c) {
            // Held (on a fixed body) or gone, and the object no different: it is where it was (a fixed body never
            // moves; a crack, a split or a piece going changes the version), so a house's standing pieces aren't
            // looked at again for a few loose stones of it (CB: 3 000 of them every frame).
            if (!split && (im.list[c] == kHeldList || im.list[c] == kNoList) && !(c == 0 && im.dentStamp != item.dentStamp) && !charredNow) continue;
            // Which list it is in now (none once it has gone). A piece riding in a load (G449) is asleep in the
            // physics but moves with its carrier: loose.
            const RigidWorld::BodyId bodyNow = m_rigid.bodyOf(item.id, c);
            // Over the editor's cut-away (setCutAbove): not drawn, as if gone (its body stays).
            const bool overCut = (m_onlyOn && !m_only.count(item.id)) ||                // isolated away (setOnly)
                                 (c < item.chunkHidden.size() && item.chunkHidden[c] != 0) || // a hidden piece (G943)
                                 (m_cutAbove < kNoCut && bodyNow != RigidWorld::kNoBody &&
                                  (m_rigid.chunkTransform(item.id, c) * glm::vec4(f->chunks[c].centre, 1.0f)).y > m_cutAbove);
            const uint8_t list = bodyNow == RigidWorld::kNoBody || (asModel && c != 0) || overCut ? kNoList
                                 : item.glass                  ? kGlassList
                                 : m_rigid.anchored(item.id, c) ? kHeldList
                                 : m_rigid.world().isActive(bodyNow) || m_rigid.world().loadedIn(bodyNow) != RigidWorld::kNoBody ? kLooseList
                                                                     : kRestList;
            if (list != im.list[c]) {
                if (im.list[c] != kNoList) dirty |= 1u << im.list[c];
                if (list != kNoList) dirty |= 1u << list;
                mark(item.id, im.list[c], c, im.tex[c]);
                mark(item.id, list, c, im.tex[c]);
                im.list[c] = list;
            }
            if (list == kNoList) continue;
            const glm::mat4 m = m_rigid.chunkTransform(item.id, c); // its body's, and moved into a crack (crackHit)
            const bool dentedNow = asModel && item.dents && im.dentStamp != item.dentStamp;
            if (dentedNow) im.dentStamp = item.dentStamp;
            const bool movedNow = moved(m, im.at[c]) || dentedNow;
            uint64_t openHash = im.open[c];
            const bool localWanted = buckets && instancedPieces && list == kLooseList && !asModel && !item.glass;
            const bool localKeep = localWanted && im.local[c] && !dentedNow && !charredNow; // made in its own space already
            if (split || (movedNow && !localKeep) || (im.local[c] != 0) != localWanted) { // (a piece made again needs its open faces found)
                // Crack faces only once they're open (between two bodies): inside one body they're hidden anyway.
                const RigidWorld::BodyId body = bodyNow;
                openNow.assign(f->chunks[c].crackFaceNeighbour.size(), 0);
                openHash = 1469598103934665603ull;
                // ... or in a crack (crackHit): the pieces in it are moved, so their broken faces show as splits.
                const bool inCrack = m_rigid.chunkCracked(item.id, c);
                for (size_t t = 0; t < openNow.size(); ++t) {
                    const uint32_t other = f->chunks[c].crackFaceNeighbour[t];
                    openNow[t] = m_rigid.bodyOf(item.id, other) != body || inCrack || m_rigid.chunkCracked(item.id, other);
                    openHash = (openHash ^ openNow[t]) * 1099511628211ull;
                }
            }
            // G472: a loose piece that only moved keeps its vertices (made in its own space): just its matrix changes, drawn with it.
            if (localKeep && openHash == im.open[c]) {
                if (movedNow) {
                    im.at[c] = m;
                    dirty |= 1u << list;
                }
                continue;
            }
            if (!movedNow && openHash == im.open[c] && (im.local[c] != 0) == localWanted) continue;
            im.local[c] = localWanted ? 1 : 0;
            dirty |= 1u << list;
            mark(item.id, list, c, im.tex[c]);
            std::vector<Vertex>& mine = im.verts[c];
            im.at[c] = m;
            im.open[c] = openHash;
            mine.clear();
            im.tex[c].clear();
            scratch.clear();
            KHY_PROFILE_SCOPE("Breakables.pieceMesh"); // G467: one piece's draw mesh made again
            struct SlowPiece { // G467: a piece whose mesh takes over 100 ms is named in the log (the first few)
                const Item& item; uint32_t chunk; const RigidFracture& f; std::chrono::steady_clock::time_point t0 = std::chrono::steady_clock::now(); // determinism: ok (log only)
                ~SlowPiece() {
                    static int told = 0;
                    const double ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count(); // determinism: ok (log only)
                    if (ms < 100.0 || told >= 8) return;
                    ++told;
                    khy::log::get("Breakables")->info("slow piece mesh: {:.0f} ms for piece {} of breakable {} ({} pieces, {} outer and {} crack face corners, model {})",
                                                      ms, chunk, item.id, f.chunks.size(), f.chunks[chunk].outerFaces.size(), f.chunks[chunk].crackFaces.size(), item.model ? "yes" : "no");
                }
            } slowPiece{ item, c, *f };
            // Made in the piece's own space when it is drawn with its matrix (instancedPieces), else already in place.
            const glm::mat4 mg = im.local[c] ? glm::mat4(1.0f) : m;
            // A piece cut by a hit has the colour of the piece it was cut from.
            uint32_t from = c;
            while (from >= item.chunkColors.size() && f->chunks[from].parent < from) from = f->chunks[from].parent;
            const glm::vec3 color = from < item.chunkColors.size() ? item.chunkColors[from] : item.color;
            // A structure with part models (part.model): a piece of a modelled part shows only that model's triangles inside
            // it (and its broken faces), never its box; a piece of a part without one is plain, as with no model at all.
            const uint8_t partKind = partKindOf(item, *f, c);
            const bool ownModelOnly = partKind == 1;
            const BreakableLook* look = textured && item.model && !item.glass && item.model->pictured() && partKind != 2 ? item.model.get() : nullptr;
            // Insides a little deeper than the outside, like a broken stone or plank. A pictured model's cut faces take
            // what it is made of: its nearest surface may be a pipe's black-painted bore, and concrete breaks grey.
            const MaterialInfo* madeOf = look ? library.find(materialOfPiece(item, *f, c)) : nullptr;
            const glm::vec3 inside = madeOf ? madeOf->color * 0.9f : color * 0.78f;
            if (asModel) {
                KHY_PROFILE_SCOPE("Breakables.wholeModel");
                const glm::mat3 r(m);
                for (size_t k = 0; k < item.model->corners.size(); ++k) {
                    const uint8_t slot = look && k / 3 < look->triangleTexture.size() ? modelSlot(look->triangleTexture[k / 3]) : uint8_t(0);
                    Vertex x = item.model->corners[k];
                    if (item.dents) { // dented and folded where it was hit
                        x.position = glm::vec3(m * glm::vec4(item.dents->positions()[k], 1.0f));
                        x.normal = glm::normalize(r * item.dents->normals()[k]);
                    } else {
                        x.position = glm::vec3(m * glm::vec4(x.position * item.modelScale, 1.0f));
                        x.normal = glm::normalize(r * x.normal);
                    }
                    if (slot) {
                        x.color = look->triangleTint[k / 3];
                        x.uv = look->uv[k];
                        picturedList(im.tex[c], slot).push_back(x);
                    } else {
                        mine.push_back(x);
                    }
                }
                burnPiece(charOf(item, *f, c), mine, im.tex[c]);
                mark(item.id, list, c, im.tex[c]);
                continue;
            }
            if (look) { // a model's piece: each outer face wears the picture of the model's surface nearest it
                const std::vector<glm::vec3>& faces = f->chunks[c].outerFaces;
                const std::vector<uint32_t>& source = im.source[c];
                // Found once (a piece's shape never changes), mostly on workers when the pieces were first seen.
                if (source.size() != faces.size() / 3 || !im.ownDone[c]) findPieceLook(item, *f, im, c, modelTree(item.model, item.modelScale), pieceTrees);
                const bool ownLook = !im.own[c].empty();
                std::vector<glm::vec3> plain;
                const glm::mat3 r(mg);
                for (const BreakableOwnTriangle& o : im.own[c]) {
                    const uint32_t t = o.from;
                    const uint8_t slot = modelSlot(look->triangleTexture[t]);
                    glm::vec3 n0 = glm::cross(o.p[1] - o.p[0], o.p[2] - o.p[0]);
                    if (glm::dot(n0, n0) < 1e-14f) continue;
                    // (G677, BUILD a00c71acb: a woken town tree's crown drew almost black, one face lit: the model's
                    // triangles wound the other way round, so the face's own normal pointed into the crown.) It faces the
                    // way the model's own normals at its corners do.
                    if (const size_t c0 = size_t(t) * 3; c0 + 2 < look->corners.size()) {
                        const glm::vec3 own = look->corners[c0].normal + look->corners[c0 + 1].normal + look->corners[c0 + 2].normal;
                        if (glm::dot(n0, own) < 0.0f) n0 = -n0;
                    }
                    const glm::vec3 nHere = glm::normalize(r * n0);
                    for (int k = 0; k < 3; ++k) {
                        Vertex x{};
                        x.position = glm::vec3(mg * glm::vec4(o.p[k], 1.0f));
                        x.normal = nHere;
                        x.color = look->triangleTint[t];
                        x.uv = modelUv(*look, item.modelScale, t, o.p[k]);
                        if (slot) picturedList(im.tex[c], slot).push_back(x);
                        else {
                            x.uv = glm::vec2(0.0f);
                            mine.push_back(x);
                        }
                    }
                }
                for (size_t i = 0; !ownModelOnly && i + 2 < faces.size(); i += 3) {
                    const uint32_t t = source[i / 3];
                    const uint8_t slot = modelSlot(look->triangleTexture[t]);
                    if (!slot) {
                        plain.insert(plain.end(), faces.begin() + std::ptrdiff_t(i), faces.begin() + std::ptrdiff_t(i + 3));
                        continue;
                    }
                    std::vector<Vertex>& to = picturedList(im.tex[c], slot);
                    const glm::vec3 nLocal = glm::normalize(glm::cross(faces[i + 1] - faces[i], faces[i + 2] - faces[i]));
                    const glm::vec3 nHere = glm::normalize(r * nLocal);
                    const glm::vec3 in = ownLook ? -nLocal * 0.003f : glm::vec3(0.0f);
                    for (size_t k = i; k < i + 3; ++k) {
                        Vertex x{};
                        x.position = glm::vec3(mg * glm::vec4(faces[k] + in, 1.0f));
                        x.color = look->triangleTint[t];
                        x.normal = nHere;
                        x.uv = modelUv(*look, item.modelScale, t, faces[k]);
                        to.push_back(x);
                    }
                }
                appendFaces(plain, mg, color, mine, scratch);
            }
            const MaterialInfo* painted = nullptr;
            uint8_t paintedSlot = 0;
            if (!look && textured && !item.glass) {
                if (const MaterialInfo* info = library.find(materialOfPiece(item, *f, c)); info && !info->texture.empty()) {
                    paintedSlot = textureSlot(info->texture);
                    if (paintedSlot) painted = info;
                }
            }
            if (painted) appendTextured(f->chunks[c].outerFaces, mg, painted->textureTint, painted->textureSize, picturedList(im.tex[c], paintedSlot));
            else if (!look) appendFaces(f->chunks[c].outerFaces, mg, color, mine, scratch);
            mark(item.id, list, c, im.tex[c]);
            const std::vector<glm::vec3>& cf = f->chunks[c].crackFaces;
            // A part-model piece's sides its model leaves open are wood like its broken faces (ItemMesh::caps).
            std::vector<glm::vec3> open;
            if (look && ownModelOnly && c < im.caps.size()) open = im.caps[c];
            for (size_t t = 0; t < openNow.size(); ++t)
                if (openNow[t]) open.insert(open.end(), cf.begin() + std::ptrdiff_t(t * 3), cf.begin() + std::ptrdiff_t(t * 3 + 3));
            // A painted material's broken faces wear its picture too, a little darker (a fresh break in a brick or
            // block wall shows brick, not a flat colour; CB/KD walls, 2026-11-30).
            // A model's piece (the Synty shed's boards) keeps the model outside, but its broken faces wear what it is made
            // of when that material has a picture: fresh wood, not a flat colour (KD, user 2026-12-04: "wood pieces do
            // not have texture all around").
            const MaterialInfo* inner = painted;
            uint8_t innerSlot = paintedSlot;
            if (!inner && look && madeOf && !madeOf->texture.empty()) {
                innerSlot = textureSlot(madeOf->texture);
                if (innerSlot) inner = madeOf;
            }
            if (inner) appendTextured(open, mg, inner->textureTint * kBrokenFaceShade, inner->textureSize, picturedList(im.tex[c], innerSlot));
            else appendFaces(open, mg, inside, mine, scratch);
            if (inner != painted) mark(item.id, list, c, im.tex[c]); // its picture's bucket is new to this piece
            // drawTranslucent: uv.x = how strongly the colour filters, uv.y = milkiness.
            if (item.glass)
                for (Vertex& x : mine) x.uv = glm::vec2(0.4f, 0.05f);
            else
                burnPiece(charOf(item, *f, c), mine, im.tex[c]);
        }
    }
    // Put together again only the lists that changed (and only when someone draws the whole lists).
    for (unsigned l = 0; l < kLists && m_listsUsed; ++l) {
        if (!(dirty & (1u << l))) continue;
        std::vector<Vertex>& to = m_drawn.lists[l];
        to.clear();
        for (const Item& item : m_items) {
            const auto it = m_meshes.find(item.id);
            if (it == m_meshes.end()) continue;
            const ItemMesh& im = it->second;
            for (size_t c = 0; c < im.verts.size(); ++c)
                if (im.list[c] == l) to.insert(to.end(), im.verts[c].begin(), im.verts[c].end());
        }
    }
    if (m_meshes.size() > m_items.size()) {
        // Forget what's gone (and its buckets).
        for (auto it = m_meshes.begin(); it != m_meshes.end();) {
            if (std::none_of(m_items.begin(), m_items.end(), [&](const Item& i) { return i.id == it->first; })) {
                markAll(it->first, it->second.at.size());
                it = m_meshes.erase(it);
            } else {
                ++it;
            }
        }
    }
    return dirty;
}

namespace {
// Triangle soup: the indices just count up.
void appendSoup(const std::vector<Vertex>& from, std::vector<Vertex>& vs, std::vector<uint32_t>& is) {
    const size_t first = vs.size(), at = is.size();
    vs.insert(vs.end(), from.begin(), from.end());
    is.resize(at + from.size());
    std::iota(is.begin() + std::ptrdiff_t(at), is.end(), uint32_t(first));
}
} // namespace

// When nothing at all changed, last frame's lists are handed out whole and
// false is returned: the caller needn't send them to the GPU again.
bool ScriptBreakables::appendMeshes(std::vector<Vertex>& v, std::vector<uint32_t>& idx, std::vector<Vertex>& gv, std::vector<uint32_t>& gidx) const {
    if (!m_listsUsed) m_drawn.fresh = true; // the first ask: every list put together
    m_listsUsed = true;
    const unsigned dirty = refreshMeshes();
    appendSoup(m_drawn.lists[kHeldList], v, idx);
    appendSoup(m_drawn.lists[kRestList], v, idx);
    appendSoup(m_drawn.lists[kLooseList], v, idx);
    appendSoup(m_drawn.lists[kGlassList], gv, gidx);
    return dirty != 0;
}

unsigned ScriptBreakables::meshLists(const std::vector<Vertex>*& held, const std::vector<Vertex>*& loose, const std::vector<Vertex>*& resting,
                                     const std::vector<Vertex>*& glass) const {
    if (!m_listsUsed) m_drawn.fresh = true; // the first ask: every list put together
    m_listsUsed = true;
    const unsigned dirty = refreshMeshes();
    held = &m_drawn.lists[kHeldList];
    loose = &m_drawn.lists[kLooseList];
    resting = &m_drawn.lists[kRestList];
    glass = &m_drawn.lists[kGlassList];
    return dirty;
}

// Each changed bucket made again from its pieces' kept triangles (see meshBuckets in the header).
bool ScriptBreakables::meshBuckets(std::vector<BucketChange>& changed) const {
    KHY_PROFILE_SCOPE("Breakables.meshBuckets");
    changed.clear();
    if (!m_bucketsUsed) { // the first ask: every piece drawn again, so every bucket is made
        m_bucketsUsed = true;
        for (auto& [id, im] : m_meshes) std::fill(im.at.begin(), im.at.end(), glm::mat4(0.0f));
        for (auto& [id, im] : m_meshes) std::fill(im.open.begin(), im.open.end(), 0);
        for (auto& [id, im] : m_meshes) std::fill(im.local.begin(), im.local.end(), 0);
    }
    const bool reset = m_bucketsReset;
    m_bucketsReset = false;
    if (reset) {
        m_buckets.clear();
        m_bucketDirty.clear();
        m_bucketPieces.clear();
        for (auto& [id, im] : m_meshes) std::fill(im.at.begin(), im.at.end(), glm::mat4(0.0f));
        for (auto& [id, im] : m_meshes) std::fill(im.local.begin(), im.local.end(), 0);
    }
    refreshMeshes();
    for (const uint64_t key : m_bucketDirty) {
        const uint32_t id = uint32_t(key >> 32);
        const uint8_t list = uint8_t((key >> 24) & 0xffu);
        const uint8_t texture = uint8_t((key >> 16) & 0xffu);
        const uint32_t first = uint32_t(key & 0xffffu) * kBucketPieces;
        std::vector<Vertex>& to = m_buckets[key];
        to.clear();
        // G472: a loose bucket of pieces in their own spaces keeps each piece's run (matrix at draw time, see PieceRange).
        const bool pieceRuns = instancedPieces && list == kLooseList;
        std::vector<PieceRange>* runs = pieceRuns ? &m_bucketPieces[key] : nullptr;
        if (runs) runs->clear();
        if (const auto it = m_meshes.find(id); it != m_meshes.end()) {
            const ItemMesh& im = it->second;
            const size_t end = std::min(im.verts.size(), size_t(first) + kBucketPieces);
            for (size_t c = first; c < end; ++c) {
                if (im.list[c] != list) continue;
                const size_t before = to.size();
                if (!texture) {
                    to.insert(to.end(), im.verts[c].begin(), im.verts[c].end());
                } else {
                    for (const auto& [slot, verts] : im.tex[c])
                        if (slot == texture) to.insert(to.end(), verts.begin(), verts.end());
                }
                if (runs && to.size() > before) {
                    PieceRange r;
                    r.item = id;
                    r.chunk = im.local[c] ? uint32_t(c) : kWorldPiece;
                    r.first = uint32_t(before);
                    r.count = uint32_t(to.size() - before);
                    glm::vec3 lo(1e30f), hi(-1e30f);
                    for (size_t k = before; k < to.size(); ++k) {
                        lo = glm::min(lo, to[k].position);
                        hi = glm::max(hi, to[k].position);
                    }
                    r.centre = (lo + hi) * 0.5f;
                    r.radius = glm::length(hi - lo) * 0.5f;
                    runs->push_back(r);
                }
            }
        }
        if (runs && to.empty()) m_bucketPieces.erase(key);
        BucketChange change{ pieceRuns && runs && !to.empty() ? &m_bucketPieces[key] : nullptr, key, list, &to, texture };
        changed.push_back(change);
    }
    m_bucketDirty.clear();
    // Plates (breakable.plate): one bucket each, made again when it was dented.
    for (size_t i = 0; i < m_plates.size(); ++i) {
        const Plate& p = m_plates[i];
        if (!p.dirty && !reset) continue;
        p.dirty = false;
        const uint64_t key = bucketKey(kPlateIds + uint32_t(i), kHeldList, 0);
        std::vector<Vertex>& to = m_buckets[key];
        to.clear();
        if (!p.gone) {
            const std::vector<glm::vec3>& pos = p.dents.positions();
            const std::vector<glm::vec3>& nrm = p.dents.normals();
            const glm::mat3 turn(p.transform);
            to.reserve(p.dents.indices().size());
            for (const uint32_t k : p.dents.indices()) {
                Vertex v{};
                v.position = glm::vec3(p.transform * glm::vec4(pos[k], 1.0f));
                v.normal = glm::normalize(turn * nrm[k]);
                v.color = p.color;
                to.push_back(v);
            }
        }
        changed.push_back({ nullptr, key, kHeldList, &to, 0 });
    }
    // Gone buckets: handed out empty this once, then forgotten after the caller has seen them (next call).
    for (auto it = m_buckets.begin(); it != m_buckets.end();) {
        if (it->second.empty() && std::none_of(changed.begin(), changed.end(), [&](const BucketChange& b) { return b.key == it->first; }))
            it = m_buckets.erase(it);
        else
            ++it;
    }
    return reset;
}

glm::mat4 ScriptBreakables::pieceTransform(uint32_t item, uint32_t chunk) const {
    if (chunk == kWorldPiece) return glm::mat4(1.0f);
    const auto it = m_meshes.find(item);
    return it != m_meshes.end() && chunk < it->second.at.size() ? it->second.at[chunk] : glm::mat4(1.0f);
}

size_t ScriptBreakables::worldTriangles(const std::vector<uint32_t>& ids, std::vector<Vertex>& out, std::vector<std::string>* pictures) const {
    size_t pieces = 0;
    // G430a: a textured piece keeps its pictured triangles apart from its plain ones (ItemMesh::tex): a house of bricks and
    // roof tiles baked from the plain ones alone was its window panes (144 triangles a row house, BUILD phone 355c830fe).
    const auto add = [&](const std::vector<Vertex>& verts, const glm::mat4& m, bool moved, const std::string& picture) {
        const glm::mat3 n(m);
        for (const Vertex& v : verts) {
            Vertex w = v;
            if (moved) {
                w.position = glm::vec3(m * glm::vec4(v.position, 1.0f));
                w.normal = glm::normalize(n * v.normal);
            }
            out.push_back(w);
        }
        if (pictures) pictures->insert(pictures->end(), verts.size() / 3, picture);
    };
    const auto take = [&](const ItemMesh& im) {
        for (size_t c = 0; c < im.verts.size() && c < im.list.size(); ++c) {
            if (im.list[c] == kNoList) continue;
            const bool pictured = c < im.tex.size() && std::any_of(im.tex[c].begin(), im.tex[c].end(), [](const auto& t) { return !t.second.empty(); });
            if (im.verts[c].empty() && !pictured) continue;
            const bool moved = c < im.local.size() && im.local[c] && c < im.at.size();
            const glm::mat4 m = moved ? im.at[c] : glm::mat4(1.0f);
            add(im.verts[c], m, moved, std::string());
            if (pictured)
                for (const auto& [slot, verts] : im.tex[c]) add(verts, m, moved, texturePath(slot));
            ++pieces;
        }
    };
    if (ids.empty()) {
        for (const auto& [id, im] : m_meshes) take(im);
    } else {
        for (const uint32_t id : ids)
            if (const auto it = m_meshes.find(id); it != m_meshes.end()) take(it->second);
    }
    return pieces;
}

uint8_t ScriptBreakables::textureSlot(const std::string& path) const {
    if (path.empty() || (textureFound && !textureFound(path))) return 0;
    size_t t = 0;
    while (t < m_textures.size() && m_textures[t] != path) ++t;
    if (t == m_textures.size()) {
        if (t >= 255) return 0;
        m_textures.push_back(path);
    }
    return uint8_t(t + 1);
}

const std::string& ScriptBreakables::texturePath(uint8_t texture) const {
    static const std::string none;
    return texture && size_t(texture) <= m_textures.size() ? m_textures[size_t(texture) - 1] : none;
}

std::string ScriptBreakables::materialOfPiece(const Item& item, const RigidFracture& f, uint32_t c) const {
    if (!item.material.empty()) return item.material; // a box and its crumbs: its own
    return c < f.chunks.size() && f.chunks[c].material < f.materials.size() ? f.materials[f.chunks[c].material].name : std::string();
}

std::vector<std::string> ScriptBreakables::materialsOfBody(RigidWorld::BodyId body) const {
    // The editor asks for every body of its list each frame: the answers are kept until something splits, comes or goes.
    uint64_t stamp = 1469598103934665603ull;
    for (const Item& item : m_items) stamp = ((stamp ^ item.id) * 1099511628211ull ^ m_rigid.version(item.id)) * 1099511628211ull;
    if (stamp != m_madeStamp) {
        m_madeStamp = stamp;
        std::unordered_map<RigidWorld::BodyId, std::vector<std::pair<std::string, size_t>>> found;
        for (const Item& item : m_items) {
            const RigidFracture* f = m_rigid.fracture(item.id);
            if (!f) continue;
            for (uint32_t c = 0; c < f->chunks.size(); ++c) {
                const RigidWorld::BodyId b = m_rigid.bodyOf(item.id, c);
                const std::string name = materialOfPiece(item, *f, c);
                if (b == RigidWorld::kNoBody || name.empty()) continue;
                auto& list = found[b];
                auto it = std::find_if(list.begin(), list.end(), [&](const auto& p) { return p.first == name; });
                if (it == list.end()) list.emplace_back(name, 1);
                else ++it->second;
            }
        }
        m_made.clear();
        for (auto& [b, list] : found) {
            std::stable_sort(list.begin(), list.end(), [](const auto& x, const auto& y) { return x.second > y.second; });
            for (auto& [name, n] : list) m_made[b].push_back(std::move(name));
        }
    }
    const auto it = m_made.find(body);
    return it == m_made.end() ? std::vector<std::string>() : it->second;
}

std::string ScriptBreakables::homeKey(const std::string& source, const glm::vec3& at, const RigidFracture* f) {
    const auto cm = [](float v) { return std::to_string(std::lround(v * 100.0f)); };
    return "break:" + source.substr(source.find_last_of("/\\") + 1) + "@" + cm(at.x) + "," + cm(at.y) + "," + cm(at.z) + ":" +
           std::to_string(f ? f->chunks.size() : 0);
}

std::string ScriptBreakables::keyOf(uint32_t id) const {
    for (const Item& i : m_items)
        if (i.id == id) return i.home;
    return {};
}

uint32_t ScriptBreakables::idOfKey(const std::string& key) const {
    for (const Item& i : m_items)
        if (!key.empty() && i.home == key) return i.id;
    return 0;
}

void ScriptBreakables::setRemoved(const std::set<std::string>& keys) { setEdits(keys, {}, {}); }

void ScriptBreakables::setEdits(const std::set<std::string>& removed, const std::set<std::string>& hidden,
                                const std::map<std::string, std::array<float, 7>>& moved) {
    RigidWorld& world = m_rigid.world();
    // Putting one back in the physics (the undo of a delete or of Move into Scene) wakes it and what rests round it
    // (setInWorld). Back where it was, it was at rest there: what slept before sleeps again below, or the overlap finder
    // and the Watch panel saw it "awake" next to the hut it stood in (G906 on dbd4c24c8).
    std::set<uint32_t> sleptBefore;
    const bool anyBack = std::any_of(m_items.begin(), m_items.end(), [&](const Item& i) { return !i.home.empty() && i.physicsOut && !removed.count(i.home); });
    if (anyBack)
        for (const Item& i : m_items)
            if (i.physicsOut ? i.sleptOut : m_rigid.asleep(i.id)) sleptBefore.insert(i.id);
    for (Item& i : m_items) {
        if (i.home.empty()) continue;
        // Hidden is only not drawn: its bodies stay in the physics, so nothing wakes and nothing standing on it falls
        // (setInWorld wakes what is round a body it takes out or puts back). Deleted takes them out.
        const bool gone = removed.count(i.home) > 0, out = gone || hidden.count(i.home) > 0;
        const auto to = moved.find(i.home);
        const glm::vec3 shift = to == moved.end() ? glm::vec3(0.0f) : glm::vec3(to->second[0], to->second[1], to->second[2]);
        const glm::vec3 step = shift - i.shifted;
        const bool moving = glm::dot(step, step) > 1e-8f;
        i.gone = gone;
        if (out == i.takenOut && gone == i.physicsOut && !moving) continue;
        if (const RigidFracture* f = m_rigid.fracture(i.id); f && (moving || gone != i.physicsOut)) {
            std::set<RigidWorld::BodyId> bodies; // several pieces share one body
            for (uint32_t c = 0; c < f->chunks.size(); ++c)
                if (const RigidWorld::BodyId b = m_rigid.bodyOf(i.id, c); b != RigidWorld::kNoBody) bodies.insert(b);
            if (gone && !i.physicsOut) i.sleptOut = m_rigid.asleep(i.id); // asked while it is still in the world
            for (const RigidWorld::BodyId b : bodies) {
                if (moving) world.setTransform(b, world.position(b) + step, world.rotation(b));
                if (gone != i.physicsOut) world.setInWorld(b, !gone);
            }
            // Out, it takes no damage either (G1014): a blast or the weight solver broke Move into Scene's original
            // while its copy stood in for it, and the undo put it back in pieces.
            if (gone != i.physicsOut) m_rigid.setParked(i.id, gone);
            if (moving) m_rigid.sleep(i.id); // or its own loose pieces fall on the moved ones and break them
        }
        i.physicsOut = gone;
        if (out != i.takenOut || moving) redrawItem(i.id); // its pictures are made again (or dropped)
        i.takenOut = out;
        i.shifted = shift;
    }
    for (const Item& i : m_items)
        if (!i.physicsOut && sleptBefore.count(i.id) && !m_rigid.asleep(i.id)) m_rigid.sleep(i.id);
    // G943: single pieces ("<keyOf>/<piece>"), gathered per breakable and put on each whose edits changed.
    std::map<std::string, PieceEdits> pieces;
    std::string home;
    uint32_t piece = kNoPiece;
    for (const std::string& key : removed)
        if (splitPieceKey(key, home, piece)) pieces[home].removed.insert(piece);
    for (const std::string& key : hidden)
        if (splitPieceKey(key, home, piece)) pieces[home].hidden.insert(piece);
    for (const auto& [key, v] : moved)
        if (splitPieceKey(key, home, piece)) pieces[home].moved[piece] = glm::vec3(v[0], v[1], v[2]);
    const PieceEdits none;
    for (Item& i : m_items) {
        if (i.home.empty()) continue;
        const auto it = pieces.find(i.home);
        const PieceEdits& want = it == pieces.end() ? none : it->second;
        if (!(want == i.pieces)) applyPieceEdits(i, want);
    }
}

void ScriptBreakables::setCutAbove(float y) {
    if (!(y < kNoCut)) y = kNoCut; // NaN or past it: no cut
    if (y == m_cutAbove) return;
    m_cutAbove = y;
    redrawAll();
}

void ScriptBreakables::setOnly(bool on, std::set<uint32_t> keep) {
    if (!on) keep.clear();
    if (on == m_onlyOn && keep == m_only) return;
    m_onlyOn = on;
    m_only = std::move(keep);
    redrawAll();
}

void ScriptBreakables::redrawAll() {
    // Every piece drawn again: the ones over the cut (or isolated away) drop out, the others come back (held pieces are
    // otherwise never looked at again).
    for (const auto& [id, im] : m_meshes)
        for (uint8_t l = 0; l < kLists; ++l)
            for (size_t c = 0; c < im.at.size(); c += kBucketPieces)
                for (size_t t = 0; t <= m_textures.size(); ++t) m_bucketDirty.insert(bucketKey(id, l, uint32_t(c), uint8_t(t)));
    m_meshes.clear();
    m_drawn.fresh = true;
}

std::vector<uint32_t> ScriptBreakables::ids() const {
    std::vector<uint32_t> out;
    out.reserve(m_items.size());
    for (const Item& i : m_items)
        if (!i.gone) out.push_back(i.id);
    return out;
}

void ScriptBreakables::release(const std::string& source) {
    for (Plate& p : m_plates)
        if (!p.gone && p.source == source) {
            m_rigid.world().remove(p.body);
            p.gone = true;
            p.dirty = true;
        }
    for (const Item& i : m_items)
        if (i.source == source) {
            if (i.netId && onGone) onGone(i.netId);
            if (onRemoved) onRemoved(i.id);
            m_rigid.remove(i.id);
        }
    m_items.erase(std::remove_if(m_items.begin(), m_items.end(), [&](const Item& i) { return i.source == source; }), m_items.end());
}

void ScriptBreakables::clear() {
    for (Plate& p : m_plates)
        if (!p.gone) {
            m_rigid.world().remove(p.body);
            p.gone = true;
            p.dirty = true;
        }
    if (onRemoved)
        for (const Item& i : m_items) onRemoved(i.id);
    m_rigid.clear();
    m_items.clear();
    m_meshes.clear();
    m_drawn = {};
    m_bucketsReset = true;
    m_bucketDirty.clear();
}

bool ScriptBreakables::dentItem(Item& item, const glm::vec3& point, const glm::vec3& velocity, float mass, float radius) {
    const MaterialInfo* m = item.tuned ? item.tuned.get() : MaterialLibrary::shared().find(item.material);
    if (!item.dents || !m) return false;
    const float speed = glm::length(velocity);
    if (speed <= 1e-4f) return false;
    MaterialInfo::Impact blow;
    blow.mass = mass;
    blow.radius = radius;
    blow.speed = speed;
    blow.thickness = m->shell;
    const glm::mat4 at = m_rigid.chunkTransform(item.id, 0);
    const glm::mat4 inv = glm::inverse(at);
    const glm::vec3 local = glm::vec3(inv * glm::vec4(point, 1.0f));
    const glm::vec3 along = glm::normalize(glm::mat3(inv) * velocity);
    const MaterialInfo::Response r = m->impact(blow);
    float movedBy = 0.0f;
    if (r.depth > 0.0f) movedBy = item.dents->dent(local, along, std::max(r.radius, 0.03f), r.depth);
    // A blow past its crease folds it along a line through the hit, across the blow (a box's side caving in).
    float fold = m->foldDepth(r.energy);
    if (fold > 0.0f) {
        // A side caves in at most a third of the box's thinnest way: a hard blow crumples it, it doesn't go through
        // to the other side (a 2 kg ball at 6 m/s pushed a 0.6 m box's front out past its back).
        glm::vec3 lo(std::numeric_limits<float>::max()), hi(-std::numeric_limits<float>::max());
        for (const glm::vec3& p : item.dents->positions()) {
            lo = glm::min(lo, p);
            hi = glm::max(hi, p);
        }
        const glm::vec3 extent = hi - lo;
        fold = std::min(fold, 0.33f * std::min({ extent.x, extent.y, extent.z }));
        glm::vec3 line = glm::cross(along, glm::vec3(0.0f, 1.0f, 0.0f));
        if (glm::dot(line, line) < 1e-4f) line = glm::cross(along, glm::vec3(1.0f, 0.0f, 0.0f));
        movedBy = std::max(movedBy, item.dents->fold(local, along, glm::normalize(line), std::max(r.radius, 0.08f), fold));
    }
    if (movedBy <= 0.0f) return false;
    ++item.dentStamp;
    return true;
}

const MaterialInfo* ScriptBreakables::materialOfObject(uint32_t id) const {
    for (const Item& item : m_items)
        if (item.id == id) return item.tuned ? item.tuned.get() : MaterialLibrary::shared().find(item.material);
    return nullptr;
}

bool ScriptBreakables::dentBreakable(uint32_t id, const glm::vec3& point, const glm::vec3& velocity, float mass, float radius) {
    for (Item& item : m_items)
        if (item.id == id && m_rigid.bodyCount(id) <= 1) return dentItem(item, point, velocity, mass, radius);
    return false;
}

RigidWorld::BodyId ScriptBreakables::addPlate(const glm::vec3& centre, const glm::vec3& size, const glm::quat& rotation,
                                              const std::string& material, const glm::vec3& color, const std::string& source) {
    Plate p;
    p.material = material;
    p.source = source;
    p.size = glm::max(size, glm::vec3(0.001f));
    p.color = color;
    // Squares about 2.5 cm wide (a round's dent, 3 to 5 cm across, bends several), 24 to 96 along a side.
    p.dents = Dents::box(p.size, std::clamp(int(std::max({ p.size.x, p.size.y, p.size.z }) / 0.025f), 24, 96));
    const MaterialInfo* m = MaterialLibrary::shared().find(material);
    p.dents.maxDepth = m && m->dent > 0.0f ? m->dent : 0.06f;
    p.dents.tearStretch = m ? m->stretch : 0.0f;
    p.transform = glm::translate(glm::mat4(1.0f), centre) * glm::mat4_cast(rotation);
    RigidWorld::BodyDesc d;
    d.shape = RigidWorld::Shape::Box;
    d.motion = RigidWorld::Motion::Static;
    d.halfExtents = p.size * 0.5f;
    d.position = centre;
    d.rotation = rotation;
    p.body = m_rigid.world().add(d);
    if (p.body == RigidWorld::kNoBody) return p.body;
    const RigidWorld::BodyId body = p.body;
    m_plates.push_back(std::move(p));
    return body;
}

MaterialInfo::Response ScriptBreakables::hitPlate(RigidWorld::BodyId body, const glm::vec3& point, const glm::vec3& velocity, float mass, float radius) {
    for (Plate& p : m_plates) {
        if (p.gone || p.body != body) continue;
        const MaterialInfo* m = MaterialLibrary::shared().find(p.material);
        if (!m) return {};
        MaterialInfo::Impact blow;
        blow.mass = mass;
        blow.radius = radius;
        blow.speed = glm::length(velocity);
        blow.thickness = std::min({ p.size.x, p.size.y, p.size.z });
        blow.size = std::max({ p.size.x, p.size.y, p.size.z });
        const MaterialInfo::Response r = m->impact(blow);
        if (r.depth <= 0.0f || blow.speed <= 0.0f) return r;
        const glm::mat4 inv = glm::inverse(p.transform);
        const glm::vec3 local = glm::vec3(inv * glm::vec4(point, 1.0f));
        const glm::vec3 along = glm::normalize(glm::mat3(inv) * velocity);
        p.dents.dent(local, along, std::max(r.radius, 0.02f), r.depth);
        p.dirty = true;
        return r;
    }
    return {};
}

std::string ScriptBreakables::plateMaterial(RigidWorld::BodyId body) const {
    for (const Plate& p : m_plates)
        if (!p.gone && p.body == body) return p.material;
    return {};
}

float ScriptBreakables::plateDeepest(RigidWorld::BodyId body) const {
    for (const Plate& p : m_plates)
        if (!p.gone && p.body == body) return p.dents.deepest();
    return 0.0f;
}

void ScriptBreakables::platesFromContacts(const std::vector<RigidWorld::Contact>& contacts) {
    RigidWorld& world = m_rigid.world();
    std::vector<RigidWorld::BodyBox> near;
    for (const RigidWorld::Contact& c : contacts) {
        if (c.speed < plateSpeed) continue;
        for (Plate& p : m_plates) {
            if (p.gone || (c.a != p.body && c.b != p.body)) continue;
            const RigidWorld::BodyId other = c.a == p.body ? c.b : c.a;
            const float mass = world.mass(other);
            if (mass <= 0.0f) continue;
            float& last = p.lastHit[other];
            if (last > 0.0f && m_time - last < plateHitEvery) continue;
            last = m_time;
            // The other's size: its bounds' smallest half (a ball's radius).
            float radius = 0.1f;
            near.clear();
            world.bodiesInBox(c.point - glm::vec3(0.01f), c.point + glm::vec3(0.01f), near);
            for (const RigidWorld::BodyBox& b : near)
                if (b.id == other) radius = std::min({ b.halfExtents.x, b.halfExtents.y, b.halfExtents.z });
            // Into the plate: the normal points from a to b.
            const glm::vec3 into = c.a == p.body ? -c.normal : c.normal;
            const float in = std::max(c.speed, glm::dot(world.velocity(other), into));
            hitPlate(p.body, c.point, into * in, mass, std::max(radius, 0.005f));
        }
    }
}

} // namespace khy
