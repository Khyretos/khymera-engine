#pragma once

// RigidWorld::Shape::DistanceMap for Jolt: a moving body that touches on its real faces (khy/DistanceMap.h). Its own
// file, built without C++ RTTI as Jolt is (a class derived from Jolt's Shape needs Jolt's type info otherwise).

#include <Jolt/Jolt.h>
#include <Jolt/Physics/Collision/Shape/Shape.h>
#include <Jolt/Physics/Collision/SimShapeFilter.h>

#include <glm/glm.hpp>

#include <cstdint>
#include <vector>

namespace khy {

// How map bodies turn their touching points into contacts (RigidWorld::Settings::mapOnePlane, mapGapRule).
struct JoltMapRules {
    bool onePlane = false;
    bool gapRule = true;
    bool clothOnFaces = true; // cloth lies on the real faces (the map); false: on the hull
};

// The look-ahead of the gap rule ("predict one frame", Kees 2026-11-30). Jolt asks it about every pair just before the
// pair is tested, on the thread that tests it; for two map bodies it notes how both move, so the test can also count
// the points that are not touching yet but will be within this step. Without it a ring that lands on one side flips
// about that side and its far side swings 30 mm into what it lands on before anything notices (report section 25).
// One per world: PhysicsSystem::SetSimShapeFilter, and beginStep/endStep around PhysicsSystem::Update (`seconds`: one
// collision step). Outside a step nothing looks ahead: a query is answered from where things are.
class JoltMapLookAhead final : public JPH::SimShapeFilter {
public:
    void beginStep(float seconds);
    void endStep();
    float stepSeconds = 1.0f / 120.0f;
    bool ShouldCollide(const JPH::Body& body1, const JPH::Shape* shape1, const JPH::SubShapeID&, const JPH::Body& body2, const JPH::Shape* shape2,
                       const JPH::SubShapeID&) const override;
};

// Tells Jolt about the shape type. Once, after JPH::RegisterTypes().
void registerJoltDistanceMap();
// The shape of a closed mesh (body space): its points, its distance map and, for everything that is not another map
// body or a box, its convex hull. Null when the mesh has no faces or `hull` is null.
JPH::ShapeRefC makeJoltDistanceMap(const std::vector<glm::vec3>& points, const std::vector<uint32_t>& indices, const JPH::ShapeRefC& hull, int cells,
                                   float pointSpacing, float density, const JoltMapRules& rules);
// True for a shape makeJoltDistanceMap made.
bool isJoltDistanceMap(const JPH::Shape* shape);
// RigidWorld::dent: presses a ball-shaped dent into the shape, in place (`centre` relative to its centre of mass).
// Between steps only, and only on a shape no other body uses. False when the ball does not reach it.
bool joltMapDent(const JPH::Shape* shape, const glm::vec3& centre, float radius);

// RigidWorld::touchView: what each surface point of map body `a` does against map body `b`, by the rules the touch
// test of two map bodies uses (the same reach, look-ahead and counting). `io` holds one entry per point of `a`, in
// its order; a call only ever raises an entry's state, so one list can be run against several bodies. First call:
// pass it empty. v, w: m/s and rad/s of each body; seconds: one collision step.
struct JoltTouchViewPoint {
    glm::vec3 at{0.0f};  // world
    glm::vec3 out{0.0f}; // the way out of the other body there (states 2 and 3)
    float gap = 0.0f;    // m to the other body's faces, negative inside (states 1 to 3)
    uint8_t state = 0;   // 0 skipped with its group, 1 read: too far, 2 near, does not count, 3 counts as a touch
};
void joltMapTouchView(const JPH::Shape* a, JPH::Mat44Arg comA, const glm::vec3& vA, const glm::vec3& wA, const JPH::Shape* b, JPH::Mat44Arg comB,
                      const glm::vec3& vB, const glm::vec3& wB, float seconds, float reach, std::vector<JoltTouchViewPoint>& io);

} // namespace khy
