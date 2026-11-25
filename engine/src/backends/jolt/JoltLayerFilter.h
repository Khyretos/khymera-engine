#pragma once

// Collision layers for Jolt (RigidWorld::BodyDesc::layers, collidesWith): a group filter where the group id holds the
// layers a body is on and the sub group id the layers it collides with. Its own file, built without C++ RTTI as Jolt
// is (a class derived from Jolt's GroupFilter needs Jolt's type info otherwise).

#include <Jolt/Jolt.h>
#include <Jolt/Physics/Collision/GroupFilter.h>

namespace kke {
JPH::Ref<JPH::GroupFilter> makeJoltLayerFilter();
}
