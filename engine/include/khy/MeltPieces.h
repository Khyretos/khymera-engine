#pragma once
// MeltPieces: what breaks off a melting block falls as a real body.
//
// khy::MeltVolume on its own drops a piece that lost its footing a voxel
// at a time, straight down: it never turns, tips or tumbles, and lands
// stuttering. With MeltPieces, the block hands such a piece over
// (MeltVolume::detachLoose) and it becomes a Jolt body of its own
// (khy::RigidWorld): a compound of boxes over its solid voxels, as heavy
// as its material. It falls with gravity, tips off an edge, rolls, and
// lands on the ground, on the standing block (a static collider of it,
// rebuilt as it melts) or on other pieces.
//
// A piece is still a MeltVolume (its own small grid, moved by the body's
// pose), so it keeps melting where it lies: lava heats it, its melt runs
// off, and its body is rebuilt as it shrinks. When melting cuts it in two,
// it tears into two bodies. A hard landing breaks it up: the faster it
// lands and the weaker it is (warm material is weaker, MeltVolume::
// strengthAt), the more pieces, split around where it hit.
//
//   khy::RigidWorld world(settings);              // with a ground body
//   khy::MeltPieces pieces(world, block);         // sets block.detachLoose
//   fluid.addCollider([&](const glm::vec3& p, glm::vec3& n) { return pieces.signedDistance(p, n); });
//   // each step:
//   block.step(dt, fluid);
//   pieces.step(dt, &fluid);
//   world.step(dt);
//   pieces.contacts(world.takeContacts());
#include "khy/MeltVolume.h"
#include "khy/RigidWorld.h"

#include <glm/glm.hpp>

#include <cstddef>
#include <cstdint>
#include <memory>
#include <vector>

namespace khy {

class ParticleFluid;

// What breaks off a melting block, and falls as a real body.
class MeltPieces {
// How readily pieces break, and the smallest that may.
public:
    struct Options {
        float crumble = 1.0f;          // x how readily a piece breaks up landing hard (0 = never)
        float minImpactSpeed = 1.0f;   // m/s: softer landings never break it
        int maxSplit = 6;              // pieces one landing makes at most
        size_t maxPieces = 64;         // no more breaking up past this many
        float friction = 0.7f, restitution = 0.05f;
        float reshapeInterval = 0.2f;  // s between rebuilding a melting piece's body
        float blockInterval = 0.1f;    // s between rebuilding the standing block's collider after it melted
    };
    // Counts of pieces, detached, crumbled and torn.
    struct Stats {
        size_t pieces = 0;
        size_t detached = 0, crumbled = 0, torn = 0; // all time
        size_t blockBoxes = 0;                       // boxes in the standing block's collider
        double ms = 0.0;                             // step() + contacts(), last step
    };

    // Sets block.detachLoose. The world needs a ground (the block's bottom
    // row stands on it); both must outlive this.
    MeltPieces(RigidWorld& world, MeltVolume& block);
    ~MeltPieces();
    MeltPieces(const MeltPieces&) = delete;
    MeltPieces& operator=(const MeltPieces&) = delete;

    Options options;

    // After block.step(), before world.step(): takes what broke off,
    // melts the pieces (into `fluid`; null: only what the block does),
    // tears pieces melted in two, rebuilds bodies that changed.
    void step(float dt, ParticleFluid* fluid);
    // After world.step(), with its contacts: hard landings break pieces up.
    void contacts(const std::vector<RigidWorld::Contact>& contacts);
    // Removes every piece and the block's collider (after a reset).
    void clear();

    // How many pieces there are.
    size_t count() const { return m_pieces.size(); }
    // A piece's volume.
    MeltVolume& piece(size_t i) { return *m_pieces[i].volume; }
    // A piece's volume (read only).
    const MeltVolume& piece(size_t i) const { return *m_pieces[i].volume; }
    // A piece's place in the world.
    glm::mat4 transform(size_t i) const;
    // A piece's physics body.
    RigidWorld::BodyId body(size_t i) const { return m_pieces[i].body; }
    float solidAmount() const; // all pieces, voxels' worth
    // The block and every piece: for the fluid's collider.
    float signedDistance(const glm::vec3& p, glm::vec3& normal) const;
    const Stats& stats() const { return m_stats; } // counts and the last step's time

private:
    struct Piece {
        std::unique_ptr<MeltVolume> volume;
        RigidWorld::BodyId body = RigidWorld::kNoBody;
        uint64_t shapeVersion = 0;
        float reshapeClock = 0.0f;
        float age = 0.0f;
        glm::vec3 centre{0.0f}; // local, of its solid
        float radius = 0.0f;    // bounds around it
    };
    // Boxes over a volume's solid bricks, merged greedily (grid space). Returns the mass.
    static float boxes(const MeltVolume& v, std::vector<std::vector<glm::vec3>>& parts);
    // A dynamic body of boxes over the piece's solid; false when it has none.
    bool makeBody(Piece& p, const glm::vec3& velocity, const glm::vec3& spin);
    // A loose piece with its own body (dropped when under half a voxel of solid).
    void add(MeltVolume&& volume, const glm::vec3& velocity, const glm::vec3& spin);
    void rebuildBlock(); // the standing block's static collider again, from its solid now
    // Piece `index` into `parts` pieces, the first round the voxel nearest worldPoint (whole if too little solid).
    void breakUp(size_t index, int parts, const glm::vec3& worldPoint, float speed);

    RigidWorld& m_world;
    MeltVolume& m_block;
    std::vector<Piece> m_pieces;
    RigidWorld::BodyId m_blockBody = RigidWorld::kNoBody;
    uint64_t m_blockVersion = 0;
    float m_blockClock = 0.0f;
    Stats m_stats;
};

} // namespace khy
