#pragma once

#include "kke/Buffer.h"
#include "kke/Mesh.h"
#include "kke/Module.h"
#include "kke/Pipeline.h"
#include "kke/Renderer.h"

#include <volk.h>
#include <vk_mem_alloc.h>

#include <glm/glm.hpp>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <vector>

namespace kke {

class Application;

// Draws a particle liquid as one smooth surface instead of a pile of
// balls: screen-space fluid rendering (van der Laan, Green & Sainz,
// "Screen Space Fluid Rendering with Curvature Flow", 2009 — the approach
// behind NVIDIA Flex's liquids and many game fluids).
//
//   prepass():  1. particles as spheres into an offscreen target: linear
//                  view depth (R32F) + colour/glow (RGBA8), own depth test;
//               2. compute: separable bilateral blur of the depth, a fixed
//                  size in *world* units, stopping at depth jumps, so
//                  touching particles fuse and separate blobs stay apart;
//   draw():     3. full-screen pass in the main render pass: position from
//                  blurred depth, normal from its differences, lit +
//                  Fresnel + glow, real depth written so the scene still
//                  occludes it.
// Clear water (Settings::clearWater; kke::MpmWater): instead of draw(),
// drawWater() from Module::renderTranslucent(). The prepass also adds up
// how much water each pixel looks through (every particle's sphere,
// additively: thickness and foam), and the surface then shows what is
// behind it, bent by its normal and dimmed and tinted by that much water
// (Beer-Lambert: red goes first), plus the sky's reflection (Fresnel),
// the sun's glint and white foam where the water is churned up.
//
// Cost: one small offscreen pass (two for clear water) + 2 blur dispatches per iteration at
// screen resolution (render at half resolution is the obvious knob for
// min-spec — see docs/OPTIMIZATION.md backlog). Targets are recreated when the
// window size changes.
class FluidSurfaceRenderer {
public:
    explicit FluidSurfaceRenderer(Application& app);
    ~FluidSurfaceRenderer();
    FluidSurfaceRenderer(const FluidSurfaceRenderer&) = delete; // the editor lists it by address
    FluidSurfaceRenderer& operator=(const FluidSurfaceRenderer&) = delete;

    // Uploaded as it is, one instance a particle (engine/shaders/fluid_particle.vert reads this layout).
    struct Particle {
        glm::vec3 center;
        float radius;        // drawn radius (usually ~1.5x the simulation radius)
        glm::vec3 color;     // sRGB
        float glow = 0.0f;   // clear water: how much `color` tints the water seen through it (0 = none)
        float foam = 0.0f;   // clear water: 0 = clear .. 1 = white water (spray, breaking waves)
    };
    // How the depth is smoothed (engine/shaders/fluid_blur.comp).
    //  Bilateral:   neighbours count less the more their depth differs; a
    //               bump as high as depthFalloff survives (lumpy, gel-like).
    //  NarrowRange: Truong & Yuksel 2018: neighbours within depthFalloff
    //               count fully, ones behind it are dropped, ones in front
    //               clamped. Flat water comes out flat, edges stay sharp.
    enum class Filter : uint8_t { Bilateral, NarrowRange };
    struct Settings {
        float blurWorldRadius = 0.06f;   // metres: how much neighbouring particles merge
        float depthFalloff = 0.05f;      // metres: depth step that counts as a separate surface
        int blurIterations = 2;
        Filter filter = Filter::Bilateral; // water_demo picks NarrowRange; lava and the melt demo keep the look they had
        // Clear water: drawn with drawWater() (renderTranslucent), not draw().
        bool clearWater = false;
        float particleVolume = 0.0f;     // m^3 of water a particle stands for (MpmWater: cellSize^3 / 8); 0 = its drawn sphere's
        // Clear water's thickness (how much water a pixel looks through,
        // which sets its colour): each particle as a soft blob twice its
        // size, so the depth blends from particle to particle, or (false)
        // as a hard sphere, which shows every particle as a see-through
        // ball. water_demo picks soft.
        bool softThickness = false;
        glm::vec3 absorption{ 0.45f, 0.09f, 0.06f }; // per metre of water: how much red, green, blue it takes out
        glm::vec3 deepColor{ 0.01f, 0.05f, 0.07f };  // the light thick water sends back itself (linear)
        float refraction = 0.03f;        // how far what's behind is bent (screen fraction at 1 m of water)
    };
    // The settings, to change.
    Settings& settings() { return m_settings; }

    // Call from Module::prepass(), then draw() from Module::render().
    // Only the first `depthCount` particles are drawn into the depth and
    // colour target; the rest only add to how much water a pixel looks
    // through (clear water). A caller that knows which particles are buried
    // inside the water, where no ray from outside can reach them, puts them
    // last and passes how many come before them: the same picture for less
    // drawing (PF2). Default: every particle.
    void prepass(const PrepassContext& ctx, const std::vector<Particle>& particles, size_t depthCount = SIZE_MAX);
    void draw(const RenderContext& ctx);
    // Clear water: call from Module::renderTranslucent() (after every
    // opaque thing, so what's behind it can show through).
    void drawWater(const RenderContext& ctx);

    // What the editor shows of the last prepass (developer builds, task 158,
    // kke/EditorWatch.h): how many particles, the box round them, the
    // editor's frame tick. The settings above are what it edits.
    struct Seen {
        size_t count = 0;
        glm::vec3 lo{ 0.0f }, hi{ 0.0f };
        uint64_t tick = 0;
    };
    // How much was drawn.
    const Seen& seen() const { return m_seen; }

private:
    Seen m_seen;
    struct Image { VkImage image = VK_NULL_HANDLE; VmaAllocation alloc = VK_NULL_HANDLE; VkImageView view = VK_NULL_HANDLE; };
    void createTargets(VkExtent2D extent);
    void destroyTargets();
    Image makeImage(VkExtent2D e, VkFormat format, VkImageUsageFlags usage, VkImageAspectFlags aspect);
    void destroyImage(Image& img);

    Application& m_app;
    VkDevice m_device;
    Settings m_settings;
    VkExtent2D m_extent{ 0, 0 };
    Image m_depth, m_z, m_zTmp, m_color, m_thickness;
    VkRenderPass m_pass = VK_NULL_HANDLE, m_thickPass = VK_NULL_HANDLE;
    VkFramebuffer m_framebuffer = VK_NULL_HANDLE, m_thickFramebuffer = VK_NULL_HANDLE;
    VkSampler m_sampler = VK_NULL_HANDLE;
    std::unique_ptr<Pipeline> m_particlePipeline, m_compositePipeline, m_thickPipeline, m_waterPipeline;
    // blur (compute)
    VkDescriptorSetLayout m_blurLayout = VK_NULL_HANDLE, m_sampleLayout = VK_NULL_HANDLE;
    VkDescriptorPool m_pool = VK_NULL_HANDLE;
    VkDescriptorSet m_blurAB = VK_NULL_HANDLE, m_blurBA = VK_NULL_HANDLE, m_sampleSet = VK_NULL_HANDLE;
    VkPipelineLayout m_blurPipelineLayout = VK_NULL_HANDLE;
    VkPipeline m_blurPipeline = VK_NULL_HANDLE;
    // particle vertices, one buffer per frame in flight
    std::unique_ptr<Buffer> m_buffers[Renderer::kMaxFramesInFlight];
    size_t m_capacity[Renderer::kMaxFramesInFlight] = {};
    bool m_hasContent = false;
    glm::mat4 m_invProj{1.0f}, m_invView{1.0f};
};

} // namespace kke
