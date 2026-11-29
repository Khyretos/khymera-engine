#pragma once
// BreakableLink: what NetModule needs from a kind of breakable to make it
// break the same way on every machine (docs/NETWORKING.md "Breakables").

#include <cstdint>
#include <utility>
#include <vector>

namespace khy::net {

// Breakables that come apart along fixed borders between pre-cut pieces:
// FEMFX's (PhysicsModule, khy::BreakGraph) and the rigid ones on Jolt
// (khy::RigidBreakables). The host's break on their own and NetModule
// sends the borders that broke; a client's copies are followers that only
// break along the borders they're given. `handle` is the breakable's id
// in its own system.
class BreakableLink {
public:
    virtual ~BreakableLink() = default;
    // A number that is the same only for breakables cut into the same
    // pieces (the fracture seed, or a hash of the cut): a client whose copy
    // differs leaves it alone instead of breaking it wrongly. 0 = no such breakable.
    virtual uint32_t breakableSeed(uint32_t handle) const = 0;
    // Cheap: polled every frame; brokenBorders() is fetched when it changes.
    virtual size_t brokenBorderCount(uint32_t handle) const = 0;
    virtual std::vector<std::pair<uint32_t, uint32_t>> brokenBorders(uint32_t handle) const = 0; // (piece, piece)
    // A follower never breaks on its own, only in applyBrokenBorders().
    virtual void setBreakableFollower(uint32_t handle, bool follow) = 0;
    // Breaks these borders (ones already broken are skipped). Returns how many broke now.
    virtual size_t applyBrokenBorders(uint32_t handle, const std::vector<std::pair<uint32_t, uint32_t>>& borders) = 0;
};

} // namespace khy::net
