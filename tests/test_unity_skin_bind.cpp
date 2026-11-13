// Task 137d: a Unity prefab's mesh (SKM_<Animal>_Rig.fbx) driven by the
// clips of another file (SKM_<Animal>_Animations.fbx), as Unity drives it.
// The clip file here is saved mid-walk, as most polyperfect clip files are:
// its Root_M stands 3 m away and its spine is bent, while both files bound
// their skins to the same skeleton. Both files are small ASCII FBX 6.1
// files written here, loaded through the real loader (ufbx).
#include "UnityStore.h"

#include "kke/AnimRig.h"
#include "kke/ModelAsset.h"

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
    explicit Scratch(const char* name) : dir(fs::temp_directory_path() / name) {
        fs::remove_all(dir);
        fs::create_directories(dir);
        if (const char* c = std::getenv("KKE_MODEL_CACHE")) oldCache = c;
        setEnv("KKE_MODEL_CACHE", (dir / "cache").string());
    }
    ~Scratch() {
        setEnv("KKE_MODEL_CACHE", oldCache);
        std::error_code ec;
        fs::remove_all(dir, ec);
    }
};

std::string num(double v) { return std::to_string(v); }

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
};

// One file: the skeleton under a "Rig" null, one mesh with a small
// triangle at each bone's bind place skinned wholly to that bone, and,
// if `take`, a 2 s take in which Root_M walks along x and Spine_M bends.
std::string writeFbx(const fs::path& file, const std::vector<Bone>& bones, bool take) {
    std::string fbx = "; FBX 6.1.0 project file\nFBXHeaderExtension:  {\n\tFBXHeaderVersion: 1003\n\tFBXVersion: 6100\n}\nObjects:  {\n";
    fbx += node("Rig", "Null", { 0, 0, 0 });
    for (const Bone& b : bones) fbx += node(b.name, "Limb", b.lcl, b.lclRotZ);
    // The mesh, in bind places (cm), one triangle per bone.
    std::string verts, index;
    for (size_t i = 0; i < bones.size(); ++i) {
        const glm::dvec3 p = bones[i].bind;
        for (const glm::dvec3 d : { glm::dvec3(-10, 0, 0), glm::dvec3(10, 0, 0), glm::dvec3(0, 8, 5) }) {
            verts += (verts.empty() ? "" : ",") + num(p.x + d.x) + "," + num(p.y + d.y) + "," + num(p.z + d.z);
        }
        const size_t v = i * 3;
        index += (index.empty() ? "" : ",") + std::to_string(v) + "," + std::to_string(v + 1) + "," + std::to_string(-static_cast<long>(v + 2) - 1);
    }
    fbx += "\tModel: \"Model::Body\", \"Mesh\" {\n\t\tVersion: 232\n\t\tProperties60:  {\n\t\t}\n\t\tVertices: " + verts +
           "\n\t\tPolygonVertexIndex: " + index + "\n\t}\n";
    fbx += "\tDeformer: \"Deformer::Skin\", \"Skin\" {\n\t\tVersion: 100\n\t\tMultiLayer: 0\n\t\tType: \"Skin\"\n\t\tProperties60:  {\n\t\t}\n"
           "\t\tLink_DeformAcuracy: 50\n\t}\n";
    for (size_t i = 0; i < bones.size(); ++i) {
        const size_t v = i * 3;
        fbx += "\tDeformer: \"SubDeformer::Cluster " + bones[i].name + "\", \"Cluster\" {\n\t\tVersion: 100\n\t\tMultiLayer: 0\n\t\tType: \"Cluster\"\n"
               "\t\tProperties60:  {\n\t\t}\n\t\tUserData: \"\", \"\"\n\t\tIndexes: " +
               std::to_string(v) + "," + std::to_string(v + 1) + "," + std::to_string(v + 2) + "\n\t\tWeights: 1,1,1\n\t\tTransform: " +
               matrix(bones[i].bind, bones[i].bindRotZ, true) + "\n\t\tTransformLink: " + matrix(bones[i].bind, bones[i].bindRotZ) + "\n\t}\n";
    }
    fbx += "}\nConnections:  {\n\tConnect: \"OO\", \"Model::Rig\", \"Model::Scene\"\n\tConnect: \"OO\", \"Model::Body\", \"Model::Scene\"\n";
    for (const Bone& b : bones) fbx += "\tConnect: \"OO\", \"Model::" + b.name + "\", \"Model::" + b.parent + "\"\n";
    fbx += "\tConnect: \"OO\", \"Deformer::Skin\", \"Model::Body\"\n";
    for (const Bone& b : bones) {
        fbx += "\tConnect: \"OO\", \"SubDeformer::Cluster " + b.name + "\", \"Deformer::Skin\"\n";
        fbx += "\tConnect: \"OO\", \"Model::" + b.name + "\", \"SubDeformer::Cluster " + b.name + "\"\n";
    }
    fbx += "}\n";
    if (take) {
        const int64_t second = 46186158000LL;
        std::string walk, bend;
        for (int f = 0; f <= 60; ++f) {
            const std::string t = std::to_string(f * second / 30);
            walk += (f ? "," : "") + t + "," + num(f * 2.0) + ",L";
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

kke::ModelLoadOptions loadOptions() {
    kke::ModelLoadOptions o;
    o.clipsInPlace = false;
    return o;
}

int boneNamed(const kke::ModelData& m, const std::string& name) {
    for (size_t b = 0; b < m.bones.size(); ++b)
        if (m.bones[b].name == name) return static_cast<int>(b);
    return -1;
}

// Every vertex where frame `f` of clip `clip` puts it, skinned as the
// engine skins (bone world * inverse bind).
std::vector<glm::vec3> skinned(const kke::ModelData& m, size_t clip, size_t f) {
    const std::vector<glm::mat4>& locals = m.animations[clip].frames[f];
    std::vector<glm::mat4> world(m.bones.size());
    for (size_t b = 0; b < m.bones.size(); ++b) {
        const int p = m.bones[b].parent;
        world[b] = p >= 0 ? world[static_cast<size_t>(p)] * locals[b] : locals[b];
    }
    std::vector<glm::vec3> out;
    for (const kke::ModelMesh& mesh : m.meshes)
        for (const kke::ModelVertex& v : mesh.vertices) {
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
    Scratch s("kke_unity_skin_bind_walk");
    const kke::ModelData rig = kke::loadModel(writeFbx(s.dir / "SKM_Beast_Rig.fbx", rigBones(), false), loadOptions());
    const kke::ModelData clips = kke::loadModel(writeFbx(s.dir / "SKM_Beast_Animations.fbx", clipBones(), true), loadOptions());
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
    EXPECT_TRUE(kke_unity::clipsFitMesh(rig, clips, &why, &note)) << why;
    EXPECT_TRUE(why.empty());
    EXPECT_NE(note.find("HeadEnd_M"), std::string::npos) << note;
    EXPECT_NE(note.find("another pose"), std::string::npos) << note;

    // Driven by the clips, the prefab's mesh lands where the clip file's
    // own mesh does, frame by frame, and the end bone's triangle rides
    // the head as it did at bind.
    kke::ModelData driven = rig;
    ASSERT_EQ(kke::appendClipsByBoneName(driven, clips), 1u);
    const kke::ModelData& c = clips;
    const size_t frames = c.animations[0].frames.size();
    ASSERT_GT(frames, 30u);
    const int headEnd = boneNamed(driven, "HeadEnd_M"), head = boneNamed(driven, "Head_M");
    ASSERT_GE(headEnd, 0);
    for (size_t f : { size_t{ 0 }, frames / 2, frames - 1 }) {
        const std::vector<glm::vec3> mine = skinned(driven, 0, f), theirs = skinned(c, 0, f);
        size_t i = 0, onEnd = 0, onHead = 0;
        glm::vec3 endTip(0.0f), headTip(0.0f);
        for (const kke::ModelMesh& mesh : driven.meshes)
            for (const kke::ModelVertex& v : mesh.vertices) {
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
        ASSERT_EQ(onEnd, 3u);
        ASSERT_EQ(onHead, 3u);
        // 20 cm apart at bind, and still 20 cm apart: no tear.
        EXPECT_NEAR(glm::length(endTip / 3.0f - headTip / 3.0f), 0.20f, 1e-3f) << "frame " << f;
    }
    // The walk and the bend do happen (the test would pass on a still clip otherwise).
    const std::vector<glm::vec3> first = skinned(driven, 0, 0), last = skinned(driven, 0, frames - 1);
    EXPECT_GT(glm::length(first.back() - last.back()), 0.5f);
}

TEST(UnitySkinBind, AClipFileBoundToAnotherSkeletonIsStillRefused) {
    Scratch s("kke_unity_skin_bind_other");
    const kke::ModelData rig = kke::loadModel(writeFbx(s.dir / "SKM_Beast_Rig.fbx", rigBones(), false), loadOptions());
    // A shorter neck: the head bound 20 cm lower on the spine.
    std::vector<Bone> shorter = clipBones();
    shorter[2].lcl = { 0, 20, 0 };
    shorter[2].bind = { 0, 170, 0 };
    const kke::ModelData a = kke::loadModel(writeFbx(s.dir / "SKM_Short_Animations.fbx", shorter, true), loadOptions());
    std::string why;
    EXPECT_FALSE(kke_unity::clipsFitMesh(rig, a, &why));
    EXPECT_EQ(why, "bone 'Head_M' sits 20.0 cm elsewhere on 'Spine_M' in the clip file's skeleton");
    // The head bound turned a quarter: its vertices would swing round.
    std::vector<Bone> turned = clipBones();
    turned[2].bindRotZ = 90.0;
    const kke::ModelData b = kke::loadModel(writeFbx(s.dir / "SKM_Turned_Animations.fbx", turned, true), loadOptions());
    EXPECT_FALSE(kke_unity::clipsFitMesh(rig, b, &why));
    EXPECT_EQ(why, "bone 'Head_M' is turned 90 degrees otherwise on 'Spine_M' in the clip file's skeleton");
}

// On the PC, with the packs (KKE_UNITY_STORE_DIR=<library>): every
// polyperfect animal whose prefab draws SKM_<Animal>_Rig.fbx takes the
// clips of its clip file, and its mesh, played by them, neither tears
// (no edge grows to twice its length) nor drifts from where the clip
// file's own mesh is (same middle and size within 10% of the animal).
// Skipped in the cloud: the packs stay on the PC.
TEST(UnitySkinBind, EveryPackAnimalsPrefabMeshTakesItsClips) {
    const char* root = std::getenv("KKE_UNITY_STORE_DIR");
    if (!root || !*root || !fs::is_directory(root)) GTEST_SKIP() << "KKE_UNITY_STORE_DIR (the Unity pack library) is not set";
    const std::vector<kke_unity::StorePack> packs = kke_unity::scanStore(root);
    const std::vector<kke_unity::AnimalSpec> specs = kke_unity::findAnimals(packs);
    size_t tried = 0, fit = 0;
    for (const kke_unity::AnimalSpec& spec : specs) {
        if (spec.clipFileModel.empty()) continue;
        ++tried;
        auto load = [](const fs::path& file) {
            kke::ModelLoadOptions o;
            o.allowNoMeshes = true;
            kke::ModelData m = kke::loadModel(file.string(), o);
            kke_unity::scaleModel(m, kke_unity::unityImportScale(file));
            return m;
        };
        kke::ModelData rig, clips;
        try {
            rig = load(spec.model);
            clips = load(spec.clipFileModel);
        } catch (const std::exception& e) {
            ADD_FAILURE() << spec.label << ": " << e.what();
            continue;
        }
        std::string why, note;
        if (!kke_unity::clipsFitMesh(rig, clips, &why, &note)) {
            ADD_FAILURE() << spec.label << ": " << spec.model.filename().string() << " won't take the clips (" << why << ")";
            continue;
        }
        ++fit;
        kke::ModelData driven = rig;
        driven.animations.clear();
        if (kke::appendClipsByBoneName(driven, clips) == 0 || clips.animations.empty()) {
            ADD_FAILURE() << spec.label << ": the clip file has no clips";
            continue;
        }
        const float size = glm::length(rig.boundsMax - rig.boundsMin);
        float worstStretch = 1.0f, worstDrift = 0.0f;
        std::string where;
        for (size_t clip = 0; clip < std::min<size_t>(clips.animations.size(), 3); ++clip) {
            const size_t frames = clips.animations[clip].frames.size();
            for (size_t f : { size_t{ 0 }, frames / 3, 2 * frames / 3 }) {
                if (f >= frames) continue;
                const std::vector<glm::vec3> mine = skinned(driven, clip, f), theirs = skinned(clips, clip, f);
                // Tears: an edge of the mesh, at bind and played.
                size_t at = 0;
                for (const kke::ModelMesh& mesh : driven.meshes) {
                    for (size_t i = 0; i + 2 < mesh.indices.size(); i += 3)
                        for (int e = 0; e < 3; ++e) {
                            const uint32_t a = mesh.indices[i + static_cast<size_t>(e)], b = mesh.indices[i + static_cast<size_t>((e + 1) % 3)];
                            const float bind = glm::length(mesh.vertices[a].position - mesh.vertices[b].position);
                            const float played = glm::length(mine[at + a] - mine[at + b]);
                            if (bind > 1e-4f && played - bind > 0.02f * size && played / bind > worstStretch) {
                                worstStretch = played / bind;
                                where = clips.animations[clip].name + " frame " + std::to_string(f);
                            }
                        }
                    at += mesh.vertices.size();
                }
                // Drift: the played mesh's box against the clip file's own.
                auto box = [](const std::vector<glm::vec3>& p) {
                    glm::vec3 lo(std::numeric_limits<float>::max()), hi(-std::numeric_limits<float>::max());
                    for (const glm::vec3& q : p) {
                        lo = glm::min(lo, q);
                        hi = glm::max(hi, q);
                    }
                    return std::pair<glm::vec3, glm::vec3>(lo, hi);
                };
                if (mine.empty() || theirs.empty()) continue;
                const auto [lo1, hi1] = box(mine);
                const auto [lo2, hi2] = box(theirs);
                worstDrift = std::max({ worstDrift, glm::length(0.5f * (lo1 + hi1) - 0.5f * (lo2 + hi2)) / size, glm::length((hi1 - lo1) - (hi2 - lo2)) / size });
            }
        }
        std::printf("[ animal   ] %s: fits%s%s; worst stretch x%.2f%s%s, drift %.0f%% of its size\n", spec.label.c_str(), note.empty() ? "" : " (",
                    note.empty() ? "" : (note + ")").c_str(), static_cast<double>(worstStretch), where.empty() ? "" : " at ", where.c_str(),
                    static_cast<double>(worstDrift * 100.0f));
        EXPECT_LT(worstStretch, 2.0f) << spec.label << " tears at " << where;
        EXPECT_LT(worstDrift, 0.10f) << spec.label << " is played elsewhere than its clip file's own mesh";
    }
    std::printf("[ animals  ] %zu of %zu prefab meshes take their clips\n", fit, tried);
    EXPECT_GT(tried, 0u);
}
