#pragma once

#include "khy/RigidBreakables.h"

#include <glm/glm.hpp>

#include <cstdint>

// Credit: original (written here for CB TASKS 1.28/1.29; no outside source).
// A point pinned to one piece of a breakable (CB TASKS 1.28/1.29: a C4 stuck to a wall rides the piece it
// is on when the wall cracks and that piece falls or flies). The pin keeps where it sits in the piece's own
// space, so it follows the piece through every split; a piece cut again by real fracture
// (RigidBreakables::Options::fracture) is found again as the nearest piece still there. Lua:
// breakable.pin / breakable.pinned / breakable.unpin (ScriptBreakables.cpp).
//
//   khy::BreakablePin pin;
//   if (khy::pinBreakable(rb, hit.body, hit.point, hit.normal, pin)) ...
//   const khy::PinPose p = khy::followPin(rb, pin); // each frame: p.point, p.normal, p.loose, p.gone
namespace khy {

class ScriptVM;

// A pinned point: which piece it is on and where in that piece (fill it with pinBreakable).
struct BreakablePin {
    RigidBreakables::ObjectId object = 0;
    uint32_t chunk = 0;
    glm::vec3 local{0.0f};       // the point, in the piece's object space
    glm::vec3 localNormal{0.0f, 1.0f, 0.0f};
    glm::vec3 start{0.0f};       // where it was pinned (world)
    glm::vec3 last{0.0f};        // where it was last frame (world)
    glm::vec3 lastNormal{0.0f, 1.0f, 0.0f};
    uint64_t version = 0;        // the object's version when the piece was last looked up
};

// Where a pin is this frame (followPin).
struct PinPose {
    glm::vec3 point{0.0f};
    glm::vec3 normal{0.0f, 1.0f, 0.0f};
    bool loose = false; // the piece has moved from where it was pinned (more than 2 cm): it broke out
    bool gone = false;  // the piece (and every piece near the pin) is gone: point is where it was last
};

// Pins `point` (world, on or near the piece) with its surface `normal` to the piece of a breakable that
// `body` is. False when no breakable owns `body`.
bool pinBreakable(const RigidBreakables& rb, RigidWorld::BodyId body, const glm::vec3& point, const glm::vec3& normal, BreakablePin& out);

// Pins `point` to the nearest breakable piece within `reach` m of it (any body: standing or loose).
// False when there is none.
bool pinBreakableNear(const RigidBreakables& rb, const glm::vec3& point, const glm::vec3& normal, float reach, BreakablePin& out);

// Where the pin is now. Call it once a frame (or step): it keeps up with splits and re-cuts.
PinPose followPin(const RigidBreakables& rb, BreakablePin& pin);

// Lua (called from ScriptBreakables::bind):
//   breakable.pin(pos [, normal [, reach = 0.3]]) -> pin, or nil when no breakable piece is within reach
//   breakable.pinned(pin) -> pos, normal, loose, gone (nil when unpinned)
//   breakable.unpin(pin)
void bindBreakablePins(ScriptVM& vm, const RigidBreakables& rb);

} // namespace khy
