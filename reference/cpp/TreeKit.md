# khy/TreeKit.h

Our own low-poly trees (Kees 2026-12-15: "at least 50 different trees ... our own style, no stale look"): eight species, each grown by khy/TreeGrowth.h from a seed, then cut down to a low-poly model: a tapered 5-sided trunk and branches pruned to the thickest ones, and faceted leaf clusters (flat-shaded 20-triangle blobs) in place of cards. One mesh per tree, three materials (bark, leaves, light leaves on the sunny top), 800 to 1500 triangles, so a phone can draw a forest of them. The same species and seed always give the same tree; 8 species x 7 seeds = 56 trees that differ in shape, size, lean and tint.

- `enum class TreeSpecies : uint8_t`: The tree kinds the kit grows.
- `struct LowPolyTreeOptions`: Limits for one low-poly tree.
- `const char* treeSpeciesName(TreeSpecies species)`: A species' name ("oak", "tall oak", "birch", "spruce", "pine", "willow", "bushy", "gnarled").
- `ModelData lowPolyTree(TreeSpecies species, uint32_t seed, const LowPolyTreeOptions& options = {})`: The low-poly tree of a species and seed, its foot at the origin, +Y up, metres (a tree is 3 to 11 m tall).
- `enum class BushStyle : uint8_t`: Our own low-poly bushes (Kees 2026-12-19: Synty's basic bushes look too plain beside the trees; keep the low-poly style, add detail): a few dark inner masses, a shell of smaller faceted leaf clusters in three tones (shaded under, mid, sunlit on top), single folded leaves sticking out of the shell so the outline is broken rather than a smooth ball, short stems at the foot, and flowers on the flowering style. One mesh per material, flat-shaded, 300 to 900 triangles. The same style and seed give the same bush.
- `struct LowPolyBushOptions`: Limits and looks for one bush; every field has a working default.
- `const char* bushStyleName(BushStyle style)`: A style's name ("round", "hedge", "flowering", "wild").
- `ModelData lowPolyBush(BushStyle style, uint32_t seed, const LowPolyBushOptions& options = {})`: The low-poly bush of a style and seed, its foot at the origin, +Y up, metres.
- `size_t modelTriangleCount(const ModelData& model)`: Triangles in all meshes of a model.
