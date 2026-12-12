#pragma once
// NavDebris (G543): rubble that has come to rest goes into a dynamic navmesh as box obstacles, so paths run round a
// slab across a doorway instead of into it; when the piece moves or goes, its obstacle goes too. The navmesh
// is built from static bodies only, and a breakable's loose pieces are not static: without this, a buddy walked its
// path straight into the heap and pushed against it (G543: NPCs stuck on doors and debris). nav.debris in Lua.
#include "khy/ai/NavMesh.h"

#include <cstddef>
#include <cstdint>
#include <glm/vec3.hpp>
#include <vector>

namespace khy::ai {

// Resting loose pieces as a dynamic navmesh's box obstacles, kept in step with the physics (G543).
class NavDebris {
public:
    // Which pieces go in and how many.
    struct Settings {
        float size = 0.6f;  // metres: a piece whose wider side (x or z) is shorter than this is walked over or pushed
        float step = 0.35f; // metres: a piece lower than this is stepped over
        float moved = 0.25f; // metres: a kept piece that moved more than this since it went in is put in again
        int count = 96;     // at most this many at once (the navmesh's obstacle room is shared with the game's own)
    };
    // A loose piece: any key that stays the same for it (a body id), its world bounds, and whether it is at rest.
    // Only resting pieces go in; one already in stays while it is awake but has not moved (a bump or a neighbour
    // waking it for a moment), so the tiles round it are not rebuilt for nothing.
    struct Piece {
        uint64_t key = 0;
        glm::vec3 min{0.0f}, max{0.0f};
        bool resting = true;
    };

    // Makes the navmesh's debris obstacles match `pieces` (every loose piece now, in any order): the ones gone or
    // moved come out, new resting ones that pass the size and step go in, biggest first, up to `count`. A piece the
    // navmesh refuses (its queue is full this frame) is tried again on the next call.
    void sync(NavMesh& nav, const std::vector<Piece>& pieces, const Settings& s);
    // Takes every debris obstacle out (nav.debris(false), a new navmesh).
    void clear(NavMesh* nav);
    size_t count() const { return m_kept.size(); } // pieces in the navmesh now
    // Pieces that passed the size and step on the last sync but are not in (count reached or refused).
    size_t left() const { return m_left; }

private:
    // A piece in the navmesh: its key, its bounds when it went in, its obstacle.
    struct Kept {
        uint64_t key = 0;
        glm::vec3 min{0.0f}, max{0.0f};
        NavMesh::ObstacleId id = 0;
    };
    std::vector<Kept> m_kept;
    size_t m_left = 0;
};

} // namespace khy::ai
