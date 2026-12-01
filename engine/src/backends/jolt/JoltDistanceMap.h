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
    bool clothOnFaces = false; // cloth lies on the real faces (the map) instead of on the hull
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

} // namespace khy
