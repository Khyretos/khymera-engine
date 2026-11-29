// Credit: see khy/FluidSurface.h.
#include "khy/FluidSurface.h"

#include "FluidDots.h"
#include "FluidSurfaceGpu.h"
#include "khy/Application.h"
#include "khy/DevTools.h"
#include "khy/EditorWatch.h"
#include "khy/Renderer.h"
#include "khy/SphereImpostors.h"

#include <algorithm>
#include <cmath>
#include <cstddef>

namespace khy {

static_assert(offsetof(FluidSurfaceRenderer::Particle, radius) == 12 && offsetof(FluidSurfaceRenderer::Particle, glow) == 28 &&
                  offsetof(FluidSurfaceRenderer::Particle, foam) == 32 && sizeof(FluidSurfaceRenderer::Particle) == 36,
              "shaders/fluid_particle.vert reads Particle as vec4 (centre, radius), vec4 (colour, glow), float foam");

struct FluidSurfaceRenderer::Dots {
    explicit Dots(Application& app) : renderer(app) {}
    SphereImpostorRenderer renderer;
    std::vector<SphereImpostorRenderer::Sphere> spheres;
};

FluidSurfaceRenderer::FluidSurfaceRenderer(Application& app) : m_app(app) {
    // The GL tier has no compute for the blur (and no Vulkan): sphere impostors there (FluidDots.h).
    if (app.glTier()) m_dots = std::make_unique<Dots>(app);
    else m_gpu = Gpu::make(app);
    if constexpr (dev::kEnabled) editor::watch::addLiquid(this);
}

FluidSurfaceRenderer::~FluidSurfaceRenderer() {
    if constexpr (dev::kEnabled) editor::watch::removeMesh(this);
}

void FluidSurfaceRenderer::prepass(const PrepassContext& ctx, const std::vector<Particle>& particles, size_t depthCount) {
    m_hasContent = false;
    if constexpr (dev::kEnabled) {
        const uint64_t tick = editor::watch::frameTick();
        if (tick != 0 && tick != m_seen.tick) {
            if (m_seen.tick == 0) editor::watch::adoptOwner(this);
            m_seen.tick = tick;
            m_seen.count = particles.size();
            m_seen.lo = glm::vec3(1e30f);
            m_seen.hi = glm::vec3(-1e30f);
            for (const Particle& p : particles) {
                m_seen.lo = glm::min(m_seen.lo, p.center - glm::vec3(p.radius));
                m_seen.hi = glm::max(m_seen.hi, p.center + glm::vec3(p.radius));
            }
            if (particles.empty()) m_seen.lo = m_seen.hi = glm::vec3(0.0f);
        }
    }
    if (particles.empty() || ctx.extent.width == 0 || ctx.extent.height == 0) return;
    if (m_dots) {
        fluidDots(m_settings, particles, depthCount, m_dots->spheres);
        m_hasContent = true;
        return;
    }
    m_gpu->resize(ctx.extent.width, ctx.extent.height);
    rhi::CommandList& list = *ctx.list;
    // The particles as they are: one instance each (fluid_particle.vert).
    const uint32_t f = ctx.frameIndex;
    const uint32_t count = static_cast<uint32_t>(particles.size());
    m_gpu->upload(f, particles);

    // 1. Spheres -> linear depth + colour.
    const glm::vec4 forward(-ctx.view[0][2], -ctx.view[1][2], -ctx.view[2][2], 0.0f);
    m_gpu->drawSpheres(list, f, ctx.lightingGroup, forward, static_cast<uint32_t>(std::min<size_t>(count, depthCount)));

    // 1b. Clear water: how much water each pixel looks through.
    if (m_settings.clearWater) {
        const glm::vec4 params(m_settings.particleVolume, m_settings.softThickness ? 1.0f : 0.0f, 0.0f, 0.0f);
        m_gpu->drawThickness(list, f, ctx.lightingGroup, params, count);
    }

    // 2. Bilateral blur, z -> tmp -> z.
    const float projScale = float(ctx.extent.height) * std::fabs(ctx.proj[1][1]) * 0.5f;
    std::vector<FluidBlurPush> passes;
    for (int it = 0; it < std::max(1, m_settings.blurIterations); ++it) {
        for (int pass = 0; pass < 2; ++pass) {
            // Alternate H-then-V and V-then-H between iterations: always
            // ending on the same direction left streaks along it.
            const bool horizontal = (pass == 0) == (it % 2 == 0);
            passes.push_back({ horizontal ? glm::ivec2(1, 0) : glm::ivec2(0, 1), projScale, m_settings.blurWorldRadius, m_settings.depthFalloff,
                               m_settings.filter == Filter::NarrowRange ? 1 : 0 });
        }
    }
    m_gpu->blur(list, passes);
    m_invProj = glm::inverse(ctx.proj);
    m_invView = glm::inverse(ctx.view);
    m_hasContent = true;
}

void FluidSurfaceRenderer::drawWater(const RenderContext& ctx) {
    if (m_hasContent && m_dots && m_settings.clearWater) m_dots->renderer.draw(ctx, m_dots->spheres);
    if (!m_hasContent || m_dots || ctx.viewCount > 1 || !m_settings.clearWater) return;
    FluidWaterPush pc{};
    pc.invProj = m_invProj;
    const glm::vec3& a = m_settings.absorption;
    for (int i = 0; i < 3; ++i) pc.toWorld[i] = glm::vec4(glm::vec3(m_invView[i]), a[i]);
    pc.deepRefract = glm::vec4(m_settings.deepColor, m_settings.refraction);
    m_gpu->water(*ctx.list, ctx.lightingGroup, pc);
}

void FluidSurfaceRenderer::draw(const RenderContext& ctx) {
    if (m_hasContent && m_dots && !m_settings.clearWater) m_dots->renderer.draw(ctx, m_dots->spheres);
    // The prepass drew the whole window from the first view's camera:
    // with split screen that image fits none of the views.
    if (!m_hasContent || m_dots || ctx.viewCount > 1 || m_settings.clearWater) return;
    m_gpu->composite(*ctx.list, ctx.lightingGroup, FluidCompositePush{ m_invProj, m_invView });
}

} // namespace khy
