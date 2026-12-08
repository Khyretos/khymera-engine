#pragma once
// Crowd bodies: a capsule while a person walks, its limb wraps while it stands (research/contact-theory.md section 37,
// 1,000 people on one core: 0.7 to 1.8 ms a step against 0.3 to 0.9 for capsules alone, nothing over 20 mm deep in each
// other; limb wraps on walkers cost about 18 ms and end 61 mm deep, so walkers never get them).
//
// The rule, each part measured in the bench:
//   1. A walker has one capsule.
//   2. A person standing at its spot (slower than standSpeed) gets its limb wraps: one convex hull per limb in the pose
//      it stands in.
//   3. A stander stays one until it is pushed more than leaveDistance off its spot, or walks off by itself (without
//      this the shapes flap: 6,286 switches in 5 s against about 600).
//   4. A switch, either way, happens only when the new shape touches nobody; otherwise it is asked again next step
//      (two standers stand closer than two capsules: switching back blindly left pairs 58 mm deep).
// StandShape decides 1 to 3; RigidWorld::setCharacterWraps does 4 (it refuses a shape that would touch anyone).
#include "khy/ModelAsset.h"

#include <glm/glm.hpp>

#include <cstddef>
#include <vector>

namespace khy {

// When a person counts as standing.
struct StandShapeSettings {
    float standSpeed = 0.3f;     // m/s across the ground: slower, at its spot, it stands
    float leaveDistance = 0.5f;  // m: pushed further than this off its spot, it walks again
};

// One person's choice between its capsule and its limb wraps.
class StandShape {
public:
    explicit StandShape(const StandShapeSettings& settings = {}) : m_settings(settings) {}
    // Each step: where its feet are, its speed (m/s, world), and whether its own input asks it to move. True: it should
    // have its limb wraps now; false: its capsule.
    bool wantWraps(const glm::vec3& feet, const glm::vec3& velocity, bool asksToMove);
    // What it has now (after a switch that was allowed).
    bool wrapped() const { return m_wrapped; }
    // Turns the limb wraps (one hull per limb) on or off for this person.
    void setWrapped(bool on) { m_wrapped = on; }
    // True while the person stands at its spot (slower than standSpeed).
    bool standing() const { return m_standing; }
    // Where the person stands, in world space.
    const glm::vec3& spot() const { return m_spot; }

private:
    StandShapeSettings m_settings;
    bool m_standing = false, m_wrapped = false;
    glm::vec3 m_spot{0.0f};
};

// A skinned model's limb wraps in a pose: its vertices skinned by `boneWorld` (model-space bone transforms, as
// ModelModule::boneWorld gives), grouped by the bone that moves each most, small groups joined to their parent bone's
// until at most `maxLimbs` are left, each group's points then taken through `toLocal` (model space to the shape's
// space, the character's feet). Groups of fewer than 4 points are left out. Each wrap has at most `maxPoints` points
// (evenly picked): the convex hull is made from them.
std::vector<std::vector<glm::vec3>> limbWraps(const ModelData& model, const std::vector<glm::mat4>& boneWorld, const glm::mat4& toLocal,
                                              size_t maxLimbs = 15, size_t maxPoints = 96);

} // namespace khy
