#include "khy/modules/ParticleModule.h"
#include "khy/Application.h"
#include "khy/rhi/Device.h"
#include "ShaderFile.h"

#include "khy/Gui.h"
#include <array>
#include <vector>
#include "../ui/ToolPlacement.h"
#include "khy/EditorIcons.h"
#include "khy/EditorUi.h"

namespace khy {

namespace tb = ui::icons::tb;

namespace {
struct ParticleGpu {
    glm::vec4 position; // xyz + life
    glm::vec4 velocity; // xyz + maxLife
};

struct ComputePushConstants {
    float dt;
    float time;
    uint32_t particleCount;
    float padding = 0.0f;
};

struct RenderPushConstants {
    glm::mat4 viewProj;
};
} // namespace

ParticleModule::ParticleModule(uint32_t particleCount) : m_particleCount(particleCount) {}

ParticleModule::~ParticleModule() = default;

void ParticleModule::init(Application& app) {
    m_gpu = &app.gpu();

    createBuffer();
    createDescriptors();
    createComputePipeline();

    PipelineConfig renderConfig;
    renderConfig.useVertexInput = false; // vertex shader indexes the SSBO directly via gl_VertexIndex
    renderConfig.topology = rhi::Topology::PointList;
    renderConfig.cullMode = rhi::CullMode::None;
    renderConfig.depthTestEnable = true;
    renderConfig.depthWriteEnable = false; // additive-looking transparent sprites shouldn't occlude each other
    renderConfig.blendEnable = true;
    renderConfig.pushConstantRange = { rhi::kVertex, 0, sizeof(RenderPushConstants) };
    renderConfig.bindGroupLayouts = { m_groupLayout.get() };

    m_renderPipeline = std::make_unique<Pipeline>(app.gpu(), app.scenePass(), "shaders/particle.vert.spv", "shaders/particle.frag.spv", renderConfig);
}

void ParticleModule::createBuffer() {
    // Zero-initialized: every particle starts with life <= 0, so the
    // compute shader's "respawn if dead" branch fires for all of them on
    // frame one instead of needing a separate init pass.
    std::vector<ParticleGpu> initial(m_particleCount, ParticleGpu{});
    m_particleBuffer = m_gpu->createBuffer({ sizeof(ParticleGpu) * m_particleCount, rhi::kStorageBuffer, rhi::Memory::Device }, initial.data());
}

void ParticleModule::createDescriptors() {
    // The particles, read by the compute step and the draw; made by the RHI device (R1d).
    const rhi::BindingLayout binding{ 0, rhi::BindingType::StorageBuffer, rhi::kCompute | rhi::kVertex };
    m_groupLayout = m_gpu->createBindGroupLayout({ &binding, 1 });
    m_group = m_gpu->createBindGroup(*m_groupLayout);
    const rhi::BindingWrite write{ .binding = 0, .buffer = m_particleBuffer->ref() };
    m_gpu->writeBindGroup(m_group, *m_groupLayout, { &write, 1 });
}

void ParticleModule::createComputePipeline() {
    const auto shader = m_gpu->createShaderModule(loadSpirv("shaders/particle.comp.spv"));
    const rhi::BindGroupLayout* layouts[] = { m_groupLayout.get() };
    m_computePipeline = m_gpu->createComputePipeline({ .shader = shader.get(), .bindGroupLayouts = layouts, .pushConstantSize = sizeof(ComputePushConstants), .constants = {} });
}

void ParticleModule::update(const UpdateContext& ctx) {
    m_lastDt = ctx.dt;
    m_totalTime = ctx.totalTime;
}

void ParticleModule::onCompute(const ComputeContext& ctx) {
    if (m_paused || !m_computePipeline) return;
    rhi::CommandList& list = *ctx.list;

    ComputePushConstants pc{ m_lastDt, m_totalTime, m_particleCount, 0.0f };
    list.bindComputePipeline(*m_computePipeline);
    list.bindComputeGroups(*m_computePipeline, 0, { &m_group, 1 });
    list.pushComputeConstants(*m_computePipeline, 0, sizeof(pc), &pc);
    list.dispatch((m_particleCount + 255) / 256, 1, 1);

    // The graphics pipeline's vertex shader is about to read what the
    // compute shader just wrote: without this barrier the GPU gives no
    // guarantee the writes are visible before the read.
    list.barrier(rhi::kComputeWrite, rhi::kVertexRead);
}

void ParticleModule::render(const RenderContext& ctx) {
    RenderPushConstants pc{ ctx.proj * ctx.view };

    m_renderPipeline->bind(*ctx.list);
    ctx.list->bindGroups(*m_renderPipeline, 0, { &m_group, 1 });
    ctx.list->pushConstants(*m_renderPipeline, rhi::kVertex, 0, sizeof(pc), &pc);
    ctx.list->draw(m_particleCount, 1, 0, 0);
}

void ParticleModule::renderUi() {
    placeNextDebugWindow(glm::vec2(340, 10));
    gui::begin(ui::title(tb::Flame, "Particles").c_str());
    gui::text("%u particles, simulated entirely on the GPU", m_particleCount);
    gui::checkbox("Paused", &m_paused);
    ui::tip("Stop the GPU particle simulation.");
    gui::end();
}

void ParticleModule::shutdown() {
    if (!m_gpu) return;
    m_computePipeline.reset();
    if (m_group.handle) m_gpu->releaseBindGroup(m_group);
    m_group = {};
    m_groupLayout.reset();
}

} // namespace khy
