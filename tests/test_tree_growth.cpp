// khy/TreeGrowth.h: space colonisation trees (Runions et al. 2007) with pipe-model thickness (Shinozaki et al. 1964).
#include "khy/TreeGrowth.h"

#include <gtest/gtest.h>

#include <algorithm>
#include <cmath>

using namespace khy;

TEST(TreeGrowth, GrowsIntoItsCrownTheSameEveryTime) {
    TreeGrowthSettings s;
    s.points = 400;
    const TreeSkeleton a = growTree(s), b = growTree(s);
    ASSERT_EQ(a.nodes.size(), b.nodes.size());
    for (size_t i = 0; i < a.nodes.size(); ++i) EXPECT_EQ(a.nodes[i].position, b.nodes[i].position);
    ASSERT_GT(a.nodes.size(), 100u);
    // It filled the crown: most points were reached.
    EXPECT_LT(a.pointsLeft, size_t(s.points) / 5) << "steps " << a.steps;
    int tips = 0, forks = 0;
    for (size_t i = 0; i < a.nodes.size(); ++i) {
        const TreeNode& n = a.nodes[i];
        if (i == 0) {
            EXPECT_EQ(n.parent, -1);
        } else {
            ASSERT_GE(n.parent, 0);
            EXPECT_LT(n.parent, int(i)) << "a parent comes before its children";
        }
        tips += n.children == 0;
        forks += n.children > 1;
        // Nothing grows far outside the crown (a step and the influence past its edge at most).
        const float r = std::hypot(n.position.x, n.position.z);
        EXPECT_LT(r, s.crownRadius + s.influence);
        EXPECT_LT(n.position.y, s.crownTop + s.influence);
        EXPECT_GE(n.position.y, -1e-4f);
    }
    EXPECT_GT(tips, 20);
    EXPECT_GT(forks, 10) << "it branches";
    // Another seed, another tree.
    s.seed = 2;
    EXPECT_NE(float(growTree(s).nodes.size() * 1000) + growTree(s).nodes.back().position.x, float(a.nodes.size() * 1000) + a.nodes.back().position.x);
}

TEST(TreeGrowth, BranchesFollowThePipeModel) {
    TreeGrowthSettings s;
    s.points = 300;
    s.relocate = false;
    const TreeSkeleton t = growTree(s);
    const float n = s.pipeExponent;
    std::vector<float> sum(t.nodes.size(), 0.0f);
    for (const TreeNode& node : t.nodes)
        if (node.parent >= 0) sum[size_t(node.parent)] += std::pow(node.radius, n);
    for (size_t i = 0; i < t.nodes.size(); ++i) {
        const TreeNode& node = t.nodes[i];
        if (node.children == 0) {
            EXPECT_NEAR(node.radius, s.tipRadius, 1e-5f);
        } else {
            EXPECT_NEAR(std::pow(node.radius, n), sum[i], sum[i] * 1e-3f) << "r^n = r1^n + r2^n at node " << i;
        }
        if (node.parent >= 0) {
            EXPECT_LE(node.radius, t.nodes[size_t(node.parent)].radius + 1e-6f) << "thinner towards the tips";
        }
    }
    EXPECT_GT(t.nodes[0].radius, s.tipRadius * 5.0f) << "the trunk carries the whole crown";
}

TEST(TreeGrowth, NeighboursShareTheSpaceAndGrowApart) {
    TreeGrowthSettings s;
    s.points = 300;
    s.crownRadius = 3.0f;
    const glm::vec3 left(-2.0f, 0.0f, 0.0f), right(2.0f, 0.0f, 0.0f);
    const TreeSkeleton f = growForest(s, { left, right });
    // Each tree's crown leans away from the other: its branches stay on its own side of the middle.
    int crossed = 0, total = 0;
    for (const TreeNode& n : f.nodes) {
        if (n.position.y < s.crownBottom) continue;
        ++total;
        crossed += (n.tree == 0 && n.position.x > 0.3f) || (n.tree == 1 && n.position.x < -0.3f);
    }
    ASSERT_GT(total, 100);
    EXPECT_LT(crossed, total / 20) << "trees competing for space don't grow through each other";
    // Alone, a tree is round about its trunk (as far right as left).
    const TreeSkeleton alone = growTree(s, left);
    float lo = 1e9f, hi = -1e9f;
    for (const TreeNode& n : alone.nodes) {
        lo = std::min(lo, n.position.x);
        hi = std::max(hi, n.position.x);
    }
    EXPECT_GT(hi - left.x, 1.5f);
    EXPECT_GT(left.x - lo, 1.5f);
}

TEST(TreeGrowth, MakesAModelOfBarkAndLeaves) {
    TreeGrowthSettings s;
    s.points = 200;
    const TreeSkeleton t = growTree(s);
    const ModelData m = treeModel(t, 6, 0.3f);
    ASSERT_EQ(m.meshes.size(), 2u);
    EXPECT_EQ(m.meshes[0].foliage, FoliagePart::Trunk);
    EXPECT_EQ(m.meshes[1].foliage, FoliagePart::Leaves);
    EXPECT_EQ(m.meshes[0].indices.size(), (t.nodes.size() - 1) * 6u * 6u); // a 6-sided tube per segment, 2 triangles a side
    for (const ModelMesh& mesh : m.meshes) {
        ASSERT_EQ(mesh.indices.size() % 3, 0u);
        for (const uint32_t i : mesh.indices) ASSERT_LT(i, mesh.vertices.size());
        for (const ModelVertex& v : mesh.vertices) EXPECT_NEAR(glm::length(v.normal), 1.0f, 1e-3f);
    }
    EXPECT_GT(m.meshes[1].indices.size(), 100u);
    EXPECT_LT(m.boundsMin.y, 0.01f);
    EXPECT_GT(m.boundsMax.y, s.crownTop * 0.8f);
}
