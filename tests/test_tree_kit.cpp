#include "khy/TreeKit.h"

#include <gtest/gtest.h>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <set>
#include <string>

using namespace khy;

namespace {
// A fingerprint of a model's shape and colours: two trees with the same one are the same tree.
std::string fingerprint(const ModelData& m) {
    char buf[200];
    float sum = 0.0f;
    for (const ModelMesh& mesh : m.meshes)
        for (const ModelVertex& v : mesh.vertices) sum += v.position.x * 1.3f + v.position.y * 0.7f + v.position.z * 1.9f;
    std::snprintf(buf, sizeof buf, "%zu/%.3f/%.3f/%.3f/%.3f", modelTriangleCount(m), double(sum), double(m.materials[1].baseColor.g), double(m.boundsMax.y),
                  double(m.boundsMax.x));
    return buf;
}
} // namespace

TEST(TreeKit, FiftySixTreesAllDifferAndAllFitTheBudget) {
    std::set<std::string> seen;
    for (int s = 0; s < kTreeSpeciesCount; ++s)
        for (uint32_t seed = 1; seed <= 7; ++seed) {
            const ModelData m = lowPolyTree(TreeSpecies(s), seed);
            const size_t tris = modelTriangleCount(m);
            EXPECT_LE(tris, 1400u) << treeSpeciesName(TreeSpecies(s)) << " seed " << seed;
            EXPECT_GE(tris, 150u) << treeSpeciesName(TreeSpecies(s)) << " seed " << seed << " is not a stick";
            ASSERT_GE(m.meshes.size(), 2u);
            EXPECT_EQ(m.meshes[0].foliage, FoliagePart::Trunk);
            EXPECT_EQ(m.materials.size(), 3u);
            for (const ModelMesh& mesh : m.meshes) {
                ASSERT_EQ(mesh.indices.size() % 3, 0u);
                for (const uint32_t i : mesh.indices) ASSERT_LT(i, mesh.vertices.size());
                for (const ModelVertex& v : mesh.vertices) EXPECT_NEAR(glm::length(v.normal), 1.0f, 1e-3f);
            }
            EXPECT_LT(m.boundsMin.y, 0.1f) << "its foot is at the ground";
            EXPECT_GT(m.boundsMax.y, 2.0f);
            EXPECT_LT(m.boundsMax.y, 14.0f);
            seen.insert(fingerprint(m));
        }
    EXPECT_EQ(seen.size(), 56u) << "8 species x 7 seeds are 56 different trees";
}

TEST(TreeKit, TheSameSpeciesAndSeedGiveTheSameTree) {
    const ModelData a = lowPolyTree(TreeSpecies::Birch, 3), b = lowPolyTree(TreeSpecies::Birch, 3);
    EXPECT_EQ(fingerprint(a), fingerprint(b));
    EXPECT_NE(fingerprint(a), fingerprint(lowPolyTree(TreeSpecies::Birch, 4)));
}

// G464: far stand-ins for another pack's trees take that pack's colours; the seed keeps its own tone.
TEST(TreeKit, GivenColoursReplaceTheSpeciesOwnAndKeepTheSeedsTone) {
    LowPolyTreeOptions o;
    o.leaves = glm::vec3(0.12f, 0.13f, 0.05f);
    o.bark = glm::vec3(0.20f, 0.17f, 0.12f);
    const ModelData plain = lowPolyTree(TreeSpecies::Oak, 3);
    const ModelData given = lowPolyTree(TreeSpecies::Oak, 3, o);
    ASSERT_EQ(given.materials.size(), 3u);
    EXPECT_EQ(given.meshes.size(), plain.meshes.size()) << "only the colours change";
    for (int c = 0; c < 3; ++c) {
        EXPECT_NEAR(given.materials[1].baseColor[c], o.leaves[c], o.leaves[c] * 0.3f) << "leaves channel " << c;
        EXPECT_NEAR(given.materials[0].baseColor[c], o.bark[c], o.bark[c] * 0.3f) << "bark channel " << c;
    }
    EXPECT_LT(given.materials[1].baseColor.g, plain.materials[1].baseColor.g * 0.6f) << "darker than the kit's own oak";
    EXPECT_GT(given.materials[2].baseColor.g, given.materials[1].baseColor.g) << "the sunny top still lighter";
    // Another seed keeps its own tone round the colour given.
    const ModelData other = lowPolyTree(TreeSpecies::Oak, 5, o);
    EXPECT_NE(other.materials[1].baseColor, given.materials[1].baseColor);
}

TEST(TreeKit, ASmallerBudgetGivesAFewerTriangleTree) {
    LowPolyTreeOptions small;
    small.maxTriangles = 500;
    const ModelData m = lowPolyTree(TreeSpecies::Oak, 2, small);
    EXPECT_LE(modelTriangleCount(m), 500u);
    EXPECT_LT(modelTriangleCount(m), modelTriangleCount(lowPolyTree(TreeSpecies::Oak, 2)));
}

TEST(TreeKit, SpeciesLookDifferent) {
    // A spruce is tall and narrow, a willow wide and low: the crown's shape, not only its colour, tells them apart.
    const ModelData spruce = lowPolyTree(TreeSpecies::Spruce, 1), willow = lowPolyTree(TreeSpecies::Willow, 1);
    const float spruceRatio = (spruce.boundsMax.y - spruce.boundsMin.y) / std::max(spruce.boundsMax.x - spruce.boundsMin.x, 0.1f);
    const float willowRatio = (willow.boundsMax.y - willow.boundsMin.y) / std::max(willow.boundsMax.x - willow.boundsMin.x, 0.1f);
    EXPECT_GT(spruceRatio, willowRatio);
    EXPECT_STRNE(treeSpeciesName(TreeSpecies::Oak), treeSpeciesName(TreeSpecies::Pine));
}

// G875 (Windows sheet on 5f6dd2289): the spruce read as a column of blobs and the willow as a round oak.
TEST(TreeKit, ASpruceIsAConeAndAWillowHangs) {
    for (uint32_t seed = 1; seed <= 7; ++seed) {
        const ModelData spruce = lowPolyTree(TreeSpecies::Spruce, seed);
        const float h = spruce.boundsMax.y;
        float lowWidth = 0.0f, highWidth = 0.0f;
        for (const ModelMesh& m : spruce.meshes) {
            if (m.foliage != FoliagePart::Leaves) continue;
            for (const ModelVertex& v : m.vertices) {
                const float r = glm::length(glm::vec2(v.position.x, v.position.z));
                if (v.position.y < h * 0.4f) lowWidth = std::max(lowWidth, r);
                if (v.position.y > h * 0.7f) highWidth = std::max(highWidth, r);
            }
        }
        EXPECT_GT(lowWidth, highWidth * 1.6f) << "spruce seed " << seed << " is widest at its foot and narrows to a point";

        const ModelData willow = lowPolyTree(TreeSpecies::Willow, seed);
        float lowestLeaf = 1e9f;
        for (const ModelMesh& m : willow.meshes)
            if (m.foliage == FoliagePart::Leaves)
                for (const ModelVertex& v : m.vertices) lowestLeaf = std::min(lowestLeaf, v.position.y);
        EXPECT_LT(lowestLeaf, willow.boundsMax.y * 0.35f) << "willow seed " << seed << " has leaves hanging low";
        EXPECT_GT(lowestLeaf, 0.2f) << "willow seed " << seed << ": the curtain stops above the ground";
    }
}

TEST(BushKit, EveryStyleAndSeedIsADifferentBushWithinItsBudget) {
    std::set<std::string> seen;
    for (int s = 0; s < kBushStyleCount; ++s)
        for (uint32_t seed = 1; seed <= 6; ++seed) {
            const ModelData m = lowPolyBush(BushStyle(s), seed);
            const size_t tris = modelTriangleCount(m);
            EXPECT_LE(tris, 900u) << bushStyleName(BushStyle(s)) << " seed " << seed;
            EXPECT_GE(tris, 300u) << bushStyleName(BushStyle(s)) << " seed " << seed << " is as plain as the bush it replaces";
            ASSERT_GE(m.meshes.size(), 3u) << "stems and at least two leaf tones";
            EXPECT_EQ(m.meshes[0].foliage, FoliagePart::Trunk);
            for (const ModelMesh& mesh : m.meshes) {
                ASSERT_EQ(mesh.indices.size() % 3, 0u);
                ASSERT_LT(size_t(mesh.material), m.materials.size());
                for (const uint32_t i : mesh.indices) ASSERT_LT(i, mesh.vertices.size());
                for (const ModelVertex& v : mesh.vertices) EXPECT_NEAR(glm::length(v.normal), 1.0f, 1e-3f);
            }
            EXPECT_LT(m.boundsMin.y, 0.0f) << "its foot is in the ground, no gap under it";
            EXPECT_GT(m.boundsMax.y, 0.5f);
            EXPECT_LT(m.boundsMax.y, 2.5f);
            seen.insert(fingerprint(m));
        }
    EXPECT_EQ(seen.size(), size_t(kBushStyleCount * 6));
}

TEST(BushKit, StylesHaveTheirOwnShapeAndOnlyTheFloweringOneFlowers) {
    const ModelData hedge = lowPolyBush(BushStyle::Hedge, 1), round = lowPolyBush(BushStyle::Round, 1), wild = lowPolyBush(BushStyle::Wild, 1);
    auto across = [](const ModelData& m) { return (m.boundsMax.x - m.boundsMin.x) / std::max(m.boundsMax.y - m.boundsMin.y, 0.1f); };
    EXPECT_GT(across(hedge), across(round)) << "a hedge is long and low";
    EXPECT_LT(across(wild), across(hedge));
    EXPECT_EQ(lowPolyBush(BushStyle::Flowering, 1).materials.size(), 5u);
    EXPECT_EQ(round.materials.size(), 4u);
    EXPECT_EQ(fingerprint(lowPolyBush(BushStyle::Round, 3)), fingerprint(lowPolyBush(BushStyle::Round, 3))) << "same seed, same bush";
}

TEST(BushKit, ASmallBudgetDropsLeavesFirstAndSizeScales) {
    LowPolyBushOptions small;
    small.maxTriangles = 250;
    EXPECT_LE(modelTriangleCount(lowPolyBush(BushStyle::Wild, 2, small)), 250u);
    LowPolyBushOptions big;
    big.size = 2.0f;
    EXPECT_GT(lowPolyBush(BushStyle::Round, 2, big).boundsMax.y, lowPolyBush(BushStyle::Round, 2).boundsMax.y * 1.6f);
}
