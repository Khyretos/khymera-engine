#pragma once

#include <glm/glm.hpp>
#include <glm/gtc/quaternion.hpp>

#include <cstddef>
#include <cstdint>
#include <functional>
#include <memory>
#include <vector>

namespace kke {

class TaskPool;
class MpmWaterGpu;

// The water's settings: the tank box, particle size and the physics.
struct MpmWaterParams {
    // The tank: water stays inside this box, with a wall on every side
    // (leave the top high above the water for an open tank).
    glm::vec3 boundsMin{-1.0f, 0.0f, -1.0f}, boundsMax{1.0f, 2.0f, 1.0f};
    float cellSize = 0.05f;    // grid spacing (m); fill() puts 2 x 2 x 2 particles in a cell
    float density = 1000.0f;   // kg/m^3: what a body floating in it feels
    // How fast pressure travels (m/s). Real water's 1,500 m/s would need a
    // thousand substeps a frame; at 12 a metre of water is squeezed about
    // 7% at the bottom, which reads as water. Higher: stiffer, more substeps.
    float soundSpeed = 12.0f;
    float viscosity = 0.0f;    // kinematic (m^2/s): 0 for water (the method's own smoothing is plenty), ~0.01 for syrup
    // How hard a stretched particle may pull on its neighbours, as the
    // pressure of that much squeeze (1 - J): a little holds the surface
    // together, more makes water stringy. 0 = never pulls.
    float tension = 0.01f;
    float wallFriction = 0.0f; // 0 = walls slip, 1 = water sticks to them
    glm::vec3 gravity{0.0f, -9.81f, 0.0f};
    float maxSpeed = 15.0f;    // m/s cap (a body hitting it hard can't fling water faster)
    float cfl = 0.4f;          // a substep moves a particle at most this many cells (stability)
    int maxSubsteps = 40;      // per step(); past it, substeps get longer and maxSpeed holds things together
    size_t maxNodes = 8u << 20; // grid budget: the constructor throws past it

    // Melting and freezing (off by default: water as before). Each particle
    // has a temperature and is liquid or solid. Solid particles (ice, wax,
    // chocolate) hold their shape as a stiff elastic body (fixed corotated,
    // Hu et al. 2018's jelly with the stiffness turned up); past meltPoint
    // they take in latent heat and then flow, and liquid below it gives
    // the heat back and then sets in the shape it has. Heat spreads
    // between neighbours through the grid and comes from heat zones,
    // bodies and the air. On the GPU too (setGpu), up to
    // MpmWaterGpu::kMaxHeatZones heat zones; with more it steps on the CPU.
    bool thermal = false;
    float meltPoint = 0.0f;            // degrees C
    // Heat to melt (or freeze) a particle, as the temperature change the
    // same heat would make: real water's 334 kJ/kg over 4.18 kJ/kg K = 80.
    float latentHeat = 80.0f;
    // How fast heat spreads (m^2/s). Real water's 1.4e-7 would take hours
    // to show; 2e-3 melts a fist-sized lump of ice in warm water in about ten seconds.
    float thermalDiffusivity = 2e-3f;
    float ambientTemperature = 20.0f;  // the air
    float ambientRate = 0.0f;          // 1/s: how fast every particle drifts to the air's temperature
    // The solid's stiffness, as how fast a push travels through it (m/s).
    // Real ice's 3,000 m/s would need hundreds of substeps; 20 already
    // reads as a hard block that bumps and slides. Substeps follow it.
    float solidSoundSpeed = 20.0f;
    float solidPoisson = 0.3f;
    // How fast a solid's wobble dies down (m^2/s, a viscosity inside it):
    // without it an ice cube bounces like rubber.
    float solidDamping = 0.1f;
};

// What a new particle is (MpmWaterParams::thermal): its temperature and
// whether it starts solid. Without thermal it is water at the air's
// temperature whatever this says.
struct MpmSpawn {
    float temperature = 20.0f;
    bool solid = false;
};

// A region that heats or cools the water inside it (a hob under a pan, a
// freezer, a lava vent): particles in the box drift to `temperature` at
// `rate` (1/s).
struct MpmHeatZone {
    glm::vec3 min{0.0f}, max{0.0f};
    float temperature = 100.0f;
    float rate = 1.0f;
};

// A body in the water: boxes and spheres the water pushes and is pushed
// by (crates, barrels, a boat's hull as a box, the tank's pillars). The
// caller fills these in before step() (kke::WaterBodyLink copies them from
// a RigidWorld) and reads deltaVelocity after it.
struct MpmWaterBody {
    bool sphere = false;
    glm::vec3 position{0.0f};
    glm::quat rotation{1.0f, 0.0f, 0.0f, 0.0f};
    glm::vec3 halfExtents{0.5f};   // box; a sphere's radius is halfExtents.x
    glm::vec3 velocity{0.0f}, angularVelocity{0.0f}; // world axes, rad/s
    float mass = 0.0f;             // kg; 0 = the water can't move it (walls, kinematic bodies)
    float friction = 0.0f;         // 0 = water slides along it, 1 = drags it along
    // Params::thermal: particles within a cell of it drift to its
    // temperature at heatRate (1/s); 0 = it doesn't heat or cool.
    float temperature = 20.0f;
    float heatRate = 0.0f;
    uint32_t user = 0;             // the caller's id (a RigidWorld::BodyId)
    // After step(): what the water did to it over the step, as velocity
    // changes (gravity left out: the body's own physics adds that).
    glm::vec3 deltaVelocity{0.0f}, deltaAngularVelocity{0.0f};
};

// Water as particles on a grid: the Moving Least Squares Material Point
// Method (Hu et al., "A Moving Least Squares Material Point Method with
// Displacement Discontinuity and Two-Way Rigid Body Coupling", SIGGRAPH
// 2018; docs/RESEARCH.md), with APIC transfers (each particle carries its
// velocity's gradient, so swirls survive) and a weakly compressible fluid.
// Where kke::ParticleFluid (Position Based Fluids) is for lava and small
// pours, this is for water in bulk: dam breaks, waves sloshing in a tank,
// splashes, and bodies that float, bob and sink in it.
//
// Per substep: particles -> grid (mass and momentum, plus each particle's
// pressure and swirl), grid velocities (gravity, walls, bodies: water
// moving into a body is stopped there and the body gets that momentum),
// bodies (their share of the substep), grid -> particles (new velocity,
// its gradient, volume). Nothing searches for neighbours: the grid is the
// neighbourhood, which is what makes it suit a GPU.
//
// Explicit, so a substep is short (cfl cells of travel, and pressure
// crossing at most cfl cells); step() takes as many as the frame needs
// (about 14 a 60 Hz frame at the defaults).
//
// On the CPU every pass is split over a TaskPool and the result does not
// depend on the thread count (particles write the grid in blocks, four
// colours of them one after another). On the GPU (setGpu; kke::MpmWaterGpu) the
// particles stay on the GPU and each step reads back positions and
// velocities. Pure C++ without a GPU: tests/test_mpm_water.cpp.
class MpmWater {
public:
    using Params = MpmWaterParams;
    using Body = MpmWaterBody;

    explicit MpmWater(const Params& params = Params{});
    ~MpmWater();
    MpmWater(const MpmWater&) = delete;
    MpmWater& operator=(const MpmWater&) = delete;

    // The settings.
    const Params& params() const { return m_params; }
    // Changing the tank or the cell size needs a new MpmWater; these can change any time.
    void setSoundSpeed(float c) { m_params.soundSpeed = c; }
    // Viscosity (Params::viscosity).
    void setViscosity(float nu) { m_params.viscosity = nu; }
    // Surface tension (Params::tension).
    void setTension(float t) { m_params.tension = t; }
    void setThermalDiffusivity(float d) { m_params.thermalDiffusivity = d; } // Params::thermal: how fast heat spreads
    // Gravity in m/s^2.
    void setGravity(const glm::vec3& g) { m_params.gravity = g; }

    using Spawn = MpmSpawn;

    // One particle (clamped into the tank).
    void add(const glm::vec3& position, const glm::vec3& velocity = glm::vec3(0.0f));
    // The same with a Spawn (its start temperature, solid or liquid).
    void add(const glm::vec3& position, const glm::vec3& velocity, const Spawn& spawn);
    // Water filling min..max: 2 x 2 x 2 particles a cell, jittered a
    // little so they don't line up. Returns how many it added.
    size_t fill(const glm::vec3& min, const glm::vec3& max, const glm::vec3& velocity = glm::vec3(0.0f));
    // The same with a Spawn.
    size_t fill(const glm::vec3& min, const glm::vec3& max, const glm::vec3& velocity, const Spawn& spawn);
    // The inside of a closed triangle mesh (an ice statue, a wax candle, a
    // chocolate bunny), placed by `transform`, filled the same way (a point
    // is inside when a ray from it crosses the surface an odd number of
    // times). Returns how many it added.
    size_t fillMesh(const std::vector<glm::vec3>& vertices, const std::vector<uint32_t>& indices, const glm::mat4& transform,
                    const Spawn& spawn = Spawn{}, const glm::vec3& velocity = glm::vec3(0.0f));
    // Removes every particle.
    void clear();
    // Removes particles for which pred(index) is true (order not kept).
    void removeIf(const std::function<bool(size_t)>& pred);

    // The heat zones, to change.
    std::vector<MpmHeatZone>& heatZones() { return m_heatZones; }
    // Sets the air temperature and how fast the water follows it.
    void setAmbient(float temperature, float rate) {
        m_params.ambientTemperature = temperature;
        m_params.ambientRate = rate;
    }

    // The solid bodies the water touches, to change.
    std::vector<Body>& bodies() { return m_bodies; }
    // The solid bodies.
    const std::vector<Body>& bodies() const { return m_bodies; }
    static constexpr size_t kMaxBodies = 64;

    // Sets the thread pool the water uses.
    void setTaskPool(TaskPool* pool) { m_pool = pool; }
    // Steps on the GPU from now on (null: the CPU). The particles move to
    // the GPU at the next step; setGpu(nullptr) brings them back first.
    void setGpu(std::shared_ptr<MpmWaterGpu> gpu);
    // Whether a GPU stepper is set.
    bool onGpu() const { return m_gpu != nullptr; }

    // Moves the water forward by dt seconds.
    void step(float dt);

    // How many particles there are.
    size_t size() const { return m_x.size(); }
    float particleMass() const { return m_particleMass; } // kg
    // Each particle's position.
    const std::vector<glm::vec3>& positions() const { return m_x; }
    // Each particle's velocity.
    const std::vector<glm::vec3>& velocities() const { return m_v; }
    // Each particle's volume against its rest volume (< 1: squeezed).
    // On the GPU: as of the last download (stepOnCpu, removeIf, setGpu).
    const std::vector<float>& volumes() const { return m_J; }
    // Params::thermal: each particle's temperature (degrees C), whether it
    // is solid (1) or liquid (0), and how far its latent heat has gone
    // (0 = all solid .. 1 = all liquid; in between while melting or setting).
    const std::vector<float>& temperatures() const { return m_T; }
    // Each particle: 1 solid, 0 liquid.
    const std::vector<uint8_t>& solids() const { return m_solid; }
    // Each particle's melt fraction (0 solid .. 1 liquid).
    const std::vector<float>& meltFractions() const { return m_melt; }
    // How many particles are solid.
    size_t solidCount() const;

    // Counts of the last steps: sub-steps, time, speed and GPU use.
    struct Stats {
        int substeps = 0;          // in the last step
        double stepMs = 0.0;       // the last step, as the caller waited for it
        float maxSpeed = 0.0f;     // fastest particle after it (m/s)
        uint64_t gpuSteps = 0, gpuLate = 0; // steps on the GPU, and ones it didn't finish in time (skipped)
    };
    // The counts.
    const Stats& stats() const { return m_stats; }

    // The grid this water uses (for the GPU and tests).
    glm::ivec3 gridSize() const { return m_dims; }
    // The grid's corner in the world.
    glm::vec3 gridOrigin() const { return m_origin; }

    // One step on the CPU whatever setGpu says, from the GPU's state if
    // that has it (KKE_MPM_GPU_CHECK compares the two). The GPU gets the
    // result at its next step.
    void stepOnCpu(float dt);

    // KKE_MPM_GPU_CHECK: one step on both, from the same state, keeping
    // the GPU's. How far apart the particles end up (float rounding and
    // the GPU's fixed-point sums: well under a millimetre a step).
    struct GpuCheck {
        bool done = false;  // false: no GPU (or no water): stepped normally
        size_t particles = 0;
        float maxDifference = 0.0f, meanDifference = 0.0f; // m
        // Params::thermal: the largest temperature difference (C) and how
        // many particles are solid on one and liquid on the other.
        float maxTemperatureDifference = 0.0f;
        size_t phaseMismatches = 0;
        double gpuMs = 0.0, cpuMs = 0.0;
    };
    // Runs one step on the GPU and the CPU and compares them.
    GpuCheck checkGpuStep(float dt);

private:
    friend class MpmWaterGpu;

    // A body during a step: moved and pushed substep by substep.
    struct Proxy {
        glm::vec3 position, halfExtents, velocity, angularVelocity, invInertia; // invInertia: body axes
        glm::quat rotation;
        float invMass, friction;
        bool sphere;
        glm::vec3 dv{0.0f}, dw{0.0f};
    };

    // How many substeps dt needs for the fastest particle and the sound speed to stay stable (1..maxSubsteps).
    int substepsFor(float dt) const;
    // Copies the bodies into this step's proxies.
    void beginStep();
    // Hands each body the velocity and spin the water gave it this step.
    void endStep();
    // One substep on the CPU: particles to grid, grid update, grid back to particles.
    void substep(float dt);
    // Applies the water's push (and gravity) to the movable proxies.
    void integrateBodies(float dt, const glm::vec3* impulse, const glm::vec3* angularImpulse);
    // Steps on the CPU (taking the particles back from the GPU first).
    void stepCpu(float dt, int substeps);

    Params m_params;
    float m_dx, m_invDx, m_particleMass;
    glm::vec3 m_origin; // grid node (0, 0, 0)
    glm::ivec3 m_dims;
    size_t m_nodes;

    // Per particle (caller's order).
    std::vector<glm::vec3> m_x, m_v;
    std::vector<glm::mat3> m_C;
    std::vector<float> m_J;
    // Params::thermal: temperature, solid or not, melt progress, and the
    // solid's deformation gradient (identity while liquid).
    std::vector<float> m_T, m_melt;
    std::vector<uint8_t> m_solid;
    std::vector<glm::mat3> m_F;
    std::vector<Body> m_bodies;
    std::vector<MpmHeatZone> m_heatZones;
    std::vector<Proxy> m_proxies;

    // Per substep scratch.
    std::vector<glm::ivec3> m_base;
    std::vector<glm::mat3> m_affine;
    std::vector<uint32_t> m_order, m_slabStart, m_slabCursor, m_colourBlocks; // particles by block (P2G)
    std::vector<float> m_speed;
    std::vector<int32_t> m_hitBody;     // the body a particle was pushed out of (-1: none), and what it gave it
    std::vector<glm::vec3> m_hitImpulse, m_hitAngular;
    std::vector<glm::vec4> m_grid;      // xyz = momentum, then velocity; w = mass (particle masses)
    std::vector<float> m_gridHeat;      // Params::thermal: mass x temperature, then temperature
    std::vector<glm::vec3> m_layerImpulse; // per z layer of the box x body: 2 vec3 (linear, angular)
    std::vector<uint8_t> m_layerBroken;    // per z layer of the box: a grid node there is not sane (task 124b)
    bool m_particlesUnchecked = true;      // no substep has tested the particles since beginStep() (task 124b)
    std::vector<glm::vec3> m_bodyImpulse;  // per body: 2 vec3, summed over the layers
    glm::ivec3 m_lo{0}, m_hi{-1};       // the nodes this substep touches

    TaskPool* m_pool = nullptr;
    std::shared_ptr<MpmWaterGpu> m_gpu;
    size_t m_gpuValid = 0;              // particles [0, m_gpuValid) are current on the GPU
    bool m_gpuOwns = false;             // the GPU has newer particle state than the CPU arrays' C and J
    uint32_t m_rng = 0x9e3779b9u;
    Stats m_stats;
    float m_lastMaxSpeed = 0.0f;
    bool m_gpuSkipLogged = false;
};

} // namespace kke
