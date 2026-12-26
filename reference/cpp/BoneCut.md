# khy/BoneCut.h

A limb cut off, drawn on a skinned body (task 177): the cut bone and everything under it shrink to the cut bone's joint, so the skin there closes into the stump (the vertices weighted to the cut bones meet at the joint; those shared with the bone above taper into it). The loose piece is a second copy of the same model drawn the other way round: only the cut bone's branch, everything else shrunk to its joint. Plain maths on model-space bone transforms (ModelModule::setBoneCut / setBoneKeep apply it just before skinning, after clips, pose modifiers and ragdolls).

- `std::vector<bool> boneBranch(const std::vector<int>& parents, int root)`: For each bone (by its parent index, -1 = a root): true when it is `root` or lies under it.
- `void cutBoneWorld(const std::vector<int>& parents, std::vector<glm::mat4>& world, const std::vector<int>& cut, int keep = -1)`: Shrinks, in model-space `world` (one per bone, the same order as `parents`), each bone in `cut` with its branch to that bone's joint. With `keep` >= 0, every bone outside keep's branch shrinks to keep's joint instead (the loose piece). Bones out of range are skipped.
