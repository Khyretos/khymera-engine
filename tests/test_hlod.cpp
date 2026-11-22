// HLOD baking (kke/Hlod.h, task 72b).
#include "kke/Hlod.h"

#include <glm/gtc/matrix_transform.hpp>
#include <gtest/gtest.h>

#include <cmath>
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
