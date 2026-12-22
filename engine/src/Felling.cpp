// Tree felling (khy/Felling.h, task 180 step 1).
// Learned from, written anew (nothing copied):
// - Sutherland, Hodgman 1974, "Reentrant polygon clipping" (Communications of the ACM 17(1)): the model's triangles and
//   the faces of fresh wood clipped to one plane at a time.

#include "khy/Felling.h"

#include "khy/DataFile.h"
#include "khy/Index.h"

#include <nlohmann/json.hpp>

#include <algorithm>
#include <array>
#include <cmath>

namespace khy {

namespace {

constexpr float kPi = 3.14159265358979f;
constexpr float kGravity = 9.81f;

float readNumber(const nlohmann::json& j, const char* key, float fallback) {
    const auto it = j.find(key);
    return it != j.end() && it->is_number() ? it->get<float>() : fallback;
}

} // namespace

WoodPieces defaultWoodPieces() {
    WoodPieces w;
    w.classes = {
        { "log", 0.05f, 1.0f, 0.0f, 0.0f },
        { "block", 0.008f, 0.0f, 0.08f, 0.0f },
        { "plank", 0.002f, 0.0f, 0.0f, 0.25f },
        { "splinter", 0.0001f, 0.0f, 0.0f, 0.0f },
        { "debris", 0.0f, 0.0f, 0.0f, 0.0f },
    };
    return w;
}

bool woodPiecesFromText(const std::string& text, WoodPieces& out, std::string* error) {
    nlohmann::json j;
    if (!datafile::parseAny(text, j, error)) return false; // JSON or YAML, the same data either way
    if (!j.is_object()) {
        if (error) *error = "wood pieces: not an object";
        return false;
    }
    WoodPieces w = defaultWoodPieces();
    if (const auto f = j.find("felling"); f != j.end() && f->is_object()) {
        w.felling.toughness = std::max(1.0f, readNumber(*f, "toughness", w.felling.toughness));
        w.felling.strength = std::max(1.0f, readNumber(*f, "strength", w.felling.strength));
        w.felling.density = std::max(1.0f, readNumber(*f, "density", w.felling.density));
        w.felling.crownShare = std::clamp(readNumber(*f, "crownShare", w.felling.crownShare), 0.0f, 10.0f);
        w.felling.hingeSnap = std::clamp(readNumber(*f, "hingeSnap", w.felling.hingeSnap), 1.0f, 89.0f);
        w.felling.branchSnap = std::clamp(readNumber(*f, "branchSnap", w.felling.branchSnap), 0.1f, 100.0f);
        w.felling.debrisFade = std::clamp(readNumber(*f, "debrisFade", w.felling.debrisFade), 0.0f, 600.0f);
    }
    if (const auto c = j.find("classes"); c != j.end()) {
        if (!c->is_array() || c->empty()) {
            if (error) *error = "wood pieces: \"classes\" is not a list of classes";
            return false;
        }
        w.classes.clear();
        for (const nlohmann::json& k : *c) {
            if (!k.is_object() || !k.contains("name") || !k["name"].is_string()) {
                if (error) *error = "wood pieces: every class needs a \"name\"";
                return false;
            }
            PieceClass p;
            p.name = k["name"].get<std::string>();
            p.minVolume = std::max(0.0f, readNumber(k, "minVolume", 0.0f));
            p.minLength = std::max(0.0f, readNumber(k, "minLength", 0.0f));
            p.minSide = std::max(0.0f, readNumber(k, "minSide", 0.0f));
            p.maxThinness = std::max(0.0f, readNumber(k, "maxThinness", 0.0f));
            w.classes.push_back(std::move(p));
        }
    }
    out = std::move(w);
    return true;
}

std::string classifyPiece(const WoodPieces& pieces, float volume, glm::vec3 size) {
    if (pieces.classes.empty()) return "debris";
    std::array<float, 3> s = { std::fabs(size.x), std::fabs(size.y), std::fabs(size.z) };
    std::sort(s.begin(), s.end());
    for (const PieceClass& c : pieces.classes) {
        if (volume < c.minVolume || s[2] < c.minLength || s[0] < c.minSide) continue;
        if (c.maxThinness > 0.0f && (s[2] <= 0.0f || s[0] / s[2] > c.maxThinness)) continue;
        return c.name;
    }
    return pieces.classes.back().name;
}

float Trunk::radiusAt(float h) const {
    const float cone = height > 0.0f ? radius * std::clamp(1.0f - h / height, 0.0f, 1.0f) : radius;
    if (profile.empty() || step <= 0.0f) return cone;
    // Between the two samples either side (a sample with no trunk points is the cone there).
    const float at = h / step - 0.5f;
    const int i = std::clamp(int(std::floor(at)), 0, int(profile.size()) - 1), k = std::min(i + 1, int(profile.size()) - 1);
    const float f = std::clamp(at - float(i), 0.0f, 1.0f);
    auto sample = [&](int n) {
        const float r = profile[size_t(n)];
        return r > 0.0f ? r : (height > 0.0f ? radius * std::clamp(1.0f - (float(n) + 0.5f) * step / height, 0.0f, 1.0f) : radius);
    };
    if (h >= height) return 0.0f;
    return glm::mix(sample(i), sample(k), f);
}

float Trunk::volumeBetween(float from, float to) const {
    const float a = std::clamp(std::min(from, to), 0.0f, height), b = std::clamp(std::max(from, to), 0.0f, height);
    const int n = std::max(1, int(std::ceil((b - a) / 0.02f)));
    const float dh = (b - a) / float(n);
    float v = 0.0f;
    for (int i = 0; i < n; ++i) {
        const float r = radiusAt(a + (float(i) + 0.5f) * dh);
        v += kPi * r * r * dh;
    }
    return v;
}

Trunk fitTrunk(const std::vector<glm::vec3>& trunkPoints, const std::vector<glm::vec3>& allPoints, const FellingWood& wood) {
    Trunk t;
    const std::vector<glm::vec3>& pts = trunkPoints.empty() ? allPoints : trunkPoints;
    if (pts.empty()) return t;
    float low = pts[0].y, top = pts[0].y;
    for (const glm::vec3& p : pts) low = std::min(low, p.y);
    for (const glm::vec3& p : allPoints) top = std::max(top, p.y);
    for (const glm::vec3& p : pts) top = std::max(top, p.y);
    t.height = std::max(0.01f, top - low);
    // The middle at the ground: the lowest tenth of the trunk's points (or its lowest 30 cm, whichever is more).
    const float band = std::max(0.3f, 0.1f * t.height);
    glm::vec2 mid(0.0f);
    int n = 0;
    for (const glm::vec3& p : pts)
        if (p.y <= low + band) {
            mid += glm::vec2(p.x, p.z);
            ++n;
        }
    if (n > 0) mid /= float(n);
    t.base = glm::vec3(mid.x, low, mid.y);
    // Its radius up the trunk: at each step, most of the trunk's points that high (90%) lie within it, so a root
    // flare or a stray branch doesn't widen it.
    auto radiusNear = [&](float h, float reach) {
        std::vector<float> d;
        for (const glm::vec3& p : pts)
            if (std::fabs(p.y - low - h) <= reach) d.push_back(glm::length(glm::vec2(p.x, p.z) - mid));
        if (d.size() < 3) return 0.0f;
        std::sort(d.begin(), d.end());
        return d[std::min(d.size() - 1, d.size() * 9 / 10)];
    };
    t.radius = std::max(radiusNear(0.0f, band), 0.02f);
    if (!trunkPoints.empty()) { // a whole model's points are its crown too high up: the cone there
        const int samples = std::min(4096, int(std::ceil(t.height / t.step)));
        t.profile.resize(size_t(samples));
        for (int i = 0; i < samples; ++i) t.profile[size_t(i)] = radiusNear((float(i) + 0.5f) * t.step, 0.15f);
    }
    t.trunkMass = wood.density * t.volumeBetween(0.0f, t.height);
    t.crownMass = wood.crownShare * t.trunkMass;
    // The trunk's own centre of mass: each slice's wood at its height.
    float moment = 0.0f, volume = 0.0f;
    for (int hStep = 0; 0.025f + float(hStep) * 0.05f < t.height; ++hStep) {
        const float h = 0.025f + float(hStep) * 0.05f;
        const float r = t.radiusAt(h), v = kPi * r * r * 0.05f;
        moment += v * h;
        volume += v;
    }
    const float trunkCentre = volume > 0.0f ? moment / volume : 0.25f * t.height;
    // The crown: where the tree's points above half its height are.
    glm::vec3 crown(mid.x, low + 0.7f * t.height, mid.y);
    glm::vec3 sum(0.0f);
    int m = 0;
    for (const glm::vec3& p : allPoints)
        if (p.y >= low + 0.5f * t.height) {
            sum += p;
            ++m;
        }
    if (m > 0) crown = sum / float(m);
    const float mass = t.mass();
    if (mass > 0.0f) {
        t.centreHeight = (t.trunkMass * trunkCentre + t.crownMass * (crown.y - low)) / mass;
        t.lean = (glm::vec2(crown.x, crown.z) - mid) * (t.crownMass / mass);
    }
    return t;
}

Trunk fitTrunk(const ModelData& model, const FellingWood& wood) {
    std::vector<glm::vec3> trunk, all;
    for (const ModelMesh& mesh : model.meshes)
        for (const ModelVertex& v : mesh.vertices) {
            all.push_back(v.position);
            if (mesh.foliage == FoliagePart::Trunk) trunk.push_back(v.position);
        }
    return fitTrunk(trunk, all, wood);
}

float TreeFelling::segmentArea(float r, float depth) {
    if (r <= 0.0f) return 0.0f;
    const float d = std::clamp(depth, 0.0f, 2.0f * r);
    if (d <= 0.0f) return 0.0f; // exactly none (float acos near 1 left -8e-6, kireserver gate)
    const float a = r - d; // the chord's distance from the middle (negative past it)
    return std::max(0.0f, r * r * std::acos(std::clamp(a / r, -1.0f, 1.0f)) - a * std::sqrt(std::max(0.0f, r * r - a * a)));
}

TreeFelling::TreeFelling(const Trunk& trunk, const FellingWood& wood) : m_trunk(trunk), m_wood(wood) {}

ChopResult TreeFelling::chop(const glm::vec3& point, const glm::vec3& blade, float energy) {
    ChopResult out;
    out.share = 1.0f;
    if (m_fallen) return out;
    const glm::vec3 rel = point - m_trunk.base;
    const float h = m_notched ? m_cut : rel.y;
    if (rel.y < 0.02f || rel.y > 0.6f * m_trunk.height) return out;
    if (m_notched && std::fabs(rel.y - m_cut) > std::max(0.12f, m_trunk.radiusAt(m_cut))) return out;
    const float r = m_trunk.radiusAt(h);
    if (r < 1e-3f) return out;
    // The side it came from: from the trunk's middle out to where it hit (else against the blade's way).
    glm::vec2 side(rel.x, rel.z);
    if (glm::length(side) < 1e-4f) side = -glm::vec2(blade.x, blade.z);
    if (glm::length(side) < 1e-4f) side = glm::vec2(0.0f, 1.0f);
    side = glm::normalize(side);
    // Only the part of the swing across the grain (the trunk runs up) cuts it.
    const float speed = glm::length(blade);
    const float across = speed > 1e-6f ? glm::length(glm::vec2(blade.x, blade.z)) / speed : 1.0f;
    const float removed = std::max(0.0f, energy) * across / m_wood.toughness;
    // The same side's cut again (within 35 degrees) goes deeper; another side starts its own.
    Kerf* kerf = nullptr;
    for (Kerf& k : m_kerfs)
        if (glm::dot(k.side, side) > std::cos(glm::radians(35.0f))) {
            kerf = &k;
            break;
        }
    if (!kerf) {
        m_kerfs.push_back({ side, 0.0f });
        kerf = &m_kerfs.back();
    }
    // As deep as takes `removed` more of the circle (the segment beyond the chord grows with its depth).
    const float want = segmentArea(r, kerf->depth) + removed;
    float lo = kerf->depth, hi = 2.0f * r;
    if (segmentArea(r, hi) <= want) lo = hi;
    for (int i = 0; i < 40 && hi - lo > 1e-6f; ++i) {
        const float mid = 0.5f * (lo + hi);
        if (segmentArea(r, mid) < want) lo = mid;
        else hi = mid;
    }
    kerf->depth = std::max(kerf->depth, lo);
    if (!m_notched) m_cut = rel.y;
    m_notched = true;
    ++m_chops;
    out.cut = true;
    out.removed = removed;
    out.depth = kerf->depth;
    const TreeSection s = section();
    out.share = s.full > 0.0f ? s.area / s.full : 0.0f;
    if (!s.holds) {
        m_fallen = true;
        out.falls = true;
    }
    return out;
}

TreeSection TreeFelling::section(int samples) const {
    TreeSection s;
    const float r = m_trunk.radiusAt(m_cut);
    if (r <= 0.0f) {
        s.holds = false;
        return s;
    }
    const int n = std::clamp(samples, 8, 256);
    const float cell = 2.0f * r / float(n), cellArea = cell * cell;
    auto inWood = [&](const glm::vec2& q) {
        if (glm::dot(q, q) > r * r) return false;
        for (const Kerf& k : m_kerfs)
            if (glm::dot(q, k.side) > r - k.depth) return false;
        return true;
    };
    std::vector<glm::vec2> left;
    int whole = 0;
    for (int i = 0; i < n; ++i)
        for (int j = 0; j < n; ++j) {
            const glm::vec2 q(-r + (float(i) + 0.5f) * cell, -r + (float(j) + 0.5f) * cell);
            if (glm::dot(q, q) > r * r) continue;
            ++whole;
            if (inWood(q)) left.push_back(q);
        }
    s.full = float(whole) * cellArea;
    s.area = float(left.size()) * cellArea;
    const Kerf* deepest = nullptr;
    for (const Kerf& k : m_kerfs)
        if (!deepest || k.depth > deepest->depth) deepest = &k;
    if (left.empty()) { // cut right through: it goes the deepest cut's way, from where that cut ended
        s.holds = false;
        if (deepest) s.fallSide = deepest->side;
        s.centre = s.fallSide * std::max(-r, r - (deepest ? deepest->depth : 0.0f));
        s.lever = r;
        s.weightMoment = m_trunk.mass() * kGravity * s.lever;
        return s;
    }
    glm::vec2 c(0.0f);
    for (const glm::vec2& q : left) c += q;
    c /= float(left.size());
    s.centre = c;
    // It tips from the middle of the wood left towards the tree's weight (its lean); upright and cut evenly all round,
    // towards the deepest cut.
    const glm::vec2 to = m_trunk.lean - c;
    s.lever = glm::length(to);
    if (s.lever > 1e-3f) s.fallSide = to / s.lever;
    else if (deepest) s.fallSide = deepest->side;
    // What the fibres left hold in bending that way: strength x section modulus (second moment / farthest fibre).
    float second = 0.0f, farthest = 0.0f, front = -1e9f;
    for (const glm::vec2& q : left) {
        const float along = glm::dot(q - c, s.fallSide);
        second += along * along * cellArea;
        farthest = std::max(farthest, std::fabs(along));
        front = std::max(front, along);
    }
    farthest += 0.5f * cell;
    s.frontEdge = front + 0.5f * cell;
    s.holdMoment = m_wood.strength * second / farthest;
    s.weightMoment = m_trunk.mass() * kGravity * s.lever;
    // All but 2% cut through, nothing holds it, whatever its fibres.
    s.holds = s.area >= 0.02f * s.full && s.weightMoment <= s.holdMoment;
    return s;
}

FallStart TreeFelling::fall() const {
    FallStart f;
    const TreeSection s = section();
    f.cutHeight = m_cut;
    f.direction = glm::vec3(s.fallSide.x, 0.0f, s.fallSide.y);
    const glm::vec2 hinge = s.centre + s.fallSide * s.frontEdge;
    f.pivot = m_trunk.base + glm::vec3(hinge.x, m_cut, hinge.y);
    // up x direction: a positive turn about it takes up towards `direction`.
    f.axis = glm::cross(glm::vec3(0.0f, 1.0f, 0.0f), f.direction);
    const float len = glm::length(f.axis);
    f.axis = len > 1e-6f ? f.axis / len : glm::vec3(1.0f, 0.0f, 0.0f);
    return f;
}

namespace {

// A plane: points p with dot(normal, p) <= offset are kept.
struct Keep {
    glm::vec3 normal;
    float offset;
};

ModelVertex mixVertex(const ModelVertex& a, const ModelVertex& b, float t) {
    ModelVertex v = a;
    v.position = glm::mix(a.position, b.position, t);
    const glm::vec3 n = glm::mix(a.normal, b.normal, t);
    const float len = glm::length(n);
    v.normal = len > 1e-6f ? n / len : a.normal;
    v.uv = glm::mix(a.uv, b.uv, t);
    v.weights = glm::mix(a.weights, b.weights, t);
    return v;
}

// The part of a polygon on the kept side of a plane (Sutherland-Hodgman).
std::vector<ModelVertex> clipPolygon(const std::vector<ModelVertex>& poly, const Keep& k) {
    std::vector<ModelVertex> out;
    if (poly.empty()) return out;
    for (size_t i = 0; i < poly.size(); ++i) {
        const ModelVertex& a = poly[i];
        const ModelVertex& b = poly[(i + 1) % poly.size()];
        const float da = glm::dot(k.normal, a.position) - k.offset, db = glm::dot(k.normal, b.position) - k.offset;
        if (da <= 0.0f) out.push_back(a);
        if ((da < 0.0f && db > 0.0f) || (da > 0.0f && db < 0.0f)) out.push_back(mixVertex(a, b, da / (da - db)));
    }
    return out;
}

// `mesh`'s triangles, each kept where it is on the kept side of every plane (a new mesh, the same material).
ModelMesh clipMesh(const ModelMesh& mesh, const std::vector<Keep>& keep) {
    ModelMesh out;
    out.name = mesh.name;
    out.foliage = mesh.foliage;
    out.material = mesh.material;
    out.skinned = false; // a tree's parts are still: its points are model space (a skinned part is taken as it stands)
    for (size_t t = 0; t + 2 < mesh.indices.size(); t += 3) {
        if (mesh.indices[t] >= mesh.vertices.size() || mesh.indices[t + 1] >= mesh.vertices.size() || mesh.indices[t + 2] >= mesh.vertices.size()) continue;
        std::vector<ModelVertex> poly = { mesh.vertices[mesh.indices[t]], mesh.vertices[mesh.indices[t + 1]], mesh.vertices[mesh.indices[t + 2]] };
        for (const Keep& k : keep) {
            poly = clipPolygon(poly, k);
            if (poly.size() < 3) break;
        }
        if (poly.size() < 3) continue;
        const uint32_t first = uint32_t(out.vertices.size());
        out.vertices.insert(out.vertices.end(), poly.begin(), poly.end());
        for (uint32_t k = 1; k + 1 < uint32_t(poly.size()); ++k) out.indices.insert(out.indices.end(), { first, first + k, first + k + 1 });
    }
    return out;
}

// A 2D polygon (x, z) clipped to where dot(q, side) <= limit.
std::vector<glm::vec2> clipFlat(const std::vector<glm::vec2>& poly, const glm::vec2& side, float limit) {
    std::vector<glm::vec2> out;
    for (size_t i = 0; i < poly.size(); ++i) {
        const glm::vec2 a = poly[i], b = poly[(i + 1) % poly.size()];
        const float da = glm::dot(a, side) - limit, db = glm::dot(b, side) - limit;
        if (da <= 0.0f) out.push_back(a);
        if ((da < 0.0f && db > 0.0f) || (da > 0.0f && db < 0.0f)) out.push_back(a + (b - a) * (da / (da - db)));
    }
    return out;
}

// A face of fresh wood: `ring` (counter-clockwise seen from where `out` points), as a fan from its middle.
void addFace(ModelMesh& mesh, const std::vector<glm::vec3>& ring, const glm::vec3& out) {
    if (ring.size() < 3) return;
    glm::vec3 mid(0.0f);
    for (const glm::vec3& p : ring) mid += p;
    mid /= float(ring.size());
    // The ring's own turn: flip it when it winds the other way round `out`.
    glm::vec3 turn(0.0f);
    for (size_t i = 0; i < ring.size(); ++i) turn += glm::cross(ring[i] - mid, ring[(i + 1) % ring.size()] - mid);
    const bool flip = glm::dot(turn, out) < 0.0f;
    const glm::vec3 u = std::fabs(out.y) < 0.9f ? glm::normalize(glm::cross(out, glm::vec3(0, 1, 0))) : glm::vec3(1, 0, 0);
    const glm::vec3 v = glm::cross(out, u);
    auto vertex = [&](const glm::vec3& p) {
        ModelVertex mv;
        mv.position = p;
        mv.normal = out;
        mv.uv = glm::vec2(glm::dot(p - mid, u), glm::dot(p - mid, v)) * 4.0f + glm::vec2(0.5f); // the rings' grain, a few a metre
        return mv;
    };
    const uint32_t centre = uint32_t(mesh.vertices.size());
    mesh.vertices.push_back(vertex(mid));
    for (const glm::vec3& p : ring) mesh.vertices.push_back(vertex(p));
    const uint32_t n = uint32_t(ring.size());
    for (uint32_t i = 0; i < n; ++i) {
        const uint32_t a = centre + 1 + i, b = centre + 1 + (i + 1) % n;
        if (flip) mesh.indices.insert(mesh.indices.end(), { centre, b, a });
        else mesh.indices.insert(mesh.indices.end(), { centre, a, b });
    }
}

// The model's box from its points.
void setBounds(ModelData& m) {
    bool any = false;
    for (const ModelMesh& mesh : m.meshes)
        for (const ModelVertex& v : mesh.vertices) {
            m.boundsMin = any ? glm::min(m.boundsMin, v.position) : v.position;
            m.boundsMax = any ? glm::max(m.boundsMax, v.position) : v.position;
            any = true;
        }
}

// A mesh with `from`'s name, material and kind, and no triangles yet.
ModelMesh emptyLike(const ModelMesh& from) {
    ModelMesh m;
    m.name = from.name;
    m.foliage = from.foliage;
    m.material = from.material;
    return m;
}

// Triangle `t` (its first index) of `from` added to `to`, its own three corners.
void addTriangle(ModelMesh& to, const ModelMesh& from, size_t t) {
    const uint32_t first = uint32_t(to.vertices.size());
    for (size_t k = 0; k < 3; ++k) to.vertices.push_back(from.vertices[from.indices[t + k]]);
    to.indices.insert(to.indices.end(), { first, first + 1, first + 2 });
}

// A model of `meshes` (those with triangles), `from`'s materials and source.
ModelData pieceOf(const ModelData& from, std::vector<ModelMesh>&& meshes) {
    ModelData m;
    m.sourcePath = from.sourcePath;
    m.splitPart = true;
    m.materials = from.materials;
    for (ModelMesh& mesh : meshes)
        if (!mesh.indices.empty()) m.meshes.push_back(std::move(mesh));
    setBounds(m);
    return m;
}

void finishModel(ModelData& m, const ModelData& from, ModelMesh&& wood) {
    m.sourcePath = from.sourcePath;
    m.splitPart = true; // its bounds are not the file's: no impostor card of the whole tree for it
    m.materials = from.materials;
    ModelMaterial fresh;
    fresh.name = "fresh wood (cut)";
    fresh.baseColor = glm::vec3(0.78f, 0.62f, 0.42f);
    fresh.roughness = 0.85f;
    // A piece cut again (a log bucked) has the fresh wood's material already: the same one.
    const auto had = std::find_if(m.materials.begin(), m.materials.end(), [&](const ModelMaterial& x) { return x.name == fresh.name; });
    if (had != m.materials.end()) {
        wood.material = uint32_t(had - m.materials.begin());
    } else {
        wood.material = uint32_t(m.materials.size());
        m.materials.push_back(fresh);
    }
    if (!wood.indices.empty()) m.meshes.push_back(std::move(wood));
    setBounds(m);
}

} // namespace

FellingCut cutTree(const ModelData& tree, const TreeFelling& felling, const WoodPieces& pieces) {
    FellingCut cut;
    const Trunk& t = felling.trunk();
    const float h = felling.cutHeight();
    const float y = t.base.y + h, r = t.radiusAt(h);
    const glm::vec2 mid(t.base.x, t.base.z);
    // The stump: below the notch's floor. The top: above it, and behind each cut's sloped face (it rises from the cut's
    // chord at the floor, 45 degrees up to the bark: the wedge an axe takes out).
    const std::vector<Keep> below = { { glm::vec3(0.0f, 1.0f, 0.0f), y } };
    std::vector<Keep> above = { { glm::vec3(0.0f, -1.0f, 0.0f), -y } };
    for (const Kerf& k : felling.kerfs()) {
        // Kept: dot(q, side) - (p.y - y) <= r - depth, with q = (p.x, p.z) - mid.
        const glm::vec3 n(k.side.x, -1.0f, k.side.y);
        const float len = glm::length(n);
        above.push_back({ n / len, (r - k.depth + glm::dot(mid, k.side) - y) / len });
    }
    for (const ModelMesh& mesh : tree.meshes) {
        ModelMesh s = clipMesh(mesh, below), a = clipMesh(mesh, above);
        if (!s.indices.empty()) cut.stump.meshes.push_back(std::move(s));
        if (!a.indices.empty()) cut.top.meshes.push_back(std::move(a));
    }
    // The faces of fresh wood, on the trunk's circle at the cut (32 sides).
    std::vector<glm::vec2> circle;
    for (int i = 0; i < 32; ++i) {
        const float a = 2.0f * kPi * float(i) / 32.0f;
        circle.push_back(glm::vec2(std::cos(a), std::sin(a)) * r);
    }
    ModelMesh stumpWood, topWood;
    stumpWood.name = topWood.name = "cut";
    std::vector<glm::vec3> ring;
    ring.reserve(circle.size());
    for (const glm::vec2& q : circle) ring.push_back(glm::vec3(mid.x + q.x, y, mid.y + q.y));
    addFace(stumpWood, ring, glm::vec3(0.0f, 1.0f, 0.0f)); // the stump's top: the notch's floor and under the hinge
    std::vector<glm::vec2> floor = circle;                 // the top's underside: what is left of the wood
    for (const Kerf& k : felling.kerfs()) floor = clipFlat(floor, k.side, r - k.depth);
    ring.clear();
    for (const glm::vec2& q : floor) ring.push_back(glm::vec3(mid.x + q.x, y, mid.y + q.y));
    addFace(topWood, ring, glm::vec3(0.0f, -1.0f, 0.0f));
    const std::vector<Kerf>& kerfs = felling.kerfs();
    for (size_t i = 0; i < kerfs.size(); ++i) {
        // This cut's sloped face: the part of the circle in it, raised onto its slope; where two cuts meet, the higher
        // slope is the wood's face (lift_i >= lift_j, lift = dot(q, side) - (r - depth)), so their faces meet edge to edge.
        std::vector<glm::vec2> face = clipFlat(circle, -kerfs[i].side, -(r - kerfs[i].depth));
        for (size_t j = 0; j < kerfs.size(); ++j) {
            const glm::vec2 apart = kerfs[j].side - kerfs[i].side;
            if (j != i && glm::length(apart) > 1e-6f) face = clipFlat(face, apart, kerfs[i].depth - kerfs[j].depth);
        }
        ring.clear();
        for (const glm::vec2& q : face) ring.push_back(glm::vec3(mid.x + q.x, y + glm::dot(q, kerfs[i].side) - (r - kerfs[i].depth), mid.y + q.y));
        addFace(topWood, ring, glm::normalize(glm::vec3(kerfs[i].side.x, -1.0f, kerfs[i].side.y)));
    }
    finishModel(cut.stump, tree, std::move(stumpWood));
    finishModel(cut.top, tree, std::move(topWood));
    // The trunk's wood each side of the cut (the notch's wedges are small).
    cut.stumpVolume = t.volumeBetween(0.0f, h);
    cut.topVolume = t.volumeBetween(h, t.height);
    cut.stumpSize = glm::vec3(2.0f * t.radius, h, 2.0f * t.radius);
    cut.topSize = glm::vec3(2.0f * r, std::max(0.0f, t.height - h), 2.0f * r);
    cut.stumpClass = classifyPiece(pieces, cut.stumpVolume, cut.stumpSize);
    cut.topClass = classifyPiece(pieces, cut.topVolume, cut.topSize);
    return cut;
}

BranchSplit splitBranches(const ModelData& top, const Trunk& trunk, const WoodPieces& pieces, float band, int sectors) {
    BranchSplit out;
    band = std::max(band, 0.2f);
    sectors = std::clamp(sectors, 1, 16);
    const int bands = std::max(1, int(std::ceil(std::max(trunk.height, band) / band)));
    const glm::vec2 mid(trunk.base.x, trunk.base.z);
    const bool marked = std::any_of(top.meshes.begin(), top.meshes.end(), [](const ModelMesh& m) { return m.foliage == FoliagePart::Trunk; });
    std::vector<ModelMesh> logMeshes;
    std::vector<std::vector<ModelMesh>> groups(size_t(bands * sectors)); // per group, per mesh of the top
    for (size_t m = 0; m < top.meshes.size(); ++m) {
        const ModelMesh& mesh = top.meshes[m];
        logMeshes.push_back(emptyLike(mesh));
        const bool trunkPart = mesh.name == "cut" || mesh.foliage == FoliagePart::Trunk; // the fresh wood is the trunk's
        for (size_t t = 0; t + 2 < mesh.indices.size(); t += 3) {
            if (mesh.indices[t] >= mesh.vertices.size() || mesh.indices[t + 1] >= mesh.vertices.size() || mesh.indices[t + 2] >= mesh.vertices.size()) continue;
            const glm::vec3 c = (mesh.vertices[mesh.indices[t]].position + mesh.vertices[mesh.indices[t + 1]].position +
                                 mesh.vertices[mesh.indices[t + 2]].position) / 3.0f;
            const float h = c.y - trunk.base.y;
            const glm::vec2 off(c.x - mid.x, c.z - mid.y);
            const bool onTrunk = marked ? trunkPart : (trunkPart || glm::length(off) <= 2.0f * std::max(trunk.radiusAt(h), 0.03f));
            if (onTrunk) {
                addTriangle(logMeshes.back(), mesh, t);
                continue;
            }
            const int b = std::clamp(int(h / band), 0, bands - 1);
            const float turn = std::atan2(off.y, off.x) + kPi; // 0 .. 2 pi
            const int sec = std::clamp(int(turn / (2.0f * kPi) * float(sectors)), 0, sectors - 1);
            std::vector<ModelMesh>& g = groups[khy::toIndex(b * sectors + sec)];
            if (g.empty())
                for (const ModelMesh& each : top.meshes) g.push_back(emptyLike(each));
            addTriangle(g[m], mesh, t);
        }
    }
    out.log = pieceOf(top, std::move(logMeshes));
    for (std::vector<ModelMesh>& g : groups) {
        if (g.empty()) continue;
        ModelData branch = pieceOf(top, std::move(g));
        if (branch.meshes.empty()) continue;
        const glm::vec3 size = branch.boundsMax - branch.boundsMin;
        const float volume = 0.015f * size.x * size.y * size.z; // twigs and leaves are mostly air
        out.centres.push_back(0.5f * (branch.boundsMin + branch.boundsMax));
        out.volumes.push_back(volume);
        out.classes.push_back(classifyPiece(pieces, volume, size));
        out.branches.push_back(std::move(branch));
    }
    return out;
}

ModelData joinPieces(const ModelData& a, const ModelData& b) {
    ModelData out = a;
    out.meshes.insert(out.meshes.end(), b.meshes.begin(), b.meshes.end());
    setBounds(out);
    return out;
}

BuckCut buckLog(const ModelData& log, const Trunk& trunk, float from, float to, float at, const WoodPieces& pieces) {
    BuckCut c;
    if (at < from + 0.05f || at > to - 0.05f) return c;
    const float y = trunk.base.y + at, r = trunk.radiusAt(at);
    const std::vector<Keep> below = { { glm::vec3(0.0f, 1.0f, 0.0f), y } };
    const std::vector<Keep> above = { { glm::vec3(0.0f, -1.0f, 0.0f), -y } };
    for (const ModelMesh& mesh : log.meshes) {
        ModelMesh l = clipMesh(mesh, below), u = clipMesh(mesh, above);
        if (!l.indices.empty()) c.lower.meshes.push_back(std::move(l));
        if (!u.indices.empty()) c.upper.meshes.push_back(std::move(u));
    }
    // The two faces of fresh wood, on the trunk's circle at the cut (32 sides).
    std::vector<glm::vec3> ring;
    for (int i = 0; i < 32 && r > 0.0f; ++i) {
        const float a = 2.0f * kPi * float(i) / 32.0f;
        ring.push_back(glm::vec3(trunk.base.x + std::cos(a) * r, y, trunk.base.z + std::sin(a) * r));
    }
    ModelMesh lowerWood, upperWood;
    lowerWood.name = upperWood.name = "cut";
    addFace(lowerWood, ring, glm::vec3(0.0f, 1.0f, 0.0f));
    addFace(upperWood, ring, glm::vec3(0.0f, -1.0f, 0.0f));
    finishModel(c.lower, log, std::move(lowerWood));
    finishModel(c.upper, log, std::move(upperWood));
    c.lowerVolume = trunk.volumeBetween(from, at);
    c.upperVolume = trunk.volumeBetween(at, to);
    c.lowerClass = classifyPiece(pieces, c.lowerVolume, glm::vec3(2.0f * trunk.radiusAt(0.5f * (from + at)), at - from, 2.0f * trunk.radiusAt(0.5f * (from + at))));
    c.upperClass = classifyPiece(pieces, c.upperVolume, glm::vec3(2.0f * trunk.radiusAt(0.5f * (at + to)), to - at, 2.0f * trunk.radiusAt(0.5f * (at + to))));
    c.ok = !c.lower.meshes.empty() && !c.upper.meshes.empty();
    return c;
}

ChopResult chopLog(LogKerf& kerf, const Trunk& trunk, float from, float to, const glm::vec3& local, const glm::vec3& blade, float energy,
                   const FellingWood& wood) {
    ChopResult r;
    const float at = local.y - trunk.base.y;
    if (energy <= 0.0f || at < from + 0.05f || at > to - 0.05f) return r;
    const float radius = trunk.radiusAt(at);
    if (glm::length(glm::vec2(local.x - trunk.base.x, local.z - trunk.base.z)) > radius + 0.15f) return r; // off the log
    const float len = glm::length(blade);
    const float across = len > 1e-6f ? glm::length(glm::vec2(blade.x, blade.z)) / len : 1.0f; // the grain runs along +Y
    if (kerf.at < 0.0f || std::fabs(at - kerf.at) > std::max(0.12f, radius)) {
        kerf.at = at;
        kerf.area = 0.0f;
    }
    const float rk = trunk.radiusAt(kerf.at);
    const float full = kPi * rk * rk;
    const float removed = energy * across / std::max(wood.toughness, 1.0f);
    if (removed <= 0.0f) return r;
    kerf.area = std::min(full, kerf.area + removed);
    r.cut = true;
    r.removed = removed;
    r.share = full > 0.0f ? 1.0f - kerf.area / full : 0.0f;
    r.depth = 2.0f * rk * (1.0f - r.share); // how far across the log the cut has gone
    r.bucked = kerf.area >= full - 1e-9f;
    return r;
}

} // namespace khy
