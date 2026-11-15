// The editor's LOD panel (task 125, EditorLodUi.cpp): its level names and the
// copies-per-level counts it shows.
#include "kke/modules/EditorModule.h"

#include <gtest/gtest.h>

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
