// Task 137d: a Unity prefab's mesh (SKM_<Animal>_Rig.fbx) driven by the
// clips of another file (SKM_<Animal>_Animations.fbx), as Unity drives it.
// The clip file here is saved mid-walk, as most polyperfect clip files are:
// its Root_M stands 3 m away and its spine is bent, while both files bound
// their skins to the same skeleton. Both files are small ASCII FBX 6.1
// files written here, loaded through the real loader (ufbx).
#include "TestEnv.h"
#include "UnityStore.h"
#include "khy/Text.h"

#include "khy/AnimRig.h"
#include "khy/ModelAsset.h"

#include <gtest/gtest.h>

#include <glm/gtc/matrix_transform.hpp>

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <limits>
#include <string>
#include <system_error>
#include <utility>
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

struct Scratch {
    fs::path dir;
    std::string oldCache;
    explicit Scratch(const char* name) : dir(khy_test::tempRoot() / name) {
        fs::remove_all(dir);
        fs::create_directories(dir);
        if (const char* c = std::getenv("KHY_MODEL_CACHE")) oldCache = c;
        setEnv("KHY_MODEL_CACHE", (dir / "cache").string());
    }
    ~Scratch() {
        setEnv("KHY_MODEL_CACHE", oldCache);
        std::error_code ec;
        fs::remove_all(dir, ec);
    }
};

std::string num(double v) { return khy::floatText(v); }

std::string node(const std::string& name, const char* type, glm::dvec3 t, double rotZ = 0.0) {
    return "\tModel: \"Model::" + name + "\", \"" + type + "\" {\n\t\tVersion: 232\n\t\tProperties60:  {\n" +
           "\t\t\tProperty: \"Lcl Translation\", \"Lcl Translation\", \"A+\"," + num(t.x) + "," + num(t.y) + "," + num(t.z) + "\n" +
           "\t\t\tProperty: \"Lcl Rotation\", \"Lcl Rotation\", \"A+\",0,0," + num(rotZ) + "\n" +
           "\t\t\tProperty: \"Lcl Scaling\", \"Lcl Scaling\", \"A+\",1,1,1\n\t\t}\n\t}\n";
}

// An FBX matrix: 16 numbers, the translation in 12..14 (column major).
// The bone's world place at bind (TransformLink), or with `inverse` the
// mesh in the bone's space at bind (Transform, as Maya and 3ds Max write it).
std::string matrix(glm::dvec3 t, double rotZDegrees = 0.0, bool inverse = false) {
    glm::dmat4 m = glm::rotate(glm::translate(glm::dmat4(1.0), t), glm::radians(rotZDegrees), glm::dvec3(0, 0, 1));
    if (inverse) m = glm::inverse(m);
    std::string out;
    for (int i = 0; i < 16; ++i) out += (i ? "," : "") + num(m[i / 4][i % 4]);
    return out;
}

struct Bone {
    std::string name, parent;
    glm::dvec3 lcl;      // as the file's scene saves it
    double lclRotZ = 0.0;
    glm::dvec3 bind;     // world place at bind time
    double bindRotZ = 0.0;
    double meshDrop = 0.0; // the bone's triangle this far (cm) below its bind place
};

// One file: the skeleton under a "Rig" null, one mesh with a small
// triangle at each bone's bind place skinned wholly to that bone, and,
// if `take`, a 2 s take in which Root_M walks along x and Spine_M bends.
// `headFrom` >= 0: the take also moves Head_M up from that height on its parent (cm) to 2 more.
// `rootStill` >= 0: Root_M doesn't walk, its x keyed at that (cm) the whole take.
// `skin` false: the mesh is a plain one, bound to nothing (task 137e: the
// zebra's clip file has no skin on the prefab's bones).
std::string writeFbx(const fs::path& file, const std::vector<Bone>& bones, bool take, double headFrom = -1.0, double rootStill = -1.0,
                     bool skin = true) {
    std::string fbx = "; FBX 6.1.0 project file\nFBXHeaderExtension:  {\n\tFBXHeaderVersion: 1003\n\tFBXVersion: 6100\n}\nObjects:  {\n";
    fbx += node("Rig", "Null", { 0, 0, 0 });
    for (const Bone& b : bones) fbx += node(b.name, "Limb", b.lcl, b.lclRotZ);
    // The mesh, in bind places (cm), one triangle per bone.
    std::string verts, index;
    for (size_t i = 0; i < bones.size(); ++i) {
        const glm::dvec3 p = bones[i].bind - glm::dvec3(0, bones[i].meshDrop, 0);
        for (const glm::dvec3 d : { glm::dvec3(-10, 0, 0), glm::dvec3(10, 0, 0), glm::dvec3(0, 8, 5) }) {
            verts += (verts.empty() ? "" : ",") + num(p.x + d.x) + "," + num(p.y + d.y) + "," + num(p.z + d.z);
        }
        const size_t v = i * 3;
        index += (index.empty() ? "" : ",") + std::to_string(v) + "," + std::to_string(v + 1) + "," + std::to_string(-static_cast<long>(v + 2) - 1);
    }
    // A neck: one triangle from the spine's top corner to the head's base,
    // so an edge spans two bones (a tear shows as a stretched edge).
    if (bones.size() >= 3) index += ",5,6," + std::to_string(-7 - 1);
    fbx += "\tModel: \"Model::Body\", \"Mesh\" {\n\t\tVersion: 232\n\t\tProperties60:  {\n\t\t}\n\t\tVertices: " + verts +
           "\n\t\tPolygonVertexIndex: " + index + "\n\t}\n";
    if (skin)
        fbx += "\tDeformer: \"Deformer::Skin\", \"Skin\" {\n\t\tVersion: 100\n\t\tMultiLayer: 0\n\t\tType: \"Skin\"\n\t\tProperties60:  {\n\t\t}\n"
               "\t\tLink_DeformAcuracy: 50\n\t}\n";
    for (size_t i = 0; i < bones.size() && skin; ++i) {
        const size_t v = i * 3;
        fbx += "\tDeformer: \"SubDeformer::Cluster " + bones[i].name + "\", \"Cluster\" {\n\t\tVersion: 100\n\t\tMultiLayer: 0\n\t\tType: \"Cluster\"\n"
               "\t\tProperties60:  {\n\t\t}\n\t\tUserData: \"\", \"\"\n\t\tIndexes: " +
               std::to_string(v) + "," + std::to_string(v + 1) + "," + std::to_string(v + 2) + "\n\t\tWeights: 1,1,1\n\t\tTransform: " +
               matrix(bones[i].bind, bones[i].bindRotZ, true) + "\n\t\tTransformLink: " + matrix(bones[i].bind, bones[i].bindRotZ) + "\n\t}\n";
    }
    fbx += "}\nConnections:  {\n\tConnect: \"OO\", \"Model::Rig\", \"Model::Scene\"\n\tConnect: \"OO\", \"Model::Body\", \"Model::Scene\"\n";
    for (const Bone& b : bones) fbx += "\tConnect: \"OO\", \"Model::" + b.name + "\", \"Model::" + b.parent + "\"\n";
    if (skin) fbx += "\tConnect: \"OO\", \"Deformer::Skin\", \"Model::Body\"\n";
    for (const Bone& b : bones) {
        if (!skin) break;
        fbx += "\tConnect: \"OO\", \"SubDeformer::Cluster " + b.name + "\", \"Deformer::Skin\"\n";
        fbx += "\tConnect: \"OO\", \"Model::" + b.name + "\", \"SubDeformer::Cluster " + b.name + "\"\n";
    }
    fbx += "}\n";
    if (take) {
        const int64_t second = 46186158000LL;
        std::string walk, bend;
        for (int f = 0; f <= 60; ++f) {
            const std::string t = std::to_string(f * second / 30);
            walk += (f ? "," : "") + t + "," + num(rootStill >= 0.0 ? rootStill : f * 2.0) + ",L";
            bend += (f ? "," : "") + t + "," + num(f * 0.75) + ",L";
        }
        auto channel = [](const char* name, double value, const std::string& keys) {
            std::string c = std::string("\t\t\t\t\tChannel: \"") + name + "\" {\n\t\t\t\t\t\tDefault: " + num(value) + "\n";
            if (!keys.empty()) c += "\t\t\t\t\t\tKeyVer: 4005\n\t\t\t\t\t\tKeyCount: 61\n\t\t\t\t\t\tKey: " + keys + "\n\t\t\t\t\t\tColor: 1,1,1\n";
            return c + "\t\t\t\t\t}\n";
        };
        fbx += "Takes:  {\n\tCurrent: \"Take 001\"\n\tTake: \"Take 001\" {\n\t\tFileName: \"Take_001.tak\"\n";
        fbx += "\t\tLocalTime: 0," + std::to_string(2 * second) + "\n\t\tReferenceTime: 0," + std::to_string(2 * second) + "\n";
        fbx += "\t\tModel: \"Model::Root_M\" {\n\t\t\tVersion: 1.1\n\t\t\tChannel: \"Transform\" {\n\t\t\t\tChannel: \"T\" {\n" + channel("X", 0, walk) +
               channel("Y", 100, "") + channel("Z", 0, "") + "\t\t\t\t\tLayerType: 1\n\t\t\t\t}\n\t\t\t}\n\t\t}\n";
        fbx += "\t\tModel: \"Model::Spine_M\" {\n\t\t\tVersion: 1.1\n\t\t\tChannel: \"Transform\" {\n\t\t\t\tChannel: \"R\" {\n" + channel("X", 0, "") +
               channel("Y", 0, "") + channel("Z", 0, bend) + "\t\t\t\t\tLayerType: 2\n\t\t\t\t}\n\t\t\t}\n\t\t}\n";
        if (headFrom >= 0.0) {
            std::string lift;
            for (int f = 0; f <= 60; ++f) lift += (f ? "," : "") + std::to_string(f * second / 30) + "," + num(headFrom + f / 30.0) + ",L";
            fbx += "\t\tModel: \"Model::Head_M\" {\n\t\t\tVersion: 1.1\n\t\t\tChannel: \"Transform\" {\n\t\t\t\tChannel: \"T\" {\n" + channel("X", 0, "") +
                   channel("Y", headFrom, lift) + channel("Z", 0, "") + "\t\t\t\t\tLayerType: 1\n\t\t\t\t}\n\t\t\t}\n\t\t}\n";
        }
        fbx += "\t}\n}\n";
    }
    std::ofstream(file, std::ios::binary) << fbx;
    return file.string();
}

// The prefab's skeleton: saved in its bind pose, with an end bone.
std::vector<Bone> rigBones() {
    return { { "Root_M", "Rig", { 0, 100, 0 }, 0, { 0, 100, 0 }, 0 },
             { "Spine_M", "Root_M", { 0, 50, 0 }, 0, { 0, 150, 0 }, 0 },
             { "Head_M", "Spine_M", { 0, 40, 0 }, 0, { 0, 190, 0 }, 0 },
             { "HeadEnd_M", "Head_M", { 0, 20, 0 }, 0, { 0, 210, 0 }, 0 } };
}

// The clip file's: saved mid-walk (Root_M 3 m along, the spine bent 30
// degrees), no end bone, its skin bound to the same skeleton.
std::vector<Bone> clipBones() {
    return { { "Root_M", "Rig", { 300, 100, 0 }, 0, { 0, 100, 0 }, 0 },
             { "Spine_M", "Root_M", { 0, 50, 0 }, 30, { 0, 150, 0 }, 0 },
             { "Head_M", "Spine_M", { 0, 40, 0 }, 0, { 0, 190, 0 }, 0 } };
}

khy::ModelLoadOptions loadOptions() {
    khy::ModelLoadOptions o;
    o.clipsInPlace = false;
    return o;
}

int boneNamed(const khy::ModelData& m, const std::string& name) {
    for (size_t b = 0; b < m.bones.size(); ++b)
        if (m.bones[b].name == name) return static_cast<int>(b);
    return -1;
}

// Every vertex where frame `f` of clip `clip` puts it, skinned as the
// engine skins (bone world * inverse bind).
std::vector<glm::vec3> skinned(const khy::ModelData& m, size_t clip, size_t f) {
    const std::vector<glm::mat4>& locals = m.animations[clip].frames[f];
    std::vector<glm::mat4> world(m.bones.size());
    for (size_t b = 0; b < m.bones.size(); ++b) {
        const int p = m.bones[b].parent;
        world[b] = p >= 0 ? world[static_cast<size_t>(p)] * locals[b] : locals[b];
    }
    std::vector<glm::vec3> out;
    for (const khy::ModelMesh& mesh : m.meshes)
        for (const khy::ModelVertex& v : mesh.vertices) {
            glm::vec4 at(0.0f);
            for (int k = 0; k < 4; ++k)
                if (v.weights[k] > 0.0f) at += v.weights[k] * (world[v.joints[k]] * m.bones[v.joints[k]].inverseBind * glm::vec4(v.position, 1.0f));
            out.push_back(glm::vec3(at));
        }
    return out;
}

float nearest(const std::vector<glm::vec3>& set, glm::vec3 p) {
    float best = std::numeric_limits<float>::max();
    for (const glm::vec3& q : set) best = std::min(best, glm::length(q - p));
    return best;
}

} // namespace

TEST(UnitySkinBind, APrefabMeshTakesClipsFromAFileSavedMidWalk) {
    Scratch s("khy_unity_skin_bind_walk");
    const khy::ModelData rig = khy::loadModel(writeFbx(s.dir / "SKM_Beast_Rig.fbx", rigBones(), false), loadOptions());
    const khy::ModelData clips = khy::loadModel(writeFbx(s.dir / "SKM_Beast_Animations.fbx", clipBones(), true), loadOptions());
    ASSERT_EQ(rig.bones.size(), 5u);   // the Rig null holds them, so it counts too
    ASSERT_EQ(clips.bones.size(), 4u);
    ASSERT_EQ(clips.animations.size(), 1u);
    ASSERT_FALSE(rig.meshes.empty());
    // The saved scenes disagree (what 137b's check refused): Root_M 3 m away.
    const int rootR = boneNamed(rig, "Root_M"), rootC = boneNamed(clips, "Root_M");
    ASSERT_GE(rootR, 0);
    ASSERT_GE(rootC, 0);
    EXPECT_GT(glm::length(glm::vec3(rig.bones[static_cast<size_t>(rootR)].localRest[3]) - glm::vec3(clips.bones[static_cast<size_t>(rootC)].localRest[3])), 2.5f);

    std::string why, note;
    EXPECT_TRUE(khy_unity::clipsFitMesh(rig, clips, &why, &note)) << why;
    EXPECT_TRUE(why.empty());
    EXPECT_NE(note.find("HeadEnd_M"), std::string::npos) << note;
    EXPECT_NE(note.find("another pose"), std::string::npos) << note;

    // Driven by the clips, the prefab's mesh lands where the clip file's
    // own mesh does, frame by frame, and the end bone's triangle rides
    // the head as it did at bind.
    khy::ModelData driven = rig;
    ASSERT_EQ(khy_unity::appendClipsLikeUnity(driven, clips), 1u);
    const khy::ModelData& c = clips;
    const size_t frames = c.animations[0].frames.size();
    ASSERT_GT(frames, 30u);
    const int headEnd = boneNamed(driven, "HeadEnd_M"), head = boneNamed(driven, "Head_M");
    ASSERT_GE(headEnd, 0);
    float bindApart = 0.0f;
    {
        glm::vec3 e(0.0f), h(0.0f);
        float ne = 0.0f, nh = 0.0f;
        for (const khy::ModelMesh& mesh : driven.meshes)
            for (const khy::ModelVertex& v : mesh.vertices) {
                if (static_cast<int>(v.joints[0]) == headEnd) { e += v.position; ne += 1.0f; }
                if (static_cast<int>(v.joints[0]) == head) { h += v.position; nh += 1.0f; }
            }
        ASSERT_GT(ne * nh, 0.0f);
        bindApart = glm::length(e / ne - h / nh);
    }
    for (size_t f : { size_t{ 0 }, frames / 2, frames - 1 }) {
        const std::vector<glm::vec3> mine = skinned(driven, 0, f), theirs = skinned(c, 0, f);
        size_t i = 0, onEnd = 0, onHead = 0;
        glm::vec3 endTip(0.0f), headTip(0.0f);
        for (const khy::ModelMesh& mesh : driven.meshes)
            for (const khy::ModelVertex& v : mesh.vertices) {
                const glm::vec3 p = mine[i++];
                if (static_cast<int>(v.joints[0]) == headEnd) {
                    endTip += p;
                    ++onEnd;
                    continue;
                }
                if (static_cast<int>(v.joints[0]) == head) {
                    headTip += p;
                    ++onHead;
                }
                EXPECT_LT(nearest(theirs, p), 1e-3f) << "frame " << f << " vertex " << i;
            }
        ASSERT_GE(onEnd, 3u);
        ASSERT_GE(onHead, 3u);
        // As far apart as at bind: no tear.
        EXPECT_NEAR(glm::length(endTip / static_cast<float>(onEnd) - headTip / static_cast<float>(onHead)), bindApart, 1e-3f) << "frame " << f;
    }
    // The walk and the bend do happen (the test would pass on a still clip otherwise).
    const std::vector<glm::vec3> first = skinned(driven, 0, 0), last = skinned(driven, 0, frames - 1);
    EXPECT_GT(glm::length(first.back() - last.back()), 0.5f);
}

// Where the clip file's skeleton differs in a channel no clip keys (a
// zebra's tail 22 cm along, an elephant's ear turned 7 degrees), Unity
// keeps the prefab's own value, so the prefab keeps its shape; the keyed
// channels (the walk, the bend) still come from the clip.
TEST(UnitySkinBind, AChannelNoClipKeysKeepsThePrefabsValue) {
    Scratch s("khy_unity_skin_bind_other");
    const khy::ModelData rig = khy::loadModel(writeFbx(s.dir / "SKM_Beast_Rig.fbx", rigBones(), false), loadOptions());
    // A shorter neck: the head 20 cm lower on the spine, in the scene and the bind.
    std::vector<Bone> shorter = clipBones();
    shorter[2].lcl = { 0, 20, 0 };
    shorter[2].bind = { 0, 170, 0 };
    const khy::ModelData a = khy::loadModel(writeFbx(s.dir / "SKM_Short_Animations.fbx", shorter, true), loadOptions());
    std::string why, note;
    EXPECT_TRUE(khy_unity::clipsFitMesh(rig, a, &why, &note)) << why;
    EXPECT_NE(note.find("the binds differ most at 'Head_M' on 'Spine_M': 20.0 cm"), std::string::npos) << note;
    khy::ModelData driven = rig;
    ASSERT_EQ(khy_unity::appendClipsLikeUnity(driven, a), 1u);
    const int spine = boneNamed(driven, "Spine_M"), head = boneNamed(driven, "Head_M"), root = boneNamed(driven, "Root_M");
    ASSERT_GE(spine, 0);
    ASSERT_GE(head, 0);
    const auto& frames = driven.animations[0].frames;
    // The prefab's neck (40 cm), not the clip file's (20 cm).
    EXPECT_NEAR(glm::length(glm::vec3(frames.back()[static_cast<size_t>(head)][3])), 0.40f, 1e-4f);
    // The keyed channels: Root_M walks 1.2 m, the spine bends 45 degrees.
    EXPECT_NEAR(frames.back()[static_cast<size_t>(root)][3].x - frames.front()[static_cast<size_t>(root)][3].x, 1.2f, 1e-3f);
    const glm::vec3 up = glm::mat3(frames.back()[static_cast<size_t>(spine)]) * glm::vec3(0, 1, 0);
    EXPECT_NEAR(glm::degrees(std::acos(std::clamp(up.y, -1.0f, 1.0f))), 45.0f, 0.1f);
    // The old way (each bone where the clip file has it) shortens the neck.
    khy::ModelData old = rig;
    ASSERT_EQ(khy::appendClipsByBoneName(old, a), 1u);
    EXPECT_NEAR(glm::length(glm::vec3(old.animations[0].frames.back()[static_cast<size_t>(head)][3])), 0.20f, 1e-4f);

    // The head bound turned a quarter: drawn (Unity draws it), and the note says so.
    std::vector<Bone> turned = clipBones();
    turned[2].bindRotZ = 90.0;
    const khy::ModelData b = khy::loadModel(writeFbx(s.dir / "SKM_Turned_Animations.fbx", turned, true), loadOptions());
    EXPECT_TRUE(khy_unity::clipsFitMesh(rig, b, &why, &note)) << why;
    EXPECT_NE(note.find("'Head_M' on 'Spine_M': 0.0 cm, 90 degrees"), std::string::npos) << note;
}

// Round 3: a clip file whose skin binds the head 30 cm higher on a longer
// neck (another skeleton, the same mesh: the zebra's neck, the cat's
// spine), with clips that key the head's place. Unity's way (the prefab's
// binds) lifts the prefab's head off its neck; the clip file's own mesh
// stays whole. The demo then rebinds the prefab's skin onto the clip
// file's binds, and it plays as the clip file's own mesh.
TEST(UnitySkinBind, WhenUnitysWayTearsThePrefabTakesTheClipFilesBinds) {
    Scratch s("khy_unity_skin_bind_rebind");
    const khy::ModelData rig = khy::loadModel(writeFbx(s.dir / "SKM_Beast_Rig.fbx", rigBones(), false), loadOptions());
    std::vector<Bone> longer = clipBones();
    longer[2].lcl = { 0, 70, 0 };
    longer[2].bind = { 0, 220, 0 };
    longer[2].meshDrop = 30.0;
    const khy::ModelData clips = khy::loadModel(writeFbx(s.dir / "SKM_Beast_Animations.fbx", longer, true, 70.0), loadOptions());
    std::string why;
    ASSERT_TRUE(khy_unity::clipsFitMesh(rig, clips, &why)) << why;
    const khy_unity::ClipBinding how = khy_unity::chooseClipBinding(rig, clips);
    EXPECT_TRUE(how.sharesGeometry);
    EXPECT_GE(how.geometryApart, 0.0f);
    EXPECT_LT(how.geometryApart, 1e-3f);
    EXPECT_GT(how.unityStretch(), 1.6f);
    EXPECT_LT(how.clipBindStretch(), 1.1f);
    EXPECT_EQ(how.way, khy_unity::ClipWay::ClipBinds) << how.summary();
    EXPECT_TRUE(how.passes);
    khy::ModelData driven = rig;
    khy_unity::adoptClipBinds(driven, clips);
    ASSERT_EQ(khy::appendClipsByBoneName(driven, clips), 1u);
    const size_t last = clips.animations[0].frames.size() - 1;
    const std::vector<glm::vec3> mine = khy_unity::playedVertices(driven, 0, last), theirs = khy_unity::playedVertices(clips, 0, last);
    const int headEnd = boneNamed(driven, "HeadEnd_M");
    size_t i = 0;
    for (const khy::ModelMesh& mesh : driven.meshes)
        for (const khy::ModelVertex& v : mesh.vertices) {
            const glm::vec3 p = mine[i++];
            if (static_cast<int>(v.joints[0]) != headEnd) {
                EXPECT_LT(nearest(theirs, p), 1e-3f) << "vertex " << i;
            }
        }
    EXPECT_LT(khy_unity::playedStretch(driven, 0, last), 1.1f);
    EXPECT_LT(khy_unity::playedApart(driven, clips, 0, last), 1e-3f);
    // And where Unity's way doesn't tear (the clip file saved mid-walk), it stays Unity's way.
    const khy::ModelData walk = khy::loadModel(writeFbx(s.dir / "SKM_Walk_Animations.fbx", clipBones(), true), loadOptions());
    EXPECT_EQ(khy_unity::chooseClipBinding(rig, walk).way, khy_unity::ClipWay::LikeUnity);
}

namespace {
// A beast whose hips branch (the spine and a leg), so "turns only" has
// hips to keep the clip's place on: the prefab's skeleton, and the clip
// file's with a neck `neck` cm long (the prefab's is 40) and no end bone.
std::vector<Bone> branchedRigBones() {
    std::vector<Bone> b = rigBones();
    b.push_back({ "Hip_R", "Root_M", { 20, -10, 0 }, 0, { 20, 90, 0 }, 0 });
    return b;
}
std::vector<Bone> branchedClipBones(double neck) {
    std::vector<Bone> b = clipBones();
    b[2].lcl = { 0, neck, 0 };
    b[2].bind = { 0, 150 + neck, 0 };
    b.push_back({ "Hip_R", "Root_M", { 20, -10, 0 }, 0, { 20, 90, 0 }, 0 });
    return b;
}
khy::ModelLoadOptions clipFileOptions() {
    khy::ModelLoadOptions o = loadOptions();
    o.allowNoMeshes = true; // as the demo loads clip files: bones by node when no skin names them
    return o;
}
} // namespace

// Task 137e, the zebra, the horse, the flamingo and the cat: the clip file
// is another skeleton (here a neck 50 cm longer, its clips keying the head's
// place) and its mesh has no skin on the prefab's bones, so it can't lend
// its binds (round 3 measured "inf% apart" and never tried them; the
// "clip binds x1.00" it printed was only the starting value). Unity's way
// lifts the head off the neck; turns only keeps the prefab's own neck and
// still walks, bends and lifts nothing.
TEST(UnitySkinBind, AClipFileWithNoSkinOnAnotherSkeletonPlaysAsTurns) {
    Scratch s("khy_unity_skin_bind_noskin");
    const khy::ModelData rig = khy::loadModel(writeFbx(s.dir / "SKM_Beast_Rig.fbx", branchedRigBones(), false), loadOptions());
    const khy::ModelData clips =
        khy::loadModel(writeFbx(s.dir / "SKM_Beast_Animations.fbx", branchedClipBones(90.0), true, 90.0, -1.0, false), clipFileOptions());
    ASSERT_EQ(clips.animations.size(), 1u);
    for (const khy::ModelMesh& m : clips.meshes) EXPECT_FALSE(m.skinned);
    std::string why;
    ASSERT_TRUE(khy_unity::clipsFitMesh(rig, clips, &why)) << why;
    size_t shared = 99;
    EXPECT_LT(khy_unity::bindGeometryApart(rig, clips, &shared), 0.0f);
    EXPECT_EQ(shared, 0u);
    const khy_unity::ClipBinding how = khy_unity::chooseClipBinding(rig, clips);
    EXPECT_FALSE(how.sharesGeometry);
    EXPECT_EQ(how.sharedBones, 0u);
    EXPECT_FLOAT_EQ(how.reference, 1.0f); // a plain mesh doesn't stretch
    EXPECT_GT(how.unityStretch(), how.tearLimit) << how.summary();
    EXPECT_LT(how.clipBindStretch(), 0.0f); // not tried
    EXPECT_EQ(how.way, khy_unity::ClipWay::Turns) << how.summary();
    EXPECT_TRUE(how.passes) << how.summary();
    EXPECT_LT(how.stretch[static_cast<size_t>(khy_unity::ClipWay::Turns)], 1.1f) << how.summary();
    const std::string summary = how.summary();
    EXPECT_NE(summary.find("no skin on the prefab's bones"), std::string::npos) << summary;
    EXPECT_EQ(summary.find("inf"), std::string::npos) << summary;

    // Played that way: the hips walk 1.2 m, the spine bends 45 degrees, the
    // head stays on the prefab's 40 cm neck (Unity's way puts it at 90 cm).
    khy::ModelData driven = rig;
    khy_unity::prepareClipWay(how.way, driven, clips);
    ASSERT_EQ(khy_unity::appendClipsTheWay(how.way, driven, clips), 1u);
    const int root = boneNamed(driven, "Root_M"), spine = boneNamed(driven, "Spine_M"), head = boneNamed(driven, "Head_M");
    ASSERT_GE(root, 0);
    ASSERT_GE(spine, 0);
    ASSERT_GE(head, 0);
    const auto& frames = driven.animations[0].frames;
    EXPECT_NEAR(frames.back()[static_cast<size_t>(root)][3].x - frames.front()[static_cast<size_t>(root)][3].x, 1.2f, 1e-3f);
    const glm::vec3 up = glm::mat3(frames.back()[static_cast<size_t>(spine)]) * glm::vec3(0, 1, 0);
    EXPECT_NEAR(glm::degrees(std::acos(std::clamp(up.y, -1.0f, 1.0f))), 45.0f, 0.1f);
    for (const auto& f : frames) EXPECT_NEAR(glm::length(glm::vec3(f[static_cast<size_t>(head)][3])), 0.40f, 1e-4f);
    for (size_t f = 0; f < frames.size(); f += 10) EXPECT_LT(khy_unity::playedStretch(driven, 0, f), 1.1f) << "frame " << f;
    khy::ModelData unity = rig;
    khy_unity::appendClipsLikeUnity(unity, clips);
    EXPECT_GT(glm::length(glm::vec3(unity.animations[0].frames.back()[static_cast<size_t>(head)][3])), 0.85f);
}

// Task 137e, the wolf and the chimpanzee: Unity's way tears nothing but
// plays the prefab off the bones the clip file's own mesh hangs on (here
// the clip file is saved with Root_M 3 m along and a clip holds it there:
// a value that never leaves the saved one reads as unkeyed, so the prefab
// stayed at its own place, the whole body 3 m from where the clip has it).
// Both meshes sit at the same place at bind, so the clip file's binds are
// tried, and they hold.
TEST(UnitySkinBind, APrefabPlayedOffItsBonesTakesTheClipFilesBinds) {
    Scratch s("khy_unity_skin_bind_drift");
    const khy::ModelData rig = khy::loadModel(writeFbx(s.dir / "SKM_Beast_Rig.fbx", rigBones(), false), loadOptions());
    const khy::ModelData clips = khy::loadModel(writeFbx(s.dir / "SKM_Beast_Animations.fbx", clipBones(), true, -1.0, 300.0), loadOptions());
    const khy_unity::ClipBinding how = khy_unity::chooseClipBinding(rig, clips);
    EXPECT_TRUE(how.sharesGeometry);
    const size_t unity = static_cast<size_t>(khy_unity::ClipWay::LikeUnity), binds = static_cast<size_t>(khy_unity::ClipWay::ClipBinds);
    EXPECT_LE(how.stretch[unity], how.tearLimit) << how.summary();
    EXPECT_GT(how.drift[unity], khy_unity::kClipDriftLimit) << how.summary();
    EXPECT_EQ(how.way, khy_unity::ClipWay::ClipBinds) << how.summary();
    EXPECT_TRUE(how.passes);
    EXPECT_LT(how.drift[binds], 0.01f) << how.summary();
    EXPECT_NE(how.summary().find("(drifts)"), std::string::npos) << how.summary();
}

// "Turns only" keeps the clip's place from the top down to the hips (the
// first bone that branches) and below them only the clip's turn.
TEST(UnitySkinBind, TurnsOnlyKeepsThePlaceDownToTheHips) {
    Scratch s("khy_unity_skin_bind_turns");
    const khy::ModelData rig = khy::loadModel(writeFbx(s.dir / "SKM_Beast_Rig.fbx", branchedRigBones(), false), loadOptions());
    const khy::ModelData clips = khy::loadModel(writeFbx(s.dir / "SKM_Beast_Animations.fbx", branchedClipBones(90.0), true, 90.0), loadOptions());
    khy::ModelData turns = rig, unity = rig;
    ASSERT_EQ(khy_unity::appendClipsLikeUnity(turns, clips, true), 1u);
    ASSERT_EQ(khy_unity::appendClipsLikeUnity(unity, clips), 1u);
    const int root = boneNamed(rig, "Root_M"), head = boneNamed(rig, "Head_M"), hip = boneNamed(rig, "Hip_R");
    ASSERT_GE(root, 0);
    ASSERT_GE(hip, 0);
    for (size_t f = 0; f < turns.animations[0].frames.size(); f += 7) {
        const auto& t = turns.animations[0].frames[f];
        const auto& u = unity.animations[0].frames[f];
        // The hips: wherever the clip puts them, as Unity does.
        EXPECT_LT(glm::length(glm::vec3(t[static_cast<size_t>(root)][3]) - glm::vec3(u[static_cast<size_t>(root)][3])), 1e-4f);
        // Below them: the prefab's own lengths.
        EXPECT_NEAR(glm::length(glm::vec3(t[static_cast<size_t>(head)][3])), 0.40f, 1e-4f);
        EXPECT_LT(glm::length(glm::vec3(t[static_cast<size_t>(hip)][3]) - glm::vec3(rig.bones[static_cast<size_t>(hip)].localRest[3])), 1e-4f);
    }
    EXPECT_STREQ(khy_unity::clipWayName(khy_unity::ClipWay::Turns), "turns only");
}

// KHY_UNITY_ANIMAL names: the start of the label wins, then a word inside it.
TEST(UnitySkinBind, AnAnimalsNameStartsItsLabel) {
    EXPECT_EQ(khy_unity::animalNameRank("Deer (polyperfect)", "deer (poly"), 2);
    EXPECT_EQ(khy_unity::animalNameRank("Reindeer (polyperfect)", "deer (poly"), 0);
    EXPECT_EQ(khy_unity::animalNameRank("Wolf (malbers)", "(malbers)"), 1);
    EXPECT_EQ(khy_unity::animalNameRank("Elephant Female (polyperfect)", "ELEPHANT"), 2);
    EXPECT_EQ(khy_unity::animalNameRank("Cat (polyperfect)", ""), 0);
}

// On the PC, with the packs (KHY_UNITY_STORE_DIR=<library>): every
// polyperfect animal whose prefab draws SKM_<Animal>_Rig.fbx takes the
// clips of its clip file the way the demo picks (chooseClipBinding), and
// played by them, over 8 frames of every clip:
//  - stretches no edge much more than the clip file's own mesh does with
//    the same clips (that one is the reference: what it does is the pack's);
//  - stays on its bones: per bone, the middle of what it carries is where
//    the clip file's own mesh has it (median over bones, under 10% of the
//    animal's size), unless the two meshes already sit apart at bind.
// Skipped in the cloud: the packs stay on the PC.
TEST(UnitySkinBind, EveryPackAnimalsPrefabMeshTakesItsClips) {
    const char* root = std::getenv("KHY_UNITY_STORE_DIR");
    if (!root || !*root || !fs::is_directory(root)) GTEST_SKIP() << "KHY_UNITY_STORE_DIR (the Unity pack library) is not set";
    const std::vector<khy_unity::StorePack> packs = khy_unity::scanStore(root);
    const std::vector<khy_unity::AnimalSpec> specs = khy_unity::findAnimals(packs);
    size_t tried = 0, fit = 0, sampled = 0;
    for (const khy_unity::AnimalSpec& spec : specs) {
        if (spec.clipFileModel.empty()) continue;
        ++tried;
        const float rigScale = khy_unity::unityImportScale(spec.model), clipScale = khy_unity::unityImportScale(spec.clipFileModel);
        auto load = [](const fs::path& file, float scale) {
            khy::ModelLoadOptions o;
            o.allowNoMeshes = true;
            khy::ModelData m = khy::loadModel(file.string(), o);
            khy_unity::scaleModel(m, scale);
            return m;
        };
        khy::ModelData rig, clips;
        try {
            rig = load(spec.model, rigScale);
            clips = load(spec.clipFileModel, clipScale);
        } catch (const std::exception& e) {
            ADD_FAILURE() << spec.label << ": " << e.what();
            continue;
        }
        std::string why, note;
        if (!khy_unity::clipsFitMesh(rig, clips, &why, &note)) {
            ADD_FAILURE() << spec.label << ": " << spec.model.filename().string() << " won't take the clips (" << why << ")";
            continue;
        }
        ++fit;
        const khy_unity::ClipBinding how = khy_unity::chooseClipBinding(rig, clips);
        khy::ModelData driven = rig;
        driven.animations.clear();
        khy_unity::prepareClipWay(how.way, driven, clips);
        khy_unity::appendClipsTheWay(how.way, driven, clips);
        ASSERT_EQ(driven.animations.size(), clips.animations.size()) << spec.label;
        float ours = 1.0f, theirs = 1.0f, drift = 0.0f;
        std::string where, when;
        const auto frames = khy_unity::sampleFrames(clips, 8);
        sampled += frames.size();
        for (const auto& [c, f] : frames) {
            std::string w;
            const float o = khy_unity::playedStretch(driven, c, f, &w);
            if (o > ours) {
                ours = o;
                where = w;
                when = clips.animations[c].name + " frame " + std::to_string(f);
            }
            theirs = std::max(theirs, khy_unity::playedStretch(clips, c, f));
            drift = std::max(drift, khy_unity::playedApart(driven, clips, c, f));
        }
        char apart[96];
        if (how.sharedBones == 0) std::snprintf(apart, sizeof apart, "the clip file's mesh has no skin on the prefab's bones");
        else std::snprintf(apart, sizeof apart, "bind meshes %.0f%% apart (%zu bones)", static_cast<double>(how.geometryApart * 100.0f), how.sharedBones);
        std::printf("[ animal   ] %s: %s; %zu frames of %zu clips; scale %.3g / %.3g; %s; stretch x%.2f%s%s%s "
                    "(the clip file's own mesh x%.2f; %s); off its bones %s%.1f%%; %s\n",
                    spec.label.c_str(), khy_unity::clipWayName(how.way), frames.size(), clips.animations.size(), static_cast<double>(rigScale),
                    static_cast<double>(clipScale), apart, static_cast<double>(ours), when.empty() ? "" : " at ", when.c_str(),
                    where.empty() ? "" : (", " + where).c_str(), static_cast<double>(theirs), how.summary().c_str(),
                    how.sharesGeometry ? "" : "(not checked) ", static_cast<double>(drift * 100.0f), note.c_str());
        EXPECT_GT(frames.size(), clips.animations.size()) << spec.label << ": too few frames looked at";
        EXPECT_LT(ours, std::max(2.0f, 1.5f * theirs)) << spec.label << " tears at " << when << ": " << where;
        if (how.sharesGeometry) {
            EXPECT_LT(drift, 0.10f) << spec.label << " is played off the bones the clip file's own mesh hangs on";
        }
    }
    std::printf("[ animals  ] %zu of %zu prefab meshes take their clips (%zu frames looked at)\n", fit, tried, sampled);
    EXPECT_GT(tried, 0u);
}
