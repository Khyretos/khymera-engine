// Faces cut out of a material into their own (khy/ModelFaceCut.h): a car's painted-on windows made their own glass.
#include "TestEnv.h"
#include "khy/ModelFaceCut.h"
#include "khy/ModelCutDefaults.h"

#include <gtest/gtest.h>
#include <nlohmann/json.hpp>
#include <stb_image_write.h>

#include <filesystem>
#include <fstream>
#include <string>
#include <vector>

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
            v.position = glm::vec3(x + float(i & 1), float(i >> 1), 0.0f);
            v.uv = glm::vec2(u + 0.01f * float(i & 1), 0.5f + 0.01f * (float(i >> 1)));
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

// G448: a plain cut (a paint slot) draws the swatch's flat colour with no picture, so a paint colour shows as it is.
TEST(ModelFaceCut, APlainCutTakesTheSwatchColourAndDropsThePicture) {
    // a 4 x 1 atlas: red | green | blue | white; the window quad (uv 0.6..0.61) sits in the blue texel
    const std::filesystem::path file = khy_test::tempRoot() / "khy_face_cut_plain.png";
    const unsigned char px[] = { 255, 0, 0, 255, 0, 255, 0, 255, 0, 0, 255, 255, 255, 255, 255, 255 };
    ASSERT_NE(stbi_write_png(file.string().c_str(), 4, 1, 4, px, 16), 0);
    ModelData d = twoQuads();
    d.materials[0].albedoTexture = file.string();
    ModelFaceCut cut;
    cut.from = "Atlas";
    cut.name = "Paint";
    cut.uvMin = glm::vec2(0.55f, 0.0f);
    cut.uvMax = glm::vec2(0.7f, 1.0f);
    cut.plain = true;
    CutPictures pictures;
    EXPECT_EQ(cutFaces(d, cut, &pictures), 2);
    ASSERT_EQ(d.materials.size(), 2u);
    EXPECT_TRUE(d.materials[1].albedoTexture.empty());
    EXPECT_NEAR(d.materials[1].baseColor.r, 0.0f, 1e-4f);
    EXPECT_NEAR(d.materials[1].baseColor.b, 1.0f, 1e-4f);
    EXPECT_EQ(d.materials[0].albedoTexture, file.string()); // the rest keeps its picture
    // read from json; a picture that can't be read leaves it white (APlainCutDropsTheTextures)
    ModelFaceCuts cuts;
    std::string why;
    ASSERT_TRUE(cuts.fromJson(nlohmann::json::parse(R"({ "m": [ { "from": "Atlas", "name": "Paint", "uv": [0, 0, 1, 1], "plain": true } ] })"), &why)) << why;
    EXPECT_TRUE(cuts.forModel("m")[0].plain);
    EXPECT_FALSE(cuts.fromJson(nlohmann::json::parse(R"({ "m": [ { "from": "A", "name": "B", "uv": [0, 0, 1, 1], "plain": 1 } ] })"), &why));
    ModelData e = twoQuads();
    e.materials[0].albedoTexture = (khy_test::tempRoot() / "khy_no_such_picture.png").string();
    EXPECT_EQ(cutFaces(e, cut), 2);
    EXPECT_TRUE(e.materials[1].albedoTexture.empty());
    EXPECT_EQ(e.materials[1].baseColor, glm::vec3(1.0f));
    std::filesystem::remove(file);
}

// G670: the engine's cuts (assets/kits/model_cuts.json) go under the game's; a game's cut of the same name wins.
TEST(ModelFaceCut, TheEnginesCutsGoUnderTheGamesAndTheGamesOwnNameWins) {
    const nlohmann::json game = nlohmann::json::parse(R"({
        "POLYGON_Construction/SK_Veh_Pickup_01": [ { "from": "Atlas", "name": "Paint", "uv": [0.1, 0.1, 0.2, 0.2] },
                                                   { "from": "Atlas", "name": "Window", "uv": [0.5, 0.5, 0.6, 0.6] } ] })");
    const nlohmann::json engine = nlohmann::json::parse(R"({
        "_doc": "notes",
        "POLYGON_Construction/SK_Veh_Pickup_01": [ { "from": "Atlas", "name": "Window", "uv": [0.7, 0.7, 0.8, 0.8] },
                                                   { "from": "Atlas", "name": "Lights", "uv": [0.3, 0.3, 0.4, 0.4] } ],
        "POLYGON_Construction/SK_Veh_Truck_01": [ { "from": "Atlas", "name": "Window", "uv": [0.2, 0.2, 0.3, 0.3] } ] })");
    ModelFaceCuts cuts;
    std::string why;
    ASSERT_TRUE(cuts.fromJson(withDefaultCuts(game, engine), &why)) << why;
    const auto pickup = cuts.forModel("POLYGON_Construction/SK_Veh_Pickup_01");
    ASSERT_EQ(pickup.size(), 3u); // Paint, the game's Window, the engine's Lights
    int windows = 0;
    for (const ModelFaceCut& c : pickup)
        if (c.name == "Window") {
            ++windows;
            EXPECT_FLOAT_EQ(c.uvMin.x, 0.5f); // the game's
        }
    EXPECT_EQ(windows, 1);
    EXPECT_EQ(cuts.forModel("POLYGON_Construction/SK_Veh_Truck_01").size(), 1u); // a model only the engine knows
    ModelFaceCuts none; // a game without model_cuts.json still gets the engine's
    ASSERT_TRUE(none.fromJson(withDefaultCuts(nlohmann::json::object(), engine), &why)) << why;
    EXPECT_EQ(none.forModel("POLYGON_Construction/SK_Veh_Pickup_01").size(), 2u);
    // the engine's own file reads
    std::ifstream in(std::filesystem::path(KHY_SOURCE_DIR) / "assets/kits/model_cuts.json");
    ASSERT_TRUE(in.good());
    ModelFaceCuts shipped;
    ASSERT_TRUE(shipped.fromJson(nlohmann::json::parse(in), &why)) << why;
    EXPECT_FALSE(shipped.forModel("POLYGON_Construction/SK_Veh_Pickup_01").empty());
}
