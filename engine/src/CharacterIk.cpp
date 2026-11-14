#include "kke/CharacterIk.h"

#include <glm/gtc/quaternion.hpp>

#include <algorithm>
#include <cmath>
#include <string>

namespace kke {

namespace {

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
    }
}

void CharacterIk::hand(Side side, const glm::vec3& point, const std::optional<glm::vec3>& elbowToward, const std::optional<glm::quat>& rotation) {
    m_hand[side] = { point, elbowToward, rotation, true };
}

void CharacterIk::foot(Side side, const glm::vec3& point, const glm::vec3& normal) {
    const float l = glm::length(normal);
    m_foot[side] = { point, l > 1e-6f ? normal / l : glm::vec3(0, 1, 0), true };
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
    m_lean = glm::vec3(0.0f);
    m_accel = glm::vec3(0.0f);
    for (Lock& l : m_lock) l = Lock{};
    m_turning = false;
    m_twist = m_hipsYawVel = 0.0f;
    m_dip = m_dipVel = 0.0f;
    m_sliding[0] = m_sliding[1] = false;
}

void CharacterIk::apply(const ModelData& rig, Pose& pose, const glm::mat4& toWorld, const GroundQuery& ground, const glm::vec3& velocity, float dt) {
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

    // Where the clip has the ankles (model space), before anything moves
    // them: what foot locking and the slide meter call planted.
    glm::vec3 clipAnkle[2]{};
    if (m_leg[0].valid() && m_leg[1].valid()) {
        const std::vector<glm::mat4> clip = poseToModel(rig, pose);
        for (int i = 0; i < 2; ++i) clipAnkle[i] = positionOf(clip[static_cast<size_t>(m_leg[i].end)]);
    }

    // 3 first, on the spine: the arms are then solved from where the
    // leaning chest put the shoulders. The turn order twists it after.
    leanInto(rig, pose, toWorld, velocity, dt);
    twistUp(rig, pose);
    settleDown(rig, pose, toWorld, dt);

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
        m_feet.apply(rig, pose, FootPlacer::SurfaceQuery(query), dt, m_groundW);
    }
    lockFeet(rig, pose, toWorld, clipAnkle, velocity, dt);
    plantFeet(rig, pose, toModel);
    placeHands(rig, pose, toModel);
    if (m_s.measure) {
        const bool planted[2] = { m_lock[0].planted && m_lock[0].state != LockState::Stepping, m_lock[1].planted && m_lock[1].state != LockState::Stepping };
        measureSlide(rig, pose, toWorld, planted);
    }

    for (int i = 0; i < 2; ++i) {
        m_hand[i].set = false;
        m_foot[i].set = false;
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
        m_twist = 0.0f;
        m_hipsYaw = facingYawDegrees;
        m_hipsYawVel = 0.0f;
        return facingYawDegrees;
    }
    if (!m_turning) {
        m_turning = true;
        m_hipsYaw = facingYawDegrees;
        m_hipsYawVel = 0.0f;
    }
    // The hips follow on a critically damped spring (Holden's half-life
    // form); the gap is what the spine, neck and head make up.
    float gap = wrapDegrees(m_hipsYaw - facingYawDegrees);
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
    m_hipsYaw = facingYawDegrees + gap;
    m_twist = -gap;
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
    if (!m_turning || std::abs(m_twist) < 0.05f) return;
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
    for (int i = 0; i < 5; ++i) radians[i] = glm::radians(m_twist) * shares[i] / total;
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
    m_dip = std::min(m_dip, s.maxDip * 0.3f);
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

void CharacterIk::lockFeet(const ModelData& rig, Pose& pose, const glm::mat4& toWorld, const glm::vec3 clipAnkle[2], const glm::vec3& velocity,
                           float dt) {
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
    for (int i = 0; i < 2; ++i) {
        Lock& L = m_lock[i];
        // Planted in the clip? Low, and not swinging forward: a foot in
        // stance moves back under the body (in the model's frame), one in
        // the air goes forward past it. Still over the ground counts too.
        // (Comparing with the body's own speed alone fails on stairs: the
        // body stalls at each step while the clip walks on.)
        bool planted = false;
        if (L.haveLast && dt > 0.0f) {
            glm::vec3 v = (clipAnkle[i] - L.lastClip) / dt;
            v.y = 0.0f;
            const float body = glm::length(bodyModel);
            const glm::vec3 heading = body > 0.2f ? bodyModel / body : m_forward;
            const bool still = glm::length(v + bodyModel) < f.plantSpeed;
            const bool goingBack = glm::dot(v, heading) < f.plantSpeed && body > 0.2f;
            planted = clipAnkle[i].y < m_ankleRest[i] + f.plantHeight && (still || goingBack);
        }
        L.lastClip = clipAnkle[i];
        L.haveLast = true;
        L.planted = planted && m_groundW > 0.5f && m_footW[i] <= 0.0f;

        const glm::vec3 placed = glm::vec3(toWorld * glm::vec4(positionOf(world[static_cast<size_t>(m_leg[i].end)]), 1.0f));
        if (!f.on || m_groundW <= 0.5f || m_footW[i] > 0.0f) {
            // In the air, or the foot has a contact of its own: no lock.
            L.state = LockState::Free;
            L.weight = 0.0f;
            continue;
        }
        const float stretch = glm::length(glm::vec2(placed.x - L.at.x, placed.z - L.at.z));
        switch (L.state) {
        case LockState::Free:
            if (L.planted) {
                // Take hold where the foot is drawn now (still gliding back
                // from the last hold, it holds there: no jump either way).
                const glm::vec3 held(L.at.x, L.at.y + std::max(0.0f, clipAnkle[i].y - L.clipY), L.at.z);
                L.at = L.weight > 0.0f ? glm::mix(placed, held, L.weight) : placed;
                L.clipY = clipAnkle[i].y;
                L.state = glm::length(glm::vec2(placed.x - L.at.x, placed.z - L.at.z)) > f.maxStretch ? LockState::Stepping : LockState::Locked;
                L.step = 0.0f;
            }
            break;
        case LockState::Locked:
            if (!L.planted) L.state = LockState::Free; // the clip lifts it: it glides back as it goes
            else if (stretch > f.maxStretch) {
                // Turned or shifted too far over it while standing: a step.
                L.state = LockState::Stepping;
                L.step = 0.0f;
            }
            break;
        case LockState::Stepping:
            L.step += f.stepTime > 0.0f ? dt / f.stepTime : 1.0f;
            if (L.step >= 1.0f) {
                L.state = L.planted ? LockState::Locked : LockState::Free;
                L.at = placed;
                L.clipY = clipAnkle[i].y;
                L.step = 0.0f;
            }
            break;
        }
        const bool holding = L.state != LockState::Free;
        L.weight += ((holding ? 1.0f : 0.0f) - L.weight) * fade(dt, holding ? f.lockIn : f.lockOut);
        if (L.weight < 1e-3f) {
            L.weight = 0.0f;
            continue;
        }
        // Held where it landed, at the height it landed at (on a stair the
        // ground under the clip's foot can be the next step: following it
        // would snap the leg), lifted only as the clip lifts the heel.
        glm::vec3 target(L.at.x, L.at.y + std::max(0.0f, clipAnkle[i].y - L.clipY), L.at.z);
        if (L.state == LockState::Stepping) {
            const float p = L.step * L.step * (3.0f - 2.0f * L.step);
            target = glm::mix(L.at, placed, p);
            target.y += f.stepHeight * std::sin(3.14159265f * L.step);
        }
        const glm::vec3 goal = glm::mix(placed, target, L.weight);
        if (glm::length(goal - placed) < 1e-4f) continue;
        const TwoBoneChain& leg = m_leg[i];
        const glm::quat footModel = rotationOf(world[static_cast<size_t>(leg.end)]);
        const glm::vec3 hip = positionOf(world[static_cast<size_t>(leg.upper)]);
        const glm::vec3 knee = positionOf(world[static_cast<size_t>(leg.lower)]);
        const glm::vec3 ankle = positionOf(world[static_cast<size_t>(leg.end)]);
        glm::vec3 bend = knee - (hip + ankle) * 0.5f;
        if (glm::length(bend) < 1e-3f) bend = m_forward;
        solveTwoBone(rig, pose, leg, glm::vec3(toModel * glm::vec4(goal, 1.0f)), knee + glm::normalize(bend) * 0.5f, 1.0f, world);
        // The sole keeps the angle the ground gave it.
        const int parent = rig.bones[static_cast<size_t>(leg.end)].parent;
        const glm::quat parentModel = parent >= 0 ? rotationOf(world[static_cast<size_t>(parent)]) : glm::quat(1, 0, 0, 0);
        pose[static_cast<size_t>(leg.end)].r = glm::normalize(glm::inverse(parentModel) * footModel);
        world = poseToModel(rig, pose);
    }
}

void CharacterIk::measureSlide(const ModelData& rig, const Pose& pose, const glm::mat4& toWorld, const bool planted[2]) {
    if (!m_leg[0].valid() || !m_leg[1].valid()) return;
    const std::vector<glm::mat4> world = poseToModel(rig, pose);
    for (int i = 0; i < 2; ++i) {
        const glm::vec3 p = glm::vec3(toWorld * glm::vec4(positionOf(world[static_cast<size_t>(m_leg[i].end)]), 1.0f));
        if (planted[i]) {
            if (!m_sliding[i]) {
                m_sliding[i] = true;
                m_slidePath[i] = 0.0;
                m_slideFrom[i] = p;
            } else {
                m_slidePath[i] += double(glm::length(glm::vec2(p.x - m_slideLast[i].x, p.z - m_slideLast[i].z)));
            }
            m_slideLast[i] = p;
        } else if (m_sliding[i]) {
            m_sliding[i] = false;
            const double cm = m_slidePath[i] * 100.0;
            ++m_slide.steps;
            m_slide.totalCm += cm;
            m_slide.worstCm = std::max(m_slide.worstCm, cm);
            m_slide.meanCm = m_slide.totalCm / m_slide.steps;
        }
    }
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
        if (m_body.valid()) solveHumanArm(rig, pose, m_arm[i], goal, m_body, m_s.avoid, &m_avoid[i], m_s.arm);
        else solveHumanArm(rig, pose, m_arm[i], goal, m_s.arm);
    }
}

} // namespace kke
