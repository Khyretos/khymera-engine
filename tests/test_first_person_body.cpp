#include "khy/CameraRig.h"
#include "khy/FirstPersonBody.h"
#include "khy/ModelAsset.h"

#include <glm/gtc/matrix_transform.hpp>
#include <gtest/gtest.h>
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <filesystem>
#include <string>
#include <vector>

namespace {

// hips -> spine -> neck -> Head -> jaw, plus a hand under the spine.
khy::ModelData body(const char* headName = "mixamorig:Head") {
    khy::ModelData m;
    auto bone = [&](const char* name, int parent) {
        khy::ModelBone b;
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
    khy::FirstPersonBody fp;
    ASSERT_TRUE(fp.attach(body()));
    EXPECT_EQ(fp.headBone(), 3);
    EXPECT_EQ(fp.foldedBones().size(), 3u); // head, jaw, head top; not the hand
    khy::FirstPersonBody plain;
    EXPECT_TRUE(plain.attach(body("head")));
    khy::FirstPersonBody none;
    EXPECT_FALSE(none.attach(body("skull")));
    khy::FirstPersonBody overhead;
    EXPECT_FALSE(overhead.attach(body("overhead"))); // "head" only as a whole word
}

TEST(FirstPersonBody, FoldsTheHeadIntoTheNeckOnlyWhenAsked) {
    khy::FirstPersonBody fp;
    fp.settings.headScale = 0.0f;
    fp.settings.foldNeck = false;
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
    khy::FirstPersonBody fp;
    ASSERT_TRUE(fp.attach(body()));
    auto bones = pose();
    fp.modify(bones, true);
    const glm::vec3 feet(10, 0, 5);
    const glm::mat4 model = glm::translate(glm::mat4(1.0f), feet);
    const glm::vec3 level = fp.eye(model, feet, 0.0f, 0.0f, 0.016f);
    EXPECT_NEAR(level.y, 1.6f + fp.settings.up, 1e-4f);
    EXPECT_NEAR(level.z, 5.0f - fp.settings.forward, 1e-4f); // yaw 0 looks along -Z
    // Looking straight down, the eyes lean out over the chest; to -54 degrees not yet.
    const glm::vec3 down = fp.eye(model, feet, 0.0f, -90.0f, 0.016f);
    EXPECT_NEAR(down.z, 5.0f - fp.settings.forward - fp.settings.lookDownForward, 1e-4f);
    EXPECT_NEAR(fp.eye(model, feet, 0.0f, -54.0f, 0.016f).z, level.z, 1e-4f);
    const float at70 = fp.eye(model, feet, 0.0f, -70.0f, 0.016f).z;
    EXPECT_LT(at70, level.z - 0.02f);
    EXPECT_GT(at70, down.z + 0.02f);
}

TEST(FirstPersonBody, GimbalSmoothsTheStepBob) {
    khy::FirstPersonBody fp;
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

TEST(FirstPersonBody, SwayFollowZeroHoldsTheEyesOverTheFeetWhileTheHeadSways) {
    // The idle sways the head 3 cm side to side: by default the eyes go with it; with swayFollow 0 (the gimbal) they
    // stay put, and the look alone turns the view.
    auto sway = [](khy::FirstPersonBody& fp) {
        const glm::vec3 feet(0.0f);
        const glm::mat4 model(1.0f);
        float lo = 1e9f, hi = -1e9f;
        for (int f = 0; f < 240; ++f) {
            auto b = pose(1.6f);
            const glm::mat4 side = glm::translate(glm::mat4(1.0f), { 0.03f * std::sin(float(f) * 0.05f), 0, 0 });
            for (int k = 2; k < 7; ++k) b[size_t(k)] = side * b[size_t(k)];
            fp.modify(b, true);
            const float x = fp.eye(model, feet, 0, 0, 1.0f / 60.0f).x;
            lo = std::min(lo, x);
            hi = std::max(hi, x);
        }
        return hi - lo;
    };
    khy::FirstPersonBody drawn, gimbal;
    ASSERT_TRUE(drawn.attach(body()));
    ASSERT_TRUE(gimbal.attach(body()));
    gimbal.settings.swayFollow = 0.0f;
    EXPECT_GT(sway(drawn), 0.05f);
    EXPECT_LT(sway(gimbal), 0.001f);
}

TEST(FirstPersonBody, RigUsesTheEyesAndGivesTheNearPlaneBack) {
    khy::CameraRig rig;
    rig.mode = khy::CameraRig::Mode::FirstPerson;
    rig.pitch = 0.0f;
    khy::Camera cam;
    cam.nearPlane = 0.1f;
    auto none = [](const glm::vec3&, const glm::vec3&, float d) { return d; };
    rig.eyePoint = glm::vec3(1, 1.7f, 2);
    rig.update(0.016f, glm::vec3(1, 0, 2), none, cam);
    EXPECT_NEAR(glm::length(cam.position - glm::vec3(1, 1.7f, 2)), 0.0f, 1e-6f);
    EXPECT_NEAR(cam.nearPlane, rig.firstPersonNear, 1e-6f);
    rig.mode = khy::CameraRig::Mode::ThirdPerson;
    rig.update(0.016f, glm::vec3(1, 0, 2), none, cam);
    EXPECT_NEAR(cam.nearPlane, 0.1f, 1e-6f);
}

// First person at -60 degrees saw no legs: the neck and the collar of a shirt hang on the neck bone, and the eyes
// (ahead of the head) could not move back without ending up inside the collar. foldNeck folds them away too.
TEST(FirstPersonBody, FoldNeckTakesTheNeckAndTheHeadIntoTheChestAndNothingElse) {
    khy::FirstPersonBody fp;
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
    khy::FirstPersonBody old;
    old.settings.headScale = 0.0f;
    ASSERT_TRUE(old.attach(body()));
    auto bones2 = pose();
    old.modify(bones2, true);
    EXPECT_FLOAT_EQ(bones2[2][3].y, 1.5f);
}

namespace {

// The real mannequin (assets/animations/UAL1_Standard.fbx), skinned on the CPU and seen from the eyes: how much
// of the legs and feet the camera sees, and whether the eye is inside the drawn body. Task 229b: at -60 the
// games showed only hands, no body or legs.
struct LookDown {
    float legsSeen = 0.0f; // share of the leg and foot skin facing the eye that is in view and not behind the body
    float feetSeen = 0.0f; // the same for the feet only
    bool inside = false;   // the eye inside the drawn mesh, or nearer to it than the near plane
};

bool rayTri(const glm::vec3& o, const glm::vec3& d, const glm::vec3& a, const glm::vec3& b, const glm::vec3& c, float& t) {
    const glm::vec3 e1 = b - a, e2 = c - a, p = glm::cross(d, e2);
    const float det = glm::dot(e1, p);
    if (std::abs(det) < 1e-9f) return false;
    const float inv = 1.0f / det;
    const glm::vec3 s = o - a;
    const float u = glm::dot(s, p) * inv;
    if (u < 0.0f || u > 1.0f) return false;
    const glm::vec3 q = glm::cross(s, e1);
    const float v = glm::dot(d, q) * inv;
    if (v < 0.0f || u + v > 1.0f) return false;
    t = glm::dot(e2, q) * inv;
    return t > 1e-5f;
}

struct Mannequin {
    khy::ModelData model;

    bool load() {
        const std::string path = std::string(KHY_SOURCE_DIR) + "/assets/animations/UAL1_Standard.fbx";
        if (!std::filesystem::exists(path)) return false;
        model = khy::loadModel(path);
        return !model.bones.empty() && !model.meshes.empty();
    }

    // Model-space bones (Y up, facing -Z) of a clip's frame, or the rest pose when there is no such clip.
    std::vector<glm::mat4> pose(const char* clip, size_t frame) const {
        std::vector<glm::mat4> locals(model.bones.size());
        for (size_t i = 0; i < model.bones.size(); ++i) locals[i] = model.bones[i].localRest;
        for (const auto& a : model.animations)
            if (a.name.ends_with(clip) && !a.frames.empty()) locals = a.frames[std::min(frame, a.frames.size() - 1)];
        std::vector<glm::mat4> world(model.bones.size());
        for (size_t i = 0; i < model.bones.size(); ++i) {
            const int p = model.bones[i].parent;
            world[i] = p >= 0 ? world[size_t(p)] * locals[i] : locals[i];
        }
        return world;
    }

    LookDown look(khy::FirstPersonBody& fp, std::vector<glm::mat4> bones, float pitch, float fovY = 60.0f, float aspect = 16.0f / 9.0f,
                  float nearPlane = 0.03f) const {
        fp.reset();
        fp.modify(bones, true);
        std::vector<glm::mat4> skin(bones.size());
        for (size_t b = 0; b < bones.size(); ++b) skin[b] = bones[b] * model.bones[b].inverseBind;
        std::vector<glm::vec3> tri; // 3 per triangle
        struct Leg { glm::vec3 pos, normal; bool foot; };
        std::vector<Leg> legs;
        for (const auto& mesh : model.meshes) {
            std::vector<glm::vec3> pos(mesh.vertices.size());
            for (size_t v = 0; v < mesh.vertices.size(); ++v) {
                glm::vec3 n;
                khy::skinVertex(mesh.vertices[v], skin, pos[v], n);
                const auto& mv = mesh.vertices[v];
                int top = 0;
                for (int k = 1; k < 4; ++k)
                    if (mv.weights[k] > mv.weights[top]) top = k;
                const std::string& name = model.bones[mv.joints[top]].name;
                const bool foot = name.starts_with("foot") || name.starts_with("ball");
                if ((foot || name.starts_with("thigh") || name.starts_with("calf")) && v % 3 == 0) legs.push_back({ pos[v], n, foot });
            }
            for (uint32_t idx : mesh.indices) tri.push_back(pos[idx]);
        }
        LookDown r;
        const glm::vec3 eye = fp.eye(glm::mat4(1.0f), glm::vec3(0.0f), 0.0f, pitch, 0.0f);
        auto crossings = [&](const glm::vec3& d) {
            int n = 0;
            float t;
            for (size_t i = 0; i + 2 < tri.size(); i += 3) n += rayTri(eye, d, tri[i], tri[i + 1], tri[i + 2], t);
            return n;
        };
        r.inside = crossings({ 0, 1, 0 }) % 2 == 1 && crossings(glm::normalize(glm::vec3(0.3f, 0.2f, -1.0f))) % 2 == 1;
        for (const glm::vec3& p : tri)
            if (glm::length(p - eye) < nearPlane) r.inside = true;
        const float pr = glm::radians(pitch);
        const glm::vec3 fwd(0.0f, std::sin(pr), -std::cos(pr)), right(1.0f, 0.0f, 0.0f), up = glm::cross(right, fwd);
        const float ty = std::tan(glm::radians(fovY) * 0.5f), tx = ty * aspect;
        int seen[2] = { 0, 0 }, all[2] = { 0, 0 };
        for (const Leg& l : legs) {
            const glm::vec3 to = l.pos - eye;
            if (glm::dot(l.normal, -to) <= 0.0f) continue; // the far side of a leg is never seen
            ++all[l.foot];
            const float z = glm::dot(to, fwd);
            if (z < nearPlane || std::abs(glm::dot(to, right)) > z * tx || std::abs(glm::dot(to, up)) > z * ty) continue;
            const float dist = glm::length(to);
            bool hidden = false;
            float t;
            for (size_t i = 0; i + 2 < tri.size() && !hidden; i += 3)
                hidden = rayTri(eye, to / dist, tri[i], tri[i + 1], tri[i + 2], t) && t < dist - 0.03f;
            seen[l.foot] += !hidden;
        }
        r.feetSeen = all[1] ? float(seen[1]) / float(all[1]) : 0.0f;
        r.legsSeen = float(seen[0] + seen[1]) / float(std::max(1, all[0] + all[1]));
        return r;
    }
};

} // namespace

// Task 229b: looking down at -60 showed only the hands (CB MVP13/14, KD M8). Measured on the mannequin standing:
// the forward foot and shin at -60, both feet and the legs past the belly at -70 and -80, and never the inside of
// the body from 0 to -90, standing or walking. A 60 degree view looking down 60 degrees ends straight down, so
// there only the forward foot can show; the legs come in from about -65.
TEST(FirstPersonBody, LookingDownShowsTheLegsAndFeetIfInstalled) {
    Mannequin man;
    if (!man.load()) GTEST_SKIP() << "assets/animations/UAL1_Standard.fbx not installed";
    khy::FirstPersonBody fp;
    ASSERT_TRUE(fp.attach(man.model));
    const auto idle = man.pose("Idle_Loop", 0);
    const LookDown at60 = man.look(fp, idle, -60.0f), at70 = man.look(fp, idle, -70.0f), at80 = man.look(fp, idle, -80.0f);
    printf("seen at -60 legs %.2f feet %.2f, -70 legs %.2f feet %.2f, -80 legs %.2f feet %.2f\n", double(at60.legsSeen), double(at60.feetSeen),
           double(at70.legsSeen), double(at70.feetSeen), double(at80.legsSeen), double(at80.feetSeen));
    EXPECT_GE(at60.feetSeen, 0.20f) << "the forward foot at the view's lower edge (a 60 degree view ends straight down)";
    EXPECT_GE(at70.feetSeen, 0.30f);
    EXPECT_GE(at70.legsSeen, 0.15f);
    EXPECT_GE(at80.feetSeen, 0.38f);
    EXPECT_GE(at80.legsSeen, 0.27f);
    khy::FirstPersonBody old;
    old.settings.forward = 0.10f;
    old.settings.lookDownForward = 0.06f;
    old.settings.foldNeck = false;
    ASSERT_TRUE(old.attach(man.model));
    EXPECT_GT(at80.legsSeen, man.look(old, idle, -80.0f).legsSeen + 0.05f) << "better than before at -80";
    for (const char* clip : { "Idle_Loop", "Walk_Loop", "Jog_Fwd_Loop" })
        for (size_t f : { size_t(0), size_t(8), size_t(16) })
            for (int pStep = 0; -float(pStep) * 10.0f >= -90.0f; ++pStep) {
                const float p = -float(pStep) * 10.0f;
                EXPECT_FALSE(man.look(fp, man.pose(clip, f), p).inside) << clip << " frame " << f << " pitch " << p;
            }
}
