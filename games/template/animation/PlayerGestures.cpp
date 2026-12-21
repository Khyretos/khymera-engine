// The player's procedural actions (task 122): reach, pick up, squeeze,
// balance, lean into slopes, brush walls, look. See PlayerGestures.h.

#include "PlayerGestures.h"

#include "khy/AnimRig.h"
#include "khy/Equipment.h"

#include <glm/gtc/constants.hpp>
#include <glm/gtc/quaternion.hpp>

#include <algorithm>
#include <cmath>

namespace starter {

namespace {

float fade(float dt, float rate) { return 1.0f - std::exp(-rate * std::max(0.0f, dt)); }
float smooth01(float x) {
    x = std::clamp(x, 0.0f, 1.0f);
    return x * x * (3.0f - 2.0f * x);
}
// By canonical name (khy::canonicalBoneName), so UAL, Mixamo and Synty rigs all match.
int bone(const khy::ModelData& rig, const char* name) {
    for (size_t b = 0; b < rig.bones.size(); ++b)
        if (khy::canonicalBoneName(rig.bones[b].name) == name) return static_cast<int>(b);
    return -1;
}
glm::quat rotationOf(const glm::mat4& m) {
    glm::mat3 r(m);
    for (int i = 0; i < 3; ++i) {
        const float len = glm::length(r[i]);
        if (len > 1e-8f) r[i] /= len;
    }
    return glm::normalize(glm::quat_cast(r));
}
glm::mat3 unscaled(const glm::mat4& m) {
    glm::mat3 r(m);
    for (int i = 0; i < 3; ++i) {
        const float len = glm::length(r[i]);
        if (len > 1e-8f) r[i] /= len;
    }
    return r;
}
glm::vec3 flat(glm::vec3 v) {
    v.y = 0.0f;
    const float len = glm::length(v);
    return len > 1e-5f ? v / len : glm::vec3(0.0f, 0.0f, -1.0f);
}

} // namespace

Gestures::Gestures(const khy::ModelData& rig) {
    m_pelvis = bone(rig, "pelvis");
    m_spine[0] = bone(rig, "spine_01");
    m_spine[1] = bone(rig, "spine_02");
    m_spine[2] = bone(rig, "spine_03");
    m_handBone[0] = bone(rig, "hand_l");
    m_handBone[1] = bone(rig, "hand_r");
    for (int i = 0; i < 2; ++i) {
        const khy::HandRig h = khy::makeHandRig(rig, i == 0);
        m_palmKnown[i] = h.valid() && glm::length(h.palmNormal) > 1e-4f && glm::length(h.fingers) > 1e-4f;
        if (m_palmKnown[i]) {
            m_palmLocal[i] = glm::normalize(h.palmNormal);
            m_fingersLocal[i] = glm::normalize(h.fingers);
        }
    }
    m_shoulder[0] = bone(rig, "upperarm_l");
    m_shoulder[1] = bone(rig, "upperarm_r");
    m_head = khy::LookAt::humanoid(rig);
    // The body's own sizes from its rest pose (model space, feet at 0).
    khy::Pose rest(rig.bones.size());
    for (size_t i = 0; i < rig.bones.size(); ++i) {
        const glm::mat4& l = rig.bones[i].localRest;
        rest[i].t = glm::vec3(l[3]);
        rest[i].r = rotationOf(l);
        rest[i].s = glm::vec3(glm::length(glm::vec3(l[0])), glm::length(glm::vec3(l[1])), glm::length(glm::vec3(l[2])));
    }
    if (valid() && m_shoulder[1] >= 0) {
        const std::vector<glm::mat4> world = khy::poseToModel(rig, rest);
        float footY = 0.0f;
        const int foot = bone(rig, "foot_r");
        if (foot >= 0) footY = world[static_cast<size_t>(foot)][3].y - 0.08f;
        const glm::vec3 s(world[static_cast<size_t>(m_shoulder[1])][3]);
        const glm::vec3 h(world[static_cast<size_t>(m_handBone[1])][3]);
        const float height = s.y - footY;
        const float arm = glm::length(h - s);
        if (height > 0.5f && height < 3.0f) m_shoulderHeight = height;
        if (arm > 0.2f && arm < 1.5f) m_armLength = arm;
    }
}

bool Gestures::reach(const glm::vec3& point, int hand, float holdSeconds, float weight, const std::optional<glm::vec3>& palm,
                     const std::optional<glm::vec3>& fingers) {
    if (!m_s.reach || !valid()) return false;
    // The slot: the hand asked for; with none, the slot of the last such reach while it is out (it goes on from there),
    // else a free one (the right first), else the right.
    int slot = 1;
    if (hand == 0 || hand == 1) slot = hand;
    else if (m_reach[0].on && m_reach[0].picked) slot = 0;
    else if (m_reach[1].on && m_reach[1].picked) slot = 1;
    else if (m_reach[1].on && !m_reach[0].on) slot = 0;
    Reach& r = m_reach[slot];
    r.point = point;
    r.palm = palm && glm::length(*palm) > 1e-4f ? std::optional<glm::vec3>(glm::normalize(*palm)) : std::nullopt;
    r.fingers = fingers && glm::length(*fingers) > 1e-4f ? std::optional<glm::vec3>(glm::normalize(*fingers)) : std::nullopt;
    r.weight = weight < 0.0f ? -1.0f : std::min(weight, 1.0f);
    r.picked = hand != 0 && hand != 1;
    if (!r.picked || !r.on) r.hand = r.picked ? -1 : hand; // -1: picked in apply(), from the side it is on
    r.hold = std::max(0.0f, holdSeconds);
    r.twist = NAN; r.lean = 0.0f; r.ease = -1.0f; // (shapeReach after this call sets them)
    // Already out: go on from where the hand is (no snap back first).
    if (!r.on) r.t = 0.0f;
    else r.t = std::min(r.t, m_s.reachSeconds);
    r.on = true;
    return true;
}

void Gestures::shapeReach(int hand, float twistDeg, float leanDeg, float easeSeconds) {
    Reach& r = m_reach[std::clamp(hand, 0, 1)];
    if (!r.on) return;
    r.twist = std::isfinite(twistDeg) ? std::clamp(twistDeg, -120.0f, 120.0f) : NAN;
    r.lean = std::isfinite(leanDeg) ? std::clamp(leanDeg, -45.0f, 45.0f) : 0.0f;
    r.ease = std::isfinite(easeSeconds) ? easeSeconds : -1.0f;
}

bool Gestures::pickUp(const glm::vec3& point, OnGrab onGrab) {
    if (!m_s.pickUp || !valid() || m_pick.on) return false;
    m_pick.point = point;
    m_pick.onGrab = std::move(onGrab);
    m_pick.t = 0.0f;
    m_pick.on = true;
    m_pick.grabbed = false;
    return true;
}

bool Gestures::pickUp(const glm::vec3& point, const Grab& grab, OnGrab onGrab) {
    if (!pickUp(point, std::move(onGrab))) return false;
    m_pick.grab = grab;
    return true;
}

void Gestures::reset() {
    m_reach[0] = m_reach[1] = Reach{};
    m_pick = Pick{};
    m_lookAt.reset();
    m_squeezeW = m_balanceW = m_lean = 0.0f;
    m_touchW[0] = m_touchW[1] = 0.0f;
    m_state = State{};
}

// What is round the body: walls either side, drops beside the feet, the slope ahead.
void Gestures::sense(const glm::vec3& feet, const glm::vec3& fwd, const glm::vec3& right, bool onGround, const RayQuery& ray, float dt) {
    const glm::vec3 up(0.0f, 1.0f, 0.0f);
    auto wall = [](const Ray& r) { return r.hit && std::abs(r.normal.y) < 0.45f; };

    // Walls left and right, at the chest.
    const glm::vec3 chest = feet + up * (m_shoulderHeight * 0.85f);
    const float look = std::max(m_s.squeezeStart, m_s.wallTouchReach + 0.3f);
    const Ray l = ray(chest, -right, look), r = ray(chest, right, look);
    float squeeze = 0.0f;
    if (onGround && wall(l) && wall(r) && m_s.squeeze) {
        const float width = l.distance + r.distance;
        squeeze = smooth01((m_s.squeezeStart - width) / std::max(0.05f, m_s.squeezeStart - m_s.squeezeFull));
    }
    m_squeezeW += (squeeze - m_squeezeW) * fade(dt, 5.0f);

    // A hand brushes a wall close by (not while squeezing: the arms are in).
    const Ray* side[2] = { &l, &r };
    for (int i = 0; i < 2; ++i) {
        float w = 0.0f;
        const Ray& h = *side[i];
        if (m_s.wallTouch && onGround && wall(h) && squeeze < 0.05f) {
            // All the way on inside the reach, fading out over its last 15 cm (a hand
            // half way to the wall would hang in the air).
            w = smooth01((m_s.wallTouchReach - h.distance) / 0.15f);
            if (w > 0.0f) {
                // A little ahead of the shoulder and lower: a hand trailing along the stone.
                const glm::vec3 at = h.point + fwd * 0.28f - up * (m_shoulderHeight * 0.22f) + h.normal * 0.035f;
                if (m_touchW[i] < 0.02f) m_touchPoint[i] = at;
                else m_touchPoint[i] += (at - m_touchPoint[i]) * fade(dt, 14.0f);
                m_touchNormal[i] = h.normal;
            }
        }
        m_touchW[i] += (w - m_touchW[i]) * fade(dt, w > m_touchW[i] ? 6.0f : 4.0f);
    }

    // Task 207: a wall right ahead of the chest, for the hands to go flat on.
    float ahead = 0.0f;
    if (m_s.wallPush && onGround && squeeze < 0.05f) {
        const Ray a = ray(chest, fwd, m_s.wallPushReach + 0.3f);
        // Facing it: the wall's normal comes back toward the body (a wall met at a glance is the side brush's).
        if (wall(a) && glm::dot(a.normal, -fwd) > 0.6f) {
            ahead = smooth01((m_s.wallPushReach - a.distance) / 0.15f);
            if (ahead > 0.0f) {
                if (m_aheadW < 0.02f) m_aheadPoint = a.point;
                else m_aheadPoint += (a.point - m_aheadPoint) * fade(dt, 14.0f);
                m_aheadNormal = glm::normalize(glm::vec3(a.normal.x, 0.0f, a.normal.z));
            }
        }
    }
    m_aheadW += (ahead - m_aheadW) * fade(dt, ahead > m_aheadW ? 6.0f : 4.0f);

    // A drop on both sides of the feet: a wall top, a beam.
    float balance = 0.0f;
    if (m_s.balance && onGround && m_s.balanceArms > 0.0f) {
        const float from = 0.4f;
        const Ray mid = ray(feet + up * from, -up, from + 0.25f);
        if (mid.hit) {
            int drops = 0;
            for (float s : { -1.0f, 1.0f }) {
                const Ray d = ray(feet + right * (s * m_s.balanceSide) + up * from, -up, from + m_s.balanceDrop);
                if (!d.hit || d.point.y < mid.point.y - m_s.balanceDrop * 0.9f) ++drops;
            }
            balance = drops == 2 ? 1.0f : 0.0f;
        }
    }
    m_balanceW += (balance - m_balanceW) * fade(dt, balance > m_balanceW ? 3.0f : 2.0f);

    // The slope: the ground half a metre ahead against half a metre behind.
    float slope = 0.0f;
    if (m_s.slope && onGround) {
        const float span = 0.45f;
        const Ray a = ray(feet + fwd * span + up * 0.8f, -up, 1.6f), b = ray(feet - fwd * span + up * 0.8f, -up, 1.6f);
        if (a.hit && b.hit && std::abs(a.point.y - b.point.y) < 0.7f)
            slope = glm::degrees(std::atan2(a.point.y - b.point.y, 2.0f * span));
    }
    m_slope += (slope - m_slope) * fade(dt, 4.0f);
}

// Turns the upper body by `modelDelta` (model space), shared up the spine.
void Gestures::turnSpine(const khy::ModelData& rig, khy::Pose& pose, const glm::quat& modelDelta) const {
    const float shares[3] = { 0.25f, 0.35f, 0.4f };
    float total = 0.0f;
    for (int i = 0; i < 3; ++i)
        if (m_spine[i] >= 0) total += shares[i];
    if (total <= 0.0f) return;
    const float angle = glm::angle(modelDelta);
    if (angle < 1e-4f) return;
    const glm::vec3 axis = glm::axis(modelDelta);
    for (int i = 0; i < 3; ++i) {
        const int b = m_spine[i];
        if (b < 0) continue;
        const std::vector<glm::mat4> world = khy::poseToModel(rig, pose);
        const glm::quat boneWorld = rotationOf(world[static_cast<size_t>(b)]);
        const glm::quat d = glm::angleAxis(angle * shares[i] / total, axis);
        pose[static_cast<size_t>(b)].r = glm::normalize(pose[static_cast<size_t>(b)].r * (glm::inverse(boneWorld) * d * boneWorld));
    }
}

void Gestures::apply(const khy::ModelData& rig, khy::Pose& pose, const glm::mat4& toWorld, const glm::vec3& facing, float speed, bool onGround,
                     bool heldRight, khy::CharacterIk& ik, const RayQuery& ray, float dt) {
    m_state = State{};
    if (!valid() || pose.size() != rig.bones.size()) return;
    m_time += dt;
    const glm::vec3 up(0.0f, 1.0f, 0.0f);
    const glm::vec3 feet(toWorld[3]);
    const glm::vec3 fwd = flat(facing);
    const glm::vec3 right = glm::normalize(glm::cross(fwd, up));
    const glm::mat3 toWorldR = unscaled(toWorld);
    const glm::mat3 toModelR = glm::transpose(toWorldR);
    const glm::mat4 toModel = glm::inverse(toWorld);
    auto modelTurn = [&](const glm::vec3& worldAxis, float degrees) {
        return glm::angleAxis(glm::radians(degrees), glm::normalize(toModelR * worldAxis));
    };

    if (ray) sense(feet, fwd, right, onGround, ray, dt);
    else m_squeezeW = m_balanceW = m_touchW[0] = m_touchW[1] = m_aheadW = 0.0f;

    // ---- the pick-up's timeline: down, grab, up.
    float crouch = 0.0f;
    if (m_pick.on) {
        m_pick.t += dt;
        const float bend = std::max(0.1f, m_s.pickBendSeconds), rise = std::max(0.1f, m_s.pickRiseSeconds);
        if (m_pick.t < bend) {
            crouch = smooth01(m_pick.t / bend);
        } else {
            if (!m_pick.grabbed) {
                // With a grip (task 122b) the bottom holds until the drawn hand
                // is on it: taken a moment early (the arm still on its way, the
                // limits easing it) the thing jumped up into the palm.
                const glm::vec3 target = m_pick.grab ? m_pick.grab->hand : m_pick.point + up * 0.05f;
                const float gap = m_haveDrawnHand[1] ? glm::length(m_drawnHand[1] - target) : 0.0f;
                if (m_pick.grab && gap > m_s.grabReach && m_pick.waited < m_s.grabWait) {
                    m_pick.waited += dt;
                    m_pick.t = bend; // still at the bottom
                } else {
                    m_pick.grabbed = true;
                    m_grabGap = gap;
                    // Where the hand is sent at the bottom (the pose here is still before
                    // CharacterIk, so the bone itself is where the clip left it).
                    if (m_pick.onGrab) m_pick.onGrab(m_pick.grab ? m_pick.grab->hand : m_pick.point + up * 0.05f);
                }
            }
            crouch = m_pick.grabbed ? 1.0f - smooth01((m_pick.t - bend) / rise) : 1.0f;
            if (m_pick.grabbed && m_pick.t >= bend + rise) m_pick = Pick{};
        }
        m_state.picking = true;
        m_state.locked = true;
        m_state.handOnContact = m_pick.grab && !m_pick.grabbed && crouch > 0.75f;
    }
    m_state.crouch = crouch;

    // ---- the reaches' timelines: out, hold, back (one per hand).
    float reachWs[2] = { 0.0f, 0.0f };
    for (int k = 0; k < 2; ++k) {
        Reach& r = m_reach[k];
        if (!r.on) continue;
        r.t += dt;
        const float out = r.ease >= 0.0f ? std::max(0.01f, r.ease) : std::max(0.05f, m_s.reachSeconds);
        float w;
        if (r.t < out) w = smooth01(r.t / out);
        else if (r.t < out + r.hold) w = 1.0f;
        else w = 1.0f - smooth01((r.t - out - r.hold) / out);
        if (r.t >= 2.0f * out + r.hold) r.on = false;
        if (r.hand < 0) r.hand = (heldRight || glm::dot(r.point - feet, right) < 0.0f) ? 0 : 1;
        // an IK weight: under a swing clip the clip (with its editor fixes) mostly shows, unless the reach says
        const float over = r.weight >= 0.0f ? r.weight : 1.0f + (std::clamp(m_s.reachOverStrike, 0.0f, 1.0f) - 1.0f) * m_strikeW;
        reachWs[k] = w * over;
    }
    // The stronger reach leads the spine's turn and the head; both hands go out (setHand: one reach a hand).
    const int lead = reachWs[0] > reachWs[1] ? 0 : 1;
    const float reachW = reachWs[lead];
    const glm::vec3 reachPoint = reachWs[0] > 0.0f && reachWs[1] > 0.0f ? 0.5f * (m_reach[0].point + m_reach[1].point)
                                                                         : m_reach[lead].point;
    m_state.reach = reachW;
    // A reach below the shoulders the arms can't get to from where they stand (G516: a drawbar ahead at hip height):
    // the back bends toward it, and once it is bent as far as reachBend lets it, the knees dip (the pelvis down, as
    // the pick-up does). How far is not guessed from a body model (r2 and r3 did: the bend is shared up three spine
    // bones, so the shoulders came 0.15 m less far than guessed; kireserver test 0.174 m off): each frame measures how
    // far the shoulders it posed still are from the points, past the arm (m_reachShort, below), and the next frame
    // bends or dips more by that; well inside reach it gives back, the knees first.
    // r6 (BUILD a8252948f, r5 in: the hands 0.09-0.21 m off the bar in the game while this pose had them in reach): the
    // body's own IK after the gestures (stand tall, the feet, the limits) moved the shoulders back up, so a shortfall
    // measured on this pose said "there". The hands as they were DRAWN last frame (reportHand) count too: a low reach
    // whose drawn hand is more than 3 cm off its point bends or dips on by that.
    float drawnMiss = 0.0f;
    for (int k = 0; k < 2; ++k) {
        if (reachWs[k] < 0.99f) continue; // still easing in: the hand is on its way
        const int i = std::clamp(m_reach[k].hand, 0, 1);
        if (!m_haveDrawnHand[i] || m_reach[k].point.y >= feet.y + m_shoulderHeight) continue; // a reach up never bends the back
        drawnMiss = std::max(drawnMiss, glm::length(m_drawnHand[i] - m_reach[k].point));
    }
    m_state.reachMiss = drawnMiss;
    float reachBow = 0.0f, reachDrop = 0.0f;
    if (reachW > 0.0f && m_s.reachBend > 0.0f) {
        const float s = std::max(m_reachShort, drawnMiss > 0.03f ? drawnMiss - 0.02f : -1.0f);
        if (s > 0.005f) {
            if (m_reachBowNow < m_s.reachBend) m_reachBowNow += std::min(glm::degrees(s / 0.35f), 150.0f * dt);
            else m_reachDropNow = std::min(0.3f, m_reachDropNow + std::min(s, 0.8f * dt));
        } else if (s < -0.05f) {
            const float spare = -s - 0.05f;
            if (m_reachDropNow > 0.0f) m_reachDropNow = std::max(0.0f, m_reachDropNow - std::min(spare, 0.4f * dt));
            else m_reachBowNow = std::max(0.0f, m_reachBowNow - std::min(glm::degrees(spare / 0.35f), 60.0f * dt));
        }
    } else {
        m_reachDropNow = std::max(0.0f, m_reachDropNow - 0.6f * dt);
        m_reachBowNow = std::max(0.0f, m_reachBowNow - 90.0f * dt);
    }
    m_reachBowNow = std::min(m_reachBowNow, m_s.reachBend);
    reachBow = m_reachBowNow * reachW;
    reachDrop = m_reachDropNow * reachW;
    m_state.reachBow = reachBow;
    m_state.reachDrop = reachDrop;

    // ---- the spine: the slope's lean, the squeeze's turn, the pick-up's bow, the reach's turn, the balance's sway.
    float lean = 0.0f;
    if (m_s.slope) {
        lean = m_slope > 0.0f ? m_slope * m_s.slopeLean : m_slope * m_s.slopeLean * m_s.slopeDownShare;
        lean = std::clamp(lean, -m_s.slopeMaxLean, m_s.slopeMaxLean);
        // Only walking: standing still, a body stands upright over its feet on a slope (Kees 2026-12-01, no leaning with the feet
        // together). By the side of the walk_demo's stairs the ray ahead found a tread: 3 degrees forward standing, the centre
        // of mass 6 cm past the toes (the balance proof).
        lean *= smooth01((speed - 0.2f) / 0.6f);
    }
    m_lean += (lean - m_lean) * fade(dt, 5.0f);
    m_state.lean = m_lean;
    m_state.slope = m_slope;
    glm::quat spine(1.0f, 0.0f, 0.0f, 0.0f);
    // Forward: about the body's right (a + angle about -right tips the chest forward).
    const float bow = m_lean + crouch * m_s.pickBack + reachBow - (reachW > 0.0f ? m_reach[lead].lean * reachW : 0.0f);
    if (std::abs(bow) > 0.05f) spine = modelTurn(-right, bow) * spine;
    const float turn = m_squeezeW * m_s.squeezeTurn;
    if (turn > 0.05f) spine = modelTurn(up, turn) * spine;
    if (reachW > 0.0f && std::isfinite(m_reach[lead].twist)) {
        spine = modelTurn(up, m_reach[lead].twist * reachW) * spine; // shapeReach: the game says how far
    } else if (reachW > 0.0f) {
        // Up to 30 degrees toward the point, half of what it takes.
        const glm::vec3 to = flat(reachPoint - feet);
        const float yaw = glm::degrees(std::atan2(glm::dot(glm::cross(fwd, to), up), glm::dot(fwd, to)));
        spine = modelTurn(up, std::clamp(yaw * 0.4f, -30.0f, 30.0f) * reachW) * spine;
    }
    if (m_balanceW > 0.01f) spine = modelTurn(fwd, std::sin(m_time * 1.9f) * 3.5f * m_balanceW * m_s.balanceSway) * spine;
    if (glm::angle(spine) > 1e-4f) turnSpine(rig, pose, spine);

    // ---- the knees: the pelvis goes down, CharacterIk keeps the feet on the ground.
    if ((crouch > 0.0f || reachDrop > 0.0f) && m_pelvis >= 0) {
        const float itemUp = m_pick.point.y - feet.y;
        const float pickDrop = crouch > 0.0f ? std::clamp(m_shoulderHeight - itemUp - m_armLength * 0.9f - 0.12f, 0.0f, m_shoulderHeight * 0.5f) * crouch : 0.0f;
        const float drop = std::max(pickDrop, reachDrop);
        const std::vector<glm::mat4> w = khy::poseToModel(rig, pose);
        const int parent = rig.bones[static_cast<size_t>(m_pelvis)].parent;
        const glm::vec3 modelDown = toModelR * (-up * drop) / std::max(1e-6f, glm::length(glm::vec3(toWorld[0])));
        const glm::vec3 local = parent >= 0 ? glm::vec3(glm::inverse(w[static_cast<size_t>(parent)]) * glm::vec4(modelDown, 0.0f)) : modelDown;
        // Back a little too, the way hips go back when someone squats (not for a reach's dip: that takes the shoulders
        // away from what the hands go for).
        const glm::vec3 modelBack = toModelR * (-fwd * (pickDrop * 0.35f)) / std::max(1e-6f, glm::length(glm::vec3(toWorld[0])));
        const glm::vec3 localBack = parent >= 0 ? glm::vec3(glm::inverse(w[static_cast<size_t>(parent)]) * glm::vec4(modelBack, 0.0f)) : modelBack;
        pose[static_cast<size_t>(m_pelvis)].t += local + localBack;
    }

    // ---- the hands, from where the clip (and the turns above) left them.
    const std::vector<glm::mat4> world = khy::poseToModel(rig, pose);
    glm::vec3 clipHand[2], shoulder[2];
    for (int i = 0; i < 2; ++i) {
        clipHand[i] = glm::vec3(toWorld * world[static_cast<size_t>(m_handBone[i])][3]);
        shoulder[i] = m_shoulder[i] >= 0 ? glm::vec3(toWorld * world[static_cast<size_t>(m_shoulder[i])][3])
                                         : feet + up * m_shoulderHeight + right * (i == 0 ? -0.18f : 0.18f);
    }
    // G516: how far past the arm the lowest reach's point still is from its shoulder, for the next frame's bend.
    m_reachShort = -1.0f;
    for (int k = 0; k < 2; ++k) {
        if (reachWs[k] <= 0.0f) continue;
        const int i = std::clamp(m_reach[k].hand, 0, 1);
        if (m_reach[k].point.y >= shoulder[i].y) continue; // a reach up never bends the back forward
        m_reachShort = std::max(m_reachShort, glm::length(m_reach[k].point - shoulder[i]) - m_armLength * 0.97f);
    }
    bool used[2] = { false, false };
    // The hand bone turned so its palm faces `palm` (a wall: minus its normal), the fingers along `fingers` or, left out,
    // on along the arm (up the wall where the arm goes into it), eased in by `w` from the clip's turn. None when the
    // palm's frame is not known for that hand.
    auto palmTurn = [&](int i, const glm::vec3& palm, const std::optional<glm::vec3>& fingers, const glm::vec3& to,
                        float w) -> std::optional<glm::quat> {
        if (!m_palmKnown[i] || glm::length(palm) < 1e-4f) return std::nullopt;
        const glm::vec3 n = glm::normalize(palm);
        // The fingers along the wall the way the arm goes; where the arm goes mostly into the wall (a wall ahead) that
        // way is short and turns the wrist past its range, so they lean up the wall instead, as a hand pressed on a
        // wall ahead points up (G242 test: the palm 45 degrees off flat before, 7 after).
        glm::vec3 f;
        if (fingers) f = *fingers - n * glm::dot(*fingers, n);
        else {
            const glm::vec3 arm = glm::length(to - shoulder[i]) > 1e-4f ? glm::normalize(to - shoulder[i]) : fwd;
            const glm::vec3 along = arm - n * glm::dot(arm, n);
            const glm::vec3 upWall = up - n * glm::dot(up, n);
            f = along + upWall * std::max(0.0f, 1.0f - glm::length(along));
        }
        if (glm::length(f) < 1e-3f) f = up - n * glm::dot(up, n);
        if (glm::length(f) <= 1e-3f) return std::nullopt;
        auto frame = [](const glm::vec3& a, const glm::vec3& b) {
            const glm::vec3 bb = glm::normalize(b - a * glm::dot(b, a));
            return glm::mat3(a, bb, glm::cross(a, bb));
        };
        const glm::mat3 worldHere = frame(n, glm::normalize(f));
        const glm::mat3 local = frame(m_palmLocal[i], m_fingersLocal[i]);
        const glm::quat want = glm::normalize(glm::quat_cast(worldHere * glm::transpose(local)));
        const std::vector<glm::mat4> m = khy::poseToModel(rig, pose);
        const glm::quat clipRot = rotationOf(toWorld * m[static_cast<size_t>(m_handBone[i])]);
        return glm::slerp(clipRot, want, std::clamp(w, 0.0f, 1.0f));
    };
    // A surface the hand must stay out of (task 122b): a thin box behind it.
    auto keepOutOf = [&](int i, const glm::vec3& point, const glm::vec3& normal) {
        glm::vec3 n = glm::length(normal) > 1e-4f ? glm::normalize(normal) : up;
        const glm::vec3 t1 = glm::normalize(std::abs(n.y) < 0.9f ? glm::cross(up, n) : glm::cross(glm::vec3(1, 0, 0), n));
        const glm::vec3 t2 = glm::cross(n, t1);
        const float depth = 0.25f;
        const glm::vec3 c = point - n * depth;
        const glm::mat4 box(glm::vec4(t1, 0.0f), glm::vec4(n, 0.0f), glm::vec4(t2, 0.0f), glm::vec4(c, 1.0f));
        ik.handKeepOut(static_cast<khy::CharacterIk::Side>(i), box, glm::vec3(0.5f, depth, 0.5f));
    };
    auto setHand = [&](int i, const glm::vec3& to, float w, const glm::vec3& elbow, const std::optional<glm::quat>& rotation = std::nullopt) {
        // KD's barrow, 2026-12-02: the wall touch took the left hand off its grip on the ramp (to the barrow's side by the
        // hip), 0.43-0.52 m for half a second, 0.71 m on the PC in a hard turn.
        if (used[i] || w < 0.01f || m_handsPlaced) return;
        used[i] = true;
        glm::vec3 at = glm::mix(clipHand[i], to, std::clamp(w, 0.0f, 1.0f));
        // Something between the shoulder and where the hand is sent: it
        // stops at it, a palm's thickness out, and stays out of it.
        if (ray && !m_s.handsThroughThings) {
            const glm::vec3 d = at - shoulder[i];
            const float len = glm::length(d);
            if (len > 0.05f) {
                const Ray hit = ray(shoulder[i], d / len, len + 0.03f);
                if (hit.hit && hit.distance > 0.05f) {
                    const float stop = hit.distance - 0.03f;
                    if (stop < len) at = shoulder[i] + d / len * stop;
                    keepOutOf(i, hit.point, hit.normal);
                }
            }
        }
        ik.hand(static_cast<khy::CharacterIk::Side>(i), at, elbow, rotation);
    };
    auto sideOf = [&](int i) { return i == 0 ? -right : right; };

    // The pick-up: the right hand to the thing, palm over it.
    // After the grab the hand is PlayerBody::hold's (it carries the thing up from there).
    if (crouch > 0.0f && !m_pick.grabbed) {
        if (m_pick.grab) {
            // Task 122b: the hand to the grip, turned to hold it, coming down
            // onto it from above (not through the thing's side), and kept out
            // of the thing's body. Not through setHand's ray: the thing is
            // what it reaches for.
            const Grab& g = *m_pick.grab;
            const float w = smooth01(crouch * 1.25f);
            glm::vec3 at = glm::mix(clipHand[1], g.hand, w);
            at.y = std::max(at.y, g.hand.y + 0.10f * (1.0f - w)); // over it until the last moment
            std::optional<glm::quat> rot;
            if (g.rotation) {
                const std::vector<glm::mat4> m = khy::poseToModel(rig, pose);
                const glm::quat clipRot = rotationOf(toWorld * m[static_cast<size_t>(m_handBone[1])]);
                rot = glm::slerp(clipRot, *g.rotation, w);
            }
            used[1] = true;
            ik.hand(khy::CharacterIk::Right, at, shoulder[1] + right * 0.35f + fwd * 0.1f, rot);
            if (g.box) ik.handKeepOut(khy::CharacterIk::Right, *g.box, g.boxHalf, g.squeeze);
        } else {
            const glm::vec3 to = m_pick.point + up * 0.05f;
            setHand(1, to, smooth01(crouch * 1.25f), shoulder[1] + right * 0.35f + fwd * 0.1f);
        }
    }
    // The reaches, one a hand.
    for (int k = 0; k < 2; ++k) {
        if (reachWs[k] <= 0.0f) continue;
        const Reach& r = m_reach[k];
        const int i = std::clamp(r.hand, 0, 1);
        // Never further than the arm goes (it straightens toward it).
        glm::vec3 to = r.point;
        const glm::vec3 d = to - shoulder[i];
        const float len = glm::length(d);
        if (len > m_armLength * 1.02f) to = shoulder[i] + d * (m_armLength * 1.02f / len);
        // The palm flat to `palm` (CB 2026-12-01: a slap lands with the palm on the wall, not the knuckles): the hand bone
        // turned so its palm normal goes that way and its fingers on along the arm (or `fingers`), eased in with the reach.
        std::optional<glm::quat> rot;
        if (r.palm) rot = palmTurn(i, *r.palm, r.fingers, to, reachWs[k]);
        setHand(i, to, reachWs[k], shoulder[i] + sideOf(i) * 0.4f - up * 0.35f, rot);
    }
    // Task 207: a wall right ahead: the free hands flat on it at shoulder height, a shoulder's width apart (one hand, the
    // one not holding something, a little nearer the middle). Not over a swing.
    const float pushW = m_aheadW * (1.0f - m_strikeW);
    if (pushW > 0.01f) {
        const glm::vec3 n = m_aheadNormal;
        const int hands = heldRight ? 1 : 2;
        for (int i = 0; i < 2; ++i) {
            if (i == 1 && heldRight) continue;
            glm::vec3 across = sideOf(i) - n * glm::dot(sideOf(i), n);
            across = glm::length(across) > 1e-4f ? glm::normalize(across) : sideOf(i);
            glm::vec3 to = m_aheadPoint + n * 0.035f + across * (hands == 2 ? 0.2f : 0.12f);
            to.y = feet.y + m_shoulderHeight * 0.95f;
            const std::optional<glm::quat> rot = palmTurn(i, -n, std::nullopt, to, pushW);
            if (!used[i]) {
                setHand(i, to, pushW, shoulder[i] + sideOf(i) * 0.35f - up * 0.3f, rot);
                if (!m_s.handsThroughThings) keepOutOf(i, to - n * 0.035f, n);
                m_state.wallPush[i] = pushW;
            }
        }
    }
    // Balancing: arms out to the sides, slowly see-sawing.
    if (m_balanceW > 0.01f) {
        for (int i = 0; i < 2; ++i) {
            if (i == 1 && heldRight) continue;
            const float sway = std::sin(m_time * 1.9f + (i == 0 ? 0.0f : glm::pi<float>())) * 0.09f * m_s.balanceSway;
            const glm::vec3 to = shoulder[i] + sideOf(i) * (m_armLength * 0.92f) + up * (sway - 0.06f) + fwd * 0.08f;
            setHand(i, to, m_balanceW * std::clamp(m_s.balanceArms, 0.0f, 1.0f), shoulder[i] + sideOf(i) * 0.2f - up * 0.3f - fwd * 0.2f);
        }
    }
    // Squeezing: hands in front of the belly, elbows in.
    if (m_squeezeW > 0.01f) {
        const glm::vec3 chestFwd = glm::normalize(glm::angleAxis(glm::radians(turn), up) * fwd);
        const glm::vec3 chestRight = glm::normalize(glm::cross(chestFwd, up));
        const glm::vec3 belly = feet + up * (m_shoulderHeight * 0.68f) + chestFwd * 0.2f;
        for (int i = 0; i < 2; ++i) {
            if (i == 1 && heldRight) continue;
            const glm::vec3 to = belly + chestRight * (i == 0 ? -0.07f : 0.07f) + up * (i == 0 ? 0.05f : 0.0f);
            setHand(i, to, m_squeezeW * 0.9f, shoulder[i] - up * 0.35f + chestFwd * 0.05f);
        }
    }
    m_state.squeeze = m_squeezeW;
    m_state.balance = m_balanceW;
    // A hand on the wall close by, only walking (standing still it would hang there).
    const float moving = smooth01((speed - 0.2f) / 0.6f);
    for (int i = 0; i < 2; ++i) {
        if (i == 1 && heldRight) continue;
        const float w = m_touchW[i] * moving;
        m_state.wallTouch[i] = w;
        if (w > 0.01f && !used[i]) {
            setHand(i, m_touchPoint[i], w, shoulder[i] - up * 0.3f - fwd * 0.15f + sideOf(i) * 0.1f);
            // The fingers rest on the stone, not in it (task 122b).
            if (!m_s.handsThroughThings) keepOutOf(i, m_touchPoint[i] - m_touchNormal[i] * 0.035f, m_touchNormal[i]);
        }
    }

    // ---- the head: what the hand goes for, else what the game points at.
    // Task 122d: an action with an intention brings its look. The point
    // is kept for the body's Gaze (focus()), which turns the view to it.
    std::optional<glm::vec3> target;
    if (m_pick.on) target = m_pick.point;
    else if (reachW > 0.0f) target = reachPoint;
    else if (m_lookAt) target = m_lookAt;
    m_focus = m_s.look ? target : std::nullopt;
    if (m_s.look && m_s.headLayer && m_head.valid()) {
        if (target) {
            const glm::vec3 t(toModel * glm::vec4(*target, 1.0f));
            m_head.apply(rig, pose, &t, dt, m_s.lookWeight);
        } else {
            m_head.apply(rig, pose, nullptr, dt, m_s.lookWeight);
        }
    }
}

} // namespace starter
