#include "CloseUp.h"

#include <khy/AnimRig.h>

#include <algorithm>
#include <cctype>
#include <cmath>
#include <limits>
#include <string>

namespace khy_unity {

namespace {

std::string lowerCase(const std::string& s) {
    std::string out = s;
    for (char& c : out) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    return out;
}

int depthOf(const khy::ModelData& m, size_t bone) {
    int depth = 0;
    for (int p = m.bones[bone].parent; p >= 0 && depth <= static_cast<int>(m.bones.size()); p = m.bones[static_cast<size_t>(p)].parent) ++depth;
    return depth;
}

// The rest pose's model-space bone transforms.
std::vector<glm::mat4> restWorld(const khy::ModelData& m) {
    std::vector<glm::mat4> world(m.bones.size());
    for (size_t b = 0; b < m.bones.size(); ++b) {
        const int p = m.bones[b].parent;
        world[b] = p >= 0 && static_cast<size_t>(p) < b ? world[static_cast<size_t>(p)] * m.bones[b].localRest : m.bones[b].localRest;
    }
    return world;
}

// Where the ray from `from` along `dir` leaves the box (0 if it starts outside).
float exitDistance(const glm::vec3& lo, const glm::vec3& hi, const glm::vec3& from, const glm::vec3& dir) {
    float exit = std::numeric_limits<float>::max();
    for (int a = 0; a < 3; ++a) {
        if (from[a] < lo[a] || from[a] > hi[a]) return 0.0f;
        if (std::abs(dir[a]) < 1e-6f) continue;
        exit = std::min(exit, ((dir[a] > 0.0f ? hi[a] : lo[a]) - from[a]) / dir[a]);
    }
    return exit == std::numeric_limits<float>::max() ? 0.0f : std::max(0.0f, exit);
}

} // namespace

int findHeadBone(const khy::ModelData& model) {
    for (size_t b = 0; b < model.bones.size(); ++b)
        if (khy::canonicalBoneName(model.bones[b].name) == "head") return static_cast<int>(b);
    int best = -1, bestDepth = std::numeric_limits<int>::max();
    for (size_t b = 0; b < model.bones.size(); ++b) {
        const std::string n = lowerCase(model.bones[b].name);
        if (n.find("head") == std::string::npos) continue;
        bool notTheHead = false;
        for (const char* word : { "end", "tip", "top", "nub", "fore", "target", "ik", "ctrl" })
            notTheHead = notTheHead || n.find(word) != std::string::npos;
        if (notTheHead) continue;
        if (const int depth = depthOf(model, b); depth < bestDepth) {
            best = static_cast<int>(b);
            bestDepth = depth;
        }
    }
    return best;
}

HeadFrame findHead(const khy::ModelData& model, const std::vector<glm::mat4>& world, const glm::vec3& forward) {
    HeadFrame h;
    const std::vector<glm::mat4> pose = world.size() == model.bones.size() ? world : restWorld(model);
    std::vector<glm::mat4> skin(pose.size());
    for (size_t b = 0; b < pose.size(); ++b) skin[b] = pose[b] * model.bones[b].inverseBind;
    // Which bones are the head: the head bone and every bone under it.
    h.bone = findHeadBone(model);
    std::vector<char> inHead(model.bones.size(), 0);
    if (h.bone >= 0)
        for (size_t b = 0; b < model.bones.size(); ++b)
            for (int p = static_cast<int>(b); p >= 0 && static_cast<size_t>(p) < model.bones.size(); p = model.bones[static_cast<size_t>(p)].parent)
                if (p == h.bone) {
                    inHead[b] = 1;
                    break;
                }
    // Every vertex as drawn; the head's own box on the side.
    std::vector<glm::vec3> points;
    glm::vec3 lo(std::numeric_limits<float>::max()), hi(-std::numeric_limits<float>::max());
    glm::vec3 headLo = lo, headHi = hi, skullLo = lo, skullHi = hi, headSum(0.0f), skullSum(0.0f);
    int headCount = 0, skullCount = 0;
    for (const khy::ModelMesh& mesh : model.meshes)
        for (const khy::ModelVertex& v : mesh.vertices) {
            glm::vec3 p = v.position;
            int strongest = -1;
            if (mesh.skinned && !skin.empty()) {
                glm::vec4 q(0.0f);
                float most = 0.0f;
                for (int k = 0; k < 4; ++k) {
                    if (v.weights[k] <= 0.0f || v.joints[k] >= skin.size()) continue;
                    q += v.weights[k] * (skin[v.joints[k]] * glm::vec4(v.position, 1.0f));
                    if (v.weights[k] > most) {
                        most = v.weights[k];
                        strongest = static_cast<int>(v.joints[k]);
                    }
                }
                if (strongest >= 0) p = glm::vec3(q);
            }
            lo = glm::min(lo, p);
            hi = glm::max(hi, p);
            points.push_back(p);
            if (strongest >= 0 && inHead[static_cast<size_t>(strongest)]) {
                headLo = glm::min(headLo, p);
                headHi = glm::max(headHi, p);
                headSum += p;
                ++headCount;
                if (strongest == h.bone) {
                    skullLo = glm::min(skullLo, p);
                    skullHi = glm::max(skullHi, p);
                    skullSum += p;
                    ++skullCount;
                }
            }
        }
    if (points.empty()) return h;
    h.valid = true;
    h.bodyMin = lo;
    h.bodyMax = hi;
    const float body = glm::length(hi - lo);
    if (skullCount >= kMinSkullVertices) {
        // The skull itself: an elephant's ears and trunk hang on bones under
        // the head and made its "head" 5.7 m across on a 6.3 m animal (137c r2).
        h.centre = 0.5f * (skullLo + skullHi);
        h.size = glm::length(skullHi - skullLo);
    } else if (headCount > 0) {
        h.centre = 0.5f * (headLo + headHi);
        h.size = glm::length(headHi - headLo);
    } else if (h.bone >= 0) {
        h.centre = glm::vec3(pose[static_cast<size_t>(h.bone)][3]);
        h.size = 0.2f * body;
    } else {
        // No head bone: the top front of the animal.
        glm::vec3 fwd(forward.x, 0.0f, forward.z);
        fwd = glm::length(fwd) > 1e-4f ? glm::normalize(fwd) : glm::vec3(0.0f, 0.0f, 1.0f);
        const float midY = 0.5f * (lo.y + hi.y);
        float front = -std::numeric_limits<float>::max();
        for (const glm::vec3& p : points)
            if (p.y >= midY) front = std::max(front, glm::dot(p, fwd));
        const float reach = 0.2f * std::max(hi.x - lo.x, hi.z - lo.z);
        glm::vec3 sum(0.0f);
        float n = 0.0f;
        for (const glm::vec3& p : points)
            if (p.y >= midY && glm::dot(p, fwd) >= front - reach) {
                sum += p;
                n += 1.0f;
            }
        h.centre = n > 0.0f ? sum / n : 0.5f * (lo + hi);
        h.size = 0.25f * body;
    }
    // Never most of the animal: a close-up, not the whole beast from afar.
    const float longest = std::max({ hi.x - lo.x, hi.y - lo.y, hi.z - lo.z });
    h.size = std::max(std::min(h.size, kMaxHeadShare * longest), kMinHeadSize);
    if (h.bone >= 0) h.inBone = glm::vec3(glm::inverse(pose[static_cast<size_t>(h.bone)]) * glm::vec4(h.centre, 1.0f));
    // Where the face looks (137c r3: the camera came round to the side or the
    // back): from the head bone's joint at the neck through the middle of the
    // skull's vertices, the snout side; else from the middle of the body to
    // the head; else the animal's facing.
    auto flat = [&](const glm::vec3& v, glm::vec3& out) {
        const glm::vec3 f(v.x, 0.0f, v.z);
        if (glm::length(f) <= kMinFacingShare * h.size) return false;
        out = glm::normalize(f);
        return true;
    };
    glm::vec3 fwd(forward.x, 0.0f, forward.z);
    h.facing = glm::length(fwd) > 1e-4f ? glm::normalize(fwd) : glm::vec3(0.0f, 0.0f, 1.0f);
    const bool snout = h.bone >= 0 && (skullCount >= kMinSkullVertices || headCount > 0) &&
                       flat((skullCount >= kMinSkullVertices ? skullSum / static_cast<float>(skullCount) : headSum / static_cast<float>(headCount)) -
                                glm::vec3(pose[static_cast<size_t>(h.bone)][3]),
                            h.facing);
    if (!snout) flat(h.centre - 0.5f * (lo + hi), h.facing);
    return h;
}

float closeUpDistance(const HeadFrame& head, const glm::vec3& back) {
    if (!head.valid) return 1.0f;
    const glm::vec3 dir = glm::length(back) > 1e-6f ? glm::normalize(back) : glm::vec3(0.0f, 0.0f, 1.0f);
    // Out of the animal: where the line leaves its box, plus a margin.
    const float outside = exitDistance(head.bodyMin, head.bodyMax, head.centre, dir) + 0.15f * head.size + 0.05f;
    // The head framed with room round it (the 45 degree view is 0.83 times the distance high).
    const float framed = kFraming * head.size;
    return std::max(outside, framed);
}

glm::vec3 closeUpBack(const HeadFrame& head, float side, float pitch) {
    // The face's facing, turned `side` round the up axis, then raised.
    const float yaw = std::atan2(head.facing.x, head.facing.z) + side;
    return glm::vec3(std::cos(pitch) * std::sin(yaw), -std::sin(pitch), std::cos(pitch) * std::cos(yaw));
}

PanelRoom roomBesidePanel(const HeadFrame& head, float distance, float share, float tanHalfWide) {
    PanelRoom room;
    room.distance = distance;
    share = std::clamp(share, 0.0f, 0.8f);
    if (share <= 0.0f || tanHalfWide <= 0.0f) return room;
    // The head in the free part's middle: half the panel's share to the left of the view's.
    const float free = 1.0f - share;
    room.distance = std::max(distance, head.size / (kHeadInFreeWidth * free * 2.0f * tanHalfWide));
    room.aimRight = 0.5f * share * 2.0f * room.distance * tanHalfWide;
    return room;
}

} // namespace khy_unity
