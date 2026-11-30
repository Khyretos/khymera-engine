// Arms in the air: see khy/JumpArms.h.
#include "khy/JumpArms.h"

#include "khy/ProceduralAnim.h"

#include <glm/gtc/quaternion.hpp>

#include <algorithm>
#include <cmath>

namespace khy {

namespace {

glm::quat rotationOf(const glm::mat4& m) {
    glm::mat3 r(m);
    for (int c = 0; c < 3; ++c) {
        const float len = glm::length(r[c]);
        if (len > 1e-6f) r[c] /= len;
    }
    return glm::normalize(glm::quat_cast(r));
}

glm::vec3 level(const glm::vec3& v) { return glm::vec3(v.x, 0.0f, v.z); }

} // namespace

void lowerArmsInAir(const ModelData& rig, Pose& pose, float weight, float downDegrees) {
    weight = std::clamp(weight, 0.0f, 1.0f);
    if (weight <= 0.0f || pose.size() != rig.bones.size()) return;
    const int upper[2] = { rig.findBone("upperarm_l"), rig.findBone("upperarm_r") };
    const int hand[2] = { rig.findBone("hand_l"), rig.findBone("hand_r") };
    if (upper[0] < 0 || upper[1] < 0 || hand[0] < 0 || hand[1] < 0) return;
    std::vector<glm::mat4> world = poseToModel(rig, pose);
    const glm::vec3 U(0.0f, 1.0f, 0.0f);
    glm::vec3 F = level(modelForward(rig));
    F = glm::length(F) > 1e-4f ? glm::normalize(F) : glm::vec3(0.0f, 0.0f, 1.0f);
    const float target = -glm::radians(std::clamp(downDegrees, 0.0f, 85.0f));
    for (int side = 0; side < 2; ++side) {
        const glm::vec3 S(world[static_cast<size_t>(upper[side])][3]), other(world[static_cast<size_t>(upper[1 - side])][3]);
        glm::vec3 out = level(S - other); // away from the other shoulder
        out -= F * glm::dot(out, F);
        if (glm::length(out) < 1e-4f) continue;
        out = glm::normalize(out);
        const glm::vec3 d = glm::vec3(world[static_cast<size_t>(hand[side])][3]) - S;
        const float a = std::atan2(glm::dot(d, U), glm::dot(d, out)); // the hand's height angle seen from in front
        if (a <= target) continue;                                        // already low enough: the clip's own arm
        const float turn = (a - target) * weight;
        const glm::quat q = glm::angleAxis(turn, glm::normalize(glm::cross(out, -U))); // turns `out` toward the floor
        const int b = upper[side], parent = rig.bones[static_cast<size_t>(b)].parent;
        const glm::quat P = parent >= 0 ? rotationOf(world[static_cast<size_t>(parent)]) : glm::quat(1.0f, 0.0f, 0.0f, 0.0f);
        pose[static_cast<size_t>(b)].r = glm::normalize(glm::inverse(P) * q * P * pose[static_cast<size_t>(b)].r);
        updateModelBelow(rig, pose, b, world);
    }
}

void jumpBody(const ModelData& rig, Pose& pose, float armSwing, float trunkPitch, float armWeight) {
    if (pose.size() != rig.bones.size() || (std::abs(armSwing * armWeight) < 0.5f && std::abs(trunkPitch) < 0.5f)) return;
    std::vector<glm::mat4> world = poseToModel(rig, pose);
    const glm::vec3 U(0.0f, 1.0f, 0.0f);
    glm::vec3 F = level(modelForward(rig));
    F = glm::length(F) > 1e-4f ? glm::normalize(F) : glm::vec3(0.0f, 0.0f, 1.0f);
    const glm::vec3 side = glm::normalize(glm::cross(U, F)); // turning about it takes up toward forward
    auto turn = [&](int b, float radians) {
        if (b < 0 || std::abs(radians) < 1e-5f) return;
        const int parent = rig.bones[static_cast<size_t>(b)].parent;
        const glm::quat P = parent >= 0 ? rotationOf(world[static_cast<size_t>(parent)]) : glm::quat(1.0f, 0.0f, 0.0f, 0.0f);
        const glm::quat q = glm::angleAxis(radians, side);
        pose[static_cast<size_t>(b)].r = glm::normalize(glm::inverse(P) * q * P * pose[static_cast<size_t>(b)].r);
        updateModelBelow(rig, pose, b, world);
    };
    // The trunk first (the arms ride on it): shared up the spine, most low, so the back stays one curve.
    const int spine[3] = { rig.findBone("spine_01"), rig.findBone("spine_02"), rig.findBone("spine_03") };
    const float share[3] = { 0.45f, 0.35f, 0.2f };
    for (int i = 0; i < 3; ++i) turn(spine[i], glm::radians(trunkPitch) * share[i]);
    // The arms: a hanging arm (down) turned toward forward and up (the other way about `side`: it takes down toward
    // back). +90 holds it out in front, +150 up by the ears, -45 back behind the hips, counted from the trunk.
    const float arms = -glm::radians(armSwing * std::clamp(armWeight, 0.0f, 1.0f));
    turn(rig.findBone("upperarm_l"), arms);
    turn(rig.findBone("upperarm_r"), arms);
}

void lowerArmsInAir(const ModelData& rig, std::vector<glm::mat4>& modelBones, float weight, float downDegrees) {
    if (weight <= 0.0f || modelBones.size() != rig.bones.size()) return;
    Pose pose = poseFromModel(rig, modelBones);
    lowerArmsInAir(rig, pose, weight, downDegrees);
    modelBones = poseToModel(rig, pose);
}

} // namespace khy
