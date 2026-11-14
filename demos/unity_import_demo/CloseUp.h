#pragma once

#include <kke/ModelAsset.h>

#include <glm/glm.hpp>

#include <vector>

// The Unity import demo's close-up of an animal's head (KKE_UNITY_CLOSE=1,
// task 137c). Worked out from the pose the animal is drawn in (its bones'
// model-space transforms), not from the file's rest bounds: a polyperfect
// mesh can rest far from where its clips put it, so rest bounds put the
// camera inside or under the animal. Plain maths, no GPU: tested on its
// own (tests/test_unity_closeup.cpp).
namespace kke_unity {

struct HeadFrame {
    glm::vec3 centre{0.0f};   // the middle of the head (model space)
    float size = 0.0f;        // the head's box diagonal (m), at least kMinHeadSize
    int bone = -1;            // the head bone, -1 when the model has none
    glm::vec3 inBone{0.0f};   // `centre` in that bone's space: follows the head as it moves
    glm::vec3 bodyMin{0.0f}, bodyMax{0.0f}; // the whole posed animal's box (model space)
    glm::vec3 facing{0.0f, 0.0f, 1.0f};     // where the face looks, level (unit, model space): the camera stands out along it
    bool valid = false;       // false: nothing drawn to frame
};
inline constexpr float kMinHeadSize = 0.12f;
inline constexpr float kMaxHeadShare = 0.35f;  // the head is at most this much of the animal's longest side
inline constexpr int kMinSkullVertices = 8;    // fewer on the head bone itself: the head and the bones under it
inline constexpr float kFraming = 1.4f;        // camera distance per metre of head
inline constexpr float kMinFacingShare = 0.1f; // a snout shorter than this much of the head says nothing of its facing
inline constexpr float kHeadInFreeWidth = 0.85f; // the head takes at most this much of the view the side panel leaves
inline constexpr float kCloseMinDistance = 0.15f; // a rat's head from 0.2 m (the orbit camera's own floor is 0.5 m)

// The bone a head hangs on: "head" by canonicalBoneName, else the bone
// nearest the root whose name holds "head" but is not its end, tip or top
// ("Head_M", not "HeadEnd_M"). -1 if none.
int findHeadBone(const kke::ModelData& model);

// The head of `model` posed by `world` (model-space bone transforms, as
// ModelModule::boneWorld gives them; empty = the rest pose). The head is the
// box of the vertices that hang mostly on the head bone itself (the skull;
// not the ears or the trunk under it); with fewer than kMinSkullVertices
// there, every vertex on the head bone or a bone under it. Never more than
// kMaxHeadShare of the animal's longest side. `facing`: from the head
// bone's joint through the middle of the skull's vertices (the snout side),
// level; else from the middle of the body to the head; else `forward`.
// With no head bone, or no vertex on it, the top
// front of the animal: the vertices in its upper half that lie furthest
// along `forward` (its facing, model space).
HeadFrame findHead(const kke::ModelData& model, const std::vector<glm::mat4>& world, const glm::vec3& forward);

// How far back from the head's middle, along `back` (unit, model space,
// from the head toward the camera), the camera must stand: out of the
// whole animal's posed box with a margin, and far enough to frame the
// head with a little room round it.
float closeUpDistance(const HeadFrame& head, const glm::vec3& back);

// The camera's back direction (model space, unit, from the head toward the
// camera) for a view `side` radians round from straight in front of the
// face, looking down by `pitch` (negative = from above, the orbit camera's).
glm::vec3 closeUpBack(const HeadFrame& head, float side, float pitch);

// A side panel covering `share` of the view's width (0..1): how far to move
// the camera's aim to its right (in m, at `distance`) so the head sits in
// the middle of what the panel leaves, and the distance at which the head
// (its size) still fits there. `tanHalfWide`: tan of half the view's width angle.
struct PanelRoom {
    float aimRight = 0.0f;
    float distance = 0.0f;
};
PanelRoom roomBesidePanel(const HeadFrame& head, float distance, float share, float tanHalfWide);

} // namespace kke_unity
