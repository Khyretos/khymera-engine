// Credit: original (two-bone IK is the law of cosines on two limb lengths; no source needed).
#include "khy/Parse.h"
#include "khy/AnimRig.h"
#include "khy/Index.h"

#include "khy/DevTools.h"

#include <glm/gtc/matrix_transform.hpp>

#include <algorithm>
#include <array>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <cctype>
#include <cmath>
#include <string>
#include <unordered_map>
#include <vector>

namespace khy {

namespace {

// Rotation of a transform that may carry (uniform) scale.
glm::quat rotationOf(const glm::mat4& m) {
    glm::mat3 r(m);
    for (int i = 0; i < 3; ++i) {
        const float len = glm::length(r[i]);
        if (len > 1e-8f) r[i] /= len;
    }
    return glm::normalize(glm::quat_cast(r));
}

glm::vec3 positionOf(const glm::mat4& m) { return glm::vec3(m[3]); }

glm::mat4 compose(const BoneTRS& b) {
    return glm::translate(glm::mat4(1.0f), b.t) * glm::mat4_cast(b.r) * glm::scale(glm::mat4(1.0f), b.s);
}

// Shortest rotation taking direction `from` onto `to`.
glm::quat rotationBetween(glm::vec3 from, glm::vec3 to) {
    const float lf = glm::length(from), lt = glm::length(to);
    if (lf < 1e-8f || lt < 1e-8f) return glm::quat(1, 0, 0, 0);
    from /= lf;
    to /= lt;
    const float d = glm::clamp(glm::dot(from, to), -1.0f, 1.0f);
    if (d < -0.99999f) {
        glm::vec3 axis = glm::cross(glm::vec3(1, 0, 0), from);
        if (glm::length(axis) < 1e-4f) axis = glm::cross(glm::vec3(0, 1, 0), from);
        return glm::angleAxis(glm::pi<float>(), glm::normalize(axis));
    }
    // The half-way quaternion: exact for small turns too. (acos of a dot
    // near 1 loses them: a cut-off at 0.99999 left a two-bone chain up to
    // a quarter of a degree short, 3 mm at the end of a leg.)
    const glm::vec3 c = glm::cross(from, to);
    return glm::normalize(glm::quat(1.0f + d, c.x, c.y, c.z));
}

// Turns bone `b` by the model-space rotation `worldDelta`, keeping the
// pose local (the change is re-expressed in the bone's own space).
void rotateInModel(Pose& pose, int b, const glm::quat& boneWorld, const glm::quat& worldDelta) {
    pose[static_cast<size_t>(b)].r = glm::normalize(pose[static_cast<size_t>(b)].r * (glm::inverse(boneWorld) * worldDelta * boneWorld));
}

float acosClamped(float x) { return std::acos(glm::clamp(x, -1.0f, 1.0f)); }

} // namespace

namespace {

// The one loop behind poseToModel and updateModelBelow: every bone's
// model-space transform from its parent's (parents come before their
// children), for all bones (root < 0) or only `root` and the bones below
// it. One function for both, so both give the same bits.
void modelFromPose(const ModelData& model, const Pose& pose, int root, std::vector<glm::mat4>& world) {
    const size_t n = std::min(model.bones.size(), pose.size());
    if (world.size() < model.bones.size()) world.resize(model.bones.size());
    // Which bones are below `root`: a bit each, for skeletons of up to 512
    // bones; a bigger one recomputes everything after `root` (the bones
    // that aren't below it come out the same, just not for free).
    constexpr size_t kMaxMarked = 512;
    std::array<uint64_t, kMaxMarked / 64> below{};
    const bool all = root < 0 || n > kMaxMarked;
    const size_t first = root < 0 ? 0 : static_cast<size_t>(root);
    for (size_t b = first; b < n; ++b) {
        const int p = model.bones[b].parent;
        if (!all) {
            if (b != first) {
                if (p < root) continue;
                const size_t pi = static_cast<size_t>(p);
                if (((below[pi >> 6] >> (pi & 63)) & 1u) == 0) continue;
            }
            below[b >> 6] |= uint64_t{ 1 } << (b & 63);
        }
        world[b] = p >= 0 ? world[static_cast<size_t>(p)] * compose(pose[b]) : compose(pose[b]);
    }
}

} // namespace

std::vector<glm::mat4> poseToModel(const ModelData& model, const Pose& pose) {
    std::vector<glm::mat4> world(model.bones.size());
    modelFromPose(model, pose, -1, world);
    return world;
}

void updateModelBelow(const ModelData& model, const Pose& pose, int bone, std::vector<glm::mat4>& world) {
    if (bone >= static_cast<int>(model.bones.size())) return;
    // KHY_SKELETON_BRANCHES=0: every bone every time, as before PF2b (an
    // A/B check: the poses must come out the same to the bit).
    static const bool branches = [] {
        const char* v = dev::env("KHY_SKELETON_BRANCHES");
        return !(v && v[0] == '0');
    }();
    modelFromPose(model, pose, branches ? bone : -1, world);
}

// ---------------------------------------------------------------------
// Two-bone IK

TwoBoneChain findChain(const ModelData& model, const std::string& upper, const std::string& lower, const std::string& end) {
    auto find = [&](const std::string& name) {
        const std::string want = canonicalBoneName(name);
        for (size_t i = 0; i < model.bones.size(); ++i)
            if (canonicalBoneName(model.bones[i].name) == want) return static_cast<int>(i);
        return -1;
    };
    return { find(upper), find(lower), find(end) };
}

void solveTwoBone(const ModelData& model, Pose& pose, const TwoBoneChain& chain, const glm::vec3& targetIn, const glm::vec3& pole,
                  float weight) {
    if (!chain.valid() || weight <= 0.0f) return;
    std::vector<glm::mat4> world = poseToModel(model, pose);
    solveTwoBone(model, pose, chain, targetIn, pole, weight, world);
}

void solveTwoBone(const ModelData& model, Pose& pose, const TwoBoneChain& chain, const glm::vec3& targetIn, const glm::vec3& pole, float weight,
                  std::vector<glm::mat4>& world) {
    if (!chain.valid() || weight <= 0.0f) return;
    const glm::vec3 a = positionOf(world[static_cast<size_t>(chain.upper)]);
    const glm::vec3 b = positionOf(world[static_cast<size_t>(chain.lower)]);
    const glm::vec3 c = positionOf(world[static_cast<size_t>(chain.end)]);
    const glm::vec3 t = glm::mix(c, targetIn, glm::clamp(weight, 0.0f, 1.0f));
    const float lab = glm::length(b - a), lcb = glm::length(c - b);
    if (lab < 1e-5f || lcb < 1e-5f) return;
    const float eps = 1e-3f;
    const float lat = glm::clamp(glm::length(t - a), eps, lab + lcb - eps);

    // 1. Bend: set the knee angle so the chain's reach is |t - a|,
    //    bending in the plane of the chain and the pole.
    const float acAb0 = acosClamped(glm::dot(glm::normalize(c - a), glm::normalize(b - a)));
    const float baBc0 = acosClamped(glm::dot(glm::normalize(a - b), glm::normalize(c - b)));
    const float acAb1 = acosClamped((lcb * lcb - lab * lab - lat * lat) / (-2.0f * lab * lat));
    const float baBc1 = acosClamped((lat * lat - lab * lab - lcb * lcb) / (-2.0f * lab * lcb));
    glm::vec3 axis = glm::cross(c - a, pole - a);
    if (glm::length(axis) < 1e-6f) axis = glm::cross(c - a, b - a);
    if (glm::length(axis) > 1e-6f) {
        axis = glm::normalize(axis);
        // Positive angles bend toward the pole side.
        const glm::quat upperWorld = rotationOf(world[static_cast<size_t>(chain.upper)]);
        const glm::quat lowerWorld = rotationOf(world[static_cast<size_t>(chain.lower)]);
        rotateInModel(pose, chain.upper, upperWorld, glm::angleAxis(acAb1 - acAb0, axis));
        rotateInModel(pose, chain.lower, lowerWorld, glm::angleAxis(baBc1 - baBc0, axis));
    }

    // 2. Swing the whole chain so its end points at the target.
    updateModelBelow(model, pose, chain.upper, world);
    const glm::vec3 c2 = positionOf(world[static_cast<size_t>(chain.end)]);
    rotateInModel(pose, chain.upper, rotationOf(world[static_cast<size_t>(chain.upper)]), rotationBetween(c2 - a, t - a));
    updateModelBelow(model, pose, chain.upper, world);
}

// ---------------------------------------------------------------------
// A person's arm

namespace {

// Rotation taking the orthonormal pair (a, b) onto (A, B) (b, B are made
// perpendicular to a, A first).
glm::quat frameTurn(const glm::vec3& a, const glm::vec3& b, const glm::vec3& A, const glm::vec3& B) {
    auto frame = [](glm::vec3 x, glm::vec3 y) {
        x = glm::normalize(x);
        y = glm::normalize(y - x * glm::dot(x, y));
        return glm::mat3(x, y, glm::cross(x, y));
    };
    return glm::normalize(glm::quat_cast(frame(A, B) * glm::transpose(frame(a, b))));
}

// `v` without its part along unit `n`, normalised; false when nothing is left.
bool across(const glm::vec3& v, const glm::vec3& n, glm::vec3& out) {
    const glm::vec3 p = v - n * glm::dot(v, n);
    const float l = glm::length(p);
    if (l < 1e-4f) return false;
    out = p / l;
    return true;
}

// q = twist * swing, twist about unit `axis`; returns the twist's signed angle.
float splitTwist(const glm::quat& q, const glm::vec3& axis, glm::quat& swing) {
    const glm::vec3 v(q.x, q.y, q.z);
    const glm::vec3 p = axis * glm::dot(v, axis);
    glm::quat twist(q.w, p.x, p.y, p.z);
    const float l = glm::length(twist);
    twist = l < 1e-6f ? glm::quat(1, 0, 0, 0) : twist / l;
    swing = glm::inverse(twist) * q;
    float angle = 2.0f * std::atan2(glm::dot(glm::vec3(twist.x, twist.y, twist.z), axis), twist.w);
    if (angle > glm::pi<float>()) angle -= glm::two_pi<float>();
    if (angle < -glm::pi<float>()) angle += glm::two_pi<float>();
    return angle;
}

} // namespace

HumanArm makeHumanArm(const ModelData& model, const TwoBoneChain& chain, const TwoBoneChain& other) {
    HumanArm arm;
    if (!chain.valid()) return arm;
    arm.chain = chain;
    arm.otherShoulder = other.valid() ? other.upper : -1;
    arm.forward = modelForward(model);
    if (const int parent = model.bones[static_cast<size_t>(chain.upper)].parent; parent >= 0) {
        const std::string n = canonicalBoneName(model.bones[static_cast<size_t>(parent)].name);
        if (n.find("clavicle") != std::string::npos || n.find("shoulder") != std::string::npos) arm.clavicle = parent;
    }
    std::vector<glm::mat4> world(model.bones.size());
    for (size_t b = 0; b < model.bones.size(); ++b)
        world[b] = model.bones[b].parent >= 0 ? world[static_cast<size_t>(model.bones[b].parent)] * model.bones[b].localRest : model.bones[b].localRest;
    const glm::vec3 up(0, 1, 0), leftDir = glm::cross(up, arm.forward);
    const glm::vec3 s = positionOf(world[static_cast<size_t>(chain.upper)]), e = positionOf(world[static_cast<size_t>(chain.lower)]), h = positionOf(world[static_cast<size_t>(chain.end)]);
    arm.left = arm.otherShoulder >= 0 ? glm::dot(s - positionOf(world[static_cast<size_t>(arm.otherShoulder)]), leftDir) > 0.0f : glm::dot(s, leftDir) > 0.0f;
    // The elbow's hinge: bending turns the forearm toward the front, so
    // the axis is the bone's direction crossed with forward (at rest a
    // person's arms hang or stretch out sideways: the axis is well defined).
    auto local = [&](int bone, const glm::vec3& dir, glm::vec3& axis, glm::vec3& hinge) {
        const glm::quat inv = glm::inverse(rotationOf(world[static_cast<size_t>(bone)]));
        glm::vec3 hw = glm::cross(glm::normalize(dir), arm.forward);
        if (glm::length(hw) < 1e-4f) hw = glm::cross(glm::normalize(dir), up);
        axis = glm::normalize(inv * dir);
        hinge = glm::normalize(inv * glm::normalize(hw));
    };
    local(chain.upper, e - s, arm.upperAxis, arm.upperHinge);
    local(chain.lower, h - e, arm.lowerAxis, arm.lowerHinge);
    arm.handRest = glm::normalize(glm::quat_cast(glm::mat3(model.bones[static_cast<size_t>(chain.end)].localRest)));
    return arm;
}

namespace {

// The shoulder's range on the circle round the body: the direction a hand is in (phi, 0 ahead, +90 out, +-180 behind) kept inside lo..hi.
// A plain clamp sends a hand that passes behind the shoulder (phi through 180) from `hi` to `lo` in one step, 200 degrees at once:
// the climb up over an edge, the hands holding while the shoulders go past them, turned the upper arm 135 degrees in a frame and
// flicked the forearm (task 45). In the forbidden arc the range closes smoothly instead: it holds the limit it was nearest for the
// first and last sixth of the arc, and swings from one to the other over the rest, so the arm follows the hand at a bounded speed.
float foldIntoRange(float phi, float lo, float hi) {
    constexpr float kPi = 3.14159265358979f;
    if (phi >= lo && phi <= hi) return phi;
    const float arc = 2.0f * kPi - (hi - lo); // the forbidden part of the circle
    if (arc < 1e-3f) return glm::clamp(phi, lo, hi);
    const float t = (phi > hi ? phi - hi : phi + 2.0f * kPi - hi) / arc; // 0 at hi, 1 at lo (round the back)
    const float k = glm::clamp((t - 1.0f / 6.0f) / (4.0f / 6.0f), 0.0f, 1.0f);
    return glm::mix(hi, lo, k * k * (3.0f - 2.0f * k));
}

// Steps 1 and 2 of solveHumanArm: where the hand can go and where the
// elbow goes, from the posed bones. `outDir`/`fwd`: the chest's frame.
struct ArmPlan {
    bool ok = false;
    glm::vec3 S{0.0f}, E{0.0f}, H{0.0f}, e{0.0f};
    glm::quat girdle{1, 0, 0, 0}; // model-space turn of the clavicle (S is where the shoulder is after it)
    bool limited = false;
};
ArmPlan planHumanArm(const std::vector<glm::mat4>& world, const HumanArm& arm, const ArmGoal& goal, const ArmLimits& limits) {
    ArmPlan p;
    const TwoBoneChain& c = arm.chain;
    glm::vec3 S = positionOf(world[static_cast<size_t>(c.upper)]);
    const glm::vec3 handNow = positionOf(world[static_cast<size_t>(c.end)]);
    const float w = glm::clamp(goal.weight, 0.0f, 1.0f);
    const float lab = glm::length(positionOf(world[static_cast<size_t>(c.lower)]) - S), lcb = glm::length(handNow - positionOf(world[static_cast<size_t>(c.lower)]));
    if (lab < 1e-5f || lcb < 1e-5f) return p;

    // The chest's frame: out along the shoulders' line (a turned torso
    // turns it), up, forward.
    const glm::vec3 up(0, 1, 0);
    glm::vec3 outDir;
    if (arm.otherShoulder < 0 || !across(S - positionOf(world[static_cast<size_t>(arm.otherShoulder)]), up, outDir)) {
        const glm::vec3 leftDir = glm::normalize(glm::cross(up, arm.forward));
        outDir = arm.left ? leftDir : -leftDir;
    }
    // Left = cross(up, forward), so forward = cross(left, up) = cross(up, right).
    const glm::vec3 fwd = arm.left ? glm::cross(outDir, up) : glm::cross(up, outDir);

    // 1. Where the hand can go: within reach (never closer than the
    //    elbow's full bend allows) and within the shoulder's range, which
    //    narrows as the arm goes up.
    const glm::vec3 goalHand = glm::mix(handNow, goal.hand, w);
    const float reachMax = lab + lcb - 1e-3f;
    const float inner = glm::radians(180.0f - limits.elbowMaxFlex);
    const float reachMin = std::sqrt(std::max(1e-6f, lab * lab + lcb * lcb - 2.0f * lab * lcb * std::cos(inner)));
    float L = 0.0f, kept = 0.0f, flatShare = 0.0f;
    glm::vec3 n(0.0f);
    auto reachFrom = [&](const glm::vec3& shoulder) {
        glm::vec3 d = goalHand - shoulder;
        float len = glm::length(d);
        if (len < 1e-5f) {
            d = -up * reachMin;
            len = reachMin;
        }
        L = glm::clamp(len, reachMin, reachMax);
        p.limited = len > reachMax + 1e-3f || len < reachMin - 1e-3f;
        glm::vec3 local(glm::dot(d, outDir), glm::dot(d, up), glm::dot(d, fwd));
        const float flat = std::sqrt(local.x * local.x + local.z * local.z);
        flatShare = flat / len;
        kept = glm::radians(90.0f);
        if (flat > 1e-4f) {
            const float bent = glm::clamp((reachMax - L) / std::max(1e-4f, reachMax - reachMin), 0.0f, 1.0f);
            const float raised = glm::clamp(local.y / len, 0.0f, 1.0f); // 0 at shoulder height or below, 1 straight up
            const float lo = -glm::radians(glm::mix(glm::mix(limits.acrossChest, limits.acrossChestBent, bent), limits.acrossOverhead, raised));
            const float hi = glm::radians(glm::mix(limits.behind, limits.behindOverhead, raised));
            const float phi = std::atan2(local.x, local.z); // 0 ahead, +90 out to the side, 180 behind
            kept = foldIntoRange(phi, lo, hi);
            if (kept != phi) {
                local.x = flat * std::sin(kept);
                local.z = flat * std::cos(kept);
                p.limited = true;
            }
        }
        n = glm::normalize(outDir * local.x + up * local.y + fwd * local.z);
    };
    reachFrom(S);
    // The girdle: the clavicle lifts as the arm rises past shoulder height
    // and swings forward as it reaches ahead (back a little behind); the
    // shoulder moves with it, so the reach is worked out again from there.
    if (arm.clavicle >= 0 && (limits.shoulderShrug > 0.0f || limits.shoulderReach > 0.0f)) {
        const float fromDown = std::acos(glm::clamp(-n.y, -1.0f, 1.0f));              // 0 hanging, pi straight up
        const float shrug = glm::radians(limits.shoulderShrug) * glm::clamp((fromDown - glm::radians(80.0f)) / glm::radians(100.0f), 0.0f, 1.0f);
        const float ahead = std::cos(kept) * flatShare * glm::clamp(L / reachMax, 0.0f, 1.0f); // + reaching out front, - behind
        const float reach = glm::radians(limits.shoulderReach) * (ahead > 0.0f ? ahead : 0.5f * ahead);
        // Lifting the outer end up is a turn about out x up; forward, out x forward.
        p.girdle = glm::angleAxis(shrug * w, glm::normalize(glm::cross(outDir, up))) * glm::angleAxis(reach * w, glm::normalize(glm::cross(outDir, fwd)));
        const glm::vec3 C = positionOf(world[static_cast<size_t>(arm.clavicle)]);
        S = C + p.girdle * (S - C);
        // the collarbone never points up more than shoulderLiftMax (the clip's lift and the girdle's together)
        static const float liftEnv = [] { const char* e = dev::env("KHY_SHOULDER_LIFT_MAX"); return e && *e ? std::strtof(e, nullptr) : -1000.0f; }();
        const float liftMax = liftEnv > -999.0f ? liftEnv : limits.shoulderLiftMax;
        const glm::vec3 d = S - C;
        const float len = glm::length(d);
        if (liftMax > 0.0f && len > 1e-4f) {
            const float lift = std::asin(glm::clamp(glm::dot(d, up) / len, -1.0f, 1.0f));
            const glm::vec3 flat = d - up * glm::dot(d, up);
            if (lift > glm::radians(liftMax) && glm::length(flat) > 1e-5f) {
                const float a = glm::radians(liftMax);
                const glm::vec3 to = (glm::normalize(flat) * std::cos(a) + up * std::sin(a)) * len;
                const glm::vec3 axis = glm::cross(d / len, to / len);
                const float axisLen = glm::length(axis);
                const glm::quat down = axisLen > 1e-6f ? glm::angleAxis(lift - a, axis / axisLen) : glm::quat(1, 0, 0, 0);
                p.girdle = down * p.girdle;
                S = C + to;
            }
        }
        reachFrom(S);
    }
    const glm::vec3 H = S + n * L;

    // 2. The elbow: on the circle round the shoulder-hand line, where it
    //    hangs naturally, swivelled toward the hint (and by the goal's
    //    extra turn) by at most `swivel`.
    const float cosA = glm::clamp((lab * lab + L * L - lcb * lcb) / (2.0f * lab * L), -1.0f, 1.0f);
    const glm::vec3 centre = S + n * (lab * cosA);
    const float radius = lab * std::sqrt(std::max(0.0f, 1.0f - cosA * cosA));
    glm::vec3 e;
    const glm::vec3 natural = glm::normalize(-up + outDir * 0.35f - fwd * 0.15f);
    if (!across(natural, n, e) && !across(-fwd, n, e) && !across(outDir, n, e)) e = up;
    // Where the arm hangs straight (the hand under the shoulder, along the natural elbow direction) the elbow's natural side is
    // not defined: it turns half a circle as the hand moves a few centimetres, which spun the upper arm 150 degrees in a frame in the
    // climb up over an edge (the hands hold while the shoulders pass over them, task 45). There the clip's own elbow is the side
    // the elbow takes; the natural one again as the arm leaves the line (its sideways part, 0.35 to 0.7 of the direction). Only when
    // asked (ArmGoal::elbowFromClip: a hang or a climb): a walking arm's own natural side was tuned and is steady.
    {
        const float sideways = std::sqrt(std::max(0.0f, 1.0f - glm::dot(natural, n) * glm::dot(natural, n)));
        const float useNatural = glm::clamp((sideways - 0.35f) / 0.35f, 0.0f, 1.0f);
        glm::vec3 clipElbow;
        if (goal.elbowFromClip && useNatural < 1.0f && across(positionOf(world[static_cast<size_t>(c.lower)]) - positionOf(world[static_cast<size_t>(c.upper)]), n, clipElbow)) {
            const float turn = std::atan2(glm::dot(glm::cross(clipElbow, e), n), glm::dot(clipElbow, e)); // from the clip's side to the natural one
            const float t = useNatural * useNatural * (3.0f - 2.0f * useNatural);
            e = glm::angleAxis(-turn * (1.0f - t), n) * e;
        }
    }
    float angle = 0.0f;
    if (goal.elbowToward) {
        glm::vec3 hint;
        if (across(*goal.elbowToward - S, n, hint)) {
            angle = std::atan2(glm::dot(glm::cross(e, hint), n), glm::dot(e, hint));
            // A hint on the far side of the circle from where the elbow hangs flips the sign of the angle (and
            // so the clamped swivel, +limit to -limit) as the hand moves a few cm: it fades out from 80 to 180
            // degrees off instead (B23: a 0.2 m elbow jump in one frame in the probe test).
            const float fade = glm::clamp((glm::radians(180.0f) - std::abs(angle)) / glm::radians(100.0f), 0.0f, 1.0f);
            angle *= fade * fade * (3.0f - 2.0f * fade);
        }
    }
    // + turns the elbow up and out (away from the body), whichever arm.
    const float out = arm.left ? -1.0f : 1.0f;
    const float lim = glm::radians(limits.swivel);
    angle = glm::clamp(glm::clamp(angle, -lim, lim) + glm::radians(goal.swivelOffset) * out, -lim, lim);
    e = glm::angleAxis(angle, n) * e;
    p.S = S;
    p.H = H;
    p.e = e;
    p.E = centre + e * radius;
    p.ok = true;
    return p;
}

} // namespace

ArmPoints humanArmPoints(const std::vector<glm::mat4>& world, const HumanArm& arm, const ArmGoal& goal, const ArmLimits& limits) {
    ArmPoints out;
    if (!arm.valid()) return out;
    const TwoBoneChain& c = arm.chain;
    out.shoulder = positionOf(world[static_cast<size_t>(c.upper)]);
    out.elbow = positionOf(world[static_cast<size_t>(c.lower)]);
    out.hand = positionOf(world[static_cast<size_t>(c.end)]);
    if (goal.weight <= 0.0f) return out;
    const ArmPlan p = planHumanArm(world, arm, goal, limits);
    if (!p.ok) return out;
    out.shoulder = p.S;
    out.elbow = p.E;
    out.hand = p.H;
    out.limited = p.limited;
    return out;
}

ArmResult solveHumanArm(const ModelData& model, Pose& pose, const HumanArm& arm, const ArmGoal& goal, const ArmLimits& limits) {
    if (!arm.valid()) return ArmResult{};
    std::vector<glm::mat4> world = poseToModel(model, pose);
    return solveHumanArm(model, pose, arm, goal, limits, world);
}

ArmResult solveHumanArm(const ModelData& model, Pose& pose, const HumanArm& arm, const ArmGoal& goal, const ArmLimits& limits,
                        std::vector<glm::mat4>& world) {
    ArmResult out;
    const TwoBoneChain& c = arm.chain;
    if (!arm.valid()) return out;
    out.hand = positionOf(world[static_cast<size_t>(c.end)]);
    out.handRotation = rotationOf(world[static_cast<size_t>(c.end)]);
    const float w = glm::clamp(goal.weight, 0.0f, 1.0f);
    if (w <= 0.0f) return out;
    const ArmPlan plan = planHumanArm(world, arm, goal, limits);
    if (!plan.ok) return out;
    out.limited = plan.limited;
    if (arm.clavicle >= 0) {
        // The girdle first: the shoulder goes where the plan put it.
        rotateInModel(pose, arm.clavicle, rotationOf(world[static_cast<size_t>(arm.clavicle)]), plan.girdle);
        updateModelBelow(model, pose, arm.clavicle, world);
    }
    const glm::vec3 up(0, 1, 0);
    const glm::vec3 S = plan.S, E = plan.E, H = plan.H, e = plan.e;

    // 3. Each bone from its direction and the hinge (the elbow's inside
    //    faces away from its point).
    const glm::vec3 dirU = glm::normalize(E - S), dirL = glm::normalize(H - E);
    glm::vec3 hinge = glm::cross(dirU, -e);
    if (glm::length(hinge) < 1e-5f) hinge = glm::cross(dirU, up);
    hinge = glm::normalize(hinge);
    const glm::quat upperW = frameTurn(arm.upperAxis, arm.upperHinge, dirU, hinge);
    glm::quat lowerW = frameTurn(arm.lowerAxis, arm.lowerHinge, dirL, hinge);
    const int parent = model.bones[static_cast<size_t>(c.upper)].parent;
    const glm::quat parentW = parent >= 0 ? rotationOf(world[static_cast<size_t>(parent)]) : glm::quat(1, 0, 0, 0);
    const glm::quat animatedHandLocal = pose[static_cast<size_t>(c.end)].r;
    const glm::quat handW = goal.handRotation ? glm::slerp(out.handRotation, *goal.handRotation, w) : out.handRotation;
    glm::quat upperLocal = glm::inverse(parentW) * upperW;
    glm::quat lowerLocal = glm::inverse(upperW) * lowerW;

    // 4. The hand: the forearm takes the twist (pronation), the wrist
    //    bends and twists a little; anything beyond is left out.
    glm::quat handLocal = goal.handRotation ? glm::inverse(lowerW) * handW : animatedHandLocal;
    glm::quat swing;
    const float twist = splitTwist(handLocal * glm::inverse(arm.handRest), arm.lowerAxis, swing);
    const float pron = glm::radians(limits.pronation), wristTwist = glm::radians(limits.wristTwist);
    // A twist near a half turn is +180 one frame and -180 the next (the same turn): a plain clamp sent the forearm from +pron to -pron in
    // one frame, 156 degrees, in the climb (task 45). Over the last 30 degrees before the half turn the twist the arm takes closes to
    // nothing, so it passes through neutral on the way across (at the half turn itself both sides agree).
    const float nearHalf = glm::smoothstep(0.0f, 1.0f, glm::clamp((std::abs(twist) - glm::radians(150.0f)) / glm::radians(30.0f), 0.0f, 1.0f));
    const float sup = limits.supination >= 0.0f ? glm::radians(limits.supination) : pron;
    const float twistLo = arm.left ? -sup : -pron, twistHi = arm.left ? pron : sup;
    const float forearm = goal.handRotation ? glm::clamp(twist, twistLo, twistHi) * (1.0f - nearHalf) : 0.0f;
    const float restTurn = twist - forearm;
    const float rest = glm::clamp(restTurn, -wristTwist, wristTwist) * (1.0f - nearHalf);
    const float swingAngle = 2.0f * std::acos(glm::clamp(std::abs(swing.w), 0.0f, 1.0f));
    const float bendMax = glm::radians(limits.wristBend);
    if (swingAngle > bendMax) swing = glm::slerp(glm::quat(1, 0, 0, 0), swing.w < 0.0f ? -swing : swing, bendMax / swingAngle);
    if (std::abs(rest - restTurn) > 1e-3f || swingAngle > bendMax + 1e-3f) out.limited = true;
    lowerLocal = lowerLocal * glm::angleAxis(forearm, arm.lowerAxis);
    handLocal = glm::angleAxis(rest, arm.lowerAxis) * swing * arm.handRest;

    // Faded in and out by the goal's weight bone by bone, not only through where the hand is asked to be: the arm this builds sits
    // differently from the clip's (its own elbow side, its own twists) even with the hand in the clip's place, so a weight running
    // down to 0 left it 45 degrees off the clip and then dropped it onto the clip in one frame (task 45).
    const auto fade = [&](size_t b, const glm::quat& solved) {
        const glm::quat from = pose[b].r;
        glm::quat to = glm::normalize(solved);
        if (glm::dot(from, to) < 0.0f) to = -to;
        pose[b].r = glm::normalize(glm::slerp(from, to, w));
    };
    fade(static_cast<size_t>(c.upper), upperLocal);
    fade(static_cast<size_t>(c.lower), lowerLocal);
    fade(static_cast<size_t>(c.end), handLocal);
    updateModelBelow(model, pose, c.upper, world);
    out.hand = positionOf(world[static_cast<size_t>(c.end)]);
    out.handRotation = rotationOf(world[static_cast<size_t>(c.end)]);
    return out;
}

// ---------------------------------------------------------------------
// Retargeting

namespace {

// VRM avatars (VRoid's "J_Bip_L_UpperArm", the VRM humanoid's 54 bones)
// and MakeHuman's default rig ("upperarm01.L", docs/HUMANS.md) to the
// UE-style names, so one clip plays on both: the anime and the realistic
// person share their animations. `n` is lower case; "" if neither.
// MakeHuman splits limbs in two (upperarm01/02, lowerleg01/02): the first
// part takes the motion, the second stays at rest under it. Its hips are
// "root", which UE rigs use for the bone above the pelvis: matchBones
// pairs a "root" as the pelvis only on a skeleton with no pelvis.
std::string vrmOrMakeHumanBone(const std::string& n) {
    static const std::pair<const char*, const char*> kVrmParts[] = {
        { "hips", "pelvis" },      { "spine", "spine_01" },     { "chest", "spine_02" },   { "upperchest", "spine_03" },
        { "neck", "neck_01" },     { "head", "head" },          { "shoulder", "clavicle" }, { "upperarm", "upperarm" },
        { "lowerarm", "lowerarm" }, { "hand", "hand" },         { "upperleg", "thigh" },   { "lowerleg", "calf" },
        { "foot", "foot" },        { "toebase", "ball" },       { "thumb", "thumb" },      { "index", "index" },
        { "middle", "middle" },    { "ring", "ring" },          { "little", "pinky" },
    };
    if (n.rfind("j_bip_", 0) == 0 && n.size() > 8 && n[7] == '_') {
        const char side = n[6]; // c, l or r
        std::string part = n.substr(8), digit;
        while (!part.empty() && std::isdigit(static_cast<unsigned char>(part.back()))) {
            digit.insert(digit.begin(), part.back());
            part.pop_back();
        }
        for (const auto& [from, to] : kVrmParts) {
            if (part != from) continue;
            std::string out = to;
            if (!digit.empty()) out += "_0" + digit;
            if (side == 'l' || side == 'r') out += std::string("_") + side;
            return out;
        }
        return {};
    }
    static const std::pair<const char*, const char*> kMakeHuman[] = {
        { "spine05", "spine_01" },  { "spine03", "spine_02" },   { "spine01", "spine_03" },
        { "neck01", "neck_01" },     { "head", "head" },         { "clavicle", "clavicle" },  { "upperarm01", "upperarm" },
        { "lowerarm01", "lowerarm" }, { "wrist", "hand" },       { "upperleg01", "thigh" },   { "lowerleg01", "calf" },
        { "foot", "foot" },          { "finger1-1", "thumb_01" }, { "finger1-2", "thumb_02" }, { "finger1-3", "thumb_03" },
        { "finger2-1", "index_01" }, { "finger2-2", "index_02" }, { "finger2-3", "index_03" }, { "finger3-1", "middle_01" },
        { "finger3-2", "middle_02" }, { "finger3-3", "middle_03" }, { "finger4-1", "ring_01" }, { "finger4-2", "ring_02" },
        { "finger4-3", "ring_03" },  { "finger5-1", "pinky_01" }, { "finger5-2", "pinky_02" }, { "finger5-3", "pinky_03" },
    };
    std::string base = n, side;
    if (n.size() > 2 && n[n.size() - 2] == '.' && (n.back() == 'l' || n.back() == 'r')) {
        base = n.substr(0, n.size() - 2);
        side = std::string("_") + n.back();
    }
    for (const auto& [from, to] : kMakeHuman)
        if (base == from) return to + side;
    return {};
}

// Mixamo's own names (lowercase, "mixamorig:" already gone): Hips, Spine,
// Spine1, Spine2, Neck, Head; LeftShoulder, LeftArm, LeftForeArm, LeftHand,
// LeftHandIndex1..3; LeftUpLeg, LeftLeg, LeftFoot, LeftToeBase. UAL's words
// for them; empty for what has none (HeadTop_End, the *4 finger ends).
std::string mixamoBone(std::string n) {
    char side = 0;
    if (n.rfind("left", 0) == 0) {
        side = 'l';
        n = n.substr(4);
    } else if (n.rfind("right", 0) == 0) {
        side = 'r';
        n = n.substr(5);
    }
    if (!side) {
        static const std::pair<const char*, const char*> kCentre[] = { { "hips", "pelvis" },   { "spine", "spine_01" }, { "spine1", "spine_02" },
                                                                         { "spine2", "spine_03" }, { "neck", "neck_01" },   { "head", "head" } };
        for (const auto& [from, to] : kCentre)
            if (n == from) return to;
        return {};
    }
    static const std::pair<const char*, const char*> kLimb[] = { { "shoulder", "clavicle" }, { "arm", "upperarm" }, { "forearm", "lowerarm" }, { "hand", "hand" },
                                                                  { "upleg", "thigh" },       { "leg", "calf" },      { "foot", "foot" },       { "toebase", "ball" } };
    for (const auto& [from, to] : kLimb)
        if (n == from) return std::string(to) + "_" + side;
    if (n.rfind("hand", 0) == 0 && n.size() > 5 && n.back() >= '1' && n.back() <= '3') {
        const std::string finger = n.substr(4, n.size() - 5);
        for (const char* f : { "thumb", "index", "middle", "ring", "pinky" })
            if (finger == f) return finger + "_0" + n.back() + "_" + side;
    }
    return {};
}

// Blender-style rigs with a "B-" (or "DEF-") prefix and a ".L"/".R" side
// (Kevin Iglesias' human packs: B-hips, B-upperArm.L, B-shin.R,
// B-indexFinger01.L), and DAZ/Poser names (the CMU motion capture library
// converted from BVH: hip, abdomen, lShldr, rForeArm, lThigh, rShin,
// lIndex1; its "chest" is left alone, as other rigs use that word for
// other bones: alias it to spine_02 for such a skeleton). `n` is lower
// case with any "b-"/"def-" gone; "" if neither.
std::string blenderOrDazBone(const std::string& n, bool blenderPrefix) {
    std::string base = n, side;
    if (n.size() > 2 && n[n.size() - 2] == '.' && (n.back() == 'l' || n.back() == 'r')) {
        base = n.substr(0, n.size() - 2);
        side = std::string("_") + n.back();
    }
    if (blenderPrefix || !side.empty()) {
        static const std::pair<const char*, const char*> kBlender[] = {
            { "hips", "pelvis" },     { "spine", "spine_01" }, { "chest", "spine_02" }, { "neck", "neck_01" }, { "head", "head" },
            { "shoulder", "clavicle" }, { "upperarm", "upperarm" }, { "forearm", "lowerarm" }, { "hand", "hand" },
            { "thigh", "thigh" },     { "shin", "calf" },      { "foot", "foot" },      { "toe", "ball" },
        };
        for (const auto& [from, to] : kBlender)
            if (base == from) return to + side;
        for (const char* finger : { "thumb", "index", "middle", "ring", "pinky" }) {
            std::string f = base;
            if (f.rfind(finger, 0) != 0) continue;
            f = f.substr(std::string(finger).size());
            if (f.rfind("finger", 0) == 0) f = f.substr(6);
            if (f.size() == 2 && f[0] == '0' && f[1] >= '1' && f[1] <= '3') return std::string(finger) + "_" + f + side;
        }
        if (blenderPrefix) return {};
    }
    if (n == "hip") return "pelvis";
    if (n == "abdomen") return "spine_01";
    if (n.size() > 2 && (n[0] == 'l' || n[0] == 'r')) {
        static const std::pair<const char*, const char*> kDaz[] = {
            { "collar", "clavicle" }, { "shldr", "upperarm" }, { "forearm", "lowerarm" }, { "hand", "hand" },
            { "thigh", "thigh" },     { "shin", "calf" },      { "foot", "foot" },
        };
        const std::string part = n.substr(1), dazSide = std::string("_") + n[0];
        for (const auto& [from, to] : kDaz)
            if (part == from) return to + dazSide;
        for (const auto& [from, to] : { std::pair{ "thumb", "thumb" }, std::pair{ "index", "index" }, std::pair{ "mid", "middle" },
                                         std::pair{ "ring", "ring" }, std::pair{ "pinky", "pinky" } }) {
            const std::string f = from;
            if (part.size() == f.size() + 1 && part.rfind(f, 0) == 0 && part.back() >= '1' && part.back() <= '3')
                return std::string(to) + "_0" + part.back() + dazSide;
        }
    }
    return {};
}

std::string bipedBone(const std::string& n) {
    static const std::pair<const char*, const char*> kCentre[] = { { "pelvis", "pelvis" }, { "spine", "spine_01" }, { "spine1", "spine_02" },
                                                                   { "spine2", "spine_03" }, { "neck", "neck_01" },  { "head", "head" } };
    for (const auto& [from, to] : kCentre)
        if (n == from) return to;
    if (n.size() < 3 || (n[0] != 'l' && n[0] != 'r') || (n[1] != '_' && n[1] != ' ')) return {};
    const std::string side = std::string("_") + n[0], part = n.substr(2);
    static const std::pair<const char*, const char*> kLimb[] = { { "clavicle", "clavicle" }, { "upperarm", "upperarm" }, { "forearm", "lowerarm" },
                                                                 { "hand", "hand" },         { "thigh", "thigh" },       { "calf", "calf" },
                                                                 { "foot", "foot" },         { "toe0", "ball" },         { "toe", "ball" } };
    for (const auto& [from, to] : kLimb)
        if (part == from) return to + side;
    if (part.rfind("finger", 0) == 0 && part.size() >= 7 && part.size() <= 8) {
        static const char* const kFinger[] = { "thumb", "index", "middle", "ring", "pinky" };
        const char f = part[6], joint = part.size() == 8 ? part[7] : '0';
        if (f < '0' || f > '4' || joint < '0' || joint > '2') return {};
        return std::string(kFinger[f - '0']) + "_0" + static_cast<char>(joint + 1) + side;
    }
    return {};
}

} // namespace

namespace {
std::string keyBase(const ModelData& rig, size_t bone) {
    std::string canon = canonicalBoneName(rig.bones[bone].name);
    return canon.empty() ? rig.bones[bone].name : canon;
}
} // namespace

std::string boneKey(const ModelData& rig, int bone) {
    if (bone < 0 || size_t(bone) >= rig.bones.size()) return std::string();
    const std::string base = keyBase(rig, size_t(bone));
    int before = 0;
    for (size_t i = 0; i < size_t(bone); ++i)
        if (keyBase(rig, i) == base) ++before;
    return before == 0 ? base : base + "#" + std::to_string(before + 1);
}

int holdBonesStill(const ModelData& rig, Pose& pose, const Pose& still, const std::vector<std::string>& bones, float weight) {
    const float w = std::clamp(weight, 0.0f, 1.0f);
    if (w <= 0.0f) return 0;
    int held = 0;
    for (const std::string& name : bones) {
        const int b = boneOfKey(rig, name);
        if (b < 0 || size_t(b) >= pose.size() || size_t(b) >= still.size()) continue;
        pose[size_t(b)].r = glm::slerp(pose[size_t(b)].r, still[size_t(b)].r, w);
        ++held;
    }
    return held;
}

int turnBones(const ModelData& rig, Pose& pose, const std::map<std::string, glm::vec3>& turns, float weight) {
    const float w = std::clamp(weight, 0.0f, 1.0f);
    if (w <= 0.0f) return 0;
    int turned = 0;
    for (const auto& [name, deg] : turns) {
        const int b = boneOfKey(rig, name);
        if (b < 0 || size_t(b) >= pose.size()) continue;
        const glm::vec3 r = glm::radians(deg * w);
        const glm::quat q = glm::angleAxis(r.y, glm::vec3(0, 1, 0)) * glm::angleAxis(r.x, glm::vec3(1, 0, 0)) * glm::angleAxis(r.z, glm::vec3(0, 0, 1));
        pose[size_t(b)].r = glm::normalize(pose[size_t(b)].r * q);
        ++turned;
    }
    return turned;
}

bool swingArmOut(const ModelData& rig, Pose& pose, int upperArm, int hand, const glm::vec3& centre, const glm::vec3& axis, float degrees) {
    if (upperArm < 0 || hand < 0 || size_t(upperArm) >= pose.size() || size_t(hand) >= pose.size() || size_t(upperArm) >= rig.bones.size() ||
        glm::length(axis) < 1e-6f)
        return false;
    if (degrees == 0.0f) return true;
    const std::vector<glm::mat4> world = poseToModel(rig, pose);
    const glm::vec3 shoulder(world[size_t(upperArm)][3]), handAt(world[size_t(hand)][3]);
    const glm::vec3 a = glm::normalize(axis);
    auto out = [&](float sign) {
        const glm::vec3 p = shoulder + glm::angleAxis(glm::radians(degrees) * sign, a) * (handAt - shoulder) - centre;
        return p.x * p.x + p.z * p.z; // across the up line
    };
    const float sign = out(1.0f) >= out(-1.0f) ? 1.0f : -1.0f;
    const int parent = rig.bones[size_t(upperArm)].parent;
    glm::quat parentTurn(1.0f, 0.0f, 0.0f, 0.0f);
    if (parent >= 0 && size_t(parent) < world.size()) {
        glm::mat3 m(world[size_t(parent)]);
        for (int k = 0; k < 3; ++k) m[k] = glm::normalize(m[k]);
        parentTurn = glm::normalize(glm::quat_cast(m));
    }
    const glm::quat turn = glm::angleAxis(glm::radians(degrees) * sign, a);
    pose[size_t(upperArm)].r = glm::normalize(glm::inverse(parentTurn) * turn * parentTurn * pose[size_t(upperArm)].r);
    return true;
}

int boneOfKey(const ModelData& rig, const std::string& key) {
    if (key.empty()) return -1;
    std::string base = key;
    int nth = 1;
    if (const size_t hash = key.rfind('#'); hash != std::string::npos && hash + 1 < key.size() &&
                                            key.find_first_not_of("0123456789", hash + 1) == std::string::npos) {
        base = key.substr(0, hash);
        nth = std::max(1, khy::toInt(key.c_str() + hash + 1));
    }
    int seen = 0;
    for (size_t i = 0; i < rig.bones.size(); ++i)
        if (keyBase(rig, i) == base && ++seen == nth) return int(i);
    if (nth != 1) return -1;
    for (size_t i = 0; i < rig.bones.size(); ++i)
        if (rig.bones[i].name == key) return int(i);
    const std::string canon = canonicalBoneName(key);
    if (!canon.empty())
        for (size_t i = 0; i < rig.bones.size(); ++i)
            if (canonicalBoneName(rig.bones[i].name) == canon) return int(i);
    return -1;
}

std::string canonicalBoneName(const std::string& name) {
    std::string n;
    for (char c : name) n += static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    const bool mixamo = n.find("mixamorig") != std::string::npos;
    if (auto colon = n.rfind(':'); colon != std::string::npos) n = n.substr(colon + 1); // "mixamorig:Hips"
    if (mixamo)
        if (const std::string m = mixamoBone(n); !m.empty()) return m;
    const bool blenderPrefix = n.rfind("b-", 0) == 0;
    if (blenderPrefix) n = n.substr(2);
    bool biped = false;
    for (const char* prefix : { "bip01_", "bip01 ", "bip001_", "bip001 ", "def-", "b_", "pt_" }) // pt_: Polytope Studio's characters
        if (n.rfind(prefix, 0) == 0) {
            biped = biped || n[0] == 'b';
            n = n.substr(std::string(prefix).size());
        }
    // 3ds Max Biped (Explosive's Mecanim packs "B_L_UpperArm", Everyday
    // Motion's "Bip001 L Forearm"): sides as "l_"/"l ", fingers numbered
    // Finger0 (thumb) .. Finger4 (little), each joint a digit more
    // (Finger1, Finger11, Finger12 = index 1, 2, 3).
    if (biped) {
        if (const std::string b = bipedBone(n); !b.empty()) return b;
    }
    auto replace = [&](const std::string& from, const std::string& to) {
        if (auto p = n.find(from); p != std::string::npos) n.replace(p, from.size(), to);
    };
    if (const std::string vrm = vrmOrMakeHumanBone(n); !vrm.empty()) return vrm;
    if (const std::string other = blenderOrDazBone(n, blenderPrefix); !other.empty()) return other;
    replace("indexfinger", "index");            // Synty
    if (n.rfind("finger_", 0) == 0) n = "middle_" + n.substr(7); // Synty's merged fingers
    replace("_leaf", "");                       // UAL end markers
    if (n == "hips") n = "pelvis";
    // Synty's older rig (Goblin War Camp, Vikings, Knights): the upper arm
    // is "Shoulder" under its own "Clavicle", the leg UpperLeg / LowerLeg /
    // Ankle, the neck a single "Neck".
    static const std::pair<const char*, const char*> kOlderSynty[] = {
        { "shoulder_l", "upperarm_l" }, { "shoulder_r", "upperarm_r" }, { "elbow_l", "lowerarm_l" }, { "elbow_r", "lowerarm_r" },
        { "upperleg_l", "thigh_l" },    { "upperleg_r", "thigh_r" },    { "lowerleg_l", "calf_l" },   { "lowerleg_r", "calf_r" },
        { "ankle_l", "foot_l" },        { "ankle_r", "foot_r" },        { "neck", "neck_01" },
    };
    for (const auto& [from, to] : kOlderSynty)
        if (n == from) return to;
    // Advanced Skeleton rigs (Blink's low poly humans: Root_M, Spine1_M,
    // Chest_M, Scapula_L, Shoulder_L, Elbow_L, Wrist_L, IndexFinger1_L,
    // Hip_L, Knee_L, Ankle_L, Toes_L): "_M" is the middle, and a sided
    // "Hip" is the thigh. Plain sided rigs (Fighting Motions: Collar_L,
    // ForeArm_L, Shin_L, Toe_L, and "Body" between Hip and Chest) share
    // most of those words.
    if (n.size() > 2 && n[n.size() - 2] == '_' && n.back() == 'm') {
        static const std::pair<const char*, const char*> kMiddle[] = { { "root", "pelvis" },  { "spine1", "spine_01" }, { "spine2", "spine_02" },
                                                                       { "spine3", "spine_03" }, { "chest", "spine_03" },  { "neck", "neck_01" },
                                                                       { "head", "head" } };
        const std::string base = n.substr(0, n.size() - 2);
        for (const auto& [from, to] : kMiddle)
            if (base == from) return to;
    }
    if (n.size() > 2 && n[n.size() - 2] == '_' && (n.back() == 'l' || n.back() == 'r')) {
        const std::string base = n.substr(0, n.size() - 2), side = n.substr(n.size() - 2);
        static const std::pair<const char*, const char*> kSided[] = { { "collar", "clavicle" }, { "scapula", "clavicle" }, { "forearm", "lowerarm" },
                                                                      { "wrist", "hand" },      { "hip", "thigh" },        { "knee", "calf" },
                                                                      { "shin", "calf" },       { "toe", "ball" },         { "toes", "ball" } };
        for (const auto& [from, to] : kSided)
            if (base == from) return to + side;
        for (const char* finger : { "thumb", "index", "middle", "ring", "pinky" })
            for (const std::string& f : { std::string(finger) + "finger", std::string(finger) }) // "indexfinger" is already "index"
                if (base.size() == f.size() + 1 && base.rfind(f, 0) == 0 && base.back() >= '1' && base.back() <= '3')
                    return std::string(finger) + "_0" + base.back() + side;
    }
    if (n == "body") return "spine_01";
    // Mixamo's names without its "mixamorig:" prefix: what CMU's and most
    // other motion capture BVH files use (Hips, LeftUpLeg, RightForeArm...).
    // Only the sided names and Spine1/Spine2: a plain "Spine" or "Neck" is
    // also Synty's, which keeps its own meaning.
    if (n.rfind("left", 0) == 0 || n.rfind("right", 0) == 0 || n == "spine1" || n == "spine2")
        if (const std::string m = mixamoBone(n); !m.empty()) return m;
    return n;
}

glm::vec3 modelForward(const ModelData& model) {
    std::vector<glm::mat4> world(model.bones.size());
    for (size_t b = 0; b < model.bones.size(); ++b)
        world[b] = model.bones[b].parent >= 0 ? world[static_cast<size_t>(model.bones[b].parent)] * model.bones[b].localRest : model.bones[b].localRest;
    auto find = [&](const char* name) {
        for (size_t i = 0; i < model.bones.size(); ++i)
            if (canonicalBoneName(model.bones[i].name) == name) return static_cast<int>(i);
        return -1;
    };
    for (auto [l, r] : { std::pair{ "thigh_l", "thigh_r" }, std::pair{ "upperarm_l", "upperarm_r" } }) {
        const int li = find(l), ri = find(r);
        if (li < 0 || ri < 0) continue;
        glm::vec3 left = positionOf(world[static_cast<size_t>(li)]) - positionOf(world[static_cast<size_t>(ri)]);
        left.y = 0.0f;
        if (glm::length(left) < 1e-4f) continue;
        // Facing +Z, a character's left is +X (Y up, right-handed).
        return glm::normalize(glm::cross(glm::normalize(left), glm::vec3(0, 1, 0)));
    }
    return glm::vec3(0, 0, 1);
}

// Canonical names for a skeleton's bones; a "root" is the pelvis on a
// skeleton that has none (MakeHuman's hips are its root).
static std::vector<std::string> canonicalNames(const ModelData& model, const BoneAliases& aliases = BoneAliases{}) {
    std::vector<std::string> names;
    for (const ModelBone& b : model.bones) {
        const auto alias = aliases.find(b.name);
        names.push_back(alias != aliases.end() ? canonicalBoneName(alias->second) : canonicalBoneName(b.name));
    }
    if (std::find(names.begin(), names.end(), "pelvis") == names.end())
        for (std::string& n : names)
            if (n == "root") {
                n = "pelvis";
                break;
            }
    return names;
}

BoneMatch matchBones(const ModelData& source, const ModelData& target) { return matchBones(source, target, BoneAliases{}, BoneAliases{}); }

BoneMatch matchBones(const ModelData& source, const ModelData& target, const BoneAliases& sourceAliases, const BoneAliases& targetAliases) {
    std::unordered_map<std::string, int> byName;
    const std::vector<std::string> sourceNames = canonicalNames(source, sourceAliases), targetNames = canonicalNames(target, targetAliases);
    for (size_t i = 0; i < source.bones.size(); ++i) byName.emplace(sourceNames[i], static_cast<int>(i));
    BoneMatch m;
    m.sourceOf.assign(target.bones.size(), -1);
    for (size_t i = 0; i < target.bones.size(); ++i) {
        auto it = byName.find(targetNames[i]);
        if (it != byName.end()) {
            m.sourceOf[i] = it->second;
            ++m.matched;
        } else {
            m.unmatchedTarget.push_back(target.bones[i].name);
        }
    }
    return m;
}

PoseRetarget::PoseRetarget(const ModelData& source, const ModelData& target)
    : PoseRetarget(source, target, matchBones(source, target)) {}

PoseRetarget::PoseRetarget(const ModelData& source, const ModelData& target, const BoneMatch& match, bool matchRest) : m_match(match) {
    const size_t ns = source.bones.size(), nt = target.bones.size();
    if (m_match.sourceOf.size() != nt) {
        m_match = BoneMatch{};
        return;
    }
    m_sourceParent.resize(ns);
    for (size_t b = 0; b < ns; ++b) m_sourceParent[b] = source.bones[b].parent;
    m_targetParent.resize(nt);
    for (size_t b = 0; b < nt; ++b) m_targetParent[b] = target.bones[b].parent;
    auto restWorld = [](const ModelData& m) {
        std::vector<glm::mat4> w(m.bones.size());
        for (size_t b = 0; b < m.bones.size(); ++b)
            w[b] = m.bones[b].parent >= 0 ? w[static_cast<size_t>(m.bones[b].parent)] * m.bones[b].localRest : m.bones[b].localRest;
        return w;
    };
    const std::vector<glm::mat4> srcRest = restWorld(source);
    m_targetRest = restWorld(target);
    m_sourceRestPos.resize(ns);
    m_sourceRestRot.resize(ns);
    for (size_t b = 0; b < ns; ++b) {
        m_sourceRestPos[b] = positionOf(srcRest[b]);
        m_sourceRestRot[b] = rotationOf(srcRest[b]);
    }
    m_targetRestRot.resize(nt);
    for (size_t b = 0; b < nt; ++b) m_targetRestRot[b] = rotationOf(m_targetRest[b]);
    m_targetLocalRest.resize(nt);
    for (size_t b = 0; b < nt; ++b) {
        const glm::mat4& m = target.bones[b].localRest;
        m_targetLocalRest[b].t = positionOf(m);
        m_targetLocalRest[b].r = rotationOf(m);
        m_targetLocalRest[b].s = glm::vec3(glm::length(glm::vec3(m[0])), glm::length(glm::vec3(m[1])), glm::length(glm::vec3(m[2])));
    }

    // Bones that carry motion (not just rotation): the pelvis, and the
    // root if it has a match (root motion). Their travel is scaled by
    // the ratio of pelvis heights, so a shorter character takes shorter
    // steps instead of sliding.
    m_moves.assign(nt, false);
    const std::vector<std::string> targetNames = canonicalNames(target);
    for (size_t b = 0; b < nt; ++b) {
        const int s = m_match.sourceOf[b];
        if (s < 0) continue;
        const std::string& name = targetNames[b];
        if (name == "pelvis") {
            m_moves[b] = true;
            const float hs = m_sourceRestPos[static_cast<size_t>(s)].y, ht = positionOf(m_targetRest[b]).y;
            if (std::abs(hs) > 1e-4f) m_travel = ht / hs;
        }
        if (name == "root") m_moves[b] = true;
    }

    // Turn the source's motion to face the way the target faces.
    m_turn = rotationBetween(modelForward(source), modelForward(target));
    // The target placed over the source: turned back, and the source's height.
    const float hs = source.boundsMax.y - source.boundsMin.y, ht = target.boundsMax.y - target.boundsMin.y;
    const float size = hs > 1e-4f && ht > 1e-4f ? hs / ht : 1.0f;
    m_placement = glm::mat4_cast(glm::inverse(m_turn)) * glm::scale(glm::mat4(1.0f), glm::vec3(size));

    // Rest matching, for the limbs only: an arm or leg bone with one
    // matched child points from itself to that child; turn the target's
    // onto the source's (turned to face the target's way). A spine's curve
    // or a foot's slope is the body's shape, not its pose: those keep their
    // rest, and feet stay flat on the floor. Bones are listed parents first.
    m_restFix.assign(nt, glm::quat(1, 0, 0, 0));
    if (!matchRest) return;
    std::vector<int> child(nt, -1), children(nt, 0);
    // A bone's matched child, through bones that have no match: MakeHuman splits each limb (upperarm01 -> upperarm02
    // -> lowerarm01) and puts shoulder01 between clavicle and upperarm01, so the next matched bone down is the one
    // that says where the limb points. Without this its arms kept their A-pose under T-pose clips and folded across
    // the chest.
    for (size_t c = 0; c < nt; ++c) {
        if (m_match.sourceOf[c] < 0) continue;
        int p = m_targetParent[c];
        while (p >= 0 && m_match.sourceOf[static_cast<size_t>(p)] < 0) p = m_targetParent[static_cast<size_t>(p)];
        if (p < 0) continue;
        child[static_cast<size_t>(p)] = static_cast<int>(c);
        ++children[static_cast<size_t>(p)];
    }
    for (size_t b = 0; b < nt; ++b) {
        const int s = m_match.sourceOf[b], p = m_targetParent[b];
        if (m_moves[b]) continue; // the root and pelvis carry the body: never tilted
        const std::string& name = targetNames[b];
        auto is = [&](const char* prefix) { return name.rfind(prefix, 0) == 0; };
        if (is("foot") || is("ball") || is("toe")) continue;
        // A hand and its fingers turn with the forearm, so they keep their
        // rest place on it.
        if (p >= 0) m_restFix[b] = m_restFix[static_cast<size_t>(p)];
        if (s < 0 || children[b] != 1 || !(is("clavicle") || is("upperarm") || is("lowerarm") || is("thigh") || is("calf"))) continue;
        const size_t c = static_cast<size_t>(child[b]), sc = static_cast<size_t>(m_match.sourceOf[c]);
        const glm::vec3 want = m_turn * (m_sourceRestPos[sc] - m_sourceRestPos[static_cast<size_t>(s)]);
        const glm::vec3 have = positionOf(m_targetRest[c]) - positionOf(m_targetRest[b]);
        if (glm::length(want) < 1e-5f || glm::length(have) < 1e-5f) continue;
        m_restFix[b] = rotationBetween(have, want);
        const float w = std::clamp(std::abs(m_restFix[b].w), 0.0f, 1.0f);
        m_restDifference = std::max(m_restDifference, glm::degrees(2.0f * std::acos(w)));
    }
}

void PoseRetarget::apply(const std::vector<glm::mat4>& sourceLocals, std::vector<glm::mat4>& targetLocals) const {
    const size_t ns = m_sourceParent.size(), nt = m_targetParent.size();
    std::vector<glm::mat4> srcWorld(ns), tgtWorld(nt);
    for (size_t b = 0; b < ns; ++b) {
        const glm::mat4& local = b < sourceLocals.size() ? sourceLocals[b] : glm::mat4(1.0f);
        srcWorld[b] = m_sourceParent[b] >= 0 ? srcWorld[static_cast<size_t>(m_sourceParent[b])] * local : local;
    }
    targetLocals.resize(nt);
    for (size_t b = 0; b < nt; ++b) {
        const int p = m_targetParent[b];
        const glm::mat4 parentWorld = p >= 0 ? tgtWorld[static_cast<size_t>(p)] : glm::mat4(1.0f);
        const glm::quat parentRot = p >= 0 ? rotationOf(parentWorld) : glm::quat(1, 0, 0, 0);
        BoneTRS local = m_targetLocalRest[b];
        const int s = m_match.sourceOf[b];
        if (s >= 0 && static_cast<size_t>(s) < ns && static_cast<size_t>(s) < sourceLocals.size()) {
            // The source's change from rest, in model space, on top of
            // the target's own rest.
            const size_t si = static_cast<size_t>(s);
            const glm::quat delta = rotationOf(srcWorld[si]) * glm::inverse(m_sourceRestRot[si]);
            const glm::quat world = m_turn * delta * glm::inverse(m_turn) * m_restFix[b] * m_targetRestRot[b];
            local.r = glm::normalize(glm::inverse(parentRot) * world);
            if (m_moves[b]) {
                const glm::vec3 pos = positionOf(m_targetRest[b]) + m_turn * (positionOf(srcWorld[si]) - m_sourceRestPos[si]) * m_travel;
                local.t = glm::vec3(glm::inverse(parentWorld) * glm::vec4(pos, 1.0f));
            }
        }
        targetLocals[b] = compose(local);
        tgtWorld[b] = parentWorld * targetLocals[b];
    }
}

std::vector<ModelAnimation> retargetAnimations(const ModelData& source, const ModelData& target, const BoneMatch& match, bool matchRest) {
    std::vector<ModelAnimation> out;
    if (match.sourceOf.size() != target.bones.size()) return out;
    const PoseRetarget retarget(source, target, match, matchRest);
    for (const ModelAnimation& clip : source.animations) {
        ModelAnimation a;
        a.name = clip.name;
        a.duration = clip.duration;
        a.sampleRate = clip.sampleRate;
        a.frames.reserve(clip.frames.size());
        for (const auto& frame : clip.frames) {
            std::vector<glm::mat4> locals;
            retarget.apply(frame, locals);
            a.frames.push_back(std::move(locals));
        }
        out.push_back(std::move(a));
    }
    return out;
}

size_t appendClipsByBoneName(ModelData& rig, const ModelData& source) {
    std::unordered_map<std::string, size_t> sourceBone;
    for (size_t b = 0; b < source.bones.size(); ++b) sourceBone.emplace(source.bones[b].name, b);
    std::vector<int> from(rig.bones.size(), -1);
    for (size_t b = 0; b < rig.bones.size(); ++b)
        if (auto it = sourceBone.find(rig.bones[b].name); it != sourceBone.end()) from[b] = static_cast<int>(it->second);
    for (const ModelAnimation& a : source.animations) {
        ModelAnimation out;
        out.name = a.name;
        out.duration = a.duration;
        out.sampleRate = a.sampleRate;
        out.frames.resize(a.frames.size());
        // Through model space: a clip file may hang a bone under another
        // parent (a 3ds Max helper between two bones), so its locals are
        // not the rig's. Where each named bone is in the clip is what counts.
        std::vector<glm::mat4> srcWorld(source.bones.size()), rigWorld(rig.bones.size());
        for (size_t f = 0; f < a.frames.size(); ++f) {
            const std::vector<glm::mat4>& frame = a.frames[f];
            for (size_t b = 0; b < source.bones.size(); ++b) {
                const glm::mat4& local = b < frame.size() ? frame[b] : source.bones[b].localRest;
                const int p = source.bones[b].parent;
                srcWorld[b] = p >= 0 ? srcWorld[static_cast<size_t>(p)] * local : local;
            }
            out.frames[f].resize(rig.bones.size());
            for (size_t b = 0; b < rig.bones.size(); ++b) {
                const int p = rig.bones[b].parent;
                const glm::mat4 parentWorld = p >= 0 ? rigWorld[static_cast<size_t>(p)] : glm::mat4(1.0f);
                if (from[b] >= 0) {
                    rigWorld[b] = srcWorld[static_cast<size_t>(from[b])];
                    out.frames[f][b] = p >= 0 ? glm::inverse(parentWorld) * rigWorld[b] : rigWorld[b];
                } else {
                    out.frames[f][b] = rig.bones[b].localRest;
                    rigWorld[b] = parentWorld * out.frames[f][b];
                }
            }
        }
        rig.animations.push_back(std::move(out));
    }
    return source.animations.size();
}

} // namespace khy

namespace khy {

bool isHumanBoneName(const std::string& n) {
    static const char* const kCentre[] = {"root", "pelvis", "spine_01", "spine_02", "spine_03", "spine_04", "spine_05", "neck_01", "neck_02", "head"};
    for (const char* c : kCentre)
        if (n == c) return true;
    if (n.size() < 3 || n[n.size() - 2] != '_' || (n.back() != 'l' && n.back() != 'r')) return false;
    const std::string base = n.substr(0, n.size() - 2);
    static const char* const kLimb[] = {"clavicle", "upperarm", "lowerarm", "hand", "thigh", "calf", "foot", "ball"};
    for (const char* c : kLimb)
        if (base == c) return true;
    for (const char* f : {"thumb", "index", "middle", "ring", "pinky"})
        for (const char* k : {"_01", "_02", "_03"})
            if (base == std::string(f) + k) return true;
    return false;
}

std::vector<int> mirrorBones(const ModelData& model, const BoneAliases& aliases) {
    const std::vector<std::string> names = canonicalNames(model, aliases);
    std::unordered_map<std::string, int> byName;
    for (size_t b = 0; b < names.size(); ++b) byName.emplace(names[b], static_cast<int>(b));
    // The other side's name: a "_l" / "_r" end (canonical names put the side
    // last: thigh_l, index_01_r), else a "left" / "right" part.
    auto other = [](const std::string& n) -> std::string {
        const size_t len = n.size();
        if (len > 2 && n[len - 2] == '_' && (n[len - 1] == 'l' || n[len - 1] == 'r')) return n.substr(0, len - 1) + (n[len - 1] == 'l' ? "r" : "l");
        for (const auto& [a, b] : {std::pair<const char*, const char*>{"left", "right"}, {"right", "left"}})
            if (const size_t p = n.find(a); p != std::string::npos) return n.substr(0, p) + b + n.substr(p + std::strlen(a));
        return std::string();
    };
    std::vector<int> partner(names.size());
    for (size_t b = 0; b < names.size(); ++b) {
        partner[b] = static_cast<int>(b);
        const std::string o = other(names[b]);
        if (o.empty()) continue;
        if (auto it = byName.find(o); it != byName.end()) partner[b] = it->second;
    }
    return partner;
}

ModelAnimation mirrorAnimation(const ModelData& model, const ModelAnimation& clip, const BoneAliases& aliases) {
    ModelAnimation out;
    out.name = clip.name + "_Mirror";
    out.mirrorOf = clip.mirrorOf.empty() ? clip.name : std::string(); // a mirror's mirror is the clip itself again
    out.duration = clip.duration;
    out.sampleRate = clip.sampleRate;
    const size_t n = model.bones.size();
    const std::vector<int> partner = mirrorBones(model, aliases);
    // The reflection through the character's middle plane (model space).
    const glm::vec3 side = glm::normalize(glm::cross(glm::vec3(0, 1, 0), modelForward(model)));
    glm::mat4 reflect(1.0f);
    for (int c = 0; c < 3; ++c)
        for (int r = 0; r < 3; ++r) reflect[c][r] -= 2.0f * side[c] * side[r];
    std::vector<glm::mat4> rest(n), restInv(n), world(n), mirrored(n);
    for (size_t b = 0; b < n; ++b) {
        const int p = model.bones[b].parent;
        rest[b] = p >= 0 ? rest[static_cast<size_t>(p)] * model.bones[b].localRest : model.bones[b].localRest;
        restInv[b] = glm::inverse(rest[b]);
    }
    out.frames.reserve(clip.frames.size());
    for (const std::vector<glm::mat4>& frame : clip.frames) {
        for (size_t b = 0; b < n; ++b) {
            const glm::mat4 local = b < frame.size() ? frame[b] : model.bones[b].localRest;
            const int p = model.bones[b].parent;
            world[b] = p >= 0 ? world[static_cast<size_t>(p)] * local : local;
        }
        for (size_t b = 0; b < n; ++b) {
            const size_t q = static_cast<size_t>(partner[b]);
            mirrored[b] = reflect * (world[q] * restInv[q]) * reflect * rest[b];
        }
        std::vector<glm::mat4> locals(n);
        for (size_t b = 0; b < n; ++b) {
            const int p = model.bones[b].parent;
            locals[b] = p >= 0 ? glm::inverse(mirrored[static_cast<size_t>(p)]) * mirrored[b] : mirrored[b];
        }
        out.frames.push_back(std::move(locals));
    }
    return out;
}

glm::quat clampSwingTwist(const glm::quat& local, const glm::quat& rest, const glm::vec3& twistAxis, float maxSwingDegrees, float maxTwistDegrees) {
    // d: the turn from rest (parent space), d = swing * twist, the twist about the axis (swing-twist decomposition).
    glm::quat d = glm::normalize(local * glm::inverse(rest));
    if (d.w < 0.0f) d = -d;
    const float al = glm::length(twistAxis);
    if (al < 1e-6f) return local;
    const glm::vec3 ax = twistAxis / al;
    const glm::vec3 v(d.x, d.y, d.z);
    glm::quat tw(d.w, ax * glm::dot(v, ax));
    tw = glm::dot(tw, tw) > 1e-12f ? glm::normalize(tw) : glm::quat(1.0f, 0.0f, 0.0f, 0.0f);
    glm::quat sw = glm::normalize(d * glm::inverse(tw));
    const auto cut = [](glm::quat q, float maxDeg) {
        if (q.w < 0.0f) q = -q;
        const float angle = 2.0f * std::acos(std::clamp(q.w, -1.0f, 1.0f));
        const float lim = glm::radians(std::max(0.0f, maxDeg));
        if (angle <= lim || angle < 1e-6f) return q;
        const glm::vec3 axis = glm::vec3(q.x, q.y, q.z) / std::sin(angle * 0.5f);
        return glm::angleAxis(lim, glm::normalize(axis));
    };
    tw = cut(tw, maxTwistDegrees);
    sw = cut(sw, maxSwingDegrees);
    return glm::normalize(sw * tw * rest);
}

} // namespace khy
