// Credit: instanced crowds that read their baked poses from a texture follow Bryan Dudash, "Animated Crowd Rendering",
// GPU Gems 3, chapter 2 (NVIDIA, 2007).
//
// BigCrowdModule on the GL tier (OpenGL, OpenGL ES 3.0, WebGL2): no compute and no storage buffers there, so the
// processor does what the culling pass does on Vulkan (who is in view, how fine, which two poses) and writes one
// instance a person; engine/shaders/crowd_gl.glsl poses them from the bodies' palette in a texture. At most
// kMaxDrawn people (the nearest) in the picture and kMaxShadows in the sun's shadows; no cards, point-light shadows or
// motion vectors. The stress plane's walkers are moved on the processor, at most kMaxPlane of them.
#include "BigCrowdGl.h"

#include "khy/Application.h"
#include "khy/GlFrame.h"
#include "khy/Log.h"
#include "khy/Picking.h"
#include "khy/ShadowMap.h"
#include "khy/modules/BigCrowdModule.h"

#include <glm/gtc/packing.hpp>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <random>
#include <span>
#include <stdexcept>

namespace khy {

namespace {

constexpr uint32_t kMaxDrawn = 1500;  // people in the picture
constexpr uint32_t kMaxFull = 150;    // of them with the finest mesh
constexpr uint32_t kMaxShadows = 300; // people in the shadows: the nearest, within kShadowReach metres
constexpr float kShadowReach = 40.0f;
constexpr uint32_t kMaxPlane = 2000;
constexpr uint32_t kPaletteWidth = 2048; // crowd_gl.glsl
constexpr uint32_t kPaletteRows = 2048;  // what every GLES 3.0 GPU can hold

// What crowd.vert and model_main.glsl read as push constants.
struct DrawPush {
    glm::mat4 model{ 1.0f };
    glm::vec4 material{ 0.0f };
    glm::vec4 tint{ 1.0f };
    glm::vec4 keep{ 0.0f };
    glm::vec4 emissive{ 0.0f };
};
static_assert(sizeof(DrawPush) == 128, "model_main.glsl's push constants");

// One person as crowd_gl.glsl reads them (locations 5, 6 and 7).
struct Instance {
    glm::vec4 posYaw, frames, mix;
};

// Instances of one body's level in one colour: one draw.
struct Batch {
    uint32_t level = 0, body = 0, layer = 0, first = 0, count = 0;
};

// A list of instances for the GPU, grown as needed.
struct People {
    std::vector<Instance> instances;
    std::vector<Batch> batches;
    std::unique_ptr<rhi::Buffer> buffer;
    size_t capacity = 0;

    void upload(Application& app) {
        if (instances.empty()) return;
        if (capacity < instances.size()) {
            if (buffer) app.retire(std::move(buffer));
            capacity = std::max<size_t>(instances.size() * 3 / 2, 256);
            buffer = app.gpu().createBuffer({ capacity * sizeof(Instance), rhi::kVertexBuffer, rhi::Memory::Upload });
        }
        buffer->upload(instances.data(), instances.size() * sizeof(Instance));
    }
};

} // namespace

struct BigCrowdModule::GlSide {
    // A person in view: how far (squared), which entry of the people, at which level.
    struct Seen {
        float distance = 0.0f;
        uint32_t person = 0, level = 0;
    };
    // The stress plane's walker.
    struct Walker {
        glm::vec2 at{ 0.0f }, way{ 0.0f, 1.0f };
    };

    std::unique_ptr<rhi::BindGroupLayout> surfaceLayout, paletteLayout;
    std::unique_ptr<Pipeline> mesh, shadow;
    std::unique_ptr<rhi::Buffer> vertices, indices;
    std::unique_ptr<rhi::Texture> palette, flatNormal;
    std::vector<std::unique_ptr<rhi::Texture>> flatColours; // bodies in flat colours (crowdPalette)
    std::vector<rhi::BindGroup> layerGroups;                // set 2 for each colour layer
    rhi::BindGroup paletteGroup{};                          // the shadows' set 0
    People view, shadows;
    std::vector<Seen> seen;
    std::vector<Walker> walkers;
};

void BigCrowdModule::glInit() {
    Application& app = *m_app;
    m_gl = std::make_shared<GlSide>();
    GlSide& gl = *m_gl;
    // Set 2: the model's five maps (model_main.glsl) and the palette the vertex shader reads.
    rhi::BindingLayout surface[6];
    for (uint32_t i = 0; i < 6; ++i) surface[i] = { i, rhi::BindingType::Texture, i < 5 ? rhi::kFragment : rhi::kVertex };
    gl.surfaceLayout = app.gpu().createBindGroupLayout(surface);
    const rhi::BindingLayout one{ 0, rhi::BindingType::Texture, rhi::kVertex };
    gl.paletteLayout = app.gpu().createBindGroupLayout({ &one, 1 });
    const uint8_t flat[4] = { 128, 128, 255, 0 }; // a normal map that says "none"
    gl.flatNormal = app.gpu().createTexture({ 1, 1, 1, rhi::TextureFormat::RGBA8, rhi::Wrap::Repeat, false, false }, flat);

    PipelineConfig mesh;
    mesh.fullRateShading = true;
    mesh.cullMode = rhi::CullMode::Back;
    mesh.frontFace = rhi::FrontFace::CounterClockwise; // as ModelModule's (BUG-040)
    mesh.customVertexBindings = { { 0, sizeof(CrowdVertex), false }, { 1, sizeof(Instance), true } };
    mesh.customVertexAttributes = {
        { 0, 0, rhi::VertexFormat::Float3, static_cast<uint32_t>(offsetof(CrowdVertex, position)) },
        { 1, 0, rhi::VertexFormat::Float3, static_cast<uint32_t>(offsetof(CrowdVertex, normal)) },
        { 2, 0, rhi::VertexFormat::Float2, static_cast<uint32_t>(offsetof(CrowdVertex, uv)) },
        { 3, 0, rhi::VertexFormat::UByte4Norm, static_cast<uint32_t>(offsetof(CrowdVertex, joints)) },
        { 4, 0, rhi::VertexFormat::UByte4Norm, static_cast<uint32_t>(offsetof(CrowdVertex, weights)) },
        { 5, 1, rhi::VertexFormat::Float4, static_cast<uint32_t>(offsetof(Instance, posYaw)) },
        { 6, 1, rhi::VertexFormat::Float4, static_cast<uint32_t>(offsetof(Instance, frames)) },
        { 7, 1, rhi::VertexFormat::Float4, static_cast<uint32_t>(offsetof(Instance, mix)) },
    };
    PipelineConfig shadow = ShadowMap::casterConfig();
    shadow.customVertexBindings = mesh.customVertexBindings;
    shadow.customVertexAttributes = mesh.customVertexAttributes;
    shadow.pushConstantRange = { rhi::kVertex, 0, sizeof(glm::mat4) };
    shadow.bindGroupLayouts = { gl.paletteLayout.get() };
    mesh.pushConstantRange = { rhi::kVertex | rhi::kFragment, 0, sizeof(DrawPush) };
    mesh.bindGroupLayouts = { &app.lightingLayout(), &app.shadowMapLayout(), gl.surfaceLayout.get(), &app.materialTextureLayout() };
    try {
        gl.mesh = std::make_unique<Pipeline>(app.gpu(), app.scenePass(), "shaders/crowd.gl.vert.spv", "shaders/model.gl.frag.spv", mesh);
        gl.shadow = std::make_unique<Pipeline>(app.gpu(), app.shadowPass(), "shaders/crowd_shadow.gl.vert.spv", "shaders/shadow.frag.spv", shadow);
    } catch (const std::exception& e) {
        log::get(name())->warn("no crowd shaders ({}): big crowds off", e.what());
        m_gl.reset();
        return;
    }
    m_supported = m_ready = true;
    if (m_bodiesDirty) glBuildBodies();
}

void BigCrowdModule::glClearBodies() {
    GlSide& gl = *m_gl;
    for (const rhi::BindGroup g : gl.layerGroups)
        if (g.handle) m_app->gpu().releaseBindGroup(g);
    gl.layerGroups.clear();
    if (gl.paletteGroup.handle) m_app->gpu().releaseBindGroup(gl.paletteGroup);
    gl.paletteGroup = {};
    if (gl.vertices) m_app->retire(std::move(gl.vertices));
    if (gl.indices) m_app->retire(std::move(gl.indices));
    if (gl.palette) m_app->retire(std::move(gl.palette));
    gl.flatColours.clear();
    gl.view.batches.clear();
    gl.shadows.batches.clear();
}

void BigCrowdModule::glShutdown() {
    if (!m_gl) return;
    glClearBodies();
    m_gl.reset();
    m_supported = m_ready = false;
}

void BigCrowdModule::glBuildBodies() {
    glClearBodies();
    GlSide& gl = *m_gl;
    Application& app = *m_app;
    m_bodiesDirty = false;
    if (m_bodies.empty()) return;
    std::vector<CrowdVertex> vertices;
    std::vector<uint32_t> indices;
    std::vector<uint16_t> texels; // RGBA16F: a palette row (vec4) a texel
    for (BodyEntry& e : m_bodies) {
        const CrowdBodyBake& k = e.bake;
        e.vertexBase = static_cast<uint32_t>(vertices.size());
        e.indexBase = static_cast<uint32_t>(indices.size());
        e.paletteBase = static_cast<uint32_t>(texels.size() / 4);
        vertices.insert(vertices.end(), k.vertices.begin(), k.vertices.end());
        indices.insert(indices.end(), k.indices.begin(), k.indices.end());
        for (const glm::vec4& row : k.palette)
            for (int c = 0; c < 4; ++c) texels.push_back(glm::packHalf1x16(row[c]));
    }
    const size_t used = texels.size() / 4;
    const uint32_t rows = static_cast<uint32_t>(std::max<size_t>(1, (used + kPaletteWidth - 1) / kPaletteWidth));
    if (rows > kPaletteRows) {
        log::get(name())->warn("the bodies' poses need {} rows of a texture, this tier holds {}: no crowd", rows, kPaletteRows);
        return;
    }
    texels.resize(size_t(rows) * kPaletteWidth * 4, 0);
    gl.palette = app.gpu().createTexture({ kPaletteWidth, rows, 1, rhi::TextureFormat::RGBA16F, rhi::Wrap::Clamp, false, false, true }, texels.data());
    gl.vertices = app.gpu().createBuffer({ vertices.size() * sizeof(CrowdVertex), rhi::kVertexBuffer, rhi::Memory::Upload }, vertices.data());
    gl.indices = app.gpu().createBuffer({ indices.size() * sizeof(uint32_t), rhi::kIndexBuffer, rhi::Memory::Upload }, indices.data());

    for (const std::string& path : m_layerPaths) {
        rhi::TextureRef colour = app.whiteTexture();
        std::vector<uint8_t> rgba;
        uint32_t w = 0, h = 0;
        if (crowdPalette(path, rgba, w, h)) {
            gl.flatColours.push_back(makeDeviceTexture(app.gpu(), rgba.data(), w, h, true, rhi::Wrap::Clamp, true));
            colour = gl.flatColours.back()->ref();
        } else if (!path.empty()) {
            if (const rhi::TextureRef t = app.materialTexture(path, false); t.view) colour = t;
            else log::get(name())->warn("can't read {}: that colour is white", path);
        }
        const rhi::BindGroup group = app.gpu().createBindGroup(*gl.surfaceLayout);
        rhi::BindingWrite writes[6];
        for (uint32_t i = 0; i < 6; ++i) writes[i] = { .binding = i, .texture = app.whiteTexture() };
        writes[0].texture = colour;
        writes[1].texture = gl.flatNormal->ref();
        writes[5].texture = gl.palette->ref();
        if (group.handle) app.gpu().writeBindGroup(group, *gl.surfaceLayout, writes);
        gl.layerGroups.push_back(group);
    }
    gl.paletteGroup = app.gpu().createBindGroup(*gl.paletteLayout);
    const rhi::BindingWrite write{ .binding = 0, .texture = gl.palette->ref() };
    if (gl.paletteGroup.handle) app.gpu().writeBindGroup(gl.paletteGroup, *gl.paletteLayout, { &write, 1 });
    log::get(name())->info("{} bodies on the GL tier: poses in a {}x{} texture, {} colour layers", m_bodies.size(), kPaletteWidth, rows, m_layerPaths.size());
}

void BigCrowdModule::glStartPlane(const Plane& plane) {
    if (m_bodiesDirty) glBuildBodies();
    if (m_bodies.empty() || plane.count == 0) {
        stop();
        return;
    }
    m_planeSettings = plane;
    const uint32_t count = std::min(plane.count, kMaxPlane);
    m_planeSide = std::sqrt(static_cast<float>(count) / std::max(plane.density, 0.001f));
    std::mt19937 rng(static_cast<uint32_t>(plane.seed));
    // 0 to just under 1, the same numbers on every platform (std's distributions differ per library).
    const auto unit = [](std::mt19937& r) { return static_cast<float>(static_cast<uint32_t>(r()) >> 8u) * 0x1p-24f; };
    m_upload.assign(count, {});
    m_gl->walkers.assign(count, {});
    for (uint32_t i = 0; i < count; ++i) {
        const uint32_t body = rng() % static_cast<uint32_t>(m_bodies.size());
        const std::vector<uint32_t>& layers = m_bodies[body].layers;
        const uint32_t layer = layers.empty() ? 0u : layers[rng() % layers.size()];
        GlSide::Walker& w = m_gl->walkers[i];
        w.at = { (unit(rng) - 0.5f) * m_planeSide, (unit(rng) - 0.5f) * m_planeSide };
        const float yaw = unit(rng) * 6.2831853f;
        w.way = { std::sin(yaw), std::cos(yaw) };
        const CrowdAction action = unit(rng) < plane.runners ? CrowdAction::Run : CrowdAction::Walk;
        CrowdAgentGpu& a = m_upload[i];
        a.posYaw = glm::vec4(w.at.x, plane.groundY, w.at.y, yaw);
        a.look = crowdPackLook(body, layer, action, action, 1.0f);
        a.phase = unit(rng) * 2.0f;
    }
    m_count = count;
    m_plane = true;
    if (count < plane.count) log::get(name())->info("the plane on this tier: {} of {} people", count, plane.count);
}

void BigCrowdModule::glPrepare(const PrepassContext& ctx) {
    m_culled = false;
    const float dt = m_simDt;
    m_simDt = 0.0f; // paused: no time passes for the plane
    if (!m_ready || !m_settings.show) return;
    if (m_bodiesDirty) glBuildBodies();
    GlSide& gl = *m_gl;
    gl.view.instances.clear();
    gl.view.batches.clear();
    gl.shadows.instances.clear();
    gl.shadows.batches.clear();
    m_stats.drawn = {};
    m_stats.triangles = 0;
    if (!gl.palette || m_count == 0 || ctx.sceneCovered) return;
    if (m_plane) {
        // Straight on, round the edge to the other side.
        const float half = m_planeSide * 0.5f;
        for (size_t i = 0; i < gl.walkers.size() && i < m_upload.size(); ++i) {
            GlSide::Walker& w = gl.walkers[i];
            CrowdAgentGpu& a = m_upload[i];
            const CrowdBodyBake& body = m_bodies[a.look & 255u].bake;
            const float speed = std::max(0.3f, crowdClipOrFallback(body, (a.look >> 16) & 15u).speed);
            w.at += w.way * speed * dt;
            for (int axis = 0; axis < 2; ++axis)
                if (std::fabs(w.at[axis]) > half) w.at[axis] = -std::copysign(half, w.at[axis]);
            a.posYaw.x = w.at.x;
            a.posYaw.z = w.at.y;
            a.phase += dt;
        }
    }

    const Frustum frustum = Frustum::fromViewProj(ctx.proj * ctx.view);
    const float focal = std::fabs(ctx.proj[1][1]);
    const float bias = m_settings.lodBias * 0.5f; // finer meshes stay nearer than on Vulkan: no GPU culling to pay for them
    const size_t people = std::min<size_t>(m_count, m_upload.size());
    gl.seen.clear();
    std::vector<std::pair<float, uint32_t>> casters;
    for (size_t i = 0; i < people; ++i) {
        const CrowdAgentGpu& a = m_upload[i];
        if (a.spare < 0.0f) continue; // indoors
        const uint32_t b = a.look & 255u;
        if (b >= m_bodies.size()) continue;
        const CrowdBodyBake& body = m_bodies[b].bake;
        const float scale = a.spare >= 2.0f ? a.spare - 2.0f : 1.0f;
        const glm::vec3 middle = glm::vec3(a.posYaw) + glm::vec3(0.0f, body.height * 0.5f * scale, 0.0f);
        const glm::vec3 away = middle - ctx.cameraPos;
        const float d2 = glm::dot(away, away);
        if (d2 < kShadowReach * kShadowReach) casters.emplace_back(d2, static_cast<uint32_t>(i));
        if (d2 > m_settings.drawDistance * m_settings.drawDistance) continue;
        bool inside = true;
        const float radius = body.radius * scale;
        for (const glm::vec4& p : frustum.planes) inside = inside && glm::dot(glm::vec3(p), middle) + p.w >= -radius;
        if (!inside) continue;
        const float size = body.height * scale * focal / (2.0f * std::sqrt(std::max(d2, 1e-4f)));
        gl.seen.push_back({ d2, static_cast<uint32_t>(i), static_cast<uint32_t>(crowdGlLevel(size, bias, m_settings.lodSizes, m_settings.levels)) });
    }
    std::sort(gl.seen.begin(), gl.seen.end(), [](const GlSide::Seen& x, const GlSide::Seen& y) { return x.distance < y.distance; });
    if (gl.seen.size() > kMaxDrawn) gl.seen.resize(kMaxDrawn);
    uint32_t full = 0;
    for (GlSide::Seen& s : gl.seen)
        if (s.level == 0 && ++full > kMaxFull) s.level = 1;

    // Instances in draw order: level, body, colour.
    auto fill = [&](People& list, std::vector<GlSide::Seen>& chosen) {
        auto key = [&](const GlSide::Seen& s) { return (s.level << 16) | (m_upload[s.person].look & 0xFFFFu); };
        std::stable_sort(chosen.begin(), chosen.end(), [&](const GlSide::Seen& x, const GlSide::Seen& y) { return key(x) < key(y); });
        for (const GlSide::Seen& s : chosen) {
            const CrowdAgentGpu& a = m_upload[s.person];
            const uint32_t b = a.look & 255u, layer = (a.look >> 8) & 255u;
            const BodyEntry& e = m_bodies[b];
            const CrowdFramePair now = crowdFramePair(crowdClipOrFallback(e.bake, (a.look >> 16) & 15u), a.phase);
            const CrowdFramePair before = crowdFramePair(crowdClipOrFallback(e.bake, (a.look >> 20) & 15u), a.fromPhase);
            auto texel = [&](uint32_t frame) { return static_cast<float>(e.paletteBase + frame * e.bake.bones * 3u); };
            const float scale = a.spare >= 2.0f ? a.spare - 2.0f : 1.0f;
            list.instances.push_back({ a.posYaw, glm::vec4(texel(now.first), texel(now.second), texel(before.first), texel(before.second)),
                                       glm::vec4(now.between, before.between, static_cast<float>(a.look >> 24) / 255.0f, scale) });
            if (list.batches.empty() || list.batches.back().level != s.level || list.batches.back().body != b || list.batches.back().layer != layer)
                list.batches.push_back({ s.level, b, layer, static_cast<uint32_t>(list.instances.size() - 1), 0 });
            ++list.batches.back().count;
        }
        list.upload(*m_app);
    };
    for (const GlSide::Seen& s : gl.seen) {
        ++m_stats.drawn[s.level];
        m_stats.triangles += m_bodies[m_upload[s.person].look & 255u].bake.triangleCount(static_cast<int>(s.level));
    }
    fill(gl.view, gl.seen);
    if (m_settings.shadows > 0) {
        std::sort(casters.begin(), casters.end());
        if (casters.size() > kMaxShadows) casters.resize(kMaxShadows);
        std::vector<GlSide::Seen> cast;
        cast.reserve(casters.size());
        for (const auto& [d2, person] : casters) cast.push_back({ d2, person, kCrowdMeshLevels - 1 });
        fill(gl.shadows, cast);
    }
    m_stats.drawCalls = static_cast<uint32_t>(gl.view.batches.size());
    m_culled = true;
}

void BigCrowdModule::glRender(const RenderContext& ctx) {
    if (!m_culled || !ctx.list || m_gl->view.batches.empty()) return;
    GlSide& gl = *m_gl;
    rhi::CommandList& list = *ctx.list;
    DrawPush pc;
    pc.material = glm::vec4(0.0f, std::clamp(m_settings.roughness, 0.04f, 1.0f), 0.0f, 0.0f);
    pc.keep = glm::vec4(0.0f, 2.0f, 1.0f, 0.0f); // z: a character (no snow on people)
    gl.mesh->bind(list);
    const rhi::BindGroup lit[] = { ctx.lightingGroup, ctx.shadowMapGroup };
    list.bindGroups(*gl.mesh, 0, std::span<const rhi::BindGroup>(lit, 2));
    list.bindGroups(*gl.mesh, 3, { &ctx.defaultMaterialGroup, 1 });
    list.pushConstants(*gl.mesh, rhi::kVertex | rhi::kFragment, 0, sizeof(pc), &pc);
    list.bindVertexBuffer(0, gl.vertices->ref(), 0);
    list.bindVertexBuffer(1, gl.view.buffer->ref(), 0);
    list.bindIndexBuffer(gl.indices->ref(), 0, rhi::IndexType::U32);
    for (const Batch& batch : gl.view.batches) {
        if (batch.layer >= gl.layerGroups.size() || !gl.layerGroups[batch.layer].handle) continue;
        const BodyEntry& e = m_bodies[batch.body];
        const CrowdBodyBake::Range& range = e.bake.levels[batch.level];
        list.bindGroups(*gl.mesh, 2, { &gl.layerGroups[batch.layer], 1 });
        list.drawIndexed(range.count, batch.count, e.indexBase + range.first, static_cast<int32_t>(e.vertexBase), batch.first);
    }
}

void BigCrowdModule::glRenderShadow(const ShadowRenderContext& ctx) {
    if (!m_culled || !ctx.list || ctx.pointLight >= 0 || m_settings.shadows <= 0 || m_gl->shadows.batches.empty()) return;
    GlSide& gl = *m_gl;
    rhi::CommandList& list = *ctx.list;
    gl.shadow->bind(list);
    list.bindGroups(*gl.shadow, 0, { &gl.paletteGroup, 1 });
    list.pushConstants(*gl.shadow, rhi::kVertex, 0, sizeof(glm::mat4), &ctx.lightViewProj);
    list.bindVertexBuffer(0, gl.vertices->ref(), 0);
    list.bindVertexBuffer(1, gl.shadows.buffer->ref(), 0);
    list.bindIndexBuffer(gl.indices->ref(), 0, rhi::IndexType::U32);
    for (const Batch& batch : gl.shadows.batches) {
        const BodyEntry& e = m_bodies[batch.body];
        const CrowdBodyBake::Range& range = e.bake.levels[batch.level];
        list.drawIndexed(range.count, batch.count, e.indexBase + range.first, static_cast<int32_t>(e.vertexBase), batch.first);
    }
}

} // namespace khy
