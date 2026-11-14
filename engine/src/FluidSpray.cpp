#include "kke/FluidSpray.h"

#include "kke/Application.h"
#include "kke/GlFrame.h"
#include "kke/rhi/VulkanCommandList.h"

#include <algorithm>
#include <cmath>
#include <cstddef>

namespace kke {

FluidSprayRenderer::FluidSprayRenderer(Application& app) : m_app(app) {}

// Like ParticleEffects: an owner that drops one mid-game hands it to
// renderer().retire(); the buffers and the pipeline go with it.
FluidSprayRenderer::~FluidSprayRenderer() = default;

// Made the first time spray is drawn: effect.vert's quad, effect_spray.frag,
// premultiplied alpha, tested against the scene's depth but never writing it.
Pipeline& FluidSprayRenderer::pipeline() {
    if (m_pipeline) return *m_pipeline;
    PipelineConfig config;
    config.cullMode = rhi::CullMode::None;
    config.depthWriteEnable = false;
    config.blendEnable = true;
    config.premultipliedAlpha = true;
    config.customVertexBindings = { { 0, sizeof(GpuInstance), true } };
    config.customVertexAttributes = {
        { 0, 0, rhi::VertexFormat::Float3, static_cast<uint32_t>(offsetof(GpuInstance, center)) },
        { 1, 0, rhi::VertexFormat::Float3, static_cast<uint32_t>(offsetof(GpuInstance, color)) },
        { 2, 0, rhi::VertexFormat::Float4, static_cast<uint32_t>(offsetof(GpuInstance, params)) },
        { 3, 0, rhi::VertexFormat::Float3, static_cast<uint32_t>(offsetof(GpuInstance, streak)) },
        { 5, 0, rhi::VertexFormat::Float2, static_cast<uint32_t>(offsetof(GpuInstance, extra)) },
    };
    config.bindGroupLayouts = { &m_app.lightingLayout(), &m_app.shadowMapLayout() };
    const bool gl = m_app.glTier();
    m_pipeline = std::make_unique<Pipeline>(m_app.gpu(), m_app.scenePass(), tierShader(gl, "shaders/effect.vert.spv"),
                                            tierShader(gl, "shaders/effect_spray.frag.spv"), config);
    return *m_pipeline;
}

void FluidSprayRenderer::draw(const RenderContext& ctx, const std::vector<Drop>& drops) {
    m_drawn = 0;
    const Settings& s = m_settings;
    // The player's "Splash spray" (graphics.waterSpray, SettingsModule puts it in lighting().water).
    const float player = m_app.lighting().water.spray;
    const float amount = s.opacity * (std::isfinite(player) ? std::clamp(player, 0.0f, 1.0f) : 1.0f);
    if (drops.empty() || amount <= 0.0f || s.size <= 0.0f) return;
    m_scratch.clear();
    m_scratch.reserve(drops.size());
    const float maxStretch = std::max(s.maxStretch, 0.0f);
    const float mist = std::clamp(s.mist, 0.0f, 1.0f);
    for (size_t i = 0; i < drops.size(); ++i) {
        const Drop& d = drops[i];
        const float opacity = std::clamp(d.opacity * amount, 0.0f, 1.0f);
        if (opacity <= 1.0f / 255.0f) continue;
        glm::vec3 streak = d.velocity * std::max(s.stretch, 0.0f);
        const float length = glm::length(streak);
        if (length > maxStretch) streak *= maxStretch / length;
        // A long streak spreads the drop's light over more of the screen: thinner and fainter,
        // as a blurred photo of it would be (the same water, smeared).
        const float radius = d.radius * s.size;
        const float spread = radius / (radius + 0.5f * std::min(length, maxStretch));
        GpuInstance g;
        g.center = d.center;
        g.color = s.tint;
        // A fixed seed per drop (the index's golden-ratio fraction): no flicker frame to frame.
        const float seed = std::fmod(static_cast<float>(i) * 0.6180339887f, 1.0f);
        g.params = glm::vec4(radius, opacity * (0.4f + 0.6f * spread), 0.0f, seed);
        g.streak = streak;
        g.extra = glm::vec2(0.0f, mist);
        m_scratch.push_back(g);
    }
    if (m_scratch.empty()) return;
    std::vector<Slot>& slots = m_slots[ctx.frameIndex % Renderer::kMaxFramesInFlight];
    if (slots.size() <= ctx.viewIndex) slots.resize(ctx.viewIndex + 1);
    Slot& slot = slots[ctx.viewIndex];
    if (slot.capacity < m_scratch.size()) {
        if (slot.buffer) m_app.retire(std::move(slot.buffer));
        slot.capacity = std::max<size_t>(m_scratch.size() * 3 / 2, 256);
        slot.buffer = m_app.gpu().createBuffer({ slot.capacity * sizeof(GpuInstance), rhi::kVertexBuffer, rhi::Memory::Upload });
    }
    slot.buffer->upload(m_scratch.data(), m_scratch.size() * sizeof(GpuInstance));
    Pipeline& pipe = pipeline();
    pipe.bind(*ctx.list);
    VkDescriptorSet sets[] = { ctx.lightingDescriptorSet, ctx.shadowMapDescriptorSet };
    ctx.list->bindGroups(pipe, 0, rhi::VulkanCommandList::groups(sets, 2));
    ctx.list->bindVertexBuffer(0, slot.buffer->ref(), 0);
    ctx.list->draw(6, static_cast<uint32_t>(m_scratch.size()), 0, 0); // six corners, one instance per drop
    m_drawn = m_scratch.size();
}

} // namespace kke
