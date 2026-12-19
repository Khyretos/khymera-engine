#pragma once
// Who is near whom, for big servers (row 81, network scale-up): a flat grid of square cells on the ground (x, z), rebuilt each
// snapshot round from where every player (or body) is. A query looks only in the cells a circle touches, so finding a player's
// neighbours costs about the neighbours, not the whole server: with NetConfig::interestRadius set, each client is sent the
// players and bodies near one of its screen's players and no one else.
//
//   InterestGrid g(32.0f);              // cell size: about the query radius or a little under it
//   g.clear(); for (each player) g.add(id, position);
//   std::vector<InterestGrid::Hit> hits; g.within(myPosition, 60.0f, hits);   // ids within 60 m (3D distance), with how far
//
// tests/test_net_scale.cpp checks it against a plain loop over everyone.

#include <glm/glm.hpp>

#include <cstddef>
#include <cstdint>
#include <unordered_map>
#include <vector>

namespace khy::net {

// A uniform grid of things (players or bodies) by where they stand, for "who is within r of here".
class InterestGrid {
public:
    // One thing a query found: its id and how far it is (metres, 3D).
    struct Hit {
        uint16_t id = 0;       // the thing's id as add() was given it
        float distance = 0.0f; // metres from the query point
    };

    // `cellSize` in metres (clamped to at least 1 m).
    explicit InterestGrid(float cellSize = 32.0f);
    // Forgets everything (keeps the memory for the next round).
    void clear();
    // Puts thing `id` at `position` (an id added twice is in twice: add each once a round).
    void add(uint16_t id, const glm::vec3& position);
    // Appends every thing within `radius` of `at` (3D distance) to `out`, in no particular order.
    void within(const glm::vec3& at, float radius, std::vector<Hit>& out) const;
    // Things added since clear().
    size_t size() const { return m_count; }
    // The cell size in metres.
    float cellSize() const { return m_cell; }

private:
    // One thing in a cell.
    struct Item {
        uint16_t id;        // as add() was given it
        glm::vec3 position; // where it stands
    };
    // The cell a ground coordinate falls in.
    int32_t cellOf(float v) const;
    // The map key of cell (cx, cz).
    static uint64_t key(int32_t cx, int32_t cz) { return (uint64_t(uint32_t(cx)) << 32) | uint32_t(cz); }
    std::unordered_map<uint64_t, std::vector<Item>> m_cells; // cell key -> what stands in it (emptied, not erased, by clear)
    float m_cell;                                          // cell size in metres
    size_t m_count = 0;                                    // things added since clear()
};

} // namespace khy::net
