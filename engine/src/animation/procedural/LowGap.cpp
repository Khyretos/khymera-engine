// Low gaps: see khy/LowGap.h.
#include "khy/LowGap.h"

#include "khy/ProceduralAnim.h"

#include <glm/gtc/quaternion.hpp>

#include <algorithm>
#include <cmath>
#include <string>
#include <utility>
#include <vector>

namespace khy {

namespace {

glm::quat rotationOf(const glm::mat4& m) {
    glm::mat3 r(m);
    for (int c = 0; c < 3; ++c) {
        const float len = glm::length(r[c]);
        if (len > 1e-6f) r[c] /= len;
    }
    return glm::normalize(glm::quat_cast(r));
}

glm::vec3 level(const glm::vec3& v) { return glm::vec3(v.x, 0.0f, v.z); }

// The bones of the duck, by canonical name: spine_01.. in order, neck_01/02, the head.
struct DuckBones {
    std::vector<int> spine, neck;
    int head = -1;
};

DuckBones duckBones(const ModelData& rig) {
    DuckBones b;
    for (size_t i = 0; i < rig.bones.size(); ++i) {
        const std::string c = canonicalBoneName(rig.bones[i].name);
        const int at = static_cast<int>(i);
        if (c.rfind("spine_0", 0) == 0) b.spine.push_back(at);
        else if (c == "neck_01" || c == "neck_02") b.neck.push_back(at);
        else if (c == "head") b.head = at;
    }
    return b;
}

// Turns bone `b` of `pose` by `q` (an axis in model space), keeping `world` current.
void turnBone(const ModelData& rig, Pose& pose, std::vector<glm::mat4>& world, int b, const glm::quat& q) {
    const int parent = rig.bones[static_cast<size_t>(b)].parent;
    const glm::quat P = parent >= 0 ? rotationOf(world[static_cast<size_t>(parent)]) : glm::quat(1.0f, 0.0f, 0.0f, 0.0f);
    pose[static_cast<size_t>(b)].r = glm::normalize(glm::inverse(P) * q * P * pose[static_cast<size_t>(b)].r);
    updateModelBelow(rig, pose, b, world);
}

} // namespace

LowGapProbe probeLowGap(const RigidWorld& world, const glm::vec3& feet, const glm::vec3& aheadIn, const LowGapSettings& s,
                        const std::function<bool(RigidWorld::BodyId, RigidWorld::Motion)>& accept) {
    LowGapProbe p;
    glm::vec3 ahead = level(aheadIn);
    ahead = glm::length(ahead) > 1e-4f ? glm::normalize(ahead) : glm::vec3(0.0f, 0.0f, 1.0f);
    const auto ray = [&](const glm::vec3& from, const glm::vec3& dir, float len) {
        return accept ? world.raycast(from, dir, len, accept) : world.raycast(from, dir, len);
    };
    // Kees's four forward rays: which parts of the body would meet something on the way in.
    for (int i = 0; i < 4; ++i) {
        const RigidWorld::RayHit h = ray(feet + glm::vec3(0.0f, s.rayAt[i] * s.height, 0.0f), ahead, s.reach);
        p.hit[i] = h.hit;
        p.hitDistance[i] = h.hit ? h.distance : 0.0f;
    }
    // The room: up over the feet, 0.45 m and `reach` ahead, and just under the front edge of what a
    // forward ray met (the roof of a hole whose edge is between those). The up rays start 0.3 m over the
    // floor; one ahead counts only where the body could go (a low ray to it is clear): a point inside a
    // wall or a plinth reads the inside of its top as a roof.
    float at[3 + 4] = { 0.0f, 0.45f, s.reach };
    int n = 3;
    for (int i = 0; i < 4; ++i)
        if (p.hit[i]) at[n++] = p.hitDistance[i] + 0.08f;
    const glm::vec3 low = feet + glm::vec3(0.0f, 0.3f, 0.0f);
    for (int i = 0; i < n; ++i) {
        const float d = at[i];
        if (d > 0.0f && ray(low, ahead, d + 0.3f).hit) continue;
        const RigidWorld::RayHit h = ray(low + ahead * d, glm::vec3(0.0f, 1.0f, 0.0f), 2.0f);
        // KD 2026-12-07 (town grass, town-grass-try/): land under a floor that pokes up through it is met from below,
        // from behind (its top faces up, the way the ray goes): ground the floor covers, not a roof. Before, the ray
        // read it as one and the player squatted wherever terrain lay under the town's floor. A real roof is met from
        // in front (its underside faces down).
        if (!h.hit || h.backFace || h.normal.y >= -0.3f) continue;
        if (d > 0.0f) {
            // G115 (CB cloud run 2026-11-28, a C4 hole with the wall above fallen into it as a heap): an up ray that
            // starts inside a piece of the heap met that piece from within, "a roof 0.30 m over the floor", and the
            // body crawled into the heap. Met from inside: a block in the way, no roof.
            if (h.distance < 0.05f) continue;
            // CB fire escape (PC check 10 Dec, round 3b: 6 short crouch drops walking toward a guardrail): a bar is not
            // a roof. A roof covers ground: the same height is met again kSpan nearer or further along the way. A rail
            // 5 cm thick, 0.47 m over the landing, is met at one point only.
            constexpr float kSpan = 0.2f, kSame = 0.15f;
            bool spans = false;
            for (const float o : { kSpan, -kSpan }) {
                if (d + o <= 0.0f) continue;
                const RigidWorld::RayHit nHere = ray(low + ahead * (d + o), glm::vec3(0.0f, 1.0f, 0.0f), 2.0f);
                if (nHere.hit && !nHere.backFace && nHere.normal.y < -0.3f && std::abs(nHere.distance - h.distance) < kSame) { spans = true; break; }
            }
            if (!spans) { // something tall over the hole (a thin wall): met going forward just above its underside
                const RigidWorld::RayHit w = ray(glm::vec3(feet.x, h.point.y + 0.25f, feet.z), ahead, d + 0.02f);
                spans = w.hit && w.distance > d - 0.4f;
            }
            if (!spans) continue;
            // The room is over the floor there, not over the feet: down from just under the roof to what is under
            // it. On a heap 0.47 m high under a lintel at 1.75 m that is 1.28 m (a crouch over the heap), not 1.75.
            // CB fire escape (PC check 10 Dec, 7 crouch drops a climb): near the top of a flight the point ahead was over
            // the open side beside it, under the next flight's steps, with nothing to stand on for metres: that is a
            // drop, not a way in under a roof. Only a point with a floor at most kDrop under the feet counts.
            constexpr float kDrop = 0.5f;
            const RigidWorld::RayHit floor = ray(h.point - glm::vec3(0.0f, 0.02f, 0.0f), glm::vec3(0.0f, -1.0f, 0.0f), h.distance + 0.3f + kDrop);
            if (!floor.hit) continue;
            const float floorY = std::max(floor.point.y, feet.y);
            p.room = std::min(p.room, h.point.y - floorY);
            continue;
        }
        p.room = std::min(p.room, h.distance + 0.3f);
    }
    return p;
}

LowGapPosture choosePosture(float room, const LowGapSettings& s, bool crouchToggle) {
    if (s.prone && room < std::min(s.proneRoom, s.crouchRoom)) return LowGapPosture::Prone;
    if (room < s.crouchRoom) return LowGapPosture::Crawl;
    if (room < s.duckRoom || crouchToggle) return LowGapPosture::Crouch;
    if (room < s.standRoom) return LowGapPosture::Duck;
    return LowGapPosture::Stand;
}

float postureCapsule(LowGapPosture p, float room, const LowGapSettings& s) {
    const float step = std::max(0.01f, s.capsuleStep);
    const float fit = std::floor((room - s.margin) / step) * step; // rounded down: never taller than the room
    switch (p) {
        case LowGapPosture::Stand: return s.height;
        case LowGapPosture::Duck: return std::clamp(fit, s.duckRoom - s.margin, s.height);
        case LowGapPosture::Crouch: return std::clamp(fit, s.crouchRoom - s.margin, s.crouchCapsule);
        case LowGapPosture::Crawl: return s.crawlCapsule;
        case LowGapPosture::Prone: return s.proneCapsule;
    }
    return s.height;
}

std::vector<SettingRef> lowGapSettingRefs(LowGapSettings& s, const std::string& prefix) {
    std::vector<SettingRef> refs;
    const auto add = [&](const char* name, float* value) {
        SettingRef r;
        r.key = prefix + name;
        r.number = value;
        refs.push_back(std::move(r));
    };
    add("height", &s.height);
    add("margin", &s.margin);
    add("reach", &s.reach);
    add("rayHead", &s.rayAt[0]);
    add("rayTorso", &s.rayAt[1]);
    add("rayHips", &s.rayAt[2]);
    add("rayKnees", &s.rayAt[3]);
    add("standRoom", &s.standRoom);
    add("duckRoom", &s.duckRoom);
    add("crouchRoom", &s.crouchRoom);
    add("crouchCapsule", &s.crouchCapsule);
    add("crawlCapsule", &s.crawlCapsule);
    add("capsuleStep", &s.capsuleStep);
    add("proneRoom", &s.proneRoom);       // G120 part 2: flat on the belly
    add("proneCapsule", &s.proneCapsule);
    add("proneRadius", &s.proneRadius);
    return refs;
}

float postureWalkSpeed(int posture, float crouchSpeed, float crawlSpeed, float crawlShare) {
    if (posture == 2) return crawlSpeed;
    return crouchSpeed + (crawlSpeed - crouchSpeed) * std::clamp(crawlShare, 0.0f, 1.0f);
}

float postureWalkSpeed(int posture, float crouchSpeed, float crawlSpeed, float crawlShare, float proneSpeed, float proneShare) {
    if (posture == 3) return proneSpeed;
    if (posture == 2) return crawlSpeed + (proneSpeed - crawlSpeed) * std::clamp(proneShare, 0.0f, 1.0f);
    return postureWalkSpeed(posture, crouchSpeed, crawlSpeed, crawlShare);
}

float postureRadius(LowGapPosture p, float standing, const LowGapSettings& s) {
    return p == LowGapPosture::Prone ? std::min(standing, s.proneRadius) : standing;
}

bool lowGapPasses(float room, const LowGapSettings& s) {
    return room >= (s.prone ? s.proneCapsule : s.crawlCapsule) + s.margin - 1e-4f;
}

float duckHead(const ModelData& rig, Pose& pose, float maxHeadY, float weight, float maxBend) {
    weight = std::clamp(weight, 0.0f, 1.0f);
    if (weight <= 0.0f || !std::isfinite(maxHeadY) || pose.size() != rig.bones.size()) return 0.0f;
    const DuckBones b = duckBones(rig);
    if (b.spine.empty() || b.head < 0) return 0.0f;
    const float target = maxHeadY;
    const Pose start = pose;
    std::vector<glm::mat4> world = poseToModel(rig, start);
    if (world[static_cast<size_t>(b.head)][3].y <= target) return 0.0f; // the clip's head already fits
    const glm::vec3 U(0.0f, 1.0f, 0.0f);
    glm::vec3 F = level(modelForward(rig));
    F = glm::length(F) > 1e-4f ? glm::normalize(F) : glm::vec3(0.0f, 0.0f, 1.0f);
    const glm::vec3 axis = glm::normalize(glm::cross(U, F)); // turns up toward forward: a bow
    // Bend `a` degrees: 75 % through the spine, 25 % in the neck; the head turned back up by most of
    // it, so the face looks ahead under the roof (an arch, not a nod to the floor).
    const auto bend = [&](float a, Pose& out, std::vector<glm::mat4>& w) {
        out = start;
        w = poseToModel(rig, out);
        const float spineEach = glm::radians(a * 0.75f) / static_cast<float>(b.spine.size());
        for (const int s : b.spine) turnBone(rig, out, w, s, glm::angleAxis(spineEach, axis));
        const float neck = glm::radians(a * 0.25f);
        if (!b.neck.empty()) {
            const float each = neck / static_cast<float>(b.neck.size());
            for (const int nb : b.neck) turnBone(rig, out, w, nb, glm::angleAxis(each, axis));
        }
        turnBone(rig, out, w, b.head, glm::angleAxis(-glm::radians(a) * 0.6f, axis));
    };
    // The least bend that brings the head under the target (bisection: the head drops as the bend grows).
    Pose trial;
    std::vector<glm::mat4> w;
    float lo = 0.0f, hi = std::clamp(maxBend, 0.0f, 85.0f);
    bend(hi, trial, w);
    if (w[static_cast<size_t>(b.head)][3].y > target) lo = hi; // the most it bends: as low as it goes
    else
        for (int it = 0; it < 14; ++it) {
            const float mid = 0.5f * (lo + hi);
            bend(mid, trial, w);
            (w[static_cast<size_t>(b.head)][3].y > target ? lo : hi) = mid;
        }
    const float used = hi * weight;
    bend(used, pose, w);
    return used;
}

float duckHead(const ModelData& rig, std::vector<glm::mat4>& modelBones, float maxHeadY, float weight, float maxBend) {
    if (weight <= 0.0f || modelBones.size() != rig.bones.size()) return 0.0f;
    Pose pose = poseFromModel(rig, modelBones);
    const float used = duckHead(rig, pose, maxHeadY, weight, maxBend);
    if (used > 0.0f) modelBones = poseToModel(rig, pose);
    return used;
}

} // namespace khy
