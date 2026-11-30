#pragma once

// RigidWorld::Shape::DistanceMap for Jolt: a moving body that touches on its real faces (khy/DistanceMap.h). Its own
// file, built without C++ RTTI as Jolt is (a class derived from Jolt's Shape needs Jolt's type info otherwise).

#include <Jolt/Jolt.h>
#include <Jolt/Physics/Collision/Shape/Shape.h>

#include <glm/glm.hpp>

#include <cstdint>
#include <vector>

namespace khy {

// How map bodies turn their touching points into contacts (RigidWorld::Settings::mapOnePlane, mapGapRule).
struct JoltMapRules {
    bool onePlane = false;
    bool gapRule = true;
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
