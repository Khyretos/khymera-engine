// Paint (G448, khy/Paint.h): slot names, the colour each slot takes, the JSON kept by the editor's Save.
#include "TestEnv.h"
#include "khy/EditorEdits.h"
#include "khy/Paint.h"

#include <gtest/gtest.h>
#include <nlohmann/json.hpp>

#include <filesystem>
#include <fstream>
#include <iterator>

using khy::Paint;
using khy::PaintSlot;

TEST(Paint, MaterialNamesPutPartsInSlotsWhateverTheCaseAndSuffix) {
    EXPECT_EQ(khy::paintSlotOf("Paint"), PaintSlot::Main);
    EXPECT_EQ(khy::paintSlotOf("paint1"), PaintSlot::Main);
    EXPECT_EQ(khy::paintSlotOf("PAINT.doors"), PaintSlot::Main) << "a .suffix keeps several parts in one slot";
    EXPECT_EQ(khy::paintSlotOf("Paint2"), PaintSlot::Secondary);
    EXPECT_EQ(khy::paintSlotOf("paint3.roof"), PaintSlot::Tertiary);
    EXPECT_EQ(khy::paintSlotOf("Decal"), PaintSlot::Decal);
    EXPECT_EQ(khy::paintSlotOf("decal.left"), PaintSlot::Decal);
    for (const char* other : { "", "Paint4", "Painted", "Body", "PolygonConstruction_Mat", "decals", ".Paint" })
        EXPECT_EQ(khy::paintSlotOf(other), PaintSlot::None) << other;
}

TEST(Paint, EachSlotTakesItsColourAndAnUnsetOneDrawsTheMaterialsOwn) {
    Paint p;
    p.main = glm::vec3(1.0f, 0.0f, 0.0f);
    p.tertiary = glm::vec3(0.0f, 0.0f, 1.0f);
    EXPECT_EQ(khy::paintColour(p, PaintSlot::Main), glm::vec3(1.0f, 0.0f, 0.0f));
    EXPECT_FALSE(khy::paintColour(p, PaintSlot::Secondary).has_value());
    EXPECT_EQ(khy::paintColour(p, PaintSlot::Tertiary), glm::vec3(0.0f, 0.0f, 1.0f));
    EXPECT_FALSE(khy::paintColour(p, PaintSlot::Decal).has_value()) << "the decal is a picture, not a colour";
    EXPECT_FALSE(khy::paintColour(p, PaintSlot::None).has_value());
    EXPECT_FALSE(p.empty());
    EXPECT_TRUE(Paint{}.empty());
    Paint d;
    d.decal = "decals/kompas.png";
    EXPECT_FALSE(d.empty());
}

TEST(Paint, JsonRoundTripKeepsOnlyWhatIsSet) {
    Paint p;
    p.main = glm::vec3(0.8f, 0.1234f, 0.05f);
    p.secondary = glm::vec3(1.0f);
    p.decal = "textures/logo.png";
    const nlohmann::json j = khy::paintToJson(p);
    EXPECT_FALSE(j.contains("tertiary")) << "an unset part is left out";
    EXPECT_FLOAT_EQ(j["main"][1].get<float>(), 0.123f) << "rounded to 0.001 so a saved file stays short";
    Paint back;
    std::string why;
    ASSERT_TRUE(khy::paintFromJson(j, back, &why)) << why;
    if (!back.main) FAIL() << "no main colour";
    EXPECT_NEAR(back.main->g, 0.123f, 1e-6f);
    EXPECT_EQ(back.secondary, glm::vec3(1.0f));
    EXPECT_FALSE(back.tertiary.has_value());
    EXPECT_EQ(back.decal, "textures/logo.png");
    EXPECT_TRUE(khy::paintToJson(Paint{}).empty());
}

TEST(Paint, BadJsonIsRefusedWithWhyAndLeavesThePaintAlone) {
    Paint keep;
    keep.main = glm::vec3(0.5f);
    std::string why;
    for (const char* bad : { R"([1, 2, 3])", R"({"main": [1, 0]})", R"({"main": "red"})", R"({"secondary": [0, 0, 2]})",
                             R"({"tertiary": [0, -0.1, 0]})", R"({"main": [0, "a", 0]})", R"({"decal": 7})" }) {
        why.clear();
        EXPECT_FALSE(khy::paintFromJson(nlohmann::json::parse(bad), keep, &why)) << bad;
        EXPECT_FALSE(why.empty()) << bad;
        EXPECT_EQ(keep.main, glm::vec3(0.5f)) << bad;
    }
    EXPECT_FALSE(khy::paintFromJson(nlohmann::json::parse(R"({"main": [2, 0, 0]})"), keep)) << "no reason asked: still refused";
}

TEST(Paint, EditorSaveKeepsOneCopysPaintAndAnAssetsPaint) {
    const std::filesystem::path dir = khy_test::tempRoot() / "khy_test_paint";
    std::filesystem::create_directories(dir);
    const std::filesystem::path file = dir / "editor_placed.json";
    khy::EditorOverrides out;
    Paint truck;
    truck.main = glm::vec3(0.9f, 0.4f, 0.05f);
    truck.secondary = glm::vec3(0.1f, 0.1f, 0.12f);
    truck.decal = "textures/kompas.png";
    out.paints["editor#2"] = truck;
    Paint fleet;
    fleet.tertiary = glm::vec3(0.0f, 0.5f, 1.0f);
    out.assetPaints["vehicles/pickup"] = fleet;
    std::string error;
    ASSERT_TRUE(out.save(file, &error)) << error;
    khy::EditorOverrides in;
    ASSERT_TRUE(in.load(file, &error)) << error;
    ASSERT_EQ(in.paints.count("editor#2"), 1u);
    EXPECT_EQ(in.paints["editor#2"], truck);
    ASSERT_EQ(in.assetPaints.count("vehicles/pickup"), 1u);
    EXPECT_EQ(in.assetPaints["vehicles/pickup"], fleet);
    // nothing painted: no "paints" in the file at all (older files stay as they were)
    khy::EditorOverrides none;
    ASSERT_TRUE(none.save(file, &error)) << error;
    std::string text;
    {
        std::ifstream f(file); // closed before the folder goes (Windows refuses to delete an open file: G522)
        text.assign(std::istreambuf_iterator<char>(f), std::istreambuf_iterator<char>());
    }
    EXPECT_EQ(text.find("aint"), std::string::npos);
    // a damaged paint is refused with where it is
    std::ofstream(file) << R"({"paints": {"a.lua#1": {"main": [1, 1]}}})";
    EXPECT_FALSE(in.load(file, &error));
    EXPECT_NE(error.find("a.lua#1"), std::string::npos);
    std::ofstream(file) << R"({"assetPaints": []})";
    EXPECT_FALSE(in.load(file, &error));
    std::filesystem::remove_all(dir);
}
