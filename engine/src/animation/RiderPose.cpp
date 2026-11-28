// Credit: see kke/RiderPose.h.
#include "kke/RiderPose.h"

#include <glm/gtc/constants.hpp>
#include <glm/gtc/matrix_transform.hpp>

#include <algorithm>

namespace kke {
namespace {

int boneNamed(const ModelData& m, const char* canonical) {
    for (size_t i = 0; i < m.bones.size(); ++i)
        if (canonicalBoneName(m.bones[i].name) == canonical) return static_cast<int>(i);
    return -1;
}

TwoBoneChain chainOf(const ModelData& m, const char* upper, const char* lower, const char* end) {
    return TwoBoneChain{ boneNamed(m, upper), boneNamed(m, lower), boneNamed(m, end) };
}

} // namespace

VehicleRiderPoints riderPoints(const glm::mat4& vehicle, const interact::Entry* own, const std::vector<interact::Shape>& guesses,
                               const glm::vec3& seat) {
    auto shape = [&](const char* name) -> const interact::Shape* {
        if (own) {
            const int i = own->find(name);
            if (i >= 0) return &own->shapes[size_t(i)];
        }
        const auto it = std::find_if(guesses.begin(), guesses.end(), [name](const interact::Shape& s) { return s.name == name; });
        return it == guesses.end() ? nullptr : &*it;
    };
    VehicleRiderPoints out;
    if (const interact::Shape* s = shape("seat"))
        out.seat = vehicle * s->local() * glm::translate(glm::mat4(1.0f), glm::vec3(0.0f, s->halfSize.y, 0.0f)); // a box is sat on at its top
    else
        out.seat = vehicle * glm::translate(glm::mat4(1.0f), seat);
    auto point = [&](const char* name, glm::vec3& at, bool& has) {
        if (const interact::Shape* s = shape(name)) {
            at = glm::vec3(vehicle * glm::vec4(s->position, 1.0f));
            has = true;
        }
    };
    const char* const hands[2] = { "hand_l", "hand_r" }, * const feet[2] = { "foot_l", "foot_r" };
    const char* const elbows[2] = { "elbow_l", "elbow_r" }, * const knees[2] = { "knee_l", "knee_r" };
    for (int i = 0; i < 2; ++i) {
        point(hands[i], out.hand[i], out.hasHand[i]);
        point(feet[i], out.foot[i], out.hasFoot[i]);
        point(elbows[i], out.elbow[i], out.hasElbow[i]);
        point(knees[i], out.knee[i], out.hasKnee[i]);
    }
    return out;
}

RiderRig::RiderRig(const ModelData& model) : m_model(model), m_clips(std::make_unique<AnimationSet>(model)) {
    m_clip = m_clips->find("Driving_Loop");
    if (m_clip < 0) m_clip = m_clips->find("Sitting_Idle_Loop");
    m_arm[0] = chainOf(model, "upperarm_l", "lowerarm_l", "hand_l");
    m_arm[1] = chainOf(model, "upperarm_r", "lowerarm_r", "hand_r");
    m_leg[0] = chainOf(model, "thigh_l", "calf_l", "foot_l");
    m_leg[1] = chainOf(model, "thigh_r", "calf_r", "foot_r");
    // Which way the body faces: its toes point forward from its ankles. -Z (UAL's mannequin): turned round.
    const std::vector<glm::mat4> rest = poseToModel(model, m_clips->restPose());
    const int toe = boneNamed(model, "ball_l");
    if (toe >= 0 && m_leg[0].end >= 0) m_turn = rest[size_t(toe)][3].z < rest[size_t(m_leg[0].end)][3].z;
    Pose first = m_clips->restPose();
    if (m_clip >= 0) m_clips->sample(m_clip, 0.0f, true, first);
    if (const int pelvis = boneNamed(model, "pelvis"); pelvis >= 0) m_hips = glm::vec3(poseToModel(model, first)[size_t(pelvis)][3]);
}

glm::mat4 RiderRig::place(const VehicleRiderPoints& points) const {
    // The hips a little over the seat (the pelvis joint is above what sits), the body facing the seat's front.
    const glm::mat4 turn = m_turn ? glm::rotate(glm::mat4(1.0f), glm::pi<float>(), glm::vec3(0.0f, 1.0f, 0.0f)) : glm::mat4(1.0f);
    const glm::vec3 hips = glm::vec3(turn * glm::vec4(m_hips, 1.0f));
    return points.seat * glm::translate(glm::mat4(1.0f), glm::vec3(0.0f, 0.14f, 0.0f) - hips) * turn;
}

std::vector<glm::mat4> RiderRig::bones(const VehicleRiderPoints& points, float time) const {
    Pose pose = m_clips->restPose();
    if (m_clip >= 0) m_clips->sample(m_clip, time, true, pose);
    std::vector<glm::mat4> world = poseToModel(m_model, pose);
    const glm::mat4 inBody = glm::inverse(place(points));
    auto local = [&inBody](const glm::vec3& p) { return glm::vec3(inBody * glm::vec4(p, 1.0f)); };
    // In model space: elbows hang down and out, knees point forward and a little out.
    const float front = m_turn ? -1.0f : 1.0f;
    for (int side = 0; side < 2; ++side) {
        const float out = (side == 0 ? 1.0f : -1.0f) * front; // the body's left is +X when it faces +Z
        if (points.hasHand[side] && m_arm[side].valid()) {
            const glm::vec3 elbow = glm::vec3(world[size_t(m_arm[side].lower)][3]);
            const glm::vec3 shoulder = glm::vec3(world[size_t(m_arm[side].upper)][3]);
            const glm::vec3 grip = local(points.hand[side]), toGrip = grip - shoulder;
            const float d = glm::length(toGrip);
            const glm::vec3 wrist = d > 0.1f ? grip - toGrip / d * 0.07f : grip; // a palm short of the grip
            const glm::vec3 pole = points.hasElbow[side] ? local(points.elbow[side]) : elbow + glm::vec3(0.3f * out, -0.4f, -0.1f * front);
            solveTwoBone(m_model, pose, m_arm[side], wrist, pole, 1.0f, world);
        }
        if (points.hasFoot[side] && m_leg[side].valid()) {
            const glm::vec3 knee = glm::vec3(world[size_t(m_leg[side].lower)][3]);
            const glm::vec3 ankle = local(points.foot[side] + glm::vec3(0.0f, 0.08f, 0.0f));
            const glm::vec3 pole = points.hasKnee[side] ? local(points.knee[side]) : knee + glm::vec3(0.15f * out, 0.1f, 0.5f * front);
            solveTwoBone(m_model, pose, m_leg[side], ankle, pole, 1.0f, world);
        }
    }
    return world;
}

} // namespace kke
