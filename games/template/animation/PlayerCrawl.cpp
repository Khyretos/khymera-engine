// The starter player's crawl on hands and knees (task 122d). See PlayerCrawl.h.

#include "PlayerCrawl.h"

#include <glm/gtc/constants.hpp>
#include <glm/gtc/quaternion.hpp>

#include <algorithm>
#include <cmath>
#include <string>
#include <vector>

namespace starter {

namespace {

constexpr glm::vec3 kUp(0.0f, 1.0f, 0.0f);

float fade(float dt, float rate) { return 1.0f - std::exp(-rate * std::max(0.0f, dt)); }
float smooth01(float x) {
    x = std::clamp(x, 0.0f, 1.0f);
    return x * x * (3.0f - 2.0f * x);
}
int bone(const khy::ModelData& rig, const char* name) {
    for (size_t b = 0; b < rig.bones.size(); ++b)
        if (khy::canonicalBoneName(rig.bones[b].name) == name) return static_cast<int>(b);
    return -1;
}
glm::mat3 unscaled(const glm::mat4& m) {
    glm::mat3 r(m);
    for (int i = 0; i < 3; ++i) {
        const float len = glm::length(r[i]);
        if (len > 1e-8f) r[i] /= len;
    }
    return r;
}
glm::quat rotationOf(const glm::mat4& m) { return glm::normalize(glm::quat_cast(unscaled(m))); }
glm::vec3 flat(glm::vec3 v) {
    v.y = 0.0f;
    const float len = glm::length(v);
    return len > 1e-5f ? v / len : glm::vec3(0.0f, 0.0f, -1.0f);
}
// The shortest turn taking direction a to direction b (both any length).
glm::quat turnBetween(glm::vec3 a, glm::vec3 b) {
    const float la = glm::length(a), lb = glm::length(b);
    if (la < 1e-6f || lb < 1e-6f) return glm::quat(1.0f, 0.0f, 0.0f, 0.0f);
    a /= la;
    b /= lb;
    const float d = glm::dot(a, b);
    if (d > 0.99999f) return glm::quat(1.0f, 0.0f, 0.0f, 0.0f);
    if (d < -0.99999f) {
        glm::vec3 axis = glm::cross(glm::vec3(1, 0, 0), a);
        if (glm::length(axis) < 1e-4f) axis = glm::cross(glm::vec3(0, 0, 1), a);
        return glm::angleAxis(glm::pi<float>(), glm::normalize(axis));
    }
    return glm::normalize(glm::angleAxis(std::acos(d), glm::normalize(glm::cross(a, b))));
}
float distance(const std::vector<glm::mat4>& w, int a, int b) {
    if (a < 0 || b < 0) return 0.0f;
    return glm::length(glm::vec3(w[static_cast<size_t>(a)][3]) - glm::vec3(w[static_cast<size_t>(b)][3]));
}

// One limb through the cycle: how far ahead of its neutral spot it is (m,
// along the way the body goes) and how high it is lifted (0..1).
struct LimbPhase {
    float ahead = 0.0f, lift = 0.0f;
    bool down = true;
};
LimbPhase limbAt(float phase, float stance, float stride) {
    phase -= std::floor(phase);
    const float onGround = stride * stance; // the body's travel while the limb is down
    LimbPhase l;
    if (phase < stance) {
        l.ahead = onGround * (0.5f - phase / stance);
        l.down = true;
    } else {
        const float u = (phase - stance) / std::max(1e-3f, 1.0f - stance);
        l.ahead = onGround * (smooth01(u) - 0.5f);
        // Task 122e: sin squared, not sin: it ends with no downward speed, so the hand or knee
        // sets down instead of hitting the floor at about 1.3 m/s and stopping in one frame.
        const float sn = std::sin(glm::pi<float>() * u);
        l.lift = sn * sn;
        l.down = false;
    }
    return l;
}
// The lateral sequence: left hand, right knee, right hand, left knee, a
// quarter of the cycle apart (hands 0 = left, 1 = right; knees the same).
constexpr float kHandPhase[2] = { 0.0f, 0.5f };
constexpr float kKneePhase[2] = { 0.75f, 0.25f };
// G120 part 2: flat on the belly a forearm and the opposite knee go together (left forearm with right knee): the knees
// a quarter of the cycle on from the hands-and-knees order, eased between the two as the body goes down.
constexpr float kFlatKneePhase[2] = { 0.5f, 0.0f };
float mixf(float a, float b, float t) { return a + (b - a) * t; }

} // namespace

Crawl::Crawl(const khy::ModelData& rig) {
    m_pelvis = bone(rig, "pelvis");
    m_chest = bone(rig, "spine_03");
    if (m_chest < 0) m_chest = bone(rig, "spine_02");
    m_neck = bone(rig, "neck_01");
    m_head = bone(rig, "head");
    m_ball[0] = bone(rig, "ball_l");
    m_ball[1] = bone(rig, "ball_r");
    m_arm[0] = khy::findChain(rig, "upperarm_l", "lowerarm_l", "hand_l");
    m_arm[1] = khy::findChain(rig, "upperarm_r", "lowerarm_r", "hand_r");
    m_leg[0] = khy::findChain(rig, "thigh_l", "calf_l", "foot_l");
    m_leg[1] = khy::findChain(rig, "thigh_r", "calf_r", "foot_r");
    for (int i = 0; i < 2; ++i) {
        const std::string side = i == 0 ? "_l" : "_r";
        m_middle[i] = bone(rig, ("middle_01" + side).c_str());
        m_index[i] = bone(rig, ("index_01" + side).c_str());
        m_pinky[i] = bone(rig, ("pinky_01" + side).c_str());
        m_thumb[i] = bone(rig, ("thumb_01" + side).c_str());
        m_thumbTip[i] = bone(rig, ("thumb_04_leaf" + side).c_str());
        if (m_thumbTip[i] < 0) m_thumbTip[i] = bone(rig, ("thumb_03" + side).c_str());
        for (const char* f : { "index", "middle", "ring", "pinky", "thumb" })
            for (const char* k : { "_01", "_02", "_03" }) {
                const int b = bone(rig, (std::string(f) + k + side).c_str());
                if (b < 0) continue;
                m_fingers[i].push_back(b);
                m_fingerRest[i].push_back(rotationOf(rig.bones[static_cast<size_t>(b)].localRest));
            }
    }
    m_ok = m_pelvis >= 0 && m_chest >= 0 && m_arm[0].valid() && m_arm[1].valid() && m_leg[0].valid() && m_leg[1].valid();
    if (!m_ok) return;
    // The limbs' lengths from the rest pose (model space: the caller's
    // transform scales them like everything else).
    std::vector<glm::mat4> w(rig.bones.size());
    for (size_t b = 0; b < rig.bones.size(); ++b) { // parents come first
        const int parent = rig.bones[b].parent;
        w[b] = parent >= 0 ? w[static_cast<size_t>(parent)] * rig.bones[b].localRest : rig.bones[b].localRest;
    }
    m_thigh = distance(w, m_leg[0].upper, m_leg[0].lower);
    m_shin = distance(w, m_leg[0].lower, m_leg[0].end);
    m_upperArm = distance(w, m_arm[0].upper, m_arm[0].lower);
    m_forearm = distance(w, m_arm[0].lower, m_arm[0].end);
    m_shoulderHalf = distance(w, m_arm[0].upper, m_arm[1].upper) * 0.5f;
    m_hipHalf = distance(w, m_leg[0].upper, m_leg[1].upper) * 0.5f;
}

void Crawl::reset() {
    m_state = State{};
    m_flatNow = 0.0f;
    m_haveBase = false;
    m_baseHeld = false;
    m_haveRel = false;
    m_lowered = 0.0f;
    m_shift = glm::vec3(0.0f);
    m_lift = 0.0f;
}

void Crawl::posture(const khy::ModelData& rig, khy::Pose& pose, const glm::mat4& toWorld, const glm::vec3& fwd, float groundY, float drop,
                    const glm::vec3& shift, bool moving) const {
    const glm::mat3 toWorldR = unscaled(toWorld);
    const glm::mat3 toModelR = glm::transpose(toWorldR);
    const float scale = std::max(1e-6f, glm::length(glm::vec3(toWorld[0])));
    auto worldPoint = [&](const std::vector<glm::mat4>& w, int b) { return glm::vec3(toWorld * w[static_cast<size_t>(b)][3]); };
    // Turns bone b (and all below it) by the world-space turn q.
    auto turnBone = [&](std::vector<glm::mat4>& w, int b, const glm::quat& q) {
        const glm::quat qm = glm::normalize(glm::quat_cast(toModelR * glm::mat3_cast(q) * toWorldR));
        const glm::quat rb = rotationOf(w[static_cast<size_t>(b)]);
        pose[static_cast<size_t>(b)].r = glm::normalize(pose[static_cast<size_t>(b)].r * (glm::inverse(rb) * qm * rb));
        khy::updateModelBelow(rig, pose, b, w);
    };
    // Two bones to `target` (world), the middle joint bent toward `bendTo` (a world direction
    // from the top joint): the middle joint found with the law of cosines, then each bone aimed.
    // Unlike khy::solveTwoBone it does not start from the clip's own bend, so a leg the crouch
    // walk has folded the other way cannot flip.
    auto aimTwoBone = [&](std::vector<glm::mat4>& w, const khy::TwoBoneChain& c, const glm::vec3& target, const glm::vec3& bendTo) {
        const glm::vec3 a = worldPoint(w, c.upper), b = worldPoint(w, c.lower), e = worldPoint(w, c.end);
        const float l1 = glm::length(b - a), l2 = glm::length(e - b);
        if (l1 < 1e-4f || l2 < 1e-4f) return;
        glm::vec3 to = target - a;
        const float len = glm::length(to);
        if (len < 1e-4f) return;
        const glm::vec3 dir = to / len;
        const float d = std::clamp(len, std::abs(l1 - l2) + 1e-3f, l1 + l2 - 1e-4f);
        glm::vec3 side = bendTo - dir * glm::dot(bendTo, dir);
        if (glm::length(side) < 1e-4f) side = fwd - dir * glm::dot(fwd, dir);
        side = glm::normalize(side);
        const float cosA = std::clamp((l1 * l1 + d * d - l2 * l2) / (2.0f * l1 * d), -1.0f, 1.0f);
        const glm::vec3 mid = a + dir * (l1 * cosA) + side * (l1 * std::sqrt(std::max(0.0f, 1.0f - cosA * cosA)));
        turnBone(w, c.upper, turnBetween(b - a, mid - a));
        const glm::vec3 b2 = worldPoint(w, c.lower), e2 = worldPoint(w, c.end);
        turnBone(w, c.lower, turnBetween(e2 - b2, a + dir * d - b2));
    };
    const glm::vec3 right = glm::normalize(glm::cross(fwd, kUp));
    const glm::vec3 feet = glm::vec3(toWorld[3].x, groundY, toWorld[3].z) + shift;
    const float thigh = m_thigh * scale, shin = m_shin * scale, arm = (m_upperArm + m_forearm) * scale;

    // ---- the trunk: tipped forward until the hips are over the knees and the shoulders over the hands.
    // G120 part 2: flat (f) the hips go down onto the floor and the shoulders onto the elbows; the fit's drop can take
    // them no lower than that.
    const float f = m_flatNow;
    const float hipY = std::max(mixf(m_s.minHipHeight, m_s.flatHipHeight, f), mixf(thigh + m_s.kneeRadius, m_s.flatHipHeight, f) - drop);
    const float jointY = hipY; // the hip joints' height over the floor
    const float jointDrop = thigh + m_s.kneeRadius - jointY; // how far under a thigh's length they are
    const float shoulderY = std::max(mixf(m_s.minHipHeight + 0.05f, m_s.flatShoulderHeight, f),
                                     mixf(arm * m_s.shoulderReach + m_s.handRadius, m_s.flatShoulderHeight, f) - drop);
    const glm::vec3 hip = feet - fwd * m_s.hipBack + kUp * hipY;
    const glm::vec3 shoulders = feet + fwd * m_s.shoulderAhead + kUp * shoulderY;
    std::vector<glm::mat4> w = khy::poseToModel(rig, pose);
    auto shoulderMid = [&]() { return (worldPoint(w, m_arm[0].upper) + worldPoint(w, m_arm[1].upper)) * 0.5f; };
    {
        turnBone(w, m_pelvis, turnBetween(shoulderMid() - worldPoint(w, m_pelvis), shoulders - hip));
        // The upper back carries the trunk's line on (the crouch walk hunches it), then the
        // trunk is aimed again so the shoulders end over the hands.
        if (m_neck >= 0) turnBone(w, m_chest, turnBetween(worldPoint(w, m_neck) - worldPoint(w, m_chest), shoulders - hip));
        turnBone(w, m_pelvis, turnBetween(shoulderMid() - worldPoint(w, m_pelvis), shoulders - hip));
        // Then level about the body's long axis: the shoulders square across the way it goes.
        const glm::vec3 across = worldPoint(w, m_arm[1].upper) - worldPoint(w, m_arm[0].upper);
        const glm::vec3 along = glm::normalize(shoulders - hip);
        const glm::vec3 a = across - along * glm::dot(across, along);
        const glm::vec3 want = right - along * glm::dot(right, along);
        turnBone(w, m_pelvis, turnBetween(a, want));
    }
    {
        // The hips to their place (the pelvis's own translation, in its parent's space): along the
        // ground where `hip` says, and as high as puts the hip joints a thigh (less the fit's drop)
        // over the knees on the floor, whatever the clip does with the pelvis.
        const glm::vec3 joints = (worldPoint(w, m_leg[0].upper) + worldPoint(w, m_leg[1].upper)) * 0.5f;
        const glm::vec3 pelvisNow = worldPoint(w, m_pelvis);
        glm::vec3 move = hip - pelvisNow;
        move.y = (groundY + jointY) - joints.y;
        const glm::vec3 dm = toModelR * move / scale;
        const int parent = rig.bones[static_cast<size_t>(m_pelvis)].parent;
        const glm::vec3 local = parent >= 0 ? glm::vec3(glm::inverse(w[static_cast<size_t>(parent)]) * glm::vec4(dm, 0.0f)) : dm;
        pose[static_cast<size_t>(m_pelvis)].t += local;
        khy::updateModelBelow(rig, pose, m_pelvis, w);
    }

    // ---- the head comes up to look ahead.
    if (m_neck >= 0 && m_head >= 0 && m_s.headUp > 0.0f) {
        const glm::vec3 now = worldPoint(w, m_head) - worldPoint(w, m_neck);
        const glm::vec3 want = glm::normalize(fwd * 0.8f + kUp * 0.6f);
        const float up = mixf(std::clamp(m_s.headUp, 0.0f, 1.0f), 1.0f, f); // flat: right up, or it looks at the floor
        turnBone(w, m_neck, glm::slerp(glm::quat(1.0f, 0.0f, 0.0f, 0.0f), turnBetween(now, want), up));
    }

    const float lift = moving ? 1.0f : 0.0f;
    // ---- the knees on the floor, the shins lying back, the feet in line with them.
    const float stride = mixf(m_s.stride, m_s.flatStride, f);
    for (int i = 0; i < 2; ++i) {
        const LimbPhase g = limbAt(m_state.phase + mixf(kKneePhase[i], kFlatKneePhase[i], f), m_s.stance, stride);
        const float side = i == 0 ? -1.0f : 1.0f;
        const glm::vec3 h = worldPoint(w, m_leg[i].upper);
        // Where the knee goes from the body's frame, not the clip's swaying hip: planted, it stays put.
        const glm::vec3 base = hip + right * (side * m_hipHalf * scale);
        // The knee on the thigh's sphere round the hip: on the floor under it at the middle of
        // the stance, a little up at its ends (the knee rolls), lifted while it swings. Hips lower
        // than a thigh's length put the knees back under them (a lower crawl).
        const float floorY = groundY + m_s.kneeRadius;
        // From the hips' set height, not the clip's bobbing hip: near a straight thigh the knee's
        // place is very sensitive to it, and a bob would slide the planted knee.
        const float dy = thigh - std::max(0.0f, jointDrop);
        const float back = std::sqrt(std::max(0.0f, thigh * thigh - dy * dy));
        const float d = std::clamp(g.ahead - back, -thigh * 0.95f, thigh * 0.95f);
        const glm::vec3 hipAt(base.x, h.y, base.z);
        glm::vec3 knee = hipAt + fwd * d;
        knee.y = std::max(floorY, h.y - std::sqrt(std::max(0.0f, thigh * thigh - d * d)));
        knee.y += g.lift * m_s.kneeLift * lift * m_lift * (1.0f - 0.7f * f); // flat: the knee slides on the floor
        if (f > 0.0f) {
            // G120 part 2: flat, the thigh lies on the floor behind the hip, drawn up and out to the side as the knee comes
            // forward (the frog leg that pushes), back in line as it pushes the body on.
            const float onGround = std::max(1e-3f, stride * m_s.stance);
            const float draw = std::clamp(g.ahead / onGround + 0.5f, 0.0f, 1.0f);
            const float out = m_s.flatKneeOut * draw;
            glm::vec3 flatKnee = glm::vec3(base.x, floorY, base.z) + (-fwd * std::cos(out) + right * (side * std::sin(out))) * (thigh * 0.97f);
            flatKnee.y += g.lift * m_s.kneeLift * 0.3f * lift * m_lift;
            knee = glm::mix(knee, flatKnee, f);
        }
        // The shin lies back from it, the ankle a little off the floor (the foot's top on it).
        const float ankleY = groundY + m_s.kneeRadius * 1.4f + (knee.y - floorY) * 0.5f;
        const float rise = knee.y - ankleY;
        const float run = std::sqrt(std::max(0.0f, shin * shin * 0.98f - rise * rise));
        const glm::vec3 ankle = glm::vec3(knee.x, ankleY, knee.z) - fwd * run;
        aimTwoBone(w, m_leg[i], ankle, knee - h);
        // The foot in line with the shin, its top on the floor.
        if (m_ball[i] >= 0) {
            const glm::vec3 f = worldPoint(w, m_leg[i].end), b = worldPoint(w, m_ball[i]);
            const glm::vec3 shinDir = f - worldPoint(w, m_leg[i].lower);
            turnBone(w, m_leg[i].end, turnBetween(b - f, glm::normalize(shinDir) + kUp * 0.1f));
        }
    }
    // ---- the hands on the floor under the shoulders, the elbows back.
    for (int i = 0; i < 2; ++i) {
        const LimbPhase g = limbAt(m_state.phase + kHandPhase[i], m_s.stance, stride);
        const glm::vec3 s = worldPoint(w, m_arm[i].upper);
        const float side = i == 0 ? -1.0f : 1.0f;
        const glm::vec3 base = shoulders + right * (side * m_shoulderHalf * scale);
        glm::vec3 hand(base.x, groundY + m_s.handRadius + g.lift * m_s.handLift * lift * m_lift, base.z);
        // G120 part 2: flat, the hand lies well ahead of the shoulder (the forearm on the floor), not under it.
        hand += fwd * (mixf(m_s.handAhead, arm * m_s.flatReach, f) + g.ahead) - right * side * 0.02f;
        // The elbow back and a little out (an arm on the floor nearly straight, its pit forward); flat, down and out
        // onto the floor beside the chest.
        const glm::vec3 bend = glm::mix(-fwd * 0.5f + right * (side * 0.25f), -kUp * 0.6f + right * (side * 0.6f) - fwd * 0.2f, f);
        aimTwoBone(w, m_arm[i], hand, bend);
        // The palm flat on the floor, the fingers ahead and laid out straight.
        for (size_t k = 0; k < m_fingers[i].size(); ++k) pose[static_cast<size_t>(m_fingers[i][k])].r = m_fingerRest[i][k];
        khy::updateModelBelow(rig, pose, m_arm[i].end, w);
        const int hb = m_arm[i].end;
        if (m_middle[i] >= 0) {
            const glm::vec3 hp = worldPoint(w, hb);
            turnBone(w, hb, turnBetween(worldPoint(w, m_middle[i]) - hp, fwd - kUp * 0.08f + right * (side * 0.12f)));
        }
        if (m_index[i] >= 0 && m_pinky[i] >= 0) {
            // Thumb side in: across the knuckles from the little finger to the index points inward.
            const glm::vec3 along = glm::normalize(worldPoint(w, m_middle[i] >= 0 ? m_middle[i] : m_index[i]) - worldPoint(w, hb));
            const glm::vec3 across = worldPoint(w, m_index[i]) - worldPoint(w, m_pinky[i]);
            const glm::vec3 inward = -right * side;
            turnBone(w, hb, turnBetween(across - along * glm::dot(across, along), inward - along * glm::dot(inward, along)));
        }
        // The thumb lies on the floor beside the index finger, not down through it.
        if (m_thumb[i] >= 0 && m_thumbTip[i] >= 0) {
            const glm::vec3 t0 = worldPoint(w, m_thumb[i]);
            turnBone(w, m_thumb[i], turnBetween(worldPoint(w, m_thumbTip[i]) - t0, glm::normalize(fwd * 0.6f - right * (side * 0.8f))));
        }
    }
}

float Crawl::clearance(const khy::ModelData& rig, const khy::Pose& pose, const glm::mat4& toWorld, const khy::BodyShape& body,
                       const RayQuery& ray, float* ceilingOver, float* wallOver, glm::vec3* wallPush) const {
    if (ceilingOver) *ceilingOver = 0.0f;
    if (wallOver) *wallOver = 0.0f;
    if (wallPush) *wallPush = glm::vec3(0.0f);
    if (!body.valid() || !ray) return 1.0f;
    const std::vector<glm::mat4> w = khy::poseToModel(rig, pose);
    const std::vector<khy::Capsule> caps = body.posed(w);
    const float scale = glm::length(glm::vec3(toWorld[0]));
    float least = 1.0f, ceil = 0.0f, wall = 0.0f;
    glm::vec3 push(0.0f);
    const glm::vec3 sides[4] = { { 1, 0, 0 }, { -1, 0, 0 }, { 0, 0, 1 }, { 0, 0, -1 } };
    for (const khy::Capsule& c : caps) {
        const float r = c.radius * scale;
        for (int k = 0; k < 3; ++k) {
            const glm::vec3 pm = k == 0 ? c.a : k == 1 ? c.b : (c.a + c.b) * 0.5f;
            const glm::vec3 p(toWorld * glm::vec4(pm, 1.0f));
            // Task 122e: a roof is above the floor. A leg's capsule point a little under the floor
            // (a knee down on it) sees the floor's underside straight over it: taken for a roof, the
            // fit pressed the whole body down to its lowest and the knees rode along 9.6 cm a step.
            if (const Ray up = ray(p, kUp, 1.5f); up.hit && up.point.y > m_groundY + 0.05f) {
                const float gap = up.distance - r;
                least = std::min(least, gap);
                ceil = std::max(ceil, m_s.margin - gap);
            }
            for (const glm::vec3& d : sides) {
                const Ray h = ray(p, d, 1.0f);
                if (!h.hit || std::abs(h.normal.y) > 0.5f) continue;
                const float gap = h.distance - r;
                least = std::min(least, gap);
                if (m_s.margin - gap > 0.0f) {
                    wall = std::max(wall, m_s.margin - gap);
                    push -= d * (m_s.margin - gap);
                }
            }
        }
    }
    if (ceilingOver) *ceilingOver = ceil;
    if (wallOver) *wallOver = wall;
    if (wallPush) *wallPush = glm::length(push) > 1e-6f ? glm::normalize(push) : glm::vec3(0.0f);
    return least;
}

void Crawl::apply(const khy::ModelData& rig, khy::Pose& pose, const glm::mat4& toWorld, const glm::vec3& facing, float speed, float want,
                  const khy::BodyShape& body, const RayQuery& ray, float dt) {
    const float target = m_s.on && m_ok ? std::clamp(want, 0.0f, 1.0f) : 0.0f;
    const float step = std::max(0.0f, dt) * m_s.blendRate; // steady; smooth01 below eases both ends
    m_state.weight += std::clamp(target - m_state.weight, -step, step);
    if (target <= 0.0f && m_state.weight < 0.002f) m_state.weight = 0.0f;
    if (m_state.weight <= 0.0f || !m_ok || pose.size() != rig.bones.size()) {
        m_haveBase = false; // the next crawl takes its still frame afresh
        m_baseHeld = false;
        m_haveRel = false;
        m_state.lowered = m_state.shifted = 0.0f;
        m_state.clearance = 1.0f;
        m_state.flat = m_flatNow = 0.0f; // G120 part 2: no crawl, not flat either
        return;
    }
    // G120 part 2: down onto the belly and back up at a steady rate, eased at both ends (as the crawl's own weight).
    {
        const float fs = std::max(0.0f, dt) * m_s.flatRate;
        m_state.flat += std::clamp(m_flatWant - m_state.flat, -fs, fs);
        m_flatNow = smooth01(m_state.flat);
    }
    // The gait runs on the distance covered: a limb on the floor stays where it was put.
    if (dt > 0.0f) m_state.phase += std::max(0.0f, speed) * dt / std::max(0.05f, mixf(m_s.stride, m_s.flatStride, m_flatNow));
    m_state.phase -= std::floor(m_state.phase);
    const bool moving = speed > 0.05f;
    m_lift += ((moving ? 1.0f : 0.0f) - m_lift) * fade(dt, 6.0f);
    const glm::vec3 fwd = flat(facing);
    float groundY = toWorld[3].y;
    if (ray) {
        if (const Ray g = ray(glm::vec3(toWorld[3]) + kUp * 0.5f, -kUp, 1.2f); g.hit) groundY = g.point.y;
    }
    m_groundY = groundY;

    // Task 122e (the 122d PC run: 155 pose pops crawling against 62 crouching): the crawl was
    // made over the live crouch walk each frame. Each limb was aimed by the shortest turn from
    // where the clip had it, so the twist round the bone came from the clip: as the clip's calf
    // swung through its step, the crawl's calf rolled about itself 25-30 degrees in a frame, once
    // a cycle, and an arm the clip swung across turned the long way round (100-160 degrees). Now
    // the crawl is made over one still frame of the clip, taken as the crawl begins and kept
    // until it has faded out: the body's look is the clip's, its motion only the crawl's.
    // Taken afresh until the crawl is half in: entered from walking, the first frame is still the
    // upright walk (the crouch blends in with the crawl), and over it the crawl stood 7.7 cm into
    // the cave's roof at its lowest, the knees riding along with the body 9.6 cm a step.
    // Task 122h (the 122g PC route: pelvis, thighs and arms 31-49 degrees in one frame as the body
    // stood up out of the crawl, the crawl meter's 10.3 m/s): only on the way in. Fading out, the
    // weight passed under baseUntil again and the still frame was swapped for the live walk at once,
    // half blended in. Once half in, the still frame stays until the crawl is all gone.
    if (m_state.weight >= m_s.baseUntil) m_baseHeld = true;
    if (!m_haveBase || m_base.size() != pose.size() || (m_state.weight < m_s.baseUntil && !m_baseHeld)) {
        m_base = pose;
        m_haveBase = true;
    }
    const khy::Pose clip = pose;
    khy::Pose base = m_base;
    // The root and the pelvis's place stay the live clip's (posture() moves the pelvis to where
    // it belongs anyway; the root carries the body).
    if (m_pelvis >= 0) base[static_cast<size_t>(m_pelvis)].t = clip[static_cast<size_t>(m_pelvis)].t;
    for (size_t b = 0; b < base.size(); ++b)
        if (rig.bones[b].parent < 0) base[b] = clip[b];
    // The fit: lower and move aside until the body clears the ceiling and the walls (twice, so the
    // second try sees what the first one did). It goes down at once and comes back up eased.
    float drop = m_lowered;
    glm::vec3 shift = m_shift;
    const float maxDrop = std::max(0.0f, m_thigh * glm::length(glm::vec3(toWorld[0])) + m_s.kneeRadius - m_s.minHipHeight);
    khy::Pose tryPose;
    for (int it = 0; it < 3; ++it) {
        tryPose = base;
        posture(rig, tryPose, toWorld, fwd, groundY, drop, shift, moving);
        float ceilOver = 0.0f, wallOver = 0.0f;
        glm::vec3 push(0.0f);
        clearance(rig, tryPose, toWorld, body, ray, &ceilOver, &wallOver, &push);
        if (ceilOver <= 0.0f && wallOver <= 0.0f) break;
        drop = std::min(maxDrop, drop + ceilOver * 1.2f);
        shift += push * wallOver;
        shift.y = 0.0f;
        if (glm::length(shift) > 0.25f) shift = glm::normalize(shift) * 0.25f;
    }
    // Rise back slowly where there is room again (a test with less drop).
    {
        const float less = std::max(0.0f, drop - 0.02f);
        khy::Pose probe = base;
        posture(rig, probe, toWorld, fwd, groundY, less, shift * 0.95f, moving);
        float ceilOver = 0.0f, wallOver = 0.0f;
        clearance(rig, probe, toWorld, body, ray, &ceilOver, &wallOver);
        if (ceilOver <= 0.0f && wallOver <= 0.0f) {
            drop += (less - drop) * fade(dt, 3.0f);
            shift += (shift * 0.95f - shift) * fade(dt, 3.0f);
        }
    }
    m_lowered = drop;
    m_shift = shift;
    khy::Pose crawl = base;
    posture(rig, crawl, toWorld, fwd, groundY, drop, shift, moving);
    m_state.lowered = drop;
    m_state.shifted = glm::dot(shift, glm::normalize(glm::cross(fwd, kUp)));
    m_state.clearance = clearance(rig, crawl, toWorld, body, ray);
    m_state.down = 0;
    for (int i = 0; i < 2; ++i) {
        const float stride = mixf(m_s.stride, m_s.flatStride, m_flatNow);
        m_state.limbDown[i] = limbAt(m_state.phase + kHandPhase[i], m_s.stance, stride).down;
        m_state.limbDown[2 + i] = limbAt(m_state.phase + mixf(kKneePhase[i], kFlatKneePhase[i], m_flatNow), m_s.stance, stride).down;
        m_state.down += (m_state.limbDown[i] ? 1 : 0) + (m_state.limbDown[2 + i] ? 1 : 0);
    }

    const float w = smooth01(m_state.weight);
    // Task 122e: blended along a path that stays continuous. A plain slerp takes the shorter
    // way from the clip's turn to the crawl's; when the two drift through 180 degrees apart (an
    // arm as the body stands up from the crawl), the shorter way swaps sides and the bone
    // jumped 140 degrees in a frame. The turn from the clip to the crawl is kept on the same
    // side of the quaternion sphere as last frame's, and that much of it (w) is applied.
    if (m_rel.size() != pose.size()) {
        m_rel.assign(pose.size(), glm::quat(1.0f, 0.0f, 0.0f, 0.0f));
        m_haveRel = false;
    }
    for (size_t b = 0; b < pose.size(); ++b) {
        pose[b].t = glm::mix(clip[b].t, crawl[b].t, w);
        glm::quat rel = glm::normalize(crawl[b].r * glm::inverse(clip[b].r));
        if (m_haveRel ? glm::dot(rel, m_rel[b]) < 0.0f : rel.w < 0.0f) rel = -rel;
        m_rel[b] = rel;
        const float angle = 2.0f * std::acos(std::clamp(rel.w, -1.0f, 1.0f)); // 0..2 pi
        const glm::vec3 axis(rel.x, rel.y, rel.z);
        const float len = glm::length(axis);
        const glm::quat part = len > 1e-6f ? glm::angleAxis(angle * w, axis / len) : glm::quat(1.0f, 0.0f, 0.0f, 0.0f);
        pose[b].r = glm::normalize(part * clip[b].r);
        pose[b].s = glm::mix(clip[b].s, crawl[b].s, w);
    }
    m_haveRel = true;
}

} // namespace starter
