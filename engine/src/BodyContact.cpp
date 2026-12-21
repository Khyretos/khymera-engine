#include "khy/BodyContact.h"

#include "khy/AnimRig.h"

#include <algorithm>
#include <cmath>
#include <unordered_set>

namespace khy {

namespace {

// One point kept per cell of `spacing`: a detailed model has far more corners than a piece needs to be felt with.
std::vector<glm::vec3> thinned(const std::vector<glm::vec3>& points, float spacing) {
    if (spacing <= 0.0f) return points;
    std::vector<glm::vec3> out;
    std::unordered_set<uint64_t> seen;
    const float inv = 1.0f / spacing;
    for (const glm::vec3& p : points) {
        const auto cell = [&](float v) { return static_cast<uint64_t>(static_cast<int64_t>(std::floor(v * inv)) & 0x1FFFFF); };
        const uint64_t key = cell(p.x) | (cell(p.y) << 21) | (cell(p.z) << 42);
        if (seen.insert(key).second) out.push_back(p);
    }
    return out;
}

} // namespace

BodyContact BodyContact::build(const ModelData& model, const BodyContactOptions& options) {
    BodyContact body;
    const std::vector<BonePiece> cut = cutBonePieces(model, options.cut);
    if (cut.empty()) return body;
    const size_t boneCount = model.bones.size();
    body.m_inverseBind.resize(boneCount);
    body.m_parent.resize(boneCount);
    for (size_t b = 0; b < boneCount; ++b) {
        body.m_inverseBind[b] = model.bones[b].inverseBind;
        body.m_parent[b] = model.bones[b].parent;
    }

    glm::vec3 lo(1e30f), hi(-1e30f);
    for (const BonePiece& piece : cut)
        for (const glm::vec3& p : piece.points) {
            lo = glm::min(lo, p);
            hi = glm::max(hi, p);
        }
    // The mesh's own (bind) space need not be the bones' space: a model made in metres on a skeleton in centimetres
    // has a rest skin matrix that scales by 100. Maps and points stay in the mesh's space; depths are given in the
    // bones' (model) space.
    const float bindHeight = std::max({ hi.x - lo.x, hi.y - lo.y, hi.z - lo.z });
    float restScale = 1.0f;
    {
        const size_t bone = static_cast<size_t>(std::clamp(cut.front().bone, 0, static_cast<int>(boneCount) - 1));
        glm::mat4 rest(1.0f);
        for (int b = static_cast<int>(bone); b >= 0; b = model.bones[static_cast<size_t>(b)].parent) rest = model.bones[static_cast<size_t>(b)].localRest * rest;
        const float scale = glm::length(glm::vec3((rest * model.bones[bone].inverseBind)[0]));
        if (scale > 1e-9f) restScale = scale;
    }
    body.m_height = bindHeight * restScale;
    const float spacing = options.spacing * bindHeight;

    // Bones under a hand or a foot.
    std::vector<uint8_t> finger(boneCount, 0);
    if (!options.fingers)
        for (size_t b = 0; b < boneCount; ++b) {
            const int parent = model.bones[b].parent;
            if (parent < 0 || static_cast<size_t>(parent) >= b) continue;
            const std::string up = canonicalBoneName(model.bones[static_cast<size_t>(parent)].name);
            finger[b] = finger[static_cast<size_t>(parent)] || up == "hand_l" || up == "hand_r" || up == "foot_l" || up == "foot_r";
        }
    body.m_pieceOfBone.assign(boneCount, -1);
    for (const BonePiece& piece : cut) {
        if (piece.bone < 0 || static_cast<size_t>(piece.bone) >= boneCount || piece.indices.empty()) continue;
        if (finger[static_cast<size_t>(piece.bone)]) continue;
        Piece made;
        made.bone = piece.bone;
        made.map = DistanceMap::bake(piece.points, piece.indices, options.mapCells, spacing);
        if (made.map.empty()) continue;
        made.feel = thinned(DistanceMap::shellPoints(piece.points, piece.indices, spacing), spacing);
        made.lo = glm::vec3(1e30f);
        made.hi = glm::vec3(-1e30f);
        for (const glm::vec3& p : made.feel) {
            made.lo = glm::min(made.lo, p);
            made.hi = glm::max(made.hi, p);
        }
        body.m_pieceOfBone[static_cast<size_t>(piece.bone)] = static_cast<int>(body.m_pieces.size());
        body.m_pieces.push_back(std::move(made));
    }
    // A bone without a piece of its own belongs to the nearest parent that has one (parents come before children).
    for (size_t b = 0; b < boneCount; ++b) {
        const int parent = model.bones[b].parent;
        if (body.m_pieceOfBone[b] < 0 && !finger[b] && parent >= 0 && static_cast<size_t>(parent) < b) body.m_pieceOfBone[b] = body.m_pieceOfBone[static_cast<size_t>(parent)];
    }

    // Joined pieces ignore each other: a piece and the piece its bone hangs on.
    const size_t n = body.m_pieces.size();
    body.m_ignore.assign(n * n, 0);
    body.m_allow.assign(n * n, 0.0f);
    auto parentPiece = [&](int piece) {
        int b = model.bones[static_cast<size_t>(body.m_pieces[static_cast<size_t>(piece)].bone)].parent;
        while (b >= 0 && body.m_pieceOfBone[static_cast<size_t>(b)] == piece) b = model.bones[static_cast<size_t>(b)].parent;
        return b >= 0 ? body.m_pieceOfBone[static_cast<size_t>(b)] : -1;
    };
    auto setIgnore = [&](int a, int b) {
        if (a < 0 || b < 0) return;
        body.m_ignore[static_cast<size_t>(a) * n + static_cast<size_t>(b)] = 1;
        body.m_ignore[static_cast<size_t>(b) * n + static_cast<size_t>(a)] = 1;
    };
    for (size_t i = 0; i < n; ++i) {
        const int up = parentPiece(static_cast<int>(i));
        setIgnore(static_cast<int>(i), up);
        // An upper arm hangs on the chest through its shoulder girdle: whether or not the collar bone kept a piece of
        // its own, the arm's top lies in the chest's skin in every pose.
        const std::string name = canonicalBoneName(model.bones[static_cast<size_t>(body.m_pieces[i].bone)].name);
        if (up >= 0 && (name == "upperarm_l" || name == "upperarm_r")) setIgnore(static_cast<int>(i), parentPiece(up));
    }

    // What overlaps in the rest pose is allowed that much.
    const float slack = options.restSlack * bindHeight;
    for (size_t a = 0; a < n; ++a)
        for (size_t b = 0; b < n; ++b) {
            if (a == b || body.m_ignore[a * n + b]) continue;
            float deepest = 0.0f;
            for (const glm::vec3& p : body.m_pieces[a].feel) {
                float d = 0.0f;
                if (body.m_pieces[b].map.sample(p, d) && -d > deepest) deepest = -d;
            }
            body.m_allow[a * n + b] = deepest + slack;
        }
    return body;
}

int BodyContact::pieceIndex(int bone) const {
    return bone >= 0 && static_cast<size_t>(bone) < m_pieceOfBone.size() ? m_pieceOfBone[static_cast<size_t>(bone)] : -1;
}

int BodyContact::pieceBone(int bone) const {
    const int p = pieceIndex(bone);
    return p >= 0 ? m_pieces[static_cast<size_t>(p)].bone : -1;
}

void BodyContact::ignore(int boneA, int boneB) {
    const int a = pieceIndex(boneA), b = pieceIndex(boneB);
    if (a < 0 || b < 0) return;
    const size_t n = m_pieces.size();
    m_ignore[static_cast<size_t>(a) * n + static_cast<size_t>(b)] = m_ignore[static_cast<size_t>(b) * n + static_cast<size_t>(a)] = 1;
}

void BodyContact::contact(int boneA, int boneB) {
    const int a = pieceIndex(boneA), b = pieceIndex(boneB);
    if (a < 0 || b < 0 || a == b) return;
    const size_t n = m_pieces.size();
    m_ignore[static_cast<size_t>(a) * n + static_cast<size_t>(b)] = m_ignore[static_cast<size_t>(b) * n + static_cast<size_t>(a)] = 0;
}

bool BodyContact::ignored(int boneA, int boneB) const {
    const int a = pieceIndex(boneA), b = pieceIndex(boneB);
    if (a < 0 || b < 0 || a == b) return true;
    return m_ignore[static_cast<size_t>(a) * m_pieces.size() + static_cast<size_t>(b)] != 0;
}

BodyContact::Touch BodyContact::deepestOf(const std::vector<glm::mat4>& world, const std::vector<int>& pieces, const std::vector<int>& notIn) const {
    Touch worst;
    const size_t n = m_pieces.size();
    if (n == 0 || world.size() < m_inverseBind.size()) return worst;
    // The pieces left out: those of `notIn`'s bones and of every bone under them.
    std::vector<uint8_t> out(n, 0);
    if (!notIn.empty())
        for (size_t i = 0; i < n; ++i)
            for (int b = m_pieces[i].bone; b >= 0 && !out[i]; b = m_parent[static_cast<size_t>(b)])
                for (const int skip : notIn) out[i] = out[i] || b == skip;
    // Each piece's skin matrix now (bind space to model space) and back.
    std::vector<glm::mat4> skin(n), back(n);
    std::vector<float> scale(n);
    for (size_t i = 0; i < n; ++i) {
        const size_t bone = static_cast<size_t>(m_pieces[i].bone);
        skin[i] = world[bone] * m_inverseBind[bone];
        back[i] = glm::inverse(skin[i]);
        scale[i] = glm::length(glm::vec3(skin[i][0]));
    }
    for (const int a : pieces) {
        if (a < 0 || static_cast<size_t>(a) >= n) continue;
        const Piece& A = m_pieces[static_cast<size_t>(a)];
        for (size_t b = 0; b < n; ++b) {
            if (static_cast<size_t>(a) == b || out[b] || m_ignore[static_cast<size_t>(a) * n + b]) continue;
            const Piece& B = m_pieces[b];
            const glm::mat4 toB = back[b] * skin[static_cast<size_t>(a)];
            // A's box in B's space against B's map: most pairs are nowhere near each other.
            glm::vec3 lo(1e30f), hi(-1e30f);
            for (int c = 0; c < 8; ++c) {
                const glm::vec3 corner(c & 1 ? A.hi.x : A.lo.x, c & 2 ? A.hi.y : A.lo.y, c & 4 ? A.hi.z : A.lo.z);
                const glm::vec3 p = glm::vec3(toB * glm::vec4(corner, 1.0f));
                lo = glm::min(lo, p);
                hi = glm::max(hi, p);
            }
            const glm::vec3 mapLo = B.map.boxMin(), mapHi = B.map.boxMax();
            if (lo.x > mapHi.x || lo.y > mapHi.y || lo.z > mapHi.z || hi.x < mapLo.x || hi.y < mapLo.y || hi.z < mapLo.z) continue;
            const float allow = m_allow[static_cast<size_t>(a) * n + b];
            for (const glm::vec3& point : A.feel) {
                const glm::vec3 p = glm::vec3(toB * glm::vec4(point, 1.0f));
                float d = 0.0f;
                if (!B.map.sample(p, d)) continue;
                const float depth = (-d - allow) * scale[b]; // (the map is in the mesh's units)
                if (depth > worst.depth) {
                    worst.depth = depth;
                    worst.bone = A.bone;
                    worst.inBone = B.bone;
                    worst.point = glm::vec3(skin[b] * glm::vec4(p, 1.0f));
                    const glm::vec3 outHere = glm::mat3(skin[b]) * B.map.wayOut(p);
                    const float len = glm::length(outHere);
                    worst.out = len > 1e-9f ? outHere / len : glm::vec3(0.0f, 0.0f, 1.0f);
                }
            }
        }
    }
    return worst;
}

BodyContact::Touch BodyContact::deepest(const std::vector<glm::mat4>& world, const std::vector<int>& bones, const std::vector<int>& notIn) const {
    // The pieces these bones' faces are in (a finger gave its faces to the hand).
    std::vector<int> pieces;
    for (size_t i = 0; i < m_pieces.size(); ++i) {
        const int own = m_pieces[i].bone;
        for (const int b : bones) {
            if (b < 0) continue;
            if (own == b || pieceIndex(b) == static_cast<int>(i)) {
                pieces.push_back(static_cast<int>(i));
                break;
            }
        }
    }
    return deepestOf(world, pieces, notIn);
}

BodyContact::Touch BodyContact::deepest(const std::vector<glm::mat4>& world) const {
    std::vector<int> pieces(m_pieces.size());
    for (size_t i = 0; i < pieces.size(); ++i) pieces[i] = static_cast<int>(i);
    return deepestOf(world, pieces, {});
}

} // namespace khy
