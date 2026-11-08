#include "kke/OceanRenderer.h"

#include "kke/Application.h"
#include "kke/GlFrame.h"
#include "kke/Index.h"
#include "kke/rhi/VulkanCommandList.h"

#include <algorithm>
#include <cmath>
#include <map>
#include <mutex>
#include <vector>

namespace kke {

namespace {
struct OceanPush { glm::vec4 data[8]; };
// Mirrors ocean.frag's WaterMasks block: info.x = how many; per mask kMaskVec4s vec4s:
// 0 position + shaped (1) or not (0), 1 the inverse rotation, then either the shape
// (2 z0 z1 y0 y1, 5.. the keel per slice, then the half-widths) or the rounded box
// (2 centre xz + half beam + half length, 3 roundness + keel + bow and stern taper, 4 top).
constexpr int kKeelAt = 5;
constexpr int kWidthAt = kKeelAt + HullShape::kSlices / 4;
constexpr int kMaskVec4s = kWidthAt + HullShape::kSlices * HullShape::kLevels / 4;
static_assert(HullShape::kSlices % 4 == 0 && (HullShape::kSlices * HullShape::kLevels) % 4 == 0, "packed four to a vec4");
static_assert(kMaskVec4s == 61, "must match shaders/ocean.frag");
struct MasksGpu {
    glm::vec4 info{0.0f};
    glm::vec4 mask[OceanRenderer::kMaxMasks * kMaskVec4s];
};
static_assert(sizeof(MasksGpu) <= 16384, "within every GPU's smallest uniform buffer");
} // namespace

struct OceanRenderer::Shared {
    std::unique_ptr<rhi::BindGroupLayout> layout;
    std::unique_ptr<rhi::Buffer> none; // no masks
    rhi::BindGroup noneGroup{};
};

OceanRenderer::OceanRenderer(Application& app, int cells, float extent, float farExtent) : m_app(&app), m_cellSize(extent / static_cast<float>(cells)) {
    std::vector<Vertex> verts;
    std::vector<uint32_t> idx;
    verts.reserve(static_cast<size_t>(cells + 1) * (static_cast<size_t>(cells + 1)));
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
            const float ux = static_cast<float>(x) * m_cellSize - half, uz = static_cast<float>(z) * m_cellSize - half;
            const float cell = std::max(cellAt(ux), cellAt(uz));
            verts.push_back(Vertex{ { graded(ux), 0.0f, graded(uz) }, glm::vec3(cell, 1.0f, 1.0f), { 0, 1, 0 }, { 0, 0 } });
        }
    for (int z = 0; z < cells; ++z)
        for (int x = 0; x < cells; ++x) {
            uint32_t a = static_cast<uint32_t>(z * (cells + 1) + x), b = a + 1, c = a + (static_cast<uint32_t>(cells + 1)), d = c + 1;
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

void OceanRenderer::setSurface(const std::vector<Vertex>& vertices, const std::vector<uint32_t>& indices) {
    if (m_grid) m_app->retire(std::move(m_grid));
    m_grid = std::make_unique<Mesh>(m_app->gpu(), vertices, indices);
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
    for (int i = 0; i < 7; ++i) pc.data[i] = gpu[static_cast<size_t>(i)];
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
        MasksGpu masksGpu{};
        masksGpu.info.x = float(m_masks.size());
        for (size_t i = 0; i < m_masks.size(); ++i) {
            const WaterMask& m = m_masks[i];
            const glm::quat inv = glm::inverse(glm::normalize(m.rotation));
            glm::vec4* g = &masksGpu.mask[i * kMaskVec4s];
            const bool shaped = m.shape.valid();
            g[0] = glm::vec4(m.position, shaped ? 1.0f : 0.0f);
            g[1] = glm::vec4(inv.x, inv.y, inv.z, inv.w);
            if (shaped) {
                const HullShape& h = m.shape;
                g[2] = glm::vec4(h.z0, h.z1, h.y0, h.y1);
                float* keel = &g[kKeelAt].x;
                for (int k = 0; k < HullShape::kSlices; ++k) keel[k] = h.keel[size_t(k)];
                float* width = &g[kWidthAt].x;
                for (size_t k = 0; k < h.halfWidth.size(); ++k) width[k] = h.halfWidth[k];
            } else {
                g[2] = glm::vec4(m.centre.x, m.centre.z, std::max(m.halfBeam, 1e-3f), std::max(m.halfLength, 1e-3f));
                g[3] = glm::vec4(std::clamp(m.roundness, 1.0f, 16.0f), m.bottom, std::clamp(m.bowTaper, 0.0f, 0.98f), std::clamp(m.sternTaper, 0.0f, 0.98f));
                g[4] = glm::vec4(m.top, 0.0f, 0.0f, 0.0f);
            }
        }
        m_maskBuffers[slot]->upload(&masksGpu, sizeof(masksGpu));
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
    if (m.shape.valid()) return std::abs(local.x) < m.shape.halfWidthAt(local.z, local.y);
    if (local.y > m.top || local.y < m.bottom) return false;
    const float n = std::clamp(m.roundness, 1.0f, 16.0f);
    const float s = (local.z - m.centre.z) / std::max(m.halfLength, 1e-3f);
    const float narrow = 1.0f - std::clamp(s > 0.0f ? m.bowTaper : m.sternTaper, 0.0f, 0.98f) * std::min(std::abs(s), 1.0f);
    const float x = std::abs(local.x - m.centre.x) / std::max(m.halfBeam * narrow, 1e-3f);
    return std::pow(x, n) + std::pow(std::abs(s), n) < 1.0f;
}

HullShape HullShape::fromTriangles(const std::vector<glm::vec3>& positions, const std::vector<uint32_t>& indices, float top, float inset) {
    HullShape h;
    float zLo = 1e30f, zHi = -1e30f, yLo = 1e30f;
    for (size_t t = 0; t + 2 < indices.size(); t += 3)
        for (int c = 0; c < 3; ++c) {
            if (indices[t + size_t(c)] >= positions.size()) return h;
            const glm::vec3& p = positions[indices[t + size_t(c)]];
            if (p.y > top) continue;
            zLo = std::min(zLo, p.z);
            zHi = std::max(zHi, p.z);
            yLo = std::min(yLo, p.y);
        }
    if (!(zHi - zLo > 4.0f * inset) || !(top - yLo > 2.0f * inset)) return h;
    h.z0 = zLo + inset;
    h.z1 = zHi - inset;
    h.y0 = yLo + inset;
    h.y1 = top;
    const float dz = (h.z1 - h.z0) / float(kSlices - 1), dy = (h.y1 - h.y0) / float(kLevels - 1);
    std::vector<std::array<glm::vec2, 2>> cut; // one slice's cross-section, (x, y) segments
    for (int j = 0; j < kSlices; ++j) {
        const float z = h.z0 + dz * float(j);
        cut.clear();
        for (size_t t = 0; t + 2 < indices.size(); t += 3) {
            const glm::vec3* v[3] = { &positions[indices[t]], &positions[indices[t + 1]], &positions[indices[t + 2]] };
            glm::vec2 hit[2];
            int hits = 0;
            for (int e = 0; e < 3 && hits < 2; ++e) {
                const glm::vec3& a = *v[e];
                const glm::vec3& b = *v[(e + 1) % 3];
                if ((a.z - z) * (b.z - z) > 0.0f || a.z == b.z) continue;
                const float f = (z - a.z) / (b.z - a.z);
                hit[hits++] = glm::vec2(a.x + (b.x - a.x) * f, a.y + (b.y - a.y) * f);
            }
            if (hits == 2) cut.push_back({ hit[0], hit[1] });
        }
        float keel = h.y1;
        for (const auto& sgm : cut) keel = std::min(keel, std::min(sgm[0].y, sgm[1].y));
        h.keel[size_t(j)] = cut.empty() ? h.y1 : std::min(keel + inset, h.y1);
        for (int l = 0; l < kLevels; ++l) {
            // The top level a hair under the rail, so the rail's own edge counts.
            const float y = l == kLevels - 1 ? h.y1 - 0.01f : h.y0 + dy * float(l);
            float w = 0.0f;
            for (const auto& sgm : cut) {
                const glm::vec2 a = sgm[0], b = sgm[1];
                if ((a.y - y) * (b.y - y) > 0.0f) continue;
                const float x = a.y == b.y ? std::max(std::abs(a.x), std::abs(b.x)) : std::abs(a.x + (b.x - a.x) * (y - a.y) / (b.y - a.y));
                w = std::max(w, x);
            }
            h.halfWidth[toIndex(j * kLevels + l)] = std::max(w - inset, 0.0f);
        }
    }
    return h;
}

// Mirrored by ocean.frag's sliceWidth / insideShape.
static float sliceWidth(const HullShape& h, int j, float y) {
    const float keel = h.keel[size_t(j)];
    if (y < keel || keel >= h.y1) return -1.0f;
    const float dy = (h.y1 - h.y0) / float(HullShape::kLevels - 1);
    const int l = std::clamp(int(std::floor((y - h.y0) / dy)), 0, HullShape::kLevels - 2);
    float ya = h.y0 + dy * float(l), wa = h.halfWidth[toIndex(j * HullShape::kLevels + l)];
    const float yb = ya + dy, wb = h.halfWidth[toIndex(j * HullShape::kLevels + l + 1)];
    if (wb <= 0.0f) return -1.0f;   // above this place's sides
    if (ya < keel || wa <= 0.0f) {  // the bottom curves up from the keel
        ya = keel;
        wa = 0.0f;
    }
    return wa + (wb - wa) * std::clamp((y - ya) / std::max(yb - ya, 1e-4f), 0.0f, 1.0f);
}

float HullShape::halfWidthAt(float z, float y) const {
    if (!valid() || y > y1 || y < y0) return -1.0f;
    const float u = (z - z0) / (z1 - z0) * float(kSlices - 1);
    if (u < 0.0f || u > float(kSlices - 1)) return -1.0f;
    const int j = std::min(int(u), kSlices - 2);
    const float a = sliceWidth(*this, j, y), b = sliceWidth(*this, j + 1, y);
    if (a < 0.0f || b < 0.0f) return -1.0f; // next to a place outside the hull: never leave the sea out there
    return a + (b - a) * (u - float(j));
}
} // namespace kke
