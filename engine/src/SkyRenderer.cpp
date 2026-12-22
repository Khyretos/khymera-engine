#include "SkyRenderer.h"

#include "khy/Parse.h"
#include "khy/Application.h"
#include "khy/Profiler.h"
#include "khy/EnvMap.h"
#include "khy/Pipeline.h"
#include "khy/Texture.h"

#include <glm/gtc/packing.hpp>

#include <array>
#include <cstdlib>
#include <memory>
#include <string>
#include <vector>

namespace khy {

namespace {
struct SkyPush { glm::mat4 invViewProj; glm::vec4 debug; };

// A bind group no frame gets any more, given back once the frames that have it are done (Application::retire).
struct OldGroup {
    OldGroup(rhi::Device& device, rhi::BindGroup bindGroup) : gpu(device), group(bindGroup) {}
    OldGroup(const OldGroup&) = delete;
    OldGroup& operator=(const OldGroup&) = delete;
    ~OldGroup() { gpu.releaseBindGroup(group); }
    rhi::Device& gpu;
    rhi::BindGroup group;
};
} // namespace

SkyRenderer::SkyRenderer(Application& app) : m_app(app) {
    // KHY_SKY_UPLOAD_WAIT=1: the clock's reflection maps uploaded the old way, waiting for the GPU (A/B, task 148).
    if (const char* d = std::getenv("KHY_SKY_DEBUG"); d && *d) m_debug = static_cast<float>(khy::toInt(d));
    if (const char* d = std::getenv("KHY_SKY_FOG_DISTANCE"); d && *d) m_skyFogDistance = std::max(0.0f, khy::toFloat(d));
    if (const char* v = std::getenv("KHY_SKY_UPLOAD_WAIT"); v && std::string(v) == "1") m_asyncUploads = false;
    // Set 1: the sky image (R1i: a bind group the device makes).
    const rhi::BindingLayout binding{ 0, rhi::BindingType::Texture, rhi::kFragment };
    m_layout = app.gpu().createBindGroupLayout({ &binding, 1 });

    const std::array<uint16_t, 4> black{ glm::packHalf1x16(0.0f), glm::packHalf1x16(0.0f), glm::packHalf1x16(0.0f), glm::packHalf1x16(1.0f) };
    m_placeholder = std::make_unique<Texture>(app.gpu(), black.data(), 1, 1, Texture::HalfFloatSky{});
    bindImage(*m_placeholder);

    PipelineConfig pc;
    pc.useVertexInput = false;
    pc.cullMode = rhi::CullMode::None;
    pc.depthTestEnable = true;  // at the far plane (LESS_OR_EQUAL): only where nothing was drawn
    pc.depthWriteEnable = false;
    pc.pushConstantRange = { rhi::kFragment, 0, sizeof(SkyPush) };
    pc.bindGroupLayouts = { &app.lightingLayout(), m_layout.get() };
    m_pipeline = std::make_unique<Pipeline>(app.gpu(), app.scenePass(), "shaders/sky.vert.spv", "shaders/sky.frag.spv", pc);
}

SkyRenderer::~SkyRenderer() {
    m_pipeline.reset();
    if (m_group.handle) m_app.gpu().releaseBindGroup(m_group);
}

// A group of its own for each image: a frame in flight may still read the one before.
void SkyRenderer::bindImage(const Texture& texture) {
    if (m_group.handle) m_app.retire(std::make_shared<OldGroup>(m_app.gpu(), m_group));
    m_group = m_app.gpu().createBindGroup(*m_layout);
    rhi::BindingWrite write;
    write.binding = 0;
    write.texture = texture.ref();
    m_app.gpu().writeBindGroup(m_group, *m_layout, { &write, 1 });
}

const SkyEnvironment& SkyRenderer::prepare(const Sky& sky, const Fog& fog, const glm::vec3& flatAmbient) {
    const SkyEnvironment* resolved = nullptr;
    {
        KHY_PROFILE_SCOPE("sky resolve"); // the SH and the reflection job's start; most frames it only compares
        resolved = &m_resolver.resolve(sky, fog, flatAmbient);
    }
    const SkyEnvironment& env = *resolved;
    m_env = &env;
    const std::shared_ptr<const SkyImage> wanted = env.kind == Sky::Kind::Image ? env.image : nullptr;
    if (wanted != m_imageSource) {
        // The old image and its bind group may still be in use by a frame in flight: they go after it, with no
        // wait for the GPU (a race started over changes the sky while you play).
        if (wanted) {
            // Full sphere at the image's own width; the GPU does the
            // normalising (SkyEnvironment::imageScale), so this upload is
            // shared by every intensity.
            const std::vector<uint16_t> half = wanted->toHalfRgba(1.0f);
            auto tex = std::make_unique<Texture>(m_app.gpu(), half.data(), wanted->width(), wanted->fullHeight(), Texture::HalfFloatSky{});
            bindImage(*tex);
            m_app.retire(std::move(m_image));
            m_image = std::move(tex);
        } else {
            bindImage(*m_placeholder);
            m_app.retire(std::move(m_image));
        }
        m_imageSource = wanted;
    }
    if (env.reflections != m_reflectionsSource && env.reflections && m_reflections && m_asyncUploads) {
        // The day/night clock's new map (twice a second while it runs): recordUploads() swaps it in with
        // this frame's commands. Waiting here for the GPU to go idle and then for the upload cost a whole
        // GPU frame on the CPU's clock each time, the living town's slow frames (task 148).
        m_pendingReflections = env.reflections;
    } else if (env.reflections != m_reflectionsSource) {
        // The first map, or none: as above, a frame in flight may still read the old one, and every
        // lighting buffer points at it until its next update (LightingBuffer::setEnvironmentMap).
        m_pendingReflections.reset();
        m_app.gpu().waitIdle();
        m_reflections.reset();
        m_reflectionLevels = 0;
        if (env.reflections) {
            const EnvMap& map = *env.reflections;
            const std::vector<uint16_t> half = map.toHalfRgba();
            const uint32_t w = static_cast<uint32_t>(map.levelWidth(0));
            m_reflectionLevels = static_cast<uint32_t>(map.levelCount());
            m_reflections = std::make_unique<Texture>(m_app.gpu(), half.data(), w, w / 2, m_reflectionLevels, Texture::HalfFloatSkyMips{});
        }
        m_reflectionsSource = env.reflections;
    }
    return env;
}

void SkyRenderer::recordUploads(rhi::CommandList& list) {
    if (!m_pendingReflections) return;
    const EnvMap& map = *m_pendingReflections;
    const std::vector<uint16_t> half = map.toHalfRgba();
    const uint32_t w = static_cast<uint32_t>(map.levelWidth(0));
    const uint32_t levels = static_cast<uint32_t>(map.levelCount());
    std::unique_ptr<rhi::Buffer> staging;
    auto fresh = std::make_unique<Texture>(m_app.gpu(), half.data(), w, w / 2, levels, Texture::HalfFloatSkyMips{}, list, staging);
    // The old map and the pixels' buffer go once the frames that read them are done (no wait):
    // each lighting set is rewritten for its own frame slot (LightingBuffer), so a frame in flight
    // keeps reading the old map until it ends.
    if (m_reflections) m_app.retire(std::move(m_reflections));
    if (staging) m_app.retire(std::move(staging));
    m_reflections = std::move(fresh);
    m_reflectionLevels = levels;
    m_reflectionsSource = std::move(m_pendingReflections);
    m_pendingReflections.reset();
    ++m_quietSwaps;
}

void SkyRenderer::draw(rhi::CommandList& list, const glm::mat4& view, const glm::mat4& proj, rhi::BindGroup lighting) {
    if (!m_env || m_env->kind == Sky::Kind::None) return;
    list.bindPipeline(*m_pipeline);
    const rhi::BindGroup groups[2] = { lighting, m_group };
    list.bindGroups(*m_pipeline, 0, groups);
    SkyPush pc{ glm::inverse(proj * view), glm::vec4(m_debug, m_skyFogDistance, 0.0f, 0.0f) };
    list.pushConstants(*m_pipeline, rhi::kFragment, 0, sizeof(pc), &pc);
    list.draw(3, 1, 0, 0);
}

} // namespace khy
