#include <cstdio>
#include <cstdlib>
// Learned from, written anew (nothing copied):
// - Holden 2021, "Spring-It-On: The Game Developer's Spring-Roll-Call" (https://theorangeduck.com/page/spring-roll-call):
//   the critically damped spring in its half-life form.
#include "khy/Parse.h"
#include "khy/CharacterIk.h"

#include "Balance.h"
#include "khy/AnimEdits.h"
#include "khy/AnimRig.h"
#include "khy/JsonRead.h"
#include "khy/Log.h"
#include "khy/ModelAsset.h"

#include <glm/gtc/quaternion.hpp>
#include <nlohmann/json.hpp>

#include <algorithm>
#include <cmath>
#include <cstring>
#include <cstdlib>
#include <string>

namespace khy {

namespace {

constexpr float kTeleportJump = 4.0f; // m in one apply(): a teleport, not a step (a sprint covers ~0.15 m a frame)

glm::quat rotationOf(const glm::mat4& m) {
    glm::mat3 r(m);
    for (int i = 0; i < 3; ++i) {
        const float len = glm::length(r[i]);
        if (len > 1e-8f) r[i] /= len;
    }
    return glm::normalize(glm::quat_cast(r));
}

glm::vec3 positionOf(const glm::mat4& m) { return glm::vec3(m[3]); }

// Shortest rotation taking unit `from` onto unit `to`.
glm::quat turnBetween(const glm::vec3& from, const glm::vec3& to) {
    const float d = glm::clamp(glm::dot(from, to), -1.0f, 1.0f);
    const glm::vec3 axis = glm::cross(from, to);
    const float s = glm::length(axis);
    if (s < 1e-6f) return glm::quat(1, 0, 0, 0);
    return glm::angleAxis(std::atan2(s, d), axis / s);
}

int findBone(const ModelData& model, const char* name) {
    for (size_t b = 0; b < model.bones.size(); ++b)
        if (canonicalBoneName(model.bones[b].name) == name) return static_cast<int>(b);
    return -1;
}

float fade(float dt, float rate) { return dt > 0.0f ? 1.0f - std::exp(-rate * dt) : 1.0f; }

// FootLock::lockInGlide, or 0 with KHY_LOCKIN_GLIDE=0 (the before of a CB 12 Dec A/B: a hold fades in from 0)
float lockInGlide(const CharacterIk::Settings::FootLock& f) {
    static const bool off = [] {
        const char* v = std::getenv("KHY_LOCKIN_GLIDE");
        return v && std::strcmp(v, "0") == 0;
    }();
    return off ? 0.0f : f.lockInGlide;
}

bool descendsFrom(const ModelData& rig, int bone, int ancestor) {
    for (int b = bone; b >= 0; b = rig.bones[static_cast<size_t>(b)].parent)
        if (b == ancestor) return true;
    return false;
}

// Turns each of `bones` (root first) about the model-space `axis` by its
// angle (radians), from one pass over the skeleton: a bone below an
// earlier one has already been carried by that one's turn.
void turnBones(const ModelData& rig, Pose& pose, const int* bones, const float* radians, int count, const glm::vec3& axis) {
    const std::vector<glm::mat4> world = poseToModel(rig, pose);
    glm::quat carried(1, 0, 0, 0);
    int last = -1;
    for (int i = 0; i < count; ++i) {
        const int b = bones[i];
        if (b < 0 || std::abs(radians[i]) < 1e-6f) continue;
        // Only a chain carries: a bone that isn't below the last one turned starts afresh.
        if (last >= 0 && !descendsFrom(rig, b, last)) carried = glm::quat(1, 0, 0, 0);
        const glm::quat boneWorld = carried * rotationOf(world[static_cast<size_t>(b)]);
        const glm::quat delta = glm::angleAxis(radians[i], axis);
        pose[static_cast<size_t>(b)].r = glm::normalize(pose[static_cast<size_t>(b)].r * (glm::inverse(boneWorld) * delta * boneWorld));
        carried = delta * carried;
        last = b;
    }
}

float wrapDegrees(float d) {
    d = std::fmod(d + 180.0f, 360.0f);
    if (d < 0.0f) d += 360.0f;
    return d - 180.0f;
}

// The sole of a foot from the mesh (CharacterIk::Sole): the vertices skinned mostly to the foot bone or any bone under it (the
// ball, the toes), at rest; of those, the ones within kSoleSkin of the lowest are the sole, each in its own bone's space.
CharacterIk::Sole fitSole(const ModelData& model, int footBone) {
    constexpr float kSoleSkin = 0.015f; // m over the lowest vertex still counts as the sole (a sole's rounded edge)
    CharacterIk::Sole out;
    const size_t nb = model.bones.size();
    if (footBone < 0 || static_cast<size_t>(footBone) >= nb || model.meshes.empty()) return out;
    std::vector<char> under(nb, 0);
    for (size_t b = 0; b < nb; ++b)
        for (int cur = static_cast<int>(b); cur >= 0; cur = model.bones[static_cast<size_t>(cur)].parent)
            if (cur == footBone) {
                under[b] = 1;
                break;
            }
    std::vector<glm::mat4> rest(nb), locals(nb);
    for (size_t b = 0; b < nb; ++b) {
        locals[b] = model.bones[b].localRest;
        rest[b] = model.bones[b].parent >= 0 ? rest[static_cast<size_t>(model.bones[b].parent)] * locals[b] : locals[b];
    }
    const std::vector<glm::mat4> skin = computeSkinMatrices(model, locals);
    std::vector<std::pair<glm::vec3, int>> pts;
    float lowest = 1e9f;
    for (const ModelMesh& mesh : model.meshes)
        for (const ModelVertex& v : mesh.vertices) {
            int best = 0;
            for (int k = 1; k < 4; ++k)
                if (v.weights[k] > v.weights[best]) best = k;
            if (v.weights[best] <= 0.0f || v.joints[best] >= nb || !under[v.joints[best]]) continue;
            glm::vec3 pos, nrm;
            skinVertex(v, skin, pos, nrm);
            pts.emplace_back(pos, static_cast<int>(v.joints[best]));
            lowest = std::min(lowest, pos.y);
        }
    const glm::vec3 fwd = modelForward(model);
    float a0 = 1e9f, a1 = -1e9f;
    for (const auto& [p, bone] : pts) {
        if (p.y > lowest + kSoleSkin) continue;
        bool dup = false; // (a seam's vertices twice)
        for (size_t k = 0; k < out.points.size() && !dup; ++k)
            dup = glm::length(glm::vec3(rest[static_cast<size_t>(out.bones[k])] * glm::vec4(out.points[k], 1.0f)) - p) < 1e-4f;
        if (dup) continue;
        out.points.push_back(glm::vec3(glm::inverse(rest[static_cast<size_t>(bone)]) * glm::vec4(p, 1.0f)));
        out.bones.push_back(bone);
        const float a = glm::dot(p, fwd);
        out.along.push_back(a);
        a0 = std::min(a0, a);
        a1 = std::max(a1, a);
    }
    if (out.points.size() < 4) return CharacterIk::Sole{};
    for (float& a : out.along) a = (a - a0) / std::max(1e-4f, a1 - a0);
    out.valid = true;
    return out;
}
} // namespace

CharacterIk::CharacterIk(const ModelData& rig, const ModelData* skinned) : CharacterIk(rig, skinned, Settings{}) {}

CharacterIk::CharacterIk(const ModelData& rig, const ModelData* skinned, const Settings& settings) : m_s(settings) {
    m_leg[Left] = findChain(rig, "thigh_l", "calf_l", "foot_l");
    m_leg[Right] = findChain(rig, "thigh_r", "calf_r", "foot_r");
    m_feet = FootPlacer(rig, m_leg[Left], m_leg[Right], findBone(rig, "pelvis"), m_s.feet);
    const TwoBoneChain armL = findChain(rig, "upperarm_l", "lowerarm_l", "hand_l");
    const TwoBoneChain armR = findChain(rig, "upperarm_r", "lowerarm_r", "hand_r");
    m_arm[Left] = makeHumanArm(rig, armL, armR);
    m_arm[Right] = makeHumanArm(rig, armR, armL);
    const ModelData& shape = skinned && skinned->bones.size() == rig.bones.size() ? *skinned : rig;
    m_body = BodyShape::fit(shape);
    for (int i = 0; i < 2; ++i) m_sole[i] = fitSole(shape, m_leg[i].end);
    m_spine[0] = findBone(rig, "spine_01");
    m_spine[1] = findBone(rig, "spine_02");
    m_spine[2] = findBone(rig, "spine_03");
    m_neck = findBone(rig, "neck_01");
    m_head = findBone(rig, "head");
    m_pelvis = findBone(rig, "pelvis");
    m_forward = modelForward(rig);
    // The ankle's height above the sole at rest (the lowest of the foot
    // and its ball, or the floor).
    const std::vector<glm::mat4> rest = computeRestPose(rig);
    for (int i = 0; i < 2; ++i) {
        if (!m_leg[i].valid()) continue;
        const int foot = m_leg[i].end;
        float ankle = positionOf(rest[static_cast<size_t>(foot)]).y, low = std::min(0.0f, ankle);
        for (size_t b = 0; b < rig.bones.size(); ++b)
            if (rig.bones[b].parent == foot) low = std::min(low, positionOf(rest[b]).y);
        m_ankleRest[i] = std::max(0.02f, ankle - low);
        const glm::vec3 hip = positionOf(rest[static_cast<size_t>(m_leg[i].upper)]), knee = positionOf(rest[static_cast<size_t>(m_leg[i].lower)]);
        m_legLength[i] = glm::length(knee - hip) + glm::length(positionOf(rest[static_cast<size_t>(foot)]) - knee);
    }
    // Task 122i: the stair gait's lengths from the rest pose (scaled to the body in apply()).
    if (m_leg[Left].valid() && m_leg[Right].valid()) {
        StairGait::Settings& st = m_s.stairs;
        st.ankleHeight = 0.5f * (m_ankleRest[0] + m_ankleRest[1]);
        st.legLength = 0.5f * (m_legLength[0] + m_legLength[1]);
        const glm::vec3 hl = positionOf(rest[static_cast<size_t>(m_leg[Left].upper)]), hr = positionOf(rest[static_cast<size_t>(m_leg[Right].upper)]);
        glm::vec3 across = hr - hl;
        across.y = 0.0f;
        st.halfWidth = std::clamp(0.5f * glm::length(across), 0.05f, 0.2f);
        st.hipHeight = 0.5f * (hl.y + hr.y) - std::min(0.0f, positionOf(rest[static_cast<size_t>(m_leg[Left].end)]).y - m_ankleRest[0]);
        for (int i = 0; i < 2; ++i) m_footRest[i] = rotationOf(rest[static_cast<size_t>(m_leg[i].end)]);
        const int ball = findBone(rig, "ball_l");
        if (ball >= 0) {
            glm::vec3 d = positionOf(rest[static_cast<size_t>(ball)]) - positionOf(rest[static_cast<size_t>(m_leg[Left].end)]);
            d.y = 0.0f;
            st.toeFront = std::clamp(glm::length(d) * 1.45f, 0.1f, 0.3f); // the toes past the ball
            // (the rig's toe tip when it has one, ball_leaf: the guess above was 1.2 cm short, and a foot planted by it put the tip into the riser
            // of a 30 cm tread, task 46)
            for (size_t b = 0; b < rig.bones.size(); ++b)
                if (rig.bones[b].parent == ball) {
                    glm::vec3 t = positionOf(rest[b]) - positionOf(rest[static_cast<size_t>(m_leg[Left].end)]);
                    t.y = 0.0f;
                    if (glm::length(t) > 0.05f) st.toeFront = std::clamp(glm::length(t), 0.1f, 0.3f);
                    break;
                }
            st.ballLength = std::clamp(glm::length(d), 0.05f, 0.25f);
        }
        // G405 r4 (KD base_steps 1b71ea8cb f595, walking down held to the gait): the foot planted with its ankle where the gait
        // put it, but the heel's end of the mesh's sole was further behind the ankle than heelBack (0.07): it was in the
        // tread above, and soleOnTop turned the foot heel up 33 degrees about the ball at once, the ankle up 6.6 cm in a frame
        // (worst left jolt 14.35 cm/f^2 against 7.88 with the hold off). The gait now keeps the sole's own heel end off the
        // riser: heelBack from the fitted sole, as toeFront comes from the rig (never shorter). KHY_STAIR_HEEL_FIT=0 = before.
        static const bool heelFit = !(std::getenv("KHY_STAIR_HEEL_FIT") && std::getenv("KHY_STAIR_HEEL_FIT")[0] == '0');
        if (heelFit && m_sole[Left].valid) {
            const glm::vec3 ankle = positionOf(rest[static_cast<size_t>(m_leg[Left].end)]);
            float back = 0.0f;
            for (size_t k = 0; k < m_sole[Left].points.size(); ++k) {
                glm::vec3 q = glm::vec3(rest[static_cast<size_t>(m_sole[Left].bones[k])] * glm::vec4(m_sole[Left].points[k], 1.0f)) - ankle;
                q.y = 0.0f;
                back = std::max(back, -glm::dot(q, m_forward));
            }
            if (back > st.heelBack) st.heelBack = std::min(back, 0.15f);
        }
    }
    // The balls of the feet (task 122b: a standing foot rolls over its ball).
    m_ball[Left] = findBone(rig, "ball_l");
    m_ball[Right] = findBone(rig, "ball_r");
    for (int i = 0; i < 2; ++i) {
        if (m_ball[i] < 0 || !m_leg[i].valid() || rig.bones[static_cast<size_t>(m_ball[i])].parent != m_leg[i].end) {
            m_ball[i] = -1;
            continue;
        }
        float low = 0.0f;
        for (size_t b = 0; b < rig.bones.size(); ++b)
            if (rig.bones[b].parent == m_ball[i]) low = std::min(low, positionOf(rest[b]).y);
        m_ballRest[i] = std::max(0.0f, positionOf(rest[static_cast<size_t>(m_ball[i])]).y - low);
        m_toeTip[i] = -1;
        for (size_t b = 0; b < rig.bones.size(); ++b)
            if (rig.bones[b].parent == m_ball[i]) {
                m_toeTip[i] = static_cast<int>(b);
                m_toeTipRest[i] = positionOf(rest[b]).y;
                break;
            }
    }
    // The hand's skin for keep-out boxes (task 122b): the wrist, the
    // knuckles and each finger's joints, with about a person's thickness
    // there (half of it: the bone runs through the middle).
    const char* sides[2] = { "_l", "_r" };
    for (int i = 0; i < 2; ++i) {
        auto add = [&](const std::string& name, float radius) {
            const int b = findBone(rig, name.c_str());
            if (b >= 0) m_handSkin[i].push_back({ b, radius });
        };
        add(std::string("hand") + sides[i], 0.024f);
        for (const char* f : { "thumb", "index", "middle", "ring", "pinky" }) {
            add(std::string(f) + "_01" + sides[i], 0.012f);
            add(std::string(f) + "_02" + sides[i], 0.010f);
            add(std::string(f) + "_03" + sides[i], 0.008f);
        }
    }
}

void CharacterIk::handKeepOut(Side side, const glm::mat4& boxToWorld, const glm::vec3& halfSize, float squeeze) {
    m_keep[side] = { boxToWorld, glm::max(halfSize, glm::vec3(0.0f)), std::max(0.0f, squeeze), true };
}

// The box's frame without scale: a point's place in it, and back.
namespace {
struct BoxFrame {
    glm::mat3 axes{1.0f};
    glm::vec3 centre{0.0f};
};
BoxFrame boxFrame(const glm::mat4& m) {
    BoxFrame f;
    f.centre = glm::vec3(m[3]);
    for (int k = 0; k < 3; ++k) {
        const glm::vec3 a(m[k]);
        const float len = glm::length(a);
        f.axes[k] = len > 1e-8f ? a / len : glm::vec3(k == 0, k == 1, k == 2);
    }
    return f;
}
} // namespace

float CharacterIk::deepest(const std::vector<glm::mat4>& model, const glm::mat4& toWorld, Side side, const KeepOut& box, glm::vec3& out) const {
    // The way out is the face of the box turned toward the shoulder (the
    // side the arm reaches in from, so the hand can always get back out
    // there: a hand pushed out of the far side would need a longer arm), the
    // same for every skin point (pushed by each one's own nearest face, the
    // fingers under the wrist would send it down while the wrist goes up).
    const BoxFrame f = boxFrame(box.toWorld);
    glm::vec3 local[64];
    float radius[64];
    int n = 0;
    glm::vec3 mid(0.0f);
    for (const SkinPoint& sp : m_handSkin[side]) {
        if (n >= 64 || sp.bone < 0 || static_cast<size_t>(sp.bone) >= model.size()) continue;
        const glm::vec3 p = glm::vec3(toWorld * glm::vec4(positionOf(model[static_cast<size_t>(sp.bone)]), 1.0f));
        local[n] = glm::transpose(f.axes) * (p - f.centre);
        radius[n] = sp.radius;
        mid += local[n];
        ++n;
    }
    if (n == 0) return 0.0f;
    mid /= static_cast<float>(n);
    glm::vec3 from = mid; // without an arm: the face nearest the hand's middle
    const int upper = m_arm[side].chain.upper;
    if (upper >= 0 && static_cast<size_t>(upper) < model.size())
        from = glm::transpose(f.axes) * (glm::vec3(toWorld * glm::vec4(positionOf(model[static_cast<size_t>(upper)]), 1.0f)) - f.centre);
    int axis = 0;
    float best = -1e9f;
    for (int k = 0; k < 3; ++k) {
        const float side_ = std::abs(from[k]) / std::max(1e-4f, box.half[k]); // how far out that way, in half sizes
        if (side_ > best) {
            best = side_;
            axis = k;
        }
    }
    const float sign = from[axis] < 0.0f ? -1.0f : 1.0f;
    out = f.axes[axis] * sign;
    float worst = 0.0f;
    for (int i = 0; i < n; ++i) {
        // Inside the box's other two extents (with the skin), and how far in from the chosen face.
        bool over = true;
        for (int k = 0; k < 3; ++k)
            if (k != axis && std::abs(local[i][k]) > box.half[k] + radius[i]) over = false;
        if (!over) continue;
        const float in = box.half[axis] + radius[i] - sign * local[i][axis];
        if (in > 0.0f && sign * local[i][axis] > -box.half[axis] - radius[i]) worst = std::max(worst, in);
    }
    return worst;
}

float CharacterIk::keepOut(const ModelData& rig, Pose& pose, const glm::mat4& toWorld, Side side, const KeepOut& box) {
    if (!box.set || !m_arm[side].valid() || m_handSkin[side].empty()) return 0.0f;
    std::vector<glm::mat4> model = poseToModel(rig, pose);
    const glm::mat4 toModel = glm::inverse(toWorld);
    glm::vec3 out(0.0f);
    const float first = deepest(model, toWorld, side, box, out);
    float depth = first;
    // A few passes: moving the hand out along one face can press a finger in at another.
    for (int pass = 0; pass < 4 && depth > box.squeeze; ++pass) {
        const int hand = m_arm[side].chain.end;
        const glm::vec3 handWorld = glm::vec3(toWorld * glm::vec4(positionOf(model[static_cast<size_t>(hand)]), 1.0f));
        ArmGoal goal;
        goal.hand = glm::vec3(toModel * glm::vec4(handWorld + out * (depth - box.squeeze + 0.0005f), 1.0f));
        goal.handRotation = rotationOf(model[static_cast<size_t>(hand)]);
        const int elbow = m_arm[side].chain.lower;
        goal.elbowToward = positionOf(model[static_cast<size_t>(elbow)]);
        goal.weight = 1.0f;
        solveHumanArm(rig, pose, m_arm[side], goal, m_s.arm, model);
        depth = deepest(model, toWorld, side, box, out);
    }
    return first;
}

float CharacterIk::guardHands(const ModelData& rig, Pose& pose, const glm::mat4& toWorld) {
    float worst = 0.0f;
    for (int i = 0; i < 2; ++i) worst = std::max(worst, keepOut(rig, pose, toWorld, static_cast<Side>(i), m_keepUsed[i]));
    return worst;
}

float CharacterIk::handDepth(const ModelData& rig, const Pose& pose, const glm::mat4& toWorld, Side side, const glm::mat4& boxToWorld,
                             const glm::vec3& halfSize) const {
    KeepOut box{ boxToWorld, halfSize, 0.0f, true };
    glm::vec3 out(0.0f);
    return deepest(poseToModel(rig, pose), toWorld, side, box, out);
}

void CharacterIk::hand(Side side, const glm::vec3& point, const std::optional<glm::vec3>& elbowToward, const std::optional<glm::quat>& rotation) {
    m_hand[side] = { point, elbowToward, rotation, true };
}

void CharacterIk::holdSteady(Side side, float itemKg) { m_steady[side].kg = std::max(0.0f, itemKg); }

void CharacterIk::foot(Side side, const glm::vec3& point, const glm::vec3& normal) {
    const float l = glm::length(normal);
    m_foot[side] = { point, l > 1e-6f ? normal / l : glm::vec3(0, 1, 0), true };
}

bool CharacterIk::leadFloor(float& worldY) const {
    if (m_stair.weight() > 0.5f) {
        worldY = m_stair.bodyFloor();
        return true;
    }
    int lead = -1;
    for (int i = 0; i < 2; ++i)
        if (m_lock[i].state == LockState::Locked && m_landFloorOk[i] && (lead < 0 || m_landOrder[i] > m_landOrder[lead])) lead = i;
    if (lead < 0) return false;
    worldY = m_landFloor[lead];
    return true;
}

void CharacterIk::reset() {
    for (int i = 0; i < 2; ++i) {
        m_hand[i] = m_lastHand[i] = HandContact{};
        m_foot[i] = m_lastFoot[i] = FootContact{};
        m_handW[i] = m_footW[i] = 0.0f;
        m_handSnap[i] = false;
        m_avoid[i] = BodyAvoidState{};
    }
    m_haveVelocity = false;
    m_yawOk = false; // (a teleport turns the body in one frame: no turn rate from it)
    m_turnRate = 0.0f;
    m_lean = glm::vec3(0.0f);
    m_accel = glm::vec3(0.0f);
    for (Lock& l : m_lock) l = Lock{};
    m_haveTall = false;
    m_tall = 0.0f;
    m_tallSupport = 0.0f;
    m_tallFloorOk = false;
    for (SteadyHand& h : m_steady) h = SteadyHand{};
    m_steadyShift = glm::vec3(0.0f);
    m_turning = false;
    m_twist = m_hipsYawVel = m_chestTwist = m_chestTwistVel = 0.0f;
    m_feetYawOk = false;
    m_standLeft = 0.0f;
    m_drawnOk = false;
    m_standTime = 0.0f;
    m_dip = m_dipVel = 0.0f;
    m_sliding[0] = m_sliding[1] = false;
    // B21 (KD, 2026-11-25): the stair gait too. A walk up to a slab's edge left it on (weight 1, the
    // hips 0.45 m down) and a teleport onto flat ground kept it: the next swing was made kneeling.
    m_stair.reset();
    m_stairDrop = m_stairDropVel = 0.0f;
    m_stairLeft = 0.0f;
    m_stairOnLast = false;
    m_stairDropShown = 0.0f;
    m_stairHipsSet = false;
    m_stairPelvisY = m_stairPelvisVel = 0.0f;
    m_stairPelvisOk = false;
    m_stairPelvisDown = 0.0f;
    m_stairFootW[0] = m_stairFootW[1] = 0.0f;
}

void CharacterIk::apply(const ModelData& rig, Pose& pose, const glm::mat4& toWorld, const GroundQuery& ground, const glm::vec3& velocity, float dt) {
    // Teleported (a script's player.teleport, a map jump): the feet locked
    // where it stood would pull the legs back across the gap and sit it on
    // the ground. Further than anyone moves in a frame: start afresh.
    const glm::vec3 root(toWorld[3]);
    if (m_haveRoot && glm::length(root - m_lastRoot) > kTeleportJump) reset();
    m_lastRoot = root;
    m_haveRoot = true;
    const glm::mat4 toModel = glm::inverse(toWorld);
    for (int i = 0; i < 2; ++i) {
        if (m_hand[i].set) m_lastHand[i] = m_hand[i];
        if (m_foot[i].set) m_lastFoot[i] = m_foot[i];
        if (m_handSnap[i] && m_hand[i].set) m_handW[i] = 1.0f;
        else m_handW[i] += ((m_hand[i].set ? 1.0f : 0.0f) - m_handW[i]) * fade(dt, m_s.handBlend);
        m_handSnap[i] = false;
        m_footW[i] += ((m_foot[i].set ? 1.0f : 0.0f) - m_footW[i]) * fade(dt, m_s.footBlend);
        if (m_handW[i] < 1e-3f) m_handW[i] = 0.0f;
        if (m_footW[i] < 1e-3f) m_footW[i] = 0.0f;
    }
    m_groundW += ((m_groundWanted ? 1.0f : 0.0f) - m_groundW) * fade(dt, m_s.groundBlend);

    warpStride(rig, pose); // task 122c: the steps as long as the ground the body covers
    // Where the clip has the ankles (model space), before anything moves
    // them: what foot locking and the slide meter call planted.
    glm::vec3 clipAnkle[2]{}, clipBall[2]{};
    float clipPelvisY = 0.0f;
    if (m_leg[0].valid() && m_leg[1].valid()) {
        const std::vector<glm::mat4> clip = poseToModel(rig, pose);
        if (m_pelvis >= 0) clipPelvisY = positionOf(clip[static_cast<size_t>(m_pelvis)]).y;
        for (int i = 0; i < 2; ++i) {
            clipAnkle[i] = positionOf(clip[static_cast<size_t>(m_leg[i].end)]);
            clipBall[i] = m_ball[i] >= 0 ? positionOf(clip[static_cast<size_t>(m_ball[i])]) : clipAnkle[i];
        }
    }

    // Task 122i: the stair gait, from where the clip has the ankles (it takes them over on stairs).
    {
        const float scaleY = std::max(1e-4f, glm::length(glm::vec3(toWorld[1])));
        StairGait::Settings st = m_s.stairs;
        st.ankleHeight *= scaleY;
        st.legLength *= scaleY;
        st.halfWidth *= scaleY;
        st.hipHeight *= scaleY;
        st.toeFront *= scaleY;
        st.heelBack *= scaleY;
        st.ballLength *= scaleY;
        // Test switch (2026-11-25, to film the stair cadence): KHY_STAIR_CADENCE=<steps a second> or "clip" (the clip's own).
        static const char* const cadenceEnv = std::getenv("KHY_STAIR_CADENCE");
        if (cadenceEnv) {
            if (std::string(cadenceEnv) == "clip") st.cadenceFromClip = true;
            else if (const float c = khy::toFloat(cadenceEnv); c > 0.0f) st.cadence = c;
        }
        if (st.cadenceFromClip && m_clipStepRate > 0.0f) st.cadence = std::clamp(m_clipStepRate, 1.2f, 3.5f);
        m_stair.settings() = st;
        glm::vec3 ankles[2] = { glm::vec3(toWorld * glm::vec4(clipAnkle[0], 1.0f)), glm::vec3(toWorld * glm::vec4(clipAnkle[1], 1.0f)) };
        const glm::vec3 facing = glm::mat3(toWorld) * m_forward;
        const bool walking = m_stairWalking && m_leg[0].valid() && m_leg[1].valid() && m_groundW > 0.5f && m_footW[0] <= 0.0f && m_footW[1] <= 0.0f;
        m_stair.holdWeight(std::max(m_stairFootW[0], m_stairFootW[1]));
        m_stair.update(root, velocity, facing, ankles, walking, m_stairGround, dt);
    }
    const float stairW = m_stair.weight();

    // 3 first, on the spine: the arms are then solved from where the
    // leaning chest put the shoulders. The turn order twists it after.
    leanInto(rig, pose, toWorld, velocity, dt);
    twistUp(rig, pose);
    settleDown(rig, pose, toWorld, dt);
    steadyShift(rig, pose, dt); // the body against what the hands hold, before the feet are put

    // 2. Feet on the ground, then the planted ones where they're planted.
    if (m_feet.valid()) {
        m_feet.settings() = m_s.feet;
        auto query = [&](const glm::vec3& from, glm::vec3& hit, glm::vec3& normal) {
            if (!ground) return false;
            glm::vec3 h, n;
            if (!ground(glm::vec3(toWorld * glm::vec4(from, 1.0f)), h, n)) return false;
            hit = glm::vec3(toModel * glm::vec4(h, 1.0f));
            normal = glm::normalize(glm::mat3(toModel) * n);
            return true;
        };
        m_feet.setBodyVelocity(glm::mat3(toModel) * velocity); // the footstep planning (task 122g)
        {
            const float scaleY = std::max(1e-4f, glm::length(glm::vec3(toWorld[1])));
            const float y = toWorld[3].y;
            m_feet.setBodyRise(m_haveOriginY ? (y - m_originY) / scaleY : 0.0f);
            m_originY = y;
            m_haveOriginY = true;
        }
        m_feet.apply(rig, pose, FootPlacer::SurfaceQuery(query), dt, m_groundW * (1.0f - stairW));
    }
    lockFeet(rig, pose, toWorld, clipAnkle, clipBall, velocity, ground, dt);
    if (stairW < 0.999f) standTall(rig, pose, toWorld, clipPelvisY, dt); // on stairs the stair gait puts the hips (stairLegs)
    if (stairW > 0.0f) stairLegs(rig, pose, toWorld, dt);
    else {
        m_stairDrop = m_stairDropVel = 0.0f;
        m_stairPelvisOk = false;
        m_stairFootW[0] = m_stairFootW[1] = 0.0f;
        stairLetGo(rig, pose, dt);
    }
    plantFeet(rig, pose, toModel);
    bendToes(rig, pose, toWorld, ground, dt);
    soleOnTop(rig, pose, toWorld, dt);
    {
        // How fast the body turns (Steady::turnFrom: the arms steady in a fast turn).
        const glm::vec3 f = glm::mat3(toWorld) * m_forward;
        const float yaw = glm::degrees(std::atan2(f.x, f.z));
        if (m_yawOk && dt > 0.0f) {
            float d = yaw - m_lastYaw;
            d -= 360.0f * std::round(d / 360.0f);
            m_turnRate += (std::abs(d) / dt - m_turnRate) * fade(dt, 12.0f);
        }
        m_lastYaw = yaw;
        m_yawOk = true;
    }
    steadyArms(rig, pose, dt); // holding arms steady; a hand() contact then wins
    placeHands(rig, pose, toModel);
    // The hands out of this frame's boxes (task 122b), after the arms are solved.
    for (int i = 0; i < 2; ++i) {
        m_keepUsed[i] = m_keep[i];
        if (m_handW[i] > 0.0f) keepOut(rig, pose, toWorld, static_cast<Side>(i), m_keep[i]);
        m_keep[i].set = false;
    }
    {
        // Where the feet and the pelvis ended up drawn this frame, standing (the stand rule in lockFeet reads them next frame).
        m_drawnOk = m_standTime > 0.2f && m_pelvis >= 0 && m_leg[0].valid() && m_leg[1].valid();
        if (m_drawnOk) {
            const std::vector<glm::mat4> drawn = poseToModel(rig, pose);
            m_drawnPelvis = glm::vec3(toWorld * glm::vec4(positionOf(drawn[static_cast<size_t>(m_pelvis)]), 1.0f));
            for (int i = 0; i < 2; ++i) m_drawnAnkle[i] = glm::vec3(toWorld * glm::vec4(positionOf(drawn[static_cast<size_t>(m_leg[i].end)]), 1.0f));
        }
    }
    if (m_s.measure) {
        m_measureClock += double(dt);
        const bool planted[2] = { footDown(Left) && !footStepping(Left), footDown(Right) && !footStepping(Right) };
        measureSlide(rig, pose, toWorld, planted);
    }

    for (int i = 0; i < 2; ++i) {
        m_hand[i].set = false;
        m_foot[i].set = false;
        m_steady[i].kg = -1.0f;
    }
}

void CharacterIk::leanInto(const ModelData& rig, Pose& pose, const glm::mat4& toWorld, const glm::vec3& velocity, float dt) {
    if (dt <= 0.0f) return;
    // Acceleration from a smoothed velocity (physics moves the body at its
    // own rate: a raw difference is zero one frame and a spike the next).
    glm::vec3 accel(0.0f);
    if (!m_haveVelocity) {
        m_velocity = velocity;
        m_haveVelocity = true;
    } else {
        const glm::vec3 before = m_velocity;
        m_velocity += (velocity - m_velocity) * fade(dt, 12.0f);
        accel = (m_velocity - before) / dt;
    }
    accel.y = 0.0f;
    m_accel = accel;
    // Into model space: which way, and how far (degrees), the chest leans.
    glm::mat3 r(toWorld);
    for (int i = 0; i < 3; ++i) {
        const float len = glm::length(r[i]);
        if (len > 1e-8f) r[i] /= len;
    }
    glm::vec3 want = glm::transpose(r) * accel * m_s.lean;
    want.y = 0.0f;
    if (glm::length(want) > m_s.maxLean) want = glm::normalize(want) * m_s.maxLean;
    m_lean += (want - m_lean) * fade(dt, m_s.leanSmoothing);
    const float angle = glm::length(m_lean);
    if (angle < 0.05f) return;
    const glm::vec3 axis = glm::normalize(glm::cross(glm::vec3(0, 1, 0), m_lean / angle));
    // Shared up the spine: lower bones take a little less.
    const float shares[3] = { 0.3f, 0.35f, 0.35f };
    float total = 0.0f;
    for (int i = 0; i < 3; ++i)
        if (m_spine[i] >= 0) total += shares[i];
    if (total <= 0.0f) return;
    float radians[3];
    for (int i = 0; i < 3; ++i) radians[i] = glm::radians(angle) * shares[i] / total;
    turnBones(rig, pose, m_spine, radians, 3, axis); // one pass over the bones, not one per spine bone
}

float CharacterIk::turnTo(float facingYawDegrees, float dt, bool trail) {
    const Settings::TurnOrder& t = m_s.turn;
    if (!t.on || !trail) {
        m_turning = false;
        m_twist = m_chestTwist = m_chestTwistVel = 0.0f;
        m_hipsYaw = facingYawDegrees;
        m_hipsYawVel = 0.0f;
        return facingYawDegrees;
    }
    if (!m_turning) {
        m_turning = true;
        m_hipsYaw = facingYawDegrees;
        m_hipsYawVel = 0.0f;
        m_facingRun = m_facingLast = facingYawDegrees;
    }
    // The facing counted on round and round (G119: whipped half a turn past the hips, the short way back was the other
    // way: the hips flipped sides). The hips' yaw is counted the same way.
    m_facingRun += wrapDegrees(facingYawDegrees - m_facingLast);
    m_facingLast = facingYawDegrees;
    const float facing = m_facingRun;
    // The hips follow on a critically damped spring (Holden's half-life
    // form); the gap is what the spine, neck and head make up.
    float gap = m_hipsYaw - facing;
    if (t.hipsHalfLife > 1e-4f && dt > 0.0f) {
        const float y = 2.0f * 0.69314718f / t.hipsHalfLife;
        const float j1 = m_hipsYawVel + gap * y;
        const float e = std::exp(-y * dt);
        gap = e * (gap + j1 * dt);
        m_hipsYawVel = e * (m_hipsYawVel - j1 * y * dt);
    } else {
        gap = 0.0f;
        m_hipsYawVel = 0.0f;
    }
    gap = std::clamp(gap, -t.maxTwist, t.maxTwist);
    const float before = m_hipsYaw;
    m_hipsYaw = facing + gap;
    // G119: standing, never further than overFeet past the feet that are down; they step round after the hips. Counted on
    // from where the hips were (the facing can be half a turn past the feet: the short way round would flip the hips).
    if (t.overFeet > 0.0f && m_feetYawOk) {
        const float was = wrapDegrees(before - m_feetYaw), over = was + (m_hipsYaw - before);
        if (std::abs(over) > t.overFeet) {
            m_hipsYaw = before + (std::copysign(t.overFeet, over) - was);
            m_hipsYawVel = 0.0f;
        }
        m_standLeft = 0.4f;
    }
    // And at a person's pace, standing and for a moment after (a foot setting down let the hips go on 50 degrees in a frame;
    // walking off from a turn the hips caught up at once over a held foot, which slid).
    if (m_standLeft > 0.0f && t.standingSpeed > 0.0f && dt > 0.0f) {
        m_hipsYaw = before + std::clamp(m_hipsYaw - before, -t.standingSpeed * dt, t.standingSpeed * dt);
        m_standLeft = std::max(0.0f, m_standLeft - dt);
    }
    m_twist = std::clamp(facing - m_hipsYaw, -t.maxTwist, t.maxTwist);
    // G119 round 5: the spine's and chest's part eased (TurnOrder::twistHalfLife; KHY_TWIST_EASE overrides it, 0 = before).
    static const float easeEnv = [] {
        const char* e = std::getenv("KHY_TWIST_EASE");
        return e && *e ? std::max(0.0f, khy::toFloat(e)) : -1.0f;
    }();
    const float halfLife = easeEnv >= 0.0f ? easeEnv : t.twistHalfLife;
    if (halfLife > 1e-4f && dt > 0.0f) {
        const float y = 2.0f * 0.69314718f / halfLife;
        const float off = m_chestTwist - m_twist, j1 = m_chestTwistVel + off * y, e = std::exp(-y * dt);
        m_chestTwist = std::clamp(m_twist + e * (off + j1 * dt), -t.maxTwist, t.maxTwist);
        m_chestTwistVel = e * (m_chestTwistVel - j1 * y * dt);
    } else {
        m_chestTwist = m_twist;
        m_chestTwistVel = 0.0f;
    }
    return m_hipsYaw;
}

void CharacterIk::land(float speed) {
    const Settings::Settle& s = m_s.settle;
    if (!s.on || speed <= 0.0f) return;
    // An underdamped spring that starts with this downward speed peaks
    // near v0 / omega times a little under one: aim the peak at the dip.
    const float omega = 6.2831853f * std::max(0.1f, s.frequency);
    const float depth = std::min(s.maxDip, speed * s.perLandingSpeed);
    m_dipVel -= depth * omega * 1.6f;
}

void CharacterIk::twistUp(const ModelData& rig, Pose& pose) {
    if (!m_turning || (std::abs(m_twist) < 0.05f && std::abs(m_chestTwist) < 0.05f)) return;
    const Settings::TurnOrder& t = m_s.turn;
    const int bones[5] = { m_spine[0], m_spine[1], m_spine[2], m_neck, m_head };
    const float shares[5] = { t.spine, t.chest, t.upperChest, t.neck, t.head };
    float total = 0.0f;
    for (int i = 0; i < 5; ++i)
        if (bones[i] >= 0) total += shares[i];
    if (total <= 0.0f) return;
    float radians[5];
    // The body's yaw is about world up; in the model's frame that is +Y
    // (the model stands on its feet), and a positive yaw turns left.
    // (G119 round 5: the spine and chest take their share of the eased twist; the neck its share of the whole twist, and
    // the head the rest, so the head ends where the character faces.)
    float sum = 0.0f;
    for (int i = 0; i < 4; ++i) {
        radians[i] = glm::radians(i < 3 ? m_chestTwist : m_twist) * shares[i] / total;
        if (bones[i] >= 0) sum += radians[i];
    }
    radians[4] = bones[4] >= 0 ? glm::radians(m_twist) - sum : 0.0f;
    turnBones(rig, pose, bones, radians, 5, glm::vec3(0, 1, 0));
}

void CharacterIk::settleDown(const ModelData& rig, Pose& pose, const glm::mat4& toWorld, float dt) {
    const Settings::Settle& s = m_s.settle;
    if (!s.on || m_pelvis < 0 || dt <= 0.0f) {
        m_dip = m_dipVel = 0.0f;
        return;
    }
    // Braking: slowing down pulls the weight down a little (target), a
    // landing kicks it (land()). Only on the ground.
    float target = 0.0f;
    const float speed = glm::length(glm::vec2(m_velocity.x, m_velocity.z));
    if (speed > 0.05f && m_groundW > 0.5f) {
        const float braking = -glm::dot(glm::vec2(m_accel.x, m_accel.z), glm::vec2(m_velocity.x, m_velocity.z) / speed);
        if (braking > 0.0f) target = -std::min(s.maxDip, braking * s.perBraking);
    }
    target += m_crouch; // a jump's load (setCrouch)
    const float omega = 6.2831853f * std::max(0.1f, s.frequency);
    const float zeta = std::clamp(s.damping, 0.05f, 2.0f);
    // Semi-implicit Euler in steps of at most 1/240 s (stable at any frame rate).
    const int steps = std::max(1, static_cast<int>(std::ceil(dt * 240.0f)));
    const float h = dt / static_cast<float>(steps);
    for (int k = 0; k < steps; ++k) {
        m_dipVel += (-omega * omega * (m_dip - target) - 2.0f * zeta * omega * m_dipVel) * h;
        m_dip += m_dipVel * h;
    }
    if (m_dip < -s.maxDip) {
        m_dip = -s.maxDip;
        m_dipVel = std::max(m_dipVel, 0.0f);
    }
    // Never over standing: the spring's bounce back up lifted the hips to 1.07 of standing after the held jump's landing (the
    // jump proof 2026-11-30, 0.3 of maxDip allowed over); legs that took a landing straighten to standing, not past it.
    m_dip = std::min(m_dip, 0.0f);
    if (std::abs(m_dip) < 1e-4f) return;
    // Down in the world, into the pelvis' parent's frame.
    const glm::mat4 toModel = glm::inverse(toWorld);
    glm::vec3 down = glm::mat3(toModel) * glm::vec3(0.0f, m_dip, 0.0f);
    const int parent = rig.bones[static_cast<size_t>(m_pelvis)].parent;
    if (parent >= 0) {
        const std::vector<glm::mat4> world = poseToModel(rig, pose);
        down = glm::inverse(glm::mat3(world[static_cast<size_t>(parent)])) * down;
    }
    pose[static_cast<size_t>(m_pelvis)].t += down;
}

void CharacterIk::lockFeet(const ModelData& rig, Pose& pose, const glm::mat4& toWorld, const glm::vec3 clipAnkle[2], const glm::vec3 clipBall[2],
                           const glm::vec3& velocity, const GroundQuery& ground, float dt) {
    const Settings::FootLock& f = m_s.footLock;
    if (!m_leg[0].valid() || !m_leg[1].valid()) return;
    const glm::mat4 toModel = glm::inverse(toWorld);
    glm::mat3 rot(toWorld);
    for (int k = 0; k < 3; ++k) {
        const float len = glm::length(rot[k]);
        if (len > 1e-8f) rot[k] /= len;
    }
    // The body's own motion in the model's frame: a planted foot moves
    // the other way at the same speed in the clip.
    glm::vec3 bodyModel = glm::transpose(rot) * velocity;
    bodyModel.y = 0.0f;
    std::vector<glm::mat4> world = poseToModel(rig, pose);
    // 1. Which feet the clip has down. Planted in the clip? Low, and not
    // swinging forward: a foot in stance moves back under the body (in the
    // model's frame), one in the air goes forward past it. Still over the
    // ground counts too. (Comparing with the body's own speed alone fails
    // on stairs: the body stalls at each step while the clip walks on.)
    // With ballPivot the ball of the foot decides (task 122b): it stays
    // down through the push-off, when the heel and the ankle rise.
    // Walking pace: the ball pivot and the weight transfer are a walk's
    // (running, both feet leave the ground between steps, and a sprinter
    // lands on the ball anyway).
    const bool walking = glm::length(bodyModel) < f.transferMaxSpeed;
    for (int i = 0; i < 2; ++i) {
        Lock& L = m_lock[i];
        const bool byBall = f.ballPivot && m_ball[i] >= 0 && (L.state != LockState::Free ? L.byBall : walking);
        const glm::vec3 point = byBall ? clipBall[i] : clipAnkle[i];
        bool planted = false;
        if (L.haveLast && dt > 0.0f) {
            glm::vec3 v = (point - L.lastClip) / dt;
            v.y = 0.0f;
            const float body = glm::length(bodyModel);
            const glm::vec3 heading = body > 0.2f ? bodyModel / body : m_forward;
            L.glide = glm::length(v + bodyModel);
            const bool still = L.glide < f.plantSpeed;
            const bool goingBack = glm::dot(v, heading) < f.plantSpeed && body > 0.2f;
            const bool low = clipAnkle[i].y < m_ankleRest[i] + f.plantHeight || (byBall && clipBall[i].y < m_ballRest[i] + f.ballPlantHeight);
            planted = low && (still || goingBack);
        } else {
            L.glide = 0.0f;
            // The first frame (spawned, reset): a low foot of a body standing still stands (else
            // for one frame no foot was down, Settings::Balance's "never both feet up").
            const bool low = clipAnkle[i].y < m_ankleRest[i] + f.plantHeight || (byBall && clipBall[i].y < m_ballRest[i] + f.ballPlantHeight);
            // (A body spawned or reset already moving too: the clip has no earlier frame to give the
            // foot's speed, and a foot low over the ground is down at a walk's start, not in the air.)
            planted = low;
        }
        L.lastClip = point;
        L.haveLast = true;
        L.planted = planted && m_groundW > 0.5f && m_footW[i] <= 0.0f;
        // The clip's step rate: the time between one foot landing and the other's.
        if (L.planted && !m_clipWasPlanted[i]) {
            const float gap = m_clipClock - m_clipLastLand;
            if (m_clipLastLand >= 0.0f && gap > 0.25f && gap < 1.2f) m_clipStepRate = m_clipStepRate > 0.0f ? 0.5f * m_clipStepRate + 0.5f / gap : 1.0f / gap;
            m_clipLastLand = m_clipClock;
        }
        m_clipWasPlanted[i] = L.planted;
    }
    // A walking body never has both clip feet up: a stop from a run into a slow walk (the clip blending jog -> walk -> idle, the
    // planted test flickering on both feet for a frame) dropped both holds at once, both feet up and the hips jumping 17 x the pace
    // (Chaos Buddies' log, 2026-11-25). The foot that was down last frame, still low, stays down.
    if (walking && !m_lock[0].planted && !m_lock[1].planted) {
        for (int i = 0; i < 2; ++i) {
            if (m_lock[i].state == LockState::Free || m_groundW <= 0.5f || m_footW[i] > 0.0f) continue; // (held last frame)
            const bool lowish = clipAnkle[i].y < m_ankleRest[i] + 2.0f * f.plantHeight || (m_ball[i] >= 0 && clipBall[i].y < m_ballRest[i] + 2.0f * f.ballPlantHeight);
            if (lowish) {
                m_lock[i].planted = true;
                break;
            }
        }
    }
    if (m_plantBoth && m_groundW > 0.5f) // a jump's wind-up: both feet stand (setPlantBoth)
        for (int i = 0; i < 2; ++i)
            if (m_footW[i] <= 0.0f) m_lock[i].planted = true;
    m_clipClock += dt;
    // G119 round 2: the hips' left and middle (world, level), for how far each foot is on its own side.
    const glm::vec3 thighW[2] = { glm::vec3(toWorld * glm::vec4(positionOf(world[size_t(m_leg[0].upper)]), 1.0f)),
                                  glm::vec3(toWorld * glm::vec4(positionOf(world[size_t(m_leg[1].upper)]), 1.0f)) };
    glm::vec3 sideLeft = thighW[0] - thighW[1];
    sideLeft.y = 0.0f;
    const bool sidesOk = glm::length(sideLeft) > 1e-4f;
    if (sidesOk) sideLeft = glm::normalize(sideLeft);
    const glm::vec3 sideMid = 0.5f * (thighW[0] + thighW[1]);
    auto ownSide = [&](int i, const glm::vec3& p) { return (i == 0 ? 1.0f : -1.0f) * glm::dot(glm::vec3(p.x - sideMid.x, 0.0f, p.z - sideMid.z), sideLeft); };
    // G119 round 4: moving, a foot that is not held keeps FootLock::sideFloor on its own side of the hips' middle, whatever the
    // clip says (KHY_LEG_SIDE_FLOOR overrides it, 0 = before; KHY_LEG_SIDE_LOG=1 logs each frame it moved a foot).
    static const float sideFloorEnv = [] {
        const char* e = std::getenv("KHY_LEG_SIDE_FLOOR");
        return e && *e ? std::max(0.0f, khy::toFloat(e)) : -1.0f;
    }();
    static const bool sideLog = std::getenv("KHY_LEG_SIDE_LOG") && std::getenv("KHY_LEG_SIDE_LOG")[0] == '1';
    const float sideFloor = sideFloorEnv >= 0.0f ? sideFloorEnv : f.sideFloor;
    auto keepOwnSide = [&](int i, glm::vec3& p, const char* why) {
        if (sideFloor <= 0.0f || !sidesOk || m_standTime > 0.25f) return;
        const float now = ownSide(i, p);
        if (now >= sideFloor) return;
        p += (i == 0 ? 1.0f : -1.0f) * (sideFloor - now) * sideLeft;
        if (sideLog)
            log::get("Animation")->info("leg side: foot {} {} at {:.3f} m on its own side, moved out to {:.3f} (clock {:.2f} s)", i == 0 ? "l" : "r", why,
                                        double(now), double(sideFloor), double(m_clipClock));
    };
    // G119: the yaw of the feet that hold the body, standing (turnTo keeps the hips within TurnOrder::overFeet of it).
    {
        float sx = 0.0f, sz = 0.0f;
        int held = 0;
        for (const Lock& L : m_lock)
            if (L.state == LockState::Locked) {
                sx += std::cos(glm::radians(L.yaw));
                sz += std::sin(glm::radians(L.yaw));
                ++held;
            }
        // (Standing a moment: a run's stop kept its own footwork, the hips held back over a foot still braking slid it.)
        m_standTime = glm::length(bodyModel) < f.turnStepSpeed && m_groundW > 0.5f ? m_standTime + dt : 0.0f;
        m_feetYawOk = f.on && held > 0 && m_standTime > 0.25f;
        // G272 (2026-12-08): going faster than sideSlackSpeed (where a held foot may slide sideways with the body anyway), the hips
        // are no longer held to the standing pace. Turned about at the foot of the stairs and run up at once, they were still
        // 70 degrees off the way the body ran 0.25 s later (300 deg/s for 0.4 s after standing), the legs stepped across the
        // hips and the feet crossed 3-4 cm: it fell (the stairs proof n109 at 11.98 s at 60 fps, 20.20 s at 15).
        if (f.sideSlackSpeed > 0.0f && glm::length(bodyModel) > f.sideSlackSpeed) m_standLeft = 0.0f;
        if (m_feetYawOk) m_feetYaw = glm::degrees(std::atan2(sz, sx));
    }
    // G119 r7 (gate 23 probe, 7686a7b72: pattern 5 at 3.6 m/s 0.329 m wide where the clip's feet were 0.169, floor on and off
    // alike: sideFloor only ever moves a foot OUT, so it can never narrow a stance, and held feet are already kept within
    // sideSlack of the clip's by the slack below): moving, a foot that is not held (letting go, free, stepping) is never more than
    // sideSlack further out on its own side than the clip has it. Letting go after a stop it glided from the spot it was held on
    // while standing (no slack standing), the whole old stance wide. KHY_LEG_SIDE_CEIL=0 = before.
    static const bool sideCeilOn = !(std::getenv("KHY_LEG_SIDE_CEIL") && std::getenv("KHY_LEG_SIDE_CEIL")[0] == '0');
    const bool sideCeilMoving = sideCeilOn && f.sideSlack > 0.0f && sidesOk && m_standTime <= 0.25f && f.sideSlackSpeed > 0.0f &&
                                glm::length(glm::vec2(bodyModel.x, bodyModel.z)) >= f.sideSlackSpeed;
    auto keepNotWide = [&](int i, glm::vec3& p, const glm::vec3& clipAt, const char* why) {
        if (!sideCeilMoving) return;
        const float over = ownSide(i, p) - (ownSide(i, clipAt) + f.sideSlack);
        if (over <= 0.0f) return;
        p -= (i == 0 ? 1.0f : -1.0f) * over * sideLeft;
        if (sideLog)
            log::get("Animation")->info("leg side: foot {} {} {:.3f} m further out than the clip's, moved in (clock {:.2f} s)", i == 0 ? "l" : "r", why,
                                        double(over), double(m_clipClock));
    };
    // 2. Held, stepping or free, each foot.
    // The leg to put the ankle on `goal` (world), the sole keeping its turn.
    auto solveLeg = [&](int i, const glm::vec3& goal) {
        const size_t endBone = static_cast<size_t>(m_leg[i].end);
        const TwoBoneChain& leg = m_leg[i];
        const glm::quat footModel = rotationOf(world[endBone]);
        const glm::vec3 hip = positionOf(world[static_cast<size_t>(leg.upper)]);
        const glm::vec3 knee = positionOf(world[static_cast<size_t>(leg.lower)]);
        const glm::vec3 ankle = positionOf(world[endBone]);
        glm::vec3 bend = knee - (hip + ankle) * 0.5f;
        if (glm::length(bend) < 1e-3f) bend = m_forward;
        solveTwoBone(rig, pose, leg, glm::vec3(toModel * glm::vec4(goal, 1.0f)), knee + glm::normalize(bend) * 0.5f, 1.0f, world);
        // The sole keeps the angle the ground gave it.
        const int parent = rig.bones[endBone].parent;
        const glm::quat parentModel = parent >= 0 ? rotationOf(world[static_cast<size_t>(parent)]) : glm::quat(1, 0, 0, 0);
        pose[endBone].r = glm::normalize(glm::inverse(parentModel) * footModel);
        world = poseToModel(rig, pose);
    };
    // Balance (Balance.cpp): the way the body goes (or faces, standing), the pelvis over it, and
    // how far ahead of the pelvis a foot stands (one held or the clip's planted; -1 m: in the air).
    const Settings::Balance& bal = m_s.balance;
    glm::vec3 heading(velocity.x, 0.0f, velocity.z);
    if (glm::length(heading) < 0.2f) {
        heading = glm::mat3(toWorld) * m_forward;
        heading.y = 0.0f;
    }
    heading = glm::length(heading) > 1e-4f ? glm::normalize(heading) : glm::vec3(0.0f, 0.0f, 1.0f);
    const glm::vec3 pelvisW = m_pelvis >= 0 ? glm::vec3(toWorld * glm::vec4(positionOf(world[static_cast<size_t>(m_pelvis)]), 1.0f)) : glm::vec3(toWorld[3]);
    // By the ankle (a hold by the ball is a hand's width ahead of it).
    auto ballToAnkle = [&](int j) { return glm::mat3(toWorld) * (clipAnkle[j] - clipBall[j]); };
    auto standingAhead = [&](int j) {
        const Lock& S = m_lock[j];
        if (S.state != LockState::Free) return balance::ahead(S.byBall ? S.at + ballToAnkle(j) : S.at, pelvisW, heading);
        if (S.planted) return balance::ahead(glm::vec3(toWorld * glm::vec4(clipAnkle[j], 1.0f)), pelvisW, heading);
        return -1.0f;
    };
    // How far ahead of the pelvis a foot was drawn last frame, by the ankle (what the body stands on as seen: a held spot can be
    // well off where the foot is drawn).
    auto drawnAhead = [&](int j) { return m_drawnOk ? balance::ahead(m_drawnAnkle[j], m_drawnPelvis, heading) : 0.0f; };
    for (int i = 0; i < 2; ++i) {
        Lock& L = m_lock[i];
        const Lock& other = m_lock[1 - i];
        if (L.state != LockState::Stepping) L.stepBack = false;
        const size_t endBone = static_cast<size_t>(m_leg[i].end);
        // Held by what it took hold with; a free foot takes hold by the ball at a walk.
        const glm::vec3 ankleNow = glm::vec3(toWorld * glm::vec4(positionOf(world[endBone]), 1.0f));
        const glm::vec3 ballNow = m_ball[i] >= 0 ? glm::vec3(toWorld * glm::vec4(positionOf(world[static_cast<size_t>(m_ball[i])]), 1.0f)) : ankleNow;
        if (L.state == LockState::Free) {
            const bool was = L.byBall;
            L.byBall = f.ballPivot && m_ball[i] >= 0 && walking;
            // Still gliding back from a hold of the other kind: the same spot, the other point of the foot.
            if (was != L.byBall && L.weight > 0.0f) {
                L.at += L.byBall ? ballNow - ankleNow : ankleNow - ballNow;
                // And the clip height it is lifted from, by the same point
                // (else the lift jumps by the ankle's height over the ball:
                // the foot leapt 14 cm in a frame going from a walk to a run).
                L.clipY += L.byBall ? clipBall[i].y - clipAnkle[i].y : clipAnkle[i].y - clipBall[i].y;
            }
        }
        const bool byBall = L.byBall;
        // The point held: the ball (byBall) or the ankle, where it is drawn now.
        const glm::vec3 placed = byBall ? ballNow : ankleNow;
        const float clipY = byBall ? clipBall[i].y : clipAnkle[i].y;
        if (!f.on || m_groundW <= 0.5f || m_footW[i] > 0.0f) {
            // In the air, or the foot has a contact of its own: no lock.
            L.state = LockState::Free;
            L.weight = 0.0f;
            L.out = -1.0f;
            L.wait = 0.0f;
            L.balanced = glm::vec3(0.0f);
            L.balVel = glm::vec3(0.0f);
            continue;
        }
        // The other foot has the weight: it is down (the clip's) or held.
        const bool otherDown = other.planted || other.state == LockState::Locked;
        // G119: standing, a foot stepping round is in the air whatever the clip has it doing (both feet stepped at once in a spin).
        const bool standingStill = m_standTime > 0.25f;
        const bool otherStepping = standingStill && other.state == LockState::Stepping;
        // (A hold taken at a walk keeps the walk's rules until it lets go:
        // switching them mid-step as the body speeds up snapped the knee.)
        const bool single = f.weightTransfer && (L.state != LockState::Free ? L.byBall || walking : walking) && !otherDown;
        const float maxStretch = single ? std::max(f.maxStretch, f.maxStretchSingle) : f.maxStretch;
        const float stretch = glm::length(glm::vec2(placed.x - L.at.x, placed.z - L.at.z));
        L.single = single;
        const bool reachGo = L.reachGo;
        L.reachGo = false;
        // The clip has the foot down but the drawn sole is still well in the air over the ground under it.
        auto inAirOverGround = [&]() {
            if (f.holdMaxAir <= 0.0f || !ground) return false;
            const float scaleY = std::max(1e-4f, glm::length(glm::vec3(toWorld[1])));
            glm::vec3 hit, n;
            return ground(glm::vec3(placed.x, placed.y + 0.3f, placed.z), hit, n) && n.y > 0.7f &&
                   placed.y - (hit.y + scaleY * (byBall ? m_ballRest[i] : m_ankleRest[i])) > f.holdMaxAir;
        };
        // A step taken standing, the other foot ahead of the pelvis as drawn: it lands no further ahead than the pelvis, so the
        // feet straddle the centre of mass. (G272, 2026-12-08: stopped at the top after the walk up, the stair gait held the
        // right foot 12 cm ahead of the centre of mass; the left, 8 cm behind it, stepped to the clip's spot under the capsule,
        // which stood 10 cm ahead of the drawn pelvis (the stand lean), level with the right: both feet ahead and it fell 3 cm off its heels,
        // the stairs proof n109 at 25.70 s at 60 fps.)
        auto standStepTo = [&]() {
            if (!bal.on || !standingStill || !m_drawnOk) return;
            const float back = balance::standStepBack(ankleNow, m_drawnPelvis, heading, drawnAhead(1 - i), 0.9f * maxStretch);
            if (back <= 0.0f) return;
            L.stepBack = true;
            L.stepTo = placed - heading * back;
        };
        switch (L.state) {
        case LockState::Free:
            // The clip has the foot down but the drawn one is still in the air over a lower tread (a jog off a top edge: the
            // foot placer lowers it over a few frames): not held yet, or the hold keeps the height of the air for the whole stance
            // (the settle leaves a spot that far over the ground alone: 0.2-0.6 m, 1 s, 2026-11-25).
            if (L.planted && !inAirOverGround()) {
                // Take hold where the foot is drawn now (still gliding back
                // from the last hold, it holds there: no jump either way).
                L.at = (L.weight > 0.0f ? placed + L.shift : placed) + L.balanced;
                const glm::vec3 drawnAt = L.at;
                // The balance rules had the swinging foot held back from the clip's (0.4 m in a crouch walk): the hold
                // starts at full weight, there, and the step eases the gap away. At a fading-in weight the drawn foot
                // jumped 24 cm in one frame (the weight times the gap), 14 m/s and a 50 degree foot turn at every landing.
                if (glm::length(L.balanced) > 1e-3f) L.weight = 1.0f;
                L.clipY = clipY;
                L.settle = 0.0f;
                // A foot taken hold of with its heel on one tread and its ball over the next (a stair's edge under the
                // sole, 2026-11-25: jogging down, the held foot stood half off the edge for 0.6 s): moved along the sole until the
                // ball (going down) or the heel (going up) is on the other's tread, 3 cm in. The hold fades in, so it is no jump.
                if (f.edgeFix > 0.0f && ground && m_ball[i] >= 0) {
                    glm::vec3 sole = ballNow - ankleNow;
                    sole.y = 0.0f;
                    const float soleLen = glm::length(sole);
                    if (soleLen > 1e-3f) {
                        const glm::vec3 dir = sole / soleLen;
                        const glm::vec3 held = L.at + (ankleNow - placed); // the ankle's spot (L.at is the ball's when held by the ball)
                        const glm::vec3 ankleAt = held, heelAt = ankleAt - dir * (0.54f * soleLen), ballAt = ankleAt + dir * soleLen;
                        glm::vec3 hh, hb, n1, n2;
                        if (ground(glm::vec3(heelAt.x, heelAt.y + 0.3f, heelAt.z), hh, n1) && ground(glm::vec3(ballAt.x, ballAt.y + 0.3f, ballAt.z), hb, n2) &&
                            n1.y > 0.7f && n2.y > 0.7f && std::abs(hh.y - hb.y) > f.edgeDrop) {
                            float lo = 0.0f, hi = 1.0f; // heel .. ball: where the ground changes
                            for (int it = 0; it < 6; ++it) {
                                const float m = 0.5f * (lo + hi);
                                const glm::vec3 q = glm::mix(heelAt, ballAt, m);
                                glm::vec3 hq, nq;
                                const bool otherHere = !ground(glm::vec3(q.x, q.y + 0.3f, q.z), hq, nq) || std::abs(hq.y - hh.y) > 0.04f;
                                (otherHere ? hi : lo) = m;
                            }
                            const float edgeAlong = (lo + hi) * 0.5f * glm::length(ballAt - heelAt); // from the heel
                                            // Whichever is nearer: forward until the heel is on the ball's tread, or back until the ball is on the heel's.
                            const float len = glm::length(ballAt - heelAt);
                            const float fwd = edgeAlong + f.edgeFix, back = -(len - edgeAlong + f.edgeFix);
                            // (heel and ball must then lie on one tread: else the other way, else not at all)
                            auto flat = [&](float sh) {
                                float y0 = 0.0f;
                                for (int k = 0; k < 2; ++k) { // (the toes may overhang)
                                    const glm::vec3 q = heelAt + dir * (sh + (k == 0 ? 0.0f : 0.54f * soleLen + soleLen));
                                    glm::vec3 hq, nq;
                                    if (!ground(glm::vec3(q.x, q.y + 0.3f, q.z), hq, nq) || nq.y < 0.7f) return false;
                                    if (k == 0) y0 = hq.y;
                                    else if (std::abs(hq.y - y0) > 0.04f) return false;
                                }
                                return true;
                            };
                            const bool fwdFirst = std::abs(fwd) <= std::abs(back);
                            float shift = 0.0f;
                            bool any = false;
                            for (float sh : { fwdFirst ? fwd : back, fwdFirst ? back : fwd })
                                if (!any && std::abs(sh) <= f.edgeReach && flat(sh)) {
                                    shift = sh;
                                    any = true;
                                }
                            if (any) L.at += dir * shift;
                        }
                    }
                }
                // FootLock::lockInGlide: the clip's foot still gliding over the ground as it lands (a run plays its clip at
                // 0.6-0.7 of its stride), the hold starts that much in, so the drawn foot glides at most lockInGlide. Only
                // where it took hold where the foot is drawn (an edge fix moved the spot: that fades in as before).
                const float glideCap = lockInGlide(f);
                if (glideCap > 0.0f && L.glide > glideCap && glm::length(L.at - drawnAt) < 1e-4f)
                    L.weight = std::max(L.weight, 1.0f - glideCap / L.glide);
                L.state = glm::length(glm::vec2(placed.x - L.at.x, placed.z - L.at.z)) > maxStretch && !single && !otherStepping ? LockState::Stepping : LockState::Locked;
                L.step = 0.0f;
                L.wait = 0.0f;
                L.yaw = m_hipsYaw;
                {
                    // The floor it stands on: the highest under the ball and the ankle (bug 218-34: a
                    // ball held over a kerb's edge read the street below, the heel on the kerb).
                    glm::vec3 hit, n;
                    m_landFloorOk[i] = false;
                    for (const glm::vec3& at : { L.at, L.at + (ankleNow - placed) })
                        if (ground && ground(glm::vec3(at.x, at.y + 0.3f, at.z), hit, n) && n.y > 0.7f && (!m_landFloorOk[i] || hit.y > m_landFloor[i])) {
                            m_landFloor[i] = hit.y;
                            m_landFloorOk[i] = true;
                        }
                    m_landOrder[i] = ++m_landCount;
                }
            }
            break;
        case LockState::Locked:
            if (!L.planted) {
                // The clip lifts it: it glides back as it goes. With weight
                // transfer only once the other foot has the weight (or after
                // transferWait: both feet up, a run's flight).
                L.wait += dt;
                // G851 (walk_demo runproof 64bfb2a0a at 60 fps, f1080-1088): the trailing foot was still held on the last tread at
                // the foot of a sprint down while the other foot was in the air, so it waited transferWait (0.15 s) as the body sped
                // from 1.8 to 5 m/s away from it. The held leg ran out of reach and stand-tall's leg cap pulled the hips down 34 cm
                // in 6 frames, then the hips came back up as a squat. A held foot the clip lifts lets go once it is
                // stretched further than one leg can hold (maxStretch: maxStretchSingle on one leg): nothing stands on it any
                // more. KHY_LOCK_STRETCH_GO=0 = before.
                static const bool stretchGo = !(std::getenv("KHY_LOCK_STRETCH_GO") && std::getenv("KHY_LOCK_STRETCH_GO")[0] == '0');
                // G851 r2 (a96545f02: r1 changed nothing, the clip's foot stays near the held spot as the body runs off it, so the
                // stretch never passed 0.35 m): standTall saw the held leg pull the hips down out of reach (reachGo, last frame).
                if (!single || L.wait >= f.transferWait || (stretchGo && stretch > maxStretch) || reachGo) {
                    L.state = LockState::Free;
                    L.wait = 0.0f;
                }
            } else if (f.crossRelease > 0.0f && sidesOk && m_standTime <= 0.25f && ownSide(i, L.at) < 0.0f &&
                       ownSide(i, L.at) < ownSide(i, placed) - f.crossRelease) {
                // G119 round 2: moving, the body went sideways or turned over it (a sharp turn at a walk) and the held foot is
                // under the other leg, where the clip never has it: it steps out to the clip's spot, round the other leg
                // (stepAround). Let go to glide instead, it skated 35 cm on the ground; held, the legs crossed.
                L.state = LockState::Stepping;
                L.step = 0.0f;
                L.wait = 0.0f;
            } else if (stretch > maxStretch && !single && !otherStepping) {
                // Turned or shifted too far over it while standing: a step
                // (never on one leg: there is nothing to stand on meanwhile).
                L.state = LockState::Stepping;
                L.step = 0.0f;
                L.wait = 0.0f;
                standStepTo();
            } else if (bal.on && standingStill && otherDown && other.state != LockState::Stepping && drawnAhead(i) > bal.aheadMax &&
                       drawnAhead(1 - i) >= 0.0f && drawnAhead(i) > drawnAhead(1 - i)) {
                // G272 (2026-12-08): stopped from a walk, the last step had landed 19-20 cm ahead and the body stopped 4-5 cm behind
                // the other foot: both feet ahead of it, the centre of mass 7-8 cm behind the soles, and it stood so until it fell
                // (the stairs proof n109 at 25.3 s at 60 fps, 43.8 s at 15). Standing with both feet ahead, the one further
                // than aheadMax ahead steps back under the body, the other holding the weight: to the clip's spot, and no further
                // ahead of the pelvis than that spot's stretch allows (UAL's idle stands staggered, its forward foot 21 cm ahead:
                // stepped to it, both feet were still ahead and it fell all the same).
                L.state = LockState::Stepping;
                L.step = 0.0f;
                L.wait = 0.0f;
                L.stepBack = true;
                L.stepTo = placed - heading * std::clamp(balance::ahead(placed, pelvisW, heading), 0.0f, 0.9f * maxStretch);
            } else if (f.turnStep > 0.0f && std::abs(wrapDegrees(m_hipsYaw - L.yaw)) > f.turnStep && standingStill && otherDown &&
                       other.state != LockState::Stepping) {
                // G119: the body has turned over it, standing: it steps round under the new stance before the legs cross,
                // while the other foot holds the weight (one foot at a time).
                L.state = LockState::Stepping;
                L.step = 0.0f;
                L.wait = 0.0f;
                standStepTo();
            } else {
                L.wait = 0.0f;
            }
            break;
        case LockState::Stepping:
            // A longer step takes longer (the smoothstep peaks at 1.5 times
            // the distance over the time): never faster than releaseSpeed.
            if (L.step <= 0.0f) L.stepDur = std::max(f.stepTime, f.releaseSpeed > 0.0f ? 1.5f * stretch / f.releaseSpeed : 0.0f);
            L.step += L.stepDur > 0.0f ? dt / L.stepDur : 1.0f;
            if (L.step >= 1.0f) {
                L.state = L.planted ? LockState::Locked : LockState::Free;
                L.at = L.stepBack ? L.stepTo : placed;
                L.stepBack = false;
                L.clipY = clipY;
                L.settle = 0.0f;
                L.step = 0.0f;
                L.yaw = m_hipsYaw;
            }
            break;
        }
        if (f.sideSlack > 0.0f && sidesOk && L.state != LockState::Free &&
            glm::length(glm::vec2(bodyModel.x, bodyModel.z)) >= f.sideSlackSpeed) {
            // G119 round 3: going somewhere, the held point keeps within sideSlack of the clip's foot, side to side
            // (FootLock::sideSlack): it slides with the body instead of splaying or crossing the legs.
            // Across the hips, or (sideAlongTravel) across the way the body goes.
            glm::vec3 across = sideLeft;
            const glm::vec3 travel(velocity.x, 0.0f, velocity.z);
            if (f.sideAlongTravel && glm::length(travel) > 1e-3f) across = glm::normalize(glm::vec3(-travel.z, 0.0f, travel.x));
            const float d = glm::dot(glm::vec3(L.at.x - placed.x, 0.0f, L.at.z - placed.z), across); // (as ownSide: over the ground)
            if (std::abs(d) > f.sideSlack) {
                L.at -= std::copysign(std::abs(d) - f.sideSlack, d) * across;
                if (m_s.measure) m_slideSideM += double(std::abs(d) - f.sideSlack);
            }
        }
        const bool holding = L.state != LockState::Free;
        // A swinging foot under the balance rules (Balance.cpp), from `from` (world, the held point).
        auto balanced = [&](const glm::vec3& from, bool lettingGo) {
            if (!bal.on) return from;
            glm::vec3 p = lettingGo ? balance::between(from, L.at, placed, heading) : from;
            const glm::vec3 toAnkle = ankleNow - placed; // the cap is on the ankle
            glm::vec3 q = balance::capSwing(p + toAnkle, pelvisW, heading, standingAhead(1 - i), bal.aheadMax) - toAnkle;
            if (bal.smoothOmega > 0.0f && dt > 0.0f && glm::length(q - from - L.balanced) + glm::length(L.balVel) * dt > bal.smoothAbove) {
                // A change of the offset bigger than smoothAbove in a frame (the other foot landing or lifting, the cap on or
                // off): it eases, from last frame's offset and its speed. Smaller ones hold at once (the rule is exact).
                const glm::vec3 want = q - from;
                const float w = bal.smoothOmega;
                L.balVel += (w * w * (want - L.balanced) - 2.0f * w * L.balVel) * dt;
                q = from + L.balanced + L.balVel * dt;
            }
            // Never back into a step: held back from the clip's foot, the heel must stay on the ball's tread (walking down the
            // stone stairs at 15 fps the swinging foot was held back 15-30 cm as it came down and landed with its heel 196 mm
            // inside the step behind; the sole rule then lifted it out in one frame, 19 cm: G406, PC n107). Held back only as
            // far as the heel's ground stays the ball's, or no higher than the sole rule turns the foot up to (a 5 cm kerb: the
            // sole turns over it; held there instead, the run start off a kerb stood with both feet ahead, KerbGait).
            if (ground && m_ball[i] >= 0 && glm::length(q - from) > 1e-3f) {
                glm::vec3 sole = ballNow - ankleNow;
                sole.y = 0.0f;
                const float len = glm::length(sole);
                if (len > 1e-3f) {
                    const glm::vec3 dir = sole / len, toAnkleHere = ankleNow - placed;
                    auto floorAt = [&](const glm::vec3& at, float& y) {
                        glm::vec3 h, n;
                        if (!ground(glm::vec3(at.x, at.y + 0.3f, at.z), h, n) || n.y < 0.7f) return false;
                        y = h.y;
                        return true;
                    };
                    auto onOneTread = [&](const glm::vec3& pHere) {
                        float yh = 0.0f, yb = 0.0f;
                        const glm::vec3 ankle = pHere + toAnkleHere;
                        if (!floorAt(ankle - dir * (0.54f * len), yh) || !floorAt(ankle + dir * len, yb)) return true; // (nothing known: as before)
                        return yh <= yb + std::sin(m_s.soleMaxPitch) * len;
                    };
                    if (!onOneTread(q)) {
                        float lo = 0.0f, hi = 1.0f; // from `from` (0) to the held-back spot (1)
                        for (int it = 0; it < 8; ++it) {
                            const float m = 0.5f * (lo + hi);
                            (onOneTread(glm::mix(from, q, m)) ? lo : hi) = m;
                        }
                        q = glm::mix(from, q, lo);
                    }
                }
            }
            return q;
        };
        if (holding) {
            L.weight += (1.0f - L.weight) * fade(dt, f.lockIn);
            L.out = -1.0f;
            L.balanced = glm::vec3(0.0f);
            L.balVel = glm::vec3(0.0f);
        } else if (L.weight > 0.0f) {
            if (L.out < 0.0f) {
                L.out = 0.0f;
                L.outFrom = L.weight;
                L.outShift = L.shift;
                L.outTime = std::max(f.releaseTime, f.releaseSpeed > 0.0f ? 1.875f * glm::length(L.shift) / f.releaseSpeed : 0.0f);
            }
            L.out = std::min(1.0f, L.out + (L.outTime > 0.0f ? dt / L.outTime : 1.0f));
            const float s = L.out;
            const float left = 1.0f - s * s * s * (10.0f + s * (-15.0f + 6.0f * s));
            L.weight = L.outFrom * left;
            // Letting go, the foot goes with the clip's foot, the gap the hold
            // left easing away: before, it glided toward the spot it was held
            // on while the clip's foot ran ahead (starting to walk the gap grew
            // to 48 cm and a quick step had to close it, a twitch).
            L.shift = L.outShift * left;
            if (L.weight < 1e-3f) {
                L.weight = 0.0f;
                L.shift = glm::vec3(0.0f);
            }
            glm::vec3 p = balanced(placed + L.shift, L.weight > 0.0f);
            // (Moving, the glide back goes round the other leg too, as a step does: FootLock::stepAround.)
            if (f.stepAround > 0.0f && sidesOk && m_standTime <= 0.25f) {
                const float want = std::min(ownSide(i, placed), f.stepAround), now = ownSide(i, p);
                if (now < want) p += (i == 0 ? 1.0f : -1.0f) * (want - now) * sideLeft;
            }
            keepNotWide(i, p, placed, "let go"); // (then the floor: it wins, the legs never cross)
            keepOwnSide(i, p, "let go");
            L.balanced = p - (placed + L.shift);
            const glm::vec3 goal = p + (ankleNow - placed);
            if (glm::length(goal - ankleNow) >= 1e-4f) solveLeg(i, goal);
            continue;
        }
        if (!holding) {
            // Free and let go: the clip's foot, under the balance rules.
            L.weight = 0.0f;
            L.shift = glm::vec3(0.0f);
            glm::vec3 p = balanced(placed, false);
            keepNotWide(i, p, placed, "free");
            keepOwnSide(i, p, "free");
            L.balanced = p - placed;
            if (glm::length(L.balanced) >= 1e-4f) solveLeg(i, p + (ankleNow - placed));
            continue;
        }
        if (L.weight < 1e-3f) {
            L.weight = 0.0f;
            L.shift = glm::vec3(0.0f);
            continue;
        }
        // Held where it landed, at the height it landed at (on a stair the
        // ground under the clip's foot can be the next step: following it
        // would snap the leg), moved up and down only as the clip moves it.
        // Task 122c: before, only up. Taken at heel strike by the ball, with
        // the toes still 7 cm up, the ball was then held 7 cm over the
        // ground all through the stance as the clip put the sole down: the
        // standing foot floated and its knee bent by as much (Kees: "it
        // feels like the character is floating", "walking with bent knees").
        const float lift = m_s.footLock.followDown ? clipY - L.clipY : std::max(0.0f, clipY - L.clipY);
        // Task 122h: onto the ground under the held spot. The held point (ball or ankle) belongs at
        // the ground there plus its rest height, plus what the clip has it over its rest (a heel
        // or a ball coming up); the hold eases there. Only held, not stepping; ground much higher
        // or lower than the hold (the spot over a step's edge, a ray past the beam) is left alone.
        if (L.state == LockState::Locked && f.groundSettle > 0.0f && ground && dt > 0.0f) {
            const float scaleY = std::max(1e-4f, glm::length(glm::vec3(toWorld[1])));
            const float rest = byBall ? m_ballRest[i] : m_ankleRest[i];
            const float held = L.at.y + lift + L.settle;
            glm::vec3 hit, n;
            if (ground(glm::vec3(L.at.x, held + 0.3f, L.at.z), hit, n) && n.y > 0.7f) {
                const float want = hit.y + scaleY * (rest + std::max(0.0f, clipY - rest));
                if (want - held < f.settleReach && held - want < f.settleDrop) L.settle += (want - held) * fade(dt, f.groundSettle);
            }
        }
        glm::vec3 target(L.at.x, L.at.y + lift + L.settle, L.at.z);
        if (L.state == LockState::Stepping) {
            const float p = L.step * L.step * (3.0f - 2.0f * L.step);
            // From where it was held, the clip's lift included (task 122g: the step started
            // from the bare spot, so a foot held lifted, a push-off's heel or followDown's
            // height, dropped by that much in one frame: a 33 degree knee pop on stopping).
            target = glm::mix(glm::vec3(L.at.x, L.at.y + lift + L.settle, L.at.z), L.stepBack ? L.stepTo : placed, p);
            target.y += f.stepHeight * std::sin(3.14159265f * L.step);
            // G119 round 2: moving, a step goes round the other leg, not under it (from a spot the body went sideways over,
            // the straight line passed under the other hip: the legs crossed for 0.1 s).
            if (f.stepAround > 0.0f && sidesOk && m_standTime <= 0.25f) {
                const float want = std::min(ownSide(i, placed), f.stepAround), now = ownSide(i, target);
                if (now < want) target += (i == 0 ? 1.0f : -1.0f) * (want - now) * sideLeft;
            }
            keepNotWide(i, target, placed, "stepping");
            keepOwnSide(i, target, "stepping");
        }
        // Held by the ball: the ankle goes where the foot, turned as it is
        // now (the heel up in a push-off), has its ball on that spot.
        L.shift = (target - placed) * L.weight;
        const glm::vec3 goal = placed + L.shift + (ankleNow - placed);
        if (glm::length(goal - ankleNow) < 1e-4f) continue;
        solveLeg(i, goal);
    }
}

// Stand tall (task 122c): the pelvis as high as the standing legs let it,
// up to Settings::StandTall::height. For each foot that stands (the clip
// has it down or the lock holds it), the hip may rise until the leg is
// `reach` of its length from the ankle where it is now:
//   rise <= (ankle.y - hip.y) + sqrt(R^2 - h^2)
// (h the hip's distance from the ankle over the ground). The lowest of
// those, with a foot in the air leaving `slack`, is how far the pelvis may
// go; both legs are then solved to their ankles again, the soles keeping
// their turn. The knee of a standing leg comes out near straight, the
// swing leg bends as much as it needs.
void CharacterIk::standTall(const ModelData& rig, Pose& pose, const glm::mat4& toWorld, float clipPelvisY, float dt) {
    const Settings::StandTall& s = m_s.tall;
    if (!s.on || m_pelvis < 0 || !m_leg[0].valid() || !m_leg[1].valid() || m_groundW <= 0.0f) {
        m_tall = 0.0f;
        m_haveTall = false;
        return;
    }
    std::vector<glm::mat4> world = poseToModel(rig, pose);
    const glm::vec3 pelvis = positionOf(world[static_cast<size_t>(m_pelvis)]);
    // Where it should stand: the idle's height (or the clip's, if higher), less the landing's dip.
    const float w = glm::clamp(s.weight, 0.0f, 1.0f) * m_groundW;
    const float tallY = s.height > 0.0f ? std::max(clipPelvisY, s.height) : clipPelvisY;
    // Bug 218-34 (Kees: "the optimal standing height over the ground of the supporting foot"):
    // the height is over the floor the foot that took the weight last stands on, not over the
    // model's origin. The body's origin lags behind a step up onto a kerb (the capsule eases up),
    // and the hips stayed 3 cm low over the kerb for the whole step.
    // No foot holding (a run's flight): the last floor, as far over the origin as it was.
    {
        float floorY = 0.0f;
        const float scaleY = std::max(1e-4f, glm::length(glm::vec3(toWorld[1])));
        const bool haveFloor = leadFloor(floorY);
        // The same floor as last frame, the origin moving over it (the capsule easing down off a
        // kerb): the eased rise moves with the origin, so the hips hold their height over the
        // floor instead of lagging the origin down by the half-life (2-3 cm on a run start).
        // (Down only: going up a slope the hips go up with the body over it.)
        if (haveFloor && m_haveTall && m_tallFloorOk && std::abs(floorY - m_tallFloorY) < 1e-4f) m_tall += std::max(0.0f, m_tallOriginY - toWorld[3].y) / scaleY;
        m_tallFloorOk = haveFloor;
        m_tallFloorY = floorY;
        m_tallOriginY = toWorld[3].y;
        if (haveFloor) {
            const float want = std::clamp((floorY - toWorld[3].y) / scaleY, -s.maxDrop, s.maxRaise);
            // Down no faster than the hips go down stepping off (FootPlacer's pelvisDropSpeed): a
            // foot landing 10 cm lower dropped the hips at 1.3 m/s.
            const float maxDown = m_haveTall && dt > 0.0f ? m_s.feet.pelvisDropSpeed * dt / scaleY : 1e9f;
            m_tallSupport = std::max(want, m_tallSupport - maxDown);
        }
    }
    const float support = m_tallSupport;
    // (less the landing's dip: m_dip is negative going down, world metres. It was taken away, so standing tall lifted the hips
    // back up by the dip and as much again: every landing on stiff legs, the hips at 0.97 to 1.00 of standing right after a
    // standing jump, the jump proof 2026-11-30.)
    const float target = clipPelvisY + (tallY - clipPelvisY) * w + support * w + m_dip / std::max(1e-4f, glm::length(glm::vec3(toWorld[1])));
    // (maxRaise over the clip is over the clip on the supporting floor: the origin going down a kerb
    // with the foot still up there held the hips 4 cm low at the cap.)
    const float wantRise = std::min(target - pelvis.y, clipPelvisY + s.maxRaise + std::max(0.0f, support * w) - pelvis.y);
    float caps[3] = { wantRise, 0.0f, 0.0f };
    const float dipModel = m_dip / std::max(1e-4f, glm::length(glm::vec3(toWorld[1])));
    glm::vec3 ankle[2];
    // G851 r2 (walk_demo runproof 64bfb2a0a/a96545f02, 60 fps, foot of the sprint down, f1080-1090): the trailing foot, held on
    // its ball while the clip lifts it and the other foot is in the air, bound the hips through its leg cap as the body ran
    // 0.8 m off it: rise 0.15 -> 0.00 in 4 frames, then the same again while it let go (pelvis -9.9, -8.8, -9.1 cm a frame).
    // Nothing stands on such a foot: it no longer pulls the hips down past kReachGoDrop under where they are, and it lets
    // go next frame (Lock::reachGo). KHY_LOCK_REACH_GO=0 = before.
    static const bool reachGoOn = !(std::getenv("KHY_LOCK_REACH_GO") && std::getenv("KHY_LOCK_REACH_GO")[0] == '0');
    constexpr float kReachGoDrop = 0.03f; // model m (~world m): a lifted held foot may lower the hips this much under the last frame's
    for (int i = 0; i < 2; ++i) {
        const Lock& L = m_lock[i];
        const float down = (L.planted || L.state == LockState::Locked) && m_footW[i] <= 0.0f ? 1.0f : 0.0f;
        m_tallDown[i] = m_haveTall ? m_tallDown[i] + (down - m_tallDown[i]) * fade(dt, s.standIn) : down;
        ankle[i] = positionOf(world[static_cast<size_t>(m_leg[i].end)]);
        const glm::vec3 hip = positionOf(world[static_cast<size_t>(m_leg[i].upper)]);
        const float R = s.reach * m_legLength[i];
        const float h2 = (hip.x - ankle[i].x) * (hip.x - ankle[i].x) + (hip.z - ankle[i].z) * (hip.z - ankle[i].z);
        // Less the dip: where the legs bind (standing, they nearly always do: the idle's 4-5 cm short of straight), standing tall
        // lifted the hips by as much as settleDown put them down, so no landing and no jump's load ever bent the knees (the held
        // standing jump's 14 cm squat showed as none, its landing "stiff", the jump proof 2026-11-30, KHY_JUMP_TRACE).
        caps[i + 1] = (ankle[i].y - hip.y) + std::sqrt(std::max(0.0f, R * R - h2)) + (1.0f - m_tallDown[i]) * s.slack + dipModel;
    }
    if (reachGoOn && m_haveTall)
        for (int i = 0; i < 2; ++i) {
            Lock& L = m_lock[i];
            const bool liftedHeld = !L.planted && L.single && (L.state == LockState::Locked || (L.out >= 0.0f && L.weight > 0.0f));
            if (!liftedHeld || caps[i + 1] >= m_tall - kReachGoDrop) continue;
            if (static const bool trace = std::getenv("KHY_JUMP_TRACE") != nullptr; trace)
                std::fprintf(stderr, "ST reach go %c cap %.3f tall %.3f\n", i == 0 ? 'L' : 'R', double(caps[i + 1]), double(m_tall));
            caps[i + 1] = std::max(caps[i + 1], std::min(caps[0], caps[2 - i]));
            if (L.state == LockState::Locked) L.reachGo = true;
        }
    // The lowest of the three, rounded (a soft minimum over `soften` m):
    // where one leg takes over from the other the pelvis turns smoothly,
    // not with a kink the knees would snap through (a near-straight knee
    // turns fast for a small change of the hip's height).
    float rise = std::min(caps[0], std::min(caps[1], caps[2]));
    if (s.soften > 0.0f) {
        double sum = 0.0;
        for (float c : caps) sum += std::exp(-double(c - rise) / double(s.soften));
        rise -= s.soften * static_cast<float>(std::log(sum));
    }
    rise = std::max(rise, -s.maxDrop);
    // Both ways eased (half-lives); down much quicker: a standing leg stretches a few mm at most.
    if (m_haveTall && dt > 0.0f) {
        const float h = rise > m_tall ? s.riseHalfLife : s.dropHalfLife;
        if (h > 0.0f) rise = m_tall + (rise - m_tall) * (1.0f - std::exp(-0.69314718f * dt / h));
    }
    if (static const bool trace = std::getenv("KHY_JUMP_TRACE") != nullptr; trace)
        std::fprintf(stderr, "ST clip %.3f pelvis %.3f tallY %.3f support %.3f dip %.3f target %.3f caps %.3f %.3f %.3f rise %.3f\n", double(clipPelvisY), double(pelvis.y), double(tallY), double(support), double(m_dip), double(target), double(caps[0]), double(caps[1]), double(caps[2]), double(rise));
    m_tall = rise;
    m_haveTall = true;
    if (std::abs(rise) < 1e-5f) return;
    const int parent = rig.bones[static_cast<size_t>(m_pelvis)].parent;
    const glm::mat4 parentWorld = parent >= 0 ? world[static_cast<size_t>(parent)] : glm::mat4(1.0f);
    pose[static_cast<size_t>(m_pelvis)].t = glm::vec3(glm::inverse(parentWorld) * glm::vec4(pelvis + glm::vec3(0.0f, rise, 0.0f), 1.0f));
    glm::quat footModel[2];
    for (int i = 0; i < 2; ++i) footModel[i] = rotationOf(world[static_cast<size_t>(m_leg[i].end)]);
    world = poseToModel(rig, pose);
    for (int i = 0; i < 2; ++i) {
        const TwoBoneChain& leg = m_leg[i];
        const glm::vec3 hip = positionOf(world[static_cast<size_t>(leg.upper)]), knee = positionOf(world[static_cast<size_t>(leg.lower)]);
        glm::vec3 bend = knee - (hip + positionOf(world[static_cast<size_t>(leg.end)])) * 0.5f;
        if (glm::length(bend) < 1e-3f) bend = m_forward;
        solveTwoBone(rig, pose, leg, ankle[i], knee + glm::normalize(bend) * 0.5f, 1.0f, world);
        const size_t end = static_cast<size_t>(leg.end);
        const int fp = rig.bones[end].parent;
        const glm::quat parentModel = fp >= 0 ? rotationOf(world[static_cast<size_t>(fp)]) : glm::quat(1, 0, 0, 0);
        pose[end].r = glm::normalize(glm::inverse(parentModel) * footModel[i]); // (the other leg's bones don't hang from this foot)
    }
}

bool CharacterIk::stairDropFadeOn() const {
    static const int env = [] { const char* e = std::getenv("KHY_STAIR_DROP_FADE"); return e && *e ? (khy::toInt(e) != 0 ? 1 : 0) : -1; }();
    return env >= 0 ? env == 1 : m_s.stairDropFade;
}

// G404 (BUILD g37 on 18d740028: the fade alone changed nothing at the top): the stair gait also stops at once, not
// faded, when the body leaves the ground (StairGait::update, !grounded: weight 0 that frame). Running up, a stride
// off the top tread can be such a flight (the cause found by reading, KHY_STAIR_LOG=1 shows it), and the hips' stair raise (up to stairMaxRaise, the legs nearly straight
// on the treads) vanished in that one frame: the hips fell to the clip's height (stairs proof 15 fps, "pelvis -19 to
// -21 cm in a frame"). What the hips were moved the last frame the gait had them (m_stairLeft) eases out here
// instead, at stairRiseHalfLife. With stairDropFade off: gone at once, as before.
void CharacterIk::stairLetGo(const ModelData& rig, Pose& pose, float dt) {
    // KHY_STAIR_LOG=1: one line the frame the gait stops with the hips still moved, for the stairs proof's before/after.
    static const bool logOn = std::getenv("KHY_STAIR_LOG") && std::getenv("KHY_STAIR_LOG")[0] == '1';
    if (m_stairOnLast && logOn && std::abs(m_stairLeft) > 0.01f)
        log::get("Player")->info("stair gait stopped at once: the hips' stair move {:.1f} cm {}", m_stairLeft * 100.0f,
                                 stairDropFadeOn() ? "eased out" : "dropped in this frame (KHY_STAIR_DROP_FADE=0)");
    m_stairOnLast = false;
    if (!stairDropFadeOn() || dt <= 0.0f || m_pelvis < 0) {
        m_stairLeft = 0.0f;
        return;
    }
    m_stairLeft = stairLetGoStep(m_stairLeft, dt, m_s.stairRiseHalfLife);
    if (m_stairLeft == 0.0f) return;
    const std::vector<glm::mat4> world = poseToModel(rig, pose);
    const glm::vec3 now = positionOf(world[static_cast<size_t>(m_pelvis)]);
    const int parent = rig.bones[static_cast<size_t>(m_pelvis)].parent;
    const glm::mat4 parentWorld = parent >= 0 ? world[static_cast<size_t>(parent)] : glm::mat4(1.0f);
    pose[static_cast<size_t>(m_pelvis)].t = glm::vec3(glm::inverse(parentWorld) * glm::vec4(now + glm::vec3(0.0f, m_stairLeft, 0.0f), 1.0f));
}

float CharacterIk::stairLetGoStep(float left, float dt, float halfLife) {
    if (dt <= 0.0f) return left;
    left *= std::exp(-0.69314718f * dt / std::max(1e-3f, halfLife));
    return std::abs(left) < 1e-4f ? 0.0f : left;
}

// Task 122i: the legs on the stair gait's feet. The hips go down as far as it takes for both
// legs to reach their ankles within `reach` of their length (and back up when they no longer
// need it), on a critically damped spring each way: the "gimbal" over both legs, never a leg
// pulled straight or a foot short of its tread. Each leg is then solved to its ankle (blended by
// the stair gait's weight), the knee forward; a standing foot lies flat (the rest pose's turn),
// one in the air is between flat and the clip's.
void CharacterIk::stairLegs(const ModelData& rig, Pose& pose, const glm::mat4& toWorld, float dt) {
    if (m_pelvis < 0 || !m_leg[0].valid() || !m_leg[1].valid()) return;
    const float w = m_stair.weight();
    const glm::mat4 toModel = glm::inverse(toWorld);
    std::vector<glm::mat4> world = poseToModel(rig, pose);
    // Each foot goes over to the stair gait (and back to the clip) only while it is in the air:
    // mixing a standing stair foot with the clip's moving one slid it along the tread (the 122i PC
    // run: 20-37 cm a step where the stairs begin and end). A foot changes hands over its swing.
    float wf[2];
    {
        const float to = m_stair.fadingOut() ? 0.0f : 1.0f;
        for (int i = 0; i < 2; ++i) {
            const StairGait::Foot& f = m_stair.foot(i);
            float& v = m_stairFootW[i];
            if (dt > 0.0f && !f.planted) {
                const float rate = 1.0f / std::max(0.1f, 0.6f * f.duration);
                v += std::clamp(to - v, -rate * dt, rate * dt);
            }
            // A foot that stands for the gait AND the clip goes over at once with the gait's weight (2026-11-25,
            // 218-36 stairs-5: starting to walk at the foot of a flight, the foot that did not swing first
            // stayed on the clip, the clip lifted it into the riser (toes 10 cm in the step) while the gait
            // thought it stood and let the other foot swing for 0.7 s: both feet in the air for 15 frames).
            if (f.planted && m_lock[i].planted && !m_stair.fadingOut()) v = std::max(v, w);
            // (and never more than the gait's own weight: it may stop before a foot has swung)
            // The foot the gait stands on while its other foot swings stays on the tread, also as the gait fades out
            // (stairs-5 f266, the top landing: the clip lifted this foot as the gait swung the other: both up).
            if (f.planted && !m_stair.foot(1 - i).planted && w > 0.0f) v = std::max(v, std::min(std::min(w, 0.6f), v + dt / 0.15f)); // (eased in over 0.15 s, not a step: 900 m/s^2 in the foot at f263)
            v = std::min(v, w);
            wf[i] = v;
        }
    }
    glm::vec3 target[2];
    for (int i = 0; i < 2; ++i) {
        const glm::vec3 ankle = positionOf(world[static_cast<size_t>(m_leg[i].end)]);
        target[i] = glm::mix(ankle, glm::vec3(toModel * glm::vec4(m_stair.foot(i).at, 1.0f)), wf[i]);
    }
    // The hips' height as the clip and the layers before left it, smoothed down stairs (a
    // critically damped spring, stairPelvisHalfLife): the walk clip's bob and a lock or a
    // settle starting with a swing moved it up to 4 cm in one frame, a jolt on every step.
    const glm::vec3 now = positionOf(world[static_cast<size_t>(m_pelvis)]);
    if (!m_stairPelvisOk || dt <= 0.0f) {
        m_stairPelvisY = now.y;
        m_stairPelvisVel = 0.0f;
        m_stairPelvisOk = true;
    } else {
        const float y = 2.0f * 0.69314718f / std::max(1e-3f, m_s.stairPelvisHalfLife);
        const float gap = m_stairPelvisY - now.y;
        const float j1 = m_stairPelvisVel + gap * y;
        const float e = std::exp(-y * dt);
        m_stairPelvisY = now.y + e * (gap + j1 * dt);
        m_stairPelvisVel = e * (m_stairPelvisVel - j1 * y * dt);
    }
    // (going down only: up the stairs the hips follow the legs, which push them up a tread at a
    // time, and holding them back left a leg short, a knee snapping straight)
    m_stairPelvisDown += ((m_stair.goingDown() ? 1.0f : 0.0f) - m_stairPelvisDown) * std::min(1.0f, dt * 4.0f);
    const float smoothY = now.y + (m_stairPelvisY - now.y) * w * m_stairPelvisDown;
    const float lift = smoothY - now.y; // the hips' smoothing moves them by this before the drop
    // How far down the hips must go (model space), or, with both legs slack, how far up: on stairs
    // the walk clip's hips (bent knees for flat ground) are raised until the legs are nearly straight
    // under them (a person climbing stands tall over the leg that carries the weight; Kees: "keep your
    // hips up into your torso in balance"). standTall does this on flat ground; here, per tread.
    // Bug 218-34 (Kees: "never crouch on stairs"): only the legs that stand say how low the hips go;
    // a swinging leg reaching for the next tread bends (the hips don't come down to it). Neither
    // planted (a run's flight): both, as before.
    const bool anyPlanted = m_stair.foot(0).planted || m_stair.foot(1).planted;
    auto needFor = [&](float reach) {
        float n = -1e9f;
        for (int i = 0; i < 2; ++i) {
            // (a swinging leg joins in as it comes down onto its tread: reach-limited 9 cm short at t 0.98, it was set down
            // in one frame as it landed, stairs-2 f246: 590 m/s^2)
            if (anyPlanted && !m_stair.foot(i).planted && m_stair.foot(i).t < 0.7f) continue;
            const glm::vec3 hip = positionOf(world[static_cast<size_t>(m_leg[i].upper)]);
            const float R = reach * m_legLength[i];
            const float h2 = (hip.x - target[i].x) * (hip.x - target[i].x) + (hip.z - target[i].z) * (hip.z - target[i].z);
            const float reachY = h2 < R * R ? std::sqrt(R * R - h2) : 0.0f;
            n = std::max(n, (hip.y + lift - target[i].y) - reachY);
        }
        return n;
    };
    float need = needFor(0.97f);
    if (need < 0.0f) need = std::min(0.0f, needFor(m_s.stairStandReach)) * w; // standTall has the rest as it blends out
    need = std::clamp(need, -m_s.stairMaxRaise, 0.45f);
    if (dt > 0.0f) {
        const float half = need > m_stairDrop ? m_s.stairCrouchHalfLife : m_s.stairRiseHalfLife;
        const float y = 2.0f * 0.69314718f / std::max(1e-3f, half);
        const float gap = m_stairDrop - need;
        const float j1 = m_stairDropVel + gap * y;
        const float e = std::exp(-y * dt);
        m_stairDrop = need + e * (gap + j1 * dt);
        m_stairDropVel = e * (m_stairDropVel - j1 * y * dt);
        // A leg is never left short: the hips are at least as low as it takes.
        if (m_stairDrop < need - 0.03f) {
            m_stairDrop = need - 0.03f;
            m_stairDropVel = std::max(m_stairDropVel, 0.0f);
        }
    } else {
        m_stairDrop = need;
    }
    // (G404: faded with the gait's weight, so nothing is left to vanish the frame the gait lets go: Settings::stairDropFade)
    const bool dropFade = stairDropFadeOn();
    float drop = std::max(-m_s.stairMaxRaise, m_stairDrop) * (dropFade ? w : 1.0f);
    // G404 r5 (walk_demo runproof a8252948f at 15 fps: the hips dipped 10.7 and 13.9 cm in one frame at the start of each climb,
    // before r4 too): the first step up leaves the foot behind far below its hip, and "never a leg short" took the hips down all
    // at once. Under 40 fps the hips go down no faster than stepping off a kerb (FootPlacer's pelvisDropSpeed); the leg reaches
    // softly (soft IK) for those frames. Over 40 fps untouched (a 60 fps frame is short enough). KHY_STAIR_DIP_LIMIT=0 = before.
    static const bool dipLimit = !(std::getenv("KHY_STAIR_DIP_LIMIT") && std::getenv("KHY_STAIR_DIP_LIMIT")[0] == '0');
    if (!m_stairOnLast) {
        m_stairDropShown = 0.0f;
        m_stairHipsSet = false;
    }
    const float dipScaleY = std::max(1e-4f, glm::length(glm::vec3(toWorld[1])));
    if (dipLimit && dt > 1.0f / 40.0f) {
        drop = std::min(drop, m_stairDropShown + m_s.feet.pelvisDropSpeed * dt / dipScaleY);
        // G404 r6 (BUILD 4e75014fb, r5 in: still 7.8-9.4 cm a frame at 15 fps): r5 held the drop to a kerb's pace (5.7-5.9 cm a
        // 15 fps frame) but the body itself came down 3.4 cm that frame as well. Now the hips in the world go down no more than
        // kStairHipsStep a frame, the body's own move counted (raised back up if need be, no more than stairMaxRaise).
        constexpr float kStairHipsStep = 0.04f; // m a frame
        // G851 r3 (BUILD 61bc88178, 15 fps sprint down the everyday steps f600-613): going down the body itself drops 7-9 cm a
        // frame, so the 4 cm world cap held the hips back (pelvis over the body 0.81 -> 1.01 m in 10 frames, 4.0 cm a frame),
        // until the legs could not reach and they fell 16.3 and 17.7 cm in two frames (pelvis minus body +9 cm a frame). Going
        // down the cap counts the body's own drop: the hips go down at most kStairHipsStep more than the body did.
        // Climbing (G404's case) unchanged. KHY_STAIR_HIPS_FOLLOW=0 = before.
        static const bool follow = !(std::getenv("KHY_STAIR_HIPS_FOLLOW") && std::getenv("KHY_STAIR_HIPS_FOLLOW")[0] == '0');
        const float bodyDrop = follow && m_stairHipsSet && m_stair.goingDown() ? std::max(0.0f, m_stairOriginWorld - toWorld[3].y) : 0.0f;
        const float step = kStairHipsStep + bodyDrop;
        const float hipsWorld = toWorld[3].y + dipScaleY * (smoothY - drop);
        if (m_stairHipsSet && hipsWorld < m_stairHipsWorld - step)
            drop = std::max(-m_s.stairMaxRaise, smoothY - (m_stairHipsWorld - step - toWorld[3].y) / dipScaleY);
    }
    m_stairDropShown = drop;
    m_stairHipsWorld = toWorld[3].y + dipScaleY * (smoothY - drop);
    m_stairOriginWorld = toWorld[3].y;
    m_stairHipsSet = true;
    m_stairOnLast = true;
    m_stairLeft = smoothY - drop - now.y; // what the hips are moved this frame (stairLetGo eases it out if the gait stops)
    {
        if (std::abs(drop) > 1e-5f || std::abs(smoothY - now.y) > 1e-5f) {
            const int parent = rig.bones[static_cast<size_t>(m_pelvis)].parent;
            const glm::mat4 parentWorld = parent >= 0 ? world[static_cast<size_t>(parent)] : glm::mat4(1.0f);
            const glm::vec3 pelvis(now.x, smoothY - drop, now.z);
            pose[static_cast<size_t>(m_pelvis)].t = glm::vec3(glm::inverse(parentWorld) * glm::vec4(pelvis, 1.0f));
        }
    }
    glm::quat footModel[2];
    float footPitch[2] = {0.0f, 0.0f};
    const glm::vec3 pitchAxis = glm::normalize(glm::cross(glm::vec3(0.0f, 1.0f, 0.0f), m_forward));
    for (int i = 0; i < 2; ++i) {
        const glm::quat clipFoot = rotationOf(world[static_cast<size_t>(m_leg[i].end)]);
        const StairGait::Foot& f = m_stair.foot(i);
        const glm::quat flat = m_footRest[i];
        // In the air: the clip's turn (the toes down as it lifts) over the middle of the swing.
        // A heel up (the push-off): the foot turned toes down about its ball by as much.
        const float scaleY = std::max(1e-4f, glm::length(glm::vec3(toWorld[1])));
        // In the air it unrolls from the push-off's turn over the first half of the swing.
        const float t = glm::clamp(2.0f * f.t, 0.0f, 1.0f);
        const float heel = f.planted ? f.heel : f.liftHeel * (1.0f - t * t * (3.0f - 2.0f * t));
        const float pitch = std::asin(std::clamp(heel / std::max(1e-3f, m_s.stairs.ballLength * scaleY), 0.0f, 0.9f));
        footPitch[i] = pitch;
        const glm::quat rolled = glm::angleAxis(pitch, pitchAxis) * flat;
        const glm::quat stair = f.planted ? rolled : glm::slerp(rolled, clipFoot, 0.6f * std::sin(3.14159265f * f.t));
        footModel[i] = glm::slerp(clipFoot, stair, wf[i]);
        // Rolled onto the ball (the heel up), the foot turns about the ball, not the ankle: the
        // ankle goes back by as much as the ball would have gone forward (it moved 3-5 cm along
        // the tread a step, read as a sliding standing foot). In the air the shift unrolls with the
        // foot (bug 218-34, found by the motion verifier: dropped at lift-off, the ankle jumped 4 cm in
        // one frame, the calf 300-700 m/s^2 past the limit, every step up the stairs).
        const int ball = m_ball[i];
        if (pitch > 1e-4f && ball >= 0 && rig.bones[static_cast<size_t>(ball)].parent == m_leg[i].end) {
            const glm::vec3 offset = pose[static_cast<size_t>(ball)].t;
            const glm::vec3 shift = flat * offset - rolled * offset;
            target[i] += glm::vec3(shift.x, 0.0f, shift.z) * wf[i];
        }
    }
    world = poseToModel(rig, pose);
    for (int i = 0; i < 2; ++i) {
        const TwoBoneChain& leg = m_leg[i];
        const glm::vec3 hip = positionOf(world[static_cast<size_t>(leg.upper)]);
        const glm::vec3 side = glm::normalize(glm::cross(m_forward, glm::vec3(0.0f, 1.0f, 0.0f))) * (i == Left ? -1.0f : 1.0f);
        // The knee forward over the foot, a little out (a person's knees on stairs).
        const glm::vec3 pole = (hip + target[i]) * 0.5f + (m_forward + side * 0.15f) * 0.6f;
        // Soft reach (Nicholas, "Soft IK", 2014): past 97% of the leg the foot comes in on an
        // exponential instead of the knee snapping straight. Found by the motion verifier (bug 218-34):
        // a swinging leg reaching for the tread above went straight, then bent again in one frame, the
        // knee 16 cm forward, calf 600 m/s^2 past the limit. (Standing legs stay inside 97%: the hips.)
        {
            const float L = m_legLength[i] * std::max(1e-4f, glm::length(glm::vec3(toWorld[1])));
            const float soft = 0.03f * L, start = L - soft;
            const glm::vec3 d = target[i] - hip;
            const float len = glm::length(d);
            if (len > start && len > 1e-4f) target[i] = hip + d * ((start + soft * (1.0f - std::exp(-(len - start) / soft))) / len);
        }
        solveTwoBone(rig, pose, leg, target[i], pole, 1.0f, world);
        const size_t end = static_cast<size_t>(leg.end);
        const int fp = rig.bones[end].parent;
        const glm::quat parentModel = fp >= 0 ? rotationOf(world[static_cast<size_t>(fp)]) : glm::quat(1, 0, 0, 0);
        pose[end].r = glm::normalize(glm::inverse(parentModel) * footModel[i]);
        // The ankle never past its range (stairs-6 jog, f134: the sole matched to the tread / the clip's turn
        // 20-25 degrees past it while the foot flew up the flight).
        pose[end].r = clampJoint(rotationOf(rig.bones[end].localRest), pose[end].r, boneAxis(rig, leg.end), defaultJointLimit(canonicalBoneName(rig.bones[end].name)));
        // The toes stay flat on the tread while the heel is up: the ball bends back by as much as
        // the foot rolled forward (it pushes off on its ball, the toes never dip into the step), and
        // straightens with the foot as it unrolls in the air (no snap as the foot lifts).
        const int ball = m_ball[i];
        if (ball >= 0 && rig.bones[static_cast<size_t>(ball)].parent == leg.end && footPitch[i] > 1e-4f) {
            const glm::quat toesNow = footModel[i] * pose[static_cast<size_t>(ball)].r;
            const glm::quat toesBack = glm::angleAxis(-footPitch[i] * wf[i], pitchAxis) * toesNow;
            pose[static_cast<size_t>(ball)].r = glm::normalize(glm::inverse(footModel[i]) * toesBack);
        }
    }
}

// Stride warping (task 122c): the feet's place along the walk scaled about
// the pelvis, each leg solved to it, the sole keeping its turn.
void CharacterIk::warpStride(const ModelData& rig, Pose& pose) {
    const float k = m_s.strideScale;
    if (std::abs(k - 1.0f) < 1e-3f || m_pelvis < 0 || !m_leg[0].valid() || !m_leg[1].valid()) return;
    glm::vec3 axis(m_s.strideAxis.x, 0.0f, m_s.strideAxis.z);
    if (glm::length(axis) < 1e-3f) axis = glm::vec3(m_forward.x, 0.0f, m_forward.z);
    if (glm::length(axis) < 1e-3f) return;
    axis = glm::normalize(axis);
    std::vector<glm::mat4> world = poseToModel(rig, pose);
    // (CB 12 Dec round 6 tried the clip's origin as the pivot: the PC measured the same slide, and the gate's motion tests
    // moved, so the pelvis stays.)
    const glm::vec3 pelvis = positionOf(world[static_cast<size_t>(m_pelvis)]);
    for (int i = 0; i < 2; ++i) {
        const TwoBoneChain& leg = m_leg[i];
        const size_t end = static_cast<size_t>(leg.end);
        const glm::vec3 ankle = positionOf(world[end]);
        const glm::vec3 goal = ankle + axis * (glm::dot(ankle - pelvis, axis) * (k - 1.0f));
        const glm::quat footModel = rotationOf(world[end]);
        const glm::vec3 hip = positionOf(world[static_cast<size_t>(leg.upper)]), knee = positionOf(world[static_cast<size_t>(leg.lower)]);
        glm::vec3 bend = knee - (hip + ankle) * 0.5f;
        if (glm::length(bend) < 1e-3f) bend = m_forward;
        solveTwoBone(rig, pose, leg, goal, knee + glm::normalize(bend) * 0.5f, 1.0f, world);
        const int fp = rig.bones[end].parent;
        const glm::quat parentModel = fp >= 0 ? rotationOf(world[static_cast<size_t>(fp)]) : glm::quat(1, 0, 0, 0);
        pose[end].r = glm::normalize(glm::inverse(parentModel) * footModel);
    }
}

void CharacterIk::measureSlide(const ModelData& rig, const Pose& pose, const glm::mat4& toWorld, const bool planted[2]) {
    if (!m_leg[0].valid() || !m_leg[1].valid()) return;
    const std::vector<glm::mat4> world = poseToModel(rig, pose);
    for (int i = 0; i < 2; ++i) {
        // The ball of the foot where it has one (task 122b): the point that
        // stays on the ground through the push-off, as the heel and ankle rise.
        const int at = m_ball[i] >= 0 ? m_ball[i] : m_leg[i].end;
        const glm::vec3 p = glm::vec3(toWorld * glm::vec4(positionOf(world[static_cast<size_t>(at)]), 1.0f));
        {
            // G731: the same move, plant by plant, by the part of the hold (as m_slidePart below)
            const Lock& L = m_lock[i];
            const FootLockTrace::Phase phase = L.out >= 0.0f ? FootLockTrace::LettingGo
                                             : L.weight <= 0.0f ? FootLockTrace::NoHold
                                             : L.weight < 0.95f ? FootLockTrace::TakingHold
                                                                : FootLockTrace::Held;
            m_lockTrace.step(i, planted[i], glm::vec2(p.x, p.z), phase, m_measureClock);
        }
        if (planted[i]) {
            if (!m_sliding[i]) {
                m_sliding[i] = true;
                m_slidePath[i] = 0.0;
                m_slideFrom[i] = p;
            } else {
                const double d = double(glm::length(glm::vec2(p.x - m_slideLast[i].x, p.z - m_slideLast[i].z)));
                m_slidePath[i] += d;
                // which part of the hold the foot slid in: letting go, no hold, taking hold (lockIn) or held
                const Lock& L = m_lock[i];
                const int part = L.out >= 0.0f ? 2 : L.weight <= 0.0f ? 3 : L.weight < 0.95f ? 0 : 1;
                m_slidePart[part] += d;
            }
            m_slideLast[i] = p;
        } else if (m_sliding[i]) {
            m_sliding[i] = false;
            const double cm = m_slidePath[i] * 100.0;
            ++m_slide.steps;
            m_slide.totalCm += cm;
            m_slide.worstCm = std::max(m_slide.worstCm, cm);
            m_slide.meanCm = m_slide.totalCm / m_slide.steps;
            // (CB 12 Dec: two stride switches changed nothing measured) every 20 plants: where the slide was, and the
            // stride warp's scale and pivot that ran meanwhile, so a log shows the code ran and what it did
            if (++m_slidePartSteps >= 20) {
                const double n = double(m_slidePartSteps);
                log::get("Player")->info("foot slide parts, last {} plants (cm a plant): taking hold {:.2f}, held {:.2f}, letting go {:.2f}, "
                                         "no hold {:.2f}; side slack moved holds {:.2f}; stride scale {:.2f} on average, lockIn {:.0f}/s, "
                                         "lockInGlide {:.2f} m/s",
                                         m_slidePartSteps, m_slidePart[0] * 100.0 / n, m_slidePart[1] * 100.0 / n, m_slidePart[2] * 100.0 / n,
                                         m_slidePart[3] * 100.0 / n, m_slideSideM * 100.0 / n, m_slideScaleN > 0 ? m_slideScaleSum / float(m_slideScaleN) : 1.0f,
                                         m_s.footLock.lockIn,
                                         lockInGlide(m_s.footLock));
                m_slidePart[0] = m_slidePart[1] = m_slidePart[2] = m_slidePart[3] = 0.0;
                m_slidePartSteps = 0;
                m_slideSideM = 0.0;
                m_slideScaleSum = 0.0f;
                m_slideScaleN = 0;
            }
        }
    }
    m_slideScaleSum += m_s.strideScale;
    ++m_slideScaleN;
}

void CharacterIk::plantFeet(const ModelData& rig, Pose& pose, const glm::mat4& toModel) {
    const glm::vec3 up(0, 1, 0);
    for (int i = 0; i < 2; ++i) {
        const float w = m_footW[i];
        const TwoBoneChain& leg = m_leg[i];
        if (w <= 0.0f || !leg.valid()) continue;
        const FootContact& c = m_foot[i].set ? m_foot[i] : m_lastFoot[i];
        const glm::vec3 sole = glm::vec3(toModel * glm::vec4(c.point, 1.0f));
        glm::vec3 n = glm::normalize(glm::mat3(toModel) * c.normal);
        // At most footContactTilt from level.
        const float tilt = std::acos(glm::clamp(n.y, -1.0f, 1.0f)), maxTilt = glm::radians(m_s.footContactTilt);
        if (tilt > maxTilt) {
            const glm::vec3 axis = glm::cross(up, n);
            if (glm::length(axis) > 1e-5f) n = glm::angleAxis(maxTilt, glm::normalize(axis)) * up;
        }
        const std::vector<glm::mat4> before = poseToModel(rig, pose);
        const glm::quat animatedFoot = rotationOf(before[static_cast<size_t>(leg.end)]);
        const glm::vec3 hip = positionOf(before[static_cast<size_t>(leg.upper)]);
        const glm::vec3 knee = positionOf(before[static_cast<size_t>(leg.lower)]);
        const glm::vec3 ankle = positionOf(before[static_cast<size_t>(leg.end)]);
        // The knee keeps bending the way it bends now; straight, forward.
        glm::vec3 bend = knee - (hip + ankle) * 0.5f;
        if (glm::length(bend) < 1e-3f) bend = m_forward;
        solveTwoBone(rig, pose, leg, sole + n * m_ankleRest[i], knee + glm::normalize(bend) * 0.5f, w);
        // The sole along what it stands on.
        const std::vector<glm::mat4> solved = poseToModel(rig, pose);
        const glm::quat placed = turnBetween(up, n) * animatedFoot;
        const glm::quat footModel = glm::slerp(rotationOf(solved[static_cast<size_t>(leg.end)]), placed, w);
        const int parent = rig.bones[static_cast<size_t>(leg.end)].parent;
        const glm::quat parentModel = parent >= 0 ? rotationOf(solved[static_cast<size_t>(parent)]) : glm::quat(1, 0, 0, 0);
        pose[static_cast<size_t>(leg.end)].r = glm::normalize(glm::inverse(parentModel) * footModel);
    }
}

void CharacterIk::bendToes(const ModelData& rig, Pose& pose, const glm::mat4& toWorld, const GroundQuery& ground, float dt) {
    const glm::vec3 up(0, 1, 0);
    const float scaleY = std::max(1e-4f, glm::length(glm::vec3(toWorld[1])));
    std::vector<glm::mat4> world;
    for (int i = 0; i < 2; ++i) {
        const TwoBoneChain& leg = m_leg[i];
        if (m_ball[i] < 0 || !leg.valid()) continue;
        if (world.empty()) world = poseToModel(rig, pose);
        const glm::vec3 ankle = positionOf(world[static_cast<size_t>(leg.end)]);
        const glm::vec3 ball = positionOf(world[static_cast<size_t>(m_ball[i])]);
        const glm::vec3 along = ball - ankle;
        float want = 0.0f;
        if (ground && m_s.toeBendMax > 0.0f && glm::length(along) > 1e-4f) {
            const glm::vec3 v = m_toeTip[i] >= 0 ? positionOf(world[static_cast<size_t>(m_toeTip[i])]) - ball : along * m_s.toeTip; // ball to tip
            const glm::vec3 tipWorld = glm::vec3(toWorld * glm::vec4(ball + v, 1.0f));
            glm::vec3 hit, n;
            if (ground(tipWorld + glm::vec3(0.0f, 0.3f, 0.0f), hit, n)) {
                const float restTip = m_toeTip[i] >= 0 ? m_toeTipRest[i] : m_ballRest[i] + (m_ballRest[i] - m_ankleRest[i]) * m_s.toeTip; // the tip's height over the sole, flat
                const float sink = (hit.y - (tipWorld.y - restTip * scaleY)) / scaleY;              // model units, + = under the ground
                if (sink > 0.002f && sink < m_s.toeBendReach) {
                    glm::vec3 axis = glm::cross(along, up);
                    if (glm::length(axis) > 1e-4f) {
                        axis = glm::normalize(axis); // turning about it by + lifts the tip
                        const float maxBend = glm::radians(m_s.toeBendMax);
                        const auto lift = [&](float a) { return (glm::angleAxis(a, axis) * v).y - v.y; };
                        float lo = 0.0f, hi = maxBend;
                        if (lift(hi) <= sink) lo = hi;
                        else
                            for (int it = 0; it < 14; ++it) {
                                const float mid = 0.5f * (lo + hi);
                                (lift(mid) < sink ? lo : hi) = mid;
                            }
                        want = glm::degrees(0.5f * (lo + hi));
                    }
                }
            }
        }
        const float rate = want > m_toeBend[i] ? m_s.toeBendIn : m_s.toeBendOut;
        float step = (want - m_toeBend[i]) * (dt > 0.0f ? 1.0f - std::exp(-rate * dt) : 1.0f);
        if (dt > 0.0f && m_s.toeBendSpeed > 0.0f) step = std::clamp(step, -m_s.toeBendSpeed * dt, m_s.toeBendSpeed * dt);
        m_toeBend[i] += step;
        if (m_toeBend[i] < 0.05f) {
            m_toeBend[i] = 0.0f;
            continue;
        }
        const glm::vec3 axis = glm::normalize(glm::cross(along, up));
        const glm::quat ballWorld = rotationOf(world[static_cast<size_t>(m_ball[i])]);
        const glm::quat footWorld = rotationOf(world[static_cast<size_t>(leg.end)]);
        glm::quat bent = glm::normalize(glm::inverse(footWorld) * (glm::angleAxis(glm::radians(m_toeBend[i]), axis) * ballWorld));
        if (glm::dot(bent, pose[static_cast<size_t>(m_ball[i])].r) < 0.0f) bent = -bent; // the same turn, the short way round
        pose[static_cast<size_t>(m_ball[i])].r = bent;
    }
}

void CharacterIk::placeHands(const ModelData& rig, Pose& pose, const glm::mat4& toModel) {
    for (int i = 0; i < 2; ++i) {
        const float w = m_handW[i];
        if (w <= 0.0f || !m_arm[i].valid()) {
            if (w <= 0.0f) m_avoid[i] = BodyAvoidState{};
            continue;
        }
        const HandContact& c = m_hand[i].set ? m_hand[i] : m_lastHand[i];
        ArmGoal goal;
        goal.hand = glm::vec3(toModel * glm::vec4(c.point, 1.0f));
        if (c.elbow) goal.elbowToward = glm::vec3(toModel * glm::vec4(*c.elbow, 1.0f));
        if (c.rotation) {
            glm::mat3 r(toModel); // the model's rotation, without its scale
            for (int k = 0; k < 3; ++k) {
                const float len = glm::length(r[k]);
                if (len > 1e-8f) r[k] /= len;
            }
            goal.handRotation = glm::normalize(glm::quat_cast(r) * *c.rotation);
        }
        goal.weight = w;
        goal.elbowFromClip = m_elbowFromClip;
        if (m_body.valid() && m_s.avoidHeldSide >= 0 && m_s.avoidHeldSide != i && !m_s.avoid.held.empty()) {
            BodyAvoid a = m_s.avoid;
            a.held.clear();
            solveHumanArm(rig, pose, m_arm[i], goal, m_body, a, &m_avoid[i], m_s.arm);
        } else if (m_body.valid()) solveHumanArm(rig, pose, m_arm[i], goal, m_body, m_s.avoid, &m_avoid[i], m_s.arm);
        else solveHumanArm(rig, pose, m_arm[i], goal, m_s.arm);
    }
}

glm::vec3 CharacterIk::solePoint(Side s, int k, const std::vector<glm::mat4>& model) const {
    const Sole& sole = m_sole[s];
    if (!sole.valid || k < 0 || static_cast<size_t>(k) >= sole.points.size()) return glm::vec3(0.0f);
    const size_t bone = static_cast<size_t>(sole.bones[static_cast<size_t>(k)]);
    if (bone >= model.size()) return glm::vec3(0.0f);
    return glm::vec3(model[bone] * glm::vec4(sole.points[static_cast<size_t>(k)], 1.0f));
}

// Kees 2026-11-30 ("the heel ... clipping a little bit through the stairs"): every standing foot's sole, cast down as one
// convex hull from soleMaxLift over it, rests on the first thing it touches, less solePress. The feet were put by a few rays
// along each foot's middle (FootPlacer) or a profile along the walk (StairGait); a sole across a stair's edge with its ball
// over the tread below sank its heel 3 cm into the tread above (the jump proof, standing on the stairs, f700-790).
void CharacterIk::soleOnTop(const ModelData& rig, Pose& pose, const glm::mat4& toWorld, float dt) {
    if (!m_soleCast) {
        m_soleLift[0] = m_soleLift[1] = m_solePitch[0] = m_solePitch[1] = 0.0f;
        return;
    }
    std::vector<glm::mat4> world = poseToModel(rig, pose);
    const glm::mat4 toModel = glm::inverse(toWorld);
    const glm::vec3 upModel = glm::normalize(glm::mat3(toModel) * glm::vec3(0.0f, 1.0f, 0.0f));
    const float ease = dt > 0.0f ? std::exp(-0.69314718f * dt / std::max(1e-3f, m_s.soleDropHalfLife)) : 0.0f;
    auto follow = [&](float& v, float want) { v = (want >= v || dt <= 0.0f) ? want : want + (v - want) * ease; };
    std::vector<glm::vec3> part[2], partModel[2];
    for (int i = 0; i < 2; ++i) {
        const Side side = static_cast<Side>(i);
        const Sole& sole = m_sole[i];
        const bool standing = m_leg[i].valid() && sole.valid && m_groundW > 0.5f && m_footW[i] <= 0.0f &&
                              (m_stair.weight() > 0.5f ? m_stair.foot(i).planted : footDown(side));
        // (a foot the lock moves to its next hold is down too: landing a jump down off the stairs, its toe went 55 mm in)
        const TwoBoneChain& leg = m_leg[i];
        const size_t end = static_cast<size_t>(leg.end);
        float rise[2] = { 0.0f, 0.0f };   // heel half, ball half: how far up each must go
        for (int h = 0; h < 2; ++h) partModel[h].clear();
        glm::vec3 mid[2] = { glm::vec3(0.0f), glm::vec3(0.0f) };
        // The sole's halves, standing or not: a foot that lifts off (or that the clip no longer has down) with its turn still
        // easing out turns about the same half, not none (its ankle dropped by the whole turn's height in one frame).
        for (int h = 0; h < 2; ++h) part[h].clear();
        if (m_leg[i].valid() && sole.valid)
            for (size_t k = 0; k < sole.points.size(); ++k) {
                const int h = sole.along[k] < 0.5f ? 0 : 1;
                const glm::vec3 m = solePoint(side, static_cast<int>(k), world);
                mid[h] += m;
                partModel[h].push_back(m);
                part[h].push_back(glm::vec3(toWorld * glm::vec4(m, 1.0f)));
            }
        for (int h = 0; h < 2; ++h)
            if (!part[h].empty()) mid[h] /= static_cast<float>(part[h].size());
        if (standing) {
            const float ankleY = (toWorld * world[end])[3].y;
            for (int h = 0; h < 2; ++h) {
                if (part[h].empty()) continue;
                // From soleMaxLift over the ankle: a heel already inside the tread above (its ankle still over that
                // tread's top) is found from outside it; higher is the next riser, which a step solves, not a lift.
                float low = part[h][0].y;
                for (const glm::vec3& q : part[h]) low = std::min(low, q.y);
                const float above = std::clamp(ankleY - low, 0.0f, 0.25f) + m_s.soleMaxLift;
                rise[h] = std::max(0.0f, m_soleCast(part[h], above) - m_s.solePress);
            }
        }
        // The lower half's need lifts the foot; the rest turns it about that half (heel up on an edge, ball down on the tread
        // below: how a foot meets a stair going down), within the ankle's reach.
        // A turn easing out because nothing needs it any more keeps its half (2026-12-07, walking down stairs: the heel tipped
        // up 31 degrees on the edge about the ball; as it cleared the edge both halves needed nothing, the turn switched to the
        // heel and the ankle dropped 11 cm in one frame, the plant Kees saw "jerk into the spot"). A half that needs a turn of
        // its own gets it at once (holding the old half then left heels 2-4 cm in the tread: the stairs proof's sole frames
        // went 21 -> 93).
        // (2026-12-08, the stairs proof frame 498: the trailing foot on its toes walking down, turned 34 degrees heel up about the
        // ball; the heel cleared the step's edge, the ball half needed 8 mm, so the turn went over to the heel at the same 28
        // degrees, the other way: the foot fell flat in one frame, the heel 85 mm into the step behind. So also when the other
        // half needs less of a turn than this one still has: it eases out about its own half first.)
        const float span = glm::length(mid[1] - mid[0]);
        const bool noNeed = rise[0] == rise[1];
        const int lower = rise[0] <= rise[1] ? 0 : 1;
        const float wantOther = span > 0.02f ? std::asin(std::clamp((rise[1 - lower] - rise[lower]) / span, 0.0f, std::sin(m_s.soleMaxPitch))) : 0.0f;
        const bool easeOut = m_solePitch[i] > 1e-3f && lower != m_solePivot[i] && wantOther < m_solePitch[i];
        const int pivot = (noNeed || easeOut) && m_solePitch[i] > 1e-3f ? m_solePivot[i] : lower;
        m_solePivot[i] = pivot;
        float pitchWant = 0.0f;
        if (span > 0.02f) pitchWant = std::asin(std::clamp((rise[1 - pivot] - rise[pivot]) / span, 0.0f, std::sin(m_s.soleMaxPitch)));
        m_soleRise[i][0] = rise[0];
        m_soleRise[i][1] = rise[1];
        follow(m_soleLift[i], rise[pivot]);
        // G405 r5: going down the stairs a turn up comes in over a few frames (a heel over the riser behind found by the cast turned the
        // landing foot 33 degrees in one frame); down and off the stairs as before.
        static const bool stairEase = !(std::getenv("KHY_STAIR_SOLE_EASE") && std::getenv("KHY_STAIR_SOLE_EASE")[0] == '0');
        if (stairEase && m_s.soleStairTurnRate > 0.0f && dt > 0.0f && m_stair.weight() > 0.5f && m_stair.goingDown() && pitchWant > m_solePitch[i])
            m_solePitch[i] = std::min(pitchWant, m_solePitch[i] + m_s.soleStairTurnRate * dt);
        else
            follow(m_solePitch[i], pitchWant);
        if (m_soleLift[i] < 1e-4f && m_solePitch[i] < 1e-4f) continue;
        const glm::quat footModel = rotationOf(world[end]);
        const glm::vec3 hip = positionOf(world[static_cast<size_t>(leg.upper)]), knee = positionOf(world[static_cast<size_t>(leg.lower)]);
        const glm::vec3 ankle = positionOf(world[end]);
        glm::quat turn(1, 0, 0, 0);
        glm::vec3 about = ankle;
        if (m_solePitch[i] > 1e-4f && span > 0.02f) {
            about = mid[pivot];
            const glm::vec3 toHigh = mid[1 - pivot] - mid[pivot];
            glm::vec3 axis = glm::cross(toHigh, upModel);
            if (glm::length(axis) > 1e-5f) {
                axis = glm::normalize(axis);
                turn = glm::angleAxis(m_solePitch[i], axis);
                if (glm::dot(turn * toHigh, upModel) < glm::dot(toHigh, upModel)) turn = glm::angleAxis(-m_solePitch[i], axis);
            }
        }
        // Turned about the half's middle, its far end goes down (the toe tip past the ball: 2-3 cm into the tread on the long
        // jump onto the stairs): up by the most any of its points went down.
        float sank = 0.0f;
        for (const glm::vec3& q : partModel[pivot]) sank = std::max(sank, glm::dot(upModel, (q - about) - turn * (q - about)));
        const glm::vec3 goal = about + turn * (ankle - about) + glm::mat3(toModel) * glm::vec3(0.0f, m_soleLift[i], 0.0f) + upModel * sank;
        glm::vec3 bend = knee - (hip + ankle) * 0.5f;
        if (glm::length(bend) < 1e-3f) bend = m_forward;
        solveTwoBone(rig, pose, leg, goal, knee + glm::normalize(bend) * 0.5f, 1.0f, world);
        const int fp = rig.bones[end].parent;
        const glm::quat parentModel = fp >= 0 ? rotationOf(world[static_cast<size_t>(fp)]) : glm::quat(1, 0, 0, 0);
        pose[end].r = glm::normalize(glm::inverse(parentModel) * (turn * footModel));
        world = poseToModel(rig, pose);
    }
}

// ---- the settings as a file (G351 EP-6: the editor's Procedural animation page saves them with the game)

const std::vector<CharacterIk::SettingField>& CharacterIk::settingFields() {
    static const std::vector<SettingField> kFields = {
        // (strideScale is not here: the body sets it every frame from its speed, so a saved one would never show.)
        { "stairs.on", nullptr, [](Settings& s) { return &s.stairs.on; }, nullptr },
        { "stairs.minRisers", nullptr, nullptr, [](Settings& s) { return &s.stairs.minRisers; } },
        { "stairs.maxTread", [](Settings& s) { return &s.stairs.maxTread; }, nullptr, nullptr },
        { "stairs.downHold", [](Settings& s) { return &s.stairs.downHold; }, nullptr, nullptr },
        { "stairStandReach", [](Settings& s) { return &s.stairStandReach; }, nullptr, nullptr },
        { "stairMaxRaise", [](Settings& s) { return &s.stairMaxRaise; }, nullptr, nullptr },
        { "stairDropFade", nullptr, [](Settings& s) { return &s.stairDropFade; }, nullptr },
        { "lean", [](Settings& s) { return &s.lean; }, nullptr, nullptr },
        { "maxLean", [](Settings& s) { return &s.maxLean; }, nullptr, nullptr },
        { "leanSmoothing", [](Settings& s) { return &s.leanSmoothing; }, nullptr, nullptr },
        { "carryKnees.on", nullptr, [](Settings& s) { return &s.carryKnees.on; }, nullptr },
        { "carryKnees.margin", [](Settings& s) { return &s.carryKnees.margin; }, nullptr, nullptr },
        { "carryKnees.most", [](Settings& s) { return &s.carryKnees.most; }, nullptr, nullptr },
        { "carryKnees.letGo", [](Settings& s) { return &s.carryKnees.letGo; }, nullptr, nullptr },
        { "gestures.reach", nullptr, [](Settings& s) { return &s.gestures.reach; }, nullptr },
        { "gestures.pickUp", nullptr, [](Settings& s) { return &s.gestures.pickUp; }, nullptr },
        { "gestures.squeeze", nullptr, [](Settings& s) { return &s.gestures.squeeze; }, nullptr },
        { "gestures.balance", nullptr, [](Settings& s) { return &s.gestures.balance; }, nullptr },
        { "gestures.slope", nullptr, [](Settings& s) { return &s.gestures.slope; }, nullptr },
        { "gestures.wallTouch", nullptr, [](Settings& s) { return &s.gestures.wallTouch; }, nullptr },
        { "gestures.wallPush", nullptr, [](Settings& s) { return &s.gestures.wallPush; }, nullptr },
        { "gestures.look", nullptr, [](Settings& s) { return &s.gestures.look; }, nullptr },
        { "gestures.handsThroughThings", nullptr, [](Settings& s) { return &s.gestures.handsThroughThings; }, nullptr },
        { "gestures.reachSeconds", [](Settings& s) { return &s.gestures.reachSeconds; }, nullptr, nullptr },
        { "gestures.pickBendSeconds", [](Settings& s) { return &s.gestures.pickBendSeconds; }, nullptr, nullptr },
        { "gestures.pickRiseSeconds", [](Settings& s) { return &s.gestures.pickRiseSeconds; }, nullptr, nullptr },
        { "gestures.pickBack", [](Settings& s) { return &s.gestures.pickBack; }, nullptr, nullptr },
        { "gestures.squeezeStart", [](Settings& s) { return &s.gestures.squeezeStart; }, nullptr, nullptr },
        { "gestures.squeezeFull", [](Settings& s) { return &s.gestures.squeezeFull; }, nullptr, nullptr },
        { "gestures.squeezeTurn", [](Settings& s) { return &s.gestures.squeezeTurn; }, nullptr, nullptr },
        { "gestures.balanceArms", [](Settings& s) { return &s.gestures.balanceArms; }, nullptr, nullptr },
        { "gestures.balanceSway", [](Settings& s) { return &s.gestures.balanceSway; }, nullptr, nullptr },
        { "gestures.balanceDrop", [](Settings& s) { return &s.gestures.balanceDrop; }, nullptr, nullptr },
        { "gestures.balanceSide", [](Settings& s) { return &s.gestures.balanceSide; }, nullptr, nullptr },
        { "gestures.slopeLean", [](Settings& s) { return &s.gestures.slopeLean; }, nullptr, nullptr },
        { "gestures.slopeMaxLean", [](Settings& s) { return &s.gestures.slopeMaxLean; }, nullptr, nullptr },
        { "gestures.slopeDownShare", [](Settings& s) { return &s.gestures.slopeDownShare; }, nullptr, nullptr },
        { "gestures.wallTouchReach", [](Settings& s) { return &s.gestures.wallTouchReach; }, nullptr, nullptr },
        { "gestures.wallPushReach", [](Settings& s) { return &s.gestures.wallPushReach; }, nullptr, nullptr },
        { "gestures.lookWeight", [](Settings& s) { return &s.gestures.lookWeight; }, nullptr, nullptr },
        { "gestures.reachOverStrike", [](Settings& s) { return &s.gestures.reachOverStrike; }, nullptr, nullptr },
        { "gestures.reachBend", [](Settings& s) { return &s.gestures.reachBend; }, nullptr, nullptr },
        { "gestures.grabReach", [](Settings& s) { return &s.gestures.grabReach; }, nullptr, nullptr },
        { "gestures.grabWait", [](Settings& s) { return &s.gestures.grabWait; }, nullptr, nullptr },
        { "turn.on", nullptr, [](Settings& s) { return &s.turn.on; }, nullptr },
        { "turn.hipsHalfLife", [](Settings& s) { return &s.turn.hipsHalfLife; }, nullptr, nullptr },
        { "turn.maxTwist", [](Settings& s) { return &s.turn.maxTwist; }, nullptr, nullptr },
        { "turn.standingSpeed", [](Settings& s) { return &s.turn.standingSpeed; }, nullptr, nullptr },
        { "settle.on", nullptr, [](Settings& s) { return &s.settle.on; }, nullptr },
        { "settle.perLandingSpeed", [](Settings& s) { return &s.settle.perLandingSpeed; }, nullptr, nullptr },
        { "settle.perBraking", [](Settings& s) { return &s.settle.perBraking; }, nullptr, nullptr },
        { "settle.maxDip", [](Settings& s) { return &s.settle.maxDip; }, nullptr, nullptr },
        { "settle.frequency", [](Settings& s) { return &s.settle.frequency; }, nullptr, nullptr },
        { "settle.damping", [](Settings& s) { return &s.settle.damping; }, nullptr, nullptr },
        { "feet.maxDrop", [](Settings& s) { return &s.feet.maxDrop; }, nullptr, nullptr },
        { "feet.pelvisDropSpeed", [](Settings& s) { return &s.feet.pelvisDropSpeed; }, nullptr, nullptr },
        { "feet.smoothing", [](Settings& s) { return &s.feet.smoothing; }, nullptr, nullptr },
        { "feet.riseSmoothing", [](Settings& s) { return &s.feet.riseSmoothing; }, nullptr, nullptr },
        { "feet.swingDropHalfLife", [](Settings& s) { return &s.feet.swingDropHalfLife; }, nullptr, nullptr },
        { "footLock.on", nullptr, [](Settings& s) { return &s.footLock.on; }, nullptr },
        { "footLock.maxStretch", [](Settings& s) { return &s.footLock.maxStretch; }, nullptr, nullptr },
        { "footLock.maxStretchSingle", [](Settings& s) { return &s.footLock.maxStretchSingle; }, nullptr, nullptr },
        { "footLock.releaseTime", [](Settings& s) { return &s.footLock.releaseTime; }, nullptr, nullptr },
        { "footLock.releaseSpeed", [](Settings& s) { return &s.footLock.releaseSpeed; }, nullptr, nullptr },
        { "footLock.groundSettle", [](Settings& s) { return &s.footLock.groundSettle; }, nullptr, nullptr },
        { "footLock.lockInGlide", [](Settings& s) { return &s.footLock.lockInGlide; }, nullptr, nullptr },
        { "footLock.sideAlongTravel", nullptr, [](Settings& s) { return &s.footLock.sideAlongTravel; }, nullptr },
        { "balance.on", nullptr, [](Settings& s) { return &s.balance.on; }, nullptr },
        { "balance.aheadMax", [](Settings& s) { return &s.balance.aheadMax; }, nullptr, nullptr },
        { "tall.on", nullptr, [](Settings& s) { return &s.tall.on; }, nullptr },
        { "tall.reach", [](Settings& s) { return &s.tall.reach; }, nullptr, nullptr },
        { "tall.maxRaise", [](Settings& s) { return &s.tall.maxRaise; }, nullptr, nullptr },
        { "tall.maxDrop", [](Settings& s) { return &s.tall.maxDrop; }, nullptr, nullptr },
        { "tall.riseHalfLife", [](Settings& s) { return &s.tall.riseHalfLife; }, nullptr, nullptr },
        { "tall.dropHalfLife", [](Settings& s) { return &s.tall.dropHalfLife; }, nullptr, nullptr },
        { "steady.on", nullptr, [](Settings& s) { return &s.steady.on; }, nullptr },
        { "steady.halfLife", [](Settings& s) { return &s.steady.halfLife; }, nullptr, nullptr },
        { "steady.heavyHalfLife", [](Settings& s) { return &s.steady.heavyHalfLife; }, nullptr, nullptr },
        { "steady.heavyKg", [](Settings& s) { return &s.steady.heavyKg; }, nullptr, nullptr },
        { "steady.lightKeep", [](Settings& s) { return &s.steady.lightKeep; }, nullptr, nullptr },
        { "steady.bodyKg", [](Settings& s) { return &s.steady.bodyKg; }, nullptr, nullptr },
        { "steady.shiftMax", [](Settings& s) { return &s.steady.shiftMax; }, nullptr, nullptr },
        { "handBlend", [](Settings& s) { return &s.handBlend; }, nullptr, nullptr },
        { "footBlend", [](Settings& s) { return &s.footBlend; }, nullptr, nullptr },
        { "groundBlend", [](Settings& s) { return &s.groundBlend; }, nullptr, nullptr },
    };
    return kFields;
}

const CharacterIk::SettingField* CharacterIk::settingField(const char* key) {
    for (const SettingField& f : settingFields())
        if (std::strcmp(f.key, key) == 0) return &f;
    return nullptr;
}

std::string CharacterIk::settingsToJson(const Settings& settings) {
    Settings s = settings; // the accessors take a non-const one
    nlohmann::ordered_json j = nlohmann::ordered_json::object();
    for (const SettingField& f : settingFields()) {
        if (f.number) j[f.key] = *f.number(s);
        else if (f.flag) j[f.key] = *f.flag(s);
        else j[f.key] = *f.whole(s);
    }
    return j.dump(2) + "\n";
}

bool CharacterIk::settingsFromJson(const std::string& text, Settings& s, std::string* why) try {
    const nlohmann::json j = nlohmann::json::parse(text, nullptr, false);
    if (!j.is_object()) {
        if (why) *why = j.is_discarded() ? "not JSON" : "not a JSON object of settings";
        return false;
    }
    std::string skipped;
    for (const auto& [key, value] : j.items()) {
        const SettingField* f = settingField(key.c_str());
        const bool ok = f && ((f->number && value.is_number()) || (f->flag && value.is_boolean()) || (f->whole && value.is_number_integer()));
        if (!ok) {
            skipped += (skipped.empty() ? "" : ", ") + key;
            continue;
        }
        if (f->number) *f->number(s) = value.get<float>();
        else if (f->flag) *f->flag(s) = value.get<bool>();
        else *f->whole(s) = value.get<int>();
    }
    if (why) *why = skipped.empty() ? std::string() : "skipped (unknown or the wrong kind of value): " + skipped;
    return true;
} catch (const std::exception& e) {
    return jsonread::refused(why, e);
}

} // namespace khy
