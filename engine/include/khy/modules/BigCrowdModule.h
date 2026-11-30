#pragma once

// Big crowds (ENG-F73 part 2, docs/BIG_CROWDS.md): thousands to a million
// animated people. khy/BigCrowd.h has the CPU side (baking bodies, the town's
// walkers); this module puts them on the GPU and draws them:
//
//   - every body's mesh, three levels of detail, palette, clips and card in
//     shared buffers; every colour variant a layer of one texture array;
//   - each frame a compute pass picks, for every person and every pass (the
//     view and its shadow cascades), a level of detail and whether it's in
//     the frustum, and writes one indirect draw per (body, level);
//   - a person is 32 bytes (khy::CrowdAgentGpu): the game sends them every
//     frame (setPeople, the town's walkers), or the GPU moves them itself
//     (startPlane: the stress plane, up to a million).
//
// Every cost is a setting (BigCrowdModule::Settings): levels of detail and
// their distances, cards, shadows (none, near, all), how far people are
// drawn, motion vectors. The defaults are the best look that holds 60 fps.

#include "khy/BigCrowd.h"
#include "khy/Module.h"
#include "khy/Pipeline.h"
#include "khy/Renderer.h"

#include <glm/glm.hpp>

#include <array>
#include <cstdint>
#include <memory>
#include <string>
#include <vector>

namespace khy {

class Buffer;

class Texture;
namespace rhi {
class BindGroupLayout;
}

// Draws thousands to a million animated people. On the GL tier (a browser) the processor culls them and at most 1500
// are drawn (engine/src/BigCrowdGl.cpp).
class BigCrowdModule : public Module {
public:
    BigCrowdModule();
    ~BigCrowdModule() override;
    // "BigCrowd".
    const char* name() const override { return "BigCrowd"; }
    bool drawsOnGlTier() const override { return true; } // its drawing goes through the RHI the GL tier runs
    // Makes the GPU layouts, pipelines and compute passes (Vulkan with drawIndirectFirstInstance only; off otherwise, with a warning).
    void init(Application& app) override;
    // Counts the time the crowd moves by and the stats.
    void update(const UpdateContext& ctx) override;
    // Uploads this frame's people (or moves the plane on the GPU) and culls them per view and shadow cascade into draw lists.
    void computeEveryFrame(const ComputeContext& ctx) override;
    // The GL tier's turn for that, on the processor (no compute there).
    void prepass(const PrepassContext& ctx) override;
    // Draws the culled people, each level of detail with one indirect draw per body.
    void render(const RenderContext& ctx) override;
    // Draws the people into a cascade (its own list) or a point light's faces (the first view's nearest level).
    void renderShadow(const ShadowRenderContext& ctx) override;
    // Waits for the GPU and frees every buffer, texture and pipeline.
    void shutdown() override;

    // ---- bodies (before anyone is shown; adding one later rebuilds the GPU copies)
    // A baked body and its colour variants (textures with the same UV layout;
    // empty = variantsOf(bake.albedo)). Returns its index, or -1 (at most 255).
    int addBody(CrowdBodyBake bake, std::vector<std::string> variants = {});
    // The textures beside `albedo` named like it with another number and
    // letter (Synty's "..._01_A.png" -> 01_A .. 04_C), `albedo` first.
    static std::vector<std::string> variantsOf(const std::string& albedo);
    // How many bodies were added.
    size_t bodyCount() const { return m_bodies.size(); }
    // One body's bake.
    const CrowdBodyBake& body(size_t i) const { return m_bodies[i].bake; }
    // Per body: how many colour variants (layers) it has.
    std::vector<uint32_t> variantCounts() const;
    // Removes everyone and every body (waits for the GPU first).
    void clearBodies();

    // ---- people
    // This frame's people, as the CPU moves them (CrowdTown::write): their
    // `layer` is the body's own variant number. Replaces the plane.
    void setPeople(const std::vector<CrowdAgentGpu>& people);
    // The stress plane: how many people, how dense, how they move, and what stands among them.
    struct Plane {
        uint32_t count = 10000;
        float density = 0.35f;       // people per square metre
        float groundY = 0.0f;
        bool collide = true;         // people keep their distance
        int scenario = 0;            // 0 everyone wanders; 1 two crowds cross the plane
        float personalSpace = 0.5f;  // metres between two middles
        float avoidance = 1.0f;
        float stopChance = 0.25f;    // at a goal: stop a while (talk, dance, cheer)
        float runners = 0.03f;
        uint64_t seed = 7;
        // Things standing in the crowd (a fountain, a stage, a statue): x, z and radius in metres.
        // Nobody starts or stops inside one, and people walk round them. They should stand at
        // least their radius plus 3 m apart (each grid cell knows one).
        std::vector<glm::vec3> obstacles;
    };
    // The stress plane: `count` people the GPU moves itself. Replaces setPeople.
    void startPlane(const Plane& plane);
    // The plane's side in metres (from count and density).
    float planeSide() const { return m_planeSide; }
    void stop(); // nobody
    // How many people there are now.
    uint32_t people() const { return m_count; }
    // Whether the GPU moves them (the plane) rather than setPeople.
    bool onPlane() const { return m_plane; }

    // ---- what it costs
    struct Settings {
        bool show = true;
        bool levels = true;          // levels of detail (off: every person the full mesh)
        bool cards = true;           // the farthest a card (off: the coarsest mesh)
        // Defaults: the best look that holds 60 fps (town of 3000 at 1440p on an RX 9070 XT
        // measured 2.3 ms of 16.7 at 1.0 / 2 / 80 m, so they were raised; docs/BIG_CROWDS.md).
        float lodBias = 2.0f;        // > 1 keeps finer levels farther
        // A person's height as a fraction of the screen's below which level 1, 2 and the card take over.
        glm::vec3 lodSizes{ 0.10f, 0.045f, 0.022f };
        int shadows = 3;             // 0 none, 1 the nearest level, 2 the two nearest, 3 every mesh level
        float shadowDistance = 150.0f;
        // Task 133i: people in point lights' shadows too (a shop's clerks behind their counter, the
        // passers-by under a street lamp): the first view's nearest level (people within about 30 m
        // in view; a lamp's or a shop's shadows reach no farther than that from the camera) drawn into
        // each shadowed point light's six faces. Off: people cast only the sun's and the moon's.
        bool pointShadows = true;
        float drawDistance = 3000.0f;
        bool motionVectors = true;   // for FSR's upscaling (the people's own motion)
        float roughness = 0.8f;
    };
    // The settings, to change.
    Settings& settings() { return m_settings; }

    // Counts of the people and how many are drawn at each level of detail.
    struct Stats {
        uint32_t people = 0;
        std::array<uint32_t, kCrowdLevels> drawn{}; // the first view's people per level (a frame or two late)
        uint32_t drawCalls = 0;      // indirect draw calls recorded last frame (all passes)
        uint64_t triangles = 0;      // drawn in the first view (from `drawn`)
        bool gpuMoved = false;
    };
    // The counts.
    const Stats& stats() const { return m_stats; }
    // True when it is ready to draw.
    [[nodiscard]] bool ready() const { return m_ready; }

private:
    // One added body: its bake, colour variants, layers in the texture array, and where it starts in the shared buffers.
    struct BodyEntry {
        CrowdBodyBake bake;
        std::vector<std::string> variants;
        std::vector<uint32_t> layers; // local variant -> layer of the array
        uint32_t vertexBase = 0, indexBase = 0, paletteBase = 0;
    };
    struct Layered; // a texture array (in the .cpp)
    // Frees a texture array.
    void destroyLayered(Layered& l);
    // A texture array from `layers` (w x h RGBA each), optionally sRGB, mipmapped, nearest-filtered.
    Layered makeLayered(const std::vector<std::vector<uint8_t>>& layers, uint32_t w, uint32_t h, bool srgb, bool mips, bool nearest);
    void buildBodies();      // the shared buffers and textures from m_bodies
    // Frees the shared body buffers and textures.
    void destroyBodies();
    // Grows the people buffers to hold `count` people over `passes` passes (waits for the GPU and makes them anew).
    void ensurePeopleBuffers(uint32_t count, uint32_t passes);
    // Copies `bytes` into `to` through a staging buffer, waiting for it.
    void uploadNow(Buffer& to, const void* data, uint64_t bytes);
    // Points the descriptor sets at the current buffers and textures.
    void writeSets();
    // The draw pipelines: the mesh levels, the cards and the shadow pass.
    void createPipelines();
    // The compute pipelines: the plane's simulation and the culling.
    void createCompute();
    // Records the plane's simulation: grid the people, keep their distance, move them.
    void recordSim(rhi::CommandList& list);
    // Records the culling: each person into its level's list for each pass, with the draw counts.
    void recordCull(rhi::CommandList& list, uint32_t passes);
    // Records the indirect draws of levels `firstLevel`..`lastLevel` of `pass`.
    void drawLevels(rhi::CommandList& list, uint32_t pass, int firstLevel, int lastLevel);
    // Motion vectors for FSR: each person's own movement and pose, the first view's mesh levels.
    void recordMotion(const Renderer::ObjectMotionPass& pass);
    void waitGpu(); // until the GPU is done with every buffer (before they are freed)
    // Views times (one plus the shadow cascades): the passes culled each frame.
    uint32_t passCount() const;

    Application* m_app = nullptr;
    bool m_supported = false;
    bool m_ready = false;
    Settings m_settings;
    Stats m_stats;

    std::vector<BodyEntry> m_bodies;
    std::vector<std::string> m_layerPaths; // every colour layer's file ("" = white)
    bool m_bodiesDirty = false;
    bool m_allCards = false;               // every body has a card

    // Shared, from the bodies.
    std::unique_ptr<Buffer> m_vertices, m_indices, m_palette, m_bodyTable, m_clipTable, m_drawTable;
    uint32_t m_cardQuadFirst = 0;
    std::unique_ptr<Texture> m_flatNormal;

    // People.
    uint32_t m_count = 0;
    bool m_plane = false;
    Plane m_planeSettings;
    float m_planeSide = 0.0f;
    uint32_t m_capacity = 0, m_passCapacity = 0, m_visibleCapacity = 0; // people the buffers hold; passes; visible entries
    std::unique_ptr<Buffer> m_agents, m_prevAgents, m_visible, m_counts, m_cursors, m_commands, m_statsBuffer, m_passBuffer, m_groupFirstBuffer;
    std::unique_ptr<Buffer> m_sims, m_cellCounts, m_cellItems;
    std::unique_ptr<Buffer> m_obstacles, m_obstacleCells; // Plane::obstacles, and per cell the nearest one (index + 1, 0 none)
    uint32_t m_cellsX = 0, m_cellsZ = 0, m_cellCap = 8;
    float m_cell = 1.0f;
    // Per frame in flight: the staging upload and the stats readback.
    struct Frame {
        std::unique_ptr<Buffer> staging, readback;
        uint32_t stagingCapacity = 0;
        bool readbackPending = false;
    };
    std::array<Frame, Renderer::kMaxFramesInFlight> m_frames;
    std::vector<CrowdAgentGpu> m_upload;   // this frame's people from setPeople
    bool m_uploadPending = false;
    std::vector<uint32_t> m_perBody;       // people per body (groupFirst)
    float m_simDt = 0.0f;
    double m_simTime = 0.0;
    uint32_t m_simFrame = 0;
    bool m_culled = false;                 // this frame's lists are made
    uint32_t m_drawCallsThisFrame = 0;


    bool m_setsStale = true;
    // The GL tier (engine/src/BigCrowdGl.cpp); null on Vulkan.
    struct GlSide;
    std::shared_ptr<GlSide> m_gl;
    void glInit();                          // layouts and pipelines
    void glBuildBodies();                   // buffers, the palette texture, a bind group a colour
    void glClearBodies();                   // frees what glBuildBodies made
    void glShutdown();                      // frees everything
    void glStartPlane(const Plane& plane);  // the plane's walkers, on the processor
    void glPrepare(const PrepassContext& ctx); // moves, culls and writes the instances
    void glRender(const RenderContext& ctx);   // the people in view
    void glRenderShadow(const ShadowRenderContext& ctx); // the near ones into a sun cascade

    // The render backend's objects (engine/src/backends/render/vulkan/BigCrowdModuleVulkan.cpp).
    struct VulkanSide;
    std::unique_ptr<VulkanSide> m_vk;
};

} // namespace khy
