#include "kke/Terrain.h"
#include "kke/TerrainBrush.h"

#include <gtest/gtest.h>

#include <memory>

using kke::Terrain;
using kke::TerrainBrush;
using kke::TerrainBrushMode;

namespace {
Terrain flat() {
    Terrain t(64.0f, 65, glm::vec3(0.0f));
    return t;
}
} // namespace

TEST(TerrainBrush, NamesRoundTrip) {
    for (auto m : { TerrainBrushMode::Raise, TerrainBrushMode::Lower, TerrainBrushMode::Smooth, TerrainBrushMode::Flatten, TerrainBrushMode::Paint,
                    TerrainBrushMode::CutHole, TerrainBrushMode::FillHole }) {
        TerrainBrushMode back = TerrainBrushMode::Raise;
        ASSERT_TRUE(kke::terrainBrushFromName(kke::terrainBrushName(m), back));
        EXPECT_EQ(back, m);
    }
    TerrainBrushMode m;
    EXPECT_TRUE(kke::terrainBrushFromName("CUT_HOLE", m));
    EXPECT_FALSE(kke::terrainBrushFromName("melt", m));
}

TEST(TerrainBrush, RaiseThenLowerComesBack) {
    Terrain t = flat();
    TerrainBrush b;
    b.radius = 8.0f;
    b.strength = 1.0f;
    const glm::vec3 at(0.0f, 0.0f, 0.0f);
    const float before = t.heightAt(0.0f, 0.0f);
    EXPECT_FALSE(kke::applyBrush(t, b, at, 1.0f).empty());
    EXPECT_GT(t.heightAt(0.0f, 0.0f), before + 1.0f);
    b.mode = TerrainBrushMode::Lower;
    kke::applyBrush(t, b, at, 1.0f);
    EXPECT_NEAR(t.heightAt(0.0f, 0.0f), before, 0.01f);
}

TEST(TerrainBrush, FlattenLevelsToHeight) {
    Terrain t = flat();
    TerrainBrush b;
    b.mode = TerrainBrushMode::Raise;
    kke::applyBrush(t, b, glm::vec3(0.0f), 1.0f);
    b.mode = TerrainBrushMode::Flatten;
    b.strength = 1.0f;
    b.flattenHeight = 2.0f;
    for (int i = 0; i < 10; ++i) kke::applyBrush(t, b, glm::vec3(0.0f), 1.0f);
    EXPECT_NEAR(t.heightAt(0.0f, 0.0f), 2.0f, 0.05f);
}

TEST(TerrainBrush, HoleCutAndFilled) {
    Terrain t = flat();
    TerrainBrush b;
    b.mode = TerrainBrushMode::CutHole;
    b.radius = 4.0f;
    kke::applyBrush(t, b, glm::vec3(0.0f), 1.0f);
    EXPECT_TRUE(t.isHole(0.0f, 0.0f));
    b.mode = TerrainBrushMode::FillHole;
    kke::applyBrush(t, b, glm::vec3(0.0f), 1.0f);
    EXPECT_FALSE(t.isHole(0.0f, 0.0f));
}

TEST(TerrainBrush, PatchUndoesAStroke) {
    Terrain t = flat();
    Terrain::Rect all;
    all.x1 = all.z1 = t.samples() - 1;
    const Terrain::Patch before = t.copyPatch(all);
    TerrainBrush b;
    b.mode = TerrainBrushMode::Paint;
    b.layer = 2;
    b.strength = 1.0f;
    const Terrain::Rect r = kke::applyBrush(t, b, glm::vec3(5.0f, 0.0f, 5.0f), 1.0f);
    ASSERT_FALSE(r.empty());
    kke::applyBrush(t, TerrainBrush{}, glm::vec3(5.0f, 0.0f, 5.0f), 1.0f);
    const uint64_t v = t.version();
    EXPECT_FALSE(t.putPatch(before).empty());
    EXPECT_GT(t.version(), v);
    EXPECT_NEAR(t.heightAt(5.0f, 5.0f), 0.0f, 1e-4f);
    // An empty or out of range patch changes nothing.
    EXPECT_TRUE(t.putPatch(Terrain::Patch{}).empty());
    EXPECT_TRUE(t.copyPatch(Terrain::Rect{ 10, 10, 5, 5 }).heights.empty());
}

TEST(TerrainBrush, RayMeetsLand) {
    Terrain t = flat();
    glm::vec3 hit;
    ASSERT_TRUE(kke::rayTerrain(t, glm::vec3(3.0f, 20.0f, 4.0f), glm::vec3(0.0f, -1.0f, 0.0f), 100.0f, hit));
    EXPECT_NEAR(hit.x, 3.0f, 0.01f);
    EXPECT_NEAR(hit.z, 4.0f, 0.01f);
    EXPECT_NEAR(hit.y, t.heightAt(3.0f, 4.0f), 0.05f);
    EXPECT_FALSE(kke::rayTerrain(t, glm::vec3(3.0f, 20.0f, 4.0f), glm::vec3(0.0f, 1.0f, 0.0f), 100.0f, hit));
    // Through a hole.
    TerrainBrush b;
    b.mode = TerrainBrushMode::CutHole;
    b.radius = 4.0f;
    kke::applyBrush(t, b, glm::vec3(3.0f, 0.0f, 4.0f), 1.0f);
    EXPECT_FALSE(kke::rayTerrain(t, glm::vec3(3.0f, 20.0f, 4.0f), glm::vec3(0.0f, -1.0f, 0.0f), 100.0f, hit));
}
