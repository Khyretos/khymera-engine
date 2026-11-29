#pragma once

#include "kke/MeltVolume.h"
#if KKE_ENABLE_JOLT
#include "kke/MeltPieces.h"
#include "kke/RigidWorld.h"
#endif
#include "kke/Module.h"
#include "kke/ParticleFluid.h"
#include "kke/FluidGpu.h"
#include "kke/TaskPool.h"
#include "kke/FluidSurface.h"
#include "kke/SphereImpostors.h"

#include <cstdint>
#include <memory>
#include <string>
#include <vector>

namespace kke_melt {

// Pour lava on a block and watch it melt. The block's material decides
// what happens: ice melts into water that runs off (and chills the lava
// into crust), wax and chocolate soften and slump and re-solidify as they
// cool, aluminium needs real heat and glows as it goes. Built from engine
// pieces: kke::ParticleFluid (the liquids), kke::MeltVolume (the solid),
// kke::SphereImpostorRenderer / DynamicMeshRenderer (drawing).
class MeltDemoModule : public kke::Module {
public:
    const char* name() const override { return "MeltDemo"; }
    bool drawsOnGlTier() const override { return true; } // meshes and spheres through the RHI; the liquid on the processor there
    ~MeltDemoModule() override;
    void init(kke::Application& app) override;
    void fixedUpdate(const kke::FixedUpdateContext& ctx) override;
    void update(const kke::UpdateContext& ctx) override;
    void prepass(const kke::PrepassContext& ctx) override;
    void render(const kke::RenderContext& ctx) override;
    void renderShadow(const kke::ShadowRenderContext& ctx) override;

    void reset();

    struct BlockPreset {
        const char* name;
        float meltingPoint, startTemperature, heatCapacity, meltRate, conduction;
        glm::vec3 solidColor, liquidColor;
        kke::FluidMaterial liquid;
        bool incandescent;  // glows when hot (metal)
        float softening;    // degrees under the melting point where it starts to sag (0: stays rigid until it melts)
        float massDensity;  // kg/m^3 (its weight, MeltMaterial::carriesWeight)
        float weakening;    // degrees under the melting point where it starts losing strength
        float strength;     // x the ice-like toy strengths (MeltMaterial::strength)
    };

private:
    void defineInput();
    void buildPanel();
    kke::Application* m_app = nullptr;
    // The liquid's threads (the resource governor's share of the cores)
    // and its neighbour search on the GPU, when the GPU has a queue for it.
    std::unique_ptr<kke::TaskPool> m_pool;
    std::shared_ptr<kke::FluidGpu> m_fluidGpu;
    std::unique_ptr<kke::ParticleFluid> m_fluid;
    std::unique_ptr<kke::MeltVolume> m_block;
#if KKE_ENABLE_JOLT
    // What breaks off falls, tips and breaks up as a rigid body (kke::MeltPieces);
    // declared after the block, so the pieces go first.
    std::unique_ptr<kke::RigidWorld> m_world;
    std::unique_ptr<kke::MeltPieces> m_pieces;
#endif
    std::vector<std::unique_ptr<kke::DynamicMeshRenderer>> m_pieceMeshes;
    std::vector<const kke::MeltVolume*> m_pieceMeshOf; // which piece each mesh last showed
    bool m_rigidPieces = true;     // pieces fall as bodies (off: a voxel at a time, straight down)
    float m_crumble = 1.0f;        // MeltPieces::Options::crumble
    double m_piecesMs = 0.0;
    std::unique_ptr<kke::SphereImpostorRenderer> m_spheres;
    std::unique_ptr<kke::DynamicMeshRenderer> m_blockMesh, m_ground;
    std::vector<kke::SphereImpostorRenderer::Sphere> m_sphereScratch;
    std::unique_ptr<kke::FluidSurfaceRenderer> m_surface;
    std::vector<kke::FluidSurfaceRenderer::Particle> m_surfaceScratch;
    bool m_smoothSurface = true;   // screen-space fluid surface vs. raw particles
    int m_preset = 0;
    // What the block looks like: a block, an arch, a table, a cap on a
    // stalk (shapes whose top must come down when what holds it melts).
    int m_shape = 0;
    float m_spoutX = 0.0f;         // the stream's sideways offset from the block's middle
    bool m_carriesWeight = true;   // MeltMaterial::carriesWeight
    float m_strengthScale = 1.0f;  // x the material's strength
    int m_brick = 2;               // MeltMaterial::brick (index 0 = 2 voxels, 1 = 3)
    double m_weightMs = 0.0;
    bool m_pouring = true;
    float m_pourRate = 120.0f;      // particles per second
    float m_lavaTemperature = 1200.0f;
    float m_emitAccum = 0.0f;
    uint32_t m_rng = 12345;
    double m_fluidMs = 0.0, m_meltMs = 0.0;
    uint64_t m_loggedChecks = 0;
    size_t m_fill = 0;     // KKE_MELT_FILL
    uint64_t m_steps = 0;
    size_t m_meshTris = 0;
};

} // namespace kke_melt
