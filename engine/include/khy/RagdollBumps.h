#pragma once
// Bodies react to each other (task 176, "bodies react to each other"): a fighter knocked off its feet, or flung, that
// runs into another body passes the blow on. A pure check over the two bodies' parts (world boxes, as the ragdoll's
// bodies are), no physics of its own: the game (ScriptRagdoll) calls it each frame for the moving ragdolls near
// others and lands what it finds as a hit (khy/PoweredRagdoll.h decides flinch, stagger or fall).
//
//   if (auto bump = khy::findBump(moving, other, 1.0f / 60.0f, {}))
//       otherRagdoll.hit(nearestPart(bump->point), bump->push, ...);
//
// A part of the moving body touches the other one (a part's box, or, for a body that is only animated now, a standing
// capsule from its feet up) while it moves toward it faster than `minSpeed`: the push the other body gets is that
// closing speed x `share` (the two weigh about the same) along the way the part moves; the mover loses as much on every
// part (ScriptRagdoll::bumpBodies, 176 round 2), so the two go on together instead of one sinking into the other.
#include <glm/glm.hpp>

#include <optional>
#include <vector>

namespace khy {

// A body for the check: its parts now and a frame before (world), and their boxes' half sizes. With no parts it is a
// standing capsule (`feet`, `height`, `radius`), a body the animation has.
struct BumpBody {
    std::vector<glm::mat4> parts, before;
    std::vector<glm::vec3> halfExtents;
    glm::vec3 feet{ 0.0f };
    float height = 1.75f;
    float radius = 0.28f;
};
// The rules in numbers.
struct BumpRules {
    float minSpeed = 1.5f; // m/s a part must close in faster than to pass a blow on
    float share = 0.5f;    // of the closing speed the struck body gets
    float most = 8.0f;     // m/s at most
};
// What a bump does: where it lands, the push it gives the struck body (m/s) and which of the mover's parts gave it.
struct RagdollBump {
    glm::vec3 point{ 0.0f };
    glm::vec3 push{ 0.0f };
    float closing = 0.0f; // m/s the part came in with
    int moverPart = -1;
    int struckPart = -1;  // the struck body's part, -1 for a standing capsule
};
// The hardest bump of `mover`'s parts on `struck` over the last `dt` s, or none.
std::optional<RagdollBump> findBump(const BumpBody& mover, const BumpBody& struck, float dt, const BumpRules& rules);

// Distance from `p` to a ragdoll part: a box `half` round the body's frame `part` (world), taken as a capsule along its
// local Y (the way the ragdoll's limbs run) of radius max(half.x, half.z); 0 inside.
float distanceToPart(const glm::mat4& part, const glm::vec3& half, const glm::vec3& p);

} // namespace khy
