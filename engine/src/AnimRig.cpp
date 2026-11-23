// Credit: original (two-bone IK is the law of cosines on two limb lengths; no source needed).
#include "kke/AnimRig.h"
#include "kke/Index.h"

#include "kke/DevTools.h"

#include <glm/gtc/matrix_transform.hpp>

#include <algorithm>
#include <array>
#include <cstdint>
#include <cstring>
#include <cctype>
#include <cmath>
#include <string>
#include <unordered_map>
#include <vector>

namespace kke {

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
    // KKE_SKELETON_BRANCHES=0: every bone every time, as before PF2b (an
    // A/B check: the poses must come out the same to the bit).
    static const bool branches = [] {
        const char* v = dev::env("KKE_SKELETON_BRANCHES");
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
            kept = glm::clamp(phi, lo, hi);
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
    if (!across(-up + outDir * 0.35f - fwd * 0.15f, n, e) && !across(-fwd, n, e) && !across(outDir, n, e)) e = up;
    float angle = 0.0f;
    if (goal.elbowToward) {
        glm::vec3 hint;
        if (across(*goal.elbowToward - S, n, hint)) angle = std::atan2(glm::dot(glm::cross(e, hint), n), glm::dot(e, hint));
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
    const float forearm = goal.handRotation ? glm::clamp(twist, -pron, pron) : 0.0f;
    const float rest = glm::clamp(twist - forearm, -wristTwist, wristTwist);
    const float swingAngle = 2.0f * std::acos(glm::clamp(std::abs(swing.w), 0.0f, 1.0f));
    const float bendMax = glm::radians(limits.wristBend);
    if (swingAngle > bendMax) swing = glm::slerp(glm::quat(1, 0, 0, 0), swing.w < 0.0f ? -swing : swing, bendMax / swingAngle);
    if (std::abs(rest - (twist - forearm)) > 1e-3f || swingAngle > bendMax + 1e-3f) out.limited = true;
    lowerLocal = lowerLocal * glm::angleAxis(forearm, arm.lowerAxis);
    handLocal = glm::angleAxis(rest, arm.lowerAxis) * swing * arm.handRest;

    pose[static_cast<size_t>(c.upper)].r = glm::normalize(upperLocal);
    pose[static_cast<size_t>(c.lower)].r = glm::normalize(lowerLocal);
    pose[static_cast<size_t>(c.end)].r = glm::normalize(handLocal);
    updateModelBelow(model, pose, c.upper, world);
    out.hand = positionOf(world[static_cast<size_t>(c.end)]);
    out.handRotation = rotationOf(world[static_cast<size_t>(c.end)]);
    return out;
}

// ---------------------------------------------------------------------
// Foot placement

FootPlacer::FootPlacer(const ModelData& model, const TwoBoneChain& left, const TwoBoneChain& right, int pelvis)
    : FootPlacer(model, left, right, pelvis, Settings{}) {}

FootPlacer::FootPlacer(const ModelData& model, const TwoBoneChain& left, const TwoBoneChain& right, int pelvis, const Settings& s)
    : m_left(left), m_right(right), m_pelvis(pelvis), m_s(s) {
    if (!valid()) return;
    std::vector<glm::mat4> rest(model.bones.size());
    for (size_t b = 0; b < model.bones.size(); ++b)
        rest[b] = model.bones[b].parent >= 0 ? rest[static_cast<size_t>(model.bones[b].parent)] * model.bones[b].localRest : model.bones[b].localRest;
    const TwoBoneChain* legs[2] = { &m_left, &m_right };
    for (int i = 0; i < 2; ++i) {
        const int foot = legs[i]->end;
        for (size_t b = 0; b < model.bones.size(); ++b)
            if (model.bones[b].parent == foot) {
                m_ball[i] = static_cast<int>(b);
                break;
            }
        // Heights above the lowest point of the foot at rest (the floor).
        const float ankle = positionOf(rest[static_cast<size_t>(foot)]).y;
        const float ball = m_ball[i] >= 0 ? positionOf(rest[static_cast<size_t>(m_ball[i])]).y : ankle;
        const float floor = std::min(0.0f, std::min(ankle, ball));
        m_ankleRest[i] = ankle - floor;
        m_ballRest[i] = ball - floor;
        if (m_ball[i] >= 0) {
            glm::vec3 along = positionOf(rest[static_cast<size_t>(m_ball[i])]) - positionOf(rest[static_cast<size_t>(foot)]);
            along.y = 0.0f;
            m_footFront[i] = glm::length(along) * (1.0f + m_s.tipLength);
        }
    }
    m_forward = modelForward(model);
    m_forward.y = 0.0f;
    m_forward = glm::length(m_forward) > 1e-4f ? glm::normalize(m_forward) : glm::vec3(0.0f, 0.0f, 1.0f);
}

// Task 122g: where along `forward` (m, + = further) the foot about to land at
// `landing` should come down so all of it, heel to toe, stands on one tread.
// 0 off stairs, or when no spot within planFoothold is clear.
float FootPlacer::planShift(int foot, const glm::vec3& landing, const glm::vec3& forward, const SurfaceQuery& ground, float otherFloor,
                            bool otherDown, bool* stairs, const float* keepTread, float* tread) const {
    constexpr int kHalf = 32;          // samples each way
    constexpr float kStep = 0.02f;     // m between them
    constexpr float kRiser = 0.04f;    // a jump this high between two samples is a step's edge
    constexpr float kSame = 0.015f;    // within this, one tread
    float h[2 * kHalf + 1];
    bool ok[2 * kHalf + 1];
    const float base = otherDown ? otherFloor : 0.0f;
    const float top = base + m_s.maxRaise + 0.25f;
    bool riser = false;
    for (int k = -kHalf; k <= kHalf; ++k) {
        const glm::vec3 q = landing + forward * (float(k) * kStep);
        glm::vec3 hit, n;
        const size_t j = kke::toIndex(k + kHalf);
        // Within a step's reach of the standing foot's floor (the body's own height moves through
        // the swing: what is out of reach now from the body's origin is not from the other foot).
        ok[j] = ground(glm::vec3(q.x, top, q.z), hit, n) && n.y > 0.7f && hit.y < base + m_s.maxRaise + 0.05f && hit.y > base - m_s.maxDrop - 0.05f;
        h[j] = ok[j] ? hit.y : 0.0f;
        if (j > 0 && ok[j] && ok[j - 1] && std::abs(h[j] - h[j - 1]) > kRiser) riser = true;
    }
    if (stairs) *stairs = riser;
    if (!riser) return 0.0f; // flat ground or a slope: the clip's step is fine
    const int back = static_cast<int>(std::ceil((m_s.planHeelBack + m_s.planMargin) / kStep));
    const int front = static_cast<int>(std::ceil((m_footFront[foot & 1] + m_s.planMargin) / kStep));
    const int reach = std::min(kHalf - std::max(back, front), static_cast<int>(m_s.planFoothold / kStep));
    float best = 1e9f, bestShift = 0.0f;
    for (int c = -reach; c <= reach; ++c) {
        const size_t jc = kke::toIndex(c + kHalf);
        if (!ok[jc]) continue;
        bool clear = true;
        for (int k = c - back; k <= c + front && clear; ++k) {
            const size_t j = kke::toIndex(k + kHalf);
            clear = ok[j] && std::abs(h[j] - h[jc]) < kSame;
        }
        if (!clear) continue;
        float cost = std::abs(float(c) * kStep);
        // One foot to a tread: the one the other foot stands on costs more.
        if (otherDown && std::abs(h[jc] - otherFloor) < 0.03f && std::abs(h[jc] - h[static_cast<size_t>(kHalf)]) < 0.3f) cost += 0.12f;
        // The second look keeps the first one's tread (told apart by its height over the other
        // foot's floor, which the body's rising does not change), unless it is no longer clear.
        if (keepTread && otherDown && std::abs((h[jc] - otherFloor) - *keepTread) > 0.03f) cost += 0.15f;
        if (cost < best) {
            best = cost;
            bestShift = float(c) * kStep;
            if (tread) *tread = h[jc] - base;
        }
    }
    return bestShift;
}

// Task 122g: the swing's footstep. Learns, from each landing, where the clip
// puts the ankle down and how long a swing lasts; as the foot lifts (and
// again at 40 % of the swing) predicts this landing (that spot, carried on
// by the body's motion for the rest of the swing) and plans the move there;
// grows the move over the swing. Returns this frame's move (model space).
glm::vec3 FootPlacer::planFootstep(int i, const glm::vec3& clipAnkle, float soleAbove, const SurfaceQuery& ground, float dt) {
    const bool inAir = soleAbove > 0.02f;
    if (inAir && !m_air[i]) { // lifting off: a new swing
        m_airTime[i] = 0.0f;
        m_plans[i] = 0;
        m_planStairs[i] = false;
        m_plan[i] = glm::vec3(0.0f);
        m_planApplied[i] = glm::vec3(0.0f);
    } else if (!inAir && m_air[i]) { // landing: what this swing was
        if (m_airTime[i] > 0.08f && m_airTime[i] < 1.2f)
            m_swingTime[i] = m_swingTime[i] > 0.0f ? 0.5f * (m_swingTime[i] + m_airTime[i]) : m_airTime[i];
        m_landAt[i] = clipAnkle;
        m_haveLand[i] = true;
        if (glm::length(m_planApplied[i]) > 0.005f) ++m_plannedLandings;
    }
    m_air[i] = inAir;
    if (!inAir) {
        m_planFloorOk[i] = false;
        return m_planApplied[i]; // standing where it was put down (the lock holds it there)
    }
    m_airTime[i] += dt;
    glm::vec3 v(m_bodyVelocity.x, 0.0f, m_bodyVelocity.z);
    const float speed = glm::length(v);
    const float swing = m_swingTime[i];
    if (m_haveLand[i] && swing > 0.1f && speed > 0.3f && m_plans[i] < 2 && (m_plans[i] == 0 || m_airTime[i] > 0.4f * swing)) {
        ++m_plans[i];
        const glm::vec3 forward = v / speed;
        glm::vec3 landing = m_landAt[i] + v * std::max(0.0f, swing - m_airTime[i]);
        landing.y = clipAnkle.y;
        // The other foot's floor: where it stands now (it is down while this one swings).
        float otherFloor = 0.0f;
        bool otherDown = !m_air[1 - i]; // last frame's: this frame's is not known yet for the right foot
        if (otherDown) {
            glm::vec3 hit, n;
            const glm::vec3 other = m_lastFoot[1 - i];
            otherDown = ground(glm::vec3(other.x, m_s.maxRaise + 0.25f, other.z), hit, n);
            otherFloor = hit.y;
        }
        bool stairs = false;
        float tread = 0.0f;
        const float keep = m_planTread[i];
        m_plan[i] = forward * planShift(i, landing, forward, ground, otherFloor, otherDown, &stairs, m_plans[i] > 1 && m_planStairs[i] ? &keep : nullptr, &tread);
        m_planStairs[i] = stairs;
        m_planTread[i] = tread;
        if (stairs) m_stairsAge = 0.0f;
    }
    // On stairs, the tread it will land on, looked up again each frame (the body rises and moves
    // on under it): the swing goes to that height, not to a step seen further on (apply).
    m_planFloorOk[i] = false;
    if (m_planStairs[i] && m_haveLand[i] && swing > 0.1f) {
        glm::vec3 landing = m_landAt[i] + v * std::max(0.0f, swing - m_airTime[i]) + m_plan[i];
        glm::vec3 hit, n;
        if (ground(glm::vec3(landing.x, m_s.maxRaise + 0.25f, landing.z), hit, n) && hit.y < m_s.maxRaise + 0.05f) {
            m_planFloor[i] = hit.y;
            m_planFloorOk[i] = true;
        }
    }
    const float reach = std::max(0.05f, m_s.planReach * (swing > 0.1f ? swing : 0.35f));
    const float t = glm::clamp(m_airTime[i] / reach, 0.0f, 1.0f);
    const glm::vec3 want = m_plan[i] * (t * t * (3.0f - 2.0f * t));
    // A re-plan that moves the spot eases to it (never a jump in one frame).
    m_planApplied[i] += (want - m_planApplied[i]) * (dt > 0.0f ? 1.0f - std::exp(-25.0f * dt) : 1.0f);
    return m_planApplied[i];
}

void FootPlacer::apply(const ModelData& model, Pose& pose, const GroundQuery& ground, float dt, float weight) {
    SurfaceQuery flat;
    if (ground)
        flat = [&ground](const glm::vec3& from, glm::vec3& hit, glm::vec3& normal) {
            normal = glm::vec3(0.0f, 1.0f, 0.0f);
            return ground(from, hit);
        };
    apply(model, pose, flat, dt, weight);
}

void FootPlacer::apply(const ModelData& model, Pose& pose, const SurfaceQuery& ground, float dt, float weight) {
    if (!valid()) return;
    // The ground stays where it is in the world while the body rises or sinks over it (setBodyRise).
    if (std::abs(m_bodyRise) > 1e-6f && std::abs(m_bodyRise) < 0.5f) {
        for (int i = 0; i < 2; ++i) {
            m_footOffset[i] -= m_bodyRise;
            if (m_aheadFloor[i] > -1e8f) m_aheadFloor[i] -= m_bodyRise;
        }
    }
    m_bodyRise = 0.0f;
    if (dt > 0.0f && m_stairsAge < 1e8f) m_stairsAge += dt;
    const glm::vec3 up(0.0f, 1.0f, 0.0f);
    const float maxTilt = glm::radians(m_s.maxTilt);
    glm::vec3 wantNormal[2] = { up, up };
    weight = glm::clamp(weight, 0.0f, 1.0f);
    const std::vector<glm::mat4> world = poseToModel(model, pose);
    const TwoBoneChain* legs[2] = { &m_left, &m_right };
    glm::vec3 feet[2], clipFeet[2];
    float want[2] = { 0.0f, 0.0f };
    float floorOf[2] = { 0.0f, 0.0f };   // the highest ground under the foot, unclamped
    float snap[2] = { 0.0f, 0.0f };      // how far down a nearly planted sole goes to lie flush (Settings::soleSnap)
    glm::vec3 backOff[2]{};              // a toe over the next step: the foot moves back by this (Settings::toeBackOff)
    float soleAbove[2] = { 0.0f, 0.0f }; // how high the animated sole is off its floor
    bool found[2] = { false, false };
    for (int i = 0; i < 2; ++i) {
        feet[i] = positionOf(world[static_cast<size_t>(legs[i]->end)]);
        glm::vec3 ball = m_ball[i] >= 0 ? positionOf(world[static_cast<size_t>(m_ball[i])]) : feet[i];
        soleAbove[i] = std::max(0.0f, std::min(feet[i].y - m_ankleRest[i], ball.y - m_ballRest[i]));
        clipFeet[i] = feet[i];
        if (weight <= 0.0f || !ground) continue;
        // Task 122g: the footstep planned as the foot lifted; the foot is probed, and put down, there.
        if (m_s.planFoothold > 0.0f) {
            const glm::vec3 shift = planFootstep(i, clipFeet[i], soleAbove[i], ground, dt);
            feet[i] += shift;
            ball += shift;
        }
        // Heel, ball and tip: the highest ground under any of them is the
        // foot's (stepping onto a box with the toes, it rises before they
        // would go in). The normal is the one under the ankle, else the
        // highest point's.
        glm::vec3 along(ball.x - feet[i].x, 0.0f, ball.z - feet[i].z);
        // A foot in the air also probes where its toe tip is going.
        glm::vec3 ahead(0.0f);
        if (m_haveLastFoot && dt > 0.0f && soleAbove[i] > 0.02f) {
            ahead = (clipFeet[i] - m_lastFoot[i]) * (m_s.lookAhead / dt);
            ahead.y = 0.0f;
        }
        const glm::vec3 points[4] = { feet[i] - along * m_s.heelLength, ball, ball + along * m_s.tipLength, ball + along * m_s.tipLength + ahead };
        int count = m_ball[i] >= 0 && glm::length(along) > 1e-3f ? 3 : 1;
        if (count == 3 && glm::length(ahead) > 0.01f) count = 4;
        glm::vec3 normal = up;
        glm::vec3 ballHit(0.0f), ballNormal = up;
        bool haveBall = false;
        glm::vec3 probeHit[3]{}, probeNormal[3] = { up, up, up };
        backOff[i] = glm::vec3(0.0f);
        bool probeOk[3] = { false, false, false };
        for (int k = 0; k < count; ++k) {
            const glm::vec3 at = k == 0 && count == 1 ? feet[i] : points[k];
            glm::vec3 hit, n;
            if (!ground(at + glm::vec3(0.0f, m_s.probeUp, 0.0f), hit, n)) continue;
            // Too high is a wall, not a floor for this foot; a hit where the
            // ray starts means it started inside something (toes in a wall).
            if (hit.y > m_s.maxRaise + 0.05f || hit.y > at.y + m_s.probeUp - 0.01f) continue;
            if (k < 3) {
                probeHit[k] = hit;
                probeNormal[k] = n;
                probeOk[k] = true;
            }
            if (!found[i] || hit.y > floorOf[i] + 1e-3f) {
                floorOf[i] = hit.y;
                normal = n;
            }
            found[i] = true;
            if (k == 1) {
                ballHit = hit;
                ballNormal = n;
                haveBall = true;
            }
            // A step seen ahead stays wanted for the rest of the swing (the
            // look-ahead probe flickers on and off the step's edge). Task
            // 122c: a step, not the slope going on: on a dune the ground
            // 1 m ahead is 25 cm higher, and kept for the rest of the swing
            // that height put the foot down 17 cm over the sand, where the
            // lock then held it. Ahead counts only above the plane under the
            // ball by more than a kerb.
            if (k == 3) {
                bool step = true;
                if (haveBall && ballNormal.y > 0.3f) {
                    const glm::vec3 d = hit - ballHit;
                    const float onPlane = ballHit.y - (ballNormal.x * d.x + ballNormal.z * d.z) / ballNormal.y;
                    step = hit.y > onPlane + 0.04f;
                }
                if (step) m_aheadFloor[i] = std::max(m_aheadFloor[i], hit.y);
            }
        }
        // Task 122c: on a slope the foot's floor is the plane under its ball,
        // at the ankle; heel or toe count over it only as a step (a kerb's
        // height above the plane). Before, the highest of heel, ball and toe
        // was the floor: walking up a 14 degree dune that is the toe's, and
        // the standing foot stood 5-7 cm over the sand.
        if (m_s.slopePlane && haveBall && ballNormal.y > 0.3f && count >= 3) {
            auto onPlane = [&](const glm::vec3& p) { return ballHit.y - (ballNormal.x * (p.x - ballHit.x) + ballNormal.z * (p.z - ballHit.z)) / ballNormal.y; };
            floorOf[i] = onPlane(feet[i]);
            normal = ballNormal;
            // A heel over another tread than the ball's (a stair's edge
            // under the arch): forward, until the heel is on the ball's
            // tread too, if that is near (task 122d).
            bool heelMoved = false;
            if (probeOk[0] && m_s.heelOnTread > 0.0f && soleAbove[i] < m_s.toeBackOff &&
                std::abs(probeHit[0].y - onPlane(points[0])) > 0.04f) {
                float a = 0.0f, b = 1.0f; // heel .. ball: the edge
                for (int it = 0; it < 6; ++it) {
                    const float m = (a + b) * 0.5f;
                    glm::vec3 h2, n2;
                    const glm::vec3 q = glm::mix(points[0], points[1], m);
                    const bool other = !ground(q + glm::vec3(0.0f, m_s.probeUp, 0.0f), h2, n2) || std::abs(h2.y - onPlane(q)) > 0.04f;
                    (other ? a : b) = m;
                }
                glm::vec3 fwd = points[1] - points[0];
                fwd.y = 0.0f;
                const float len = glm::length(fwd);
                const float shift = len * (a + b) * 0.5f + 0.015f;
                if (len > 1e-4f && shift <= m_s.heelOnTread) {
                    // Faded in as it comes down (all of it 3 cm over the floor, where the lock takes hold).
                    const float t = glm::clamp((m_s.toeBackOff - soleAbove[i]) / std::max(1e-3f, m_s.toeBackOff - 0.03f), 0.0f, 1.0f);
                    backOff[i] = fwd / len * shift * (t * t * (3.0f - 2.0f * t));
                    heelMoved = true;
                }
            }
            for (int k : { 0, 2 })
                if (!(k == 0 && heelMoved) && probeOk[k] && probeHit[k].y > onPlane(points[k]) + 0.04f && probeHit[k].y > floorOf[i]) {
                    // Only the toe over a higher step, the ball not (a foot
                    // coming down just short of the next stair): back off the
                    // edge instead of up onto it, where the rest of the foot
                    // would stand on air (task 122c).
                    if (k == 2 && heelMoved) continue; // both ends off the tread: the heel's move stands
                    if (k == 2 && m_s.toeBackOff > 0.0f && soleAbove[i] < m_s.toeBackOff) {
                        float a = 0.0f, b = 1.0f; // ball .. toe: the edge
                        for (int it = 0; it < 6; ++it) {
                            const float m = (a + b) * 0.5f;
                            glm::vec3 h2, n2;
                            const glm::vec3 q = glm::mix(points[1], points[2], m);
                            const bool high = ground(q + glm::vec3(0.0f, m_s.probeUp, 0.0f), h2, n2) && h2.y > onPlane(q) + 0.04f;
                            (high ? b : a) = m;
                        }
                        glm::vec3 back = points[1] - points[2];
                        back.y = 0.0f;
                        backOff[i] = back * (1.0f - (a + b) * 0.5f) + (glm::length(back) > 1e-4f ? glm::normalize(back) * 0.015f : glm::vec3(0.0f));
                        continue;
                    }
                    floorOf[i] = probeHit[k].y;
                    normal = probeNormal[k];
                }
        }
        // Task 122c: coming down, the step it is going to land on is under it
        // by now. Kept to the end of the swing, a step seen 0.3 s ahead (the
        // next tread, or the one after) put the foot down on air over the
        // one it landed on, 20 cm up (Kees: "walks like a kid" on the stairs).
        if (m_haveLastFoot && dt > 0.0f && m_s.lookAheadUntilDown && (clipFeet[i].y - m_lastFoot[i].y) / dt < -0.05f) m_aheadFloor[i] = -1e9f;
        // Task 122g: on stairs the planned landing's tread is where the swing goes (a step seen 0.3 s
        // ahead lifted the foot to the tread after it, and it came down late, landing 5-10 cm over the step).
        if (m_planFloorOk[i] && soleAbove[i] > 0.02f) m_aheadFloor[i] = m_planFloor[i];
        if (soleAbove[i] <= 0.02f) m_aheadFloor[i] = -1e9f; // planted: the swing is over
        else if (found[i] && m_aheadFloor[i] > floorOf[i]) floorOf[i] = m_aheadFloor[i];
        if (!found[i]) continue;
        want[i] = glm::clamp(floorOf[i], -m_s.maxDrop, m_s.maxRaise);
        if (m_s.soleSnap > 0.0f && soleAbove[i] < m_s.soleSnap) {
            const float t = glm::clamp(2.0f * soleAbove[i] / m_s.soleSnap - 1.0f, 0.0f, 1.0f); // 0 up to half, 1 at soleSnap
            snap[i] = soleAbove[i] * (1.0f - t * t * (3.0f - 2.0f * t)); // not the pelvis's business: a leg reaches 2 cm
        }
        // A foot in the air over higher ground clears it by the clip's swing
        // height or `swingClearance`, whichever is less, instead of lifting
        // the whole swing on top of it: a trailing foot over the step behind
        // it, walking down stairs, came up to the hip and the leg folded
        // and flipped (task 121b). It is the same as before once it lands.
        if (m_s.swingClearance >= 0.0f && soleAbove[i] > 0.02f && want[i] > 0.0f)
            want[i] = std::max(0.0f, want[i] - soleAbove[i] + std::min(soleAbove[i], m_s.swingClearance));
        // Tilt toward the slope, at most maxTilt, scaled by weight.
        const glm::vec3 axis = glm::cross(up, normal);
        const float sn = glm::length(axis);
        if (sn > 1e-4f && normal.y > 0.0f) {
            const float angle = std::min(std::atan2(sn, normal.y), maxTilt) * weight;
            wantNormal[i] = glm::angleAxis(angle, axis / sn) * up;
        }
    }
    const float wantPelvis = std::max(-m_s.maxDrop, std::min(0.0f, std::min(want[0], want[1])));
    for (int i = 0; i < 2; ++i) want[i] -= snap[i];
    const float k = dt > 0.0f ? 1.0f - std::exp(-m_s.smoothing * dt) : 1.0f;
    const float kUp = dt > 0.0f ? 1.0f - std::exp(-std::max(m_s.riseSmoothing, m_s.smoothing) * dt) : 1.0f;
    for (int i = 0; i < 2; ++i) {
        const float before = m_footOffset[i];
        m_footOffset[i] += (want[i] - m_footOffset[i]) * (want[i] > m_footOffset[i] ? kUp : k);
        // A foot in the air rises onto a step at a limited speed (a knee
        // that snaps up in one frame is a pop); a planted one at once.
        const bool inAir = soleAbove[i] > 0.02f;
        // Task 122h (Kees: "you see the character shaking a lot" on the stairs): a foot whose floor
        // comes up by more than a kerb at once is not standing on that floor yet: it is a foot
        // starting its swing with the toes still down (the clip's sole under 2 cm), slid over the
        // next tread's edge. It was put up the whole riser in one frame (16 cm, the knee 61 degrees
        // in a frame, once a step), and from a foot held below the model's origin the old limit
        // (from max(before, 0)) let it jump to the origin's height at once too. Both rise at the
        // swing's speed now, from where the foot is.
        // The rise eases in (swingRiseAccel): a near-straight knee turns fast for a little rise of
        // the foot, and 5 cm in the first frame still bent a straight standing knee 35 degrees.
        const bool stepUp = m_haveLastFoot && want[i] - before > m_s.stepUpAtOnce; // (the first frame: where it is put, at once)
        const bool limited = (inAir || stepUp) && dt > 0.0f && m_s.swingRiseSpeed > 0.0f;
        if (!limited || want[i] <= before) m_riseSpeed[i] = 0.0f;
        else m_riseSpeed[i] = m_s.swingRiseAccel > 0.0f ? std::min(m_s.swingRiseSpeed, m_riseSpeed[i] + m_s.swingRiseAccel * dt) : m_s.swingRiseSpeed;
        const float maxUp = limited ? std::max(m_riseSpeed[i], 0.05f) * dt : 1e9f;
        m_footOffset[i] = std::min(m_footOffset[i], before + maxUp);
        // Never into the ground: a sole lower than the floor under it comes
        // up at once (a planted foot); one still in the air may ease in.
        if (found[i] && weight > 0.0f) {
            const float least = std::min(want[i], floorOf[i] - soleAbove[i]) * weight;
            m_footOffset[i] = std::max(m_footOffset[i], limited ? std::min(least, before + maxUp) : least);
        }
        m_lastFoot[i] = clipFeet[i];
        m_footNormal[i] = glm::normalize(m_footNormal[i] + (wantNormal[i] - m_footNormal[i]) * k);
    }
    m_haveLastFoot = true;
    {
        float next = m_pelvisOffset + (wantPelvis - m_pelvisOffset) * k;
        if (dt > 0.0f && m_s.pelvisRiseAccel > 0.0f && next > m_pelvisOffset)
            next = std::min(next, m_pelvisOffset + (m_pelvisSpeed + m_s.pelvisRiseAccel * dt) * dt);
        // Bug 218-34 (Kees: "the hips drop at once" stepping off a kerb): down no faster than pelvisDropSpeed.
        if (dt > 0.0f && m_s.pelvisDropSpeed > 0.0f) next = std::max(next, m_pelvisOffset - m_s.pelvisDropSpeed * dt);
        m_pelvisSpeed = dt > 0.0f ? (next - m_pelvisOffset) / dt : 0.0f;
        m_pelvisOffset = next;
    }
    const bool level = m_footNormal[0].y > 0.99999f && m_footNormal[1].y > 0.99999f;
    if (level && std::abs(m_pelvisOffset) < 1e-5f && std::abs(m_footOffset[0]) < 1e-5f && std::abs(m_footOffset[1]) < 1e-5f &&
        glm::length(m_backOff[0]) < 1e-5f && glm::length(m_backOff[1]) < 1e-5f)
        return;

    // Lower the pelvis (in its parent's space).
    const int parent = model.bones[static_cast<size_t>(m_pelvis)].parent;
    const glm::mat4 parentWorld = parent >= 0 ? world[static_cast<size_t>(parent)] : glm::mat4(1.0f);
    const glm::vec3 pelvisPos = positionOf(world[static_cast<size_t>(m_pelvis)]) + glm::vec3(0.0f, m_pelvisOffset, 0.0f);
    pose[static_cast<size_t>(m_pelvis)].t = glm::vec3(glm::inverse(parentWorld) * glm::vec4(pelvisPos, 1.0f));

    // Then each leg reaches its foot's ground.
    const std::vector<glm::mat4> lowered = poseToModel(model, pose);
    for (int i = 0; i < 2; ++i) {
        const glm::vec3 hip = positionOf(lowered[static_cast<size_t>(legs[i]->upper)]);
        const glm::vec3 knee = positionOf(lowered[static_cast<size_t>(legs[i]->lower)]);
        m_backOff[i] += (backOff[i] - m_backOff[i]) * (dt > 0.0f ? 1.0f - std::exp(-30.0f * dt) : 1.0f);
        glm::vec3 target = feet[i] + glm::vec3(0.0f, m_footOffset[i], 0.0f) + m_backOff[i];
        // A foot in the air never comes closer to its hip than minReach of
        // the leg: there the knee is folded flat and its side is a guess, so
        // it flipped 50-100 degrees in a frame (task 121b: the trailing foot
        // passing under the hip as the body went down a step). Square
        // under the hip it goes down; further out, less (continuous).
        if (m_s.minReach > 0.0f && soleAbove[i] > 0.02f) {
            const glm::vec3 ankle = positionOf(lowered[static_cast<size_t>(legs[i]->end)]);
            const float rmin = m_s.minReach * (glm::length(knee - hip) + glm::length(ankle - knee));
            const float h2 = (target.x - hip.x) * (target.x - hip.x) + (target.z - hip.z) * (target.z - hip.z);
            if (h2 < rmin * rmin) {
                const float top = hip.y - std::sqrt(rmin * rmin - h2);
                if (target.y > top) {
                    target.y = top;
                    m_footOffset[i] = target.y - feet[i].y; // and it goes on from there
                }
            }
        }
        // Keep the knee bending the way the animation bends it; a
        // straight leg bends forward.
        glm::vec3 bend = knee - (hip + positionOf(lowered[static_cast<size_t>(legs[i]->end)])) * 0.5f;
        if (glm::length(bend) < 1e-3f) bend = glm::vec3(0.0f, 0.0f, 1.0f);
        solveTwoBone(model, pose, *legs[i], target, knee + glm::normalize(bend) * 0.5f);
    }

    // Finally the feet lie along the ground: the animated foot rotation
    // (from before the leg IK, which would otherwise swing it along with
    // the calf), turned in model space by the tilt from level to the slope.
    // On level ground too: a knee bent for a step would otherwise tip the
    // toes down into it.
    const std::vector<glm::mat4> solved = poseToModel(model, pose);
    for (int i = 0; i < 2; ++i) {
        const int foot = legs[i]->end, parentBone = model.bones[static_cast<size_t>(foot)].parent;
        const glm::quat tilt = rotationBetween(up, m_footNormal[i]);
        const glm::quat footModel = tilt * rotationOf(world[static_cast<size_t>(foot)]);
        const glm::quat parentModel = parentBone >= 0 ? rotationOf(solved[static_cast<size_t>(parentBone)]) : glm::quat(1, 0, 0, 0);
        pose[static_cast<size_t>(foot)].r = glm::normalize(glm::inverse(parentModel) * footModel);
    }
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

} // namespace kke

namespace kke {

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

} // namespace kke
