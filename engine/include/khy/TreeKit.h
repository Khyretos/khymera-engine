#pragma once
// Our own low-poly trees (Kees 2026-12-15: "at least 50 different trees ... our own style, no stale look"): eight species, each grown
// by khy/TreeGrowth.h from a seed, then cut down to a low-poly model: a tapered 5-sided trunk and branches pruned to the thickest
// ones, and faceted leaf clusters (flat-shaded 20-triangle blobs) in place of cards. One mesh per tree, three materials (bark, leaves,
// light leaves on the sunny top), 800 to 1500 triangles, so a phone can draw a forest of them. The same species and seed always give
// the same tree; 8 species x 7 seeds = 56 trees that differ in shape, size, lean and tint.
#include "khy/ModelAsset.h"

#include <cstdint>

namespace khy {

// The tree kinds the kit grows.
enum class TreeSpecies : uint8_t { Oak, TallOak, Birch, Spruce, Pine, Willow, Bushy, Gnarled };
// How many species there are.
constexpr int kTreeSpeciesCount = 8;

// Limits for one low-poly tree.
struct LowPolyTreeOptions {
    int maxTriangles = 1400; // the model never has more: thin branches and clusters are dropped until it fits
    int sides = 5;           // around a trunk or branch (3 to 8)
    int maxClusters = 22;    // leaf clusters at most (20 triangles each)
};

// A species' name ("oak", "tall oak", "birch", "spruce", "pine", "willow", "bushy", "gnarled").
const char* treeSpeciesName(TreeSpecies species);
// The low-poly tree of a species and seed, its foot at the origin, +Y up, metres (a tree is 3 to 11 m tall).
ModelData lowPolyTree(TreeSpecies species, uint32_t seed, const LowPolyTreeOptions& options = {});
// Triangles in all meshes of a model.
size_t modelTriangleCount(const ModelData& model);

} // namespace khy
