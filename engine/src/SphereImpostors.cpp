#include "khy/SphereImpostors.h"

#include "khy/Application.h"
#include "khy/DevTools.h"
#include "khy/EditorWatch.h"
#include "khy/GlFrame.h"
#include "khy/Log.h"
#include "khy/Texture.h"

#include <algorithm>
#include <cstring>
#include <exception>
#include <filesystem>
#include <map>
#include <memory>
#include <mutex>
#include <string>
#include <system_error>
#include <tuple>

namespace khy {

namespace {

// Pipelines every DynamicMeshRenderer of an application shares, per render
// pass: compiling them for each mesh took about 15 ms a mesh, so a scene
// of twenty meshes hitched when it was built.
template <typename Make>
std::shared_ptr<Pipeline> sharedPipeline(Application& app, rhi::RenderPassRef pass, const char* what, Make make) {
    static std::mutex lock;
    static std::map<std::tuple<Application*, uint64_t, std::string>, std::weak_ptr<Pipeline>> cache;
    const std::lock_guard<std::mutex> hold(lock);
    std::weak_ptr<Pipeline>& slot = cache[{ &app, pass.handle, what }];
    if (std::shared_ptr<Pipeline> p = slot.lock()) return p;
    std::shared_ptr<Pipeline> p = make();
    slot = p;
    return p;
}

} // namespace

SphereImpostorRenderer::SphereImpostorRenderer(Application& app) : m_app(app) {
    PipelineConfig config;
    config.cullMode = rhi::CullMode::None;
    config.fullRateShading = true; // impostor.frag cuts the sphere out
    config.bindGroupLayouts = { &app.lightingLayout(), &app.shadowMapLayout() };
    m_pipeline = std::make_unique<Pipeline>(app.gpu(), app.scenePass(), "shaders/impostor.vert.spv", tierShader(app.glTier(), "shaders/impostor.frag.spv"),
                                            config);
    if constexpr (dev::kEnabled) editor::watch::addSpheres(this);
}

SphereImpostorRenderer::~SphereImpostorRenderer() {
    if constexpr (dev::kEnabled) editor::watch::removeMesh(this);
}

void SphereImpostorRenderer::draw(const RenderContext& ctx, const std::vector<Sphere>& spheres) {
    if (spheres.empty()) return;
    m_scratch.resize(spheres.size() * 6);
    static const glm::vec2 corners[6] = { { -1, -1 }, { 1, -1 }, { 1, 1 }, { -1, -1 }, { 1, 1 }, { -1, 1 } };
    for (size_t i = 0; i < spheres.size(); ++i) {
        const Sphere& s = spheres[i];
        for (int k = 0; k < 6; ++k) m_scratch[i * 6 + static_cast<size_t>(k)] = Vertex{ s.center, s.color, glm::vec3(s.radius, s.glow, s.roughness), corners[k] };
    }
    if constexpr (dev::kEnabled) {
        // For the editor: what it drew, once per editor frame (the first view's draw).
        const uint64_t tick = editor::watch::frameTick();
        if (tick != 0 && tick != m_seen.tick) {
            if (m_seen.tick == 0) editor::watch::adoptOwner(this);
            m_seen.tick = tick;
            m_seen.count = spheres.size();
            m_seen.lo = glm::vec3(1e30f);
            m_seen.hi = glm::vec3(-1e30f);
            m_seen.glow = 0.0f;
            for (const Sphere& s : spheres) {
                m_seen.lo = glm::min(m_seen.lo, s.center - glm::vec3(s.radius));
                m_seen.hi = glm::max(m_seen.hi, s.center + glm::vec3(s.radius));
                m_seen.glow = std::max(m_seen.glow, s.glow);
            }
        }
    }
    uint32_t f = ctx.frameIndex;
    if (m_capacity[f] < m_scratch.size()) {
        m_capacity[f] = std::max<size_t>(m_scratch.size() * 3 / 2, size_t{6} * 256);
        m_buffers[f] = m_app.gpu().createBuffer({ m_capacity[f] * sizeof(Vertex), rhi::kVertexBuffer, rhi::Memory::Upload });
    }
    m_buffers[f]->upload(m_scratch.data(), m_scratch.size() * sizeof(Vertex));
    m_pipeline->bind(*ctx.list);
    const rhi::BindGroup sets[] = { ctx.lightingGroup, ctx.shadowMapGroup };
    ctx.list->bindGroups(*m_pipeline, 0, std::span<const rhi::BindGroup>(sets, 2));
    ctx.list->bindVertexBuffer(0, m_buffers[f]->ref(), 0);
    ctx.list->draw(static_cast<uint32_t>(m_scratch.size()), 1, 0, 0);
}

namespace {
struct MeshPush { glm::mat4 model; float metallic; float roughness; };
// cloth.frag's push block: MeshPush, padding, then the fabric (vertex and fragment stages).
struct ClothPush { glm::mat4 model; float metallic, roughness, pad0, pad1; glm::vec4 sheen, weave; };
struct ShadowPush { glm::mat4 lightViewProj; glm::mat4 model; };
} // namespace

DynamicMeshRenderer::DynamicMeshRenderer(Application& app) : m_app(app) {
    m_pipeline = sharedPipeline(app, app.scenePass(), "mesh", [&app] {
        PipelineConfig config;
        config.cullMode = rhi::CullMode::None; // generated surfaces: winding not guaranteed consistent
        config.fullRateShading = true;         // glow.frag cuts walls the see-through hides
        config.pushConstantRange = { rhi::kVertex, 0, sizeof(MeshPush) };
        config.bindGroupLayouts = { &app.lightingLayout(), &app.shadowMapLayout(), &app.materialTextureLayout() };
        return std::make_shared<Pipeline>(app.gpu(), app.scenePass(), "shaders/cube.vert.spv", tierShader(app.glTier(), "shaders/glow.frag.spv"), config);
    });
    m_shadowPipeline = sharedPipeline(app, app.shadowPass(), "mesh shadow", [&app] {
        PipelineConfig shadow = ShadowMap::casterConfig();
        shadow.pushConstantRange = { rhi::kVertex, 0, sizeof(ShadowPush) };
        return std::make_shared<Pipeline>(app.gpu(), app.shadowPass(), "shaders/shadow.vert.spv", "shaders/shadow.frag.spv", shadow);
    });
    if constexpr (dev::kEnabled) editor::watch::addMesh(this);
}

DynamicMeshRenderer::~DynamicMeshRenderer() {
    m_app.forgetRayDraws(this);
    if constexpr (dev::kEnabled) editor::watch::removeMesh(this);
}

void DynamicMeshRenderer::noteDraw(const char* how, const glm::mat4& model) {
    if constexpr (dev::kEnabled) {
        const uint64_t tick = editor::watch::frameTick();
        if (tick == 0 || tick == m_seen.tick) return; // no editor, or already seen this frame (other views)
        if (m_seen.tick == 0) editor::watch::adoptOwner(this);
        m_seen.how = how;
        m_seen.model = model;
        m_seen.tick = tick;
    } else {
        (void)how;
        (void)model;
    }
}

void DynamicMeshRenderer::upload(const std::vector<Vertex>& vertices, const std::vector<uint32_t>& indices) {
    // Many owners rebuild their mesh every frame whether it moved or not: the same vertices are no new
    // version (nothing to copy to the GPU, no ray geometry to refit).
    if (m_version != 0 && vertices.size() == m_vertices.size() && indices == m_indices &&
        (vertices.empty() || std::memcmp(vertices.data(), m_vertices.data(), vertices.size() * sizeof(Vertex)) == 0))
        return;
    const bool otherIndices = indices != m_indices;
    m_vertices = vertices;
    if (otherIndices) m_indices = indices;
    ++m_version;
    if (otherIndices) m_indexVersion = m_version;
    // Bounds and average colour, for KHY ray tracing's stand-in box.
    m_lo = glm::vec3(1e30f);
    m_hi = glm::vec3(-1e30f);
    glm::vec3 sum(0.0f);
    // Runs of vertices share a colour (a crate's side, a cold block): the
    // three pow() are worked out once a run, a third of this loop's time
    // for the lava station's block (PF4). Same sum, same order.
    glm::vec3 lastColor(-1.0f), lastLinear(0.0f);
    for (const Vertex& v : vertices) {
        m_lo = glm::min(m_lo, v.position);
        m_hi = glm::max(m_hi, v.position);
        if (v.color != lastColor) {
            lastColor = v.color;
            lastLinear = glm::pow(glm::max(v.color, glm::vec3(0.0f)), glm::vec3(2.2f)); // sRGB vertex colours
        }
        sum += lastLinear;
    }
    m_color = vertices.empty() ? glm::vec3(1.0f) : sum / static_cast<float>(vertices.size());
    if (vertices.empty()) m_lo = m_hi = glm::vec3(0.0f);
}

DynamicMeshRenderer::RayView DynamicMeshRenderer::rayView(uint32_t frame) const {
    RayView v;
    const FrameBuffers& fb = m_frames[frame % Renderer::kMaxFramesInFlight];
    if (fb.vertices && fb.indices && fb.vertices->gpuAddress() && fb.indices->gpuAddress()) {
        v.vertices = fb.vertices->gpuAddress();
        v.indices = fb.indices->gpuAddress();
        v.vertexCapacity = static_cast<uint32_t>(fb.vCap);
        v.indexCapacity = static_cast<uint32_t>(fb.iCap / 3 * 3);
        v.cpuVertices = &m_vertices;
        v.cpuIndices = &m_indices;
    }
    v.vertexCount = static_cast<uint32_t>(m_vertices.size());
    v.indexCount = static_cast<uint32_t>(m_indices.size());
    v.version = fb.version;
    v.indexVersion = fb.indexVersion;
    v.lo = m_lo;
    v.hi = m_hi;
    v.color = m_color;
    return v;
}

void DynamicMeshRenderer::ensureUploaded(uint32_t f) {
    FrameBuffers& fb = m_frames[f];
    if (fb.version == m_version || m_indices.empty()) return;
    // The buffers are also what classic ray tracing traces, by address (with ray query or without, ENG-F86).
    // The GL tier has no rays: plain buffers there.
    auto create = [this](rhi::BufferDesc desc) {
        desc.usage |= rhi::kRayInput;
        return m_app.gpu().createBuffer(desc);
    };
    // Room to grow, and all of it defined: rays may read a whole buffer (rayView's capacities).
    if (fb.vCap < m_vertices.size()) {
        fb.vCap = m_vertices.size() * 3 / 2 + 64;
        fb.vertices = create({ fb.vCap * sizeof(Vertex), rhi::kVertexBuffer, rhi::Memory::Upload });
        const std::vector<Vertex> zero(fb.vCap - m_vertices.size(), Vertex{});
        fb.vertices->upload(zero.data(), zero.size() * sizeof(Vertex), m_vertices.size() * sizeof(Vertex));
    }
    if (fb.iCap < m_indices.size()) {
        fb.iCap = m_indices.size() * 3 / 2 + 192;
        fb.indices = create({ fb.iCap * sizeof(uint32_t), rhi::kIndexBuffer, rhi::Memory::Upload });
        fb.iUsed = fb.iCap;
    }
    fb.vertices->upload(m_vertices.data(), m_vertices.size() * sizeof(Vertex));
    fb.indices->upload(m_indices.data(), m_indices.size() * sizeof(uint32_t));
    if (fb.iUsed > m_indices.size()) {
        // A smaller mesh than before: its old triangles past the end become empty ones.
        const std::vector<uint32_t> zero(fb.iUsed - m_indices.size(), 0u);
        fb.indices->upload(zero.data(), zero.size() * sizeof(uint32_t), m_indices.size() * sizeof(uint32_t));
    }
    fb.iUsed = m_indices.size();
    fb.version = m_version;
    fb.indexVersion = m_indexVersion;
}

Pipeline& DynamicMeshRenderer::culledPipeline(bool textured, int mode) {
    auto& slot = m_culledPipelines[textured ? 1 : 0][mode == 2 ? 1 : 0];
    if (!slot) {
        Application& app = m_app;
        static const char* const kNames[2][2] = { { "mesh cull back", "mesh cull front" }, { "mesh textured cull back", "mesh textured cull front" } };
        slot = sharedPipeline(app, app.scenePass(), kNames[textured ? 1 : 0][mode == 2 ? 1 : 0], [&app, textured, mode] {
            PipelineConfig config;
            config.cullMode = mode == 2 ? rhi::CullMode::Front : rhi::CullMode::Back;
            config.frontFace = rhi::FrontFace::CounterClockwise; // like the translucent pipelines' closed meshes
            config.fullRateShading = true;
            config.pushConstantRange = { rhi::kVertex, 0, sizeof(MeshPush) };
            config.bindGroupLayouts = { &app.lightingLayout(), &app.shadowMapLayout(), &app.materialTextureLayout() };
            return std::make_shared<Pipeline>(app.gpu(), app.scenePass(), "shaders/cube.vert.spv",
                                              tierShader(app.glTier(), textured ? "shaders/cube.frag.spv" : "shaders/glow.frag.spv"), config);
        });
    }
    return *slot;
}

struct DynamicMeshRenderer::Lightmask {
    Application* app = nullptr;
    std::unique_ptr<Texture> texture;
    rhi::BindGroup group{};
    ~Lightmask() {
        if (app && group.handle) app->gpu().releaseBindGroup(group);
    }
};

bool DynamicMeshRenderer::setLightmap(const std::string& maskFile) {
    std::shared_ptr<Lightmask> mask;
    if (!maskFile.empty()) {
        // One per file and time it was written, for every mesh of the application: a new bake (a newer file) loads anew,
        // the meshes still on the old one keep it until they move over.
        static std::mutex lock;
        static std::map<std::tuple<Application*, std::string, int64_t>, std::weak_ptr<Lightmask>> cache;
        std::error_code ec;
        const auto written = std::filesystem::last_write_time(maskFile, ec);
        const int64_t stamp = ec ? 0 : static_cast<int64_t>(written.time_since_epoch().count());
        const std::lock_guard<std::mutex> hold(lock);
        std::weak_ptr<Lightmask>& slot = cache[{ &m_app, maskFile, stamp }];
        mask = slot.lock();
        if (!mask) {
            mask = std::make_shared<Lightmask>();
            try {
                // Data, not colour: the mask holds shares (khy::writeLightmaskPng).
                mask->texture = std::make_unique<Texture>(m_app.gpu(), maskFile, Texture::LinearData{});
                mask->group = m_app.gpu().createBindGroup(m_app.materialTextureLayout());
                mask->app = &m_app;
                if (mask->group.handle) {
                    const rhi::BindingWrite write{ .binding = 0, .texture = mask->texture->ref() };
                    m_app.gpu().writeBindGroup(mask->group, m_app.materialTextureLayout(), { &write, 1 });
                }
            } catch (const std::exception& e) {
                log::get("Lightmap")->warn("lightmap '{}' failed to load ({})", maskFile, e.what());
                mask.reset();
            }
            if (mask && !mask->group.handle) mask.reset();
            if (mask) slot = mask;
        }
    }
    // Frames in flight may still draw with the old one: it goes once they are done.
    if (m_lightmask && m_lightmask != mask) m_app.retire(std::shared_ptr<void>(m_lightmask));
    m_lightmask = mask;
    m_lightmapFile = mask ? maskFile : std::string();
    return mask || maskFile.empty();
}

void DynamicMeshRenderer::draw(const RenderContext& ctx, const glm::mat4& model, float metallic, float roughness) {
    if (m_indices.empty()) return;
    noteDraw("lit", model);
    if (m_hidden) return; // the editor's eye (setHidden): still listed where it was, not drawn
    if (m_lightmask) {
        if (!m_lightmapPipeline) {
            Application& app = m_app;
            m_lightmapPipeline = sharedPipeline(app, app.scenePass(), "mesh lightmapped", [&app] {
                PipelineConfig config;
                config.cullMode = rhi::CullMode::None;
                config.fullRateShading = true; // lightmapped.frag cuts walls the see-through hides
                config.pushConstantRange = { rhi::kVertex, 0, sizeof(MeshPush) };
                config.bindGroupLayouts = { &app.lightingLayout(), &app.shadowMapLayout(), &app.materialTextureLayout() };
                return std::make_shared<Pipeline>(app.gpu(), app.scenePass(), "shaders/cube.vert.spv", tierShader(app.glTier(), "shaders/lightmapped.frag.spv"), config);
            });
        }
        bindAndDraw(ctx, *m_lightmapPipeline, model, metallic, roughness);
        if (m_app.recordingRays() && ctx.viewIndex == 0 && !m_pieceDraws) m_app.recordRayDraw(this, model);
        return;
    }
    if (m_texture.handle && !m_texturedPipeline) { // glow.frag reads uv.x as glow: a picture is drawn with cube.frag
        Application& app = m_app;
        m_texturedPipeline = sharedPipeline(app, app.scenePass(), "mesh textured", [&app] {
            PipelineConfig config;
            config.cullMode = rhi::CullMode::None;
            config.fullRateShading = true; // cube.frag cuts walls the see-through hides
            config.pushConstantRange = { rhi::kVertex, 0, sizeof(MeshPush) };
            config.bindGroupLayouts = { &app.lightingLayout(), &app.shadowMapLayout(), &app.materialTextureLayout() };
            return std::make_shared<Pipeline>(app.gpu(), app.scenePass(), "shaders/cube.vert.spv", tierShader(app.glTier(), "shaders/cube.frag.spv"), config);
        });
    }
    Pipeline& pipeline = (m_faceCull == 1 || m_faceCull == 2) ? culledPipeline(m_texture.handle != 0, m_faceCull)
                         : m_texture.handle                     ? *m_texturedPipeline
                                                                : *m_pipeline;
    bindAndDraw(ctx, pipeline, model, metallic, roughness);
    if (m_app.recordingRays() && ctx.viewIndex == 0 && !m_pieceDraws) m_app.recordRayDraw(this, model);
}

void DynamicMeshRenderer::drawTranslucent(const RenderContext& ctx, const glm::mat4& model, float roughness, float ior) {
    if (m_indices.empty()) return;
    noteDraw("see-through", model);
    if (m_hidden) return; // the editor's eye (setHidden): still listed where it was, not drawn
    if (!m_absorbPipeline) {
        // Front faces only (CCW seen from outside, like every closed mesh
        // here), depth tested against the opaque scene but not written,
        // so it never hides what's behind it from itself.
        Application& app = m_app;
        auto config = [&app](rhi::BlendFactor src, rhi::BlendFactor dst) {
            PipelineConfig c;
            c.cullMode = rhi::CullMode::Back;
            c.frontFace = rhi::FrontFace::CounterClockwise;
            c.depthWriteEnable = false;
            c.blendEnable = true;
            c.customColorBlend = true;
            c.pushConstantRange = { rhi::kVertex, 0, sizeof(MeshPush) };
            c.bindGroupLayouts = { &app.lightingLayout(), &app.shadowMapLayout(), &app.materialTextureLayout() };
            c.srcColorBlendFactor = src;
            c.dstColorBlendFactor = dst;
            return c;
        };
        m_absorbPipeline = sharedPipeline(app, app.scenePass(), "mesh absorb", [&] {
            // behind *= transmittance
            return std::make_shared<Pipeline>(app.gpu(), app.scenePass(), "shaders/cube.vert.spv",
                                              tierShader(app.glTier(), "shaders/translucent_absorb.frag.spv"),
                                              config(rhi::BlendFactor::Zero, rhi::BlendFactor::SrcColor));
        });
        m_lightPipeline = sharedPipeline(app, app.scenePass(), "mesh light", [&] {
            // behind += light from the surface
            return std::make_shared<Pipeline>(app.gpu(), app.scenePass(), "shaders/cube.vert.spv",
                                              tierShader(app.glTier(), "shaders/translucent_light.frag.spv"),
                                              config(rhi::BlendFactor::One, rhi::BlendFactor::One));
        });
        // Refraction reads the scene behind (Vulkan's frame only: the GL tier has none).
        if (!app.glTier()) m_refractPipeline = sharedPipeline(app, app.scenePass(), "mesh refract", [&] {
            // behind = the scene where the refracted ray leads x transmittance
            return std::make_shared<Pipeline>(app.gpu(), app.scenePass(), "shaders/cube.vert.spv", "shaders/translucent_refract.frag.spv",
                                              config(rhi::BlendFactor::One, rhi::BlendFactor::Zero));
        });
    }
    if (ctx.refractionRays && !m_refractRaysPipeline) {
        Application& app = m_app;
        m_refractRaysPipeline = sharedPipeline(app, app.scenePass(), "mesh refract rays", [&app] {
            PipelineConfig c;
            c.cullMode = rhi::CullMode::Back;
            c.frontFace = rhi::FrontFace::CounterClockwise;
            c.depthWriteEnable = false;
            c.blendEnable = true;
            c.customColorBlend = true;
            c.pushConstantRange = { rhi::kVertex, 0, sizeof(MeshPush) };
            c.bindGroupLayouts = { &app.lightingLayout(), &app.shadowMapLayout(), &app.materialTextureLayout(), &app.refractionRayLayout() };
            c.srcColorBlendFactor = rhi::BlendFactor::One;
            c.dstColorBlendFactor = rhi::BlendFactor::Zero;
            return std::make_shared<Pipeline>(app.gpu(), app.scenePass(), "shaders/cube.vert.spv",
                                              "shaders/translucent_refract_rays.frag.spv", c);
        });
    }
    // The refracting pass gets the index of refraction where the others get metallic. A negative
    // one is drawGlass's thin pane (translucent.glsl translucentThin): straight through, no body.
    const bool thin = ior < 0.0f;
    if (ctx.refractionRays) bindAndDraw(ctx, *m_refractRaysPipeline, model, ior, roughness, ctx.refractionRays);
    else if (ctx.refraction) bindAndDraw(ctx, *m_refractPipeline, model, ior, roughness);
    else bindAndDraw(ctx, *m_absorbPipeline, model, thin ? -1.0f : 0.0f, roughness);
    bindAndDraw(ctx, *m_lightPipeline, model, thin ? -1.0f : 0.0f, roughness);
}

void DynamicMeshRenderer::prepareSeeThroughFade() {
    if (!m_fadePipeline) {
        Application& app = m_app;
        m_fadePipeline = sharedPipeline(app, app.scenePass(), "mesh see-through fade", [&app] {
            PipelineConfig c;
            c.cullMode = rhi::CullMode::Back;
            c.frontFace = rhi::FrontFace::CounterClockwise;
            c.depthWriteEnable = false;     // what is behind stays what the depth says
            c.blendEnable = true;           // colour = this * cover + behind * (1 - cover)
            c.alphaWriteEnable = false;     // the scene's alpha is its reflection mark: left as it was
            c.pushConstantRange = { rhi::kVertex, 0, sizeof(MeshPush) };
            c.bindGroupLayouts = { &app.lightingLayout(), &app.shadowMapLayout(), &app.materialTextureLayout() };
            return std::make_shared<Pipeline>(app.gpu(), app.scenePass(), "shaders/cube.vert.spv",
                                              tierShader(app.glTier(), "shaders/see_through_fade.frag.spv"), c);
        });
    }
    // The nearest faded surface's depth first, then only that surface blended (as ModelModule's see-through copies): with
    // colour alone every face behind it showed through as well, a wall's ends, its pieces' seams and a second wall
    // behind it, the dark upright streaks on the PC (CB n109, G388).
    if (!m_fadeDepthPipeline) {
        Application& app = m_app;
        m_fadeDepthPipeline = sharedPipeline(app, app.scenePass(), "mesh see-through fade depth", [&app] {
            PipelineConfig c;
            c.cullMode = rhi::CullMode::Back;
            c.frontFace = rhi::FrontFace::CounterClockwise;
            c.colorWriteEnable = false; // depth only
            c.pushConstantRange = { rhi::kVertex, 0, sizeof(MeshPush) };
            c.bindGroupLayouts = { &app.lightingLayout(), &app.shadowMapLayout(), &app.materialTextureLayout() };
            return std::make_shared<Pipeline>(app.gpu(), app.scenePass(), "shaders/cube.vert.spv",
                                              tierShader(app.glTier(), "shaders/see_through_fade.frag.spv"), c);
        });
    }
}

void DynamicMeshRenderer::drawSeeThroughFade(const RenderContext& ctx, const glm::mat4& model, float metallic, float roughness) {
    if (m_indices.empty()) return;
    noteDraw("see-through fade", model);
    if (m_hidden) return; // the editor's eye (setHidden): still listed where it was, not drawn
    prepareSeeThroughFade();
    // KHY_SEE_THROUGH_DEPTH=0 (developer builds): colour only, as before (the before of a proof film).
    static const bool depthFirst = [] { const char* v = dev::env("KHY_SEE_THROUGH_DEPTH"); return !(v && *v == '0'); }();
    if (depthFirst) bindAndDraw(ctx, *m_fadeDepthPipeline, model, metallic, roughness);
    bindAndDraw(ctx, *m_fadePipeline, model, metallic, roughness);
}

void DynamicMeshRenderer::drawGlass(const RenderContext& ctx, const glm::mat4& model, float roughness) { drawTranslucent(ctx, model, roughness, -1.0f); }

void DynamicMeshRenderer::drawCloth(const RenderContext& ctx, const Fabric& fabric, const glm::mat4& model) {
    if (m_indices.empty()) return;
    noteDraw("cloth", model);
    if (m_hidden) return; // the editor's eye (setHidden): still listed where it was, not drawn
    if (!m_clothPipeline) {
        Application& app = m_app;
        m_clothPipeline = sharedPipeline(app, app.scenePass(), "mesh cloth", [&app] {
            PipelineConfig c;
            c.cullMode = rhi::CullMode::None; // both sides of a sheet are seen
            c.pushConstantRange = { rhi::kVertex | rhi::kFragment, 0, sizeof(ClothPush) };
            c.bindGroupLayouts = { &app.lightingLayout(), &app.shadowMapLayout(), &app.materialTextureLayout() };
            return std::make_shared<Pipeline>(app.gpu(), app.scenePass(), "shaders/cube.vert.spv", tierShader(app.glTier(), "shaders/cloth.frag.spv"), c);
        });
    }
    ensureUploaded(ctx.frameIndex);
    FrameBuffers& fb = m_frames[ctx.frameIndex];
    m_clothPipeline->bind(*ctx.list);
    const rhi::BindGroup sets[] = { ctx.lightingGroup, ctx.shadowMapGroup, ctx.defaultMaterialGroup };
    ctx.list->bindGroups(*m_clothPipeline, 0, std::span<const rhi::BindGroup>(sets, 3));
    ClothPush pc{ model, 0.0f, fabric.roughness, 0.0f, 0.0f, glm::vec4(fabric.sheenColor, fabric.sheen),
                  glm::vec4(float(fabric.weave), fabric.weaveScale, fabric.fuzz, fabric.specular) };
    ctx.list->pushConstants(*m_clothPipeline, rhi::kVertex | rhi::kFragment, 0, sizeof(pc), &pc);
    ctx.list->bindVertexBuffer(0, fb.vertices->ref(), 0);
    ctx.list->bindIndexBuffer(fb.indices->ref(), 0, rhi::IndexType::U32);
    ctx.list->drawIndexed(static_cast<uint32_t>(m_indices.size()), 1, 0, 0, 0);
    if (m_app.recordingRays() && ctx.viewIndex == 0) m_app.recordRayDraw(this, model);
}

void DynamicMeshRenderer::drawWith(const RenderContext& ctx, Pipeline& pipeline, rhi::BindGroup materialSet, const void* push, uint32_t pushSize,
                                   uint32_t stages) {
    if (m_indices.empty() || m_hidden) return;
    noteDraw("own material", glm::mat4(1.0f));
    ensureUploaded(ctx.frameIndex);
    FrameBuffers& fb = m_frames[ctx.frameIndex];
    pipeline.bind(*ctx.list);
    const rhi::BindGroup sets[] = { ctx.lightingGroup, ctx.shadowMapGroup, materialSet };
    ctx.list->bindGroups(pipeline, 0, std::span<const rhi::BindGroup>(sets, 3));
    if (push && pushSize) ctx.list->pushConstants(pipeline, stages, 0, pushSize, push);
    ctx.list->bindVertexBuffer(0, fb.vertices->ref(), 0);
    ctx.list->bindIndexBuffer(fb.indices->ref(), 0, rhi::IndexType::U32);
    ctx.list->drawIndexed(static_cast<uint32_t>(m_indices.size()), 1, 0, 0, 0);
    if (m_app.recordingRays() && ctx.viewIndex == 0) m_app.recordRayDraw(this, glm::mat4(1.0f));
}

void DynamicMeshRenderer::bindAndDraw(const RenderContext& ctx, Pipeline& pipeline, const glm::mat4& model, float metallic, float roughness,
                                      rhi::BindGroup raySet) {
    ensureUploaded(ctx.frameIndex);
    FrameBuffers& fb = m_frames[ctx.frameIndex];
    pipeline.bind(*ctx.list);
    // Set 2: the mask for the lightmapped pipeline (setLightmap), else the picture (setTexture) or plain white.
    const rhi::BindGroup surface = m_lightmask && &pipeline == m_lightmapPipeline.get() ? m_lightmask->group
                                 : m_texture.handle                                  ? m_texture
                                                                                     : ctx.defaultMaterialGroup;
    const rhi::BindGroup sets[] = { ctx.lightingGroup, ctx.shadowMapGroup, surface };
    ctx.list->bindGroups(pipeline, 0, std::span<const rhi::BindGroup>(sets, 3));
    if (raySet.handle) ctx.list->bindGroups(pipeline, 3, std::span<const rhi::BindGroup>(&raySet, 1));
    ctx.list->bindVertexBuffer(0, fb.vertices->ref(), 0);
    ctx.list->bindIndexBuffer(fb.indices->ref(), 0, rhi::IndexType::U32);
    if (m_pieceDraws) { // G472: each piece with its own matrix
        for (const PieceDraw& p : *m_pieceDraws) {
            MeshPush pc{ model * p.model, metallic, roughness };
            ctx.list->pushConstants(pipeline, rhi::kVertex, 0, sizeof(pc), &pc);
            ctx.list->drawIndexed(p.indexCount, 1, p.firstIndex, 0, 0);
        }
        return;
    }
    MeshPush pc{ model, metallic, roughness };
    ctx.list->pushConstants(pipeline, rhi::kVertex, 0, sizeof(pc), &pc);
    ctx.list->drawIndexed(static_cast<uint32_t>(m_indices.size()), 1, 0, 0, 0);
}

void DynamicMeshRenderer::drawShadow(const ShadowRenderContext& ctx, const glm::mat4& model) {
    if (m_indices.empty() || m_hidden) return;
    const ShadowSplit split(m_app, ctx, "mesh");
    ensureUploaded(ctx.frameIndex);
    FrameBuffers& fb = m_frames[ctx.frameIndex];
    m_shadowPipeline->bind(*ctx.list);
    ctx.list->bindVertexBuffer(0, fb.vertices->ref(), 0);
    ctx.list->bindIndexBuffer(fb.indices->ref(), 0, rhi::IndexType::U32);
    if (m_pieceDraws) { // G472: each piece with its own matrix
        for (const PieceDraw& p : *m_pieceDraws) {
            ShadowPush pc{ ctx.lightViewProj, model * p.model };
            ctx.list->pushConstants(*m_shadowPipeline, rhi::kVertex, 0, sizeof(pc), &pc);
            ctx.list->drawIndexed(p.indexCount, 1, p.firstIndex, 0, 0);
        }
        return;
    }
    ShadowPush pc{ ctx.lightViewProj, model };
    ctx.list->pushConstants(*m_shadowPipeline, rhi::kVertex, 0, sizeof(pc), &pc);
    ctx.list->drawIndexed(static_cast<uint32_t>(m_indices.size()), 1, 0, 0, 0);
}

} // namespace khy
