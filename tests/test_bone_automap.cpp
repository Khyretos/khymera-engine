#include "khy/BoneAutoMap.h"
#include "khy/ModelAsset.h"

#include <gtest/gtest.h>
#include <glm/gtc/matrix_transform.hpp>
#include <glm/gtc/quaternion.hpp>

#include <algorithm>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <functional>
#include <string>
#include <vector>

using khy::ModelData;

namespace {

glm::mat4 at(float x, float y, float z) { return glm::translate(glm::mat4(1.0f), glm::vec3(x, y, z)); }

struct Rig {
    ModelData model;
    std::vector<std::string> truth; // per bone: the slot it should get ("" = none)
    // Adds a bone named by `name(slot)`; `slot` is what it really is.
    int add(const std::string& slot, int parent, const glm::mat4& local, const std::function<std::string(const std::string&, int)>& name) {
        khy::ModelBone b;
        b.parent = parent;
        b.localRest = local;
        b.name = name(slot, int(model.bones.size()));
        model.bones.push_back(b);
        truth.push_back(slot);
        return int(model.bones.size()) - 1;
    }
};

// A T-pose person facing +Z (left at +X): root, pelvis 0.95 m up, legs, three spine bones, neck, head, arms with or without
// clavicles, a fan of three finger bones on each hand and a "leaf" marker on each foot. `facing` -1 turns it to face -Z.
Rig person(const std::function<std::string(const std::string&, int)>& name, bool clavicles = true, float facing = 1.0f) {
    Rig r;
    const int root = r.add("root", -1, glm::mat4(1.0f), name);
    const int pelvis = r.add("pelvis", root, at(0, 0.95f, 0), name);
    for (float side : { 1.0f, -1.0f }) {
        const std::string s = side > 0 ? "_l" : "_r";
        const float x = 0.09f * side * facing;
        const int thigh = r.add("thigh" + s, pelvis, at(x, -0.05f, 0), name);
        const int calf = r.add("calf" + s, thigh, at(0, -0.44f, 0), name);
        const int foot = r.add("foot" + s, calf, at(0, -0.42f, 0), name);
        const int ball = r.add("ball" + s, foot, at(0, -0.04f, 0.12f * facing), name);
        r.add("", ball, at(0, 0, 0.06f * facing), name); // an end marker
    }
    const int s1 = r.add("spine_01", pelvis, at(0, 0.1f, 0), name);
    const int s2 = r.add("spine_02", s1, at(0, 0.12f, 0), name);
    const int s3 = r.add("spine_03", s2, at(0, 0.14f, 0), name);
    const int neck = r.add("neck_01", s3, at(0, 0.2f, 0), name);
    const int head = r.add("head", neck, at(0, 0.1f, 0), name);
    r.add("", head, at(0, 0.18f, 0), name); // the top of the head
    for (float side : { 1.0f, -1.0f }) {
        const std::string s = side > 0 ? "_l" : "_r";
        const float x = side * facing;
        int parent = s3;
        if (clavicles) parent = r.add("clavicle" + s, s3, at(0.04f * x, 0.17f, 0), name);
        const int upper = r.add("upperarm" + s, parent, at(0.14f * x, clavicles ? 0.0f : 0.17f, 0), name);
        const int lower = r.add("lowerarm" + s, upper, at(0.3f * x, 0, 0), name);
        const int hand = r.add("hand" + s, lower, at(0.26f * x, 0, 0), name);
        for (int f = 0; f < 3; ++f) r.add("", hand, at(0.07f * x, 0, 0.02f * float(f - 1)), name); // fingers
    }
    return r;
}

std::string honest(const std::string& slot, int) { return slot; }
std::string blind(const std::string&, int index) { return "Bone" + std::to_string(index); }

} // namespace

TEST(BoneAutoMap, NamesAloneMapARigWhoseNamesSayWhatTheyAre) {
    const Rig r = person(honest);
    const khy::SlotMap m = khy::autoMapHumanoid(r.model);
    EXPECT_TRUE(m.complete());
    EXPECT_EQ(m.shaped, 0);
    EXPECT_GE(m.named, 20);
}

TEST(BoneAutoMap, TheShapeMapsARigWithNoUsefulNames) {
    const Rig r = person(blind);
    const khy::SlotMap m = khy::autoMapHumanoid(r.model);
    EXPECT_TRUE(m.complete()) << m.missing.size() << " core slots missing";
    EXPECT_EQ(m.named, 0);
    EXPECT_GE(m.shaped, 20);
    // The same slots the names would give, apart from "root", the pelvis' parent, and the end markers and fingers.
    for (size_t i = 0; i < r.truth.size(); ++i) {
        const std::string& want = r.truth[i];
        if (want.empty() || want == "root" || want.rfind("ball", 0) == 0 || want.rfind("spine_0", 0) == 0) continue;
        EXPECT_EQ(m.slotOf[i], want) << "bone " << i;
    }
    EXPECT_GE(m.boneOf("spine_01"), 0);
    EXPECT_EQ(m.byShape[size_t(m.boneOf("hand_l"))], 1);
}

TEST(BoneAutoMap, LeftAndRightFollowWhichWayTheRigFaces) {
    const Rig r = person(blind, true, -1.0f); // faces -Z (UAL's mannequin), its left at -X
    khy::SlotMapOptions o;
    o.forward = glm::vec3(0, 0, -1);
    const khy::SlotMap m = khy::autoMapHumanoid(r.model, {}, o);
    EXPECT_TRUE(m.complete());
    const int l = m.boneOf("hand_l");
    ASSERT_GE(l, 0);
    EXPECT_EQ(r.truth[size_t(l)], "hand_l"); // the bone really on the character's left
    // Told it faces +Z, the same rig comes out mirrored: the other bone is "left".
    const khy::SlotMap wrong = khy::autoMapHumanoid(r.model);
    EXPECT_NE(wrong.boneOf("hand_l"), l);
}

TEST(BoneAutoMap, ArmsWithoutAClavicleStartAtTheUpperArm) {
    const Rig r = person(blind, false);
    const khy::SlotMap m = khy::autoMapHumanoid(r.model);
    EXPECT_TRUE(m.complete());
    EXPECT_EQ(m.boneOf("clavicle_l"), -1);
    const int upper = m.boneOf("upperarm_l");
    ASSERT_GE(upper, 0);
    EXPECT_EQ(r.truth[size_t(upper)], "upperarm_l");
}

TEST(BoneAutoMap, ANamedBoneKeepsItsNameAndTheShapeFillsTheRest) {
    // Only the hands carry their names; everything else is blind.
    const Rig r = person([](const std::string& slot, int index) { return slot.rfind("hand", 0) == 0 ? slot : "Bone" + std::to_string(index); });
    const khy::SlotMap m = khy::autoMapHumanoid(r.model);
    EXPECT_TRUE(m.complete());
    EXPECT_EQ(m.named, 2);
    EXPECT_EQ(m.byShape[size_t(m.boneOf("hand_l"))], 0);
    EXPECT_EQ(m.byShape[size_t(m.boneOf("thigh_l"))], 1);
}

TEST(BoneAutoMap, NamesOnlyDoesNotGuess) {
    const Rig r = person(blind);
    khy::SlotMapOptions o;
    o.namesOnly = true;
    const khy::SlotMap m = khy::autoMapHumanoid(r.model, {}, o);
    EXPECT_FALSE(m.complete());
    EXPECT_EQ(m.shaped, 0);
}

TEST(BoneAutoMap, AFourLeggedRigIsNotMadeIntoAPerson) {
    // A spine along Z with a leg pair at each end and a head: no pelvis with legs down and a spine up.
    ModelData model;
    auto add = [&](const std::string& name, int parent, const glm::mat4& local) {
        khy::ModelBone b;
        b.name = name;
        b.parent = parent;
        b.localRest = local;
        model.bones.push_back(b);
        return int(model.bones.size()) - 1;
    };
    const int root = add("root", -1, at(0, 0.6f, 0));
    const int back = add("b0", root, at(0, 0, -0.4f));
    const int front = add("b1", root, at(0, 0, 0.4f));
    for (int end : { back, front })
        for (float side : { 0.12f, -0.12f }) {
            const int u = add("u", end, at(side, 0, 0));
            const int l = add("l", u, at(0, -0.3f, 0));
            add("f", l, at(0, -0.3f, 0));
        }
    add("head", front, at(0, 0.1f, 0.3f));
    const khy::SlotMap m = khy::autoMapHumanoid(model);
    EXPECT_FALSE(m.complete());
    EXPECT_EQ(m.boneOf("pelvis"), -1);
}

// Real rigs: the bones' names are blanked, so only the shape is left, and the core slots must be the same bones the names give.
namespace {
void expectShapeAgreesWithNames(const char* file) {
    const std::filesystem::path path = std::filesystem::path(KHY_SOURCE_DIR) / file;
    if (!std::filesystem::exists(path)) GTEST_SKIP() << file << " not installed";
    khy::ModelData model = khy::loadModel(path.string());
    if (model.bones.empty()) GTEST_SKIP() << file << " has no skeleton";
    const khy::SlotMap named = khy::autoMapHumanoid(model);
    ASSERT_TRUE(named.complete()) << file << ": the names alone leave " << named.missing.size() << " core slots empty";
    khy::ModelData blind = model;
    for (size_t i = 0; i < blind.bones.size(); ++i) blind.bones[i].name = "B" + std::to_string(i);
    khy::SlotMapOptions o;
    o.forward = khy::modelForward(model); // the facing the names gave (the blind rig cannot tell)
    const khy::SlotMap shaped = khy::autoMapHumanoid(blind, {}, o);
    for (const char* slot : { "pelvis", "head", "thigh_l", "thigh_r", "calf_l", "calf_r", "foot_l", "foot_r", "upperarm_l", "upperarm_r", "lowerarm_l",
                              "lowerarm_r", "hand_l", "hand_r" })
        EXPECT_EQ(shaped.boneOf(slot), named.boneOf(slot)) << file << ": " << slot << " (named: " << model.bones[size_t(std::max(0, named.boneOf(slot)))].name << ")";
}
} // namespace

TEST(BoneAutoMap, TheShapeAgreesWithTheNamesOnUal) { expectShapeAgreesWithNames("assets/animations/UAL1_Standard.fbx"); }
TEST(BoneAutoMap, TheShapeAgreesWithTheNamesOnTheVitruvianBody) { expectShapeAgreesWithNames("assets/bodies/vitruvian_voluptuous.glb"); }

// The rig profile: the slot names as data.
TEST(BoneAutoMap, TheProfileRoundTripsThroughJson) {
    khy::RigProfile p = khy::defaultRigProfile();
    p.name = "mine";
    p.aliases["Hip_Ctrl"] = "pelvis";
    khy::RigProfile back;
    std::string error;
    ASSERT_TRUE(khy::rigProfileFromJson(khy::rigProfileToJson(p), back, &error)) << error;
    EXPECT_EQ(back.name, "mine");
    EXPECT_EQ(back.leg, p.leg);
    EXPECT_EQ(back.core, p.core);
    EXPECT_EQ(back.aliases.at("Hip_Ctrl"), "pelvis");
    EXPECT_FALSE(khy::rigProfileFromJson("not json", back, &error));
    EXPECT_FALSE(error.empty());
    EXPECT_FALSE(khy::rigProfileFromJson(R"({"sides": ["_l"]})", back, &error)); // two sides are needed
    EXPECT_TRUE(khy::rigProfileFromJson("{}", back)); // every key left out keeps the built-in value
    EXPECT_EQ(back.leg, p.leg);
}

TEST(BoneAutoMap, TheShippedProfileIsTheBuiltInOne) {
    const std::filesystem::path path = std::filesystem::path(KHY_SOURCE_DIR) / "assets/rigs/humanoid.json";
    if (!std::filesystem::exists(path)) GTEST_SKIP() << "assets/rigs/humanoid.json missing";
    std::ifstream in(path);
    std::stringstream text;
    text << in.rdbuf();
    khy::RigProfile file;
    std::string error;
    ASSERT_TRUE(khy::rigProfileFromJson(text.str(), file, &error)) << error;
    const khy::RigProfile built = khy::defaultRigProfile();
    EXPECT_EQ(file.pelvis, built.pelvis);
    EXPECT_EQ(file.spine, built.spine);
    EXPECT_EQ(file.neck, built.neck);
    EXPECT_EQ(file.leg, built.leg);
    EXPECT_EQ(file.armWithClavicle, built.armWithClavicle);
    EXPECT_EQ(file.core, built.core);
}

TEST(BoneAutoMap, AProfileWithOtherSlotNamesIsWhatTheShapeStepHandsOut) {
    const Rig r = person(blind);
    khy::RigProfile p;
    p.pelvis = "hips";
    p.leg = { "upleg", "knee", "ankle", "toe" };
    p.sides = { "_L", "_R" };
    p.core = { "hips", "upleg_L", "upleg_R" };
    khy::SlotMapOptions o;
    o.profile = &p;
    const khy::SlotMap m = khy::autoMapHumanoid(r.model, {}, o);
    EXPECT_TRUE(m.complete());
    EXPECT_GE(m.boneOf("hips"), 0);
    const int l = m.boneOf("knee_L");
    ASSERT_GE(l, 0);
    EXPECT_EQ(r.truth[size_t(l)], "calf_l");
    EXPECT_EQ(m.boneOf("thigh_l"), -1); // not the built-in name
}

// A clip made for a named rig plays on a rig whose bones are called nothing useful: the left upper arm turns the same way.
TEST(BoneAutoMap, RetargetBySlotsMovesTheSameBonesWhateverTheyAreCalled) {
    Rig source = person(honest);
    Rig target = person(blind);
    // The target's arms are longer; the source has a one-frame-pair clip turning its left upper arm 40 degrees about Z.
    const int srcArm = [&] { for (size_t i = 0; i < source.truth.size(); ++i) if (source.truth[i] == "upperarm_l") return int(i); return -1; }();
    const int dstArm = [&] { for (size_t i = 0; i < target.truth.size(); ++i) if (target.truth[i] == "upperarm_l") return int(i); return -1; }();
    ASSERT_GE(srcArm, 0);
    ASSERT_GE(dstArm, 0);
    khy::ModelAnimation clip;
    clip.name = "wave";
    clip.sampleRate = 30.0f;
    clip.duration = 1.0f / 30.0f;
    for (int f = 0; f < 2; ++f) {
        std::vector<glm::mat4> frame;
        frame.reserve(source.model.bones.size());
        for (const khy::ModelBone& b : source.model.bones) frame.push_back(b.localRest);
        if (f == 1) frame[size_t(srcArm)] = frame[size_t(srcArm)] * glm::rotate(glm::mat4(1.0f), glm::radians(40.0f), glm::vec3(0, 0, 1));
        clip.frames.push_back(frame);
    }
    source.model.animations.push_back(clip);
    khy::BoneMatch report;
    const std::vector<khy::ModelAnimation> out = khy::retargetBySlots(source.model, target.model, &report);
    ASSERT_EQ(out.size(), 1u);
    EXPECT_GE(report.matched, 18);
    ASSERT_EQ(out[0].frames.size(), 2u);
    ASSERT_EQ(out[0].frames[1].size(), target.model.bones.size());
    // The target's arm moved by about the same turn between the frames.
    const glm::mat4 d = glm::inverse(out[0].frames[0][size_t(dstArm)]) * out[0].frames[1][size_t(dstArm)];
    const glm::quat q = glm::quat_cast(glm::mat3(d));
    EXPECT_NEAR(glm::degrees(2.0f * std::acos(std::min(1.0f, std::abs(q.w)))), 40.0f, 1.0f);
}

// The names step speaks the profile's slot names too: a rig whose bones carry the usual names is mapped onto the profile's own slots,
// and a bone already called one of them is that slot.
TEST(BoneAutoMap, TheNamesStepUsesTheProfilesSlotNames) {
    const Rig r = person(honest);
    khy::RigProfile p;
    p.pelvis = "hips";
    p.leg = { "upleg", "knee", "ankle", "toe" };
    p.sides = { "_L", "_R" };
    p.core = { "hips", "upleg_L", "upleg_R" };
    khy::SlotMapOptions o;
    o.profile = &p;
    o.namesOnly = true;
    const khy::SlotMap m = khy::autoMapHumanoid(r.model, {}, o);
    EXPECT_TRUE(m.complete());
    const int pelvis = m.boneOf("hips");
    ASSERT_GE(pelvis, 0);
    EXPECT_EQ(r.truth[size_t(pelvis)], "pelvis");
    const int knee = m.boneOf("knee_L");
    ASSERT_GE(knee, 0);
    EXPECT_EQ(r.truth[size_t(knee)], "calf_l");
    EXPECT_EQ(m.boneOf("calf_l"), -1);
    // A rig already named in the profile's way.
    const Rig own = person([&](const std::string& slot, int) {
        if (slot == "pelvis") return std::string("hips");
        if (slot == "thigh_l") return std::string("upleg_L");
        if (slot == "thigh_r") return std::string("upleg_R");
        if (slot == "calf_l") return std::string("knee_L");
        return std::string("x") + slot;
    });
    const khy::SlotMap m2 = khy::autoMapHumanoid(own.model, {}, o);
    EXPECT_GE(m2.boneOf("hips"), 0);
    EXPECT_GE(m2.boneOf("upleg_L"), 0);
    EXPECT_GE(m2.boneOf("knee_L"), 0);
}

// Clips still carry over when the profile has its own slot names.
TEST(BoneAutoMap, RetargetBySlotsWorksWithACustomProfile) {
    Rig source = person(honest);
    Rig target = person(blind);
    khy::RigProfile p;
    p.pelvis = "hips";
    p.leg = { "upleg", "knee", "ankle", "toe" };
    p.sides = { "_L", "_R" };
    khy::SlotMapOptions o;
    o.profile = &p;
    khy::ModelAnimation clip;
    clip.name = "still";
    clip.sampleRate = 30.0f;
    clip.duration = 1.0f / 30.0f;
    std::vector<glm::mat4> frame;
    frame.reserve(source.model.bones.size());
    for (const khy::ModelBone& b : source.model.bones) frame.push_back(b.localRest);
    clip.frames = { frame, frame };
    source.model.animations.push_back(clip);
    khy::BoneMatch plain, custom;
    khy::retargetBySlots(source.model, target.model, &plain);
    khy::retargetBySlots(source.model, target.model, &custom, o, o);
    EXPECT_EQ(custom.matched, plain.matched);
    EXPECT_GE(custom.matched, 18);
}
