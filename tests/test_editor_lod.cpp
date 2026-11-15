// The editor's LOD panel (task 125, EditorLodUi.cpp): its level names and the
// copies-per-level counts it shows.
#include "kke/modules/EditorModule.h"

#include <gtest/gtest.h>

#include <string>
#include <vector>

TEST(EditorLod, LevelNamesSayFullLevelOrCard) {
    using kke::EditorModule;
    EXPECT_EQ(EditorModule::lodLevelName(0, 4), "full");
    EXPECT_EQ(EditorModule::lodLevelName(-1, 4), "full");
    EXPECT_EQ(EditorModule::lodLevelName(1, 4), "L1");
    EXPECT_EQ(EditorModule::lodLevelName(3, 4), "L3");
    EXPECT_EQ(EditorModule::lodLevelName(4, 4), "card"); // ModelModule::impostorLevel()
    EXPECT_EQ(EditorModule::lodLevelName(7, 4), "card");
}

TEST(EditorLod, HistogramCountsEveryCopyOnceClampedToTheCard) {
    using kke::EditorModule;
    const std::vector<size_t> h = EditorModule::lodHistogram({ 0, 0, 1, 2, 2, 2, 3, 4, 9, -2 }, 4);
    ASSERT_EQ(h.size(), 5u);
    EXPECT_EQ(h[0], 3u); // two full, and -2 clamped up
    EXPECT_EQ(h[1], 1u);
    EXPECT_EQ(h[2], 3u);
    EXPECT_EQ(h[3], 1u);
    EXPECT_EQ(h[4], 2u); // the card, and 9 clamped down
    size_t total = 0;
    for (size_t n : h) total += n;
    EXPECT_EQ(total, 10u);
    EXPECT_EQ(EditorModule::lodHistogram({}, 4), std::vector<size_t>(5, 0));
}

TEST(EditorLod, FlyAwayStartsSlowThenGoesFar) {
    using kke::EditorModule;
    EXPECT_FLOAT_EQ(EditorModule::lodFlyDistance(0.0f), 0.0f);
    EXPECT_LT(EditorModule::lodFlyDistance(1.0f), 5.0f);
    EXPECT_GT(EditorModule::lodFlyDistance(5.0f), 250.0f);
    EXPECT_FLOAT_EQ(EditorModule::lodFlyDistance(9.0f), EditorModule::lodFlyDistance(5.0f)); // stops at 5 s
    for (float t = 0.0f; t < 5.0f; t += 0.25f) EXPECT_LT(EditorModule::lodFlyDistance(t), EditorModule::lodFlyDistance(t + 0.25f));
}

TEST(EditorLod, LabelsThatWouldOverlapAreLeftOut) {
    using kke::EditorModule;
    // Three labels on one spot and one well apart: the first of the pile and the lone one stay.
    const std::vector<glm::vec2> at{ { 100, 100 }, { 104, 102 }, { 98, 99 }, { 300, 100 } };
    const std::vector<glm::vec2> size(4, glm::vec2(20.0f, 14.0f));
    EXPECT_EQ(EditorModule::lodLabelsThatFit(at, size, 2.0f), (std::vector<size_t>{ 0, 3 }));
    // Side by side with room between them: all stay, across the 64-pixel cells too.
    std::vector<glm::vec2> row, rowSize;
    for (int i = 0; i < 20; ++i) {
        row.emplace_back(30.0f * float(i), 50.0f);
        rowSize.emplace_back(20.0f, 14.0f);
    }
    EXPECT_EQ(EditorModule::lodLabelsThatFit(row, rowSize, 2.0f).size(), 20u);
}
