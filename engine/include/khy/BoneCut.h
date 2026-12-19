#pragma once
// A limb cut off, drawn on a skinned body (task 177): the cut bone and everything under it shrink to the cut bone's
// joint, so the skin there closes into the stump (the vertices weighted to the cut bones meet at the joint; those
// shared with the bone above taper into it). The loose piece is a second copy of the same model drawn the other way
// round: only the cut bone's branch, everything else shrunk to its joint. Plain maths on model-space bone transforms
// (ModelModule::setBoneCut / setBoneKeep apply it just before skinning, after clips, pose modifiers and ragdolls).
//
//   khy::cutBoneWorld(parents, world, { forearm });   // the body: the forearm and the hand gone, the stump at the elbow
//   khy::cutBoneWorld(parents, world, {}, forearm);   // the piece: only the forearm and the hand
//
// Credit: original (task 177; shrinking a bone to hide a skinned part is the common way games hide a cut limb, no
// source taken).

#include <glm/glm.hpp>

#include <vector>

namespace khy {

// For each bone (by its parent index, -1 = a root): true when it is `root` or lies under it.
std::vector<bool> boneBranch(const std::vector<int>& parents, int root);

// How small a cut branch is drawn (a scale; 0 would make the skinning's normals undefined).
inline constexpr float kCutShrink = 1e-3f;

// Shrinks, in model-space `world` (one per bone, the same order as `parents`), each bone in `cut` with its branch to
// that bone's joint. With `keep` >= 0, every bone outside keep's branch shrinks to keep's joint instead (the loose
// piece). Bones out of range are skipped.
void cutBoneWorld(const std::vector<int>& parents, std::vector<glm::mat4>& world, const std::vector<int>& cut, int keep = -1);

} // namespace khy
