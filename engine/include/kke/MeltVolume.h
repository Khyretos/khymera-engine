#pragma once

#include "kke/StressSolver.h"

#include <glm/glm.hpp>
#include <glm/gtc/quaternion.hpp>

#include <cstddef>
#include <cstdint>
#include <vector>

namespace kke {

class ParticleFluid;

// A solid that can melt: a voxel grid of density (1 = solid, 0 = empty)
// and temperature, drawn as a smooth surface. Poured-on hot liquid
// (kke::ParticleFluid) heats the voxels it touches, heat spreads through
// the solid, and voxels past their melting point lose density — the
// surface recedes where the heat is, and the melted matter comes back out
// as liquid particles of the solid's own material (ice -> water, wax ->
// molten wax). It "feels" like melting, which is the brief; it isn't a
// thermodynamics solver.
//
// Choices (docs/OPTIMIZATION.md):
//  - Latent heat, the cheap way: a voxel at its melting point can't get
//    hotter; extra heat goes into losing density instead. That one rule
//    is why melting looks gradual and eats inward from the contact.
//  - Surface by marching *tetrahedra* (each cell split into the same 6
//    Kuhn tets as kke::voxelizeToTets): 16 cases, no 256-entry tables, no
//    ambiguous configurations, crack-free. Vertices are shared through an
//    edge map and normals come from the density gradient (smooth).
//  - Remeshing only when something melted (dirty flag).
//  - The fluid collides with the solid through signedDistance(): a real
//    signed distance field (two-pass chamfer transform over the voxels,
//    rebuilt only after melting), so a particle that lands deep inside is
//    pushed straight back out in one step instead of shooting up.
//  - Melting collapses (collapse()): the grid's bottom layer is the
//    ground. Solid pieces no longer joined to it (6-connected flood fill
//    over what you see, density > 0.5) fall under gravity, a cell at a
//    time, until they land and merge with whatever they land on; hot,
//    soft material (MeltMaterial::softening) sags into any hole below it.
//    So a block whose middle melts out drops its top, an undercut side
//    breaks off, and wax slumps, instead of pieces floating in the air.
//    Labelling 24^3 voxels costs ~0.1 ms, and runs only after something
//    melted or while something is falling.
//  - It carries its own weight (MeltMaterial::carriesWeight): a piece
//    still joined to the ground by a thin, hot neck doesn't stand on it
//    for ever. Every brick of `brick`^3 voxels is a node of a
//    kke::StressSolver, joined to its neighbours across the solid voxel
//    faces they share and to the ground through its bottom row; the
//    solver finds what each joint carries, and a joint gets weaker as it
//    nears the melting point. An upright joint that gives under what
//    stands on it is crushed: its hotter layer squashes out as melt and
//    the top sinks onto what is left, again and again while it can't
//    carry it. A joint at the side or one pulled apart (an overhang)
//    breaks, and what lost its last path to the ground falls as above. Solved when something melted, at
//    most every `weightInterval` seconds, with a budget per step.
struct MeltMaterial {
    float meltingPoint = 0.0f;       // degrees C
    float heatCapacity = 4.0f;       // how much heat a voxel soaks up per degree (relative units)
    float liquidHeatCapacity = 1.0f; // same for a liquid particle touching it: higher = the liquid
                                     // stays hot longer (lava carries lots of heat; low values crust it instantly)
    float meltRate = 0.02f;          // density lost per degree of heat above the melting point (latent heat)
    float conduction = 3.0f;         // heat spread between voxels per second
    uint8_t liquidMaterial = 1;      // ParticleFluid material id of the melt
    float liquidTemperature = 5.0f;  // temperature of melted-off particles
    float softening = 0.0f;          // degrees below the melting point where it starts to sag (wax, chocolate); 0 = never
    float sagSpeed = 0.15f;          // m/s soft material creeps down into a hole below it

    // Weight (see above). The strengths are a toy's, not the real
    // material's: real ice holds a 50 cm block on a 2 cm stalk; these make
    // a block on the table collapse the way a big one would.
    bool carriesWeight = true;
    float massDensity = 920.0f;      // kg/m^3
    StressLimits strength{ 30.0e3f, 8.0e3f, 12.0e3f }; // Pa, cold
    float weakening = 0.0f;          // degrees below the melting point where it starts getting weaker; 0 = only at it
    float meltStrength = 0.15f;      // share of the strength left at the melting point
    int brick = 2;                   // voxels per side of a solver node (2: 8 voxels; 3: 27, cheaper, coarser)
    float weightInterval = 0.1f;     // s between solves (only after something melted)
    int weightIterations = 32;       // solver budget per step; an unfinished solve carries on
    size_t maxWeightBreaks = 64;     // joints that may give per solve
};

// A solid that can melt: a grid of density and temperature.
class MeltVolume {
public:
    // A grid of dims cells of `cellSize` metres starting at `origin`, empty.
    MeltVolume(const glm::ivec3& dims, const glm::vec3& origin, float cellSize);

    // The material.
    MeltMaterial& material() { return m_material; }
    // The material (read only).
    const MeltMaterial& material() const { return m_material; }
    // Fills a box with material at a temperature.
    void fillBox(const glm::vec3& mn, const glm::vec3& mx, float temperature);
    // Empties it.
    void clear();

    // Heat exchange with every fluid particle near the surface, heat
    // conduction inside, melting, and emission of melted matter as new
    // particles into `fluid` (capped by the fluid's capacity).
    // Returns how many particles were emitted.
    size_t step(float dt, ParticleFluid& fluid);

    // Signed distance estimate (negative inside) and outward normal.
    float signedDistance(const glm::vec3& p, glm::vec3& normal) const;
    float density(const glm::vec3& p) const;        // trilinear, 0..1
    float temperature(const glm::vec3& p) const;    // trilinear

    // Smooth surface at density 0.5. `glow` per vertex = how close to the
    // melting point the solid there is (0 cold .. 1 melting), for shading.
    // Rebuilt only if the density changed since the last call.
    bool rebuildMesh();
    // The surface mesh from rebuildMesh(), in grid space: vertex positions.
    const std::vector<glm::vec3>& meshPositions() const { return m_meshPos; }
    // The mesh's vertex normals.
    const std::vector<glm::vec3>& meshNormals() const { return m_meshNrm; }
    // The mesh's per-vertex glow, 0 cold .. 1 melting.
    const std::vector<float>& meshGlow() const { return m_meshGlow; }
    // The mesh's triangles, three indices each.
    const std::vector<uint32_t>& meshIndices() const { return m_meshIdx; }

    float solidFraction() const;                     // remaining solid / initial solid
    // Voxels per axis.
    const glm::ivec3& dims() const { return m_dims; }
    size_t fallingVoxels() const { return m_fallingVoxels; } // solid voxels falling or sagging after the last step

    // Pieces not joined to the ground (the bottom layer) fall, soft
    // material sags; step() calls it. Public for tests and for a game that
    // carves the volume itself.
    void collapse(float dt);
    // Empties every voxel whose centre is inside the box (a tunnel, an
    // arch, a table's legs: shapes for a game or a test).
    void carveBox(const glm::vec3& mn, const glm::vec3& mx);
    // Weight (MeltMaterial::carriesWeight); step() calls it before
    // collapse(). Melt squeezed out of crushed joints goes into `fluid`
    // (null: it is just gone). Returns how many joints gave.
    size_t carryWeight(float dt, ParticleFluid* fluid);
    // The material's weight settings changed (strength, brick): look again next step.
    void weightChanged();
    // What carryWeight() found: the graph's size, joints that gave, loose voxels and the solve's cost.
    struct WeightStats {
        size_t nodes = 0, bonds = 0;
        size_t crushed = 0, broken = 0;  // joints that gave, all time
        size_t loose = 0;                // voxels cut loose and falling now
        float worst = 0.0f;              // the worst joint's load over its limit (>= 1 gives)
        int iterations = 0;              // solver iterations, last step
        double ms = 0.0;                 // time it took, last step
        bool solving = false;
    };
    // The weight numbers.
    const WeightStats& weightStats() const { return m_weight; }
    // The last solve (node 0 is the ground; bonds as the last solve saw them), for a stress view.
    const StressSolver& weightSolver() const { return m_solver; }
    // Strength left at a temperature (1 cold .. meltStrength at the melting point).
    float strengthAt(float temperature) const;

    // --- Pieces that fell off and move on their own (kke::MeltPieces)
    // Where the grid is in the world: a piece that broke off, fell and
    // turned. Every world-space call (signedDistance, density,
    // temperature, step()'s heat exchange and the melt it gives off, which
    // leaves moving at `velocity`) goes through it. Identity by default;
    // the grid, the mesh and fillBox()/carveBox() stay in the grid's own space.
    void setPose(const glm::mat4& toWorld, const glm::vec3& velocity = glm::vec3(0.0f));
    // The grid-to-world matrix set by setPose() (identity by default).
    const glm::mat4& pose() const { return m_toWorld; }
    // A world position in grid space (unchanged when no pose is set).
    glm::vec3 toLocal(const glm::vec3& world) const { return m_posed ? glm::vec3(m_toLocal * glm::vec4(world, 1.0f)) : world; }
    // A grid-space position in the world (unchanged when no pose is set).
    glm::vec3 toWorld(const glm::vec3& local) const { return m_posed ? glm::vec3(m_toWorld * glm::vec4(local, 1.0f)) : local; }
    // collapse() hands a piece that lost its footing over (takeDetached())
    // instead of dropping it a cell at a time. Off by default.
    bool detachLoose = false;
    // false: step() neither carries weight nor collapses (a piece that is
    // one rigid body: whoever moves it decides where it rests).
    bool standsOnGrid = true;
    // One cell of the grid.
    struct Voxel {
        glm::ivec3 cell{0};
        float density = 0.0f, temperature = 0.0f, meltAccum = 0.0f;
    };
    // The pieces collapse() let go of since the last call (cells of this grid).
    std::vector<std::vector<Voxel>> takeDetached();
    // Every solid island (6-connected over density > 0.5) with its soft
    // fringe; a piece melted through in the middle has two.
    std::vector<std::vector<Voxel>> islands() const;
    // A grid just big enough for `voxels` (cells of `from`'s grid), with
    // its material, cell size, pose and start temperature.
    static MeltVolume fromVoxels(const MeltVolume& from, const std::vector<Voxel>& voxels);
    float solidAmount() const;                     // sum of density (voxels' worth of solid)
    // The solid amount right after filling (what solidFraction() divides by).
    float initialSolid() const { return m_initialSolid; }
    // The size of a voxel in metres.
    float cellSize() const { return m_cell; }
    // The grid's corner, in grid space.
    const glm::vec3& origin() const { return m_origin; }
    // The density of voxel (x, y, z), 0..1; the coordinates must be inside the grid.
    float densityAt(int x, int y, int z) const { return m_density[idx(x, y, z)]; }
    // The temperature of voxel (x, y, z); the coordinates must be inside the grid.
    float temperatureAt(int x, int y, int z) const { return m_temp[idx(x, y, z)]; }
    // Changes whenever the density does (for whoever keeps a collider of it).
    uint64_t version() const { return m_version; }

private:
    // The array index of voxel (x, y, z), x fastest.
    size_t idx(int x, int y, int z) const { return (static_cast<size_t>(z) * static_cast<size_t>(m_dims.y) + static_cast<size_t>(y)) * static_cast<size_t>(m_dims.x) + static_cast<size_t>(x); }
    // The centre of voxel (x, y, z) in grid space.
    glm::vec3 center(int x, int y, int z) const { return m_origin + (glm::vec3(x, y, z) + 0.5f) * m_cell; }
    // A voxel of field `f`; outside the grid: 0 density, the edge distance plus how far out, or the start temperature.
    float at(const std::vector<float>& f, int x, int y, int z) const;
    // Field `f` interpolated between the eight voxel centres around `p`.
    float trilinear(const std::vector<float>& f, const glm::vec3& p) const;
    // The outward normal at `p` (grid space) from the distance field;
    // false (and straight up) outside the grid. signedDistance() without
    // the distance: the mesh only wants the normal.
    bool distanceNormal(const glm::vec3& p, glm::vec3& normal) const;

    glm::ivec3 m_dims;
    glm::vec3 m_origin;
    float m_cell;
    MeltMaterial m_material;
    std::vector<float> m_density, m_temp, m_meltAccum, m_scratch;
    std::vector<float> m_distance;    // signed distance per voxel (negative inside), rebuilt when density changes
    std::vector<float> m_distIn, m_distOut; // rebuildDistance()'s padded working grids, kept between rebuilds
    bool m_distanceDirty = true;
    // Rebuilds the signed distance per voxel (chamfer transform, negative inside) after the density changed.
    void rebuildDistance();
    float m_initialSolid = 0.0f;
    float m_startTemperature = 20.0f; // of the solid when filled (for glow)
    bool m_dirty = true;
    uint64_t m_version = 1;
    glm::mat4 m_toWorld{1.0f}, m_toLocal{1.0f};
    glm::vec3 m_velocity{0.0f};
    bool m_posed = false;
    std::vector<std::vector<Voxel>> m_detached;

    // collapse(): per voxel, the piece it belongs to and how fast / far it
    // has fallen since it last moved a cell.
    std::vector<int> m_label;
    std::vector<uint32_t> m_stack, m_moving;
    std::vector<float> m_fallSpeed, m_fallDistance, m_sag; // m_sag: how far soft material has crept towards the cell below
    bool m_settled = false;   // nothing changed since the last collapse() found everything resting
    size_t m_fallingVoxels = 0;

    // carryWeight(): voxels cut loose (falling until they land), the
    // solver, and which brick and side each of its bonds is (to know
    // where a joint that gave is).
    std::vector<uint8_t> m_loose;
    StressSolver m_solver;
    std::vector<uint32_t> m_bondKey;           // brick * 4 + side (0..2 = +x +y +z, 3 = the ground)
    std::vector<uint8_t> m_cracked;            // per brick * 4 + side: pulled apart, until something next moves
    std::vector<int> m_nodeOfBrick;
    bool m_weightDirty = true, m_weightPending = false;
    float m_weightClock = 0.0f;
    WeightStats m_weight;
    // Builds carryWeight()'s solver graph: the ground node, one node per brick with resting solid, and the bonds between them.
    void buildWeightGraph();
    // Empties voxel `voxel` and turns its density into fluid particles (none without `fluid`); returns the density removed.
    float emitFrom(size_t voxel, ParticleFluid* fluid);

    std::vector<glm::vec3> m_meshPos, m_meshNrm;
    std::vector<float> m_meshGlow;
    std::vector<uint32_t> m_meshIdx;
    // rebuildMesh()'s working memory, kept between rebuilds: the density
    // padded by one empty sample a side, the vertex on each lattice edge
    // (7 edge directions a lattice point) and the edge of each vertex.
    std::vector<float> m_meshField;
    std::vector<uint32_t> m_meshEdge, m_meshEdgeOf;
};

} // namespace kke
