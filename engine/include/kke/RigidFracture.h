#pragma once
// RigidFracture: an object pre-cut into rigid pieces held by breakable
// bonds (ENG-F34, docs/BREAKABLES.md "Without FEMFX").
#include "kke/TetMeshAsset.h"

#include <glm/glm.hpp>

#include <array>
#include <cstdint>
#include <vector>

namespace kke {

// The chunk-and-bond model of NVIDIA Blast (BSD-3), with no physics
// engine in it: the pieces of an object cut along a Voronoi diagram
// (kke/VoronoiFracture.h), which pieces touch (a bond, as strong as the
// area they share), how much damage each bond has taken, and which pieces
// still hold together. kke::RigidBreakables drives Jolt bodies with it:
// the pieces that hold together are one body, a hit damages the bonds
// near it, and the groups left over become bodies of their own, which
// collide with everything and can be broken again.
struct RigidFracture {
    struct Chunk {
        std::vector<glm::vec3> hull;   // corner points for a convex hull (object space)
        glm::vec3 centre{0.0f};        // centre of volume
        float volume = 0.0f;           // m^3
        // The faces where it was joined to other pieces (its broken
        // insides), triangles facing out of the piece, object space.
        std::vector<glm::vec3> crackFaces;
        std::vector<uint32_t> crackFaceNeighbour; // per crack triangle: the piece on the other side
        // Its share of the object's outside, triangles facing out (to draw
        // a plain object, e.g. Lua's breakable.box, without a model).
        std::vector<glm::vec3> outerFaces;
    };
    struct Bond {
        uint32_t a = 0, b = 0;         // a < b
        float area = 0.0f;             // m^2 shared
        glm::vec3 centre{0.0f};
        float health = 1.0f;           // N s per m^2 it can still take; <= 0: broken
        bool broken() const { return health <= 0.0f; }
    };
    std::vector<Chunk> chunks;
    std::vector<Bond> bonds;
    std::vector<std::vector<uint32_t>> bondsOfChunk; // bond indices per chunk
    // Damage is spread over at least this much area (m^2): a quarter of
    // the median bond, so pieces touching by a sliver aren't paper thin.
    float minBondArea = 0.0f;

    size_t brokenCount() const;
    // Every bond's health set to `strength` (N s per m^2: the impulse a
    // square metre of bond takes before it gives).
    void setStrength(float strength);

    // A hit: `impulse` (N s) at `point` (object space), spread over the
    // bonds within `radius` metres of it, each taking impulse x falloff /
    // its area; falloff is 1 within radius / 2 and goes down linearly to 0
    // at radius (Blast's min and max radius). Only bonds
    // between `chunks` (a body's pieces; empty = all). Returns how many
    // bonds broke now.
    size_t damage(const glm::vec3& point, float impulse, float radius, const std::vector<uint32_t>& chunks = {});
    // Breaks one bond outright (a network client following its host).
    bool breakBond(uint32_t a, uint32_t b);

    // `chunks` split into the groups that still hold together, each
    // sorted, groups ordered by their first piece: the same on every machine.
    std::vector<std::vector<uint32_t>> islands(const std::vector<uint32_t>& chunks) const;

    // Mass-weighted centre and total volume of some pieces.
    glm::vec3 centreOf(const std::vector<uint32_t>& chunks) const;
    float volumeOf(const std::vector<uint32_t>& chunks) const;
};

// From a tet mesh cut into pieces (kke::VoronoiCut: mesh + chunkOfTet).
// Hull points are pulled `shrink` metres towards each piece's centre, so
// neighbouring hulls don't overlap when they come apart. Bonds start at
// `strength` (see setStrength).
RigidFracture makeRigidFracture(const TetMeshData& mesh, const std::vector<uint32_t>& chunkOfTet, float strength, float shrink = 0.005f);

} // namespace kke
