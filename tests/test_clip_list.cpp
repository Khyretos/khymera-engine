// Animation-only FBX files (clip packs, mocap) and clip lists
// (<file>.khy-clips.json, the frame ranges a Unity pack cuts its takes into).
// The test file is a small ASCII FBX 6.1 written here: the same old format
// as the CMU mocap library in the Unity store packs.
#include "TestEnv.h"
#include "khy/ModelAsset.h"
#include "khy/Text.h"

#include <gtest/gtest.h>

#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <stdexcept>
#include <string>
#include <system_error>
#include <vector>

namespace fs = std::filesystem;

namespace {

void setEnv(const char* name, const std::string& value) {
#if defined(_WIN32)
    _putenv_s(name, value.c_str());
#else
    if (value.empty()) unsetenv(name);
    else setenv(name, value.c_str(), 1);
#endif
}

// A folder of its own per test, with the model cache pointed into it.
struct Scratch {
    fs::path dir;
    std::string oldCache;
    explicit Scratch(const char* name) : dir(khy_test::tempRoot() / name) {
        fs::remove_all(dir);
        fs::create_directories(dir);
        if (const char* v = std::getenv("KHY_MODEL_CACHE")) oldCache = v;
        setEnv("KHY_MODEL_CACHE", (dir / "cache").string());
    }
    ~Scratch() {
        setEnv("KHY_MODEL_CACHE", oldCache);
        std::error_code ec;
        fs::remove_all(dir, ec);
    }
};

void writeText(const fs::path& p, const std::string& text) {
    std::ofstream out(p, std::ios::binary);
    out << text;
}

std::string model(const char* name, const char* type, double y) {
    return std::string("\tModel: \"Model::") + name + "\", \"" + type + "\" {\n\t\tVersion: 232\n\t\tProperties60:  {\n" +
           "\t\t\tProperty: \"Lcl Translation\", \"Lcl Translation\", \"A+\",0," + khy::floatText(y) + ",0\n" +
           "\t\t\tProperty: \"Lcl Rotation\", \"Lcl Rotation\", \"A+\",0,0,0\n" +
           "\t\t\tProperty: \"Lcl Scaling\", \"Lcl Scaling\", \"A+\",1,1,1\n\t\t}\n\t}\n";
}

// No mesh: a root, three limbs, one 2 s take ("Take 001") in which the hip
// slides along x by 0.1 file units per frame at 30 fps.
fs::path writeAnimOnlyFbx(const fs::path& dir, const char* limb = "Limb", bool tusk = false) {
    const int64_t second = 46186158000LL; // FBX time units per second
    std::string keys;
    for (int f = 0; f <= 60; ++f) {
        if (f) keys += ',';
        keys += std::to_string(f * second / 30) + "," + khy::floatText(f * 0.1) + ",L";
    }
    std::string fbx = "; FBX 6.1.0 project file\nFBXHeaderExtension:  {\n\tFBXHeaderVersion: 1003\n\tFBXVersion: 6100\n}\nObjects:  {\n";
    fbx += model("Rig", "Null", 0) + model("hip", limb, 1) + model("spine", limb, 0.2) + model("head", limb, 0.3);
    // A rigid part under the head: one triangle, 10 units above it.
    if (tusk)
        fbx += "\tModel: \"Model::tusk\", \"Mesh\" {\n\t\tVersion: 232\n\t\tProperties60:  {\n"
               "\t\t\tProperty: \"Lcl Translation\", \"Lcl Translation\", \"A+\",0,10,0\n\t\t}\n"
               "\t\tVertices: 0,0,0,1,0,0,0,1,0\n\t\tPolygonVertexIndex: 0,1,-3\n\t}\n";
    fbx += "}\nConnections:  {\n\tConnect: \"OO\", \"Model::Rig\", \"Model::Scene\"\n\tConnect: \"OO\", \"Model::hip\", \"Model::Rig\"\n"
           "\tConnect: \"OO\", \"Model::spine\", \"Model::hip\"\n\tConnect: \"OO\", \"Model::head\", \"Model::spine\"\n";
    if (tusk) fbx += "\tConnect: \"OO\", \"Model::tusk\", \"Model::head\"\n";
    fbx += "}\n";
    fbx += "Takes:  {\n\tCurrent: \"Take 001\"\n\tTake: \"Take 001\" {\n\t\tFileName: \"Take_001.tak\"\n";
    fbx += "\t\tLocalTime: 0," + std::to_string(2 * second) + "\n\t\tReferenceTime: 0," + std::to_string(2 * second) + "\n";
    fbx += "\t\tModel: \"Model::hip\" {\n\t\t\tVersion: 1.1\n\t\t\tChannel: \"Transform\" {\n\t\t\t\tChannel: \"T\" {\n"
           "\t\t\t\t\tChannel: \"X\" {\n\t\t\t\t\t\tDefault: 0\n\t\t\t\t\t\tKeyVer: 4005\n\t\t\t\t\t\tKeyCount: 61\n\t\t\t\t\t\tKey: " +
           keys + "\n\t\t\t\t\t\tColor: 1,1,1\n\t\t\t\t\t}\n\t\t\t\t\tChannel: \"Y\" {\n\t\t\t\t\t\tDefault: 1\n\t\t\t\t\t}\n"
           "\t\t\t\t\tChannel: \"Z\" {\n\t\t\t\t\t\tDefault: 0\n\t\t\t\t\t}\n\t\t\t\t\tLayerType: 1\n\t\t\t\t}\n\t\t\t}\n\t\t}\n\t}\n}\n";
    const fs::path file = dir / "anim_only.fbx";
    writeText(file, fbx);
    return file;
}

khy::ModelLoadOptions clipOptions() {
    khy::ModelLoadOptions o;
    o.allowNoMeshes = true;
    o.clipsInPlace = false; // keep the hip's slide: the tests measure it
    return o;
}

int boneNamed(const khy::ModelData& m, const std::string& name) {
    for (size_t b = 0; b < m.bones.size(); ++b)
        if (m.bones[b].name == name) return static_cast<int>(b);
    return -1;
}

float hipX(const khy::ModelData& m, size_t clip, size_t frame) {
    return m.animations[clip].frames[frame][static_cast<size_t>(boneNamed(m, "hip"))][3].x;
}

} // namespace

TEST(ClipList, AnimationOnlyAsciiFbx61LoadsBonesAndClip) {
    Scratch s("khy_clip_list_anim_only");
    const khy::ModelData m = khy::loadModel(writeAnimOnlyFbx(s.dir).string(), clipOptions());
    EXPECT_TRUE(m.meshes.empty());
    ASSERT_EQ(m.bones.size(), 4u);
    EXPECT_GE(boneNamed(m, "hip"), 0);
    EXPECT_GE(boneNamed(m, "head"), 0);
    ASSERT_EQ(m.animations.size(), 1u);
    EXPECT_EQ(m.animations[0].name, "Take 001");
    EXPECT_NEAR(m.animations[0].duration, 2.0f, 1e-3f);
    // The hip moves: 6 file units (centimeters: 0.06 m) over the take.
    EXPECT_GT(hipX(m, 0, m.animations[0].frames.size() - 1) - hipX(m, 0, 0), 0.05f);
}

// 3ds Max dummies (MalberS' animal clips): no node says it is a bone, so
// every node that holds nothing else is one.
TEST(ClipList, AnimationOnlyFbxOfPlainNodesLoadsBonesAndClip) {
    Scratch s("khy_clip_list_plain_nodes");
    const khy::ModelData m = khy::loadModel(writeAnimOnlyFbx(s.dir, "Null").string(), clipOptions());
    ASSERT_EQ(m.bones.size(), 4u);
    ASSERT_GE(boneNamed(m, "hip"), 0);
    ASSERT_EQ(m.animations.size(), 1u);
    EXPECT_GT(hipX(m, 0, m.animations[0].frames.size() - 1) - hipX(m, 0, 0), 0.05f);
}

// A part that is no skin but hangs under a bone (antlers, tusks) moves with
// that bone: skinned to it wholly, where it was at rest.
TEST(ClipList, ARigidPartUnderABoneFollowsIt) {
    Scratch s("khy_clip_list_rigid_part");
    const khy::ModelData m = khy::loadModel(writeAnimOnlyFbx(s.dir, "Limb", true).string(), clipOptions());
    ASSERT_EQ(m.meshes.size(), 1u);
    const khy::ModelMesh& tusk = m.meshes[0];
    EXPECT_TRUE(tusk.skinned);
    ASSERT_FALSE(tusk.vertices.empty());
    const int head = boneNamed(m, "head");
    ASSERT_GE(head, 0);
    EXPECT_EQ(tusk.vertices[0].joints[0], static_cast<uint32_t>(head));
    EXPECT_FLOAT_EQ(tusk.vertices[0].weights[0], 1.0f);
    auto lowest = [&](const std::vector<glm::mat4>& locals) {
        const std::vector<glm::mat4> skin = khy::computeSkinMatrices(m, locals);
        glm::vec3 lo(1e9f);
        for (const khy::ModelVertex& v : tusk.vertices) {
            glm::vec3 p, n;
            khy::skinVertex(v, skin, p, n);
            lo = glm::min(lo, p);
        }
        return lo;
    };
    std::vector<glm::mat4> rest;
    rest.reserve(m.bones.size());
    for (const khy::ModelBone& b : m.bones) rest.push_back(b.localRest);
    // At rest: where the file put it (head at 1.5 units, tusk 10 above; centimeters).
    EXPECT_NEAR(lowest(rest).y, 0.115f, 1e-4f);
    // The hip slides 0.06 m along x over the take: the tusk goes with it.
    const glm::vec3 first = lowest(m.animations[0].frames.front()), last = lowest(m.animations[0].frames.back());
    EXPECT_NEAR(last.x - first.x, 0.06f, 2e-3f);
}

TEST(ClipList, AnimationOnlyFbxNeedsAllowNoMeshes) {
    Scratch s("khy_clip_list_needs_option");
    EXPECT_THROW(khy::loadModel(writeAnimOnlyFbx(s.dir).string()), std::runtime_error);
}

TEST(ClipList, CutsAndRenamesTakes) {
    Scratch s("khy_clip_list_cuts");
    const fs::path file = writeAnimOnlyFbx(s.dir);
    const khy::ModelData whole = khy::loadModel(file.string(), clipOptions());
    writeText(khy::clipListPath(file.string()),
              R"({"fps": 30, "clips": [{"name": "Start", "take": "Take 001", "first": 0, "last": 30},
                                       {"name": "End", "take": "Take 001", "first": 30, "last": 60}]})");
    const khy::ModelData cut = khy::loadModel(file.string(), clipOptions());
    ASSERT_EQ(cut.animations.size(), 2u);
    EXPECT_EQ(cut.animations[0].name, "Start");
    EXPECT_EQ(cut.animations[1].name, "End");
    EXPECT_NEAR(cut.animations[0].duration, 1.0f, 1e-3f);
    EXPECT_NEAR(cut.animations[1].duration, 1.0f, 1e-3f);
    // "End" starts where the whole take is at frame 30, "Start" ends there.
    EXPECT_NEAR(hipX(cut, 1, 0), hipX(whole, 0, 30), 1e-4f);
    EXPECT_NEAR(hipX(cut, 0, cut.animations[0].frames.size() - 1), hipX(whole, 0, 30), 1e-4f);
    EXPECT_NEAR(hipX(cut, 1, cut.animations[1].frames.size() - 1), hipX(whole, 0, 60), 1e-4f);
}

TEST(ClipList, OneTakeFileUsesItWhateverTheListCallsIt) {
    Scratch s("khy_clip_list_one_take");
    const fs::path file = writeAnimOnlyFbx(s.dir);
    writeText(khy::clipListPath(file.string()), R"({"fps": 30, "clips": [{"name": "Walk", "take": "Walk", "first": 15, "last": 45}]})");
    const khy::ModelData m = khy::loadModel(file.string(), clipOptions());
    ASSERT_EQ(m.animations.size(), 1u);
    EXPECT_EQ(m.animations[0].name, "Walk");
    EXPECT_NEAR(m.animations[0].duration, 1.0f, 1e-3f);
}

TEST(ClipList, OffOrUnreadableLoadsTheTakes) {
    Scratch s("khy_clip_list_off");
    const fs::path file = writeAnimOnlyFbx(s.dir);
    writeText(khy::clipListPath(file.string()), R"({"fps": 30, "clips": [{"name": "Walk", "first": 0, "last": 10}]})");
    khy::ModelLoadOptions off = clipOptions();
    off.clipList = false;
    const khy::ModelData m = khy::loadModel(file.string(), off);
    ASSERT_EQ(m.animations.size(), 1u);
    EXPECT_EQ(m.animations[0].name, "Take 001");

    writeText(khy::clipListPath(file.string()), "not json {");
    const khy::ModelData bad = khy::loadModel(file.string(), clipOptions());
    ASSERT_EQ(bad.animations.size(), 1u);
    EXPECT_EQ(bad.animations[0].name, "Take 001");
}

TEST(ClipList, ChangedListIsNotServedFromTheModelCache) {
    Scratch s("khy_clip_list_cache");
    const fs::path file = writeAnimOnlyFbx(s.dir);
    writeText(khy::clipListPath(file.string()), R"({"fps": 30, "clips": [{"name": "A", "first": 0, "last": 60}]})");
    EXPECT_EQ(khy::loadModel(file.string(), clipOptions()).animations.size(), 1u);
    EXPECT_EQ(khy::loadModel(file.string(), clipOptions()).animations.size(), 1u); // from the cache
    writeText(khy::clipListPath(file.string()),
              R"({"fps": 30, "clips": [{"name": "A", "first": 0, "last": 30}, {"name": "B", "first": 30, "last": 60}]})");
    const khy::ModelData m = khy::loadModel(file.string(), clipOptions());
    ASSERT_EQ(m.animations.size(), 2u);
    EXPECT_EQ(m.animations[1].name, "B");
}
