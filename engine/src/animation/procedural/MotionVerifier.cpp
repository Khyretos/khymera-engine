// Procedural animation verifier (Kees 2026-11-23, "hardening by testing"). See khy/MotionVerifier.h
// and README.md in this folder.
//
// Learned from: A. L. Hof, M. G. J. Gazendam, W. E. Sinke, "The condition for dynamic stability",
// J. Biomechanics 38 (2005), doi 10.1016/j.jbiomech.2004.03.025 (standing: the centre of mass over
// the base of support; walking is a controlled fall, so moving bodies get the both-feet rules);
// D. A. Winter, "Biomechanics and Motor Control of Human Movement" (segment masses for the centre
// of mass, here by capsule volume).
#include "khy/MotionVerifier.h"

#include <glm/gtc/quaternion.hpp>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <map>
#include <sstream>

namespace khy {
namespace {

glm::quat rotationOf(const glm::mat4& m) {
    glm::mat3 r(m);
    for (int k = 0; k < 3; ++k) {
        const float len = glm::length(r[k]);
        if (len > 1e-8f) r[k] /= len;
    }
    return glm::normalize(glm::quat_cast(r));
}

float angleAt(const glm::vec3& a, const glm::vec3& b, const glm::vec3& c) {
    const glm::vec3 u = a - b, v = c - b;
    const float lu = glm::length(u), lv = glm::length(v);
    if (lu < 1e-6f || lv < 1e-6f) return 180.0f;
    return glm::degrees(std::acos(std::clamp(glm::dot(u / lu, v / lv), -1.0f, 1.0f)));
}

int findBone(const ModelData& rig, const char* canonical) {
    for (size_t b = 0; b < rig.bones.size(); ++b)
        if (canonicalBoneName(rig.bones[b].name) == canonical) return static_cast<int>(b);
    return -1;
}

// What to tune, by the kind and the body part. CharacterIk::Settings fields unless named.
std::string tuneFor(MotionVerifier::Kind kind, const std::string& part) {
    auto has = [&](const char* s) { return part.find(s) != std::string::npos; };
    switch (kind) {
    case MotionVerifier::Kind::Joint:
        if (has("calf") || has("knee")) return "tall.reach, footLock.maxStretch / maxStretchSingle, feet.maxDrop, stairStandReach (the leg's stretch and how low the hips go)";
        if (has("hip")) return "on stairs StairGait (maxReach, the treads a step: a foot left far behind), footLock.maxStretchSingle, strideScale; the clip itself";
        if (has("thigh")) return "balance.aheadMax, footLock.maxStretchSingle, strideScale (how far a leg reaches out)";
        if (has("foot") || has("ball")) return "footContactTilt, feet.maxTilt (how far a sole turns to the ground)";
        if (has("upperarm") || has("lowerarm") || has("hand") || has("elbow")) return "arm (ArmLimits), the hand's target (grip, hand() point), avoid (BodyAvoid)";
        if (has("spine")) return "lean, maxLean, turn.maxTwist, turn.spine/chest shares";
        if (has("neck") || has("head")) return "turn.maxTwist, turn.neck/head shares, the look target";
        if (has("clavicle")) return "arm (ArmLimits) shoulder girdle, the hand's target height";
        return "the clip itself (AnimEdits limits in the editor)";
    case MotionVerifier::Kind::Overlap:
        if (has("held")) return "the item's grip and turn (player.hold grip/support, holdAdjust), avoid.held capsules, the swing's path";
        return "avoid (BodyAvoid: margin, swivel), arm (ArmLimits), the hand's target (it is inside the body)";
    case MotionVerifier::Kind::Grip:
        return "the grip on the item (player.hold grip/support, interactions.json grab point), arm (ArmLimits: the hand can't get there)";
    case MotionVerifier::Kind::Through:
        if (has("held")) return "the swing's path and the item's turn (keepHeldOutOfBody for walls too), the body stepping back from the wall";
        return "the limb's IK against the world (CharacterIk hand/foot probes), BodyAvoid for walls, the body's distance to the wall (capsule radius)";
    case MotionVerifier::Kind::Crossed:
        return "the feet's yaw on a turn (turnTo, footLock.crossRelease/stepAround: a locked foot left behind on the other side), the clip's stride width, the stance width";
    case MotionVerifier::Kind::Socket:
        return "the hand's grip on the item must stay put: the item follows the hands (or the hands their sockets), no grip that slides along the handle";
    case MotionVerifier::Kind::Reach:
        return "the target's place (out of the limb's reach), arm (ArmLimits), handBlend/footBlend, the body stepping or leaning closer";
    case MotionVerifier::Kind::Balance:
        return "balance.aheadMax, steady.shiftMax/bodyKg (held weight), tall.*, footLock (where the feet are held), the clip's start";
    case MotionVerifier::Kind::Airborne:
        return "footLock.transferWait, footLock.weightTransfer, the first-frame stance, balance (a foot must stay down below a run's pace)";
    case MotionVerifier::Kind::Footing:
        return "on stairs StairGait settings (margin, heelBack/toeFront, clearance), else feet.soleSnap, the foot probes (FootFloor ball and ankle), footLock";
    case MotionVerifier::Kind::ToeTip:
        return "toeBendMax/toeBendReach/toeBendSpeed (CharacterIk::bendToes), on stairs the tread's depth and StairGait toeFront (a tip in a riser is further in than a toe can bend out)";
    case MotionVerifier::Kind::Fluidity:
        return "on stairs StairGait (cadence, the steps planned ahead, treads a step), footLock.releaseTime, tall.riseHalfLife, the clip's speed (stride warp)";
    case MotionVerifier::Kind::Floating:
        return "footLock (the height a hold keeps: edgeFix moves it over a lower tread), footLock.groundSettle/settleDrop, FootFloor, the stance state (planted) on a jog";
    case MotionVerifier::Kind::Twitch:
        return "footLock.releaseTime/releaseSpeed, tall.riseHalfLife/dropHalfLife, feet.smoothing, steady.halfLife, the pose rate limiter";
    default:
        return "";
    }
}

// The convex hull of points on the ground (x, z), counter-clockwise.
std::vector<glm::vec2> hull(std::vector<glm::vec2> p) {
    std::sort(p.begin(), p.end(), [](const glm::vec2& a, const glm::vec2& b) { return a.x < b.x || (a.x == b.x && a.y < b.y); });
    if (p.size() < 3) return p;
    auto cross = [](const glm::vec2& o, const glm::vec2& a, const glm::vec2& b) { return (a.x - o.x) * (b.y - o.y) - (a.y - o.y) * (b.x - o.x); };
    std::vector<glm::vec2> h(2 * p.size());
    size_t k = 0;
    for (size_t i = 0; i < p.size(); ++i) {
        while (k >= 2 && cross(h[k - 2], h[k - 1], p[i]) <= 0.0f) --k;
        h[k++] = p[i];
    }
    for (size_t i = p.size() - 1, t = k + 1; i > 0; --i) {
        while (k >= t && cross(h[k - 2], h[k - 1], p[i - 1]) <= 0.0f) --k;
        h[k++] = p[i - 1];
    }
    h.resize(k - 1);
    return h;
}

// How far `q` is outside the polygon (0 inside); a point or a segment for 1-2 points.
float outside(const std::vector<glm::vec2>& poly, const glm::vec2& q) {
    auto segDist = [](const glm::vec2& a, const glm::vec2& b, const glm::vec2& p) {
        const glm::vec2 ab = b - a;
        const float t = glm::dot(ab, ab) > 1e-12f ? std::clamp(glm::dot(p - a, ab) / glm::dot(ab, ab), 0.0f, 1.0f) : 0.0f;
        return glm::length(p - (a + ab * t));
    };
    if (poly.empty()) return 1e9f;
    if (poly.size() == 1) return glm::length(q - poly[0]);
    if (poly.size() == 2) return segDist(poly[0], poly[1], q);
    bool in = true;
    float d = 1e9f;
    for (size_t i = 0; i < poly.size(); ++i) {
        const glm::vec2 a = poly[i], b = poly[(i + 1) % poly.size()];
        if ((b.x - a.x) * (q.y - a.y) - (b.y - a.y) * (q.x - a.x) < 0.0f) in = false;
        d = std::min(d, segDist(a, b, q));
    }
    return in ? 0.0f : d;
}

bool trunk(BodyPart p) {
    return p == BodyPart::Pelvis || p == BodyPart::Belly || p == BodyPart::Chest || p == BodyPart::UpperChest || p == BodyPart::Neck || p == BodyPart::Head;
}

} // namespace

const char* MotionVerifier::kindName(Kind k) {
    switch (k) {
    case Kind::Joint: return "joint";
    case Kind::Overlap: return "overlap";
    case Kind::Grip: return "grip";
    case Kind::Reach: return "reach";
    case Kind::Balance: return "balance";
    case Kind::Airborne: return "airborne";
    case Kind::Footing: return "footing";
    case Kind::Fluidity: return "fluidity";
    case Kind::Twitch: return "twitch";
    case Kind::Floating: return "floating";
    case Kind::ToeTip: return "toe tip";
    case Kind::Socket: return "socket";
    case Kind::Through: return "through";
    case Kind::Crossed: return "crossed legs";
    default: return "?";
    }
}

MotionVerifier::MotionVerifier(const ModelData& rig, const ModelData* skinned, const AnimEdits* edits) : m_rig(&rig) {
    m_body = BodyShape::fit(skinned ? *skinned : rig);
    m_twitch = TwitchMeter(rig);
    const size_t n = rig.bones.size();
    m_restRot.resize(n);
    m_axis.resize(n);
    m_jointLimit.resize(n);
    m_name.resize(n);
    for (size_t b = 0; b < n; ++b) {
        m_restRot[b] = rotationOf(rig.bones[b].localRest);
        m_axis[b] = boneAxis(rig, static_cast<int>(b));
        m_jointLimit[b] = edits ? edits->limit(rig.bones[b].name) : defaultJointLimit(rig.bones[b].name);
        m_name[b] = canonicalBoneName(rig.bones[b].name);
    }
    m_pelvis = findBone(rig, "pelvis");
    m_spine = findBone(rig, "spine_03");
    if (m_spine < 0) m_spine = findBone(rig, "spine_02");
    if (m_spine < 0) m_spine = findBone(rig, "spine_01");
    const char* thigh[2] = { "thigh_l", "thigh_r" }, *calf[2] = { "calf_l", "calf_r" }, *foot[2] = { "foot_l", "foot_r" }, *ball[2] = { "ball_l", "ball_r" };
    const char* ua[2] = { "upperarm_l", "upperarm_r" }, *la[2] = { "lowerarm_l", "lowerarm_r" }, *hand[2] = { "hand_l", "hand_r" };
    const std::vector<glm::mat4> rest = computeRestPose(rig);
    for (int i = 0; i < 2; ++i) {
        m_thigh[i] = findBone(rig, thigh[i]);
        m_calf[i] = findBone(rig, calf[i]);
        m_foot[i] = findBone(rig, foot[i]);
        m_ball[i] = findBone(rig, ball[i]);
        m_upperArm[i] = findBone(rig, ua[i]);
        m_lowerArm[i] = findBone(rig, la[i]);
        m_hand[i] = findBone(rig, hand[i]);
        if (m_foot[i] >= 0) m_ankleRest[i] = rest[static_cast<size_t>(m_foot[i])][3].y;
        if (m_ball[i] >= 0) m_ballRest[i] = rest[static_cast<size_t>(m_ball[i])][3].y;
        // The toe tip (task 46): the ball's child bone when the rig has one (ball_leaf_l), else a point past the ball. Its height at rest
        // (the foot flat) is what a flat sole has it above the ground.
        if (m_ball[i] >= 0 && m_foot[i] >= 0) {
            m_tipRest[i] = m_ballRest[i] + (m_ballRest[i] - m_ankleRest[i]) * Limits().toeTip;
            for (size_t b = 0; b < rig.bones.size(); ++b)
                if (rig.bones[b].parent == m_ball[i]) {
                    m_leaf[i] = static_cast<int>(b);
                    m_tipRest[i] = rest[b][3].y;
                    break;
                }
        }
    }
    m_forward = modelForward(rig);
}

void MotionVerifier::clear() {
    m_frames = m_framesBad = 0;
    m_v.clear();
    m_lastLine.clear();
    if (m_rig) m_twitch = TwitchMeter(*m_rig);
    m_twitchOverBefore = 0;
    m_haveVel = false;
    m_havePelvis = m_pelvisVelOk = false;
    m_bothDownFor = 0.0f;
    m_keptSum = 0.0;
    m_keptFrames = 0;
    m_keptMin = 1.0f;
    m_clock = 0.0;
    m_lastLanding = -1.0;
    m_gapMean = 0.0f;
    m_gapSum = m_gapSq = 0.0;
    m_gaps = 0;
    m_wasDown[0] = m_wasDown[1] = true;
}

void MotionVerifier::add(Kind kind, const std::string& part, float over, float limit, const char* unit, const std::string& context) {
    char buf[96];
    std::snprintf(buf, sizeof(buf), "%s%s %s %.3g %s past", m_lastLine.empty() ? "" : ", ", kindName(kind), part.c_str(), double(over), unit);
    m_lastLine += buf;
    for (Violation& v : m_v) {
        if (v.kind != kind || v.part != part) continue;
        ++v.frames;
        if (over > v.worst) {
            v.worst = over;
            v.worstFrame = m_frames;
            v.context = context;
        }
        return;
    }
    Violation v;
    v.kind = kind;
    v.part = part;
    v.frames = 1;
    v.firstFrame = v.worstFrame = m_frames;
    v.worst = over;
    v.limit = limit;
    v.unit = unit;
    v.context = context;
    v.tune = tuneFor(kind, part);
    m_v.push_back(std::move(v));
}

int MotionVerifier::feed(const Frame& fr) {
    m_lastLine.clear();
    if (!m_rig || !fr.pose || fr.pose->size() != m_rig->bones.size()) return 0;
    const ModelData& rig = *m_rig;
    const Pose& pose = *fr.pose;
    const Limits& L = m_limits;
    bool kinds[static_cast<int>(Kind::Count)] = {};
    auto flag = [&](Kind k, const std::string& part, float over, float limit, const char* unit) {
        add(k, part, over, limit, unit, fr.context);
        kinds[static_cast<int>(k)] = true;
    };
    const std::vector<glm::mat4> model = poseToModel(rig, pose);
    auto world = [&](int b) { return glm::vec3(fr.toWorld * model[static_cast<size_t>(b)][3]); };
    glm::mat3 rot(fr.toWorld);
    for (int k = 0; k < 3; ++k)
        if (glm::length(rot[k]) > 1e-8f) rot[k] = glm::normalize(rot[k]);
    glm::vec3 forward = rot * m_forward;
    forward.y = 0.0f;
    forward = glm::length(forward) > 1e-6f ? glm::normalize(forward) : glm::vec3(0, 0, 1);

    // Joints: each bone's swing and twist from its rest turn, within its range.
    for (size_t b = 0; b < pose.size(); ++b) {
        const JointLimit& lim = m_jointLimit[b];
        if (lim.swing >= 180.0f && lim.twist >= 180.0f) continue;
        const JointAngles a = jointAngles(m_restRot[b], pose[b].r, m_axis[b]);
        const float over = std::max(a.swing - lim.swing, a.twist - lim.twist) - L.jointSlack;
        if (over > 0.0f) flag(Kind::Joint, m_name[b], over, a.swing - lim.swing > a.twist - lim.twist ? lim.swing : lim.twist, "deg");
    }
    // Knees: no tighter than their stop, never the wrong way (the knee behind the hip-ankle line,
    // with the leg bent). Elbows: no tighter than their stop.
    for (int i = 0; i < 2; ++i) {
        const char* side = i == 0 ? "_l" : "_r";
        if (m_thigh[i] >= 0 && m_calf[i] >= 0 && m_foot[i] >= 0) {
            const glm::vec3 h = world(m_thigh[i]), k = world(m_calf[i]), a = world(m_foot[i]);
            const float knee = angleAt(h, k, a);
            if (knee < L.kneeMin) flag(Kind::Joint, std::string("knee") + side + " folded", L.kneeMin - knee, L.kneeMin, "deg");
            const glm::vec3 mid = (h + a) * 0.5f;
            const float bentWay = glm::dot(k - mid, forward);
            const float back = 180.0f - knee; // degrees of bend
            if (back > L.hyperextend && bentWay < -0.01f) flag(Kind::Joint, std::string("knee") + side + " bent backwards", back, L.hyperextend, "deg");
            // The hip: the thigh no further back than hipExtend behind the trunk's line (seen from the side).
            if (m_pelvis >= 0 && m_spine >= 0) {
                const glm::vec3 down = glm::normalize(world(m_pelvis) - world(m_spine));
                glm::vec3 ahead = forward - down * glm::dot(forward, down);
                const glm::vec3 thighDir = k - h;
                if (glm::length(ahead) > 1e-4f && glm::length(thighDir) > 1e-4f) {
                    ahead = glm::normalize(ahead);
                    const float ext = glm::degrees(std::atan2(-glm::dot(thighDir, ahead), glm::dot(thighDir, down)));
                    if (ext > L.hipExtend) flag(Kind::Joint, std::string("hip") + side + " stretched back", ext - L.hipExtend, L.hipExtend, "deg");
                }
            }
        }
        if (m_upperArm[i] >= 0 && m_lowerArm[i] >= 0 && m_hand[i] >= 0) {
            const float elbow = angleAt(world(m_upperArm[i]), world(m_lowerArm[i]), world(m_hand[i]));
            if (elbow < L.elbowMin) flag(Kind::Joint, std::string("elbow") + side + " folded", L.elbowMin - elbow, L.elbowMin, "deg");
        }
    }

    // Crossed legs (G119): the knees and ankles each on their own side of the hips' middle, the knees not past each
    // other, a bent knee pointing ahead and not in towards the other leg. Measured in the hips' frame (thigh to thigh),
    // so a turned body is judged from its own hips.
    if (m_thigh[0] >= 0 && m_thigh[1] >= 0 && m_calf[0] >= 0 && m_calf[1] >= 0 && m_foot[0] >= 0 && m_foot[1] >= 0) {
        const glm::vec3 hl = world(m_thigh[0]), hr = world(m_thigh[1]);
        glm::vec3 left = hl - hr;
        left.y = 0.0f;
        if (glm::length(left) > 1e-3f) {
            left = glm::normalize(left);
            glm::vec3 ahead(-left.z, 0.0f, left.x);
            if (glm::dot(ahead, forward) < 0.0f) ahead = -ahead;
            const glm::vec3 mid = (hl + hr) * 0.5f;
            const glm::vec3 kl = world(m_calf[0]), kr = world(m_calf[1]);
            auto own = [&](int i, const glm::vec3& p) { return glm::dot(p - mid, left) * (i == 0 ? 1.0f : -1.0f); };
            for (int i = 0; i < 2; ++i) {
                const char* side = i == 0 ? "_l" : "_r";
                const glm::vec3 h = i == 0 ? hl : hr, k = i == 0 ? kl : kr, a = world(m_foot[i]);
                const float ks = own(i, k), as = own(i, a);
                if (ks < -L.crossMargin) flag(Kind::Crossed, std::string("knee") + side + " over the middle", -ks - L.crossMargin, L.crossMargin, "m");
                if (as < -L.footCross) flag(Kind::Crossed, std::string("foot") + side + " over the middle", -as - L.footCross, L.footCross, "m");
                const float bend = 180.0f - angleAt(h, k, a);
                glm::vec3 way = k - (h + a) * 0.5f;
                way.y = 0.0f;
                if (bend > L.kneeSideBend && glm::length(way) > 0.01f) {
                    way = glm::normalize(way);
                    const float inward = -glm::dot(way, left) * (i == 0 ? 1.0f : -1.0f);
                    const float off = glm::degrees(std::acos(std::clamp(glm::dot(way, ahead), -1.0f, 1.0f)));
                    if (inward > 0.0f && off > L.kneeSideways) flag(Kind::Crossed, std::string("knee") + side + " pointing in", off - L.kneeSideways, L.kneeSideways, "deg");
                }
            }
            const float ankles = glm::dot(world(m_foot[0]) - world(m_foot[1]), left);
            if (ankles < -L.crossMargin) flag(Kind::Crossed, "feet past each other", -ankles - L.crossMargin, L.crossMargin, "m");
            const float apart = glm::dot(kl - kr, left), hipWidth = glm::dot(hl - hr, left);
            if (apart < -L.crossMargin) flag(Kind::Crossed, "knees past each other", -apart - L.crossMargin, L.crossMargin, "m");
            else if (apart < L.kneeGap * hipWidth) flag(Kind::Crossed, "knees knocking", L.kneeGap * hipWidth - apart, L.kneeGap * hipWidth, "m");
        }
    }

    // Overlaps: arms in the trunk, and what the hands hold in the body.
    if (m_body.valid()) {
        std::vector<Capsule> caps = m_body.posed(model);
        for (Capsule& c : caps) {
            c.a = glm::vec3(fr.toWorld * glm::vec4(c.a, 1.0f));
            c.b = glm::vec3(fr.toWorld * glm::vec4(c.b, 1.0f));
            c.radius *= std::max(1e-4f, glm::length(glm::vec3(fr.toWorld[1])));
        }
        const std::vector<BodyShape::Part>& parts = m_body.parts();
        for (size_t x = 0; x < parts.size(); ++x) {
            const BodyPart px = parts[x].part;
            const bool armL = isArmPart(px, true), armR = isArmPart(px, false);
            if (!armL && !armR) continue;
            // The hand and forearm only against the trunk; the upper arm against all but the chest
            // it hangs from (its capsule starts in the shoulder).
            for (size_t y = 0; y < parts.size(); ++y) {
                const BodyPart py = parts[y].part;
                if (!trunk(py)) continue;
                if ((px == BodyPart::UpperArmL || px == BodyPart::UpperArmR) && py != BodyPart::Pelvis && py != BodyPart::Belly) continue;
                glm::vec3 push;
                const float o = capsuleOverlap(caps[x], caps[y], push);
                if (o > L.overlap) flag(Kind::Overlap, std::string(bodyPartName(px)) + " in " + bodyPartName(py), o - L.overlap, L.overlap, "m");
            }
        }
        // Legs through each other (G119 round 5): each shin against the other shin and the other thigh.
        auto legOf = [](BodyPart p) { return p == BodyPart::ThighL || p == BodyPart::CalfL ? 0 : p == BodyPart::ThighR || p == BodyPart::CalfR ? 1 : -1; };
        for (size_t x = 0; x < parts.size(); ++x) {
            const BodyPart px = parts[x].part;
            if (px != BodyPart::CalfL && px != BodyPart::CalfR) continue;
            for (size_t y = 0; y < parts.size(); ++y) {
                const BodyPart py = parts[y].part;
                if (legOf(py) < 0 || legOf(py) == legOf(px) || (py == BodyPart::CalfL && px == BodyPart::CalfR)) continue; // each shin pair once
                glm::vec3 push;
                const float reach = caps[x].radius + caps[y].radius, o = capsuleOverlap(caps[x], caps[y], push);
                const float lines = reach - o, limit = L.legThrough * reach;
                if (o > 0.0f && lines < limit)
                    flag(Kind::Crossed, std::string(bodyPartName(px)) + " through " + bodyPartName(py), limit - lines, limit, "m");
            }
        }
        for (size_t hI = 0; hI < fr.held.size(); ++hI) {
            for (size_t y = 0; y < parts.size(); ++y) {
                const BodyPart py = parts[y].part;
                // The holding hand and its forearm hold it: they may touch it.
                const bool holder = (fr.heldBy != 1 && (py == BodyPart::HandL || py == BodyPart::ForearmL)) ||
                                    (fr.heldBy != 0 && (py == BodyPart::HandR || py == BodyPart::ForearmR));
                if (holder) continue;
                glm::vec3 push;
                const float o = capsuleOverlap(fr.held[hI], caps[y], push);
                if (o > L.heldOverlap) flag(Kind::Overlap, std::string("held item in ") + bodyPartName(py), o - L.heldOverlap, L.heldOverlap, "m");
            }
        }
    }

    // R11: limbs and what the hands hold never in a wall or the floor. Each line cut short at both ends, asked both ways:
    // the share between the two hits is inside the solid (a thin wall crossed, or an end buried in it).
    if (fr.solid) {
        auto inside = [&](glm::vec3 a, glm::vec3 b) {
            const float len = glm::length(b - a);
            if (len <= 2.0f * L.throughTrim + 1e-3f) return 0.0f;
            const glm::vec3 d = (b - a) / len;
            a += d * L.throughTrim;
            b -= d * L.throughTrim;
            const float l = len - 2.0f * L.throughTrim;
            float f1 = 1.0f, f2 = 1.0f;
            const bool in1 = fr.solid(a, b, f1), in2 = fr.solid(b, a, f2);
            if (!in1 && !in2) return 0.0f;
            if (in1 && in2) return std::max(0.0f, l * (1.0f - std::clamp(f1, 0.0f, 1.0f) - std::clamp(f2, 0.0f, 1.0f)));
            return l * (1.0f - std::clamp(in1 ? f1 : f2, 0.0f, 1.0f)); // one end is in it: from the hit to that end
        };
        auto check = [&](int from, int to, const char* name, const char* side) {
            if (from < 0 || to < 0) return;
            const float d = inside(world(from), world(to));
            if (d > L.through) flag(Kind::Through, std::string(name) + side + " in a wall", d - L.through, L.through, "m");
        };
        for (int i = 0; i < 2; ++i) {
            const char* side = i == 0 ? "_l" : "_r";
            check(m_upperArm[i], m_lowerArm[i], "upperarm", side);
            check(m_lowerArm[i], m_hand[i], "lowerarm", side);
            check(m_thigh[i], m_calf[i], "thigh", side);
            check(m_calf[i], m_foot[i], "calf", side);
        }
        for (const Capsule& c : fr.held) {
            const float d = inside(c.a, c.b);
            if (d > L.through) flag(Kind::Through, "held item in a wall", d - L.through, L.through, "m");
        }
    }

    // Grips and IK targets.
    for (const Target& t : fr.grips) {
        const int b = m_hand[t.side == 0 ? 0 : 1];
        if (b < 0) continue;
        const float tol = t.tolerance >= 0.0f ? t.tolerance : L.grip;
        const float d = glm::length(world(b) - t.point);
        if (d > tol) flag(Kind::Grip, std::string(t.side == 0 ? "hand_l" : "hand_r") + (t.what.empty() ? "" : " off " + t.what), d - tol, tol, "m");
    }
    for (const Socket& sk : fr.sockets) {
        const int b = m_hand[sk.side == 0 ? 0 : 1];
        if (b < 0) continue;
        const float tol = sk.tolerance >= 0.0f ? sk.tolerance : L.socket;
        const float d = glm::length(glm::vec3(glm::inverse(sk.item) * glm::vec4(world(b), 1.0f)) - sk.local);
        if (d > tol) flag(Kind::Socket, std::string(sk.side == 0 ? "hand_l" : "hand_r") + (sk.what.empty() ? " moved on the item" : " moved on the " + sk.what), d - tol, tol, "m");
    }
    for (int list = 0; list < 2; ++list) {
        for (const Target& t : list == 0 ? fr.handTargets : fr.footTargets) {
            const int b = list == 0 ? m_hand[t.side == 0 ? 0 : 1] : m_foot[t.side == 0 ? 0 : 1];
            if (b < 0) continue;
            const float tol = t.tolerance >= 0.0f ? t.tolerance : L.reach;
            const float d = glm::length(world(b) - t.point);
            ++m_contactN[list];
            m_contactSum[list] += double(d);
            m_contactWorst[list] = std::max(m_contactWorst[list], d);
            const std::string limb = list == 0 ? (t.side == 0 ? "hand_l" : "hand_r") : (t.side == 0 ? "foot_l" : "foot_r");
            if (d > tol) flag(Kind::Reach, limb + (t.what.empty() ? "" : " to " + t.what), d - tol, tol, "m");
        }
    }

    // Feet down: given, or from the ground under the soles.
    bool down[2] = { false, false };
    bool touching[2] = { false, false }; // the sole is on the ground, whatever the clip says (a foot barely lifted still carries weight)
    for (int i = 0; i < 2; ++i) {
        if (fr.feetDown >= 0) down[i] = (fr.feetDown >> i) & 1;
        if (fr.feetDown >= 0 && !fr.ground) continue;
        if (fr.feetDown >= 0 && down[i]) continue;
        if (!fr.ground || m_foot[i] < 0) continue;
        const float scaleY = std::max(1e-4f, glm::length(glm::vec3(fr.toWorld[1])));
        const glm::vec3 a = world(m_foot[i]);
        const glm::vec3 b = m_ball[i] >= 0 ? world(m_ball[i]) : a;
        glm::vec3 hit, n;
        const bool ga = fr.ground(a + glm::vec3(0, 0.3f, 0), hit, n);
        const float soleA = ga ? a.y - hit.y - m_ankleRest[i] * scaleY : 1e9f;
        const bool gb = fr.ground(b + glm::vec3(0, 0.3f, 0), hit, n);
        const float soleB = gb ? b.y - hit.y - m_ballRest[i] * scaleY : 1e9f;
        if (fr.feetDown >= 0) touching[i] = std::min(soleA, soleB) < L.soleDown;
        else down[i] = std::min(soleA, soleB) < L.soleDown;
    }
    for (int i = 0; i < 2; ++i) touching[i] = touching[i] || down[i];
    // Footing: no sole into the ground; no standing foot half off an edge (its heel and ball over
    // ground at two heights: the heel hanging off a tread, the toes over the step below).
    if (fr.ground) {
        const float scaleY = std::max(1e-4f, glm::length(glm::vec3(fr.toWorld[1])));
        for (int i = 0; i < 2; ++i) {
            if (m_foot[i] < 0) continue;
            const glm::vec3 a = world(m_foot[i]);
            const glm::vec3 b = m_ball[i] >= 0 ? world(m_ball[i]) : a;
            glm::vec3 ha, hb, n;
            const bool ga = fr.ground(a + glm::vec3(0, 0.3f, 0), ha, n);
            const bool gb = fr.ground(b + glm::vec3(0, 0.3f, 0), hb, n);
            const std::string foot = i == 0 ? "foot_l" : "foot_r";
            const float sinkA = ga ? ha.y - (a.y - m_ankleRest[i] * scaleY) : 0.0f;
            const float sinkB = gb ? hb.y - (b.y - m_ballRest[i] * scaleY) : 0.0f;
            if (std::max(sinkA, sinkB) > L.sink)
                flag(Kind::Footing, foot + (sinkA >= sinkB ? " heel into the ground" : " toes into the ground"), std::max(sinkA, sinkB) - L.sink, L.sink, "m");
            // The toe tip (task 46): past the ball by `toeTip` of the ankle-to-ball length along the foot, pitch and all; a sole turned
            // up on its ball at push-off puts the tip into the ground unless the toes bend (flat, the tip is at its rest height).
            if (m_ball[i] >= 0) {
                const glm::vec3 tip = m_leaf[i] >= 0 ? world(m_leaf[i]) : b + (b - a) * L.toeTip;
                glm::vec3 ht;
                if (fr.ground(tip + glm::vec3(0, 0.3f, 0), ht, n)) {
                    const float sinkT = ht.y - (tip.y - m_tipRest[i] * scaleY);
                    m_tipSinkWorst = std::max(m_tipSinkWorst, sinkT);
                    if (sinkT > L.tipSink) flag(Kind::ToeTip, foot + " into the ground", sinkT - L.tipSink, L.tipSink, "m");
                }
            }
            // Floating: stands (the lock or the clip has it down), yet both its heel and its ball are well over the ground
            // under them, frame after frame (a hold keeping the height of a tread the foot no longer stands on).
            const float overA = ga ? (a.y - m_ankleRest[i] * scaleY) - ha.y : 0.0f, overB = gb ? (b.y - m_ballRest[i] * scaleY) - hb.y : 0.0f;
            float over = ga && gb ? std::min(overA, overB) : 0.0f;
            if (over > L.floating && m_ball[i] >= 0) { // (a heel on the upper tread's edge, the toes over the drop, is standing)
                glm::vec3 along = b - a;
                along.y = 0.0f;
                if (glm::length(along) > 1e-4f) {
                    const glm::vec3 heel = a - glm::normalize(along) * (0.54f * glm::length(along));
                    glm::vec3 hh;
                    if (fr.ground(heel + glm::vec3(0, 0.3f, 0), hh, n)) over = std::min(over, (a.y - m_ankleRest[i] * scaleY) - hh.y);
                }
            }
            m_floatFor[i] = down[i] && over > L.floating ? m_floatFor[i] + 1 : 0;
            if (m_floatFor[i] > L.floatFrames) flag(Kind::Floating, foot + " floating over the ground", over - L.floating, L.floating, "m");
            if (down[i] && ga && gb && std::abs(ha.y - hb.y) > L.edgeDrop)
                flag(Kind::Footing, foot + " half off an edge", std::abs(ha.y - hb.y) - L.edgeDrop, L.edgeDrop, "m");
        }
    }
    const float speed = glm::length(glm::vec2(fr.velocity.x, fr.velocity.z));
    // Time since the body last stood (a start leans into its first step: the feet are behind for a while after the pace is reached).
    m_sinceStanding = speed < L.standSpeed ? 0.0f : m_sinceStanding + fr.dt;
    m_sinceMoving = speed >= L.standSpeed ? 0.0f : m_sinceMoving + fr.dt;
    // Speeding up or slowing down along the way (m/s^2): a start leans into a fall forward (the
    // feet land behind the centre of mass), a stop plants them ahead. Both are balance, not its loss.
    float accel = 0.0f;
    if (m_haveVel && fr.dt > 0.0f && speed > 1e-3f) accel = glm::dot((fr.velocity - m_lastVel) / fr.dt, fr.velocity / speed);
    else if (m_haveVel && fr.dt > 0.0f) accel = glm::length(fr.velocity - m_lastVel) / fr.dt;
    m_lastVel = fr.velocity;
    m_haveVel = true;
    if (!fr.airOk) {
        // Both feet up is the clip's own flight (a jog's stride while the body is still speeding up
        // to its pace) when the clip's feet are both up over the ground too: the layers added none.
        bool clipFlight = false;
        if (fr.clip && fr.ground && m_foot[0] >= 0 && m_foot[1] >= 0) {
            const std::vector<glm::mat4> cm = poseToModel(rig, *fr.clip);
            const float scaleY = std::max(1e-4f, glm::length(glm::vec3(fr.toWorld[1])));
            clipFlight = true;
            for (int i = 0; i < 2; ++i) {
                const glm::vec3 a(fr.toWorld * cm[static_cast<size_t>(m_foot[i])][3]);
                glm::vec3 hit, n;
                if (!fr.ground(a + glm::vec3(0, 0.3f, 0), hit, n) || a.y - hit.y - m_ankleRest[i] * scaleY < L.soleDown) clipFlight = false;
            }
        }
        if (!down[0] && !down[1] && speed < L.runSpeed && !clipFlight && m_foot[0] >= 0 && m_foot[1] >= 0) flag(Kind::Airborne, "both feet up", 1.0f, 0.0f, "frame");
        // Balance: the centre of mass from the body's capsules (their volumes as the mass).
        glm::vec3 com(0.0f);
        float mass = 0.0f;
        if (m_body.valid()) {
            for (const BodyShape::Part& p : m_body.parts()) {
                const Capsule c = m_body.posed(p, model);
                const float len = glm::length(c.b - c.a);
                const float vol = 3.14159265f * c.radius * c.radius * (len + 4.0f / 3.0f * c.radius);
                com += vol * glm::vec3(fr.toWorld * glm::vec4((c.a + c.b) * 0.5f, 1.0f));
                mass += vol;
            }
        }
        if (mass > 0.0f) com /= mass;
        else if (m_pelvis >= 0) com = world(m_pelvis);
        if ((down[0] || down[1]) && (mass > 0.0f || m_pelvis >= 0)) {
            if (speed < L.standSpeed && std::abs(accel) < L.steadyAccel) {
                std::vector<glm::vec2> pts;
                for (int i = 0; i < 2; ++i) {
                    if (!touching[i] || m_foot[i] < 0) continue;
                    const glm::vec3 a = world(m_foot[i]);
                    const glm::vec3 b = m_ball[i] >= 0 ? world(m_ball[i]) : a + forward * 0.12f;
                    const glm::vec3 heel = a - (b - a) * 0.4f;
                    const glm::vec3 toe = b + (b - a) * 0.35f;
                    const glm::vec3 side = glm::normalize(glm::cross(glm::vec3(0, 1, 0), glm::length(b - a) > 1e-4f ? b - a : forward)) * 0.045f;
                    for (const glm::vec3& p : { heel + side, heel - side, toe + side, toe - side }) pts.emplace_back(p.x, p.z);
                }
                const float out = outside(hull(pts), glm::vec2(com.x, com.z));
                if (out > L.standMargin && m_sinceMoving > L.stopTime) flag(Kind::Balance, "centre of mass off the feet", out - L.standMargin, L.standMargin, "m");
            } else if (speed >= L.standSpeed) {
                // Moving: walking is a controlled fall, so the centre of mass leaves the feet's area
                // every step. The hard rules: never both feet ahead of it (falling back), never
                // both behind it (falling forward) by more than feetAhead.
                const glm::vec3 way = glm::normalize(glm::vec3(fr.velocity.x, 0.0f, fr.velocity.z));
                if (m_foot[0] >= 0 && m_foot[1] >= 0) {
                    const float a0 = glm::dot(world(m_foot[0]) - com, way), a1 = glm::dot(world(m_foot[1]) - com, way);
                    // (Slowing hard both may go ahead: a stop. Speeding up, or at a run, the feet land
                    // behind the leaning body: a start, a sprint.)
                    if (std::min(a0, a1) > L.feetAhead && accel > -L.steadyAccel)
                        flag(Kind::Balance, "both feet ahead", std::min(a0, a1) - L.feetAhead, L.feetAhead, "m");
                    if (const float behind = fr.onStairs ? L.feetBehindStairs : L.feetBehind; std::max(a0, a1) < -behind && accel < L.steadyAccel && speed < L.runSpeed && m_sinceStanding > L.startTime)
                        flag(Kind::Balance, "both feet behind", -std::max(a0, a1) - behind, behind, "m");
                }
            }
        }
    }

    // Fluidity (Kees 2026-11-24: "the continuous motion without stopping"): the hips keep the body's
    // pace (smoothed over about 0.1 s: a stride's own surge is fine, a hold-back is not), and the feet
    // never stand still together at a walk's pace or faster (stop and decide).
    if (m_pelvis >= 0 && fr.dt > 0.0f) {
        const glm::vec3 hips = world(m_pelvis);
        if (m_havePelvis) {
            const glm::vec3 v = (hips - m_lastPelvis) / fr.dt;
            const float a = 1.0f - std::exp(-fr.dt * 0.69314718f / 0.1f);
            m_pelvisVel = m_pelvisVelOk ? m_pelvisVel + (v - m_pelvisVel) * a : v;
            m_bodyVel = m_pelvisVelOk ? m_bodyVel + (fr.velocity - m_bodyVel) * a : fr.velocity; // the same smoothing: a start is no lag
            m_pelvisVelOk = true;
        }
        m_lastPelvis = hips;
        m_havePelvis = true;
        if (m_pelvisVelOk && speed > L.fluidSpeed && !fr.airOk) {
            const glm::vec3 dir = glm::normalize(glm::vec3(fr.velocity.x, 0.0f, fr.velocity.z));
            // The pace along the way it goes now, smoothed: after the body turns round (a stop that steps back to its stance point,
            // Chaos Buddies 2026-11-25: root 0.3 m/s forward, then -1 m/s) the smoothed pace still points the old way and is
            // negative along the new one; the hips (which follow the root, 2 cm a frame like it) were then "held back 17x".
            // Not a hold-back: skipped until the smoothing has caught up with the new direction.
            const float paceAlong = glm::dot(m_bodyVel, dir);
            const float pace = std::max(0.1f, paceAlong);
            const float kept = glm::dot(m_pelvisVel, dir) / pace;
            if (paceAlong >= 0.5f * L.fluidSpeed) {
                m_keptSum += double(kept);
                ++m_keptFrames;
                m_keptMin = std::min(m_keptMin, kept);
                if (kept < 1.0f - L.speedDip) flag(Kind::Fluidity, "hips held back", (1.0f - L.speedDip) - kept, 1.0f - L.speedDip, "of the pace");
            }
        }
        // The step rhythm: the time between one foot landing and the next. A step that comes much
        // later than the ones before it is a hold-back ("it needs to make a decision", Kees).
        m_clock += double(fr.dt);
        for (int i = 0; i < 2; ++i) {
            if (down[i] && !m_wasDown[i] && speed > L.fluidSpeed && !fr.airOk) {
                if (m_lastLanding >= 0.0) {
                    const float gap = static_cast<float>(m_clock - m_lastLanding);
                    if (m_gapMean > 0.0f && gap > L.stepLate * m_gapMean)
                        flag(Kind::Fluidity, "a step held back", gap / m_gapMean - L.stepLate, L.stepLate, "x the usual step");
                    m_gapMean = m_gapMean > 0.0f ? m_gapMean + (gap - m_gapMean) * 0.3f : gap;
                    m_gapSum += double(gap);
                    m_gapSq += double(gap) * double(gap);
                    ++m_gaps;
                }
                m_lastLanding = m_clock;
            }
            m_wasDown[i] = down[i];
        }
        if (speed <= L.fluidSpeed || fr.airOk) m_lastLanding = -1.0;
        const bool still = down[0] && down[1] && speed > L.fluidSpeed && !fr.airOk;
        m_bothDownFor = still ? m_bothDownFor + fr.dt : 0.0f;
        if (m_bothDownFor > L.pauseTime) flag(Kind::Fluidity, "both feet stopped at pace", m_bothDownFor - L.pauseTime, L.pauseTime, "s");
    }

    // Twitches: past the clip's own motion.
    if (fr.clip && fr.clip->size() == pose.size()) {
        m_twitch.limits() = L.twitch;
        m_twitch.feed(rig, *fr.clip, pose, fr.dt, fr.toWorld);
        if (m_twitch.framesOver() > m_twitchOverBefore) {
            // Each joint past a limit: "hand_r 3.1 m/s 140 m/s^2, calf_l 1.2 m/s 75 m/s^2". The amount
            // is the sharper of the two, as a share past its limit (0.5: 50 % over).
            std::istringstream in(m_twitch.lastOver());
            std::string item;
            while (std::getline(in, item, ',')) {
                std::istringstream w(item);
                std::string joint, u1, u2;
                float sp = 0.0f, ac = 0.0f;
                w >> joint >> sp >> u1 >> ac >> u2;
                if (joint.empty()) continue;
                const float overSpeed = L.twitch.speed > 0.0f ? sp / L.twitch.speed - 1.0f : 0.0f;
                const float overAccel = L.twitch.accel > 0.0f ? ac / L.twitch.accel - 1.0f : 0.0f;
                if (overAccel >= overSpeed) flag(Kind::Twitch, joint + " acceleration", ac - L.twitch.accel, L.twitch.accel, "m/s^2");
                else flag(Kind::Twitch, joint + " speed", sp - L.twitch.speed, L.twitch.speed, "m/s");
            }
        }
        m_twitchOverBefore = m_twitch.framesOver();
    }

    int n = 0;
    for (bool k : kinds) n += k ? 1 : 0;
    ++m_frames;
    if (n) ++m_framesBad;
    return n;
}

uint64_t MotionVerifier::Report::count(Kind k) const {
    uint64_t c = 0;
    for (const Violation& v : violations)
        if (v.kind == k) c += v.frames;
    return c;
}

MotionVerifier::Report MotionVerifier::report() const {
    Report r;
    r.frames = m_frames;
    r.framesBad = m_framesBad;
    r.violations = m_v;
    r.speedKept = m_keptFrames ? m_keptSum / double(m_keptFrames) : 1.0;
    r.speedKeptMin = m_keptMin;
    for (int k = 0; k < 2; ++k) {
        r.contactFrames[k] = m_contactN[k];
        r.contactMean[k] = m_contactN[k] ? static_cast<float>(m_contactSum[k] / double(m_contactN[k])) : 0.0f;
        r.contactWorst[k] = m_contactWorst[k];
    }
    if (m_gaps > 1) {
        const double mean = m_gapSum / double(m_gaps);
        const double var = std::max(0.0, m_gapSq / double(m_gaps) - mean * mean);
        r.stepEvenness = static_cast<float>(std::max(0.0, 1.0 - std::sqrt(var) / std::max(1e-6, mean)));
        r.steps = m_gaps;
    }
    std::sort(r.violations.begin(), r.violations.end(), [](const Violation& a, const Violation& b) {
        if (a.frames != b.frames) return a.frames > b.frames;
        return a.worst > b.worst;
    });
    return r;
}

std::string MotionVerifier::Report::text() const {
    std::ostringstream o;
    // Hard breaks (a joint, an overlap, a grip, the reach, the balance, both feet up) and twitches
    // apart, both counting: a body passes only with neither (Kees: "no twitching").
    uint64_t hard = 0;
    for (const Violation& v : violations)
        if (v.kind != Kind::Twitch && v.kind != Kind::Floating && v.kind != Kind::ToeTip) hard += v.frames;
    o << (pass() ? "PASS" : "FAIL") << ": " << frames << " frames, " << framesBad << " with a violation (" << hard << " hard-break frames, "
      << count(Kind::Twitch) << " twitch frames, " << count(Kind::Floating) << " floating, summed over body parts)";
    char kept[192];
    std::snprintf(kept, sizeof(kept), "; fluidity: the hips kept %.0f%% of the pace (least %.0f%%), steps %.0f%% even over %llu", 100.0 * speedKept,
                  100.0 * double(speedKeptMin), 100.0 * double(stepEvenness), static_cast<unsigned long long>(steps));
    o << kept;
    for (int k = 0; k < 2; ++k)
        if (contactFrames[k]) {
            char c[160];
            std::snprintf(c, sizeof(c), "; %s on their contacts: %llu frames, mean %.1f cm, worst %.1f cm", k == 0 ? "hands" : "feet", static_cast<unsigned long long>(contactFrames[k]),
                          double(contactMean[k]) * 100.0, double(contactWorst[k]) * 100.0);
            o << c;
        }
    for (const Violation& v : violations) {
        char buf[160];
        std::snprintf(buf, sizeof(buf), "\n  %-8s %-34s %5llu frames (first %llu), worst %.3g %s past %.3g at frame %llu", kindName(v.kind), v.part.c_str(),
                      static_cast<unsigned long long>(v.frames), static_cast<unsigned long long>(v.firstFrame), double(v.worst), v.unit.c_str(), double(v.limit),
                      static_cast<unsigned long long>(v.worstFrame));
        o << buf;
        if (!v.context.empty()) o << " (" << v.context << ")";
        if (!v.tune.empty()) o << "\n           tune: " << v.tune;
    }
    return o.str();
}

std::string MotionVerifier::Report::json() const {
    auto esc = [](const std::string& s) {
        std::string out;
        for (char c : s) {
            if (c == '"' || c == '\\') out += '\\';
            if (c == '\n') {
                out += "\\n";
                continue;
            }
            out += c;
        }
        return out;
    };
    std::ostringstream o;
    uint64_t hard = 0;
    for (const Violation& v : violations)
        if (v.kind != Kind::Twitch && v.kind != Kind::Floating && v.kind != Kind::ToeTip) hard += v.frames;
    o << "{\"pass\": " << (pass() ? "true" : "false") << ", \"frames\": " << frames << ", \"framesBad\": " << framesBad << ", \"hardFrames\": " << hard
      << ", \"twitchFrames\": " << count(Kind::Twitch) << ", \"speedKept\": " << speedKept << ", \"speedKeptMin\": " << speedKeptMin << ", \"stepEvenness\": " << stepEvenness << ", \"steps\": " << steps << ", \"violations\": [";
    for (size_t i = 0; i < violations.size(); ++i) {
        const Violation& v = violations[i];
        o << (i ? ", " : "") << "{\"kind\": \"" << kindName(v.kind) << "\", \"part\": \"" << esc(v.part) << "\", \"frames\": " << v.frames
          << ", \"firstFrame\": " << v.firstFrame << ", \"worstFrame\": " << v.worstFrame << ", \"worst\": " << v.worst << ", \"limit\": " << v.limit
          << ", \"unit\": \"" << v.unit << "\", \"context\": \"" << esc(v.context) << "\", \"tune\": \"" << esc(v.tune) << "\"}";
    }
    o << "]}";
    return o.str();
}

} // namespace khy
