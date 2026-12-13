// Task 175b: a weapon held like a sword (khy::weaponGrip), never through the floor
// (khy::liftHeldOffFloor), and Unity pack models by name (khy::findUnityModel).
//
// The 175 PC run: the sparring partner's sword hung from its wrist bone by the model's origin, so
// at rest (the arm down) the blade stood straight down through the floor. Held in the palm the
// blade points out past the thumb, and the floor guard turns it up about the handle when a pose
// would still put an end under the feet (lying after a knockdown).
#include "TestEnv.h"
#include "khy/AnimRig.h"
#include "khy/Animator.h"
#include "khy/Equipment.h"
#include "khy/ModelShape.h"
#include "khy/ModelAsset.h"
#include "khy/ScriptCombat.h"
#include "khy/UnityModelFind.h"

#include <gtest/gtest.h>

#include <algorithm>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <functional>
#include <initializer_list>
#include <string>
#include <utility>
#include <vector>

namespace {

namespace fs = std::filesystem;
using khy::ModelData;

const ModelData& ual() {
    static const ModelData m = [] {
        const fs::path p = fs::path(KHY_SOURCE_DIR) / "assets/animations/UAL1_Standard.fbx";
        return fs::exists(p) ? khy::loadModel(p.string()) : ModelData{};
    }();
    return m;
}

#define NEED_UAL()                                                            \
    if (ual().bones.empty() || ual().meshes.empty()) GTEST_SKIP() << "assets/animations/UAL1_Standard.fbx missing"

int bone(const ModelData& m, const char* name) {
    for (size_t i = 0; i < m.bones.size(); ++i)
        if (m.bones[i].name == name || m.bones[i].name.ends_with(std::string(":") + name)) return static_cast<int>(i);
    return -1;
}

// A one-handed sword standing up in its file, as Synty's are: a 17 cm handle with its pommel at
// y = 0, a 20 cm crossguard, a 68 cm blade: 0.85 m in all.
ModelData sword() {
    ModelData m;
    khy::ModelMesh mesh;
    auto box = [&mesh](glm::vec3 lo, glm::vec3 hi) {
        for (int i = 0; i < 8; ++i) {
            khy::ModelVertex v;
            v.position = glm::vec3(i & 1 ? hi.x : lo.x, i & 2 ? hi.y : lo.y, i & 4 ? hi.z : lo.z);
            mesh.vertices.push_back(v);
        }
    };
    box({ -0.015f, 0.0f, -0.015f }, { 0.015f, 0.17f, 0.015f });   // handle
    box({ -0.1f, 0.17f, -0.015f }, { 0.1f, 0.2f, 0.015f });       // crossguard
    box({ -0.025f, 0.2f, -0.004f }, { 0.025f, 0.85f, 0.004f });   // blade
    for (uint32_t i = 0; i < mesh.vertices.size(); ++i) mesh.indices.push_back(i);
    m.meshes.push_back(std::move(mesh));
    m.boundsMin = glm::vec3(-0.1f, 0.0f, -0.015f);
    m.boundsMax = glm::vec3(0.1f, 0.85f, 0.015f);
    return m;
}

struct Ends {
    float tip, pommel;
};
Ends endsOf(const glm::mat4& held, const khy::WeaponGrip& g) {
    const glm::vec3 p(held * glm::vec4(g.handle, 1.0f));
    const glm::vec3 d = glm::normalize(glm::mat3(held) * g.along);
    return { (p + d * g.toTip).y, (p - d * g.toEnd).y };
}

} // namespace

TEST(WeaponGrip, TheHandleIsInThePalmAndTheBladePastTheThumb) {
    NEED_UAL();
    const int hand = bone(ual(), "hand_r");
    ASSERT_GE(hand, 0);
    const ModelData s = sword();
    const khy::WeaponGrip g = khy::weaponGrip(ual(), hand, false, s, 0.12f);
    ASSERT_TRUE(g.palm) << "the mannequin's palm is measured (khy::Equipment)";
    EXPECT_NEAR(g.toTip + g.toEnd, 0.85f, 0.01f);
    EXPECT_NEAR(g.handle.y, 0.12f * 0.85f, 0.01f);
    // In the rest pose: the handle within a hand's width of the wrist, the blade toward the thumb.
    const khy::AnimationSet set(ual());
    const std::vector<glm::mat4> w = khy::poseToModel(ual(), set.restPose());
    const glm::mat4 held = w[static_cast<size_t>(hand)] * g.inBone;
    const glm::vec3 handle(held * glm::vec4(g.handle, 1.0f)), wrist(w[static_cast<size_t>(hand)][3]);
    EXPECT_LT(glm::length(handle - wrist), 0.14f);
    const khy::HandRig h = khy::makeHandRig(ual(), false);
    ASSERT_GE(h.thumb[0], 0);
    glm::mat3 r(w[static_cast<size_t>(hand)]);
    for (int k = 0; k < 3; ++k) r[k] = glm::normalize(r[k]);
    const glm::vec3 thumbSide = glm::normalize(r * h.thumbSide);
    const glm::vec3 blade = glm::normalize(glm::mat3(held) * g.along);
    EXPECT_GT(glm::dot(blade, thumbSide), 0.6f) << "the blade comes out of the fist on the thumb's side";
    // The left hand holds it the same way, mirrored.
    const int handL = bone(ual(), "hand_l");
    const khy::WeaponGrip gl = khy::weaponGrip(ual(), handL, true, s, 0.12f);
    EXPECT_TRUE(gl.palm);
    const glm::mat4 heldL = w[static_cast<size_t>(handL)] * gl.inBone;
    EXPECT_LT(glm::length(glm::vec3(heldL * glm::vec4(gl.handle, 1.0f)) - glm::vec3(w[static_cast<size_t>(handL)][3])), 0.14f);
    EXPECT_LT(glm::vec3(heldL * glm::vec4(gl.handle, 1.0f)).x * handle.x, 0.0f) << "on the other side of the body";
}

TEST(WeaponGrip, AtRestStandingOrLyingNeitherEndGoesThroughTheFloor) {
    NEED_UAL();
    const khy::AnimationSet set(ual());
    const int hand = bone(ual(), "hand_r");
    const ModelData s = sword();
    const khy::WeaponGrip g = khy::weaponGrip(ual(), hand, false, s, 0.12f);
    // The old way (175): the model's origin on the wrist bone, its +Y out of the bone.
    khy::WeaponGrip old;
    old.toTip = 0.85f;
    int oldUnder = 0, lifted = 0, frames = 0;
    float worst = 1e9f;
    for (const char* name : { "Idle_Loop", "Sword_Idle", "Walk_Loop", "Death01" }) {
        const int clip = set.find(name);
        ASSERT_GE(clip, 0) << name;
        khy::Pose p;
        for (int i = 0; i <= 30; ++i) {
            const float t = set.duration(clip) * static_cast<float>(i) / 30.0f;
            set.sample(clip, t, false, p);
            const std::vector<glm::mat4> w = khy::poseToModel(ual(), p);
            const glm::mat4 bone = w[static_cast<size_t>(hand)];
            if (glm::vec3(bone[3]).y <= khy::kHeldFloorClearance) continue; // the hand itself on the floor (lying)
            ++frames;
            if (endsOf(bone, old).tip < 0.0f) ++oldUnder;
            glm::mat4 held = bone * g.inBone;
            if (khy::liftHeldOffFloor(held, g, khy::kHeldFloorClearance, glm::vec3(0, 0, 1))) ++lifted;
            const Ends e = endsOf(held, g);
            worst = std::min({ worst, e.tip, e.pommel });
            EXPECT_GE(e.tip, khy::kHeldFloorClearance - 1e-3f) << name << " at " << t << " s";
            EXPECT_GE(e.pommel, khy::kHeldFloorClearance - 1e-3f) << name << " at " << t << " s";
        }
    }
    EXPECT_GT(frames, 60);
    // The bug as it was: hung from the bone, the blade went under the floor in some of these poses.
    EXPECT_GT(oldUnder, 0) << "the 175 grip put the tip under the floor (" << oldUnder << " of " << frames << " frames)";
    RecordProperty("old_frames_under_floor", oldUnder);
    RecordProperty("frames_lifted", lifted);
    RecordProperty("lowest_end_cm", static_cast<int>(worst * 100.0f));
}

TEST(WeaponGrip, TheFloorGuardKeepsTheHeadingAndOnlyTurnsAsFarAsItMust) {
    khy::WeaponGrip g;
    g.toTip = 0.75f;
    g.toEnd = 0.1f;
    // Handle 0.5 m up, the blade straight down and a little forward: tip at about -0.25 m.
    const glm::vec3 down = glm::normalize(glm::vec3(0.0f, -1.0f, 0.2f));
    const glm::vec3 x = glm::normalize(glm::cross(down, glm::vec3(1, 0, 0)));
    glm::mat4 held(glm::vec4(x, 0), glm::vec4(down, 0), glm::vec4(glm::cross(x, down), 0), glm::vec4(0, 0.5f, 0, 1));
    ASSERT_TRUE(khy::liftHeldOffFloor(held, g, 0.02f, glm::vec3(0, 0, 1)));
    const Ends e = endsOf(held, g);
    EXPECT_NEAR(e.tip, 0.02f, 1e-3f) << "lifted just to the floor, not further";
    const glm::vec3 d = glm::normalize(glm::mat3(held) * g.along);
    EXPECT_GT(d.z, 0.0f) << "still pointing forward";
    EXPECT_NEAR(d.x, 0.0f, 1e-4f);
    EXPECT_NEAR(glm::vec3(held[3]).y, 0.5f, 1e-4f) << "turned about the handle";
    // Already clear: left alone.
    glm::mat4 up(1.0f);
    up[3] = glm::vec4(0, 1.0f, 0, 1);
    EXPECT_FALSE(khy::liftHeldOffFloor(up, g, 0.02f, glm::vec3(0, 0, 1)));
}

TEST(UnityModelFind, APackModelByItsNameInAnyFolder) {
    const fs::path root = khy_test::tempRoot() / "khy_unity_find_test";
    fs::remove_all(root);
    const fs::path pack = root / "Polytope Studio - Low Poly Medieval Weapons";
    fs::create_directories(pack / "Assets/Polytope Studio/Lowpoly_Weapons/Models");
    fs::create_directories(pack / "Assets/Polytope Studio/Lowpoly_Weapons/Textures");
    fs::create_directories(pack / "Assets/Demo");
    for (const char* f : { "Assets/Polytope Studio/Lowpoly_Weapons/Models/PT_Longsword_01.fbx", "Assets/Polytope Studio/Lowpoly_Weapons/Models/PT_Sword_01.fbx",
                           "Assets/Polytope Studio/Lowpoly_Weapons/Models/PT_Sword_02.fbx", "Assets/Demo/PT_Sword_01.obj",
                           "Assets/Polytope Studio/Lowpoly_Weapons/Textures/PT_Weapons.png" })
        std::ofstream(pack / f) << "x";
    std::ofstream(pack / "Assets/Polytope Studio/Lowpoly_Weapons/Models/PT_Sword_01.fbx.meta") << "ModelImporter:\n  meshes:\n    globalScale: 0.01\n";
    std::ofstream(pack / "khy-materials.json") << R"({"byName": {"PT_Weapons_Mat": "Assets/Polytope Studio/Lowpoly_Weapons/Textures/PT_Weapons.png", "Gone": "Assets/none.png"}})";
    khy::UnityModelRef ref;
    std::string why;
    ASSERT_TRUE(khy::findUnityModel(root, "Low Poly Medieval Weapons/PT_Sword", ref, &why)) << why;
    EXPECT_EQ(ref.file.filename().string(), "PT_Sword_01.fbx") << "the lowest number, the .fbx before the demo's .obj";
    EXPECT_FLOAT_EQ(ref.scale, 0.01f);
    ASSERT_EQ(ref.textureDirs.size(), 1u);
    ASSERT_EQ(ref.textureByMaterial.count("PT_Weapons_Mat"), 1u);
    EXPECT_EQ(ref.textureByMaterial.count("Gone"), 0u) << "a texture that isn't there is left out";
    ASSERT_TRUE(khy::findUnityModel(root, "low_poly_medieval_weapons/PT_Longsword", ref, &why)) << why;
    EXPECT_EQ(ref.file.filename().string(), "PT_Longsword_01.fbx");
    EXPECT_FLOAT_EQ(ref.scale, 1.0f);
    // "Sword" never finds the longsword; a missing model or pack says which.
    EXPECT_FALSE(khy::findUnityModel(root, "Low Poly Medieval Weapons/Sword", ref, &why));
    EXPECT_NE(why.find("no model 'Sword'"), std::string::npos) << why;
    EXPECT_FALSE(khy::findUnityModel(root, "Low Poly Animals/PT_Sword", ref, &why));
    EXPECT_NE(why.find("no Unity pack"), std::string::npos) << why;
    EXPECT_FALSE(khy::findUnityModel(root / "nowhere", "Low Poly Medieval Weapons/PT_Sword", ref, &why));
    EXPECT_NE(why.find("unpack_unitypackage.py"), std::string::npos) << why;
    fs::remove_all(root);
}

// Task 202 (PC batch 28): Polytope's meshes are PT_Sword_01_a, _b, _c (variant letters), and the finder
// only took digits after the name, so the Synty sword stood in. The first variant is the default.
TEST(UnityModelFind, AVariantLetterAfterTheNameIsFound) {
    const fs::path root = khy_test::tempRoot() / "khy_unity_variant_test";
    fs::remove_all(root);
    const fs::path models = root / "Low Poly Medieval Weapons" / "Assets/Polytope Studio/Lowpoly_Weapons/Models";
    fs::create_directories(models);
    for (const char* f : { "PT_Sword_01_c.fbx", "PT_Sword_01_a.fbx", "PT_Sword_01_b.fbx", "PT_Longsword_01_a.fbx", "PT_Shield_02 b.fbx", "PT_Swords.fbx" })
        std::ofstream(models / f) << "x";
    khy::UnityModelRef ref;
    std::string why;
    ASSERT_TRUE(khy::findUnityModel(root, "Low Poly Medieval Weapons/PT_Sword", ref, &why)) << why;
    EXPECT_EQ(ref.file.filename().string(), "PT_Sword_01_a.fbx") << "the first variant";
    ASSERT_TRUE(khy::findUnityModel(root, "Low Poly Medieval Weapons/PT_Sword_01_b", ref, &why)) << why;
    EXPECT_EQ(ref.file.filename().string(), "PT_Sword_01_b.fbx") << "a variant asked for by name";
    ASSERT_TRUE(khy::findUnityModel(root, "Low Poly Medieval Weapons/PT_Longsword", ref, &why)) << why;
    EXPECT_EQ(ref.file.filename().string(), "PT_Longsword_01_a.fbx");
    ASSERT_TRUE(khy::findUnityModel(root, "Low Poly Medieval Weapons/PT_Shield", ref, &why)) << why;
    EXPECT_EQ(ref.file.filename().string(), "PT_Shield_02 b.fbx");
    // A letter glued on is another word, not a variant: "PT_Swords" is never PT_Sword.
    std::ofstream(models / "PT_Mace_01_a.fbx") << "x";
    fs::remove(models / "PT_Sword_01_a.fbx");
    fs::remove(models / "PT_Sword_01_b.fbx");
    fs::remove(models / "PT_Sword_01_c.fbx");
    EXPECT_FALSE(khy::findUnityModel(root, "Low Poly Medieval Weapons/PT_Sword", ref, &why)) << ref.file;
    fs::remove_all(root);
}

// Task 175b: a swing's strike (khy::boneStrikeAt) is where the sword hand is out in front of the
// chest (khy::modelForward), not the wind-up before it or the follow-through after: timing the clip by
// it puts the blade in the target while combat tests the hit. (The fastest moment alone was beside
// the hip, past the target, in Sword_Attack.)
TEST(WeaponGrip, ASwingsStrikeIsWithTheHandOutInFront) {
    NEED_UAL();
    const khy::AnimationSet set(ual());
    const int hand = bone(ual(), "hand_r");
    int clips = 0;
    for (const char* name : { "Sword_Regular_A", "Sword_Regular_B", "Sword_Regular_C", "Sword_Attack" }) {
        const int clip = set.find(name);
        if (clip < 0) continue;
        ++clips;
        const glm::vec3 fwd = khy::modelForward(ual());
        for (const int under : { -1, bone(ual(), "pelvis") }) { // the whole body; the arms' layer on the hips
            const float at = khy::boneStrikeAt(set, ual(), hand, clip, under);
            ASSERT_GT(at, 0.0f) << name;
            khy::Pose p;
            set.sample(clip, 0.0f, false, p);
            const glm::vec3 start(khy::poseToModel(ual(), p)[static_cast<size_t>(hand)][3]);
            set.sample(clip, at, false, p);
            const glm::vec3 h(khy::poseToModel(ual(), p)[static_cast<size_t>(hand)][3]);
            EXPECT_GT(glm::dot(h - start, fwd), 0.1f) << name << ": the hand reaches out past its stance";
            EXPECT_GT(h.y, 0.6f) << name << ": not the follow-through down by the foot";
        }
    }
    EXPECT_GT(clips, 0);
    // Not moving: no strike. The rate helper keeps a clip from crawling or blurring.
    EXPECT_LT(khy::boneStrikeAt(set, ual(), hand, -1), 0.0f); // no such clip
    EXPECT_FLOAT_EQ(khy::rateToReachAt(0.38f, 0.25f, 1.0f), 1.52f);
    EXPECT_FLOAT_EQ(khy::rateToReachAt(0.38f, 0.0f, 1.0f), 1.0f);
    EXPECT_FLOAT_EQ(khy::rateToReachAt(3.0f, 0.1f, 1.0f), 3.0f);
}

// Task 202b (Kees: the swords are held upside down, not by the handle). Polytope's swords stand on
// their point in the file; the grip took "12% of the way up" from the bottom, so the hand closed on
// the blade near the point. The hand now finds the hilt by the cross guard (khy::modelHandleEnd).
namespace {

ModelData moved(const ModelData& in, const std::function<glm::vec3(glm::vec3)>& f) {
    ModelData m = in;
    m.boundsMin = glm::vec3(1e9f);
    m.boundsMax = glm::vec3(-1e9f);
    for (khy::ModelMesh& mesh : m.meshes)
        for (khy::ModelVertex& v : mesh.vertices) {
            v.position = f(v.position);
            m.boundsMin = glm::min(m.boundsMin, v.position);
            m.boundsMax = glm::max(m.boundsMax, v.position);
        }
    return m;
}

ModelData boxes(std::initializer_list<std::pair<glm::vec3, glm::vec3>> list) {
    ModelData m;
    khy::ModelMesh mesh;
    for (const auto& [lo, hi] : list) {
        const auto base = static_cast<uint32_t>(mesh.vertices.size());
        for (int i = 0; i < 8; ++i) {
            khy::ModelVertex v;
            v.position = glm::vec3(i & 1 ? hi.x : lo.x, i & 2 ? hi.y : lo.y, i & 4 ? hi.z : lo.z);
            mesh.vertices.push_back(v);
        }
        // The twelve edges as thin triangles are enough for the shape's slices.
        const uint32_t q[6][4] = { { 0, 2, 6, 4 }, { 1, 5, 7, 3 }, { 0, 4, 5, 1 }, { 2, 3, 7, 6 }, { 0, 1, 3, 2 }, { 4, 6, 7, 5 } };
        for (const auto& f : q)
            for (const uint32_t k : { f[0], f[1], f[2], f[0], f[2], f[3] }) mesh.indices.push_back(base + k);
    }
    m.meshes.push_back(std::move(mesh));
    m = moved(m, [](glm::vec3 p) { return p; });
    return m;
}

} // namespace

TEST(WeaponGrip, TheHandleEndIsFoundByTheCrossGuardOrTheHead) {
    const ModelData up = sword();
    EXPECT_EQ(khy::modelHandleEnd(up, 1), -1) << "pommel at y = 0: the hilt is the low end";
    const ModelData onPoint = moved(up, [](glm::vec3 p) { return glm::vec3(p.x, 0.85f - p.y, p.z); });
    EXPECT_EQ(khy::modelHandleEnd(onPoint, 1), 1) << "standing on its point: the hilt is the high end";
    // A hammer: a 50 cm shaft, a 16 cm head at the top. Upside down, the hand goes to the other end.
    const ModelData hammer = boxes({ { { -0.015f, 0.0f, -0.015f }, { 0.015f, 0.5f, 0.015f } }, { { -0.08f, 0.45f, -0.03f }, { 0.08f, 0.55f, 0.03f } } });
    EXPECT_EQ(khy::modelHandleEnd(hammer, 1), -1);
    const ModelData onHead = moved(hammer, [](glm::vec3 p) { return glm::vec3(p.x, 0.55f - p.y, p.z); });
    EXPECT_EQ(khy::modelHandleEnd(onHead, 1), 1);
    // A plain stick says nothing: the old rule (the low end, or the thin end lying) stays.
    const ModelData stick = boxes({ { { -0.02f, 0.0f, -0.02f }, { 0.02f, 0.8f, 0.02f } } });
    EXPECT_EQ(khy::modelHandleEnd(stick, 1), 0);
}

TEST(WeaponGrip, ASwordOnItsPointOrLyingIsHeldByTheHiltBladeOut) {
    const ModelData onPoint = moved(sword(), [](glm::vec3 p) { return glm::vec3(p.x, 0.85f - p.y, p.z); });
    const khy::HeldShape s = khy::modelHeldShape(onPoint, 0.12f);
    EXPECT_TRUE(s.turned);
    EXPECT_NEAR(s.up.y, -1.0f, 1e-5f);
    EXPECT_NEAR(s.grip[3].y, 0.85f - 0.12f * 0.85f, 0.01f) << "the hand on the handle, not near the point";
    EXPECT_LT(glm::normalize(glm::vec3(s.grip[1])).y, -0.99f) << "the grip's +Y (toward the blade) points down the file: to the point";
    // Lying along x with its point at +x: the hilt is at -x, the blade along +x.
    const ModelData lying = moved(sword(), [](glm::vec3 p) { return glm::vec3(p.y, -p.x, p.z); });
    const khy::HeldShape l = khy::modelHeldShape(lying, 0.12f);
    EXPECT_TRUE(l.turned);
    EXPECT_NEAR(l.up.x, 1.0f, 1e-5f);
    EXPECT_NEAR(l.grip[3].x, 0.12f * 0.85f, 0.01f);
    // In the hand (the mannequin): the handle in the palm, the blade's length past it.
    if (ual().bones.empty() || ual().meshes.empty()) return;
    const khy::WeaponGrip g = khy::weaponGrip(ual(), bone(ual(), "hand_r"), false, onPoint, 0.12f);
    EXPECT_NEAR(g.handle.y, 0.85f - 0.12f * 0.85f, 0.01f);
    EXPECT_LT(g.along.y, -0.99f);
    EXPECT_NEAR(g.toTip, 0.88f * 0.85f, 0.01f);
}

TEST(WeaponGrip, ThePalmFacesTheBladesFlatSoTheEdgeLeads) {
    // The sword turned a quarter about its length: the blade's flat now faces x.
    const ModelData turned = moved(sword(), [](glm::vec3 p) { return glm::vec3(p.z, p.y, -p.x); });
    const khy::HeldShape s = khy::modelHeldShape(turned, 0.12f);
    const glm::mat4 g = khy::bladeFacedGrip(turned, s.grip);
    EXPECT_GT(std::abs(glm::normalize(glm::vec3(g[2])).x), 0.99f) << "+Z (the palm's facing) across the flat";
    EXPECT_NEAR(glm::normalize(glm::vec3(g[1])).y, 1.0f, 1e-4f) << "still along the length";
    EXPECT_NEAR(glm::length(glm::vec3(g[3]) - glm::vec3(s.grip[3])), 0.0f, 1e-6f) << "the same place on the handle";
    // A round shaft has no flat: left as it was.
    const ModelData stick = boxes({ { { -0.02f, 0.0f, -0.02f }, { 0.02f, 0.8f, 0.02f } } });
    const glm::mat4 sg = khy::modelHeldShape(stick, 0.3f).grip;
    EXPECT_EQ(khy::bladeFacedGrip(stick, sg), sg);
}

// At rest the partner's blade lay across its own body (202 PC video): standing idle it eases into
// a low guard at the hand's side, forward and down.
TEST(WeaponGrip, AtRestTheBladeIsForwardDownAndOutAtTheHandsSide) {
    khy::WeaponGrip g;
    g.toTip = 0.75f;
    g.toEnd = 0.1f;
    // The hand at the right hip (facing +z, the right side is -x), the blade across the body to the left.
    glm::mat4 held(1.0f);
    held[0] = glm::vec4(0, 1, 0, 0);
    held[1] = glm::vec4(1, 0, 0, 0); // +Y (the blade) toward +x: across the front of the body
    held[2] = glm::vec4(0, 0, -1, 0);
    held[3] = glm::vec4(-0.2f, 0.9f, 0.1f, 1);
    const glm::vec3 facing(0, 0, 1);
    glm::mat4 half = held;
    ASSERT_TRUE(khy::restHeld(half, g, facing, false, 0.5f));
    ASSERT_TRUE(khy::restHeld(held, g, facing, false, 1.0f));
    const glm::vec3 d = glm::normalize(glm::mat3(held) * g.along);
    EXPECT_GT(d.z, 0.7f) << "forward";
    EXPECT_LT(d.y, -0.4f) << "down";
    EXPECT_LT(d.x, -0.2f) << "out to the right hand's side, away from the legs";
    EXPECT_NEAR(glm::length(glm::vec3(held[3]) - glm::vec3(-0.2f, 0.9f, 0.1f)), 0.0f, 1e-5f) << "turned about the handle";
    const glm::vec3 dh = glm::normalize(glm::mat3(half) * g.along);
    EXPECT_GT(glm::dot(dh, d), 0.0f);
    EXPECT_LT(glm::dot(dh, d), 0.999f) << "half way is half way";
    // Left-handed: out to the left.
    glm::mat4 left(1.0f);
    left[3] = glm::vec4(0.2f, 0.9f, 0.1f, 1);
    khy::restHeld(left, g, facing, true, 1.0f);
    EXPECT_GT((glm::mat3(left) * g.along).x, 0.2f);
    // Tip above the floor from a hip-high hand.
    EXPECT_GT(0.9f + d.y * g.toTip, khy::kHeldFloorClearance);
}
