# khy/TreeGrowth.h

Trees grown, not copied (Kees 2026-12-05: "check if any of these tips help with algorithms" for world building).

- `struct TreeGrowthSettings`: How a tree grows: its crown, the free-space points in it, and the growth step.
- `struct TreeNode`: One point of a branch: where it is, the node it grew from and how thick the branch is there.
- `struct TreeSkeleton`: A grown tree (or forest): its nodes, parents always before their children.
- `TreeSkeleton growTree(const TreeGrowthSettings& settings, const glm::vec3& base = glm::vec3(0.0f))`: One tree from its foot at `base`.
- `TreeSkeleton growForest(const TreeGrowthSettings& settings, const std::vector<glm::vec3>& bases)`: Trees that compete for one set of points (each foot its own crown, the points shared where crowns overlap).
- `float treeCrownRadius(const TreeGrowthSettings& settings, float height)`: The crown's radius at a height (0 outside it): the envelope the points fill.
- `ModelData treeModel(const TreeSkeleton& tree, int sides = 6, float leafSize = 0.35f, const glm::vec3& bark = glm::vec3(0.30f, 0.22f, 0.15f), const glm::vec3& leaves = glm::vec3(0.22f, 0.42f, 0.14f), uint32_t seed = 1)`: The tree as a model: bark tubes along the branches (`sides` around, frames carried along each branch so they don't twist) and leaf cards at the tips, as many per branch end as its pipe share says. Two materials: bark, leaves.
