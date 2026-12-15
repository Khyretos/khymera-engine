#include "khy/ModelAsset.h"

#include "khy/AssetCatalog.h"
#include "khy/ModelCache.h"
#include "khy/ModelPrefetch.h"
#include "khy/RuntimeFolder.h"
#include "TestEnv.h"

#include <gtest/gtest.h>
#include <glm/gtc/matrix_transform.hpp>

#include <filesystem>
#include <fstream>
#include <stdexcept>
#include <iterator>
#include <chrono>
#include <thread>

namespace fs = std::filesystem;

namespace {

// A unit cube as 6 quads, split across two materials, with a texture the
// .mtl refers to by a path that doesn't exist here (like Synty's FBX files).
fs::path writeCubeObj(const fs::path& dir, bool withTexture) {
    fs::create_directories(dir / "Textures");
    if (withTexture) std::ofstream(dir / "Textures" / "Atlas_01.png") << "not really a png";
    std::ofstream(dir / "cube.mtl") << "newmtl Red\nKd 1 0 0\n" << (withTexture ? "map_Kd U:/Artist/Work/Atlas_01.png\n" : "")
                                    << "newmtl Blue\nKd 0 0 1\n";
    std::ofstream obj(dir / "cube.obj");
    obj << "mtllib cube.mtl\n"
           "v -0.5 -0.5 -0.5\nv 0.5 -0.5 -0.5\nv 0.5 0.5 -0.5\nv -0.5 0.5 -0.5\n"
           "v -0.5 -0.5 0.5\nv 0.5 -0.5 0.5\nv 0.5 0.5 0.5\nv -0.5 0.5 0.5\n"
           "vt 0 0\nvt 1 0\nvt 1 1\nvt 0 1\n"
           "usemtl Red\n"
           "f 1/1 4/4 3/3 2/2\nf 5/1 6/2 7/3 8/4\nf 1/1 2/2 6/3 5/4\n"
           "usemtl Blue\n"
           "f 4/1 8/2 7/3 3/4\nf 1/1 5/2 8/3 4/4\nf 2/1 3/2 7/3 6/4\n";
    return dir / "cube.obj";
}

fs::path tempDir(const char* name) {
    fs::path d = khy_test::tempRoot() / name;
    fs::remove_all(d);
    fs::create_directories(d);
    return d;
}

} // namespace

TEST(ModelAsset, LoadsObjTriangulatedAndSplitByMaterial) {
    fs::path dir = tempDir("khy_model_cube");
    khy::ModelData m = khy::loadModel(writeCubeObj(dir, true).string());
    EXPECT_EQ(m.triangleCount(), 12u);
    EXPECT_EQ(m.materials.size(), 2u);
    ASSERT_EQ(m.meshes.size(), 2u);
    EXPECT_EQ(m.meshes[0].indices.size(), 18u);
    EXPECT_EQ(m.meshes[1].indices.size(), 18u);
    EXPECT_NE(m.meshes[0].material, m.meshes[1].material);
    EXPECT_FALSE(m.isSkinned());
    EXPECT_TRUE(m.bones.empty());
    for (const auto& mesh : m.meshes) {
        for (uint32_t i : mesh.indices) EXPECT_LT(i, mesh.vertices.size());
        for (const auto& v : mesh.vertices) EXPECT_NEAR(glm::length(v.normal), 1.0f, 1e-3f); // generated normals
    }
    EXPECT_NEAR(m.boundsMin.x, -0.5f, 1e-4f);
    EXPECT_NEAR(m.boundsMax.y, 0.5f, 1e-4f);
    fs::remove_all(dir);
}

TEST(ModelAsset, ResolvesArtistTexturePathByFileName) {
    fs::path dir = tempDir("khy_model_tex");
    khy::ModelData m = khy::loadModel(writeCubeObj(dir, true).string());
    const khy::ModelMaterial* red = nullptr;
    for (const auto& mat : m.materials) if (mat.name == "Red") red = &mat;
    ASSERT_NE(red, nullptr);
    EXPECT_EQ(fs::path(red->albedoTexture).filename().string(), "Atlas_01.png");
    EXPECT_TRUE(fs::exists(red->albedoTexture));
    // The artist's original path is kept (separators are the platform's: U:\\Artist on Windows).
    EXPECT_NE(red->albedoTextureOriginal.find("Artist"), std::string::npos);
    EXPECT_EQ(red->baseColor, glm::vec3(1.0f)); // textured: color becomes a neutral tint
    fs::remove_all(dir);
}

TEST(ModelAsset, AuthoringFormatResolvesToShippedImage) {
    // The .mtl says .psd (what the artist painted in); the pack ships .png.
    fs::path dir = tempDir("khy_model_psd");
    fs::path obj = writeCubeObj(dir, true);
    {
        std::ifstream in(dir / "cube.mtl");
        std::string mtl((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
        mtl.replace(mtl.find("Atlas_01.png"), 12, "Atlas_01.psd");
        std::ofstream(dir / "cube.mtl") << mtl;
    }
    khy::ModelData m = khy::loadModel(obj.string());
    bool resolved = false;
    for (const auto& mat : m.materials) resolved |= fs::path(mat.albedoTexture).filename() == "Atlas_01.png";
    EXPECT_TRUE(resolved);
    fs::remove_all(dir);
}

TEST(ModelAsset, UnresolvableTextureUsesFallback) {
    fs::path dir = tempDir("khy_model_fallback");
    fs::path obj = writeCubeObj(dir, true);
    fs::remove(dir / "Textures" / "Atlas_01.png");
    khy::ModelLoadOptions opts;
    opts.fallbackTexture = "fallback.png";
    khy::ModelData m = khy::loadModel(obj.string(), opts);
    bool sawFallback = false;
    for (const auto& mat : m.materials) {
        if (mat.albedoTexture != "fallback.png") continue;
        sawFallback = true;
        // G835: the file's colour (Kd 1 0 0 here) is not multiplied onto the pack default, as with a found texture
        EXPECT_EQ(mat.baseColor, glm::vec3(1.0f)) << mat.name;
    }
    EXPECT_TRUE(sawFallback);
    fs::remove_all(dir);
}

TEST(ModelAsset, TextureFoundInExtraSearchPath) {
    fs::path dir = tempDir("khy_model_search");
    fs::path obj = writeCubeObj(dir, true);
    fs::path elsewhere = tempDir("khy_model_search_tex");
    fs::rename(dir / "Textures" / "Atlas_01.png", elsewhere / "atlas_01.PNG"); // also checks case-insensitivity
    khy::ModelLoadOptions opts;
    opts.textureSearchPaths = { elsewhere.string() };
    khy::ModelData m = khy::loadModel(obj.string(), opts);
    bool found = false;
    for (const auto& mat : m.materials) found |= fs::path(mat.albedoTexture).parent_path() == elsewhere;
    EXPECT_TRUE(found);
    fs::remove_all(dir);
    fs::remove_all(elsewhere);
}

// A Synty pack: models two folders down (Models/Characters/), images in Textures/ at the pack's root,
// and the FBX naming the artist's drive (bake thread 2026-11-25: "texture not found" in crowd_demo).
TEST(ModelAsset, APacksTexturesFolderIsFoundFromDeepInIt) {
    fs::path pack = tempDir("khy_model_pack") / "assets" / "POLYGON_Test";
    fs::path dir = pack / "Models" / "Characters";
    fs::path obj = writeCubeObj(dir, true);
    fs::create_directories(pack / "Textures" / "Alts");
    fs::rename(dir / "Textures" / "Atlas_01.png", pack / "Textures" / "Alts" / "Atlas_01.png");
    khy::ModelData m = khy::loadModel(obj.string());
    bool found = false;
    for (const auto& mat : m.materials) found |= fs::path(mat.albedoTexture).parent_path() == pack / "Textures" / "Alts";
    EXPECT_TRUE(found) << "the pack's Textures folder (and its sub-folders), 2 folders up";
    // Never past the project: an image beside the assets folder is not the game's.
    fs::path outside = pack.parent_path().parent_path();
    fs::create_directories(outside / "Textures");
    fs::rename(pack / "Textures" / "Alts" / "Atlas_01.png", outside / "Textures" / "Atlas_01.png");
    m = khy::loadModel(obj.string());
    for (const auto& mat : m.materials) EXPECT_TRUE(mat.albedoTexture.empty()) << mat.albedoTexture;
    fs::remove_all(outside);
}

// Task 202b: Polytope's swords name "PT_Medieval_Weapons_Texture_01_mask.png" in the author's old
// folder; the pack ships "PT_Weapons_Texture_01_mask.png" in another. The renamed image is found by
// its words (all in the wanted name, the same last word); a different last word or too few shared
// words is not taken.
TEST(ModelAsset, ARenamedTextureIsFoundByItsWords) {
    fs::path dir = tempDir("khy_model_renamed");
    fs::path obj = writeCubeObj(dir, false);
    std::ofstream(dir / "cube.mtl") << "newmtl Red\nKd 1 0 0\nmap_Kd D:/Work/Lowpoly Medieval Weapons/Sources/Textures/PT_Medieval_Weapons_Texture_01_mask.png\n"
                                    << "newmtl Blue\nKd 0 0 1\nmap_Kd D:/Work/Other/Atlas_Wood.png\n";
    fs::path tex = tempDir("khy_model_renamed_tex");
    std::ofstream(tex / "PT_Weapons_Texture_01_base.png") << "x";
    std::ofstream(tex / "PT_Weapons_Texture_01_mask.png") << "x";
    std::ofstream(tex / "PT_Coat_of_Arms_09.png") << "x";
    std::ofstream(tex / "Atlas_Stone.png") << "x"; // two words and another last word: not the wood
    khy::ModelLoadOptions opts;
    opts.textureSearchPaths = { tex.string() };
    const khy::ModelData m = khy::loadModel(obj.string(), opts);
    std::string red = "?", blue = "?";
    for (const auto& mat : m.materials) {
        if (mat.name == "Red") red = fs::path(mat.albedoTexture).filename().string();
        if (mat.name == "Blue") blue = fs::path(mat.albedoTexture).filename().string();
    }
    EXPECT_EQ(red, "PT_Weapons_Texture_01_mask.png");
    EXPECT_EQ(blue, "");
    fs::remove_all(dir);
    fs::remove_all(tex);
}

// Export thread 2026-11-25: a Synty wall naming its artist's "PolygonShops_Walls_Texture_01.psd" got water. A
// closest name needs two telling words in common ("texture" and numbers are in every name), and a missing
// file's pack atlas (atlasForMissing) wins over the pack default.
TEST(ModelAsset, AMissingTextureGetsItsAtlasNotAnyImageWithTextureInItsName) {
    fs::path dir = tempDir("khy_model_shops");
    fs::path obj = writeCubeObj(dir, false);
    std::ofstream(dir / "cube.mtl") << "newmtl Walls\nKd 1 1 1\nmap_Kd U:/Dropbox/SyntyStudios/PolygonShops_Walls_Texture_01.psd\n";
    fs::path tex = tempDir("khy_model_shops_tex");
    std::ofstream(tex / "Generic_Water_Texture_01.png") << "x";
    khy::ModelLoadOptions opts;
    opts.textureSearchPaths = { tex.string() };
    opts.fallbackTexture = (tex / "Generic_Water_Texture_01.png").string(); // a pack default as bad as it gets
    auto wall = [&] {
        const khy::ModelData m = khy::loadModel(obj.string(), opts);
        for (const auto& mat : m.materials)
            if (mat.name == "Walls") return fs::path(mat.albedoTexture).filename().string();
        return std::string("?");
    };
    opts.fallbackTexture.clear();
    EXPECT_EQ(wall(), "") << "texture and 01 are the only words in common: not a match";
    opts.fallbackTexture = (tex / "Generic_Water_Texture_01.png").string();
    opts.atlasForMissing = [&](const std::string& file) {
        EXPECT_NE(file.find("PolygonShops_Walls_Texture_01.psd"), std::string::npos);
        return (tex / "PolygonShops_Texture_01_A.png").string();
    };
    EXPECT_EQ(wall(), "PolygonShops_Texture_01_A.png") << "the atlas the missing name points at, before the pack default";
    fs::remove_all(dir);
    fs::remove_all(tex);
}

// ENG-G03: a PBR material's normal, roughness and metallic maps resolve
// like the albedo (by file name from the artist's path), and its Pr/Pm
// numbers are read; a texture sets its factor to 1 (the map holds it).
TEST(ModelAsset, PbrMapsAndFactorsResolve) {
    fs::path dir = tempDir("khy_model_pbr");
    fs::path obj = writeCubeObj(dir, true);
    for (const char* f : { "Crate_Normal.png", "Crate_Rough.png", "Crate_Metal.png" }) std::ofstream(dir / "Textures" / f) << "x";
    std::ofstream(dir / "cube.mtl") << "newmtl Red\nKd 1 0 0\nPr 0.3\nPm 0.6\nnorm U:/Artist/Crate_Normal.png\n"
                                    << "map_Pr U:/Artist/Crate_Rough.png\n"
                                    << "newmtl Blue\nKd 0 0 1\nPr 0.25\nPm 1\n";
    khy::ModelData m = khy::loadModel(obj.string());
    const khy::ModelMaterial *red = nullptr, *blue = nullptr;
    for (const auto& mat : m.materials) (mat.name == "Red" ? red : blue) = &mat;
    ASSERT_NE(red, nullptr);
    ASSERT_NE(blue, nullptr);
    EXPECT_EQ(fs::path(red->normalTexture).filename().string(), "Crate_Normal.png");
    EXPECT_EQ(fs::path(red->roughnessTexture).filename().string(), "Crate_Rough.png");
    EXPECT_TRUE(red->metallicTexture.empty());
    EXPECT_FLOAT_EQ(red->roughness, 1.0f); // the map holds the roughness
    EXPECT_FLOAT_EQ(red->metallic, 0.6f);
    EXPECT_TRUE(blue->normalTexture.empty());
    EXPECT_FLOAT_EQ(blue->roughness, 0.25f);
    EXPECT_FLOAT_EQ(blue->metallic, 1.0f);
    fs::remove_all(dir);
}

// A plain (non-PBR) material keeps the engine's defaults and has no maps.
TEST(ModelAsset, PlainMaterialKeepsDefaults) {
    fs::path dir = tempDir("khy_model_plain");
    khy::ModelData m = khy::loadModel(writeCubeObj(dir, true).string());
    for (const auto& mat : m.materials) {
        EXPECT_FLOAT_EQ(mat.roughness, khy::ModelMaterial{}.roughness) << mat.name;
        EXPECT_FLOAT_EQ(mat.metallic, 0.0f) << mat.name;
        EXPECT_TRUE(mat.normalTexture.empty() && mat.roughnessTexture.empty() && mat.metallicTexture.empty()) << mat.name;
    }
    fs::remove_all(dir);
}

TEST(ModelAsset, MissingFileThrowsWithPath) {
    try {
        khy::loadModel("/definitely/not/here.fbx");
        FAIL() << "expected an exception";
    } catch (const std::runtime_error& e) {
        EXPECT_NE(std::string(e.what()).find("/definitely/not/here.fbx"), std::string::npos);
    }
}

// A two-bone chain along +Y: root at the origin, child 1m up. One vertex
// fully on the child, one split 50/50.
khy::ModelData twoBoneModel() {
    khy::ModelData m;
    khy::ModelBone root;
    root.name = "root";
    khy::ModelBone child;
    child.name = "child";
    child.parent = 0;
    child.localRest = glm::translate(glm::mat4(1.0f), glm::vec3(0, 1, 0));
    child.inverseBind = glm::inverse(child.localRest);
    m.bones = { root, child };
    khy::ModelMesh mesh;
    mesh.skinned = true;
    khy::ModelVertex tip;
    tip.position = glm::vec3(0, 2, 0);
    tip.normal = glm::vec3(1, 0, 0);
    tip.joints = glm::uvec4(1, 0, 0, 0);
    tip.weights = glm::vec4(1, 0, 0, 0);
    khy::ModelVertex mid = tip;
    mid.position = glm::vec3(0, 1, 0);
    mid.joints = glm::uvec4(0, 1, 0, 0);
    mid.weights = glm::vec4(0.5f, 0.5f, 0, 0);
    mesh.vertices = { tip, mid };
    mesh.indices = { 0, 1, 0 };
    m.meshes = { mesh };
    return m;
}

TEST(ModelAsset, RestPoseSkinningIsIdentity) {
    khy::ModelData m = twoBoneModel();
    std::vector<glm::mat4> locals = { m.bones[0].localRest, m.bones[1].localRest };
    auto skin = khy::computeSkinMatrices(m, locals);
    glm::vec3 p, n;
    khy::skinVertex(m.meshes[0].vertices[0], skin, p, n);
    EXPECT_NEAR(glm::distance(p, glm::vec3(0, 2, 0)), 0.0f, 1e-5f);
    EXPECT_NEAR(glm::distance(n, glm::vec3(1, 0, 0)), 0.0f, 1e-5f);
    auto rest = khy::computeRestPose(m);
    EXPECT_NEAR(rest[1][3][1], 1.0f, 1e-6f);
    EXPECT_TRUE(m.isSkinned());
    EXPECT_EQ(m.findBone("child"), 1);
    EXPECT_EQ(m.findBone("nope"), -1);
}

TEST(ModelAsset, RotatingChildBoneMovesOnlyWeightedVertices) {
    khy::ModelData m = twoBoneModel();
    // Bend the child 90 degrees about Z: the tip (1m above the joint)
    // swings to (-1, 1, 0); the 50/50 vertex sits at the joint and stays.
    glm::mat4 bent = m.bones[1].localRest * glm::rotate(glm::mat4(1.0f), glm::radians(90.0f), glm::vec3(0, 0, 1));
    auto skin = khy::computeSkinMatrices(m, { m.bones[0].localRest, bent });
    glm::vec3 p, n;
    khy::skinVertex(m.meshes[0].vertices[0], skin, p, n);
    EXPECT_NEAR(glm::distance(p, glm::vec3(-1, 1, 0)), 0.0f, 1e-5f);
    EXPECT_NEAR(glm::distance(n, glm::vec3(0, 1, 0)), 0.0f, 1e-5f);
    khy::skinVertex(m.meshes[0].vertices[1], skin, p, n);
    EXPECT_NEAR(glm::distance(p, glm::vec3(0, 1, 0)), 0.0f, 1e-5f);
}

// Only runs where the Synty Prototype pack has been dropped into
// assets/synty/ (it is never committed — paid, licensed content).
TEST(ModelAsset, SyntyCharacterIfInstalled) {
    auto catalog = khy::AssetCatalog::scan((std::filesystem::path(KHY_SOURCE_DIR) / "assets/synty").string());
    const khy::CatalogAsset* dummy = catalog.find("SK_Character_Dummy_Male_01");
    if (!dummy) GTEST_SKIP() << "Synty Prototype pack not installed in assets/synty";
    std::filesystem::path file = dummy->path;
    khy::ModelData m = khy::loadModel(file.string());
    EXPECT_TRUE(m.isSkinned());
    EXPECT_GE(m.bones.size(), 48u);
    EXPECT_GE(m.findBone("Pelvis"), 0);
    EXPECT_GE(m.findBone("Hand_L"), 0);
    float height = m.boundsMax.y - m.boundsMin.y;
    EXPECT_GT(height, 1.5f); // meters, Y up: a human, not a 180m giant or lying down
    EXPECT_LT(height, 2.2f);
    EXPECT_NEAR(m.boundsMin.y, 0.0f, 0.1f); // feet on the ground
    for (const auto& bone : m.bones) {
        if (bone.parent >= 0) {
            EXPECT_LT(bone.parent, &bone - m.bones.data()); // parents first
        }
    }
}

// Without clips ufbx skips the animation curves (OPTIMIZATION.md #47): the
// mesh, the skeleton and the rest pose must come out exactly the same.
TEST(ModelAsset, NoAnimationsLoadsTheSameMeshAndSkeleton) {
    const std::filesystem::path file = std::filesystem::path(KHY_SOURCE_DIR) / "assets/animations/UAL1_Standard.fbx";
    if (!std::filesystem::exists(file)) GTEST_SKIP() << "assets/animations/UAL1_Standard.fbx missing";
    // Both parsed here, not read from the model cache: a cache entry written by another build (Debug next to Release)
    // can hold bounds one float step apart, as on the PC with n76 (the rest-pose skinning rounds differently).
    const khy_test::ScopedEnv noCache("KHY_MODEL_CACHE", "0");
    const khy::ModelData full = khy::loadModel(file.string());
    khy::ModelLoadOptions noAnims;
    noAnims.loadAnimations = false;
    const khy::ModelData lean = khy::loadModel(file.string(), noAnims);
    ASSERT_FALSE(full.animations.empty());
    EXPECT_TRUE(lean.animations.empty());
    ASSERT_EQ(full.meshes.size(), lean.meshes.size());
    for (size_t i = 0; i < full.meshes.size(); ++i) {
        ASSERT_EQ(full.meshes[i].vertices.size(), lean.meshes[i].vertices.size());
        EXPECT_EQ(full.meshes[i].indices, lean.meshes[i].indices);
        for (size_t v = 0; v < full.meshes[i].vertices.size(); ++v)
            ASSERT_EQ(full.meshes[i].vertices[v].position, lean.meshes[i].vertices[v].position) << "mesh " << i << " vertex " << v;
    }
    ASSERT_EQ(full.bones.size(), lean.bones.size());
    for (size_t b = 0; b < full.bones.size(); ++b) {
        EXPECT_EQ(full.bones[b].name, lean.bones[b].name);
        EXPECT_EQ(full.bones[b].localRest, lean.bones[b].localRest);
        EXPECT_EQ(full.bones[b].inverseBind, lean.bones[b].inverseBind);
    }
    EXPECT_EQ(full.boundsMin, lean.boundsMin);
    EXPECT_EQ(full.boundsMax, lean.boundsMax);
}

// G400: clipsContaining samples only the clips asked for, and each comes out exactly as in a load of every clip
// (same frames, bit for bit), in the file's order; the rest of the model is the same too.
TEST(ModelAsset, OnlyTheClipsAskedForAreSampledAndTheyMatchAFullLoad) {
    const std::filesystem::path file = std::filesystem::path(KHY_SOURCE_DIR) / "assets/animations/UAL1_Standard.fbx";
    if (!std::filesystem::exists(file)) GTEST_SKIP() << "assets/animations/UAL1_Standard.fbx missing";
    const khy_test::ScopedEnv noCache("KHY_MODEL_CACHE", "0");
    const khy::ModelData full = khy::loadModel(file.string());
    khy::ModelLoadOptions some;
    some.clipsContaining = { "Walk", "Jump" };
    const khy::ModelData lean = khy::loadModel(file.string(), some);
    std::vector<const khy::ModelAnimation*> expected;
    for (const khy::ModelAnimation& a : full.animations)
        if (a.name.find("Walk") != std::string::npos || a.name.find("Jump") != std::string::npos) expected.push_back(&a);
    ASSERT_GE(expected.size(), 2u);
    ASSERT_LT(expected.size(), full.animations.size()); // some left out
    ASSERT_EQ(lean.animations.size(), expected.size());
    for (size_t i = 0; i < expected.size(); ++i) {
        const khy::ModelAnimation& a = *expected[i];
        const khy::ModelAnimation& b = lean.animations[i];
        EXPECT_EQ(a.name, b.name);
        EXPECT_EQ(a.duration, b.duration);
        ASSERT_EQ(a.frames.size(), b.frames.size()) << a.name;
        for (size_t f = 0; f < a.frames.size(); ++f) ASSERT_EQ(a.frames[f], b.frames[f]) << a.name << " frame " << f;
    }
    ASSERT_EQ(full.bones.size(), lean.bones.size());
    EXPECT_EQ(full.meshes.size(), lean.meshes.size());
    EXPECT_EQ(full.boundsMin, lean.boundsMin);
    EXPECT_EQ(full.boundsMax, lean.boundsMax);
}

// The model cache keeps a load of some clips apart from a load of all of them (and from another list).
TEST(ModelAsset, TheModelCacheTellsClipListsApart) {
    const std::filesystem::path file = std::filesystem::path(KHY_SOURCE_DIR) / "assets/animations/UAL1_Standard.fbx";
    if (!std::filesystem::exists(file)) GTEST_SKIP() << "assets/animations/UAL1_Standard.fbx missing";
    const khy::ModelData full = khy::loadModel(file.string());
    khy::ModelLoadOptions walk;
    walk.clipsContaining = { "Walk" };
    const khy::ModelData walks = khy::loadModel(file.string(), walk);
    khy::ModelLoadOptions jump;
    jump.clipsContaining = { "Jump" };
    const khy::ModelData jumps = khy::loadModel(file.string(), jump);
    const khy::ModelData fullAgain = khy::loadModel(file.string()); // from the cache when it is on
    EXPECT_EQ(fullAgain.animations.size(), full.animations.size());
    ASSERT_FALSE(walks.animations.empty());
    ASSERT_FALSE(jumps.animations.empty());
    for (const khy::ModelAnimation& a : walks.animations) EXPECT_NE(a.name.find("Walk"), std::string::npos) << a.name;
    for (const khy::ModelAnimation& a : jumps.animations) EXPECT_NE(a.name.find("Jump"), std::string::npos) << a.name;
}

// A start's prefetch list keeps a load's clip names (they hold '|', as UAL's "Armature|Walk_Loop"): the worker
// parses with the same list, so the game takes the prefetched model and not a parse of every clip.
TEST(ModelAsset, ThePrefetchListKeepsTheClipNames) {
    const std::filesystem::path file = std::filesystem::path(KHY_SOURCE_DIR) / "assets/animations/UAL1_Standard.fbx";
    if (!std::filesystem::exists(file)) GTEST_SKIP() << "assets/animations/UAL1_Standard.fbx missing";
    khy::ModelLoadOptions some;
    some.allowNoMeshes = true;
    some.clipsContaining = { "Armature|Walk", "Jump" };
    const std::string key = khy::modelprefetch::keyFor(file.string(), some);
    khy::ModelLoadOptions all = some;
    all.clipsContaining.clear();
    EXPECT_NE(key, khy::modelprefetch::keyFor(file.string(), all));
    const fs::path dir = tempDir("khy_prefetch_clips");
    const fs::path list = dir / "start.prefetch";
    std::ofstream(list) << key << "\n";
    const khy_test::ScopedEnv workers("KHY_MODEL_PREFETCH", "1");
    ASSERT_EQ(khy::modelprefetch::start(list.string()), 1);
    // take() gives up on an entry no worker has begun (the caller is then faster on its own): let the worker start.
    std::this_thread::sleep_for(std::chrono::seconds(1));
    std::vector<uint8_t> bytes;
    khy::modelcache::Baked baked;
    ASSERT_TRUE(khy::modelprefetch::take(key, bytes, baked));
    ASSERT_FALSE(baked.model.animations.empty());
    for (const khy::ModelAnimation& a : baked.model.animations)
        EXPECT_TRUE(a.name.find("Armature|Walk") != std::string::npos || a.name.find("Jump") != std::string::npos) << a.name;
    khy::modelprefetch::finishStart((dir / "next.prefetch").string());
}

// The start's load times by part (CB n115 PC: models.load 1598 ms with 222 ms of it waiting on the prefetch, the rest
// unknown): a load of a model adds its parse and materials, and only while the start is being recorded.
TEST(ModelAsset, TheStartsModelLoadsAreTimedByPart) {
    const fs::path dir = tempDir("khy_prefetch_times");
    const fs::path obj = writeCubeObj(dir / "models", true);
    khy::modelprefetch::start((dir / "none.prefetch").string()); // no list yet: records, prefetches nothing
    EXPECT_EQ(khy::modelprefetch::timesText(), "parse 0 ms, materials 0 ms, textures 0 ms, meshes 0 ms");
    khy::modelprefetch::addTime(khy::modelprefetch::LoadPart::Textures, 12.4);
    khy::modelprefetch::addTime(khy::modelprefetch::LoadPart::Meshes, 2.6);
    EXPECT_EQ(khy::modelprefetch::timesText(), "parse 0 ms, materials 0 ms, textures 12 ms, meshes 3 ms");
    const khy::ModelData cube = khy::loadModel(obj.string());
    EXPECT_FALSE(cube.meshes.empty());
    EXPECT_GT(khy::modelprefetch::timeMs(khy::modelprefetch::LoadPart::Parse), 0.0);
    EXPECT_GT(khy::modelprefetch::timeMs(khy::modelprefetch::LoadPart::Materials), 0.0);
    khy::modelprefetch::finishStart((dir / "next.prefetch").string());
    khy::modelprefetch::start((dir / "none-again.prefetch").string()); // a new start counts from 0
    EXPECT_EQ(khy::modelprefetch::timesText(), "parse 0 ms, materials 0 ms, textures 0 ms, meshes 0 ms");
    khy::modelprefetch::finishStart(std::string());
    khy::modelprefetch::addTime(khy::modelprefetch::LoadPart::Parse, 50.0); // not recording: not counted
    EXPECT_EQ(khy::modelprefetch::timesText(), "parse 0 ms, materials 0 ms, textures 0 ms, meshes 0 ms");
}

// A download: the game's own model names a picture in the project's assets folder, and the export keeps that file in
// the shared runtime assets folder (Chaos Buddies' ground and pavement, 2026-11-29).
TEST(ModelAsset, AProjectAssetPathIsFoundInTheSharedAssets) {
    const fs::path shared = fs::path(khy::runtimeBasePath()) / "assets" / "khy_test_shared_pictures";
    fs::create_directories(shared);
    std::ofstream(shared / "Ground_01.png") << "not really a png";
    const fs::path project = tempDir("khy_model_project");
    std::ofstream(project / "game.json") << "{}";
    const fs::path obj = writeCubeObj(project / "models", true);
    {
        std::ifstream in(project / "models" / "cube.mtl");
        std::string mtl((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
        const std::string artist = "U:/Artist/Work/Atlas_01.png";
        mtl.replace(mtl.find(artist), artist.size(), "../assets/khy_test_shared_pictures/Ground_01.png");
        std::ofstream(project / "models" / "cube.mtl") << mtl;
    }
    fs::remove_all(project / "models" / "Textures");
    khy::ModelData m = khy::loadModel(obj.string());
    bool found = false;
    for (const auto& mat : m.materials) found |= fs::path(mat.albedoTexture) == (shared / "Ground_01.png").lexically_normal();
    EXPECT_TRUE(found);
    fs::remove_all(project);
    fs::remove_all(shared);
}
