// Megastructures that break (G260, Kees 2026-12-01 demo review: "crash destruction and bending").
//
// A megastructure of levels/megastructures.level.json stands as one of the
// town's boxes until a plane flies into it hard. Then the floor block it hit
// is blown open where it hit (its blocks there fly off as rubble), and the
// tower above it becomes real bodies on a physics world of its own (Jolt,
// khy::RigidWorld): the hit block's remaining columns hold the tower up,
// welded to the stump below and pinned (ball joints) to the block above; the blocks above are
// joined by hinges that let the tower bend a few degrees at each joint.
// A weld or hinge that carries more than it was built for lets go, and a
// column whose foot carries too much is crushed to rubble. The columns next
// to the hole carry the most (the tower's weight is no longer over the middle
// of what is left), so they go first and the tower tips toward the hole,
// bends at its hinges and comes down.
// Nothing is scripted: where it falls is the weight and the hole.
//
// What each megastructure is made of (the level file's props, so the
// editor's Level panel edits them; left out: the defaults below):
//   segment  m, the height of one block (20)
//   strength how many times its normal load a weld or hinge carries before it lets go (4)
//   bend     degrees each hinge bends before it stops and only breaking is left (5)
//   hole     the share of the width a crash blows out (0.7: more than half, so the tower tips toward it)
// Local only: in an online game each machine breaks its own copy.
#pragma once

#include "khy/RigidWorld.h"

#include <glm/glm.hpp>
#include <glm/gtc/quaternion.hpp>

#include <cstddef>
#include <cstdint>
#include <memory>
#include <vector>

namespace flying {

class Town;

class MegaWreck {
public:
    // `ground`: the city's ground height, where the pieces land.
    explicit MegaWreck(float ground);
    ~MegaWreck();
    MegaWreck(const MegaWreck&) = delete;
    MegaWreck& operator=(const MegaWreck&) = delete;

    // A plane flew into building `index` of `town` at `point` going `velocity`. A megastructure breaks (once):
    // the town's box is cut down to the stump under the hit block, the rest becomes bodies. False when the
    // building is no megastructure or broke already.
    bool hit(Town& town, int index, const glm::vec3& point, const glm::vec3& velocity);
    // Simulates `dt` seconds; welds and hinges carrying too much let go.
    void step(float dt);

    // One body of a broken megastructure, as drawn: a box of half size `half` in `colour`.
    struct Piece {
        khy::RigidWorld::BodyId body = 0;
        glm::vec3 half{1.0f};
        glm::vec3 colour{0.5f};
        bool windows = false; // a whole floor block: window bands round it
        bool gone = false;    // crushed to rubble (its body is out of the world): not drawn
    };
    const std::vector<Piece>& pieces() const { return m_pieces; }
    // Where piece `i` is now (its box, centred on the origin, to the world).
    glm::mat4 transform(size_t i) const;
    // Set when a hit added pieces since the last call (a renderer makes their meshes).
    bool takeAdded();

    // A sphere against every piece: the deepest overlap and the way out (as Town::touches).
    bool touches(const glm::vec3& center, float radius, glm::vec3& normal, float& depth) const;
    // A bullet from `from` to `to`: the first piece on the way (0..1).
    bool blocks(const glm::vec3& from, const glm::vec3& to, float& t) const;

    // Counts, for logs and the proof.
    size_t joints() const { return m_links.size(); }
    size_t broken() const { return m_broken; }
    size_t crushed() const { return m_crushed; }
    size_t awake() const;
    // The highest piece's middle and how far it leans from upright (degrees): the proof's log.
    glm::vec4 top() const;

private:
    struct Link {
        khy::RigidWorld::JointId joint = 0;
        int crush = -1;     // a column's foot: the piece that is crushed to rubble when it lets go
        float limit = 0.0f; // N: more than this, held over kHold (Megastructures.cpp), and it lets go
        float load = 0.0f;  // N: what it carried, averaged over that time (a one-step jolt is not a load)
        float bend = -1.0f; // a hinge: degrees it bends before it stops; held at that stop for kHold, it snaps
        float stopped = 0.0f; // s it has been at its stop
    };
    void crush(size_t piece);
    khy::RigidWorld::BodyId addPiece(const glm::vec3& centre, const glm::vec3& half, const glm::vec3& colour, bool windows, float density,
                                     const glm::vec3& velocity);
    std::unique_ptr<khy::RigidWorld> m_world;
    std::vector<Piece> m_pieces;
    std::vector<Link> m_links;
    std::vector<int> m_done; // town buildings already broken
    size_t m_broken = 0, m_crushed = 0;
    bool m_added = false;
    float m_time = 0.0f;
    uint32_t m_rng = 12345u;
};

} // namespace flying
