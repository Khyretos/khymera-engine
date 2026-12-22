// Credit: original (turns about the body's axes applied in each bone's parent frame; no source needed).
// The two-handed tool's body moves and hand targets, shared by every game (Kees 2026-11-25: one shared
// sledgehammer animation set); moved here from games/kreative_destruction/animation/PlayerBody.cpp.
#include "khy/TwoHandBody.h"
#include "khy/AnimRig.h"

#include <glm/gtc/matrix_transform.hpp>
#include <glm/gtc/quaternion.hpp>

#include <algorithm>
#include <cmath>
#include <vector>

namespace khy {

namespace {

int boneOf(const ModelData& m, const char* canonical) {
    for (size_t b = 0; b < m.bones.size(); ++b)
        if (canonicalBoneName(m.bones[b].name) == canonical) return static_cast<int>(b);
    return -1;
}

} // namespace

// D-43/D-46: turns the body about the vertical for the swing, hips first. Each bone takes its share
// of the shoulders' turn as it is a little later in the swing for the bones further up (the pelvis
// leads the chest, the chest the shoulders, the arms and the tool come last: the proximal-to-distal
// sequence of a strike, docs/DECISIONS.md D-46). The thighs turn back by the pelvis's turn, so the feet
// stay where they stand while the hips turn over them.
void twistSpine(const ModelData& rig, Pose& pose, const TwoHandSwing& swing) {
    static const char* const kBones[] = { "pelvis", "spine_01", "spine_02", "spine_03" };
    static const float kShare[] = { 0.4f, 0.2f, 0.2f, 0.2f };
    static const float kLead[] = { 0.09f, 0.06f, 0.03f, 0.0f }; // s ahead of the arms
    float pelvisYaw = 0.0f;
    for (int i = 0; i < 4; ++i) {
        const float degrees = swing.twistAhead(kLead[i]) * kShare[i];
        if (i == 0) pelvisYaw = degrees;
        if (std::fabs(degrees) < 0.01f) continue;
        const int b = boneOf(rig, kBones[i]);
        if (b < 0 || static_cast<size_t>(b) >= pose.size()) continue;
        const std::vector<glm::mat4> world = poseToModel(rig, pose);
        const int parent = rig.bones[static_cast<size_t>(b)].parent;
        glm::mat3 pr = parent >= 0 ? glm::mat3(world[static_cast<size_t>(parent)]) : glm::mat3(1.0f);
        for (int k = 0; k < 3; ++k) pr[k] = glm::normalize(pr[k]);
        const glm::quat pq = glm::normalize(glm::quat_cast(pr));
        // D-51: TwoHandSwing's twist is in body space (x = right = cross(forward, up)), a mirror of the
        // model's own axes, so + there (forward toward the right) is a turn the other way about the model's
        // up. Before, the chest turned away from the hands: the right shoulder came forward into the wind-up
        // (the hands 0.1 m from it) and the left went back (its hand 0.65 m off; measured, KHY swing log).
        const glm::quat yaw = glm::angleAxis(glm::radians(-degrees), glm::vec3(0, 1, 0));
        pose[static_cast<size_t>(b)].r = glm::normalize(glm::inverse(pq) * yaw * pq * pose[static_cast<size_t>(b)].r);
    }
    if (std::fabs(pelvisYaw) < 0.01f) return;
    for (const char* thigh : { "thigh_l", "thigh_r" }) {
        const int b = boneOf(rig, thigh);
        if (b < 0 || static_cast<size_t>(b) >= pose.size()) continue;
        const std::vector<glm::mat4> world = poseToModel(rig, pose);
        const int parent = rig.bones[static_cast<size_t>(b)].parent;
        glm::mat3 pr = parent >= 0 ? glm::mat3(world[static_cast<size_t>(parent)]) : glm::mat3(1.0f);
        for (int k = 0; k < 3; ++k) pr[k] = glm::normalize(pr[k]);
        const glm::quat pq = glm::normalize(glm::quat_cast(pr));
        const glm::quat back = glm::angleAxis(glm::radians(pelvisYaw), glm::vec3(0, 1, 0));
        pose[static_cast<size_t>(b)].r = glm::normalize(glm::inverse(pq) * back * pq * pose[static_cast<size_t>(b)].r);
    }
}

// Kees 2026-11-25 (hold poses for walk and run): the walk and run clips turn the shoulders against the hips
// with each step (the arms pumping); with a sledgehammer in both hands that turn swung each shoulder 0.2 m
// back and forth (KHY swing log: the left 0.1 m ahead, then 0.1 m behind), so a hand was by turns at the end
// of its arm and folded up at its shoulder (holds test, running: 84 of 140 frames with an arm fault). People
// carrying something in both hands keep the chest square to it: spine_02/03 turn back by steadyShare of the
// shoulder line's yaw off the body's facing, eased out while a swing turns the chest itself.
float steadyChest(const ModelData& rig, Pose& pose, const TwoHandSwing& swing, glm::vec3 facing, const glm::mat4& toWorld, float steadyNow, float dt, float share) {
    const float want = swing.active() ? 0.0f : 1.0f;
    steadyNow += glm::clamp(want - steadyNow, -6.0f * dt, 6.0f * dt);
    const float w = steadyNow * share;
    if (w <= 0.001f) return steadyNow;
    const int ul = boneOf(rig, "upperarm_l"), ur = boneOf(rig, "upperarm_r");
    if (ul < 0 || ur < 0 || static_cast<size_t>(std::max(ul, ur)) >= pose.size()) return steadyNow;
    glm::vec3 fwd = facing;
    fwd.y = 0.0f;
    fwd = glm::dot(fwd, fwd) > 1e-6f ? glm::normalize(fwd) : glm::vec3(0, 0, -1);
    const glm::vec3 up(0.0f, 1.0f, 0.0f);
    const glm::vec3 right = glm::normalize(glm::cross(fwd, up));
    glm::mat3 toWorldR(toWorld);
    for (int i = 0; i < 3; ++i) toWorldR[i] = glm::normalize(toWorldR[i]);
    const std::vector<glm::mat4> model = poseToModel(rig, pose);
    glm::vec3 across = toWorldR * (glm::vec3(model[static_cast<size_t>(ur)][3]) - glm::vec3(model[static_cast<size_t>(ul)][3]));
    across.y = 0.0f;
    if (glm::dot(across, across) < 1e-6f) return steadyNow;
    across = glm::normalize(across);
    // + = the right shoulder turned forward (a turn to the left about up).
    const float yaw = std::atan2(glm::dot(glm::cross(right, across), up), glm::dot(right, across));
    const glm::mat3 toModelR = glm::transpose(toWorldR);
    const glm::vec3 axis = glm::normalize(toModelR * up);
    static const char* const kBones[] = { "spine_02", "spine_03" };
    for (const char* name : kBones) {
        const int b = boneOf(rig, name);
        if (b < 0 || static_cast<size_t>(b) >= pose.size()) continue;
        const std::vector<glm::mat4> world = poseToModel(rig, pose);
        const int parent = rig.bones[static_cast<size_t>(b)].parent;
        glm::mat3 pr = parent >= 0 ? glm::mat3(world[static_cast<size_t>(parent)]) : glm::mat3(1.0f);
        for (int c = 0; c < 3; ++c) pr[c] = glm::normalize(pr[c]);
        const glm::quat pq = glm::normalize(glm::quat_cast(pr));
        const glm::quat turn = glm::angleAxis(-yaw * w * 0.5f, axis);
        pose[static_cast<size_t>(b)].r = glm::normalize(glm::inverse(pq) * turn * pq * pose[static_cast<size_t>(b)].r);
    }
    return steadyNow;
}

// M3k: a low blow: the spine bows forward at the hips and the pelvis drops (and goes back a little, the way
// hips do in a squat) by TwoHandSwing's lowBow/lowDrop times lowNow(); CharacterIk keeps the feet on the
// ground, so the knees bend. The same moves as the pick-up's bend (PlayerGestures).
void bendForLowBlow(const ModelData& rig, Pose& pose, const TwoHandSwing& swing, glm::vec3 facing, const glm::mat4& toWorld) {
    const float w = swing.lowNow();
    if (w <= 0.001f) return;
    bowSpine(rig, pose, facing, toWorld, swing.lowBow * w, swing.lowDrop * w);
}

void bowSpine(const ModelData& rig, Pose& pose, glm::vec3 facing, const glm::mat4& toWorld, float degrees, float drop) {
    if (std::abs(degrees) <= 1e-3f && std::abs(drop) <= 1e-5f) return;
    glm::vec3 fwd = facing;
    fwd.y = 0.0f;
    fwd = glm::dot(fwd, fwd) > 1e-6f ? glm::normalize(fwd) : glm::vec3(0, 0, -1);
    const glm::vec3 up(0.0f, 1.0f, 0.0f);
    const glm::vec3 right = glm::normalize(glm::cross(fwd, up));
    glm::mat3 toWorldR(toWorld);
    const float scale = std::max(1e-6f, glm::length(toWorldR[0]));
    for (int i = 0; i < 3; ++i) toWorldR[i] = glm::normalize(toWorldR[i]);
    const glm::mat3 toModelR = glm::transpose(toWorldR);
    // The bow: spine_01..03 share it (a + angle about -right tips the chest forward).
    static const char* const kBones[] = { "spine_01", "spine_02", "spine_03" };
    static const float kShare[] = { 0.4f, 0.35f, 0.25f };
    const glm::vec3 axis = glm::normalize(toModelR * -right);
    for (int i = 0; i < 3; ++i) {
        const int b = boneOf(rig, kBones[i]);
        if (b < 0 || static_cast<size_t>(b) >= pose.size()) continue;
        const std::vector<glm::mat4> world = poseToModel(rig, pose);
        const int parent = rig.bones[static_cast<size_t>(b)].parent;
        glm::mat3 pr = parent >= 0 ? glm::mat3(world[static_cast<size_t>(parent)]) : glm::mat3(1.0f);
        for (int c = 0; c < 3; ++c) pr[c] = glm::normalize(pr[c]);
        const glm::quat pq = glm::normalize(glm::quat_cast(pr));
        const glm::quat turn = glm::angleAxis(glm::radians(degrees * kShare[i]), axis);
        pose[static_cast<size_t>(b)].r = glm::normalize(glm::inverse(pq) * turn * pq * pose[static_cast<size_t>(b)].r);
    }
    // The drop: the pelvis down and a little back.
    const int pelvis = boneOf(rig, "pelvis");
    if (pelvis < 0 || static_cast<size_t>(pelvis) >= pose.size()) return;
    const std::vector<glm::mat4> world = poseToModel(rig, pose);
    const int parent = rig.bones[static_cast<size_t>(pelvis)].parent;
    const glm::vec3 modelMove = toModelR * (-up * drop - fwd * (drop * 0.35f)) / scale;
    const glm::vec3 local = parent >= 0 ? glm::vec3(glm::inverse(world[static_cast<size_t>(parent)]) * glm::vec4(modelMove, 0.0f)) : modelMove;
    pose[static_cast<size_t>(pelvis)].t += local;
}

void leanFromFeet(const ModelData& rig, Pose& pose, glm::vec3 facing, const glm::mat4& toWorld, float degrees) {
    if (std::abs(degrees) <= 1e-3f) return;
    const int pelvis = boneOf(rig, "pelvis");
    const int feet[2] = { boneOf(rig, "foot_l"), boneOf(rig, "foot_r") };
    for (int b : { pelvis, feet[0], feet[1] })
        if (b < 0 || static_cast<size_t>(b) >= pose.size()) return;
    glm::vec3 fwd = facing;
    fwd.y = 0.0f;
    fwd = glm::dot(fwd, fwd) > 1e-6f ? glm::normalize(fwd) : glm::vec3(0, 0, -1);
    const glm::vec3 right = glm::normalize(glm::cross(fwd, glm::vec3(0.0f, 1.0f, 0.0f)));
    glm::mat3 toWorldR(toWorld);
    for (int i = 0; i < 3; ++i) toWorldR[i] = glm::normalize(toWorldR[i]);
    const glm::vec3 axis = glm::normalize(glm::transpose(toWorldR) * -right); // + about -right tips forward (as bowSpine)
    const glm::quat turn = glm::angleAxis(glm::radians(degrees), axis);
    const auto rotationOf = [](const glm::mat4& m) {
        glm::mat3 r(m);
        for (int c = 0; c < 3; ++c) r[c] = glm::normalize(r[c]);
        return glm::normalize(glm::quat_cast(r));
    };
    std::vector<glm::mat4> world = poseToModel(rig, pose);
    const glm::vec3 ankles = 0.5f * (glm::vec3(world[static_cast<size_t>(feet[0])][3]) + glm::vec3(world[static_cast<size_t>(feet[1])][3]));
    const glm::vec3 p(world[static_cast<size_t>(pelvis)][3]);
    const glm::vec3 move = ankles + turn * (p - ankles) - p;
    const int parent = rig.bones[static_cast<size_t>(pelvis)].parent;
    const glm::quat pq = parent >= 0 ? rotationOf(world[static_cast<size_t>(parent)]) : glm::quat(1, 0, 0, 0);
    pose[static_cast<size_t>(pelvis)].r = glm::normalize(glm::inverse(pq) * turn * pq * pose[static_cast<size_t>(pelvis)].r);
    pose[static_cast<size_t>(pelvis)].t += parent >= 0 ? glm::vec3(glm::inverse(world[static_cast<size_t>(parent)]) * glm::vec4(move, 0.0f)) : move;
    // The soles back as they were: each foot turned back by the lean in its (now leaned) parent's frame.
    world = poseToModel(rig, pose);
    for (int f : feet) {
        const int fp = rig.bones[static_cast<size_t>(f)].parent;
        const glm::quat fq = fp >= 0 ? rotationOf(world[static_cast<size_t>(fp)]) : glm::quat(1, 0, 0, 0);
        pose[static_cast<size_t>(f)].r = glm::normalize(glm::inverse(fq) * glm::inverse(turn) * fq * pose[static_cast<size_t>(f)].r);
    }
}

float leanToReach(glm::vec3 ankles, glm::vec3 shoulder, glm::vec3 grip, float reach, glm::vec3 right, float maxDegrees) {
    if (glm::dot(right, right) <= 1e-8f || maxDegrees <= 0.0f) return 0.0f;
    const glm::vec3 axis = glm::normalize(-right);
    float best = 0.0f, bestGap = 1e9f;
    for (int dStep = 0; float(dStep) * 0.25f <= maxDegrees + 1e-4f; ++dStep) {
        const float d = float(dStep) * 0.25f;
        const glm::vec3 s = ankles + glm::angleAxis(glm::radians(d), axis) * (shoulder - ankles);
        const float gap = glm::length(grip - s) - reach;
        if (gap <= 0.0f) return d;
        if (gap < bestGap) {
            bestGap = gap;
            best = d;
        }
    }
    return best;
}

TwoHandTargets twoHandTargets(const TwoHandSwing& swing, const TwoHandHeld& held, const TwoHandFrame& f) {
    TwoHandTargets out;
    const TwoHandSwing::Key k = swing.now();
    glm::vec3 fwd = f.facing;
    fwd.y = 0.0f;
    fwd = glm::dot(fwd, fwd) > 1e-6f ? glm::normalize(fwd) : glm::vec3(0, 0, -1);
    const glm::vec3 up(0.0f, 1.0f, 0.0f);
    const glm::vec3 right = glm::normalize(glm::cross(fwd, up));
    const glm::vec3 feet(f.toWorld[3]);
    auto body = [&](const glm::vec3& v) { return right * v.x + up * v.y + fwd * v.z; };
    // Taken out (raise 0..1): from hanging at the right side up to the pose.
    const float r = std::clamp(f.raise, 0.0f, 1.0f);
    const float t = r * r * (3.0f - 2.0f * r);
    out.raised = t;
    const glm::vec3 grip = glm::mix(feet + body({ 0.25f, 0.85f, 0.05f }), feet + body(k.grip), t);
    const glm::vec3 handle = glm::normalize(glm::mix(up, body(k.handle), t));
    glm::vec3 travel = body(k.face); // D-46: the face looks this way (it leads the head round the swing)
    travel -= handle * glm::dot(travel, handle);
    travel = glm::dot(travel, travel) > 1e-6f ? glm::normalize(travel) : glm::normalize(glm::cross(handle, right));
    // The item's turn: its handle axis (the main grip's y) along `handle`, its face along `travel`.
    const Equippable& item = *held.item;
    const Equipment& equip = *held.equip;
    const glm::mat4& gm = item.grips[0].frame;
    const glm::mat4& lowGrip = item.grips[static_cast<size_t>(held.support)].frame;
    const glm::vec3 a1 = glm::normalize(glm::vec3(gm[1]));
    glm::vec3 a2 = held.face - a1 * glm::dot(held.face, a1);
    a2 = glm::dot(a2, a2) > 1e-6f ? glm::normalize(a2) : glm::normalize(glm::cross(a1, glm::vec3(1, 0, 0)));
    const glm::mat3 A(a1, a2, glm::cross(a1, a2));
    const glm::mat3 B(handle, travel, glm::cross(handle, travel));
    const glm::mat3 R = B * glm::transpose(A);
    // Kees 2026-11-26: a hand socketed to the item never moves on it (it had slid down the handle in the overhead
    // swing, 2026-11-25). The tool is placed by the top hand's grip; each hand is at its own grip on it.
    glm::mat4 itemWorld(R);
    itemWorld[3] = glm::vec4(grip - R * glm::vec3(gm[3]), 1.0f);
    const glm::mat4 inv = glm::inverse(f.toWorld);
    // A hand's frame on the tool posed at `itemM` (model space): each hand at its own grip.
    auto handOn = [&](int s, const glm::mat4& itemM) {
        return equip.handFor(s, item, s == held.topSide ? 0 : held.support, itemM);
    };
    // D-51 reach guard (the motion verifier and the pose check: a hand 26 cm off its grip in the deepest
    // wind-up, the grip 0.66 m from a 0.55 m arm's shoulder): where a grip is further from its shoulder (as
    // drawn last frame) than the arm reaches, the whole tool comes in toward that shoulder, so both hands
    // stay on the handle. The swing's shape stays; only where it is moves, by what is out of reach.
    if (f.armReach[0] > 0.0f && f.armReach[1] > 0.0f) {
        for (int pass = 0; pass < 4; ++pass) {
            glm::vec3 shift(0.0f);
            for (int s = 0; s < 2; ++s) {
                const glm::vec3 hand(f.toWorld * handOn(s, inv * itemWorld)[3]);
                const glm::vec3 d = hand - f.shoulderWorld[s];
                const float over = glm::length(d) - f.armReach[s];
                if (over > 0.0f) shift -= glm::normalize(d) * over;
            }
            // B19 (2026-11-25): back toward the body only as far as both hands stay `kGuardFront` m ahead of the
            // shoulders (as drawn: a bowed chest is further forward). Overhead at a waist-high wall the hands lead the bow down, the shoulders were still high, and
            // pulling the tool straight at them put the handle's end in the belly (the pose check: the lower hand
            // 10 cm off its grip, swing 0.87-0.95 s). Never back at all was too much: after a far hit (from 1.8 m)
            // the arms stayed 1-2 cm past their reach. What can't go back goes up on the next pass.
            constexpr float kGuardFront = 0.3f;
            const glm::vec3 chestNow = 0.5f * (f.shoulderWorld[0] + f.shoulderWorld[1]);
            float room = 1e9f;
            for (int s = 0; s < 2; ++s) room = std::min(room, glm::dot(glm::vec3(f.toWorld * handOn(s, inv * itemWorld)[3]) - chestNow, fwd) - kGuardFront);
            const float back = glm::dot(shift, fwd);
            if (back < 0.0f) shift -= fwd * (back + std::min(-back, std::max(0.0f, room)));
            if (glm::dot(shift, shift) < 1e-8f) break;
            itemWorld[3] += glm::vec4(shift, 0.0f);
        }
    }
    if (f.itemPin && f.pinWeight > 0.0f) { // a script holds it (TwoHandFrame::itemPin): turn and place blended
        const float w = std::clamp(f.pinWeight, 0.0f, 1.0f);
        const glm::quat a = glm::quat_cast(glm::mat3(itemWorld)), b = glm::quat_cast(glm::mat3(*f.itemPin));
        const glm::vec3 at = glm::mix(glm::vec3(itemWorld[3]), glm::vec3((*f.itemPin)[3]), w);
        itemWorld = glm::mat4_cast(glm::slerp(a, b, w));
        itemWorld[3] = glm::vec4(at, 1.0f);
    }
    out.itemWorld = itemWorld;
    const glm::mat4 itemModel = inv * itemWorld;
    // The elbows' hint goes with the hands (D-46): below each hand and out to its side, toward the
    // body. A hint fixed to the body flipped the elbow over when the hands crossed in front in a swing
    // (Kees: "the arms are flailing").
    for (int s = 0; s < 2; ++s) {
        const glm::mat4 hm = handOn(s, itemModel);
        const glm::mat4 hw = f.toWorld * hm;
        glm::mat3 rot(hw);
        for (int c = 0; c < 3; ++c) rot[c] = glm::normalize(rot[c]);
        out.hand[s] = glm::vec3(hw[3]);
        out.handTurn[s] = glm::normalize(glm::quat_cast(rot));
        out.elbow[s] = out.hand[s] + right * (s == 0 ? -0.25f : 0.25f) - up * 0.35f - fwd * 0.15f;
        if (f.forearmLength[s] > 0.0f && glm::length(f.forearmInHand[s]) > 1e-6f) {
            // Where the forearm puts the elbow for this hand's turn (the wrist straight), so the arm solver bends the
            // elbow that way and the hand's turn is the forearm's, not a wrist bent past its range. Kept off the body's
            // middle by the old hint's side (a hint straight behind the hand would flip the elbow inward).
            const glm::vec3 along = glm::normalize(rot * f.forearmInHand[s]);
            const glm::vec3 fit = out.hand[s] - along * f.forearmLength[s] * glm::length(glm::vec3(f.toWorld[0])); // model m to world
            out.elbow[s] = fit + right * (s == 0 ? -0.05f : 0.05f);
        }
        out.handModel[s] = glm::vec3(hm[3]);
    }
    // The tool from the lower hand's grip to the middle of its head, its handle's thickness: the part
    // that can go through the body (the hands hold the rest), model space.
    const glm::vec3 along = glm::normalize(glm::vec3(gm[1]));
    out.toolModel = Capsule{ glm::vec3(itemModel * glm::vec4(glm::vec3(lowGrip[3]) + along * 0.05f, 1.0f)),
                             glm::vec3(itemModel * glm::vec4(glm::vec3(gm[3]) + along * held.length, 1.0f)), 0.025f };
    out.forwardModel = glm::mat3(inv) * fwd;
    out.upModel = glm::mat3(inv) * up;
    return out;
}

TwoHandStance twoHandStanceHere(const glm::vec3& feet, const glm::vec3& facing, const glm::vec3& targetWorld, glm::vec3 faceWorld) {
    TwoHandStance out;
    if (!(std::isfinite(faceWorld.x) && glm::dot(faceWorld, faceWorld) > 1e-6f)) faceWorld = targetWorld - (feet + glm::vec3(0.0f, 1.3f, 0.0f));
    faceWorld = glm::normalize(faceWorld);
    glm::vec3 flat(faceWorld.x, 0.0f, faceWorld.z);
    if (glm::dot(flat, flat) < 0.04f) flat = facing;
    flat.y = 0.0f;
    flat = glm::dot(flat, flat) > 1e-6f ? glm::normalize(flat) : glm::vec3(0.0f, 0.0f, -1.0f);
    const glm::vec3 up(0.0f, 1.0f, 0.0f);
    const glm::vec3 rb = glm::cross(flat, up);
    out.facing = flat;
    out.stand = out.stepTo = feet;
    const glm::vec3 rel = targetWorld - feet;
    out.targetBody = glm::vec3(glm::dot(rel, rb), rel.y, glm::dot(rel, flat));
    out.faceBody = glm::vec3(glm::dot(faceWorld, rb), faceWorld.y, glm::dot(faceWorld, flat));
    return out;
}

TwoHandStance twoHandStance(const TwoHandSwing& swing, const glm::vec3& feet, const glm::vec3& facing, const glm::vec3& targetWorld,
                            glm::vec3 faceWorld, float length, float faceOffset) {
    TwoHandStance out = twoHandStanceHere(feet, facing, targetWorld, faceWorld);
    const glm::vec3 fb = out.facing, up(0.0f, 1.0f, 0.0f), rb = glm::cross(fb, up);
    const glm::vec3 face = glm::normalize(std::isfinite(faceWorld.x) && glm::dot(faceWorld, faceWorld) > 1e-6f ? faceWorld : targetWorld - (feet + glm::vec3(0.0f, 1.3f, 0.0f)));
    // The grip relative to the target (body axes), less the face's own offset ahead of the handle (else the
    // feet stood that much too near and the hands met the target 0.11 m in front of the belly).
    const glm::vec3 g = -swing.handleFor(out.faceBody) * length;
    const glm::vec3 gripWorld = targetWorld + rb * g.x + up * g.y + fb * g.z - face * faceOffset;
    glm::vec3 stand = gripWorld - fb * swing.stanceReach;
    stand.y = feet.y;
    out.stand = stand;
    glm::vec3 step = stand - feet;
    step.y = 0.0f;
    out.distance = glm::length(step);
    if (out.distance > 0.5f) step *= 0.5f / out.distance; // one step at most
    else if (out.distance < 0.2f) step = glm::vec3(0.0f);  // a shuffle this small is the arms' to take up
    out.stepTo = feet + step;
    const glm::vec3 rel = targetWorld - out.stepTo;
    out.targetBody = glm::vec3(glm::dot(rel, rb), rel.y, glm::dot(rel, fb));
    return out;
}

std::array<float, 2> handsOntoGrips(const ModelData& rig, Pose& pose, const std::vector<glm::mat4>& world, const TwoHandHeld& held,
                                    const glm::mat4& itemModel, const int handBone[2], const Pose& rest, const ArmLimits& limits, int rolls) {
    std::array<float, 2> out{ -1.0f, -1.0f };
    if (!held.equip || !held.item || held.item->grips.empty() || rest.size() != pose.size() || world.size() != pose.size()) return out;
    const Equipment& equip = *held.equip;
    const Equippable& item = *held.item;
    const int support = held.support >= 0 && static_cast<size_t>(held.support) < item.grips.size() ? held.support : 0;
    const glm::vec3 g0(itemModel * item.grips[0].frame[3]);
    const glm::vec3 g1(itemModel * item.grips[static_cast<size_t>(support)].frame[3]);
    const glm::vec3 handleDir = glm::length(g0 - g1) > 1e-4f ? glm::normalize(g0 - g1) : glm::normalize(glm::vec3(itemModel[1]));
    const auto rotOf = [](const glm::mat4& m) {
        return glm::quat_cast(glm::mat3(glm::normalize(glm::vec3(m[0])), glm::normalize(glm::vec3(m[1])), glm::normalize(glm::vec3(m[2]))));
    };
    for (int i = 0; i < 2; ++i) {
        const int hb = handBone[i];
        if (hb < 0 || static_cast<size_t>(hb) >= pose.size() || !equip.hand(i).valid()) continue;
        const int parent = rig.bones[static_cast<size_t>(hb)].parent;
        if (parent < 0) continue;
        const int grip = i == held.topSide ? 0 : support;
        const glm::quat wantModel = rotOf(itemModel * equip.handFor(i, item, grip, glm::mat4(1.0f)));
        const glm::quat parentModel = rotOf(world[static_cast<size_t>(parent)]);
        const glm::vec3 bonePos(world[static_cast<size_t>(hb)][3]);
        const glm::vec3 palmIn = glm::vec3(equip.hand(i).palm[3]) * glm::length(glm::vec3(world[static_cast<size_t>(hb)][0]));
        const BoneTRS& r = rest[static_cast<size_t>(hb)];
        const glm::vec3 twistAxis = glm::length(r.t) > 1e-5f ? r.t : glm::vec3(1.0f, 0.0f, 0.0f); // the forearm, parent space
        BoneTRS& trs = pose[static_cast<size_t>(hb)];
        float bestOff = 1e9f, bestTurn = 1e9f;
        glm::quat best = trs.r;
        const int n = std::max(1, rolls);
        for (int k = 0; k < n; ++k) {
            const float roll = glm::two_pi<float>() * static_cast<float>(k) / static_cast<float>(n);
            glm::quat local = glm::normalize(glm::inverse(parentModel) * glm::angleAxis(roll, handleDir) * wantModel);
            local = clampSwingTwist(local, r.r, twistAxis, limits.wristBend, limits.pronation + limits.wristTwist);
            const glm::vec3 rel = bonePos + (parentModel * local) * palmIn - g1;
            const float off = glm::length(rel - handleDir * glm::dot(rel, handleDir));
            const float turnCost = 1.0f - std::abs(glm::dot(local, trs.r));
            if (off < bestOff - 0.002f || (off < bestOff + 0.002f && turnCost < bestTurn)) {
                bestOff = std::min(bestOff, off);
                bestTurn = turnCost;
                best = local;
            }
        }
        if (glm::dot(best, trs.r) < 0.0f) best = -best;
        trs.r = glm::normalize(best);
        out[static_cast<size_t>(i)] = bestOff;
    }
    return out;
}

float forearmInHand(const std::vector<glm::mat4>& rest, int elbow, int hand, glm::vec3& dirInHand) {
    dirInHand = glm::vec3(0.0f);
    if (elbow < 0 || hand < 0 || static_cast<size_t>(elbow) >= rest.size() || static_cast<size_t>(hand) >= rest.size()) return 0.0f;
    const glm::vec3 e(rest[static_cast<size_t>(elbow)][3]), w(rest[static_cast<size_t>(hand)][3]);
    const float len = glm::length(w - e);
    if (len < 1e-5f) return 0.0f;
    glm::mat3 r(rest[static_cast<size_t>(hand)]);
    for (int c = 0; c < 3; ++c) r[c] = glm::normalize(r[c]);
    dirInHand = glm::normalize(glm::transpose(r) * ((w - e) / len));
    return len;
}

TwoHandFit itemFromHands(const TwoHandHeld& held, const glm::mat4& topHand, const glm::vec3& lowerHand) {
    TwoHandFit fit;
    if (!held.equip || !held.item || held.item->grips.empty()) return fit;
    const Equipment& equip = *held.equip;
    const Equippable& item = *held.item;
    const int low = 1 - held.topSide;
    // The item from the top hand: handFor is the hand's frame for the item at identity (item space).
    const glm::mat4 topRest = equip.handFor(held.topSide, item, 0, glm::mat4(1.0f));
    glm::mat4 itemM = topHand * glm::inverse(topRest);
    if (held.support < 0 || static_cast<size_t>(held.support) >= item.grips.size()) {
        fit.itemModel = itemM;
        return fit;
    }
    const glm::vec3 lowRest(equip.handFor(low, item, held.support, glm::mat4(1.0f))[3]);
    const glm::vec3 pivot(topHand[3]);
    const glm::vec3 lowNow(itemM * glm::vec4(lowRest, 1.0f));
    const glm::vec3 u = lowNow - pivot, v = lowerHand - pivot;
    const float lu = glm::length(u), lv = glm::length(v);
    if (lu > 1e-4f && lv > 1e-4f) {
        // The smallest turn about the top hand's grip that brings the lower grip's line onto the lower hand.
        const glm::vec3 a = u / lu, b = v / lv;
        const glm::vec3 axis = glm::cross(a, b);
        const float sinA = glm::length(axis), cosA = glm::clamp(glm::dot(a, b), -1.0f, 1.0f);
        const glm::quat q = sinA > 1e-6f ? glm::angleAxis(std::atan2(sinA, cosA), axis / sinA) : glm::quat(1.0f, 0.0f, 0.0f, 0.0f);
        itemM = glm::translate(glm::mat4(1.0f), pivot) * glm::mat4_cast(q) * glm::translate(glm::mat4(1.0f), -pivot) * itemM;
        fit.slide = lu - lv;
    }
    fit.itemModel = itemM;
    return fit;
}

} // namespace khy
