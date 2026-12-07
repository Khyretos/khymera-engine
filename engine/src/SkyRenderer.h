#pragma once

#include "khy/Sky.h"
#include "khy/rhi/Device.h"

#include <glm/glm.hpp>

#include <cstddef>
#include <memory>

namespace khy {

class Application;
class Pipeline;
class Texture;

// Draws khy::Lighting::sky behind every view (shaders/sky.*): one
// full-screen triangle at the far plane, before any module renders.
// Owned by Application and made the first time a sky is switched on, so a
// game without one pays nothing. It also turns the sky into what the lit
// shaders need (SkyResolver: colours, ambient light, fog colour).
class SkyRenderer {
public:
    explicit SkyRenderer(Application& app);
    ~SkyRenderer();

    SkyRenderer(const SkyRenderer&) = delete;
    SkyRenderer& operator=(const SkyRenderer&) = delete;

    // Once per frame, before recording: resolves the sky and, when its
    // image changed, uploads the new one (waiting for the GPU to be idle:
    // switching skies is rare, a mood change, not a per-frame thing). A
    // new reflection map while the clock runs waits for recordUploads().
    const SkyEnvironment& prepare(const Sky& sky, const Fog& fog, const glm::vec3& flatAmbient);

    // Inside the scene pass, first thing for a view.
    // Through the RHI (docs/plans/rhi.md R1i): the scene pass's command list and its lighting set (set 0).
    void draw(rhi::CommandList& list, const glm::mat4& view, const glm::mat4& proj, rhi::BindGroup lighting);

    // The sky prefiltered for reflections (SkyEnvironment::reflections) on the
    // GPU, one mip per level, after prepare(); null while the sky has none.
    const Texture* reflections() const { return m_reflections.get(); }
    uint32_t reflectionLevels() const { return m_reflectionLevels; }
    // Off: every sky change rebuilds the reflections before the frame and
    // uploads them, waiting for the GPU (screenshot tests).
    void setAsyncReflections(bool on) {
        m_resolver.setAsync(on);
        m_asyncUploads = on;
    }
    // After Renderer::beginFrame, before any pass reads the lighting sets:
    // records the upload of a new reflection map prepare() took (the
    // day/night clock's) into the frame's commands, with no wait for the GPU.
    void recordUploads(rhi::CommandList& list);
    // Maps swapped in that way (tests, the profile).
    size_t quietSwaps() const { return m_quietSwaps; }
    bool uploadPending() const { return m_pendingReflections != nullptr; }

private:
    void bindImage(const Texture& texture);

    Application& m_app;
    SkyResolver m_resolver;
    const SkyEnvironment* m_env = nullptr;
    std::unique_ptr<Pipeline> m_pipeline;
    std::unique_ptr<Texture> m_placeholder; // a 1x1 texture while no image sky is on
    std::unique_ptr<Texture> m_image;
    std::shared_ptr<const SkyImage> m_imageSource;
    std::unique_ptr<Texture> m_reflections;
    std::shared_ptr<const EnvMap> m_reflectionsSource; // what m_reflections was made from
    std::shared_ptr<const EnvMap> m_pendingReflections; // the next map, for recordUploads()
    bool m_asyncUploads = true;
    float m_skyFogDistance = 0.0f; // KHY_SKY_FOG_DISTANCE=m: the sky seen through that many metres of fog instead of all of it (0, the default)
    float m_debug = 0.0f; // KHY_SKY_DEBUG=1 gradient only, 2 gradient and clouds (no fog), 3 gradient and fog (no clouds), 4 fog amount, 5 analytic fog amount, 6 camera height / ray elevation / fog volume flag: to find which term draws a line
    size_t m_quietSwaps = 0;
    uint32_t m_reflectionLevels = 0;
    std::unique_ptr<rhi::BindGroupLayout> m_layout;
    rhi::BindGroup m_group{};
};

} // namespace khy
