// Faces cut out of a material into their own (khy/ModelFaceCut.h): a car's painted-on windows made their own glass.
#include "khy/ModelFaceCut.h"

#include <gtest/gtest.h>
#include <nlohmann/json.hpp>

using namespace khy;

namespace {
// Two quads on one atlas material: the body at uv 0.1, the window at uv 0.6.
ModelData twoQuads() {
    ModelData d;
    ModelMaterial body;
    body.name = "Atlas";
    body.roughness = 0.4f;
    d.materials = { body };
    ModelMesh m;
    m.name = "Body";
    auto quad = [&m](float x, float u) {
        const uint32_t b = static_cast<uint32_t>(m.vertices.size());
        for (int i = 0; i < 4; ++i) {
            ModelVertex v;
            v.position = glm::vec3(x + (i & 1), (i >> 1), 0.0f);
            v.uv = glm::vec2(u + 0.01f * (i & 1), 0.5f + 0.01f * (i >> 1));
            m.vertices.push_back(v);
        }
        m.indices.insert(m.indices.end(), { b, b + 1, b + 2, b + 1, b + 3, b + 2 });
    };
    quad(0.0f, 0.1f);
    quad(2.0f, 0.6f);
    d.meshes = { m };
    return d;
}
} // namespace

TEST(ModelFaceCut, MovesTheFacesInsideTheUvRectangleToANewMaterial) {
    ModelData d = twoQuads();
    ModelFaceCut cut;
    cut.from = "Atlas";
    cut.name = "Window";
    cut.uvMin = glm::vec2(0.55f, 0.45f);
    cut.uvMax = glm::vec2(0.65f, 0.55f);
    EXPECT_EQ(cutFaces(d, cut), 2);
    ASSERT_EQ(d.materials.size(), 2u);
    EXPECT_EQ(d.materials[1].name, "Window");
    EXPECT_FLOAT_EQ(d.materials[1].roughness, 0.4f); // a copy of the one it came from
    ASSERT_EQ(d.meshes.size(), 2u);
    EXPECT_EQ(d.meshes[0].indices.size(), 6u); // the body quad stays
    EXPECT_EQ(d.meshes[1].material, 1u);
    EXPECT_EQ(d.meshes[1].indices.size(), 6u);
    EXPECT_EQ(d.meshes[1].vertices.size(), 4u); // only the window's own corners
    for (const ModelVertex& v : d.meshes[1].vertices) EXPECT_GE(v.position.x, 2.0f);
}

TEST(ModelFaceCut, ABoxKeepsTheCutToThatPartOfTheModel) {
    ModelData d = twoQuads();
    ModelFaceCut cut;
    cut.from = "Atlas";
    cut.name = "Window";
    cut.uvMin = glm::vec2(0.0f, 0.0f);
    cut.uvMax = glm::vec2(1.0f, 1.0f);
    cut.hasBox = true;
    cut.boxMin = glm::vec3(-1.0f, -1.0f, -1.0f);
    cut.boxMax = glm::vec3(1.5f, 2.0f, 1.0f);
    EXPECT_EQ(cutFaces(d, cut), 2);
    for (const ModelVertex& v : d.meshes[1].vertices) EXPECT_LE(v.position.x, 1.0f);
}

TEST(ModelFaceCut, APlainCutDropsTheTextures) {
    ModelData d = twoQuads();
    d.materials[0].albedoTexture = "atlas.png";
    d.materials[0].baseColor = glm::vec3(0.5f);
    const nlohmann::json j = nlohmann::json::parse(R"({ "Car": [ { "from": "Atlas", "name": "Paint", "uv": [0.05, 0.45, 0.15, 0.55], "plain": true } ] })");
    ModelFaceCuts cuts;
    std::string error;
    ASSERT_TRUE(cuts.fromJson(j, &error)) << error;
    const std::vector<ModelFaceCut> mine = cuts.forModel("Car");
    ASSERT_EQ(mine.size(), 1u);
    EXPECT_TRUE(mine[0].plain);
    EXPECT_EQ(cutFaces(d, mine[0]), 2);
    ASSERT_EQ(d.materials.size(), 2u);
    EXPECT_TRUE(d.materials[1].albedoTexture.empty()); // flat: models.color paints it one colour
    EXPECT_EQ(d.materials[1].baseColor, glm::vec3(1.0f));
    EXPECT_EQ(d.materials[0].albedoTexture, "atlas.png"); // the rest keeps its atlas
}

TEST(ModelFaceCut, NothingHappensWithoutTheMaterialOrAMatch) {
    ModelData d = twoQuads();
    ModelFaceCut cut;
    cut.from = "Glass";
    cut.name = "Window";
    cut.uvMax = glm::vec2(1.0f);
    EXPECT_EQ(cutFaces(d, cut), 0);
    cut.from = "Atlas";
    cut.uvMin = glm::vec2(0.9f);
    EXPECT_EQ(cutFaces(d, cut), 0);
    EXPECT_EQ(d.materials.size(), 1u);
    EXPECT_EQ(d.meshes.size(), 1u);
}

TEST(ModelFaceCut, ReadsModelCutsJsonAndMatchesByTheEndOfTheName) {
    ModelFaceCuts cuts;
    std::string why;
    ASSERT_TRUE(cuts.fromJson(nlohmann::json::parse(R"({
        "_doc": "notes",
        "POLYGON_Construction/SK_Veh_Pickup_01": [ { "from": "Atlas", "name": "Window", "uv": [0.6, 0.5, 0.55, 0.45],
                                                     "box": [[1, 1, 1], [-1, -1, -1]] } ] })"), &why)) << why;
    const auto got = cuts.forModel("/packs/POLYGON_Construction/SK_Veh_Pickup_01");
    ASSERT_EQ(got.size(), 1u);
    EXPECT_FLOAT_EQ(got[0].uvMin.x, 0.55f); // corners put in order
    EXPECT_FLOAT_EQ(got[0].uvMax.y, 0.5f);
    EXPECT_TRUE(got[0].hasBox);
    EXPECT_FLOAT_EQ(got[0].boxMin.x, -1.0f);
    EXPECT_TRUE(cuts.forModel("SK_Veh_Pickup_02").empty());
    EXPECT_FALSE(cuts.fromJson(nlohmann::json::parse(R"({ "m": [ { "from": "A", "name": "A", "uv": [0, 0, 1, 1] } ] })"), &why));
    EXPECT_FALSE(cuts.fromJson(nlohmann::json::parse(R"({ "m": [ { "from": "A", "name": "B", "uv": [0, 0, 1] } ] })"), &why));
}

TEST(ModelFaceCut, ProbeListsTheCellsMostFacesFirst) {
    ModelData d = twoQuads();
    d.meshes[0].indices.insert(d.meshes[0].indices.end(), { 4, 5, 6 }); // a third face on the window's cell
    const auto cells = probeUvCells(d, 32);
    ASSERT_EQ(cells.size(), 2u);
    EXPECT_EQ(cells[0].faces, 3);
    EXPECT_NEAR(cells[0].uvMin.x, 0.6f, 1e-5f);
    EXPECT_NEAR(cells[0].normal.z, 1.0f, 1e-4f);
}
