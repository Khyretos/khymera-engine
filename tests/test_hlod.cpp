// HLOD baking (khy/Hlod.h, task 72b).
#include "TestEnv.h"
#include "khy/Hlod.h"

#include <glm/gtc/matrix_transform.hpp>
#include <gtest/gtest.h>

#include <stb_image_write.h>

#include <cmath>
#include <filesystem>
#include <fstream>
#include <span>
#include <utility>

namespace {

// A flat n x n grid of quads in the XZ plane, one material, facing up.
khy::ModelData gridModel(int n, const char* material) {
    khy::ModelData m;
    khy::ModelMaterial mat;
    mat.name = material;
    m.materials.push_back(mat);
    khy::ModelMesh mesh;
    mesh.name = "grid";
    for (int z = 0; z <= n; ++z)
        for (int x = 0; x <= n; ++x) {
            khy::ModelVertex v;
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
    const khy::ModelData a = gridModel(4, "stone"), b = gridModel(4, "stone"), c = gridModel(4, "wood");
    std::vector<khy::HlodItem> items = { { &a, glm::mat4(1.0f) }, { &b, glm::translate(glm::mat4(1.0f), glm::vec3(100.0f, 0.0f, 0.0f)) }, { &c, glm::translate(glm::mat4(1.0f), glm::vec3(0.0f, 5.0f, 0.0f)) } };
    size_t skipped = 9;
    const khy::ModelData merged = khy::hlodMerge(items, &skipped);
    EXPECT_EQ(skipped, 0u);
    EXPECT_EQ(merged.materials.size(), 2u);
    EXPECT_EQ(merged.meshes.size(), 2u); // stone (two models) and wood
    EXPECT_EQ(merged.triangleCount(), 3u * 32u);
    EXPECT_FLOAT_EQ(merged.boundsMax.x, 104.0f);
    EXPECT_FLOAT_EQ(merged.boundsMax.y, 5.0f);
}

TEST(Hlod, SkinnedModelsAndMissingOnesAreLeftOut) {
    khy::ModelData skinned = gridModel(2, "skin");
    skinned.meshes[0].skinned = true;
    skinned.bones.push_back({ "root", -1, glm::mat4(1.0f), glm::mat4(1.0f) });
    const khy::ModelData ok = gridModel(2, "stone");
    std::vector<khy::HlodItem> items = { { &skinned, glm::mat4(1.0f) }, { nullptr, glm::mat4(1.0f) }, { &ok, glm::mat4(1.0f) } };
    const khy::HlodResult r = khy::hlodBake(items, {});
    EXPECT_EQ(r.items, 1u);
    EXPECT_EQ(r.skipped, 2u);
    EXPECT_EQ(r.trianglesBefore, 8u);
}

TEST(Hlod, AMirroredPlacementKeepsTrianglesFacingOutward) {
    const khy::ModelData a = gridModel(2, "stone");
    std::vector<khy::HlodItem> items = { { &a, glm::scale(glm::mat4(1.0f), glm::vec3(-1.0f, 1.0f, 1.0f)) } };
    const khy::ModelData merged = khy::hlodMerge(items);
    const khy::ModelMesh& m = merged.meshes[0];
    for (size_t i = 0; i + 2 < m.indices.size(); i += 3) {
        const glm::vec3 n = glm::cross(m.vertices[m.indices[i + 1]].position - m.vertices[m.indices[i]].position, m.vertices[m.indices[i + 2]].position - m.vertices[m.indices[i]].position);
        EXPECT_GT(n.y, 0.0f); // still faces up like the original
    }
}

TEST(Hlod, BakingKeepsAboutTheRatioAndTheShape) {
    const khy::ModelData a = gridModel(32, "stone"); // 2048 triangles
    std::vector<khy::HlodItem> items = { { &a, glm::mat4(1.0f) } };
    khy::HlodOptions o;
    o.ratio = 0.1f;
    const khy::HlodResult r = khy::hlodBake(items, o);
    EXPECT_EQ(r.trianglesBefore, 2048u);
    EXPECT_LT(r.trianglesAfter, 600u);
    EXPECT_GT(r.trianglesAfter, 0u);
    EXPECT_FLOAT_EQ(r.model.boundsMax.x, 32.0f);
    EXPECT_FLOAT_EQ(r.model.boundsMax.z, 32.0f);
}

TEST(Hlod, FlatColoursJoinPartsThatEndUpTheSameColour) {
    const khy::ModelData a = gridModel(4, "stone"), c = gridModel(4, "wood"); // both default colour, no texture
    std::vector<khy::HlodItem> items = { { &a, glm::mat4(1.0f) }, { &c, glm::mat4(1.0f) } };
    khy::HlodOptions o;
    o.ratio = 1.0f;
    o.flatColours = true;
    const khy::HlodResult r = khy::hlodBake(items, o);
    EXPECT_EQ(r.partsBefore, 2u);
    EXPECT_EQ(r.model.meshes.size(), 1u);
    EXPECT_EQ(r.model.materials.size(), 1u);
    EXPECT_EQ(r.model.triangleCount(), 64u);
}

// G757: a palette texture (Synty's swatch atlas) keeps its colours apart: each triangle takes the texel under its UVs.
TEST(Hlod, FlatColoursTakeEachTrianglesOwnTexelSoAPaletteKeepsItsColours) {
    const std::filesystem::path png = khy_test::tempRoot() / "khy_hlod_palette.png";
    const unsigned char pixels[2 * 4] = { 255, 0, 0, 255, 0, 0, 255, 255 }; // 2x1: red | blue
    ASSERT_NE(stbi_write_png(png.string().c_str(), 2, 1, 4, pixels, 8), 0);
    khy::ModelData a = gridModel(4, "palette"); // u = x / 4: the left two columns sit on red, the right two on blue
    a.materials[0].albedoTexture = png.string();
    std::vector<khy::HlodItem> items = { { &a, glm::mat4(1.0f) } };
    khy::HlodOptions o;
    o.ratio = 1.0f;
    o.flatColours = true;
    const khy::HlodResult r = khy::hlodBake(items, o);
    ASSERT_EQ(r.model.materials.size(), 2u);
    ASSERT_EQ(r.model.meshes.size(), 2u);
    bool red = false, blue = false;
    for (const khy::ModelMesh& m : r.model.meshes) {
        const glm::vec3 c = r.model.materials[m.material].baseColor;
        EXPECT_TRUE(r.model.materials[m.material].albedoTexture.empty());
        EXPECT_EQ(m.indices.size(), 16u * 3u);
        for (const khy::ModelVertex& v : m.vertices) {
            if (c.r > 0.9f) {
                EXPECT_LE(v.position.x, 2.0f) << "red is the left half";
            }
            if (c.b > 0.9f) {
                EXPECT_GE(v.position.x, 2.0f) << "blue is the right half";
            }
        }
        red = red || (c.r > 0.9f && c.b < 0.1f);
        blue = blue || (c.b > 0.9f && c.r < 0.1f);
    }
    EXPECT_TRUE(red);
    EXPECT_TRUE(blue);
    // The old way: one average for the whole picture, one part.
    o.texelColours = false;
    const khy::HlodResult old = khy::hlodBake(items, o);
    EXPECT_EQ(old.model.meshes.size(), 1u);
    // A cap of one colour: everything joins the most used one.
    o.texelColours = true;
    o.maxColours = 1;
    EXPECT_EQ(khy::hlodBake(items, o).model.meshes.size(), 1u);
}

TEST(Hlod, AnAtlasGivesEachMaterialACellAndJoinsTheParts) {
    khy::ModelData a = gridModel(2, "red"), b = gridModel(2, "blue");
    a.materials[0].baseColor = glm::vec3(1.0f, 0.0f, 0.0f);
    b.materials[0].baseColor = glm::vec3(0.0f, 0.0f, 1.0f);
    std::vector<khy::HlodItem> items = { { &a, glm::mat4(1.0f) }, { &b, glm::translate(glm::mat4(1.0f), glm::vec3(10.0f, 0.0f, 0.0f)) } };
    khy::HlodOptions o;
    o.ratio = 1.0f;
    o.atlas = true;
    o.atlasCell = 8;
    const khy::HlodResult r = khy::hlodBake(items, o);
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
    for (const khy::ModelVertex& v : r.model.meshes[0].vertices) {
        const bool leftCell = v.position.x < 5.0f;
        EXPECT_EQ(v.uv.x < 0.5f, leftCell);
    }
}

TEST(Hlod, AnAtlasKeepsTheTextureAndScalesItToTheCell) {
    const std::filesystem::path png = khy_test::tempRoot() / "khy_hlod_atlas_tex.png";
    const unsigned char pixels[4 * 4] = { 255, 0, 0, 255, 0, 255, 0, 255, 0, 0, 255, 255, 255, 255, 255, 255 }; // 2x2: red green / blue white
    ASSERT_NE(stbi_write_png(png.string().c_str(), 2, 2, 4, pixels, 8), 0);
    khy::ModelData a = gridModel(1, "tex");
    a.materials[0].albedoTexture = png.string();
    std::vector<khy::HlodItem> items = { { &a, glm::mat4(1.0f) } };
    khy::HlodOptions o;
    o.ratio = 1.0f;
    o.atlas = true;
    o.atlasCell = 8;
    khy::HlodResult r = khy::hlodBake(items, o);
    ASSERT_FALSE(r.atlas.empty());
    const auto px = [&](int x, int y) { return &r.atlas.rgba[(size_t(y) * size_t(r.atlas.width) + size_t(x)) * 4]; };
    EXPECT_EQ(px(1, 1)[0], 255) << "top left of the cell is the red texel";
    EXPECT_EQ(px(1, 1)[1], 0);
    EXPECT_EQ(px(6, 1)[1], 255) << "top right is green";
    EXPECT_EQ(px(1, 6)[2], 255) << "bottom left is blue";
    const std::filesystem::path out = khy_test::tempRoot() / "khy_hlod_atlas_out.png";
    std::string err;
    ASSERT_TRUE(khy::hlodWriteAtlas(r, out, &err)) << err;
    EXPECT_EQ(r.model.materials.back().albedoTexture, out.string());
    EXPECT_TRUE(std::filesystem::is_regular_file(out));
}

#ifndef KHY_TEST_NO_LOADMODEL
TEST(Hlod, ObjWrittenCanBeRead) {
    const khy::ModelData a = gridModel(4, "stone");
    std::vector<khy::HlodItem> items = { { &a, glm::mat4(1.0f) } };
    const khy::HlodResult r = khy::hlodBake(items, { .ratio = 1.0f });
    const std::filesystem::path f = khy_test::tempRoot() / "khy_hlod_test" / "cell.obj";
    std::string err;
    ASSERT_TRUE(khy::hlodWriteObj(r.model, f, &err)) << err;
    EXPECT_TRUE(std::filesystem::is_regular_file(f));
    EXPECT_TRUE(std::filesystem::is_regular_file(std::filesystem::path(f).replace_extension(".mtl")));
    const khy::ModelData back = khy::loadModel(f.string());
    EXPECT_EQ(back.triangleCount(), r.model.triangleCount());
}
#endif

// A leaf material keeps its own cut-out picture; the MTL must name it beside the OBJ, never by an absolute path
// (the loader reads map_Kd from the OBJ's folder, so "/media/..." became "hlod/media/...": the 72f PC run).
TEST(Hlod, ATextureFromElsewhereIsCopiedBesideTheObj) {
    namespace fs = std::filesystem;
    const fs::path src = khy_test::tempRoot() / "khy_hlod_leafsrc";
    const fs::path dir = khy_test::tempRoot() / "khy_hlod_leafout";
    fs::remove_all(dir);
    fs::create_directories(src);
    const unsigned char px[4] = { 40, 160, 40, 255 };
    ASSERT_NE(stbi_write_png((src / "leaf.png").string().c_str(), 1, 1, 4, px, 4), 0);
    khy::ModelData a = gridModel(2, "leaf");
    a.materials[0].albedoTexture = fs::absolute(src / "leaf.png").string();
    std::vector<khy::HlodItem> items = { { &a, glm::mat4(1.0f) } };
    const khy::HlodResult r = khy::hlodBake(items, { .ratio = 1.0f });
    std::string err;
    ASSERT_TRUE(khy::hlodWriteObj(r.model, dir / "cell.obj", &err)) << err;
    EXPECT_TRUE(fs::is_regular_file(dir / "leaf.png"));
    std::ifstream mtl(dir / "cell.mtl");
    std::string line, mapKd;
    while (std::getline(mtl, line))
        if (line.rfind("map_Kd ", 0) == 0) mapKd = line.substr(7);
    EXPECT_EQ(mapKd, "leaf.png");
}

// G430: a far house stand-in is baked without prune and with a tight error (ScriptBreakablesBake.cpp), because prune dropped the walls of a
// house of thin disconnected boxes and left only the glass. Twelve thin walls and slabs in one colour keep their surface.
TEST(Hlod, ThinDisconnectedBoxesKeepTheirSurfaceWithoutPrune) {
    khy::ModelData m;
    khy::ModelMaterial mat;
    mat.name = "plaster";
    m.materials.push_back(mat);
    khy::ModelMesh mesh;
    mesh.name = "house";
    const glm::vec3 half[12] = { { 5, 1.5f, 0.05f }, { 5, 1.5f, 0.05f }, { 0.05f, 1.5f, 4 }, { 0.05f, 1.5f, 4 }, { 5, 0.05f, 4 }, { 5, 0.05f, 4 },
                                 { 3, 0.05f, 4 }, { 3, 0.05f, 4 }, { 1, 1, 0.05f }, { 1, 1, 0.05f }, { 0.05f, 1, 1 }, { 0.05f, 1, 1 } };
    for (int k = 0; k < 12; ++k) {
        const glm::vec3 c(float(k) * 3.0f, float(k % 3) * 2.0f, float(k % 4) * 2.5f), h = half[k];
        const uint32_t base = uint32_t(mesh.vertices.size());
        for (int i = 0; i < 8; ++i) {
            khy::ModelVertex v;
            v.position = c + glm::vec3((i & 1) ? h.x : -h.x, (i & 2) ? h.y : -h.y, (i & 4) ? h.z : -h.z);
            v.uv = glm::vec2(float(i & 1), float((i >> 1) & 1));
            mesh.vertices.push_back(v);
        }
        const uint32_t f[36] = { 0, 2, 1, 1, 2, 3, 4, 5, 6, 5, 7, 6, 0, 1, 4, 1, 5, 4, 2, 6, 3, 3, 6, 7, 0, 4, 2, 2, 4, 6, 1, 3, 5, 3, 7, 5 };
        for (uint32_t i : f) mesh.indices.push_back(base + i);
    }
    m.meshes.push_back(std::move(mesh));
    auto area = [](const khy::ModelData& d) {
        double a = 0.0;
        for (const khy::ModelMesh& me : d.meshes)
            for (size_t i = 0; i + 2 < me.indices.size(); i += 3)
                a += 0.5 * double(glm::length(glm::cross(me.vertices[me.indices[i + 1]].position - me.vertices[me.indices[i]].position,
                                                         me.vertices[me.indices[i + 2]].position - me.vertices[me.indices[i]].position)));
        return a;
    };
    const khy::HlodItem item{ &m, glm::mat4(1.0f) };
    khy::HlodOptions o;
    o.ratio = 0.25f;
    o.prune = false;
    o.maxError = 0.02f;
    const khy::HlodResult r = khy::hlodBake(std::span<const khy::HlodItem>(&item, 1), o);
    EXPECT_GE(area(r.model), 0.5 * area(m)) << "the walls are still there";
}
