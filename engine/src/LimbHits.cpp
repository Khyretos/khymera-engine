// Limb hits checked by the host (G811, khy/LimbHits.h).
// Learned from (textbook): Ericson 2005, "Real-Time Collision Detection" (Morgan Kaufmann), 5.1.5 closest point on a
// triangle and 5.3.6 ray against triangle (Moller-Trumbore). Ideas only, no code taken.
#include "khy/LimbHits.h"

#include <glm/gtc/quaternion.hpp>

#include <algorithm>
#include <cmath>
#include <limits>

namespace khy {

namespace {

glm::mat4 boneMatrix(const std::vector<glm::mat4>& skin, int bone) {
    return bone >= 0 && static_cast<size_t>(bone) < skin.size() ? skin[static_cast<size_t>(bone)] : glm::mat4(1.0f);
}

// A matrix as place, turn and size (no shear: skin and model matrices are made of these).
struct Parts {
    glm::vec3 place{0.0f}, size{1.0f};
    glm::quat turn{1.0f, 0.0f, 0.0f, 0.0f};
};

Parts split(const glm::mat4& m) {
    Parts p;
    p.place = glm::vec3(m[3]);
    glm::mat3 r(m);
    for (int c = 0; c < 3; ++c) {
        p.size[c] = glm::length(r[c]);
        if (p.size[c] > 1e-12f) r[c] /= p.size[c];
    }
    if (glm::determinant(r) < 0.0f) { // a mirror: keep it in the size, so the turn is a turn
        p.size.x = -p.size.x;
        r[0] = -r[0];
    }
    p.turn = glm::normalize(glm::quat_cast(r));
    return p;
}

glm::mat4 join(const Parts& p) {
    glm::mat4 m = glm::mat4_cast(p.turn);
    for (int c = 0; c < 3; ++c) m[c] *= p.size[c];
    m[3] = glm::vec4(p.place, 1.0f);
    return m;
}


glm::vec3 closestOnTriangle(const glm::vec3& p, const glm::vec3& a, const glm::vec3& b, const glm::vec3& c) {
    const glm::vec3 ab = b - a, ac = c - a, ap = p - a;
    const float d1 = glm::dot(ab, ap), d2 = glm::dot(ac, ap);
    if (d1 <= 0.0f && d2 <= 0.0f) return a;
    const glm::vec3 bp = p - b;
    const float d3 = glm::dot(ab, bp), d4 = glm::dot(ac, bp);
    if (d3 >= 0.0f && d4 <= d3) return b;
    const float vc = d1 * d4 - d3 * d2;
    if (vc <= 0.0f && d1 >= 0.0f && d3 <= 0.0f) return a + ab * (d1 / (d1 - d3));
    const glm::vec3 cp = p - c;
    const float d5 = glm::dot(ab, cp), d6 = glm::dot(ac, cp);
    if (d6 >= 0.0f && d5 <= d6) return c;
    const float vb = d5 * d2 - d1 * d6;
    if (vb <= 0.0f && d2 >= 0.0f && d6 <= 0.0f) return a + ac * (d2 / (d2 - d6));
    const float va = d3 * d6 - d5 * d4;
    if (va <= 0.0f && (d4 - d3) >= 0.0f && (d5 - d6) >= 0.0f) return b + (c - b) * ((d4 - d3) / ((d4 - d3) + (d5 - d6)));
    const float denom = 1.0f / (va + vb + vc);
    return a + ab * (vb * denom) + ac * (vc * denom);
}

float segmentDistance(const glm::vec3& p, const glm::vec3& a, const glm::vec3& b) {
    const glm::vec3 ab = b - a;
    const float len2 = glm::dot(ab, ab);
    const float t = len2 > 1e-12f ? std::clamp(glm::dot(p - a, ab) / len2, 0.0f, 1.0f) : 0.0f;
    return glm::length(p - (a + ab * t));
}

// True when m only turns, moves and sizes the same way along every axis (its axes square to each other and equally long):
// then the nearest point is the same in the piece's own space.
bool keepsShape(const glm::mat4& m) {
    const glm::vec3 x(m[0]), y(m[1]), z(m[2]);
    const float lx = glm::length(x), ly = glm::length(y), lz = glm::length(z);
    if (!(lx > 1e-6f)) return false;
    const float tol = 1e-3f * lx;
    return std::abs(ly - lx) < tol && std::abs(lz - lx) < tol && std::abs(glm::dot(x, y)) < tol * lx && std::abs(glm::dot(y, z)) < tol * lx &&
           std::abs(glm::dot(x, z)) < tol * lx;
}

} // namespace

glm::mat4 blendPoseMatrix(const glm::mat4& a, const glm::mat4& b, float t) {
    if (t <= 0.0f) return a;
    if (t >= 1.0f) return b;
    const Parts pa = split(a), pb = split(b);
    Parts out;
    out.place = glm::mix(pa.place, pb.place, t);
    out.size = glm::mix(pa.size, pb.size, t);
    out.turn = glm::slerp(pa.turn, glm::dot(pa.turn, pb.turn) < 0.0f ? -pb.turn : pb.turn, t);
    return join(out);
}

LimbPoseHistory::LimbPoseHistory(size_t ticks) : m_frames(std::max<size_t>(2, ticks)) {}

void LimbPoseHistory::record(uint32_t tick, const glm::mat4& modelToWorld, const std::vector<glm::mat4>& skin) {
    if (m_any && tick <= m_newest) return;
    Frame& f = m_frames[tick % m_frames.size()];
    f.tick = tick;
    f.used = true;
    f.model = modelToWorld;
    f.skin = skin;
    m_newest = tick;
    m_any = true;
}

const LimbPoseHistory::Frame* LimbPoseHistory::frame(uint32_t tick) const {
    const Frame& f = m_frames[tick % m_frames.size()];
    return f.used && f.tick == tick ? &f : nullptr;
}

bool LimbPoseHistory::has(float tick) const {
    if (!m_any || !(tick >= 0.0f) || tick > static_cast<float>(m_newest)) return false;
    const uint32_t lo = static_cast<uint32_t>(std::floor(tick));
    const float t = tick - static_cast<float>(lo);
    return frame(lo) && (t <= 0.0f || frame(lo + 1));
}

bool LimbPoseHistory::poseAt(float tick, glm::mat4& modelToWorld, std::vector<glm::mat4>& skin) const {
    if (!has(tick)) return false;
    const uint32_t lo = static_cast<uint32_t>(std::floor(tick));
    const float t = tick - static_cast<float>(lo);
    const Frame* a = frame(lo);
    const Frame* b = t > 0.0f ? frame(lo + 1) : a;
    modelToWorld = blendPoseMatrix(a->model, b->model, t);
    skin.resize(a->skin.size());
    for (size_t i = 0; i < skin.size(); ++i) skin[i] = i < b->skin.size() ? blendPoseMatrix(a->skin[i], b->skin[i], t) : a->skin[i];
    return true;
}

glm::vec3 limbPointInWorld(const BonePiece& piece, const glm::vec3& rest, const glm::mat4& modelToWorld, const std::vector<glm::mat4>& skin) {
    return glm::vec3(modelToWorld * boneMatrix(skin, piece.bone) * glm::vec4(rest, 1.0f));
}

float limbSkinDistance(const BonePiece& piece, const glm::vec3& rest) {
    float best = std::numeric_limits<float>::max();
    for (size_t k = 0; k + 2 < piece.indices.size(); k += 3) {
        const glm::vec3& a = piece.points[piece.indices[k]];
        const glm::vec3& b = piece.points[piece.indices[k + 1]];
        const glm::vec3& c = piece.points[piece.indices[k + 2]];
        best = std::min(best, glm::length(rest - closestOnTriangle(rest, a, b, c)));
    }
    return best;
}

LimbSkinPoint nearestOnLimb(const BonePiece& piece, const glm::mat4& modelToWorld, const std::vector<glm::mat4>& skin, const glm::vec3& point) {
    LimbSkinPoint out;
    const glm::mat4 m = modelToWorld * boneMatrix(skin, piece.bone);
    float best = std::numeric_limits<float>::max();
    if (keepsShape(m)) {
        // A turn, a place and one size keep which point is nearest: find it in the piece's own space, nothing posed.
        const glm::mat4 back = glm::inverse(m);
        const glm::vec3 q(back * glm::vec4(point, 1.0f));
        for (size_t k = 0; k + 2 < piece.indices.size(); k += 3) {
            const glm::vec3 c = closestOnTriangle(q, piece.points[piece.indices[k]], piece.points[piece.indices[k + 1]], piece.points[piece.indices[k + 2]]);
            const glm::vec3 d = q - c;
            const float d2 = glm::dot(d, d);
            if (d2 < best) {
                best = d2;
                out.rest = c;
                out.found = true;
            }
        }
        if (!out.found) return out;
        out.world = glm::vec3(m * glm::vec4(out.rest, 1.0f));
        out.distance = glm::length(point - out.world);
        return out;
    }
    std::vector<glm::vec3> posed(piece.points.size());
    for (size_t i = 0; i < posed.size(); ++i) posed[i] = glm::vec3(m * glm::vec4(piece.points[i], 1.0f));
    for (size_t k = 0; k + 2 < piece.indices.size(); k += 3) {
        const glm::vec3 c = closestOnTriangle(point, posed[piece.indices[k]], posed[piece.indices[k + 1]], posed[piece.indices[k + 2]]);
        const float d = glm::length(point - c);
        if (d < best) {
            best = d;
            out.world = c;
            out.found = true;
        }
    }
    if (!out.found) return out;
    out.distance = best;
    out.rest = glm::vec3(glm::inverse(m) * glm::vec4(out.world, 1.0f));
    return out;
}

LimbHit findLimbHit(const std::vector<BonePiece>& pieces, const glm::mat4& modelToWorld, const std::vector<glm::mat4>& skin, const glm::vec3& from,
                    const glm::vec3& dir, float reach) {
    LimbHit out;
    const float len = glm::length(dir);
    if (len < 1e-9f || !(reach > 0.0f)) return out;
    const glm::vec3 d = dir / len;
    float best = reach;
    for (size_t p = 0; p < pieces.size(); ++p) {
        const BonePiece& piece = pieces[p];
        const glm::mat4 m = modelToWorld * boneMatrix(skin, piece.bone);
        std::vector<glm::vec3> posed(piece.points.size());
        for (size_t i = 0; i < posed.size(); ++i) posed[i] = glm::vec3(m * glm::vec4(piece.points[i], 1.0f));
        for (size_t k = 0; k + 2 < piece.indices.size(); k += 3) {
            const uint32_t i0 = piece.indices[k], i1 = piece.indices[k + 1], i2 = piece.indices[k + 2];
            const glm::vec3 a = posed[i0], e1 = posed[i1] - a, e2 = posed[i2] - a;
            const glm::vec3 q = glm::cross(d, e2);
            const float det = glm::dot(e1, q);
            if (std::abs(det) < 1e-14f) continue;
            const glm::vec3 s = from - a;
            const float u = glm::dot(s, q) / det;
            if (u < 0.0f || u > 1.0f) continue;
            const glm::vec3 r = glm::cross(s, e1);
            const float v = glm::dot(d, r) / det;
            if (v < 0.0f || u + v > 1.0f) continue;
            const float t = glm::dot(e2, r) / det;
            if (t < 0.0f || t >= best) continue;
            best = t;
            out.piece = static_cast<int>(p);
            out.bone = piece.bone;
            out.distance = t;
            out.world = from + d * t;
            // the same place on the rest triangle: the spot on the skin, whatever the pose
            const glm::vec3& ra = piece.points[i0];
            out.rest = ra + (piece.points[i1] - ra) * u + (piece.points[i2] - ra) * v;
            glm::vec3 n = glm::cross(e1, e2);
            const float nl = glm::length(n);
            n = nl > 0.0f ? n / nl : glm::vec3(0.0f);
            out.normal = glm::dot(n, d) > 0.0f ? -n : n; // facing the blow
        }
    }
    return out;
}

LimbHitVerdict judgeLimbHit(const LimbHitClaim& claim, const std::vector<BonePiece>& pieces, const LimbPoseHistory& history, const LimbHitRules& rules,
                            const LimbBlow* blow) {
    LimbHitVerdict v;
    if (claim.piece >= pieces.size()) {
        v.why = "no such piece";
        return v;
    }
    glm::mat4 model(1.0f);
    std::vector<glm::mat4> skin;
    if (!history.poseAt(claim.tick, model, skin)) {
        v.why = "tick not kept";
        return v;
    }
    const BonePiece& piece = pieces[claim.piece];
    v.skinOff = limbSkinDistance(piece, claim.rest);
    v.world = limbPointInWorld(piece, claim.rest, model, skin);
    v.seenOff = glm::length(v.world - claim.seen);
    if (blow) v.blowOff = std::max(0.0f, segmentDistance(v.world, blow->a, blow->b) - blow->radius);
    if (v.skinOff > rules.onSkin) v.why = "not on the piece's skin";
    else if (v.seenOff > rules.seenOff) v.why = "away from where it was seen";
    else if (blow && v.blowOff > rules.blowSlack) v.why = "away from the blow";
    else v.ok = true;
    return v;
}

} // namespace khy
