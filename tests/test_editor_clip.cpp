// The editor's clip viewer logic (khy/EditorClip.h): which clips a game's
// files name, poses as model-space bones, mirrored, and picking a joint.
#include "TestEnv.h"
#include "khy/EditorClip.h"
#include "khy/ModelAsset.h"

#include <gtest/gtest.h>
#include <glm/gtc/matrix_transform.hpp>
#include <glm/gtc/quaternion.hpp>

#include <algorithm>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <limits>
#include <string>
#include <vector>

namespace {

const std::vector<std::string> kClips = { "Armature|Idle_Loop", "Armature|Walk_Loop", "Armature|Walk_Back_Loop", "Armature|Jump_Start", "Sword_Attack" };

struct TempDir {
    std::filesystem::path path;
    TempDir() {
        path = khy_test::tempRoot() / "khy_editor_clip_test";
        std::filesystem::remove_all(path);
        std::filesystem::create_directories(path);
    }
    ~TempDir() { std::filesystem::remove_all(path); }
    std::filesystem::path write(const std::string& name, const std::string& text) const {
        const std::filesystem::path p = path / name;
        std::filesystem::create_directories(p.parent_path());
        std::ofstream(p, std::ios::binary) << text;
        return p;
    }
};

// pelvis at the origin, thigh_l to the character's left (+x) and thigh_r to
// its right, each with a calf under it; the character faces +z.
khy::ModelData legs() {
    khy::ModelData m;
    auto bone = [&](const char* name, int parent, glm::vec3 at) {
        khy::ModelBone b;
        b.name = name;
        b.parent = parent;
        b.localRest = glm::translate(glm::mat4(1.0f), at);
        m.bones.push_back(b);
    };
    bone("pelvis", -1, glm::vec3(0.0f, 1.0f, 0.0f));
    bone("thigh_l", 0, glm::vec3(0.1f, 0.0f, 0.0f));
    bone("calf_l", 1, glm::vec3(0.0f, -0.45f, 0.0f));
    bone("thigh_r", 0, glm::vec3(-0.1f, 0.0f, 0.0f));
    bone("calf_r", 3, glm::vec3(0.0f, -0.45f, 0.0f));
    return m;
}

std::vector<glm::mat4> rest(const khy::ModelData& m) {
    std::vector<glm::mat4> out;
    out.reserve(m.bones.size());
    for (const khy::ModelBone& b : m.bones) out.push_back(b.localRest);
    return out;
}

float turnDegrees(const glm::mat4& m) {
    const glm::quat q = glm::quat_cast(glm::mat3(m));
    return glm::degrees(2.0f * std::acos(std::min(1.0f, std::abs(q.w))));
}

} // namespace

TEST(EditorClip, ClipNamedLikeTheGameAsks) {
    EXPECT_EQ(khy::editor::clipNamed(kClips, "Armature|Walk_Loop"), 1);
    EXPECT_EQ(khy::editor::clipNamed(kClips, "Walk_Loop"), 1);      // after the bar
    EXPECT_EQ(khy::editor::clipNamed(kClips, "walk_back_loop"), 2); // any case
    EXPECT_EQ(khy::editor::clipNamed(kClips, "Jump"), 3);           // a part of a name: the first that has it
    EXPECT_EQ(khy::editor::clipNamed(kClips, "Swim"), -1);
    EXPECT_EQ(khy::editor::clipShortName("Armature|Walk_Loop"), "Walk_Loop");
    EXPECT_EQ(khy::editor::clipShortName("Sword_Attack"), "Sword_Attack");
}

TEST(EditorClip, FindsWhereTheGameNamesItsClips) {
    TempDir dir;
    const auto lua = dir.write("scripts/game.lua", "anim.play(guard, \"Walk_Loop\")\n"
                                                    "-- it's a 'Jump_Start' here\n"
                                                    "local a, b = 'Idle_Loop', \"Idle_Loop\" -- twice on one line: once\n"
                                                    "print(\"no\") anim.play(x, 'ab')\n");
    const auto cpp = dir.write("PlayerBody.cpp", "m_move = p.linearMixer(\"move\", { { \"Idle_Loop\", 0.0f }, { \"Walk_Loop\", 1.4f } });\n"
                                                 "const char* s = \"escaped \\\" Sword_Attack\";\n");
    dir.write("build/generated.cpp", "\"Walk_Loop\"\n"); // build output: not looked in
    dir.write(".hidden/x.lua", "\"Walk_Loop\"\n");
    dir.write("scripts/editor_animation.json", "{ \"clips\": { \"Armature|Walk_Loop\": {} } }\n"); // our own file
    dir.write("notes.txt", "\"Walk_Loop\"\n");                                                    // not a source file
    const std::vector<std::filesystem::path> files = khy::editor::gameSourceFiles({ dir.path });
    ASSERT_EQ(files.size(), 2u);
    const auto uses = khy::editor::findClipUses(kClips, files);
    ASSERT_EQ(uses.size(), kClips.size());
    ASSERT_EQ(uses[1].size(), 2u); // Walk_Loop: game.lua:1 and PlayerBody.cpp:1
    EXPECT_EQ(uses[1][0].file, cpp.generic_string()); // "/" on Windows too, whatever the separators given
    EXPECT_EQ(uses[1][0].line, 1);
    EXPECT_EQ(uses[1][1].file, lua.generic_string());
    EXPECT_NE(uses[1][1].text.find("anim.play"), std::string::npos);
    ASSERT_EQ(uses[0].size(), 2u); // Idle_Loop: once per line
    EXPECT_EQ(uses[0][1].line, 3);
    EXPECT_EQ(uses[3].size(), 1u); // Jump_Start: 'it's' is not a string
    EXPECT_TRUE(uses[4].empty());  // "escaped \" Sword_Attack" is the whole string, not the name
    EXPECT_TRUE(uses[2].empty());
}

TEST(EditorClip, ModelSpaceBonesFollowTheirParents) {
    const khy::ModelData m = legs();
    std::vector<glm::mat4> locals = rest(m);
    locals[1] = locals[1] * glm::mat4_cast(glm::angleAxis(glm::radians(90.0f), glm::vec3(1.0f, 0.0f, 0.0f)));
    const std::vector<glm::mat4> world = khy::editor::modelSpaceBones(m, locals);
    ASSERT_EQ(world.size(), 5u);
    const glm::vec3 knee = glm::vec3(world[2][3]);
    EXPECT_NEAR(knee.x, 0.1f, 1e-5f);
    EXPECT_NEAR(knee.y, 1.0f, 1e-5f);   // the thigh turned forward: the knee at hip height
    EXPECT_NEAR(knee.z, -0.45f, 1e-5f);
    EXPECT_NEAR(glm::vec3(world[4][3]).y, 0.55f, 1e-5f); // the other leg hangs
}

TEST(EditorClip, MirrorSwapsSidesAndTwiceIsTheSame) {
    const khy::ModelData m = legs();
    const khy::editor::PoseMirror mirror(m);
    ASSERT_TRUE(mirror.valid());
    std::vector<glm::mat4> locals = rest(m);
    locals[1] = locals[1] * glm::mat4_cast(glm::angleAxis(glm::radians(40.0f), glm::vec3(1.0f, 0.0f, 0.0f))); // the left thigh forward
    const std::vector<glm::mat4> before = locals;
    mirror.apply(m, locals);
    EXPECT_NEAR(turnDegrees(locals[1]), 0.0f, 0.05f);  // the left leg rests
    EXPECT_NEAR(turnDegrees(locals[3]), 40.0f, 0.05f); // the right one swings
    mirror.apply(m, locals);
    for (size_t b = 0; b < locals.size(); ++b)
        for (int c = 0; c < 4; ++c)
            for (int r = 0; r < 4; ++r) EXPECT_NEAR(locals[b][c][r], before[b][c][r], 1e-4f) << "bone " << b;
}

TEST(EditorClip, NearestJointWithinReach) {
    const float nan = std::numeric_limits<float>::quiet_NaN();
    const std::vector<glm::vec2> joints = { { 10.0f, 10.0f }, { nan, nan }, { 30.0f, 10.0f }, { 14.0f, 10.0f } };
    EXPECT_EQ(khy::editor::nearestJoint(joints, { 13.0f, 10.0f }, 8.0f), 3);
    EXPECT_EQ(khy::editor::nearestJoint(joints, { 11.0f, 10.0f }, 8.0f), 0);
    EXPECT_EQ(khy::editor::nearestJoint(joints, { 50.0f, 50.0f }, 8.0f), -1);
}

// Bone rotation's handles: any skeleton, every bone a line from its joint to the child it carries on to (the spine's
// next bone, not a shoulder), a leaf on along its parent's way; the nearest middle or tip within reach; the shortest turn.
TEST(EditorClip, BoneLinesForAnySkeleton) {
    khy::ModelData rig;
    auto bone = [&rig](const char* name, int parent) {
        khy::ModelBone b;
        b.name = name;
        b.parent = parent;
        rig.bones.push_back(b);
        return int(rig.bones.size()) - 1;
    };
    const int root = bone("Root", -1);
    const int chest = bone("Chest", root);
    const int neck = bone("Neck", chest);
    const int arm = bone("Wing", chest); // not a person: any names
    const int tail = bone("TailTip", root);
    std::vector<glm::vec3> joints(rig.bones.size());
    auto placed = [&joints, &rig] { // each bone at its joint, unturned (rest offsets from the parent's joint)
        std::vector<glm::mat4> out;
        for (size_t b = 0; b < joints.size(); ++b) {
            out.push_back(glm::translate(glm::mat4(1.0f), joints[b]));
            const int p = rig.bones[b].parent;
            rig.bones[b].localRest = glm::translate(glm::mat4(1.0f), p >= 0 ? joints[b] - joints[size_t(p)] : joints[b]);
        }
        return out;
    };
    joints[size_t(root)] = { 0, 0, 0 };
    joints[size_t(chest)] = { 0, 0.5f, 0 };
    joints[size_t(neck)] = { 0, 0.8f, 0.05f };
    joints[size_t(arm)] = { 0.3f, 0.6f, 0 };
    joints[size_t(tail)] = { 0, -0.1f, -0.4f };

    std::vector<glm::mat4> bones = placed();
    khy::editor::BoneLine l;
    ASSERT_TRUE(khy::editor::boneLineOf(rig, bones, chest, l));
    EXPECT_EQ(l.tip, joints[size_t(neck)]) << "the child straight on, not the wing";
    ASSERT_TRUE(khy::editor::boneLineOf(rig, bones, neck, l));
    EXPECT_GT(l.tip.y, joints[size_t(neck)].y) << "a leaf: on along its parent's way";
    // The leaf turned 90 degrees: its tip turns with it (not left pointing the parent's way).
    bones[size_t(neck)] = glm::translate(glm::mat4(1.0f), joints[size_t(neck)]) * glm::rotate(glm::mat4(1.0f), glm::radians(90.0f), glm::vec3(0, 0, 1));
    ASSERT_TRUE(khy::editor::boneLineOf(rig, bones, neck, l));
    EXPECT_LT(l.tip.x, joints[size_t(neck)].x - 0.05f) << "the tip follows the bone's turn";
    ASSERT_TRUE(khy::editor::boneLineOf(rig, bones, root, l));
    EXPECT_EQ(l.tip, joints[size_t(chest)]) << "no parent: the furthest child";
    EXPECT_EQ(khy::editor::boneLines(rig, bones).size(), rig.bones.size());

    const float nan = std::numeric_limits<float>::quiet_NaN();
    const std::vector<glm::vec2> mids = { { 10, 10 }, { nan, nan } }, tips = { { 30, 10 }, { 100, 100 } };
    auto hit = khy::editor::nearestBoneHandle(mids, tips, { 12, 11 }, 8.0f);
    EXPECT_EQ(hit.line, 0);
    EXPECT_FALSE(hit.tip);
    hit = khy::editor::nearestBoneHandle(mids, tips, { 97, 101 }, 8.0f);
    EXPECT_EQ(hit.line, 1);
    EXPECT_TRUE(hit.tip);
    EXPECT_EQ(khy::editor::nearestBoneHandle(mids, tips, { 60, 60 }, 8.0f).line, -1);

    const glm::quat q = khy::editor::shortestTurn({ 0, 1, 0 }, { 1, 0, 0 });
    EXPECT_LT(glm::length(q * glm::vec3(0, 1, 0) - glm::vec3(1, 0, 0)), 1e-5f);
    EXPECT_LT(glm::length(q * glm::vec3(0, 0, 1) - glm::vec3(0, 0, 1)), 1e-5f) << "nothing about the axis it turns round";
}
