#include "kke/CameraRig.h"
#include "kke/FirstPersonBody.h"
#include "kke/ModelAsset.h"

#include <glm/gtc/matrix_transform.hpp>
#include <gtest/gtest.h>

namespace {

// hips -> spine -> neck -> Head -> jaw, plus a hand under the spine.
kke::ModelData body(const char* headName = "mixamorig:Head") {
    kke::ModelData m;
    auto bone = [&](const char* name, int parent) {
        kke::ModelBone b;
        b.name = name;
        b.parent = parent;
        m.bones.push_back(b);
    };
    bone("hips", -1);
    bone("spine", 0);
    bone("neck", 1);
    bone(headName, 2);
    bone("jaw", 3);
    bone("hand_r", 1);
    bone("HeadTop_End", 3);
    return m;
}

std::vector<glm::mat4> pose(float headY = 1.6f) {
    std::vector<glm::mat4> p(7, glm::mat4(1.0f));
    p[0] = glm::translate(glm::mat4(1.0f), { 0, 1.0f, 0 });
    p[1] = glm::translate(glm::mat4(1.0f), { 0, 1.3f, 0 });
    p[2] = glm::translate(glm::mat4(1.0f), { 0, 1.5f, 0 });
    p[3] = glm::translate(glm::mat4(1.0f), { 0, headY, 0 });
    p[4] = glm::translate(glm::mat4(1.0f), { 0, headY - 0.05f, 0.08f });
    p[5] = glm::translate(glm::mat4(1.0f), { 0.4f, 1.0f, 0 });
    p[6] = glm::translate(glm::mat4(1.0f), { 0, headY + 0.2f, 0 });
    return p;
}

} // namespace

TEST(FirstPersonBody, FindsTheHeadAndWhatIsUnderIt) {
    kke::FirstPersonBody fp;
    ASSERT_TRUE(fp.attach(body()));
    EXPECT_EQ(fp.headBone(), 3);
    EXPECT_EQ(fp.foldedBones().size(), 3u); // head, jaw, head top; not the hand
    kke::FirstPersonBody plain;
    EXPECT_TRUE(plain.attach(body("head")));
    kke::FirstPersonBody none;
    EXPECT_FALSE(none.attach(body("skull")));
    kke::FirstPersonBody overhead;
    EXPECT_FALSE(overhead.attach(body("overhead"))); // "head" only as a whole word
}

TEST(FirstPersonBody, FoldsTheHeadIntoTheNeckOnlyWhenAsked) {
    kke::FirstPersonBody fp;
    fp.settings.headScale = 0.0f;
    ASSERT_TRUE(fp.attach(body()));
    auto bones = pose();
    fp.modify(bones, false);
    EXPECT_NEAR(bones[4][3].z, 0.08f, 1e-6f); // untouched
    fp.modify(bones, true);
    const glm::vec3 joint(0, 1.6f, 0);
    EXPECT_NEAR(glm::length(glm::vec3(bones[4][3]) - joint), 0.0f, 1e-5f); // the jaw went to the head joint
    EXPECT_NEAR(glm::length(glm::vec3(bones[6][3]) - joint), 0.0f, 1e-5f);
    EXPECT_NEAR(bones[5][3].x, 0.4f, 1e-6f); // the hand stays
    EXPECT_NEAR(bones[2][3].y, 1.5f, 1e-6f); // the neck stays
}

TEST(FirstPersonBody, EyesAtTheHeadAheadOfIt) {
    kke::FirstPersonBody fp;
    ASSERT_TRUE(fp.attach(body()));
    auto bones = pose();
    fp.modify(bones, true);
    const glm::vec3 feet(10, 0, 5);
    const glm::mat4 model = glm::translate(glm::mat4(1.0f), feet);
    const glm::vec3 level = fp.eye(model, feet, 0.0f, 0.0f, 0.016f);
    EXPECT_NEAR(level.y, 1.6f + fp.settings.up, 1e-4f);
    EXPECT_NEAR(level.z, 5.0f - fp.settings.forward, 1e-4f); // yaw 0 looks along -Z
    // Looking straight down, the eyes lean out over the chest.
    const glm::vec3 down = fp.eye(model, feet, 0.0f, -90.0f, 0.016f);
    EXPECT_NEAR(down.z, 5.0f - fp.settings.forward - fp.settings.lookDownForward, 1e-4f);
}

TEST(FirstPersonBody, GimbalSmoothsTheStepBob) {
    kke::FirstPersonBody fp;
    ASSERT_TRUE(fp.attach(body()));
    const glm::vec3 feet(0.0f);
    const glm::mat4 model(1.0f);
    auto bones = pose(1.6f);
    fp.modify(bones, true);
    const float start = fp.eye(model, feet, 0, 0, 1.0f / 60.0f).y;
    // The head bobs 4 cm up and down every step: the eyes move far less.
    float lo = 1e9f, hi = -1e9f;
    for (int f = 0; f < 240; ++f) {
        auto b = pose(1.6f + 0.04f * std::sin(float(f) * 0.35f));
        fp.modify(b, true);
        const float y = fp.eye(model, feet, 0, 0, 1.0f / 60.0f).y;
        if (f > 60) {
            lo = std::min(lo, y);
            hi = std::max(hi, y);
        }
    }
    EXPECT_LT(hi - lo, 0.04f);
    EXPECT_NEAR((hi + lo) * 0.5f, start, 0.02f);
}

TEST(FirstPersonBody, RigUsesTheEyesAndGivesTheNearPlaneBack) {
    kke::CameraRig rig;
    rig.mode = kke::CameraRig::Mode::FirstPerson;
    rig.pitch = 0.0f;
    kke::Camera cam;
    cam.nearPlane = 0.1f;
    auto none = [](const glm::vec3&, const glm::vec3&, float d) { return d; };
    rig.eyePoint = glm::vec3(1, 1.7f, 2);
    rig.update(0.016f, glm::vec3(1, 0, 2), none, cam);
    EXPECT_NEAR(glm::length(cam.position - glm::vec3(1, 1.7f, 2)), 0.0f, 1e-6f);
    EXPECT_NEAR(cam.nearPlane, rig.firstPersonNear, 1e-6f);
    rig.mode = kke::CameraRig::Mode::ThirdPerson;
    rig.update(0.016f, glm::vec3(1, 0, 2), none, cam);
    EXPECT_NEAR(cam.nearPlane, 0.1f, 1e-6f);
}

// First person at -60 degrees saw no legs: the neck and the collar of a shirt hang on the neck bone, and the eyes
// (ahead of the head) could not move back without ending up inside the collar. foldNeck folds them away too.
TEST(FirstPersonBody, FoldNeckTakesTheNeckAndTheHeadIntoTheChestAndNothingElse) {
    kke::FirstPersonBody fp;
    fp.settings.headScale = 0.0f;
    fp.settings.foldNeck = true;
    ASSERT_TRUE(fp.attach(body()));
    EXPECT_EQ(fp.neckBone(), 2);
    EXPECT_EQ(fp.foldedNeckBones().size(), 4u); // neck, head, jaw, head top
    auto bones = pose();
    const glm::vec3 spine(bones[1][3]), neckBase(bones[2][3]);
    fp.modify(bones, true);
    for (int b : { 2, 3, 4, 6 }) EXPECT_LT(glm::length(glm::vec3(bones[size_t(b)][3]) - neckBase), 1e-4f) << b; // all at the neck's base
    EXPECT_FLOAT_EQ(bones[1][3].y, spine.y); // the spine and the hand stay
    EXPECT_FLOAT_EQ(bones[5][3].x, 0.4f);
    // The eyes still come from the head joint as it was drawn, not from the folded one.
    const glm::vec3 eye = fp.eye(glm::mat4(1.0f), glm::vec3(0.0f), 0.0f, 0.0f, 0.016f);
    EXPECT_NEAR(eye.y, 1.6f + fp.settings.up, 0.01f);
    // Off (the default): the neck bone itself is left alone.
    kke::FirstPersonBody old;
    old.settings.headScale = 0.0f;
    ASSERT_TRUE(old.attach(body()));
    auto bones2 = pose();
    old.modify(bones2, true);
    EXPECT_FLOAT_EQ(bones2[2][3].y, 1.5f);
}
