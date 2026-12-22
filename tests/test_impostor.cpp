// Impostors (ENG-F62): the offline baker's frames, layout and files.
#include "TestEnv.h"
#include "khy/Impostor.h"
#include "khy/LodChain.h"

#include <algorithm>
#include <gtest/gtest.h>

#include <cmath>
#include <filesystem>
#include <glm/gtc/matrix_transform.hpp>
#include <memory>
#include <string>
#include <vector>
#include "TestOptional.h"

using khy::ImpostorAtlas;

namespace {

// A unit cube from (0,0,0) to (1,1,1), one material: red.
khy::ModelData cube() {
    khy::ModelData d;
    khy::ModelMaterial m;
    m.baseColor = { 1.0f, 0.0f, 0.0f };
    d.materials.push_back(m);
    khy::ModelMesh mesh;
    const glm::vec3 n[6] = { { 1, 0, 0 }, { -1, 0, 0 }, { 0, 1, 0 }, { 0, -1, 0 }, { 0, 0, 1 }, { 0, 0, -1 } };
    for (const glm::vec3& f : n) {
        const glm::vec3 u = std::abs(f.y) > 0.5f ? glm::vec3(1, 0, 0) : glm::vec3(0, 1, 0), v = glm::cross(f, u);
        const glm::vec3 c = glm::vec3(0.5f) + f * 0.5f;
        const uint32_t base = static_cast<uint32_t>(mesh.vertices.size());
        for (const glm::vec2 k : { glm::vec2(-1, -1), glm::vec2(1, -1), glm::vec2(1, 1), glm::vec2(-1, 1) }) {
            khy::ModelVertex vert;
            vert.position = c + (u * k.x + v * k.y) * 0.5f;
            vert.normal = f;
            mesh.vertices.push_back(vert);
        }
        mesh.indices.insert(mesh.indices.end(), { base, base + 1, base + 2, base, base + 2, base + 3 });
    }
    d.meshes.push_back(mesh);
    d.boundsMin = glm::vec3(0.0f);
    d.boundsMax = glm::vec3(1.0f);
    return d;
}

} // namespace

TEST(Impostor, EveryFrameIsTheNearestFrameToItsOwnDirection) {
    for (int n : { 2, 4, 8, 12 })
        for (int j = 0; j < n; ++j)
            for (int i = 0; i < n; ++i) {
                const glm::vec3 d = khy::impostorFrameDirection(i, j, n);
                EXPECT_NEAR(glm::length(d), 1.0f, 1e-5f);
                EXPECT_GE(d.y, 0.0f);
                EXPECT_EQ(khy::impostorFrameFor(d, n), glm::ivec2(i, j)) << n << " " << i << "," << j;
                glm::vec3 r, u;
                khy::impostorFrameBasis(d, r, u);
                EXPECT_NEAR(glm::dot(r, d), 0.0f, 1e-5f);
                EXPECT_NEAR(glm::dot(u, d), 0.0f, 1e-5f);
                EXPECT_NEAR(glm::dot(r, u), 0.0f, 1e-5f);
            }
    // Straight down from above is the middle frame; from below counts as the horizon.
    EXPECT_EQ(khy::impostorFrameFor({ 0, 1, 0 }, 9), glm::ivec2(4, 4));
    EXPECT_EQ(khy::impostorFrameFor({ 1, -1, 0 }, 9), khy::impostorFrameFor({ 1, 0, 0 }, 9));
}

// G894: the blend's three frames hold the nearest one, their weights sum to 1, and at a frame's own direction that frame counts fully.
TEST(Impostor, TheBlendOfThreeFramesHoldsTheNearestAndCountsItFullyAtItsOwnDirection) {
    const int n = 8;
    for (int i = 0; i < n; ++i)
        for (int j = 0; j < n; ++j) {
            const khy::ImpostorBlend b = khy::impostorBlendFor(khy::impostorFrameDirection(i, j, n), n);
            EXPECT_NEAR(b.weight.x + b.weight.y + b.weight.z, 1.0f, 1e-5f);
            float own = 0.0f;
            for (int k = 0; k < 3; ++k)
                if (b.frame[k] == glm::ivec2(i, j)) own += b.weight[k];
            EXPECT_NEAR(own, 1.0f, 1e-3f) << "frame " << i << "," << j;
        }
    // Between frames: every weight 0..1, and the frame impostorFrameFor picks is one of the three.
    for (int aStep = 0; 0.05f + float(aStep) * 0.37f < 6.28f; ++aStep) {
        const float a = 0.05f + float(aStep) * 0.37f;
        for (int eStep = 0; 0.05f + float(eStep) * 0.29f < 1.55f; ++eStep) {
            const float e = 0.05f + float(eStep) * 0.29f;
            const glm::vec3 d(std::cos(a) * std::cos(e), std::sin(e), std::sin(a) * std::cos(e));
            const khy::ImpostorBlend b = khy::impostorBlendFor(d, n);
            EXPECT_NEAR(b.weight.x + b.weight.y + b.weight.z, 1.0f, 1e-5f);
            bool nearest = false;
            for (int k = 0; k < 3; ++k) {
                EXPECT_GE(b.weight[k], -1e-5f);
                EXPECT_LE(b.weight[k], 1.0f + 1e-5f);
                nearest = nearest || b.frame[k] == khy::impostorFrameFor(d, n);
            }
            EXPECT_TRUE(nearest) << "angle " << a << " elevation " << e;
        }
    }
}

TEST(Impostor, AFrameShowsTheSideFacingItsCamera) {
    khy::ImpostorBakeOptions o;
    o.frames = 8;
    o.frameSize = 32;
    const ImpostorAtlas a = khy::bakeImpostor(cube(), o);
    ASSERT_EQ(a.size(), 256);
    EXPECT_FLOAT_EQ(a.radius, 0.5f * std::sqrt(3.0f));
    for (int j = 0; j < a.frames; ++j)
        for (int i = 0; i < a.frames; ++i) {
            // The middle pixel of each frame is the cube, red, its normal facing the camera's half.
            const size_t o4 = (static_cast<size_t>(j * a.frameSize + a.frameSize / 2) * static_cast<size_t>(a.size()) + static_cast<size_t>(i * a.frameSize + a.frameSize / 2)) * 4;
            EXPECT_EQ(a.albedo[o4 + 3], 255) << i << "," << j;
            EXPECT_GT(a.albedo[o4], 200);
            EXPECT_LT(a.albedo[o4 + 1], 10);
            const glm::vec3 n = glm::vec3(a.normal[o4], a.normal[o4 + 1], a.normal[o4 + 2]) / 255.0f * 2.0f - 1.0f;
            EXPECT_GT(glm::dot(n, khy::impostorFrameDirection(i, j, a.frames)), 0.0f) << i << "," << j;
            // A frame's corner is outside the cube: uncovered.
            const size_t c4 = (static_cast<size_t>(j * a.frameSize + 1) * static_cast<size_t>(a.size()) + static_cast<size_t>(i * a.frameSize + 1)) * 4;
            EXPECT_EQ(a.albedo[c4 + 3], 0);
        }
    // From straight above the cube shows its top: normal +y.
    const glm::ivec2 top = khy::impostorFrameFor({ 0, 1, 0 }, a.frames);
    const size_t t4 = (static_cast<size_t>(top.y * a.frameSize + a.frameSize / 2) * static_cast<size_t>(a.size()) + static_cast<size_t>(top.x * a.frameSize + a.frameSize / 2)) * 4;
    EXPECT_GT(a.normal[t4 + 1], 240);
}

// G894: the normal picture's alpha is depth towards the camera: from straight above, the cube's top (0.5 above the
// centre, radius sqrt(3)/2) reads 1 + 254 * (0.5 / radius * 0.5 + 0.5) = 201; the corner, not covered, stays 0.
TEST(Impostor, TheNormalPictureCarriesDepthTowardsTheCamera) {
    khy::ImpostorBakeOptions o;
    o.frames = 5; // an odd grid: its middle frame looks straight down
    o.frameSize = 16;
    const ImpostorAtlas a = khy::bakeImpostor(cube(), o);
    const glm::ivec2 top = khy::impostorFrameFor({ 0, 1, 0 }, a.frames);
    ASSERT_EQ(top, glm::ivec2(2, 2));
    const size_t side = static_cast<size_t>(a.size());
    const size_t mid = (static_cast<size_t>(top.y * a.frameSize + a.frameSize / 2) * side + static_cast<size_t>(top.x * a.frameSize + a.frameSize / 2)) * 4;
    const float expected = 1.0f + 254.0f * (0.5f / a.radius * 0.5f + 0.5f);
    EXPECT_NEAR(static_cast<float>(a.normal[mid + 3]), expected, 2.0f);
    const size_t corner = (static_cast<size_t>(top.y * a.frameSize + 1) * side + static_cast<size_t>(top.x * a.frameSize + 1)) * 4;
    EXPECT_EQ(a.normal[corner + 3], 0);
}

TEST(Impostor, BakingIsTheSameEveryTime) {
    khy::ImpostorBakeOptions o;
    o.frames = 4;
    o.frameSize = 16;
    const ImpostorAtlas a = khy::bakeImpostor(cube(), o), b = khy::bakeImpostor(cube(), o);
    EXPECT_EQ(a.albedo, b.albedo);
    EXPECT_EQ(a.normal, b.normal);
}

TEST(Impostor, FilesAreWrittenAndFoundAgain) {
    const std::filesystem::path dir = khy_test::tempRoot() / "khy_impostor_files";
    std::filesystem::create_directories(dir / "impostors");
    khy::ImpostorBakeOptions o;
    o.frames = 4;
    o.frameSize = 16;
    std::string error;
    ASSERT_TRUE(khy::saveImpostor(khy::bakeImpostor(cube(), o), dir / "impostors" / "SM_Crate", &error)) << error;
    const auto found = khy::findImpostor(dir / "models" / "SM_Crate.fbx", { dir / "impostors" });
    KHY_ASSERT_HAS_VALUE(found);
    EXPECT_EQ(found->frames, 4);
    EXPECT_EQ(found->frameSize, 16);
    EXPECT_NEAR(found->centre.y, 0.5f, 1e-6f);
    EXPECT_TRUE(found->depth); // G894: a new card says its normal picture carries depth
    EXPECT_TRUE(std::filesystem::exists(found->albedo));
    EXPECT_FALSE(khy::findImpostor(dir / "models" / "SM_Other.fbx", { dir / "impostors" }).has_value());
    std::filesystem::remove_all(dir);
}

// G109 (Kees 2026-11-26: the town's far trees "look good in shape but are untextured"): a card says how many of its
// materials were baked with their picture, so a game can leave out a card baked without the pictures it draws with.
TEST(Impostor, ACardSaysHowManyMaterialsWereBakedWithTheirPicture) {
    const std::filesystem::path dir = khy_test::tempRoot() / "khy_impostor_textured";
    std::filesystem::create_directories(dir);
    khy::ImpostorBakeOptions o;
    o.frames = 2;
    o.frameSize = 8;
    khy::ModelData missing = cube();
    missing.materials[0].albedoTexture = (dir / "not_there.png").string(); // named, not found: plain colour
    const khy::ImpostorAtlas plain = khy::bakeImpostor(missing, o);
    EXPECT_EQ(plain.texturedMaterials, 0);
    EXPECT_EQ(plain.plainMaterials, 1);
    std::string error;
    ASSERT_TRUE(khy::saveImpostor(plain, dir / "SM_Tree", &error)) << error;
    const auto found = khy::findImpostor(dir / "SM_Tree.fbx", {});
    KHY_ASSERT_HAS_VALUE(found);
    EXPECT_EQ(found->texturedMaterials, 0) << "a game drawing it with a picture leaves this card out";
    std::filesystem::remove_all(dir);
}

// G464: 25 model names are in several packs (SM_Env_Bush_01 is in 8). A card by file name alone was another pack's; the pack is in the name now,
// and a card's size has to be the model's.
TEST(Impostor, TheCardNameCarriesThePackSoTwoPacksCanShareAModelName) {
    namespace fs = std::filesystem;
    EXPECT_EQ(khy::impostorName("assets/synty/POLYGON_NatureBiomes_MeadowForest/FBX/SM_Env_Bush_01.fbx"), "POLYGON_NatureBiomes_MeadowForest__SM_Env_Bush_01");
    EXPECT_EQ(khy::impostorName("/x/Synty/POLYGON_NatureBiomes_AridDesert/SM_Env_Bush_01.fbx"), "POLYGON_NatureBiomes_AridDesert__SM_Env_Bush_01");
    EXPECT_NE(khy::impostorName("assets/synty/A/SM_Env_Bush_01.fbx"), khy::impostorName("assets/synty/B/SM_Env_Bush_01.fbx"));
    EXPECT_EQ(khy::impostorName("games/my_game/models/SM_Crate.fbx"), "SM_Crate"); // not a pack: the stem, as before
    // Found by the pack's name; the other pack's card is not taken.
    const fs::path dir = khy_test::tempRoot() / "khy_impostor_pack_test";
    fs::remove_all(dir);
    fs::create_directories(dir);
    const khy::ModelData model = cube();
    ASSERT_TRUE(khy::saveImpostor(khy::bakeImpostor(model), dir / khy::impostorName("assets/synty/A/SM_Env_Bush_01.fbx")));
    EXPECT_TRUE(khy::findImpostor("assets/synty/A/SM_Env_Bush_01.fbx", { dir }).has_value());
    EXPECT_FALSE(khy::findImpostor("assets/synty/B/SM_Env_Bush_01.fbx", { dir }).has_value());
    // A card baked under the plain stem (before the pack was in the name) is still found, and its size says whether it is this model's.
    ASSERT_TRUE(khy::saveImpostor(khy::bakeImpostor(model), dir / "SM_Env_Rock_01"));
    const auto old = khy::findImpostor("assets/synty/C/SM_Env_Rock_01.fbx", { dir });
    if (!old) FAIL() << "nothing there";
    EXPECT_TRUE(khy::impostorMatchesModel(*old, model));
    khy::ModelData bigger = model;
    bigger.boundsMin *= 3.0f;
    bigger.boundsMax *= 3.0f;
    EXPECT_FALSE(khy::impostorMatchesModel(*old, bigger)); // another model of the same name
    fs::remove_all(dir);
}

namespace {

// The cube as a skinned part of a one-bone rig whose rest pose lifts it by two metres (the file's rig, no clips).
khy::ModelData riggedCube() {
    khy::ModelData d = cube();
    khy::ModelBone bone;
    bone.localRest = glm::translate(glm::mat4(1.0f), glm::vec3(0.0f, 2.0f, 0.0f));
    d.bones.push_back(bone);
    for (khy::ModelMesh& m : d.meshes) {
        m.skinned = true;
        for (khy::ModelVertex& v : m.vertices) {
            v.joints = glm::uvec4(0u);
            v.weights = glm::vec4(1.0f, 0.0f, 0.0f, 0.0f);
        }
    }
    d.boundsMin = glm::vec3(0.0f, 2.0f, 0.0f); // taken at the rest pose, as finishModel does
    d.boundsMax = glm::vec3(1.0f, 3.0f, 1.0f);
    return d;
}

} // namespace

TEST(Impostor, ARigWithoutClipsIsStillAtItsRestPose) {
    khy::ModelData d = riggedCube();
    ASSERT_TRUE(khy::flattenToRestPose(d));
    EXPECT_TRUE(d.bones.empty());
    ASSERT_FALSE(d.meshes.empty());
    EXPECT_FALSE(d.meshes[0].skinned);
    float lowest = 1e9f, highest = -1e9f;
    for (const khy::ModelVertex& v : d.meshes[0].vertices) {
        lowest = std::min(lowest, v.position.y);
        highest = std::max(highest, v.position.y);
        EXPECT_EQ(v.weights, glm::vec4(0.0f));
    }
    EXPECT_FLOAT_EQ(lowest, 2.0f);
    EXPECT_FLOAT_EQ(highest, 3.0f);
    // The bounds the card is centred on are where the mesh is now.
    EXPECT_FLOAT_EQ(d.boundsMin.y, lowest);
    EXPECT_FLOAT_EQ(d.boundsMax.y, highest);
}

TEST(Impostor, ARigWithClipsOrBlendShapesStaysARig) {
    khy::ModelData withClip = riggedCube();
    withClip.animations.push_back({});
    EXPECT_FALSE(khy::flattenToRestPose(withClip));
    EXPECT_EQ(withClip.bones.size(), 1u);
    EXPECT_TRUE(withClip.meshes[0].skinned);
    khy::ModelData withMorph = riggedCube();
    withMorph.meshes[0].morphs.push_back({});
    EXPECT_FALSE(khy::flattenToRestPose(withMorph));
    EXPECT_FALSE(khy::flattenToRestPose(*std::make_unique<khy::ModelData>(cube()))); // no bones: nothing to do
}

TEST(Impostor, ARigWithoutClipsGetsACardOnceItIsStill) {
    khy::ImpostorBakeOptions o;
    o.frames = 4;
    o.frameSize = 16;
    khy::ModelData d = riggedCube();
    const ImpostorAtlas before = khy::bakeImpostor(d, o);
    EXPECT_EQ(before.texturedMaterials + before.plainMaterials, 0); // skinned parts are left out: an empty card
    ASSERT_TRUE(khy::flattenToRestPose(d));
    const ImpostorAtlas after = khy::bakeImpostor(d, o);
    EXPECT_EQ(after.plainMaterials, 1);
    const size_t mid = (static_cast<size_t>(1 * after.frameSize + after.frameSize / 2) * static_cast<size_t>(after.size()) + static_cast<size_t>(1 * after.frameSize + after.frameSize / 2)) * 4;
    EXPECT_EQ(after.albedo[mid + 3], 255);
    EXPECT_GT(after.albedo[mid], 200);
}

// G487: a card baked of a house while the game runs names its own switch size, so the house is a card from about 150 m and not
// past the draw distance: the mesh levels under that size are stepped over, and a card without one keeps the old rule.
TEST(Impostor, AHouseCardTakesOverAtItsOwnSize) {
    const std::vector<float> levels = { 0.18f, 0.07f, 0.03f };
    const std::vector<float> plain = khy::impostorSwitches(levels, 0.02f, 0.0f);
    ASSERT_EQ(plain.size(), 4u);
    EXPECT_FLOAT_EQ(plain[3], 0.02f) << "the engine's card size, after the last level";
    const std::vector<float> own = khy::impostorSwitches(levels, 0.02f, 0.12f);
    ASSERT_EQ(own.size(), 4u);
    EXPECT_FLOAT_EQ(own[0], 0.18f);
    EXPECT_FLOAT_EQ(own[1], 0.12f);
    EXPECT_FLOAT_EQ(own[3], 0.12f);
    const int card = static_cast<int>(own.size()); // the level after the mesh levels (ModelModule::impostorLevel)
    EXPECT_EQ(khy::selectLod(own, 0.10f, 0), card) << "under its own size: the card at once, past the levels under it";
    EXPECT_EQ(khy::selectLod(own, 0.15f, card), 1) << "back over it: the first mesh level";
    EXPECT_EQ(khy::selectLod(plain, 0.10f, 0), 1) << "the same size without its own: a mesh level";

    const std::filesystem::path dir = khy_test::tempRoot() / "khy_impostor_switch";
    std::filesystem::create_directories(dir);
    khy::ImpostorBakeOptions o;
    o.frames = 2;
    o.frameSize = 8;
    khy::ImpostorAtlas atlas = khy::bakeImpostor(cube(), o);
    atlas.switchAt = 0.12f;
    std::string error;
    ASSERT_TRUE(khy::saveImpostor(atlas, dir / "town1_house", &error)) << error;
    const auto found = khy::findImpostor(dir / "town1_house.obj", {});
    KHY_ASSERT_HAS_VALUE(found);
    EXPECT_FLOAT_EQ(found->switchAt, 0.12f);
    std::filesystem::remove_all(dir);
}
