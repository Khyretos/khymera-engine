#include "kke/OceanRenderer.h"

#include "kke/Application.h"
#include "kke/GlFrame.h"
#include "kke/rhi/VulkanCommandList.h"

#include <algorithm>
#include <cmath>
#include <map>
#include <mutex>
#include <vector>

namespace kke {

namespace {
struct OceanPush { glm::vec4 data[8]; };
// Mirrors ocean.frag's WaterMasks block: info.x = how many; per mask 4 vec4s.
struct MasksGpu {
    glm::vec4 info{0.0f};
    glm::vec4 mask[OceanRenderer::kMaxMasks * 4];
};
} // namespace

struct OceanRenderer::Shared {
    std::unique_ptr<rhi::BindGroupLayout> layout;
    std::unique_ptr<rhi::Buffer> none; // no masks
    rhi::BindGroup noneGroup{};
};

OceanRenderer::OceanRenderer(Application& app, int cells, float extent, float farExtent) : m_app(&app), m_cellSize(extent / static_cast<float>(cells)) {
    std::vector<Vertex> verts;
    std::vector<uint32_t> idx;
    verts.reserve(static_cast<size_t>(cells + 1) * (cells + 1));
    const float half = extent * 0.5f;
    // Inside `inner` the grid is even; beyond, each step grows so the last
    // vertex lands at farExtent / 2: f(u) = u + k (|u| - inner)^2.
    const float inner = half * 0.5f;
    const float farHalf = std::max(farExtent * 0.5f, half);
    const float k = (farHalf - half) / ((half - inner) * (half - inner));
    auto graded = [&](float u) {
        const float a = std::abs(u);
        if (a <= inner) return u;
        const float d = a - inner;
        return std::copysign(a + k * d * d, u);
    };
    // How big this vertex's cell is (m): carried in the colour's red for
    // the shader's wave fade (kke::Vertex has no spare field).
    auto cellAt = [&](float u) { return graded(std::abs(u) + m_cellSize * 0.5f) - graded(std::max(std::abs(u) - m_cellSize * 0.5f, 0.0f)); };
    for (int z = 0; z <= cells; ++z)
        for (int x = 0; x <= cells; ++x) {
            const float ux = x * m_cellSize - half, uz = z * m_cellSize - half;
            const float cell = std::max(cellAt(ux), cellAt(uz));
            verts.push_back(Vertex{ { graded(ux), 0.0f, graded(uz) }, glm::vec3(cell, 1.0f, 1.0f), { 0, 1, 0 }, { 0, 0 } });
        }
    for (int z = 0; z < cells; ++z)
        for (int x = 0; x < cells; ++x) {
            uint32_t a = z * (cells + 1) + x, b = a + 1, c = a + (cells + 1), d = c + 1;
            idx.insert(idx.end(), { a, c, b, b, c, d });
        }
    m_grid = std::make_unique<Mesh>(app.gpu(), verts, idx);
    makePipeline(app);
}

OceanRenderer::OceanRenderer(Application& app, const std::vector<Vertex>& vertices, const std::vector<uint32_t>& indices, float cellSize)
    : m_app(&app), m_cellSize(std::max(cellSize, 1e-3f)) {
    m_grid = std::make_unique<Mesh>(app.gpu(), vertices, indices);
    makePipeline(app);
}

OceanRenderer::~OceanRenderer() {
    // Frames in flight may still read them: handed back once the GPU is done (releaseBindGroup).
    for (rhi::BindGroup& g : m_maskGroups)
        if (g.handle) m_app->gpu().releaseBindGroup(g);
    for (std::unique_ptr<rhi::Buffer>& b : m_maskBuffers)
        if (b) m_app->retire(std::shared_ptr<void>(std::shared_ptr<rhi::Buffer>(std::move(b))));
}

void OceanRenderer::makePipeline(Application& app) {
    {
        // One mask layout and one empty mask group per Application, shared by every sea, lake and river.
        static std::mutex lock;
        static std::map<Application*, std::weak_ptr<Shared>> cache;
        const std::lock_guard<std::mutex> hold(lock);
        std::weak_ptr<Shared>& slot = cache[&app];
        m_shared = slot.lock();
        if (!m_shared) {
            m_shared = std::make_shared<Shared>();
            const rhi::BindingLayout b[1] = { { 0, rhi::BindingType::UniformBuffer, rhi::kFragment } };
            m_shared->layout = app.gpu().createBindGroupLayout({ b, 1 });
            const MasksGpu empty{};
            m_shared->none = app.gpu().createBuffer({ sizeof(MasksGpu), rhi::kUniformBuffer, rhi::Memory::Upload }, &empty);
            m_shared->noneGroup = app.gpu().createBindGroup(*m_shared->layout);
            rhi::BindingWrite w;
            w.binding = 0;
            w.buffer = m_shared->none->ref();
            w.range = sizeof(MasksGpu);
            app.gpu().writeBindGroup(m_shared->noneGroup, *m_shared->layout, { &w, 1 });
            slot = m_shared;
        }
    }
    PipelineConfig oc;
    oc.cullMode = rhi::CullMode::None;
    oc.pushConstantRange = { rhi::kVertex, 0, sizeof(OceanPush) };
    oc.bindGroupLayouts = { &app.lightingLayout(), m_shared->layout.get() };
    m_ocean = std::make_unique<Pipeline>(app.gpu(), app.scenePass(), "shaders/ocean.vert.spv", tierShader(app.glTier(), "shaders/ocean.frag.spv"), oc);
}

void OceanRenderer::drawOcean(const RenderContext& ctx, const OceanWaves& waves, float time, const glm::vec3& cameraPos) {
    std::vector<glm::vec4> gpu;
    waves.toGpu(gpu);
    OceanPush pc{};
    for (int i = 0; i < 7; ++i) pc.data[i] = gpu[i];
    // Snap the grid origin to whole cells: vertices always sample the same
    // wave positions as the camera moves, so the surface never "swims".
    glm::vec2 origin(std::floor(cameraPos.x / m_cellSize) * m_cellSize, std::floor(cameraPos.z / m_cellSize) * m_cellSize);
    pc.data[7] = glm::vec4(time, origin.x, origin.y, waves.seaLevel);
    m_ocean->bind(*ctx.list);
    rhi::BindGroup groups[2] = { rhi::VulkanCommandList::group(ctx.lightingDescriptorSet), m_shared->noneGroup };
    if (!m_masks.empty()) {
        const uint32_t slot = ctx.frameIndex % uint32_t(m_maskBuffers.size());
        if (!m_maskBuffers[slot]) {
            m_maskBuffers[slot] = m_app->gpu().createBuffer({ sizeof(MasksGpu), rhi::kUniformBuffer, rhi::Memory::Upload });
            m_maskGroups[slot] = m_app->gpu().createBindGroup(*m_shared->layout);
            rhi::BindingWrite w;
            w.binding = 0;
            w.buffer = m_maskBuffers[slot]->ref();
            w.range = sizeof(MasksGpu);
            m_app->gpu().writeBindGroup(m_maskGroups[slot], *m_shared->layout, { &w, 1 });
        }
        MasksGpu gpu{};
        gpu.info.x = float(m_masks.size());
        for (size_t i = 0; i < m_masks.size(); ++i) {
            const WaterMask& m = m_masks[i];
            const glm::quat inv = glm::inverse(glm::normalize(m.rotation));
            gpu.mask[i * 4 + 0] = glm::vec4(m.position, m.top);
            gpu.mask[i * 4 + 1] = glm::vec4(inv.x, inv.y, inv.z, inv.w);
            gpu.mask[i * 4 + 2] = glm::vec4(m.centre.x, m.centre.z, std::max(m.halfBeam, 1e-3f), std::max(m.halfLength, 1e-3f));
            gpu.mask[i * 4 + 3] = glm::vec4(std::clamp(m.roundness, 1.0f, 16.0f), m.bottom, std::clamp(m.bowTaper, 0.0f, 0.98f), std::clamp(m.sternTaper, 0.0f, 0.98f));
        }
        m_maskBuffers[slot]->upload(&gpu, sizeof(gpu));
        groups[1] = m_maskGroups[slot];
    }
    ctx.list->bindGroups(*m_ocean, 0, { groups, 2 });
    ctx.list->pushConstants(*m_ocean, rhi::kVertex, 0, sizeof(pc), &pc);
    m_grid->bind(*ctx.list);
    m_grid->draw(*ctx.list);
}

void OceanRenderer::setMasks(const std::vector<WaterMask>& masks) {
    m_masks.assign(masks.begin(), masks.begin() + std::ptrdiff_t(std::min(masks.size(), kMaxMasks)));
}

bool OceanRenderer::masked(const WaterMask& m, const glm::vec3& world) {
    const glm::vec3 local = glm::inverse(glm::normalize(m.rotation)) * (world - m.position);
    if (local.y > m.top || local.y < m.bottom) return false;
    const float n = std::clamp(m.roundness, 1.0f, 16.0f);
    const float s = (local.z - m.centre.z) / std::max(m.halfLength, 1e-3f);
    const float narrow = 1.0f - std::clamp(s > 0.0f ? m.bowTaper : m.sternTaper, 0.0f, 0.98f) * std::min(std::abs(s), 1.0f);
    const float x = std::abs(local.x - m.centre.x) / std::max(m.halfBeam * narrow, 1e-3f);
    return std::pow(x, n) + std::pow(std::abs(s), n) < 1.0f;
}
} // namespace kke
