#pragma once

#include "kke/FluidSpray.h"
#include "kke/FluidSurface.h"
#include "kke/Module.h"
#include "kke/MpmWater.h"
#include "kke/MpmWaterGpu.h"
#include "kke/RigidWorld.h"
#include "kke/SphereImpostors.h"
#include "kke/TaskPool.h"
#include "kke/WaterBodyLink.h"

#include <cstdint>
#include <memory>
#include <vector>

namespace kke {
class RigidBodyModule;
}

namespace kke_water {

// A glass-fronted tank of water: a dam breaks, the water sloshes from wall
// to wall, crates float, bob and get carried along, a stone one sinks, and
// a paddle makes waves. Built from engine pieces: kke::MpmWater (MLS-MPM
// water, on the GPU when there is one), kke::WaterBodyLink (the crates are
// Jolt bodies and the water pushes them and is pushed back),
// kke::FluidSurfaceRenderer in clear-water mode (see-through, tinted by
// depth, foam where it churns).
class WaterDemoModule : public kke::Module {
public:
    const char* name() const override { return "WaterDemo"; }
    bool drawsOnGlTier() const override { return true; } // meshes, spray and spheres through the RHI; the water on the processor there
    std::vector<kke::ModuleDependency> dependencies() const override;
    void init(kke::Application& app) override;
    void fixedUpdate(const kke::FixedUpdateContext& ctx) override;
    void update(const kke::UpdateContext& ctx) override;
    void prepass(const kke::PrepassContext& ctx) override;
    void render(const kke::RenderContext& ctx) override;
    void renderTranslucent(const kke::RenderContext& ctx) override;
    void renderShadow(const kke::ShadowRenderContext& ctx) override;

    void reset();
    // The ice scene (KKE_WATER_SCENE=ice, or the panel): an ice ring
    // dropped in warm water, a freezer at the left end and a hot plate at
    // the right (MpmWaterParams::thermal).
    void resetIce();
    void dropIce();
    void dropCrate(bool stone);
    void makeWave();

private:
    struct Crate {
        kke::RigidWorld::BodyId body;
        glm::vec3 halfExtents, color;
    };
    void defineInput();
    void buildPanel();
    void buildTank();
    // The panel's Water detail and filter into the cell size and both surfaces' settings.
    void applyDetail();
    void applySurfaceSettings();
    void clearCrates();
    // Spray (m_sprayDrops): water particles with little water around them.
    void countNeighbours(const std::vector<glm::vec3>& x);
    bool isSpray(size_t particle) const;

    kke::Application* m_app = nullptr;
    kke::RigidBodyModule* m_bodies = nullptr;
    std::unique_ptr<kke::TaskPool> m_pool;
    std::shared_ptr<kke::MpmWaterGpu> m_gpu;
    std::unique_ptr<kke::MpmWater> m_water;
    kke::WaterBodyLink m_link;
    std::vector<Crate> m_crates;
    kke::RigidWorld::BodyId m_paddle = kke::RigidWorld::kNoBody;
    float m_waveTime = -1.0f;   // seconds into the paddle's stroke (< 0: resting)

    std::unique_ptr<kke::FluidSurfaceRenderer> m_surface;
    std::unique_ptr<kke::FluidSurfaceRenderer> m_iceSurface; // the ice scene's frozen particles as one surface
    std::unique_ptr<kke::SphereImpostorRenderer> m_spheres;
    std::unique_ptr<kke::FluidSprayRenderer> m_spray; // spray drops as soft streaks (task 140)
    std::vector<kke::FluidSprayRenderer::Drop> m_drops;
    std::unique_ptr<kke::DynamicMeshRenderer> m_tank, m_cube;
    std::vector<kke::FluidSurfaceRenderer::Particle> m_surfaceScratch, m_iceSurfaceScratch;
    std::vector<kke::SphereImpostorRenderer::Sphere> m_sphereScratch, m_iceScratch;

    float m_cell = 0.0f;          // the water's grid spacing (KKE_WATER_CELL; by default finer on a GPU)
    float m_cellCm = 0.0f;        // the panel's "Water detail" (cm): becomes m_cell at the next reset
    // The water surface's depth filter: narrow-range (flat water, sharp
    // edges) or the older bilateral one (KKE_WATER_FILTER=bilateral). Ice is always bilateral.
    bool m_narrowRange = true;
    bool m_pipelined = true;      // MpmWaterGpu::setPipelined (KKE_MPM_GPU_PIPELINE=0: off)
    bool m_softThickness = true;
    bool m_sprayDrops = true;     // lone particles as small drops, not glass balls in the surface (KKE_WATER_SPRAY=0: off)
    std::vector<uint16_t> m_counts, m_countTmp; // particles in each cell's 3x3x3, for the spray test
    std::vector<uint32_t> m_cellOf;             // each particle's cell (UINT32_MAX: outside the box)
    // prepass over the threads: what each particle is drawn as, and where
    // each run of kRun particles starts in the surface list.
    static constexpr size_t kRun = 8192;
    std::vector<uint8_t> m_kind;
    std::vector<size_t> m_runStart, m_runInside;
    // Particles buried inside the water skip the surface's depth pass
    // (KKE_WATER_CULL=0 or the panel: draw them all). PF2.
    bool m_cullInside = true;
    static constexpr uint16_t kInsideCount = 210;
    size_t m_insideCount = 0;
    bool isInside(size_t i) const;
    bool m_sprayTestOnly = false;               // KKE_WATER_SPRAY=test: time the test alone
    // Task 140 (Kees: the spray showed as small spheres on the surface).
    // A lone particle is spray unless it is slow (m_sprayMinSpeed) and
    // lies on the floor or against a wall: then it is a thin film, and
    // joins the surface, drawn m_filmSpread times bigger so the film's
    // sparse particles run together. Spray is drawn as soft streaks
    // (kke::FluidSprayRenderer); KKE_WATER_SPRAY=balls (or the panel)
    // shows the old look: every lone particle a lit ball.
    bool m_sprayBalls = false;
    float m_sprayMinSpeed = 0.8f;               // m/s
    float m_filmSpread = 1.6f;                  // times the surface particle's radius
    static constexpr uint16_t kFilmCount = 8;   // a film has at least a cell's worth of water round it
    size_t m_sprayCount = 0;                    // drops drawn this frame
    double m_sprayMs = 0.0;                     // the spray test's CPU time, smoothed (panel and log)  // FluidSurfaceRenderer::Settings::softThickness (KKE_WATER_SOFT=0: off)
    bool m_smoothSurface = true;  // clear water vs. the raw particles
    bool m_iceAsSurface = true;   // ice as one frosted surface (blocks with edges) vs. a ball a particle
    float m_iceSmoothing = 0.6f;  // the ice surface's blur, in cells (less than the water's: ice keeps its edges)
    float m_viscosity = 0.0f;
    float m_stiffness = 12.0f;    // the water's sound speed (m/s): higher = less squeeze and bounce, more substeps
    float m_cohesion = 0.0f;      // how hard stretched water pulls itself together (0 = none: plain water)
    float m_smoothing = 1.2f;     // the surface blur, in cells: lower = more separate drops, higher = one smooth mass
    bool m_check = false;         // KKE_MPM_GPU_CHECK
    bool m_logHash = false;       // KKE_WATER_HASH: log a fingerprint of the particles every 300 steps
    bool m_ice = false;           // the ice scene
    bool m_freezer = true, m_hotPlate = true;
    // The ice scene: warm water tinted red, cold water blue (in clear water),
    // and how fast heat spreads, as a multiple of MpmWater's 2e-3 m2/s.
    bool m_heatTint = true;
    float m_heatTintStrength = 0.6f;
    float m_meltSpeed = 3.0f;
    uint32_t m_rng = 2024;
    uint64_t m_steps = 0;
    double m_stepMs = 0.0;        // smoothed, for the panel
    kke::MpmWater::GpuCheck m_lastCheck;
};

} // namespace kke_water
