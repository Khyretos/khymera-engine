#pragma once
// Trees grown, not copied (Kees 2026-12-05: "check if any of these tips help with algorithms" for world building).
//
// Space colonisation: points marking free space fill the crown; each step every point pulls the tree node nearest to it
// (within the radius of influence), each pulled node grows one short segment towards the mean of its pulls (plus a
// tropism, up towards the light), and points a branch has reached are used up. Trees that share the points (a forest)
// grow away from each other, as real neighbours do. Branch thickness follows the pipe model: a branch carries the
// cross-sections of everything above it, r^n = r1^n + r2^n.
//
// Learned from, written anew (nothing copied): Runions, Lane and Prusinkiewicz, "Modeling Trees with a Space
// Colonization Algorithm", Eurographics Workshop on Natural Phenomena 2007; Shinozaki, Yoda, Hozumi and Kira, "A
// quantitative analysis of plant form: the pipe model theory", Japanese Journal of Ecology 14 (1964). Both shared by Kees.
#include "khy/ModelAsset.h"

#include <glm/glm.hpp>

#include <cstdint>
#include <vector>

namespace khy {

// How a tree grows: its crown, the free-space points in it, and the growth step.
struct TreeGrowthSettings {
    // The crown: a shape turned round the trunk's axis, from crownBottom to crownTop metres up, crownRadius wide at
    // its widest; crownShape 0..1 moves the widest point from the bottom (a spruce, 0) to the top (an umbrella, 1).
    float crownBottom = 2.0f, crownTop = 7.0f, crownRadius = 2.5f, crownShape = 0.45f;
    int points = 600;           // attraction points in the crown: more, fuller and smoother
    float influence = 2.0f;     // a point pulls the nearest node within this many metres (d_i)
    float kill = 0.5f;          // a point a node comes this close to is used up (d_k)
    float step = 0.25f;         // segment length (D)
    glm::vec3 tropism{0.0f, 0.15f, 0.0f}; // added to every growth direction: up, or down for a weeping tree
    int maxSteps = 300;
    float pipeExponent = 2.5f;  // n in r^n = r1^n + r2^n (2 to 3)
    float tipRadius = 0.012f;   // every branch tip's radius (m)
    bool relocate = true;       // move each node half way to its parent once grown: smaller branching angles
    uint32_t seed = 1;
};

// One point of a branch: where it is, the node it grew from and how thick the branch is there.
struct TreeNode {
    glm::vec3 position{0.0f};
    int parent = -1;     // -1: the root (the trunk's foot)
    int tree = 0;        // which tree of a forest
    int children = 0;
    float radius = 0.0f;
};

// A grown tree (or forest): its nodes, parents always before their children.
struct TreeSkeleton {
    std::vector<TreeNode> nodes;
    int steps = 0;              // growth steps taken
    size_t pointsLeft = 0;      // attraction points never reached
};

// One tree from its foot at `base`.
TreeSkeleton growTree(const TreeGrowthSettings& settings, const glm::vec3& base = glm::vec3(0.0f));
// Trees that compete for one set of points (each foot its own crown, the points shared where crowns overlap).
TreeSkeleton growForest(const TreeGrowthSettings& settings, const std::vector<glm::vec3>& bases);
// The crown's radius at a height (0 outside it): the envelope the points fill.
float treeCrownRadius(const TreeGrowthSettings& settings, float height);

// The tree as a model: bark tubes along the branches (`sides` around, frames carried along each branch so they don't
// twist) and leaf cards at the tips, as many per branch end as its pipe share says. Two materials: bark, leaves.
ModelData treeModel(const TreeSkeleton& tree, int sides = 6, float leafSize = 0.35f, const glm::vec3& bark = glm::vec3(0.30f, 0.22f, 0.15f),
                    const glm::vec3& leaves = glm::vec3(0.22f, 0.42f, 0.14f), uint32_t seed = 1);

} // namespace khy
