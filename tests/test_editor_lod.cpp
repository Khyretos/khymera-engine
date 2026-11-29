// The editor's LOD panel (task 125, EditorLodUi.cpp): its level names and the
// copies-per-level counts it shows.
#include "khy/LodChain.h"
#include "khy/Steps.h"
#include "khy/modules/EditorModule.h"

#include <gtest/gtest.h>

#include <cmath>
#include <string>
#include <vector>

TEST(EditorLod, LevelNamesSayFullLevelOrCard) {
    using khy::EditorModule;
    EXPECT_EQ(EditorModule::lodLevelName(0, 4), "full");
    EXPECT_EQ(EditorModule::lodLevelName(-1, 4), "full");
    EXPECT_EQ(EditorModule::lodLevelName(1, 4), "L1");
    EXPECT_EQ(EditorModule::lodLevelName(3, 4), "L3");
    EXPECT_EQ(EditorModule::lodLevelName(4, 4), "card"); // ModelModule::impostorLevel()
    EXPECT_EQ(EditorModule::lodLevelName(7, 4), "card");
}

TEST(EditorLod, HistogramCountsEveryCopyOnceClampedToTheCard) {
    using khy::EditorModule;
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
    using khy::EditorModule;
    EXPECT_FLOAT_EQ(EditorModule::lodFlyDistance(0.0f), 0.0f);
    EXPECT_LT(EditorModule::lodFlyDistance(1.0f), 5.0f);
    EXPECT_GT(EditorModule::lodFlyDistance(5.0f), 250.0f);
    EXPECT_FLOAT_EQ(EditorModule::lodFlyDistance(9.0f), EditorModule::lodFlyDistance(5.0f)); // stops at 5 s
    for (const float t : khy::stepsBelow<float>(0.0f, 5.0f, 0.25f)) EXPECT_LT(EditorModule::lodFlyDistance(t), EditorModule::lodFlyDistance(t + 0.25f));
}

TEST(EditorLod, LabelsThatWouldOverlapAreLeftOut) {
    using khy::EditorModule;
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

TEST(EditorLod, FullShareDropsWhenTheCameraFliesAway) {
    // Task 158-14: the panel's bars come from countLodLevels with the eye that drew the view. A level of 400 pieces
    // (2 m across) on a 100 m square, seen from 5 m off its edge, then from where Fly away ends (about 300 m back).
    const khy::LodLimits limits = khy::lodLimits({ 0.08f, 0.04f, 0.02f }, std::tan(glm::radians(30.0f)), 2.0f);
    std::vector<glm::vec4> spheres;
    for (int x = 0; x < 20; ++x)
        for (int z = 0; z < 20; ++z) spheres.emplace_back(float(x) * 5.0f, 1.0f, float(z) * 5.0f, 1.0f);
    const glm::vec3 near(50.0f, 5.0f, -5.0f), far = near + glm::vec3(0.0f, 75.0f, -300.0f);
    const std::vector<size_t> a = khy::countLodLevels(limits, spheres, near, 3), b = khy::countLodLevels(limits, spheres, far, 3);
    ASSERT_EQ(a.size(), 4u);
    EXPECT_EQ(a[0] + a[1] + a[2] + a[3], spheres.size());
    EXPECT_EQ(b[0] + b[1] + b[2] + b[3], spheres.size());
    EXPECT_GT(a[0], spheres.size() / 10); // near: some at full detail
    EXPECT_LT(b[0], a[0]);                // flown away: the full share drops ...
    EXPECT_GT(b[3], a[3]);                // ... and the coarsest level grows
    EXPECT_EQ(b[0], 0u);                  // 300 m away, nothing 2 m across is at full detail
    // Picked again from their last levels (the panel passes them), the counts are the same.
    std::vector<int> last;
    last.reserve(spheres.size());
    for (const glm::vec4& s : spheres) last.push_back(khy::selectLodExact(limits, glm::vec3(s), s.w, far, 0, 3));
    EXPECT_EQ(khy::countLodLevels(limits, spheres, far, 3, last), b);
}
