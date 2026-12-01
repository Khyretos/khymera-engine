#include "khy/HoldClimbPose.h"

#include <algorithm>
#include <cmath>
#include <string>
#include <vector>

namespace khy {

namespace {

glm::vec3 positionOf(const glm::mat4& m) { return glm::vec3(m[3]); }
// Rotation of a bone's model transform (which may carry uniform scale).
glm::quat rotationOf(const glm::mat4& m) {
    glm::mat3 r(m);
    for (int i = 0; i < 3; ++i) r[i] = glm::normalize(r[i]);
    return glm::normalize(glm::quat_cast(r));
}
// The rotation taking the frame (a, b) onto (a2, b2); b is made square to a.
glm::quat frameRotation(glm::vec3 a, glm::vec3 b, glm::vec3 a2, glm::vec3 b2) {
    auto frame = [](glm::vec3 x, glm::vec3 y) {
        x = glm::normalize(x);
        y = glm::normalize(y - x * glm::dot(x, y));
        return glm::mat3(x, y, glm::cross(x, y));
    };
    return glm::normalize(glm::quat_cast(frame(a2, b2) * glm::transpose(frame(a, b))));
}
// Moves bone `b` (and everything under it) by `delta`, model space.
void shiftBone(const ModelData& rig, Pose& pose, const std::vector<glm::mat4>& bones, int b, const glm::vec3& delta) {
    const int parent = rig.bones[static_cast<size_t>(b)].parent;
    pose[static_cast<size_t>(b)].t += parent >= 0 ? glm::inverse(glm::mat3(bones[static_cast<size_t>(parent)])) * delta : delta;
}
int boneIndex(const ModelData& rig, const std::string& name) {
    for (size_t b = 0; b < rig.bones.size(); ++b)
        if (canonicalBoneName(rig.bones[b].name) == name || rig.bones[b].name == name) return static_cast<int>(b);
    return -1;
}

} // namespace

HoldGrip gripOnHold(const glm::vec3& point, glm::vec3 n, ClimbHold::Kind kind, float size, float skin) {
    HoldGrip g;
    n = glm::normalize(n);
    glm::vec3 up = glm::vec3(0.0f, 1.0f, 0.0f) - n * n.y;
    up = glm::length(up) < 1e-4f ? glm::vec3(0.0f, 0.0f, 1.0f) : glm::normalize(up);
    const glm::vec3 along = glm::cross(up, n);
    const float depth = holdDepth(kind, size);
    const glm::vec3 rock = point - n * (depth * 0.8f); // the rock's surface under the hold
    glm::vec3 centre;
    float radius = 0.0f, half = 0.0f, lean = 0.0f;
    if (depth < 0.01f) {
        // A ledge's edge: a rounded lip.
        radius = 0.02f;
        centre = point - n * radius;
        lean = 50.0f;
    } else {
        const float back = (size * size - depth * depth) / (2.0f * depth); // the ball's centre behind the rock
        radius = depth + back;
        centre = rock - n * back;
        half = kind == ClimbHold::Kind::Crimp ? size * 0.6f : 0.0f;
        lean = kind == ClimbHold::Kind::Crimp ? 45.0f : kind == ClimbHold::Kind::Sloper ? 20.0f : 35.0f;
    }
    const float a = glm::radians(lean);
    const glm::vec3 out = n * std::cos(a) + up * std::sin(a);
    g.knuckles = centre + out * (radius + skin);
    g.fingers = glm::normalize(up * std::cos(a) - n * std::sin(a));
    g.surface.capsules.push_back({ centre - along * half, centre + along * half, radius });
    g.surface.planes.push_back({ rock, n });
    return g;
}

HoldClimbRig HoldClimbRig::build(const ModelData& rig, const Pose& rest, const ModelData& drawn) {
    HoldClimbRig r;
    for (int s = 0; s < 2; ++s) {
        r.arm[s] = findChain(rig, s == 0 ? "upperarm_l" : "upperarm_r", s == 0 ? "lowerarm_l" : "lowerarm_r", s == 0 ? "hand_l" : "hand_r");
        r.leg[s] = findChain(rig, s == 0 ? "thigh_l" : "thigh_r", s == 0 ? "calf_l" : "calf_r", s == 0 ? "foot_l" : "foot_r");
    }
    for (int s = 0; s < 2; ++s) r.human[s] = makeHumanArm(rig, r.arm[s], r.arm[1 - s]);
    r.shape = BodyShape::fit(drawn);
    for (int s = 0; s < 2; ++s) r.hands[s] = makeHandRig(drawn, s == 0);
    for (size_t b = 0; b < rig.bones.size(); ++b)
        if (canonicalBoneName(rig.bones[b].name) == "pelvis") r.pelvis = static_cast<int>(b);
    // The hands as they rest: fingers, thumb side and knuckles from the bones.
    const std::vector<glm::mat4> bones = poseToModel(rig, rest);
    auto at = [&](int b) { return positionOf(bones[static_cast<size_t>(b)]); };
    for (int s = 0; s < 2; ++s) {
        const std::string side = s == 0 ? "_l" : "_r";
        Hand& h = r.hand[s];
        const int index = boneIndex(rig, "index_01" + side), middle = boneIndex(rig, "middle_01" + side), pinky = boneIndex(rig, "pinky_01" + side);
        h.middleKnuckle = middle;
        if (!r.arm[s].valid()) continue;
        const glm::vec3 wrist = at(r.arm[s].end);
        h.restModel = rotationOf(bones[static_cast<size_t>(r.arm[s].end)]);
        if (middle >= 0 && index >= 0 && pinky >= 0) {
            h.fingers = glm::normalize(at(middle) - wrist);
            h.thumbSide = glm::normalize(at(index) - at(pinky));
            h.knuckles = glm::length(at(middle) - wrist);
        }
    }
    return r;
}

Climber::Settings HoldClimbRig::proportions(const ModelData& rig, const Pose& rest, Climber::Settings cs) const {
    if (!valid()) return cs;
    const std::vector<glm::mat4> bones = poseToModel(rig, rest);
    auto at = [&](int b) { return positionOf(bones[static_cast<size_t>(b)]); };
    const glm::vec3 p = at(pelvis), shoulder = at(arm[0].upper), hip = at(leg[0].upper);
    const float a = glm::length(at(arm[0].lower) - shoulder) + glm::length(at(arm[0].end) - at(arm[0].lower));
    const float l = glm::length(at(leg[0].lower) - hip) + glm::length(at(leg[0].end) - at(leg[0].lower));
    // A straight arm reaches the knuckles over a hold; keep a little bend in
    // it so the elbow never locks.
    cs.armReach = a * 0.98f;
    cs.handLength = hand[0].knuckles;
    cs.shoulderUp = shoulder.y - p.y;
    cs.shoulderHalf = std::abs(shoulder.x - p.x);
    cs.hipHalf = std::abs(hip.x - p.x);
    cs.legReach = l * 0.95f;
    return cs;
}

void applyHoldClimb(const ModelData& rig, const HoldClimbRig& body, HoldClimbState& st, Pose& pose, const glm::mat4& xf,
                    const HoldClimbInput& b, float dt) {
    const bool climbing = b.climbing;
    const glm::mat4 inv = glm::inverse(xf);
    auto model = [&](const glm::vec3& p) { return glm::vec3(inv * glm::vec4(p, 1.0f)); };
    const float k = 1.0f - std::exp(-12.0f * dt);

    // Arms on while climbing or hanging, legs while climbing; over the top
    // (mantle) the arms then the legs let go.
    const float mantle = b.mantle;
    const float armGoal = climbing ? 1.0f - std::clamp((mantle - 0.55f) / 0.3f, 0.0f, 1.0f) : b.ledgeHang ? 1.0f : 0.0f;
    const float legGoal = climbing ? 1.0f - std::clamp((mantle - 0.25f) / 0.3f, 0.0f, 1.0f) : 0.0f;
    st.armWeight += (armGoal - st.armWeight) * k;
    // A hand free on the rock (let go, missed) hangs as animated: an arm
    // pulled to a point beside the body looked dislocated.
    for (int s = 0; s < 2; ++s) st.armSide[s] += ((!climbing || b.onRock[s] ? 1.0f : 0.0f) - st.armSide[s]) * k;
    st.legWeight += (legGoal - st.legWeight) * k;
    if (st.armWeight <= 0.01f && st.legWeight <= 0.01f) return;

    const glm::vec3 in = b.in; // into the rock
    const glm::vec3 up(0.0f, 1.0f, 0.0f);
    const glm::vec3 right = glm::normalize(glm::cross(in, up)); // the climber's right
    glm::vec3 fingerDir[2], thumbDir[2], wrist[2];
    HoldGrip* holdAt = st.holdAt;
    for (int s = 0; s < 2; ++s) {
        st.grip[s] += (b.closed[s] - st.grip[s]) * k;
        st.handAim[s] += ((b.onRock[s] ? 1.0f : 0.0f) - st.handAim[s]) * k;
    }
    // The palm to the rock, the thumb toward the body's middle, the knuckles
    // on the hold's upper front and the fingers on over it (gripOnHold); the
    // wrist the hand's length below the knuckles.
    for (int s = 0; s < 2; ++s) {
        fingerDir[s] = glm::normalize(up - b.normal[s] * b.fingerTilt);
        thumbDir[s] = s == 0 ? right : -right;
        wrist[s] = b.grip[s];
        if (b.onRock[s]) {
            holdAt[s] = gripOnHold(b.grip[s], b.normal[s], b.holdKind[s], b.holdSize[s], body.hands[s].fingerRadius * 1.3f);
            fingerDir[s] = holdAt[s].fingers;
            wrist[s] = holdAt[s].knuckles - holdAt[s].fingers * body.hand[s].knuckles;
        }
    }

    // The pelvis where the climber's hips are (the logic already keeps every
    // hold within the arms' reach of them).
    if (climbing && body.pelvis >= 0) {
        const std::vector<glm::mat4> bones = poseToModel(rig, pose);
        const glm::vec3 want = model(b.hips);
        shiftBone(rig, pose, bones, body.pelvis, (want - positionOf(bones[static_cast<size_t>(body.pelvis)])) * st.armWeight);
    }
    // Arms: up to four passes. If the animated torso leaves a hand short of
    // its hold, or an arm can only reach it through the body (a hand crossing
    // over in front of the face), the whole body moves (along the rock, and
    // back off it) and they solve again. Each arm keeps to a person's ranges
    // (khy::solveHumanArm): the elbow bends only forward, the shoulder doesn't
    // reach through the back, and the hand turns onto its hold as far as the
    // forearm and wrist go. And it never goes through the body
    // (khy/BodyShape.h): the elbow swings round, the head leans away, and the
    // hand gives way no more than a few centimetres (the body moves instead).
    const glm::mat3 toModel = glm::mat3(inv);
    BodyAvoid avoid;
    avoid.maxShift = 0.08f;
    const glm::vec3 outOfRock = -glm::normalize(toModel * in);
    // Legs: feet on their holds. Solved before each arm pass too, so the arms
    // keep clear of where the thighs really are, and from the animated legs
    // each time (a partial weight applied twice would count twice).
    BoneTRS legsAtStart[2][3];
    for (int s = 0; s < 2; ++s)
        if (body.leg[s].valid()) {
            legsAtStart[s][0] = pose[static_cast<size_t>(body.leg[s].upper)];
            legsAtStart[s][1] = pose[static_cast<size_t>(body.leg[s].lower)];
            legsAtStart[s][2] = pose[static_cast<size_t>(body.leg[s].end)];
        }
    auto solveLegs = [&]() {
        if (st.legWeight <= 0.01f) return;
        for (int s = 0; s < 2; ++s)
            if (body.leg[s].valid()) {
                pose[static_cast<size_t>(body.leg[s].upper)] = legsAtStart[s][0];
                pose[static_cast<size_t>(body.leg[s].lower)] = legsAtStart[s][1];
                pose[static_cast<size_t>(body.leg[s].end)] = legsAtStart[s][2];
            }
        const std::vector<glm::mat4> bones = poseToModel(rig, pose);
        for (int s = 0; s < 2; ++s) {
            if (!body.leg[s].valid()) continue;
            const float side = s == 0 ? -1.0f : 1.0f;
            // The ankle sits a little out from the foothold and above it.
            const glm::vec3 foot = b.foot[s] - in * 0.1f + up * 0.07f;
            const glm::vec3 hip = glm::vec3(xf * bones[static_cast<size_t>(body.leg[s].upper)][3]);
            // Knees out to the side and off the rock, like a frog: never
            // through it. If one still ends up in the rock (a foothold high
            // and close in), the pole goes further out and the leg solves again.
            glm::vec3 pole = hip + right * (0.6f * side) - in * 0.25f - up * 0.1f;
            const BoneTRS legAt[2] = { pose[static_cast<size_t>(body.leg[s].upper)], pose[static_cast<size_t>(body.leg[s].lower)] };
            for (int tryAgain = 0; tryAgain < 3; ++tryAgain) {
                solveTwoBone(rig, pose, body.leg[s], model(foot), model(pole), st.legWeight);
                if (!climbing || !b.intoRock) break;
                const std::vector<glm::mat4> solved = poseToModel(rig, pose);
                const glm::vec3 knee = glm::vec3(xf * solved[static_cast<size_t>(body.leg[s].lower)][3]);
                const float into = b.intoRock(knee) + b.kneeClear;
                if (into <= 0.0f || tryAgain == 2) break;
                pole -= in * (0.4f + into * 4.0f);
                pose[static_cast<size_t>(body.leg[s].upper)] = legAt[0];
                pose[static_cast<size_t>(body.leg[s].lower)] = legAt[1];
            }
        }
    };
    // The head leans away from an arm reaching past it once per frame, not
    // once more every pass: each pass starts from the frame's head and last
    // frame's lean.
    const BodyShape::Part* neck = body.shape.part(BodyPart::Neck);
    const BoneTRS neckAtStart = neck ? pose[static_cast<size_t>(neck->bone)] : BoneTRS{};
    const BodyAvoidState avoidAtStart[2] = { st.avoid[0], st.avoid[1] };
    for (int pass = 0; pass < 4; ++pass) {
        if (neck) pose[static_cast<size_t>(neck->bone)] = neckAtStart;
        st.avoid[0] = avoidAtStart[0];
        st.avoid[1] = avoidAtStart[1];
        if (climbing) solveLegs();
        const std::vector<glm::mat4> bones = poseToModel(rig, pose);
        float caught = 0.0f;
        for (int s = 0; s < 2; ++s) {
            if (!body.arm[s].valid() || st.armWeight * st.armSide[s] <= 0.01f) continue;
            const float side = s == 0 ? -1.0f : 1.0f;
            const glm::vec3 shoulder = glm::vec3(xf * bones[static_cast<size_t>(body.arm[s].upper)][3]);
            // Elbows down and out, away from the rock. A hand reaching over to
            // the other side passes in front of the chest: the elbow comes
            // forward instead of out, so the arm never folds behind.
            const glm::vec3 chest = body.arm[1 - s].valid()
                                        ? (glm::vec3(xf * bones[static_cast<size_t>(body.arm[1 - s].upper)][3]) + shoulder) * 0.5f
                                        : shoulder - right * (b.shoulderHalf * side);
            const float across = std::clamp(-glm::dot(wrist[s] - chest, right) * side / 0.3f, 0.0f, 1.0f);
            const glm::vec3 pole = shoulder - up * 0.5f + right * (0.45f * side * (1.0f - across)) - in * (0.25f + 0.35f * across);
            ArmGoal goal;
            goal.hand = model(wrist[s]);
            goal.elbowToward = model(pole);
            goal.weight = st.armWeight * st.armSide[s];
            if (st.handAim[s] > 0.01f) {
                const HoldClimbRig::Hand& hr = body.hand[s];
                const glm::quat want = frameRotation(hr.fingers, hr.thumbSide, toModel * fingerDir[s], toModel * thumbDir[s]) * hr.restModel;
                goal.handRotation = glm::slerp(rotationOf(bones[static_cast<size_t>(body.arm[s].end)]), want, st.handAim[s]);
            }
            const BodyAvoidResult got = solveHumanArm(rig, pose, body.human[s], goal, body.shape, avoid, &st.avoid[s]);
            caught = std::max(caught, got.penetration);
        }
        if (pass == 3 || !climbing || body.pelvis < 0) break;
        const std::vector<glm::mat4> solved = poseToModel(rig, pose);
        glm::vec3 shortBy(0.0f);
        int n = 0;
        for (int s = 0; s < 2; ++s) {
            if (!body.arm[s].valid() || !b.held[s]) continue;
            const glm::vec3 miss = model(wrist[s]) - positionOf(solved[static_cast<size_t>(body.arm[s].end)]);
            if (glm::length(miss) > 0.005f) {
                shortBy += miss;
                ++n;
            }
        }
        if (n == 0 && caught <= 0.0f) break;
        const glm::vec3 move = (n > 0 ? shortBy / static_cast<float>(n) : glm::vec3(0.0f)) + outOfRock * caught;
        shiftBone(rig, pose, solved, body.pelvis, move * st.armWeight);
    }
    // Legs, after the body has settled.
    solveLegs();
    // Hands: turned onto the hold with the arms (above), the fingers closed on
    // it until they touch it (khy::wrapFingers); a hand in the air closes loosely.
    for (int s = 0; s < 2; ++s) {
        if (!body.arm[s].valid()) continue;
        const float close = st.grip[s] * st.armWeight;
        if (close < 0.01f) continue;
        GripSurface surface;
        const bool onHold = b.onRock[s] && (b.held[s] || !climbing);
        if (onHold) {
            for (const Capsule& cap : holdAt[s].surface.capsules) surface.capsules.push_back({ model(cap.a), model(cap.b), cap.radius });
            for (const GripSurface::Plane& p : holdAt[s].surface.planes) surface.planes.push_back({ model(p.point), glm::normalize(toModel * p.normal) });
        }
        wrapFingers(rig, pose, body.hands[s], surface, onHold ? close : close * 0.55f, 0.6f);
    }
}

} // namespace khy
