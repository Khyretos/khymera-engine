// HLOD baking (kke/Hlod.h, task 72b).
#include "kke/Hlod.h"

#include <glm/gtc/matrix_transform.hpp>
#include <gtest/gtest.h>

#include <stb_image_write.h>

#include <cmath>
#include <filesystem>
#include <fstream>
#include <utility>

namespace {

// A flat n x n grid of quads in the XZ plane, one material, facing up.
kke::ModelData gridModel(int n, const char* material) {
    kke::ModelData m;
    kke::ModelMaterial mat;
    mat.name = material;
    m.materials.push_back(mat);
    kke::ModelMesh mesh;
    mesh.name = "grid";
    for (int z = 0; z <= n; ++z)
        for (int x = 0; x <= n; ++x) {
            kke::ModelVertex v;
            v.position = glm::vec3(float(x), 0.0f, float(z));
            v.uv = glm::vec2(float(x) / float(n), float(z) / float(n));
            mesh.vertices.push_back(v);
        }
    for (int z = 0; z < n; ++z)
        for (int x = 0; x < n; ++x) {
            const uint32_t a = uint32_t(z * (n + 1) + x), b = a + 1, c = a + uint32_t(n + 1), d = c + 1;
            for (uint32_t i : { a, c, b, b, c, d }) mesh.indices.push_back(i);
        }
    m.meshes.push_back(std::move(mesh));
    return m;
}

} // namespace

TEST(Hlod, ItemsAreMergedWhereTheyStandAndSameMaterialPartsBecomeOne) {
    const kke::ModelData a = gridModel(4, "stone"), b = gridModel(4, "stone"), c = gridModel(4, "wood");
    std::vector<kke::HlodItem> items = { { &a, glm::mat4(1.0f) }, { &b, glm::translate(glm::mat4(1.0f), glm::vec3(100.0f, 0.0f, 0.0f)) }, { &c, glm::translate(glm::mat4(1.0f), glm::vec3(0.0f, 5.0f, 0.0f)) } };
    size_t skipped = 9;
    const kke::ModelData merged = kke::hlodMerge(items, &skipped);
    EXPECT_EQ(skipped, 0u);
    EXPECT_EQ(merged.materials.size(), 2u);
    EXPECT_EQ(merged.meshes.size(), 2u); // stone (two models) and wood
    EXPECT_EQ(merged.triangleCount(), 3u * 32u);
    EXPECT_FLOAT_EQ(merged.boundsMax.x, 104.0f);
    EXPECT_FLOAT_EQ(merged.boundsMax.y, 5.0f);
}

TEST(Hlod, SkinnedModelsAndMissingOnesAreLeftOut) {
    kke::ModelData skinned = gridModel(2, "skin");
    skinned.meshes[0].skinned = true;
    skinned.bones.push_back({ "root", -1, glm::mat4(1.0f), glm::mat4(1.0f) });
    const kke::ModelData ok = gridModel(2, "stone");
    std::vector<kke::HlodItem> items = { { &skinned, glm::mat4(1.0f) }, { nullptr, glm::mat4(1.0f) }, { &ok, glm::mat4(1.0f) } };
    const kke::HlodResult r = kke::hlodBake(items, {});
    EXPECT_EQ(r.items, 1u);
    EXPECT_EQ(r.skipped, 2u);
    EXPECT_EQ(r.trianglesBefore, 8u);
}

TEST(Hlod, AMirroredPlacementKeepsTrianglesFacingOutward) {
    const kke::ModelData a = gridModel(2, "stone");
    std::vector<kke::HlodItem> items = { { &a, glm::scale(glm::mat4(1.0f), glm::vec3(-1.0f, 1.0f, 1.0f)) } };
    const kke::ModelData merged = kke::hlodMerge(items);
    const kke::ModelMesh& m = merged.meshes[0];
    for (size_t i = 0; i + 2 < m.indices.size(); i += 3) {
        const glm::vec3 n = glm::cross(m.vertices[m.indices[i + 1]].position - m.vertices[m.indices[i]].position, m.vertices[m.indices[i + 2]].position - m.vertices[m.indices[i]].position);
        EXPECT_GT(n.y, 0.0f); // still faces up like the original
    }
}

TEST(Hlod, BakingKeepsAboutTheRatioAndTheShape) {
    const kke::ModelData a = gridModel(32, "stone"); // 2048 triangles
    std::vector<kke::HlodItem> items = { { &a, glm::mat4(1.0f) } };
    kke::HlodOptions o;
    o.ratio = 0.1f;
    const kke::HlodResult r = kke::hlodBake(items, o);
    EXPECT_EQ(r.trianglesBefore, 2048u);
    EXPECT_LT(r.trianglesAfter, 600u);
    EXPECT_GT(r.trianglesAfter, 0u);
    EXPECT_FLOAT_EQ(r.model.boundsMax.x, 32.0f);
    EXPECT_FLOAT_EQ(r.model.boundsMax.z, 32.0f);
}

TEST(Hlod, FlatColoursJoinPartsThatEndUpTheSameColour) {
    const kke::ModelData a = gridModel(4, "stone"), c = gridModel(4, "wood"); // both default colour, no texture
    std::vector<kke::HlodItem> items = { { &a, glm::mat4(1.0f) }, { &c, glm::mat4(1.0f) } };
    kke::HlodOptions o;
    o.ratio = 1.0f;
    o.flatColours = true;
    const kke::HlodResult r = kke::hlodBake(items, o);
    EXPECT_EQ(r.partsBefore, 2u);
    EXPECT_EQ(r.model.meshes.size(), 1u);
    EXPECT_EQ(r.model.materials.size(), 1u);
    EXPECT_EQ(r.model.triangleCount(), 64u);
}

TEST(Hlod, AnAtlasGivesEachMaterialACellAndJoinsTheParts) {
    kke::ModelData a = gridModel(2, "red"), b = gridModel(2, "blue");
    a.materials[0].baseColor = glm::vec3(1.0f, 0.0f, 0.0f);
    b.materials[0].baseColor = glm::vec3(0.0f, 0.0f, 1.0f);
    std::vector<kke::HlodItem> items = { { &a, glm::mat4(1.0f) }, { &b, glm::translate(glm::mat4(1.0f), glm::vec3(10.0f, 0.0f, 0.0f)) } };
    kke::HlodOptions o;
    o.ratio = 1.0f;
    o.atlas = true;
    o.atlasCell = 8;
    const kke::HlodResult r = kke::hlodBake(items, o);
    ASSERT_FALSE(r.atlas.empty());
    EXPECT_EQ(r.atlas.width, 16);
    EXPECT_EQ(r.atlas.height, 8);
    EXPECT_EQ(r.model.meshes.size(), 1u) << "both materials are one part now";
    EXPECT_EQ(r.model.materials.size(), 1u);
    EXPECT_EQ(r.model.materials[0].albedoTexture, "@atlas");
    EXPECT_EQ(r.model.triangleCount(), 16u);
    const auto px = [&](int x, int y) { return &r.atlas.rgba[(size_t(y) * size_t(r.atlas.width) + size_t(x)) * 4]; };
    EXPECT_EQ(px(2, 2)[0], 255) << "the first cell is red";
    EXPECT_EQ(px(2, 2)[2], 0);
    EXPECT_EQ(px(10, 2)[2], 255) << "the second cell is blue";
    // every vertex looks into the cell of its own material
    for (const kke::ModelVertex& v : r.model.meshes[0].vertices) {
        const bool leftCell = v.position.x < 5.0f;
        EXPECT_EQ(v.uv.x < 0.5f, leftCell);
    }
}

TEST(Hlod, AnAtlasKeepsTheTextureAndScalesItToTheCell) {
    const std::filesystem::path png = std::filesystem::temp_directory_path() / "kke_hlod_atlas_tex.png";
    const unsigned char pixels[4 * 4] = { 255, 0, 0, 255, 0, 255, 0, 255, 0, 0, 255, 255, 255, 255, 255, 255 }; // 2x2: red green / blue white
    ASSERT_NE(stbi_write_png(png.string().c_str(), 2, 2, 4, pixels, 8), 0);
    kke::ModelData a = gridModel(1, "tex");
    a.materials[0].albedoTexture = png.string();
    std::vector<kke::HlodItem> items = { { &a, glm::mat4(1.0f) } };
    kke::HlodOptions o;
    o.ratio = 1.0f;
    o.atlas = true;
    o.atlasCell = 8;
    kke::HlodResult r = kke::hlodBake(items, o);
    ASSERT_FALSE(r.atlas.empty());
    const auto px = [&](int x, int y) { return &r.atlas.rgba[(size_t(y) * size_t(r.atlas.width) + size_t(x)) * 4]; };
    EXPECT_EQ(px(1, 1)[0], 255) << "top left of the cell is the red texel";
    EXPECT_EQ(px(1, 1)[1], 0);
    EXPECT_EQ(px(6, 1)[1], 255) << "top right is green";
    EXPECT_EQ(px(1, 6)[2], 255) << "bottom left is blue";
    const std::filesystem::path out = std::filesystem::temp_directory_path() / "kke_hlod_atlas_out.png";
    std::string err;
    ASSERT_TRUE(kke::hlodWriteAtlas(r, out, &err)) << err;
    EXPECT_EQ(r.model.materials.back().albedoTexture, out.string());
    EXPECT_TRUE(std::filesystem::is_regular_file(out));
}

#ifndef KKE_TEST_NO_LOADMODEL
TEST(Hlod, ObjWrittenCanBeRead) {
    const kke::ModelData a = gridModel(4, "stone");
    std::vector<kke::HlodItem> items = { { &a, glm::mat4(1.0f) } };
    const kke::HlodResult r = kke::hlodBake(items, { .ratio = 1.0f });
    const std::filesystem::path f = std::filesystem::temp_directory_path() / "kke_hlod_test" / "cell.obj";
    std::string err;
    ASSERT_TRUE(kke::hlodWriteObj(r.model, f, &err)) << err;
    EXPECT_TRUE(std::filesystem::is_regular_file(f));
    EXPECT_TRUE(std::filesystem::is_regular_file(std::filesystem::path(f).replace_extension(".mtl")));
    const kke::ModelData back = kke::loadModel(f.string());
    EXPECT_EQ(back.triangleCount(), r.model.triangleCount());
}
#endif

// A leaf material keeps its own cut-out picture; the MTL must name it beside the OBJ, never by an absolute path
// (the loader reads map_Kd from the OBJ's folder, so "/media/..." became "hlod/media/...": the 72f PC run).
TEST(Hlod, ATextureFromElsewhereIsCopiedBesideTheObj) {
    namespace fs = std::filesystem;
    const fs::path src = fs::temp_directory_path() / "kke_hlod_leafsrc";
    const fs::path dir = fs::temp_directory_path() / "kke_hlod_leafout";
    fs::remove_all(dir);
    fs::create_directories(src);
    const unsigned char px[4] = { 40, 160, 40, 255 };
    ASSERT_NE(stbi_write_png((src / "leaf.png").string().c_str(), 1, 1, 4, px, 4), 0);
    kke::ModelData a = gridModel(2, "leaf");
    a.materials[0].albedoTexture = fs::absolute(src / "leaf.png").string();
    std::vector<kke::HlodItem> items = { { &a, glm::mat4(1.0f) } };
    const kke::HlodResult r = kke::hlodBake(items, { .ratio = 1.0f });
    std::string err;
    ASSERT_TRUE(kke::hlodWriteObj(r.model, dir / "cell.obj", &err)) << err;
    EXPECT_TRUE(fs::is_regular_file(dir / "leaf.png"));
    std::ifstream mtl(dir / "cell.mtl");
    std::string line, mapKd;
    while (std::getline(mtl, line))
        if (line.rfind("map_Kd ", 0) == 0) mapKd = line.substr(7);
    EXPECT_EQ(mapKd, "leaf.png");
}
