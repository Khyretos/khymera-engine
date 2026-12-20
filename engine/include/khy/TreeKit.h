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
    // G464: colours to match another pack's trees (a far stand-in). A negative x keeps the species' own. The seed's tone
    // (its spread round the species' middle colour) stays: given 0.12, 0.13, 0.05, a seed half a step lighter is that too.
    glm::vec3 leaves{-1.0f};
    glm::vec3 bark{-1.0f};
};

// A species' name ("oak", "tall oak", "birch", "spruce", "pine", "willow", "bushy", "gnarled").
const char* treeSpeciesName(TreeSpecies species);
// The low-poly tree of a species and seed, its foot at the origin, +Y up, metres (a tree is 3 to 11 m tall).
ModelData lowPolyTree(TreeSpecies species, uint32_t seed, const LowPolyTreeOptions& options = {});
// Our own low-poly bushes (Kees 2026-12-19: Synty's basic bushes look too plain beside the trees; keep the low-poly style, add
// detail): a few dark inner masses, a shell of smaller faceted leaf clusters in three tones (shaded under, mid, sunlit on top), single
// folded leaves sticking out of the shell so the outline is broken rather than a smooth ball, short stems at the foot, and flowers on
// the flowering style. One mesh per material, flat-shaded, 300 to 900 triangles. The same style and seed give the same bush.
enum class BushStyle : uint8_t { Round, Hedge, Flowering, Wild };
// How many bush styles there are.
constexpr int kBushStyleCount = 4;

// Limits and looks for one bush; every field has a working default.
struct LowPolyBushOptions {
    int maxTriangles = 900;  // the bush never has more: leaves go first, then outer clusters
    float size = 1.0f;       // scales the style's own size (a round bush is about 1.2 m tall at 1)
    int leaves = -1;         // single leaves on the shell (-1: the style's own count)
};

// A style's name ("round", "hedge", "flowering", "wild").
const char* bushStyleName(BushStyle style);
// The low-poly bush of a style and seed, its foot at the origin, +Y up, metres.
ModelData lowPolyBush(BushStyle style, uint32_t seed, const LowPolyBushOptions& options = {});
// Triangles in all meshes of a model.
size_t modelTriangleCount(const ModelData& model);

} // namespace khy
