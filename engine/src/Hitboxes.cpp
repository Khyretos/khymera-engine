// Credit: see khy/Hitboxes.h.
#include "khy/Hitboxes.h"

#include "khy/Index.h"

#include <algorithm>
#include <cctype>
#include <cmath>

namespace khy {

namespace {

bool contains(const std::string& s, const char* part) {
    std::string l = s;
    std::transform(l.begin(), l.end(), l.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    return l.find(part) != std::string::npos;
}

BodyZone zoneOf(const std::string& body) {
    if (contains(body, "head")) return BodyZone::Head;
    if (contains(body, "arm")) return BodyZone::Arm;
    if (contains(body, "thigh") || contains(body, "calf") || contains(body, "leg")) return BodyZone::Leg;
    if (contains(body, "tail")) return BodyZone::Tail;
    return BodyZone::Body;
}

glm::vec3 toBone(const glm::mat4& bone, const glm::vec3& p) { return glm::vec3(glm::inverse(bone) * glm::vec4(p, 1.0f)); }

bool validBone(int b, const std::vector<glm::mat4>& pose) { return b >= 0 && b < static_cast<int>(pose.size()); }

float instanceScale(const glm::mat4& m) {
    // A uniform scale is what radii can follow; take the mean of the axes.
    return (glm::length(glm::vec3(m[0])) + glm::length(glm::vec3(m[1])) + glm::length(glm::vec3(m[2]))) / 3.0f;
}

} // namespace

const char* toString(BodyZone z) {
    switch (z) {
    case BodyZone::Body: return "body";
    case BodyZone::Head: return "head";
    case BodyZone::Arm: return "arm";
    case BodyZone::Leg: return "leg";
    case BodyZone::Tail: return "tail";
    case BodyZone::Weak: return "weak spot";
    }
    return "?";
}

int HitboxSet::find(const std::string& name) const {
    for (size_t i = 0; i < capsules.size(); ++i)
        if (capsules[i].name == name) return static_cast<int>(i);
    return -1;
}

HitboxSet hitboxesFromBodyShape(const BodyShape& body) {
    HitboxSet set;
    for (const BodyShape::Part& p : body.parts()) {
        BoneCapsule c;
        c.name = bodyPartName(p.part);
        c.bone = p.bone;
        c.a = p.a;
        c.b = p.b;
        c.radius = p.radius;
        switch (p.part) {
        case BodyPart::Head:
        case BodyPart::Neck: c.zone = BodyZone::Head; break;
        case BodyPart::ThighL:
        case BodyPart::ThighR:
        case BodyPart::CalfL:
        case BodyPart::CalfR: c.zone = BodyZone::Leg; break;
        default: c.zone = isArmPart(p.part, true) || isArmPart(p.part, false) ? BodyZone::Arm : BodyZone::Body; break;
        }
        set.capsules.push_back(c);
    }
    return set;
}

HitboxSet hitboxesFromRagdoll(const ModelData& model, const std::vector<glm::mat4>& boneModel, const RagdollDesc& ragdoll) {
    HitboxSet set;
    for (const RagdollBody& body : ragdoll.bodies) {
        if (body.bones.empty()) continue;
        const float radius = std::max(body.halfExtents.x, body.halfExtents.z);
        const BodyZone zone = zoneOf(body.name);
        if (zone == BodyZone::Tail && body.bones.size() > 1) {
            // One capsule per tail bone: bone i to bone i+1, the last one as long as the one before.
            std::vector<int> chain;
            for (const std::string& name : body.bones)
                if (const int b = findRagdollBone(model, name); validBone(b, boneModel)) chain.push_back(b);
            for (size_t i = 0; chain.size() >= 2 && i < chain.size(); ++i) {
                const glm::vec3 p = glm::vec3(boneModel[static_cast<size_t>(chain[i])][3]);
                const glm::vec3 q = i + 1 < chain.size() ? glm::vec3(boneModel[static_cast<size_t>(chain[i + 1])][3])
                                                         : p + (p - glm::vec3(boneModel[static_cast<size_t>(chain[i - 1])][3]));
                BoneCapsule c;
                c.name = body.name + "_" + std::to_string(i + 1);
                c.bone = chain[i];
                c.a = toBone(boneModel[static_cast<size_t>(c.bone)], p);
                c.b = toBone(boneModel[static_cast<size_t>(c.bone)], q);
                c.radius = radius;
                c.zone = zone;
                set.capsules.push_back(c);
            }
            continue;
        }
        const int bone = findRagdollBone(model, body.bones.front());
        if (!validBone(bone, boneModel)) continue;
        // The box's local Y is its length; the capsule's caps end where the box does.
        const glm::vec3 center(body.transform[3]);
        const glm::vec3 axis = glm::normalize(glm::vec3(body.transform[1]));
        const float half = std::max(0.0f, body.halfExtents.y - radius);
        BoneCapsule c;
        c.name = body.name;
        c.bone = bone;
        c.a = toBone(boneModel[static_cast<size_t>(bone)], center - axis * half);
        c.b = toBone(boneModel[static_cast<size_t>(bone)], center + axis * half);
        c.radius = radius;
        c.zone = zone;
        set.capsules.push_back(c);
    }
    return set;
}

void placeHitboxes(const HitboxSet& set, const glm::mat4& instance, const std::vector<glm::mat4>& boneModel, std::vector<HurtBox>& out) {
    out.clear();
    const float scale = instanceScale(instance);
    for (size_t i = 0; i < set.capsules.size(); ++i) {
        const BoneCapsule& c = set.capsules[i];
        if (c.off || !validBone(c.bone, boneModel)) continue;
        const glm::mat4 m = instance * boneModel[static_cast<size_t>(c.bone)];
        HurtBox h;
        h.shape = { glm::vec3(m * glm::vec4(c.a, 1.0f)), glm::vec3(m * glm::vec4(c.b, 1.0f)), c.radius * scale };
        h.zone = c.zone;
        h.part = static_cast<int>(i);
        h.bone = c.bone;
        h.damageScale = c.damageScale;
        h.poiseScale = c.poiseScale;
        h.stunScale = c.stunScale;
        out.push_back(h);
    }
}

void applyZoneScales(HitboxSet& set, const ZoneScales& scales) {
    for (BoneCapsule& c : set.capsules) {
        const size_t z = std::min<size_t>(static_cast<size_t>(c.zone), 5);
        c.damageScale = scales.damage[z];
        c.poiseScale = scales.poise[z];
        c.stunScale = scales.stun[z];
    }
}

StrikeVolume boneVolume(int bone, const std::vector<glm::mat4>& boneModel, const glm::vec3& modelA, const glm::vec3& modelB, float radius,
                        std::string name) {
    StrikeVolume v;
    v.name = std::move(name);
    v.radius = radius;
    if (!validBone(bone, boneModel)) return v;
    v.bone = bone;
    v.a = toBone(boneModel[static_cast<size_t>(bone)], modelA);
    v.b = toBone(boneModel[static_cast<size_t>(bone)], modelB);
    return v;
}

StrikeVolume limbEndVolume(const ModelData& model, const std::vector<glm::mat4>& boneModel, const std::string& name, const std::string& parent,
                           const std::string& bone, float radius, float extend) {
    const int b = findRagdollBone(model, bone), p = findRagdollBone(model, parent);
    if (!validBone(b, boneModel) || !validBone(p, boneModel)) {
        StrikeVolume v;
        v.name = name;
        v.radius = radius;
        return v;
    }
    const glm::vec3 end(boneModel[static_cast<size_t>(b)][3]), start(boneModel[static_cast<size_t>(p)][3]);
    return boneVolume(b, boneModel, end, end + (end - start) * extend, radius, name);
}

Capsule placeStrike(const StrikeVolume& v, const glm::mat4& instance, const std::vector<glm::mat4>& boneModel) {
    if (!validBone(v.bone, boneModel)) return {};
    const glm::mat4 m = instance * boneModel[static_cast<size_t>(v.bone)];
    return { glm::vec3(m * glm::vec4(v.a, 1.0f)), glm::vec3(m * glm::vec4(v.b, 1.0f)), v.radius * instanceScale(instance) };
}

float closestSegmentPoints(const glm::vec3& p1, const glm::vec3& q1, const glm::vec3& p2, const glm::vec3& q2, glm::vec3& c1, glm::vec3& c2) {
    constexpr float kEps = 1e-12f;
    const glm::vec3 d1 = q1 - p1, d2 = q2 - p2, r = p1 - p2;
    const float a = glm::dot(d1, d1), e = glm::dot(d2, d2), f = glm::dot(d2, r);
    float s = 0.0f, t = 0.0f;
    if (a <= kEps && e <= kEps) {
        // Both are points.
    } else if (a <= kEps) {
        t = std::clamp(f / e, 0.0f, 1.0f);
    } else {
        const float c = glm::dot(d1, r);
        if (e <= kEps) {
            s = std::clamp(-c / a, 0.0f, 1.0f);
        } else {
            const float b = glm::dot(d1, d2), denom = a * e - b * b;
            s = denom > kEps ? std::clamp((b * f - c * e) / denom, 0.0f, 1.0f) : 0.0f; // parallel: any s works
            t = (b * s + f) / e;
            if (t < 0.0f) {
                t = 0.0f;
                s = std::clamp(-c / a, 0.0f, 1.0f);
            } else if (t > 1.0f) {
                t = 1.0f;
                s = std::clamp((b - c) / a, 0.0f, 1.0f);
            }
        }
    }
    c1 = p1 + d1 * s;
    c2 = p2 + d2 * t;
    const glm::vec3 d = c1 - c2;
    return glm::dot(d, d);
}

float capsuleGap(const Capsule& x, const Capsule& y, glm::vec3* contact) {
    glm::vec3 cx, cy;
    const float d = std::sqrt(closestSegmentPoints(x.a, x.b, y.a, y.b, cx, cy));
    if (contact) {
        // Halfway between the two surfaces along the line of centres.
        const glm::vec3 dir = d > 1e-6f ? (cy - cx) / d : glm::vec3(0.0f);
        *contact = (cx + dir * x.radius + cy - dir * y.radius) * 0.5f;
    }
    return d - x.radius - y.radius;
}

int sweepSteps(const Capsule& from, const Capsule& to, float targetRadius, int maxSteps) {
    const float travel = std::max(glm::length(to.a - from.a), glm::length(to.b - from.b));
    // Between two tests neither end may move more than the two radii: then
    // the strike's path between the tests stays within reach of a test.
    const float gap = std::max(1e-4f, to.radius + targetRadius);
    const int n = static_cast<int>(std::ceil(travel / gap));
    return std::clamp(n, 1, std::max(1, maxSteps));
}

SweepHit sweepCapsule(const Capsule& from, const Capsule& to, const Capsule& target, int maxSteps) {
    SweepHit r;
    const int n = sweepSteps(from, to, target.radius, maxSteps);
    for (int i = 1; i <= n; ++i) {
        const float t = static_cast<float>(i) / static_cast<float>(n);
        const Capsule c{ from.a + (to.a - from.a) * t, from.b + (to.b - from.b) * t, from.radius + (to.radius - from.radius) * t };
        if (capsuleGap(c, target, &r.point) <= 0.0f) {
            r.hit = true;
            r.when = t;
            return r;
        }
    }
    return r;
}

void boundCapsules(const Capsule* caps, size_t n, glm::vec3& center, float& radius) {
    if (n == 0) {
        center = glm::vec3(0.0f);
        radius = 0.0f;
        return;
    }
    glm::vec3 lo(caps[0].a), hi(caps[0].a);
    for (size_t i = 0; i < n; ++i) {
        lo = glm::min(lo, glm::min(caps[i].a, caps[i].b) - glm::vec3(caps[i].radius));
        hi = glm::max(hi, glm::max(caps[i].a, caps[i].b) + glm::vec3(caps[i].radius));
    }
    center = (lo + hi) * 0.5f;
    radius = glm::length(hi - lo) * 0.5f;
}

StrikeTiming strikeTiming(const AnimationSet& anims, int clip, const ModelData& model, const std::vector<int>& bones, const glm::vec3& forward,
                          float share) {
    StrikeTiming r;
    if (clip < 0 || clip >= static_cast<int>(anims.clipCount()) || bones.empty() || glm::dot(forward, forward) < 1e-8f) return r;
    const float duration = anims.duration(clip);
    if (duration <= 0.0f) return r;
    const glm::vec3 fwd = glm::normalize(forward);
    // The clip's own frames (30 a second is what the loader bakes), at least 16 samples.
    const int n = std::max(16, static_cast<int>(std::ceil(duration * 30.0f)) + 1);
    std::vector<std::vector<float>> along(bones.size(), std::vector<float>(static_cast<size_t>(n)));
    Pose pose;
    for (int i = 0; i < n; ++i) {
        anims.sample(clip, duration * static_cast<float>(i) / static_cast<float>(n - 1), false, pose);
        const std::vector<glm::mat4> world = poseToModel(model, pose);
        for (size_t b = 0; b < bones.size(); ++b) {
            const int bone = bones[b];
            along[b][static_cast<size_t>(i)] = bone >= 0 && bone < static_cast<int>(world.size()) ? glm::dot(glm::vec3(world[static_cast<size_t>(bone)][3]), fwd) : 0.0f;
        }
    }
    // The bone that travels furthest forward from where it starts is the one that strikes.
    size_t best = 0;
    float bestReach = -1.0f;
    for (size_t b = 0; b < bones.size(); ++b) {
        if (bones[b] < 0) continue;
        const float reach = *std::max_element(along[b].begin(), along[b].end()) - along[b].front();
        if (reach > bestReach) {
            bestReach = reach;
            best = b;
        }
    }
    if (bestReach <= 1e-4f) return r;
    const std::vector<float>& a = along[best];
    const int peak = static_cast<int>(std::max_element(a.begin(), a.end()) - a.begin());
    const float lo = *std::min_element(a.begin(), a.end()), hi = a[static_cast<size_t>(peak)];
    const float threshold = hi - (hi - lo) * (1.0f - std::clamp(share, 0.0f, 1.0f));
    int from = peak, to = peak;
    while (from > 0 && a[static_cast<size_t>(from - 1)] >= threshold) --from;
    while (to + 1 < n && a[toIndex(to + 1)] >= threshold) ++to;
    // A fist held out after the punch isn't still punching: the window
    // ends half the extension's length after the peak at the latest, but
    // lasts 0.1 s past it at least (a snap jab is out in one frame).
    const int minAfter = std::max(1, static_cast<int>(std::ceil(0.1f * static_cast<float>(n - 1) / duration)));
    to = std::min(to, peak + std::max((peak - from + 1) / 2, minAfter));
    const float last = static_cast<float>(n - 1);
    r.found = true;
    r.from = static_cast<float>(from) / last;
    r.peak = static_cast<float>(peak) / last;
    r.to = static_cast<float>(to) / last;
    r.reach = bestReach;
    r.bone = bones[best];
    return r;
}

} // namespace khy
