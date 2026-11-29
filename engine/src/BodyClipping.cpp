#include "khy/BodyClipping.h"

#include "khy/AnimRig.h"
#include "khy/Hitboxes.h"

#include <algorithm>
#include <cmath>

namespace khy {

namespace {

float pointSegmentDistance(const glm::vec3& p, const glm::vec3& tip) {
    const float len2 = glm::dot(tip, tip);
    const float t = len2 > 1e-12f ? std::clamp(glm::dot(p, tip) / len2, 0.0f, 1.0f) : 0.0f;
    return glm::length(p - tip * t);
}

// How far apart two bones are in the skeleton, counting only bones that have capsules (a twist bone between the
// upper arm and the forearm does not make them strangers).
int hops(const std::vector<int>& parent, int a, int b) {
    std::vector<int> up;
    for (int x = a; x >= 0; x = parent[size_t(x)]) up.push_back(x);
    int steps = 0;
    for (int y = b; y >= 0; y = parent[size_t(y)], ++steps) {
        const auto it = std::find(up.begin(), up.end(), y);
        if (it != up.end()) return steps + int(it - up.begin());
    }
    return 1 << 20;
}

// Fingers and toes: they touch each other and the palm all the time (a fist, a grip), so they get no capsule, as
// Unreal's physics assets leave them out. The hand and the foot keep theirs.
bool smallPart(const std::string& name) {
    const std::string c = canonicalBoneName(name);
    for (const char* part : { "thumb", "index", "middle", "ring", "pinky", "ball" })
        if (c.rfind(part, 0) == 0) return true;
    return false;
}

} // namespace

void capsuleIn(const BodyCapsule& c, const std::vector<glm::mat4>& bones, glm::vec3& from, glm::vec3& to, float& radius) {
    const glm::mat4& m = bones[size_t(c.bone)];
    from = glm::vec3(m[3]);
    to = glm::vec3(m * glm::vec4(c.tip, 1.0f));
    // Bones in a model made in centimetres carry a scale: the radius scales with them (the largest axis).
    const float scale = std::max({ glm::length(glm::vec3(m[0])), glm::length(glm::vec3(m[1])), glm::length(glm::vec3(m[2])) });
    radius = c.radius * scale;
}

BodyCapsules measureBodyCapsules(const ModelData& model, int minVertices) {
    BodyCapsules out;
    const size_t n = model.bones.size();
    if (n == 0) return out;
    // Each skinned vertex in the space of the bone that moves it most.
    std::vector<std::vector<glm::vec3>> own(n);
    for (const ModelMesh& mesh : model.meshes) {
        if (!mesh.skinned) continue;
        for (const ModelVertex& v : mesh.vertices) {
            int best = 0;
            for (int k = 1; k < 4; ++k)
                if (v.weights[k] > v.weights[best]) best = k;
            const unsigned bone = v.joints[best];
            if (v.weights[best] <= 0.0f || bone >= n) continue;
            own[bone].push_back(glm::vec3(model.bones[bone].inverseBind * glm::vec4(v.position, 1.0f)));
        }
    }
    // The rest pose in model space, for the allowed overlap.
    std::vector<glm::mat4> rest(n);
    for (size_t b = 0; b < n; ++b) {
        const int p = model.bones[b].parent;
        rest[b] = p >= 0 && size_t(p) < b ? rest[size_t(p)] * model.bones[b].localRest : model.bones[b].localRest;
    }
    std::vector<int> capsuleOf(n, -1);
    for (size_t b = 0; b < n; ++b) {
        if (int(own[b].size()) < minVertices || smallPart(model.bones[b].name)) continue;
        // The segment runs to the child that leads on (the one with the most vertices under it, ties: the farthest).
        glm::vec3 tip(0.0f);
        size_t bestCount = 0;
        float bestLen = 0.0f;
        for (size_t c = b + 1; c < n; ++c) {
            if (model.bones[c].parent != int(b)) continue;
            const glm::vec3 t(model.bones[c].localRest[3]);
            const size_t count = own[c].size();
            const float len = glm::length(t);
            if (len < 1e-6f) continue;
            if (count > bestCount || (count == bestCount && len > bestLen)) {
                tip = t;
                bestCount = count;
                bestLen = len;
            }
        }
        if (bestLen <= 0.0f) {
            // An end bone (a hand without fingers measured, the head, a foot): along its own vertices, from the
            // bone to where they end.
            glm::vec3 mid(0.0f);
            for (const glm::vec3& p : own[b]) mid += p;
            mid /= float(own[b].size());
            const float midLen = glm::length(mid);
            if (midLen < 1e-6f) continue;
            const glm::vec3 dir = mid / midLen;
            float reach = 0.0f;
            for (const glm::vec3& p : own[b]) reach = std::max(reach, glm::dot(p, dir));
            tip = dir * reach;
        }
        // The radius: the distance most of its vertices lie within (the 60th of 100), so a stray far vertex (a
        // cloth flap, a weight-painting slip) doesn't swell it.
        std::vector<float> d;
        d.reserve(own[b].size());
        for (const glm::vec3& p : own[b]) d.push_back(pointSegmentDistance(p, tip));
        const size_t at = d.size() * 6 / 10;
        std::nth_element(d.begin(), d.begin() + std::ptrdiff_t(at), d.end());
        BodyCapsule c;
        c.bone = int(b);
        c.radius = d[at];
        // An end capsule stops a radius short of its tip, so the tip of a hand is where the hand ends.
        if (bestLen <= 0.0f) c.tip = tip * std::max(0.0f, 1.0f - c.radius / std::max(glm::length(tip), 1e-6f));
        else c.tip = tip;
        if (c.radius <= 0.0f) continue;
        capsuleOf[b] = int(out.capsules.size());
        out.capsules.push_back(c);
    }
    const size_t m = out.capsules.size();
    out.parentCapsule.assign(m, -1);
    for (size_t i = 0; i < m; ++i)
        for (int p = model.bones[size_t(out.capsules[i].bone)].parent; p >= 0; p = model.bones[size_t(p)].parent)
            if (capsuleOf[size_t(p)] >= 0) {
                out.parentCapsule[i] = capsuleOf[size_t(p)];
                break;
            }
    out.restDepth.assign(m * m, 0.0f);
    out.checked.assign(m * m, 0);
    for (size_t i = 0; i < m; ++i)
        for (size_t j = i + 1; j < m; ++j) {
            // Neighbours (a forearm and its upper arm, the upper arm and the chest it hangs from when the
            // collarbone has no skin of its own) always touch: they never count. Two steps apart (a forearm and the
            // chest) does: an arm folded into the body is the clipping wanted, and what touches at rest is allowed.
            if (hops(out.parentCapsule, int(i), int(j)) <= 1) continue;
            out.checked[i * m + j] = 1;
            glm::vec3 a0, a1, b0, b1, c1, c2;
            float ra, rb;
            capsuleIn(out.capsules[i], rest, a0, a1, ra);
            capsuleIn(out.capsules[j], rest, b0, b1, rb);
            const float dist = std::sqrt(closestSegmentPoints(a0, a1, b0, b1, c1, c2));
            out.restDepth[i * m + j] = ra + rb > 0.0f ? std::max(0.0f, ra + rb - dist) / (ra + rb) : 0.0f;
        }
    return out;
}

std::vector<BodyClip> findBodyClipping(const BodyCapsules& body, const std::vector<glm::mat4>& bones, float minShare) {
    std::vector<BodyClip> out;
    const size_t m = body.size();
    std::vector<glm::vec3> from(m), to(m);
    std::vector<float> radius(m, 0.0f);
    std::vector<bool> have(m, false);
    for (size_t i = 0; i < m; ++i) {
        if (size_t(body.capsules[i].bone) >= bones.size()) continue;
        capsuleIn(body.capsules[i], bones, from[i], to[i], radius[i]);
        have[i] = true;
    }
    for (size_t i = 0; i < m; ++i)
        for (size_t j = i + 1; j < m; ++j) {
            if (!have[i] || !have[j] || !body.checked[i * m + j]) continue;
            glm::vec3 c1, c2;
            const float dist = std::sqrt(closestSegmentPoints(from[i], to[i], from[j], to[j], c1, c2));
            const float depth = (radius[i] + radius[j]) * (1.0f - body.restDepth[i * m + j]) - dist;
            const float thinner = std::min(radius[i], radius[j]);
            if (depth <= 0.0f || thinner <= 0.0f || depth < minShare * thinner) continue;
            BodyClip c;
            c.a = body.capsules[i].bone;
            c.b = body.capsules[j].bone;
            c.depth = depth;
            c.share = depth / thinner;
            c.at = (c1 + c2) * 0.5f;
            out.push_back(c);
        }
    std::sort(out.begin(), out.end(), [](const BodyClip& x, const BodyClip& y) { return x.depth > y.depth; });
    return out;
}

} // namespace khy
