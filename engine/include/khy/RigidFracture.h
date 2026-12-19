#pragma once
// RigidFracture: an object pre-cut into rigid pieces held by breakable
// bonds (ENG-F34, docs/BREAKABLES.md "Without FEMFX").
#include "khy/ImpactFracture.h"
#include "khy/StressSolver.h"
#include "khy/TetMeshAsset.h"

#include <glm/glm.hpp>
#include <glm/gtc/quaternion.hpp>

#include <array>
#include <cstdint>
#include <string>
#include <vector>

namespace khy {

// The chunk-and-bond model of NVIDIA Blast (BSD-3), with no physics
// engine in it: the pieces of an object cut along a Voronoi diagram
// (khy/VoronoiFracture.h), which pieces touch (a bond, as strong as the
// area they share), how much damage each bond has taken, and which pieces
// still hold together. khy::RigidBreakables drives Jolt bodies with it:
// the pieces that hold together are one body, a hit damages the bonds
// near it, and the groups left over become bodies of their own, which
// collide with everything and can be broken again.
struct RigidFracture {
    // One piece: its hull, centre and volume.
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
        // Structures (RigidBreakables::Options::structural): what it is
        // made of (index into `materials`) and whether the world holds it
        // (a foundation, a wall it is built into: RayFire's "unyielding").
        uint8_t material = 0;
        bool anchor = false;
        // Cut out of this piece where it was hit (RigidBreakables::Options::fracture);
        // UINT32_MAX for a piece the object came with.
        uint32_t parent = UINT32_MAX;
    };
    // A bond between two pieces: its area and strength.
    struct Bond {
        uint32_t a = 0, b = 0;         // a < b
        float area = 0.0f;             // m^2 shared
        glm::vec3 centre{0.0f};
        float health = 1.0f;           // N s per m^2 it can still take; <= 0: broken
        // From a towards b (0 = work it out from the crack faces).
        glm::vec3 normal{0.0f};
        // True when the bond has broken.
        bool broken() const { return health <= 0.0f; }
    };
    // What pieces are made of, for structures (Chunk::material). Empty:
    // every piece is the object's own material (RigidBreakables::Options).
    struct Material {
        std::string name = "stone";
        float density = 2500.0f;       // kg/m^3
        float strength = 1500.0f;      // N s per m^2 of bond: what a hit takes (setStrength)
        StressLimits limits;           // what it carries under weight
        // Real fracture (RigidBreakables::Options::fracture, task 144): the cut a
        // hit makes, how stiff it is (Young's modulus, Pa, and Poisson's ratio,
        // for how long a hit lasts) and the energy it takes to break up a cubic
        // metre of it (J/m^3: how big the crater is).
        ImpactPatternKind pattern = ImpactPatternKind::Shards;
        float young = 50.0e9f;
        float poisson = 0.25f;
        float crushEnergy = 0.8e6f;
        // Per-cell strength (khy/MaterialLibrary.h): each bond is up to this share stronger or weaker (0 = all alike).
        float cellSpread = 0.0f;
        // Lets go all at once (tempered glass): one broken bond between its pieces in a body breaks them all.
        bool burst = false;
        // Wood's grain (MaterialInfo::grain): bonds across the grain (between splinters lying side by side) take this
        // many times less than bonds along it, so it splits along the grain. 1 = no grain.
        float grain = 1.0f;
        // Laminated glass (BreakStyle::Crack): broken pieces stay hung together on the plastic film between its two
        // sheets (RigidBreakables joins them where they broke), so the sheet cracks and sags but holds.
        bool laminated = false;
        // Steel (MaterialInfo::bendStrength, task 27): a bond of it that "breaks" bends instead. Its health starts at
        // this (N s per m^2), and where it runs out between two pieces of it RigidBreakables joins their bodies with a
        // hinge that resists like the bent beam would (Options::bendSection), so the beam kinks and sags but holds
        // until bent past Options::bendGive. 0 = it breaks as usual.
        float bend = 0.0f;
        // G542: how its loose pieces move (MaterialInfo::rubbleFriction, rubbleBounce, rubbleSpinLoss, rubbleWeight). Below
        // 0 = the breakable's own (RigidBreakables::Options friction, restitution; spin loss automatic); weight 1 = as is.
        float friction = -1.0f;
        // Bounce of its loose pieces (below 0: the breakable's own).
        float restitution = -1.0f;
        // 1/s its loose pieces' spin dies out (below 0: automatic).
        float spinLoss = -1.0f;
        // Gravity times this for its loose pieces, on top of the breakable's own.
        float weight = 1.0f;
    };
    std::vector<Material> materials;
    std::vector<Chunk> chunks;
    std::vector<Bond> bonds;
    // Structures (makeStructure): which of the parts it was given each piece came from (index into that list); empty
    // for other objects. A piece cut later out of one (Chunk::parent) belongs to its parent's part (partOf).
    std::vector<uint32_t> partOfChunk;
    // Per part given (StructurePart::touching): 1 = only touches its neighbours, holds by joints alone.
    std::vector<uint8_t> partTouching;
    // makeStructure: how many of its (sliced) parts it took from the cuts kept from before (structure-parts.bin), not
    // cut again, and whether its bonds were kept too. A first start cuts them all (a town tree 92 ms, ~0 once kept: it
    // read as the profiler's cost, 13 Dec f520), so breakable.structure's log line says it.
    uint32_t partsKept = 0;
    bool bondsKept = false;
    // The part piece `chunk` came from, UINT32_MAX when it isn't a structure's.
    uint32_t partOf(uint32_t chunk) const;
    std::vector<std::vector<uint32_t>> bondsOfChunk; // bond indices per chunk
    // Damage is spread over at least this much area (m^2): a quarter of
    // the median bond, so pieces touching by a sliver aren't paper thin.
    float minBondArea = 0.0f;
    // Fracture modes (khy/FractureModes.h, Sellán et al. 2023): the object's natural ways of coming apart, one value
    // per piece and mode (computeFractureModes). When set and the pieces are still the ones they were made for,
    // damage() wears down the bonds along the faults a hit's projection opens, wherever they are, instead of the
    // bonds round the hit: a pillar hit at its top breaks at its thin waist.
    std::vector<std::vector<float>> modes;

    // How many bonds have broken.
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
    float volumeOf(const std::vector<uint32_t>& chunks) const; // m^3
};

// From a tet mesh cut into pieces (khy::VoronoiCut: mesh + chunkOfTet).
// Hull points are pulled `shrink` metres towards each piece's centre, so
// neighbouring hulls don't overlap when they come apart. Bonds start at
// `strength` (see setStrength).
RigidFracture makeRigidFracture(const TetMeshData& mesh, const std::vector<uint32_t>& chunkOfTet, float strength, float shrink = 0.005f);

struct MaterialInfo;
// The materials structures are built from: any material in the shared library (khy/MaterialLibrary.h, task 220):
// "stone", "concrete", "brick", "wood", "steel", "glass", "aluminium", "kevlar", "adamantium" and the rest, plus what
// the game loads. Values are real ones bent for games: stone holds ~20 MPa pressed but only ~1 MPa pulled, steel holds
// 250 MPa every way and a hit never breaks it. False for a name it doesn't know.
bool structureMaterial(const std::string& name, RigidFracture::Material& out);
// The same from a material already found.
bool structureMaterial(const MaterialInfo& material, RigidFracture::Material& out);

// A building made of boxes (docs/BREAKABLES.md "Weight and supports"):
// columns, slabs, beams, walls, a steel frame. Boxes are axis-aligned in
// object space and must touch face to face (not overlap); every two
// pieces of touching boxes are bonded where their faces meet. A box with
// `chunk` > 0 is cut into Voronoi pieces about that wide (a stone wall
// that chips), or, of a bending material (steel), into slices that long
// across its length (places it bends); otherwise it is one piece.
struct StructurePart {
    glm::vec3 centre{0.0f};
    glm::vec3 size{1.0f};
    uint8_t material = 0;          // index into the materials passed in
    bool anchor = false;           // held by the world
    float chunk = 0.0f;            // > 0: piece size (m), cut
    uint32_t seed = 1;             // the cut (same seed, same pieces)
    // The way the grain runs (0 x, 1 y, 2 z) for a material with grain (wood): its pieces come out that many times
    // longer this way (StructureOptions::exact cuts only) and it splits along it more easily.
    int grainAxis = 1;
    // Turned about its centre (a roof's sloping sheet, a model's piece: khy::modelIslands). Its size and grain are along
    // its own turned axes. A turned part is bonded to the others where their faces lie on each other (any angle).
    glm::quat rotation{ 1.0f, 0.0f, 0.0f, 0.0f };
    // Joined to these parts (their index in the list given) besides where faces touch: a sloping roof sheet on a
    // wall's top edge touches it along a line, no face, so it is joined where the two come nearest, by joinArea m^2.
    std::vector<uint32_t> joins;
    float joinArea = 0.004f;
    // Only touches the parts next to it: its bonds carry pressing (a board on a stud takes weight) but next to nothing
    // pulled or slid, until joints tie it (RigidBreakables::addJoint: nails, screws, plaster). Without any it falls.
    bool touching = false;
};
// How to build a structure: cell size and bond strength.
struct StructureOptions {
    float cell = 0.1f;             // voxel size the boxes are cut at (m)
    size_t maxPiecesPerPart = 48;
    float shrink = 0.005f;         // see makeRigidFracture
    bool mergeFaces = true;        // flat outside faces as few rectangles, not two triangles per voxel face (same surface)
    // Pieces cut exactly (task 144): each box is split along the Voronoi
    // planes themselves, so every piece is a convex solid with flat crack
    // faces, bonded exactly where it touches its neighbours (Müller 2013 §3:
    // pieces that share a face lie in the same plane with opposite normals).
    // Off: the box is voxelized at `cell` and the voxels are cut (stepped
    // crack faces, hulls that overlap a little).
    bool exact = false;
    // Steel bends (task 27): parts of a bending material (MaterialInfo::bendStrength, steel and aluminium) are cut in
    // slices `chunk` long and bonded to each other by their bend strength, so a big hit kinks a beam where it lands
    // (RigidBreakables makes the hinge). Off (the default, as before task 27): their bonds hold whatever hits them.
    // On for a building whose steel should give: the destruction demo's frame buildings, Lua { bend = true }.
    bool bend = false;
};
// Builds a structure of parts held together by bonds.
RigidFracture makeStructure(const std::vector<StructurePart>& parts, std::vector<RigidFracture::Material> materials, const StructureOptions& options = {});

} // namespace khy
