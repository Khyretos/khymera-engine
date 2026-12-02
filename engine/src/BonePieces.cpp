#include "khy/BonePieces.h"

#include <glm/gtc/matrix_transform.hpp>
#include <glm/gtc/quaternion.hpp>

#include <algorithm>
#include <cmath>
#include <cstring>
#include <map>
#include <unordered_map>

namespace khy {

namespace {

// Where a rest-space piece is now: a position and a turn (the skin matrices of a skeleton turn and move, they do
// not stretch; a scale in modelToWorld is not carried).
void placed(const glm::mat4& m, glm::vec3& position, glm::quat& rotation) {
    position = glm::vec3(m[3]);
    glm::mat3 r(m);
    for (int c = 0; c < 3; ++c) {
        const float l = glm::length(r[c]);
        if (l > 1e-12f) r[c] /= l;
    }
    rotation = glm::normalize(glm::quat_cast(r));
}

} // namespace

std::vector<BonePiece> cutBonePieces(const std::vector<glm::vec3>& points, const std::vector<uint32_t>& indices, const std::vector<int>& boneOfPoint,
                                     const std::vector<int>& parents, const BonePieceOptions& options) {
    std::vector<BonePiece> out;
    const int bones = int(parents.size());
    if (bones == 0 || points.empty() || boneOfPoint.size() != points.size()) return out;
    // Weld: corners at the same place are one corner (the first one's bone counts).
    std::vector<uint32_t> welded(points.size());
    std::vector<glm::vec3> corners;
    std::vector<int> cornerBone;
    {
        const float cell = std::max(options.weld, 1e-9f);
        struct Key {
            long long x, y, z;
            bool operator<(const Key& o) const { return x != o.x ? x < o.x : y != o.y ? y < o.y : z < o.z; }
        };
        std::map<Key, uint32_t> seen;
        for (size_t i = 0; i < points.size(); ++i) {
            const Key k{ std::llround(double(points[i].x) / double(cell)), std::llround(double(points[i].y) / double(cell)), std::llround(double(points[i].z) / double(cell)) };
            const auto [it, fresh] = seen.try_emplace(k, uint32_t(corners.size()));
            if (fresh) {
                corners.push_back(points[i]);
                cornerBone.push_back(std::clamp(boneOfPoint[i], 0, bones - 1));
            }
            welded[i] = it->second;
        }
    }
    // Every face to a bone: the one most of its corners follow (the first corner's when all three differ).
    struct Face {
        uint32_t a, b, c;
        int bone;
    };
    std::vector<Face> faces;
    faces.reserve(indices.size() / 3);
    std::vector<int> count(static_cast<size_t>(bones), 0);
    for (size_t k = 0; k + 2 < indices.size(); k += 3) {
        if (indices[k] >= welded.size() || indices[k + 1] >= welded.size() || indices[k + 2] >= welded.size()) continue;
        const Face f{ welded[indices[k]], welded[indices[k + 1]], welded[indices[k + 2]], 0 };
        if (f.a == f.b || f.b == f.c || f.a == f.c) continue; // welded flat
        const int ba = cornerBone[f.a], bb = cornerBone[f.b], bc = cornerBone[f.c];
        Face g = f;
        g.bone = bb == bc ? bb : ba;
        faces.push_back(g);
        ++count[size_t(g.bone)];
    }
    // Small bones give their faces to their parent, children first (parents come before children).
    const int least = std::max(options.minTriangles, int(std::ceil(options.minShare * float(faces.size()))));
    std::vector<int> owner(static_cast<size_t>(bones));
    for (int b = 0; b < bones; ++b) owner[size_t(b)] = b;
    for (int b = bones - 1; b >= 0; --b) {
        const int parent = parents[size_t(b)];
        if (parent < 0 || parent >= b || count[size_t(b)] == 0 || count[size_t(b)] >= least) continue;
        count[size_t(parent)] += count[size_t(b)];
        count[size_t(b)] = 0;
        owner[size_t(b)] = parent;
    }
    for (int b = 0; b < bones; ++b) { // parents before children: one pass settles every chain
        const int o = owner[size_t(b)];
        if (o != b) owner[size_t(b)] = owner[size_t(o)];
    }
    for (Face& f : faces) f.bone = owner[size_t(f.bone)];
    // One piece per bone that kept faces: its faces, then a cap over every open rim.
    std::vector<std::vector<uint32_t>> byBone(static_cast<size_t>(bones));
    for (uint32_t i = 0; i < faces.size(); ++i) byBone[size_t(faces[i].bone)].push_back(i);
    for (int b = 0; b < bones; ++b) {
        if (byBone[size_t(b)].empty()) continue;
        BonePiece piece;
        piece.bone = b;
        std::unordered_map<uint32_t, uint32_t> local;
        const auto corner = [&](uint32_t global) {
            const auto [it, fresh] = local.try_emplace(global, uint32_t(piece.points.size()));
            if (fresh) piece.points.push_back(corners[global]);
            return it->second;
        };
        // Each face's edges, directed; an edge whose opposite is missing is on a rim.
        std::map<std::pair<uint32_t, uint32_t>, int> edges;
        for (uint32_t i : byBone[size_t(b)]) {
            const uint32_t v[3] = { corner(faces[i].a), corner(faces[i].b), corner(faces[i].c) };
            for (uint32_t x : v) piece.indices.push_back(x);
            for (int e = 0; e < 3; ++e) ++edges[{ v[e], v[(e + 1) % 3] }];
        }
        // Rim edges, as the cap must run them: against the face's direction.
        std::multimap<uint32_t, uint32_t> next;
        for (const auto& [edge, n] : edges) {
            const auto opposite = edges.find({ edge.second, edge.first });
            const int missing = n - (opposite == edges.end() ? 0 : opposite->second);
            for (int k = 0; k < missing; ++k) next.insert({ edge.second, edge.first });
        }
        const auto cap = [&piece](const std::vector<uint32_t>& rim, size_t from) {
            if (rim.size() - from < 3) return; // an edge and its way back: nothing to cover
            glm::vec3 middle(0.0f);
            for (size_t k = from; k < rim.size(); ++k) middle += piece.points[rim[k]];
            middle /= float(rim.size() - from);
            const uint32_t hub = uint32_t(piece.points.size());
            piece.points.push_back(middle);
            for (size_t k = from; k < rim.size(); ++k) {
                piece.indices.push_back(rim[k]);
                piece.indices.push_back(k + 1 < rim.size() ? rim[k + 1] : rim[from]);
                piece.indices.push_back(hub);
            }
            ++piece.caps;
        };
        while (!next.empty()) {
            // Walk the rim. Where it comes back to a corner it has passed (two rims that touch in one corner), the
            // round it just made is capped by itself: one cap over both would use the spoke to that corner twice.
            std::vector<uint32_t> rim{ next.begin()->first };
            for (;;) {
                const auto at = next.find(rim.back());
                if (at == next.end()) break; // nothing leads on from here
                const uint32_t to = at->second;
                next.erase(at);
                const auto seen = std::find(rim.begin(), rim.end(), to);
                if (seen == rim.end()) {
                    rim.push_back(to);
                    continue;
                }
                const size_t from = size_t(seen - rim.begin());
                cap(rim, from);
                rim.resize(from + 1);
            }
        }
        // Closed when every edge now has exactly one face each way.
        std::map<std::pair<uint32_t, uint32_t>, int> all;
        for (size_t k = 0; k + 2 < piece.indices.size(); k += 3)
            for (size_t e = 0; e < 3; ++e) ++all[{ piece.indices[k + e], piece.indices[k + (e + 1) % 3] }];
        for (const auto& [edge, n] : all) {
            const auto back = all.find({ edge.second, edge.first });
            if (n != 1 || back == all.end() || back->second != 1) {
                piece.closed = false;
                break;
            }
        }
        out.push_back(std::move(piece));
    }
    return out;
}

std::vector<BonePiece> cutBonePieces(const ModelData& model, const BonePieceOptions& options) {
    if (model.bones.empty()) return {};
    std::vector<glm::vec3> points;
    std::vector<uint32_t> indices;
    std::vector<int> boneOfPoint;
    for (const ModelMesh& mesh : model.meshes) {
        if (!mesh.skinned) continue;
        const uint32_t base = uint32_t(points.size());
        for (const ModelVertex& v : mesh.vertices) {
            points.push_back(v.position);
            int best = 0;
            for (int k = 1; k < 4; ++k)
                if (v.weights[k] > v.weights[best]) best = k;
            boneOfPoint.push_back(int(v.joints[best]));
        }
        for (uint32_t i : mesh.indices) indices.push_back(base + i);
    }
    std::vector<int> parents;
    parents.reserve(model.bones.size());
    for (const ModelBone& b : model.bones) parents.push_back(b.parent);
    return cutBonePieces(points, indices, boneOfPoint, parents, options);
}

void BonePieceColliders::create(RigidWorld& world, const std::vector<BonePiece>& pieces, const glm::mat4& modelToWorld, const std::vector<glm::mat4>& skinMatrices,
                                BonePieceUse use, int mapCells) {
    remove(world);
    for (const BonePiece& piece : pieces) {
        if (piece.bone < 0 || size_t(piece.bone) >= skinMatrices.size() || piece.indices.empty()) continue;
        RigidWorld::BodyDesc d;
        d.shape = RigidWorld::Shape::DistanceMap;
        d.motion = RigidWorld::Motion::Kinematic;
        d.clothOnly = use == BonePieceUse::ClothAndHair;
        if (use == BonePieceUse::Hits) d.collidesWith = 0u; // on a layer, touching nothing: rays find it, nothing is pushed
        if (use == BonePieceUse::ClothAndHair && !piece.closed) continue; // no inside to keep cloth out of
        d.points = piece.points;
        d.indices = piece.indices;
        d.mapCells = mapCells;
        placed(modelToWorld * skinMatrices[size_t(piece.bone)], d.position, d.rotation);
        const RigidWorld::BodyId id = world.add(d);
        if (id == RigidWorld::kNoBody) continue;
        m_bodies.push_back(id);
        m_bones.push_back(piece.bone);
    }
}

void BonePieceColliders::update(RigidWorld& world, const glm::mat4& modelToWorld, const std::vector<glm::mat4>& skinMatrices, float dt) {
    for (size_t i = 0; i < m_bodies.size(); ++i) {
        if (size_t(m_bones[i]) >= skinMatrices.size()) continue;
        glm::vec3 position;
        glm::quat rotation;
        placed(modelToWorld * skinMatrices[size_t(m_bones[i])], position, rotation);
        if (dt > 0.0f) world.moveKinematic(m_bodies[i], position, rotation, dt);
        else world.setTransform(m_bodies[i], position, rotation);
    }
}

void BonePieceColliders::remove(RigidWorld& world) {
    for (const RigidWorld::BodyId id : m_bodies) world.remove(id);
    m_bodies.clear();
    m_bones.clear();
}

int BonePieceColliders::boneOf(RigidWorld::BodyId body) const {
    for (size_t i = 0; i < m_bodies.size(); ++i)
        if (m_bodies[i] == body) return m_bones[i];
    return -1;
}

} // namespace khy
