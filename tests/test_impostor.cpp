// Impostors (ENG-F62): the offline baker's frames, layout and files.
#include "kke/Impostor.h"

#include <gtest/gtest.h>

#include <cmath>
#include <filesystem>
#include "TestOptional.h"

using kke::ImpostorAtlas;

namespace {

// A unit cube from (0,0,0) to (1,1,1), one material: red.
kke::ModelData cube() {
    kke::ModelData d;
    kke::ModelMaterial m;
    m.baseColor = { 1.0f, 0.0f, 0.0f };
    d.materials.push_back(m);
    kke::ModelMesh mesh;
    const glm::vec3 n[6] = { { 1, 0, 0 }, { -1, 0, 0 }, { 0, 1, 0 }, { 0, -1, 0 }, { 0, 0, 1 }, { 0, 0, -1 } };
    for (const glm::vec3& f : n) {
        const glm::vec3 u = std::abs(f.y) > 0.5f ? glm::vec3(1, 0, 0) : glm::vec3(0, 1, 0), v = glm::cross(f, u);
        const glm::vec3 c = glm::vec3(0.5f) + f * 0.5f;
        const uint32_t base = static_cast<uint32_t>(mesh.vertices.size());
        for (const glm::vec2 k : { glm::vec2(-1, -1), glm::vec2(1, -1), glm::vec2(1, 1), glm::vec2(-1, 1) }) {
            kke::ModelVertex vert;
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
                const glm::vec3 d = kke::impostorFrameDirection(i, j, n);
                EXPECT_NEAR(glm::length(d), 1.0f, 1e-5f);
                EXPECT_GE(d.y, 0.0f);
                EXPECT_EQ(kke::impostorFrameFor(d, n), glm::ivec2(i, j)) << n << " " << i << "," << j;
                glm::vec3 r, u;
                kke::impostorFrameBasis(d, r, u);
                EXPECT_NEAR(glm::dot(r, d), 0.0f, 1e-5f);
                EXPECT_NEAR(glm::dot(u, d), 0.0f, 1e-5f);
                EXPECT_NEAR(glm::dot(r, u), 0.0f, 1e-5f);
            }
    // Straight down from above is the middle frame; from below counts as the horizon.
    EXPECT_EQ(kke::impostorFrameFor({ 0, 1, 0 }, 9), glm::ivec2(4, 4));
    EXPECT_EQ(kke::impostorFrameFor({ 1, -1, 0 }, 9), kke::impostorFrameFor({ 1, 0, 0 }, 9));
}

TEST(Impostor, AFrameShowsTheSideFacingItsCamera) {
    kke::ImpostorBakeOptions o;
    o.frames = 8;
    o.frameSize = 32;
    const ImpostorAtlas a = kke::bakeImpostor(cube(), o);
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
            EXPECT_GT(glm::dot(n, kke::impostorFrameDirection(i, j, a.frames)), 0.0f) << i << "," << j;
            // A frame's corner is outside the cube: uncovered.
            const size_t c4 = (static_cast<size_t>(j * a.frameSize + 1) * static_cast<size_t>(a.size()) + static_cast<size_t>(i * a.frameSize + 1)) * 4;
            EXPECT_EQ(a.albedo[c4 + 3], 0);
        }
    // From straight above the cube shows its top: normal +y.
    const glm::ivec2 top = kke::impostorFrameFor({ 0, 1, 0 }, a.frames);
    const size_t t4 = (static_cast<size_t>(top.y * a.frameSize + a.frameSize / 2) * static_cast<size_t>(a.size()) + static_cast<size_t>(top.x * a.frameSize + a.frameSize / 2)) * 4;
    EXPECT_GT(a.normal[t4 + 1], 240);
}

TEST(Impostor, BakingIsTheSameEveryTime) {
    kke::ImpostorBakeOptions o;
    o.frames = 4;
    o.frameSize = 16;
    const ImpostorAtlas a = kke::bakeImpostor(cube(), o), b = kke::bakeImpostor(cube(), o);
    EXPECT_EQ(a.albedo, b.albedo);
    EXPECT_EQ(a.normal, b.normal);
}

TEST(Impostor, FilesAreWrittenAndFoundAgain) {
    const std::filesystem::path dir = std::filesystem::temp_directory_path() / "kke_impostor_files";
    std::filesystem::create_directories(dir / "impostors");
    kke::ImpostorBakeOptions o;
    o.frames = 4;
    o.frameSize = 16;
    std::string error;
    ASSERT_TRUE(kke::saveImpostor(kke::bakeImpostor(cube(), o), dir / "impostors" / "SM_Crate", &error)) << error;
    const auto found = kke::findImpostor(dir / "models" / "SM_Crate.fbx", { dir / "impostors" });
    KKE_ASSERT_HAS_VALUE(found);
    EXPECT_EQ(found->frames, 4);
    EXPECT_EQ(found->frameSize, 16);
    EXPECT_NEAR(found->centre.y, 0.5f, 1e-6f);
    EXPECT_TRUE(std::filesystem::exists(found->albedo));
    EXPECT_FALSE(kke::findImpostor(dir / "models" / "SM_Other.fbx", { dir / "impostors" }).has_value());
    std::filesystem::remove_all(dir);
}

// G109 (Kees 2026-11-26: the town's far trees "look good in shape but are untextured"): a card says how many of its
// materials were baked with their picture, so a game can leave out a card baked without the pictures it draws with.
TEST(Impostor, ACardSaysHowManyMaterialsWereBakedWithTheirPicture) {
    const std::filesystem::path dir = std::filesystem::temp_directory_path() / "kke_impostor_textured";
    std::filesystem::create_directories(dir);
    kke::ImpostorBakeOptions o;
    o.frames = 2;
    o.frameSize = 8;
    kke::ModelData missing = cube();
    missing.materials[0].albedoTexture = (dir / "not_there.png").string(); // named, not found: plain colour
    const kke::ImpostorAtlas plain = kke::bakeImpostor(missing, o);
    EXPECT_EQ(plain.texturedMaterials, 0);
    EXPECT_EQ(plain.plainMaterials, 1);
    std::string error;
    ASSERT_TRUE(kke::saveImpostor(plain, dir / "SM_Tree", &error)) << error;
    const auto found = kke::findImpostor(dir / "SM_Tree.fbx", {});
    KKE_ASSERT_HAS_VALUE(found);
    EXPECT_EQ(found->texturedMaterials, 0) << "a game drawing it with a picture warns that this card is plain";
    std::filesystem::remove_all(dir);
}
