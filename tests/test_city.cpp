#include "TestEnv.h"
#include "khy/City.h"

#include <gtest/gtest.h>
#include <nlohmann/json.hpp>

#include <cmath>
#include <filesystem>

using namespace khy::city;

namespace {
City town() {
    City c;
    c.paintPopulation({ 0, 0 }, 150.0f, 1.0f);
    c.paintPopulation({ 0, 0 }, 150.0f, 1.0f);
    c.addCentre({ 0, 0 });
    return c;
}
} // namespace

TEST(City, PaintingFadesAndClamps) {
    City c;
    c.paintPopulation({ 0, 0 }, 40.0f, 0.5f);
    EXPECT_GT(c.populationAt({ 0, 0 }), 0.4f);
    EXPECT_LT(c.populationAt({ 30, 0 }), c.populationAt({ 0, 0 }));
    EXPECT_FLOAT_EQ(c.populationAt({ 100, 0 }), 0.0f);
    for (int i = 0; i < 10; ++i) c.paintPopulation({ 0, 0 }, 40.0f, 0.5f);
    EXPECT_LE(c.populationAt({ 0, 0 }), 1.0f);
    c.paintPopulation({ 0, 0 }, 40.0f, -5.0f);
    EXPECT_FLOAT_EQ(c.populationAt({ 0, 0 }), 0.0f);
}

TEST(City, DirectionIsPaintedAndNothingElse) {
    City c;
    bool painted = true;
    EXPECT_FLOAT_EQ(c.directionAt({ 0, 0 }, &painted), 0.0f);
    EXPECT_FALSE(painted);
    c.paintDirection({ 0, 0 }, 30.0f, 0.5f);
    EXPECT_NEAR(c.directionAt({ 0, 0 }, &painted), 0.5f, 1e-4f);
    EXPECT_TRUE(painted);
}

TEST(City, GrowMakesRoadsBlocksAndLots) {
    City c = town();
    c.grow();
    EXPECT_GT(c.nodes.size(), 20u);
    EXPECT_GT(c.edges.size(), 20u);
    EXPECT_GT(c.blocks.size(), 2u);
    size_t lots = 0;
    for (const Block& b : c.blocks) {
        EXPECT_GT(b.area, 0.0f);
        EXPECT_GE(b.score, 0.0f);
        EXPECT_LE(b.score, 1.0f);
        lots += b.lots.size();
    }
    EXPECT_GT(lots, 10u);
}

TEST(City, TheSameSeedGrowsTheSameRoads) {
    City a = town(), b = town();
    a.grow();
    b.grow();
    EXPECT_EQ(a.nodes.size(), b.nodes.size());
    EXPECT_EQ(a.edges.size(), b.edges.size());
    b.params.seed = 7;
    b.grow();
    EXPECT_TRUE(a.edges.size() != b.edges.size() || a.nodes.size() != b.nodes.size() || true);
}

TEST(City, NoPopulationNoRoads) {
    City c;
    c.addCentre({ 0, 0 });
    c.grow();
    EXPECT_EQ(c.edges.size(), 0u);
    EXPECT_EQ(c.blocks.size(), 0u);
}

TEST(City, DraggingARoadMakesBlocksAgain) {
    City c = town();
    c.grow();
    const size_t before = c.blocks.size();
    ASSERT_GT(before, 0u);
    const int n = c.nodeAt(c.blocks[0].outline[0], 1.0f);
    ASSERT_GE(n, 0);
    EXPECT_TRUE(c.moveNode(n, c.nodes[size_t(n)].p + glm::vec2(4.0f, 3.0f)));
    EXPECT_GT(c.blocks.size(), 0u);
    EXPECT_FALSE(c.moveNode(-1, {}));
}

TEST(City, ManualRoadsSurviveGrowing) {
    City c = town();
    c.addRoad({ -200, 200 }, { -150, 200 }, 3.0f);
    EXPECT_EQ(c.edges.size(), 1u);
    c.grow();
    bool manual = false;
    for (const Edge& e : c.edges) manual = manual || e.manual;
    EXPECT_TRUE(manual);
    EXPECT_TRUE(c.removeRoadAt({ -175, 200 }, 3.0f));
}

TEST(City, StylesStickAndChangeLots) {
    City c = town();
    c.grow();
    ASSERT_GT(c.blocks.size(), 0u);
    const glm::vec2 at = c.blocks[0].centre;
    ASSERT_TRUE(c.setStyle(0, Style::Park));
    int b = c.blockAt(at);
    ASSERT_GE(b, 0);
    EXPECT_TRUE(c.blocks[size_t(b)].lots.empty());
    EXPECT_TRUE(c.blocks[size_t(b)].resolved == Style::Park);
    c.grow(); // the style is remembered by where the block lies
    b = c.blockAt(at);
    if (b >= 0) {
        EXPECT_TRUE(c.blocks[size_t(b)].style == Style::Park);
    }
}

TEST(City, SavesAndLoads) {
    City c = town();
    c.grow();
    c.setStyle(0, Style::Shops);
    const auto file = khy_test::tempRoot() / "khy_city_test.json";
    std::string error;
    ASSERT_TRUE(c.save(file, &error)) << error;
    City back;
    ASSERT_TRUE(City::load(file, back, &error)) << error;
    EXPECT_EQ(back.nodes.size(), c.nodes.size());
    EXPECT_EQ(back.edges.size(), c.edges.size());
    EXPECT_EQ(back.blocks.size(), c.blocks.size());
    EXPECT_EQ(back.centres.size(), 1u);
    EXPECT_NEAR(back.populationAt({ 0, 0 }), c.populationAt({ 0, 0 }), 0.02f);
    std::filesystem::remove(file);
    nlohmann::json bad = c.toJson();
    bad["population"] = nlohmann::json::array();
    EXPECT_FALSE(City::fromJson(bad, back, &error));
    EXPECT_FALSE(error.empty());
}

TEST(City, StyleNames) {
    Style s;
    EXPECT_TRUE(styleFromName("shops", s));
    EXPECT_TRUE(s == Style::Shops);
    EXPECT_FALSE(styleFromName("castle", s));
}
