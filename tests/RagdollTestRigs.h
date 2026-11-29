#pragma once
// Skeletons for ragdoll tests, built from world positions (each bone a
// pure translation from its parent).
#include "khy/ModelAsset.h"

#include <glm/gtc/matrix_transform.hpp>

#include <string>
#include <utility>
#include <vector>

namespace khy_test {

// A minimal humanoid in a T-pose, bone names as in Synty rigs. Each bone
// is a pure translation from its parent, so world transforms are easy to
// reason about.
inline khy::ModelData humanoidSkeleton() {
    khy::ModelData m;
    auto add = [&](const char* name, int parent, glm::vec3 offset) {
        khy::ModelBone b;
        b.name = name;
        b.parent = parent;
        b.localRest = glm::translate(glm::mat4(1.0f), offset);
        m.bones.push_back(b);
        return static_cast<int>(m.bones.size()) - 1;
    };
    int root = add("Root", -1, { 0, 0, 0 });
    int pelvis = add("Pelvis", root, { 0, 1.0f, 0 });
    int s1 = add("spine_01", pelvis, { 0, 0.1f, 0 });
    int s2 = add("spine_02", s1, { 0, 0.15f, 0 });
    int s3 = add("spine_03", s2, { 0, 0.15f, 0 });
    int neck = add("neck_01", s3, { 0, 0.15f, 0 });
    add("head", neck, { 0, 0.1f, 0 });
    for (int side : { 1, -1 }) {
        bool left = side > 0;
        int cl = add(left ? "clavicle_l" : "clavicle_r", s3, { static_cast<float>(side) * 0.05f, 0.1f, 0 });
        int ua = add(left ? "UpperArm_L" : "UpperArm_R", cl, { static_cast<float>(side) * 0.12f, 0, 0 });
        int la = add(left ? "lowerarm_l" : "lowerarm_r", ua, { static_cast<float>(side) * 0.28f, 0, 0 });
        int hand = add(left ? "Hand_L" : "Hand_R", la, { static_cast<float>(side) * 0.25f, 0, 0 });
        add(left ? "finger_01_l" : "finger_01_r", hand, { static_cast<float>(side) * 0.06f, 0, 0 });
        int th = add(left ? "Thigh_L" : "Thigh_R", pelvis, { static_cast<float>(side) * 0.1f, -0.05f, 0 });
        int ca = add(left ? "calf_l" : "calf_r", th, { 0, -0.45f, 0 });
        add(left ? "Foot_L" : "Foot_R", ca, { 0, -0.42f, 0 });
    }
    return m;
}

// A horse-shaped Quaternius rig (Farm Animals naming, +Z forward, +X
// left), bone positions as in Horse.fbx. `tail = false` is a pug-like one.
inline khy::ModelData quadrupedSkeleton(bool tail = true) {
    khy::ModelData m;
    std::vector<glm::vec3> world;
    auto add = [&](const char* name, int parent, glm::vec3 at) {
        khy::ModelBone b;
        b.name = name;
        b.parent = parent;
        b.localRest = glm::translate(glm::mat4(1.0f), parent >= 0 ? at - world[static_cast<size_t>(parent)] : at);
        m.bones.push_back(b);
        world.push_back(at);
        return static_cast<int>(m.bones.size()) - 1;
    };
    const int root = add("root", -1, { 0, 0, 0 });
    const int body = add("Body", root, { 0, 2.3f, 0 });
    for (int side : { -1, 1 }) {
        const float x = 0.9f * static_cast<float>(side);
        const std::string s = side > 0 ? ".L" : ".R";
        const int fl = add(("FrontLeg" + s).c_str(), body, { x * 0.35f, 3.14f, 1.86f });
        const int fu = add(("FrontUpLeg" + s).c_str(), fl, { x, 3.14f, 1.86f });
        add(("FrontLowLeg" + s).c_str(), fu, { x, 1.68f, 2.09f });
        const int bl = add(("BackLeg" + s).c_str(), body, { x * 0.35f, 3.14f, -2.2f });
        const int bu = add(("BackUpLeg" + s).c_str(), bl, { x * 0.85f, 3.14f, -2.2f });
        add(("BackLowLeg" + s).c_str(), bu, { x * 0.85f, 2.26f, -2.83f });
        add(("FrontFoot" + s).c_str(), root, { x, 0.1f, 1.93f });
        add(("BackFoot" + s).c_str(), root, { x * 0.85f, 0.1f, -2.6f });
    }
    if (tail) {
        const int back = add("Back", body, { 0, 3.71f, -2.42f });
        const int t1 = add("Tail1", back, { 0, 4.79f, -2.68f });
        const int t2 = add("Tail2", t1, { 0, 4.76f, -3.52f });
        const int t3 = add("Tail3", t2, { 0, 3.9f, -3.7f });
        add("Tail4", t3, { 0, 3.2f, -3.63f });
    }
    const int shoulders = add("Shoulders", body, { 0, 4.11f, 1.83f });
    const int neck = add("Neck", shoulders, { 0, 5.22f, 2.54f });
    add("Head", neck, { 0, 6.22f, 3.46f });
    const int hips = add("Hips", body, { 0, 3.99f, -1.49f });
    add("Torso", hips, { 0, 3.94f, -0.03f });
    return m;
}

} // namespace khy_test
