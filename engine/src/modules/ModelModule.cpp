#include "khy/modules/ModelModule.h"
#include "khy/LightmapPlaces.h"
#include "ModelModuleParts.h"
#include "khy/FootFloor.h"
#include "khy/TextureStreaming.h"
#include "khy/Parse.h"
#include "khy/AnimCompress.h"
#include "khy/AnimEdits.h"
#include "khy/AnimPlayer.h"
#include "khy/Platform.h"

#include "khy/DevTools.h"
#include "khy/EditorWatch.h"
#include "khy/Impostor.h"
#include "khy/JobBatch.h"
#include "khy/LiveWatch.h"
#include "khy/LodChain.h"
#include "khy/ModelCache.h"
#include "khy/ModelPrefetch.h"
#include "khy/EngineSettings.h"
#include "khy/Morph.h"
#include "khy/modules/SettingsModule.h"
#include "khy/DrawOrder.h"

#include "ShaderFile.h"
#include "khy/Application.h"
#include "khy/GpuSkin.h"
#include "khy/InteriorColor.h"
#include "khy/MeshLod.h"
#include "khy/Occlusion.h"
#include "khy/Log.h"
#include "khy/Picking.h"
#include "khy/Profiler.h"
#include "khy/BoneCut.h"

#include <glm/gtc/matrix_transform.hpp>

#include <algorithm>
#include <array>
#include <cstring>
#include <limits>
#include <unordered_map>
#include <unordered_set>
#include <atomic>
#include <cmath>
#include <cstdlib>
#include <cstdio>
#include <condition_variable>
#include <functional>
#include <map>
#include <mutex>
#include <optional>
#include <stdexcept>
#include <thread>
#include <tuple>
#include <string>
#include <chrono>
#include <iterator>
#include <utility>
#include <filesystem>
#include <memory>
#include <system_error>
#include <vector>

namespace khy {

// The least share of its triangles a cut-out leaf part keeps in any level of detail (G109). 0.7 halved the frame rate on far
// birches and looked no different from 0.35 at 20 to 320 m once the far mips kept their alpha.
constexpr float kLeafLodMinRatio = 0.35f;
// G109: the share of triangles a cut-out leaf part keeps at every level. KHY_LEAF_LOD_FLOOR=<0..1> tries another (0: leaves simplify
// like any part), for comparing the cost of far crowns: since the far mips keep their alpha (b0167cc80) every leaf card of a far
// crown passes the alpha test and is shaded, so the floor's triangles now cost fragment work too.
float leafLodMinRatio() {
    static const float ratio = [] {
        const char* env = dev::env("KHY_LEAF_LOD_FLOOR");
        return env && *env ? std::clamp(khy::toFloat(env, kLeafLodMinRatio), 0.0f, 1.0f) : kLeafLodMinRatio;
    }();
    return ratio;
}


namespace {

// An error's message, for the logs of optional pipelines that could not be made.
std::string what(const std::exception_ptr& e) {
    try {
        std::rethrow_exception(e);
    } catch (const std::exception& x) {
        return x.what();
    } catch (...) {
        return "unknown error";
    }
}

// The vertex colour slot carries the *overlay position*: where the vertex
// sits in the object's own rest shape (model space). model.vert projects
// the grid overlay from it, so the grid sticks to the object when it's
// moved, rotated or broken, instead of sliding through it as the old
// world-space projection did. The colour itself is a push constant.
Vertex toVertex(const ModelVertex& v) {
    return Vertex{ v.position, v.position, v.normal, v.uv };
}

// Uniform scale of a transform (Synty FBX imports carry 0.01-style scales).
float instanceScale(const glm::mat4& t) {
    return (glm::length(glm::vec3(t[0])) + glm::length(glm::vec3(t[1])) + glm::length(glm::vec3(t[2]))) / 3.0f;
}
} // namespace

// A few threads that wait for a batch of independent jobs (one skinned
// instance each) and run them alongside the calling thread.
class SkinWorkers {
public:
    explicit SkinWorkers(int threads) {
        for (int i = 0; i < threads; ++i) m_threads.emplace_back([this] { loop(); });
    }
    ~SkinWorkers() {
        {
            std::lock_guard<std::mutex> lock(m_mutex);
            m_quit = true;
        }
        m_wake.notify_all();
        for (std::thread& t : m_threads) t.join();
    }
    size_t threads() const { return m_threads.size(); }
    // fn(0 .. count-1), spread over the workers and this thread; returns
    // when all are done.
    void run(size_t count, const std::function<void(size_t)>& fn) {
        {
            std::lock_guard<std::mutex> lock(m_mutex);
            m_fn = &fn;
            m_count = count;
            m_next.store(0);
            m_busy = m_threads.size();
            ++m_generation;
        }
        m_wake.notify_all();
        work();
        std::unique_lock<std::mutex> lock(m_mutex);
        m_done.wait(lock, [this] { return m_busy == 0; });
        m_fn = nullptr;
    }

private:
    void work() {
        for (size_t i = m_next.fetch_add(1); i < m_count; i = m_next.fetch_add(1)) (*m_fn)(i);
    }
    void loop() {
        uint64_t seen = 0;
        for (;;) {
            {
                std::unique_lock<std::mutex> lock(m_mutex);
                m_wake.wait(lock, [&] { return m_quit || m_generation != seen; });
                if (m_quit) return;
                seen = m_generation;
            }
            work();
            {
                std::lock_guard<std::mutex> lock(m_mutex);
                --m_busy;
            }
            m_done.notify_one();
        }
    }

    std::vector<std::thread> m_threads;
    std::mutex m_mutex;
    std::condition_variable m_wake, m_done;
    const std::function<void(size_t)>* m_fn = nullptr;
    size_t m_count = 0;
    std::atomic<size_t> m_next{ 0 };
    size_t m_busy = 0;
    uint64_t m_generation = 0;
    bool m_quit = false;
};

ModelModule::GpuSkinState::~GpuSkinState() {
    if (gpu)
        for (const rhi::BindGroup g : groups) gpu->releaseBindGroup(g);
}

ModelModule::ModelModule() = default;
ModelModule::~ModelModule() = default;

void ModelModule::init(Application& app) {
    m_app = &app;
    // Automatic levels of detail: the model-wide switch sizes (khy/LodChain.h) and the developer's off switch.
    if (const char* lod = dev::env("KHY_LOD"); lod && std::string(lod) == "0") m_autoLod = false;
    // KHY_LOD_FACETED=0: flat-shaded parts keep their full mesh again (task 194's levels), for comparisons (task 194b).
    if (const char* faceted = dev::env("KHY_LOD_FACETED"); faceted && std::string(faceted) == "0") m_lodSettings.faceted = false;
    if (auto* settings = app.getModule<SettingsModule>()) onSettingsChanged(settings->settings()); // it may have applied before this module existed
    {
        float last = 1.0f;
        const size_t slots = std::min(m_lodSettings.ratios.size(), m_lodSettings.errors.size());
        for (size_t k = 0; k < slots; ++k) {
            last = std::min(last * 0.9f, m_lodSettings.pixelTolerance / (std::max(m_lodSettings.errors[k], 1e-4f) * m_lodSettings.referenceHeight));
            m_lodSwitch.push_back(last);
        }
    }
    // The GL tier (Application::glTier): no motion vectors, streaming, GPU skinning or GPU culling.
    const bool gl = app.glTier();
    if (!gl) {
        app.renderer().setObjectMotionWriter([this](const Renderer::ObjectMotionPass& pass) { recordMotionVectors(pass); });
    }
    // ENG-G03: set 2 = albedo, normal, roughness and metallic maps (model.frag); 4: the emissive map.
    rhi::BindingLayout bindings[5];
    for (uint32_t i = 0; i < 5; ++i) bindings[i] = { i, rhi::BindingType::Texture, rhi::kFragment };
    m_surfaceLayout = app.gpu().createBindGroupLayout(bindings);
    const uint8_t flat[4] = { 128, 128, 255, 0 };
    if (gl) m_flatNormalGl = app.gpu().createTexture({ 1, 1, 1, rhi::TextureFormat::RGBA8, rhi::Wrap::Repeat, false, false }, flat);
    else m_flatNormal = std::make_unique<Texture>(app.gpu(), flat, 1, 1, Texture::LinearData{});
    m_defaultSurface = surfaceSetFor("", "", "", "");
    if (!gl) {
        // ENG-F61: streamed textures that change bring new sets.
        app.textureStreamer().onReplaced.push_back([this](TextureStreamer::Id id) { textureReplaced(id); });
        m_streamListener = app.textureStreamer().onReplaced.size();
    }
    {
        // Skinning threads: the governor's worker budget (which counts this
        // thread), never more than the machine has.
        const int hw = static_cast<int>(std::max(1u, platform::usableCpuCount()));
        const int extra = std::min(app.resourceBudget().workerThreads, hw) - 1;
        if (extra > 0) m_skinWorkers = std::make_unique<SkinWorkers>(std::min(extra, 15));
    }
    if (const char* minTexels = std::getenv("KHY_SHADOW_MIN_TEXELS")) // PF6, A/B runs: 0 = every caster in every cascade
        m_shadowMinTexels = std::max(0.0f, static_cast<float>(std::atof(minTexels)));
    {
        // ENG-G08: skinning on the GPU (engine/shaders/skin.comp) unless
        // KHY_CPU_SKINNING=1 (the CPU path, for comparisons).
        const char* cpuSkinning = std::getenv("KHY_CPU_SKINNING");
        // On only once the pipeline exists: other modules still load models
        // through a module whose init() threw, and must get the CPU path.
        const bool gpuSkinning = !gl && !(cpuSkinning && std::string(cpuSkinning) == "1");
        if (gpuSkinning) createSkinPipeline();
        m_gpuSkinning = gpuSkinning;
    }

    // G376: the graphics pipelines below are independent, and a cold driver cache compiles each for a while
    // (PC: 416 ms for the first start of a new build). They are made side by side on a few threads while the rest
    // of init runs; KHY_PIPELINE_THREADS=1 makes them one by one on this thread (the old way, for comparisons).
    // The GL tier keeps one thread: its context belongs to this one.
    rhi::Device& gpu = app.gpu();
    const rhi::RenderPassRef scenePass = app.scenePass(), shadowPass = app.shadowPass();
    enum PipelineGroup { kRequired = 0, kFadeGroup = 1, kPrepassGroup = 2, kCutoutGroup = 3 };
    JobBatch pipelines;
    auto make = [&](int group, std::unique_ptr<Pipeline>& out, rhi::RenderPassRef pass, std::string vert, std::string frag, PipelineConfig c) {
        pipelines.add(group, [&gpu, &out, pass, movedVert = std::move(vert), movedFrag = std::move(frag), movedC = std::move(c)] {
            out = std::make_unique<Pipeline>(gpu, pass, movedVert, movedFrag, movedC);
        });
    };

    PipelineConfig config;
    config.fullRateShading = true; // every model shader here cuts out, fades or sees through (all copies of it inherit this)
    config.cullMode = rhi::CullMode::Back;
    // ModelAsset outputs counter-clockwise front faces (glTF/OpenGL
    // convention). The projection flips Y (proj[1][1] *= -1), but Vulkan
    // also measures winding in framebuffer space, whose Y points down —
    // the two flips cancel, so front faces stay counter-clockwise. This
    // said CLOCKWISE until BUG-040: every model was drawn inside-out
    // (outer faces culled, the inside of the far faces visible).
    config.frontFace = rhi::FrontFace::CounterClockwise;
    config.pushConstantRange = { rhi::kVertex | rhi::kFragment, 0, sizeof(PushConstants) };
    // Set 2 = the material's maps (surfaceSetFor), set 3 = world overlay texture.
    config.bindGroupLayouts = { &app.lightingLayout(), &app.shadowMapLayout(), m_surfaceLayout.get(), &app.materialTextureLayout() };
    // ENG-F61: with texture streaming the fragment shader also says which resolution it wanted.
    // The GL tier: model.frag's variant without storage buffers or compute-made images.
    const char* modelFrag = gl ? "shaders/model.gl.frag.spv"
                               : app.textureStreamer().supported() ? "shaders/model_feedback.frag.spv" : "shaders/model.frag.spv";
    make(kRequired, m_pipeline, scenePass, "shaders/model.vert.spv", modelFrag, config);

    // See-through copies (G131): blended at their opacity after everything opaque, never a share of pixels. Optional:
    // a game whose shader list predates model_fade.frag keeps the old share.
    {
        const char* fadeFrag = gl ? "shaders/model_fade.gl.frag.spv" : "shaders/model_fade.frag.spv";
        PipelineConfig depth = config;
        depth.colorWriteEnable = false; // the nearest surface of the copy only: its own back and inner parts stay hidden
        make(kFadeGroup, m_fadeDepthPipeline, scenePass, "shaders/model.vert.spv", fadeFrag, depth);
        PipelineConfig blend = config;
        blend.depthWriteEnable = false; // over its own depth (less or equal), so only that surface is blended
        blend.blendEnable = true;       // colour = this * opacity + behind * (1 - opacity)
        blend.alphaWriteEnable = false; // the scene's alpha is its reflection mark: left as it was
        make(kFadeGroup, m_fadePipeline, scenePass, "shaders/model.vert.spv", fadeFrag, blend);
    }

    // Skeleton overlay: same shader, drawn on top of everything.
    config.cullMode = rhi::CullMode::None;
    config.depthTestEnable = false;
    config.depthWriteEnable = false;
    make(kRequired, m_bonePipeline, scenePass, "shaders/model.vert.spv", gl ? "shaders/model.gl.frag.spv" : "shaders/model.frag.spv", config);

    PipelineConfig shadowConfig = ShadowMap::casterConfig();
    shadowConfig.pushConstantRange = { rhi::kVertex, 0, sizeof(ShadowPushConstants) };
    make(kRequired, m_shadowPipeline, shadowPass, "shaders/shadow.vert.spv", "shaders/shadow.frag.spv", shadowConfig);

    // Instanced variants (docs/OPTIMIZATION.md #25): khy::Vertex at binding 0,
    // InstanceGpu (model matrix, tint, fade range) per instance at binding 1; GPU culling writes the same records.
    {
        auto binding0 = Vertex::bindingDescription();
        auto attrs0 = Vertex::attributeDescriptions();
        const rhi::VertexBinding binding1{ 1, sizeof(InstanceGpu), true };
        std::vector<rhi::VertexAttribute> attrs(attrs0.begin(), attrs0.end());
        for (uint32_t c = 0; c < 4; ++c) attrs.push_back({ 8 + c, 1, rhi::VertexFormat::Float4, static_cast<uint32_t>(sizeof(glm::vec4) * c) });
        attrs.push_back({ 12, 1, rhi::VertexFormat::Float4, static_cast<uint32_t>(offsetof(InstanceGpu, tint)) });
        attrs.push_back({ 13, 1, rhi::VertexFormat::Float4, static_cast<uint32_t>(offsetof(InstanceGpu, keep)) });
        PipelineConfig inst;
        inst.fullRateShading = true; // as config
        inst.cullMode = rhi::CullMode::Back;
        inst.frontFace = rhi::FrontFace::CounterClockwise;
        inst.customVertexBindings = { binding0, binding1 };
        inst.customVertexAttributes = attrs;
        inst.pushConstantRange = config.pushConstantRange;
        inst.bindGroupLayouts = { &app.lightingLayout(), &app.shadowMapLayout(), m_surfaceLayout.get(), &app.materialTextureLayout() };
        make(kRequired, m_instancedPipeline, scenePass, "shaders/model_instanced.vert.spv", modelFrag, inst);
        // Task 148c: the depth prepass and the shaded pass after it (depth already laid: no writes). Optional, as
        // the cut-out casters below: a game whose shader list predates them draws without a prepass.
        if (const char* v = dev::env("KHY_DEPTH_PREPASS"); v && *v) m_depthPrepass = std::string(v) != "0";
        if (const char* v = dev::env("KHY_POINT_SHADOW_CULL"); v && *v) m_pointCull = std::string(v) != "0";
        // Not on the GL tier: depth_prepass.frag narrows the sample mask, which GL 3.3 has no way to do, so there the
        // copies are shaded without a prepass.
        if (!gl) {
            PipelineConfig pre = inst;
            pre.colorWriteEnable = false;
            make(kPrepassGroup, m_prepassPipeline, scenePass, "shaders/depth_prepass_instanced.vert.spv", "shaders/depth_prepass.frag.spv", pre);
            PipelineConfig after = inst;
            after.depthWriteEnable = false;
            make(kPrepassGroup, m_instancedAfterPrepassPipeline, scenePass, "shaders/model_instanced.vert.spv", modelFrag, after);
        }
        PipelineConfig instShadow = shadowConfig;
        instShadow.customVertexBindings = inst.customVertexBindings;
        // Shadows don't cross-fade: the shadow shader reads no fade range (location 13).
        instShadow.customVertexAttributes.assign(attrs.begin(), attrs.end() - 1);
        make(kRequired, m_instancedShadowPipeline, shadowPass, "shaders/shadow_instanced.vert.spv", "shaders/shadow.frag.spv", instShadow);
        // PF7: the occluders' depth (the camera's view, drawn into a depth target made for the shadow pass): the
        // casters' shaders with the camera pass's back-face culling. A face the camera pass culls must not hide
        // what is behind it; a two-sided caster would (an inner wall seen from behind, outside its house).
        PipelineConfig occluders = instShadow;
        occluders.cullMode = rhi::CullMode::Back;
        occluders.frontFace = rhi::FrontFace::CounterClockwise;
        make(kRequired, m_occluderPipeline, shadowPass, "shaders/shadow_instanced.vert.spv", "shaders/shadow.frag.spv", occluders);
        // Cut-out casters (leaves): the same with the material's maps at set 0. Optional: a game whose shader
        // list predates them still runs, its leaves casting solid shadows.
        PipelineConfig cut = shadowConfig;
        cut.bindGroupLayouts = { m_surfaceLayout.get() };
        make(kCutoutGroup, m_cutoutShadowPipeline, shadowPass, "shaders/shadow_cutout.vert.spv", "shaders/shadow_cutout.frag.spv", cut);
        PipelineConfig cutInst = instShadow;
        cutInst.bindGroupLayouts = cut.bindGroupLayouts;
        make(kCutoutGroup, m_cutoutInstancedShadowPipeline, shadowPass, "shaders/shadow_cutout_instanced.vert.spv", "shaders/shadow_cutout.frag.spv",
             cutInst);
        PipelineConfig cutOccluders = cutInst;
        cutOccluders.cullMode = rhi::CullMode::Back;
        cutOccluders.frontFace = rhi::FrontFace::CounterClockwise;
        make(kCutoutGroup, m_cutoutOccluderPipeline, shadowPass, "shaders/shadow_cutout_instanced.vert.spv", "shaders/shadow_cutout.frag.spv",
             cutOccluders);
    }
    {
        int threads = gl ? 1 : static_cast<int>(std::max(1u, platform::usableCpuCount()));
        if (const char* v = dev::env("KHY_PIPELINE_THREADS"); v && *v) threads = std::max(1, std::atoi(v));
        pipelines.start(threads);
    }
    // Whatever happens below, the threads finish before init returns or throws: ~JobBatch waits for them.

    // GPU culling (docs/OPTIMIZATION.md #58): needs indirect draws that start
    // at any instance. KHY_GPU_CULLING=0 off, =1 on, unset: from
    // kGpuCullingFrom rigid copies.
    if (const char* v = dev::env("KHY_GPU_CULLING"); v && *v) m_gpuCullMode = std::string(v) == "0" ? 0 : 1;
    // PF7: KHY_GPU_OCCLUSION=1: the first view's GPU-culled copies hidden behind what it saw last frame are skipped.
    if (const char* v = dev::env("KHY_GPU_OCCLUSION"); v && *v) m_gpuOcclusion = std::string(v) != "0";
    // KHY_GPU_DRAW_SKIP=0: record every GPU-culled draw, even of groups a pass cannot see (to compare).
    if (const char* v = dev::env("KHY_GPU_DRAW_SKIP"); v && *v) m_gpuDrawSkip = std::string(v) != "0";
    // KHY_GPU_ARENA=0: each GPU-culled mesh bound for its own draw, one indirect command per call (to compare).
    if (const char* v = dev::env("KHY_GPU_ARENA"); v && *v) m_arenaOn = std::string(v) != "0";
    if (gl) m_arenaOn = false; // the shared buffers are Vulkan buffers, and the GL tier has no Vulkan device to ask
    m_multiDraw = m_arenaOn && app.gpu().multiDrawIndirect();
    if (!gl && m_gpuCullMode != 0) startGpuCuller(app);

    // A bone is drawn as a box from its parent's origin to its own:
    // unit length along +Y, thin in X/Z, scaled/rotated per bone.
    std::vector<Vertex> verts;
    std::vector<uint32_t> idx;
    const glm::vec3 n[6] = { {1,0,0}, {-1,0,0}, {0,1,0}, {0,-1,0}, {0,0,1}, {0,0,-1} };
    for (const glm::vec3& normal : n) {
        glm::vec3 u = std::abs(normal.y) > 0.5f ? glm::vec3(1, 0, 0) : glm::vec3(0, 1, 0);
        glm::vec3 v = glm::cross(normal, u);
        uint32_t base = static_cast<uint32_t>(verts.size());
        for (glm::vec2 c : { glm::vec2(-1,-1), glm::vec2(1,-1), glm::vec2(1,1), glm::vec2(-1,1) }) {
            glm::vec3 p = normal * 0.5f + u * (c.x * 0.5f) + v * (c.y * 0.5f) + glm::vec3(0, 0.5f, 0);
            verts.push_back({ p, glm::vec3(1.0f, 0.82f, 0.25f), normal, { 0, 0 } });
        }
        idx.insert(idx.end(), { base, base + 1, base + 2, base, base + 2, base + 3 });
    }
    m_boneMesh = std::make_unique<Mesh>(app.gpu(), verts, idx);

    pipelines.finish(); // a required pipeline's error is thrown here, as before
    if (const std::exception_ptr e = pipelines.error(kFadeGroup)) {
        m_fadeDepthPipeline.reset();
        m_fadePipeline.reset();
        log::get(name())->info("no model_fade shader ({}): see-through copies use a share of the pixels", what(e));
    }
    if (const std::exception_ptr e = pipelines.error(kPrepassGroup)) {
        m_prepassPipeline.reset();
        m_instancedAfterPrepassPipeline.reset();
        log::get(name())->info("no depth prepass shaders ({}): the town's copies are shaded without a prepass", what(e));
    }
    if (const std::exception_ptr e = pipelines.error(kCutoutGroup)) {
        m_cutoutShadowPipeline.reset();
        m_cutoutInstancedShadowPipeline.reset();
        m_cutoutOccluderPipeline.reset();
        log::get(name())->warn("no cut-out shadow shaders ({}): leaves cast solid shadows", what(e));
    }
}

// Shared with every other module through Application's texture cache.
rhi::BindGroup ModelModule::textureSetFor(const std::string& path) { return m_app->textureSet(path); }

rhi::BindGroup ModelModule::surfaceSetFor(const std::string& albedo, const std::string& normal, const std::string& roughness,
                                          const std::string& metallic, bool stream, const std::string& emissive) {
    const bool gl = m_app->glTier();
    stream = stream && !gl && m_app->textureStreamer().enabled();
    const std::string key = (stream ? "stream\n" : "") + albedo + '\n' + normal + '\n' + roughness + '\n' + metallic + (emissive.empty() ? "" : "\nglow " + emissive);
    if (auto it = m_surfaceSets.find(key); it != m_surfaceSets.end()) return it->second;

    const std::string* paths[4] = { &albedo, &normal, &roughness, &metallic };
    rhi::TextureRef refs[5];
    StreamSurface surface;
    surface.key = key;
    if (gl) {
        // The GL tier: the shared cache's textures, nothing streams.
        refs[0] = refs[2] = refs[3] = m_app->whiteTexture();
        refs[1] = m_flatNormalGl->ref();
        for (uint32_t i = 0; i < 4; ++i)
            if (!paths[i]->empty())
                if (const rhi::TextureRef t = m_app->materialTexture(*paths[i], i != 0); t.view) refs[i] = t;
        refs[4] = m_app->whiteTexture();
        if (!emissive.empty())
            if (const rhi::TextureRef t = m_app->materialTexture(emissive, false); t.view) refs[4] = t;
    } else {
        TextureStreamer& streamer = m_app->textureStreamer();
        const Texture& white = m_app->defaultWhiteTexture();
        const Texture* maps[4] = { &white, m_flatNormal.get(), &white, &white };
        for (uint32_t i = 0; i < 4; ++i) {
            if (!paths[i]->empty()) {
                // ENG-F61: the streamed copy (its small mips) where it streams, else the whole one.
                if (stream) surface.ids[i] = streamer.open(*paths[i], i == 0);
                if (const Texture* t = surface.ids[i] ? streamer.texture(surface.ids[i]) : m_app->cachedTexture(*paths[i], i != 0)) maps[i] = t;
            }
            surface.fixed[i] = maps[i];
            refs[i] = maps[i]->ref();
        }
        const Texture* glow = &white;
        if (!emissive.empty())
            if (const Texture* t = m_app->cachedTexture(emissive, false)) glow = t;
        surface.emissive = glow;
        refs[4] = glow->ref();
    }

    const rhi::BindGroup group = m_app->gpu().createBindGroup(*m_surfaceLayout);
    if (!group.handle) {
        log::get(name())->warn("no room for another material set; '{}' drawn with default maps", albedo);
        return m_defaultSurface;
    }
    rhi::BindingWrite writes[5];
    for (uint32_t i = 0; i < 5; ++i) writes[i] = { .binding = i, .texture = refs[i] };
    m_app->gpu().writeBindGroup(group, *m_surfaceLayout, writes);
    // On GL a bit cast of its bind group, like every set this module keeps (RenderContext's too).
    const auto set = group;

    m_surfaceSets[key] = set;
    if (stream) {
        surface.feedback = m_app->textureStreamer().feedbackSlot(surface.ids);
        if (surface.feedback) {
            surface.set = set;
            m_feedbackBySet[set] = surface.feedback;
            m_streamSurfaces.push_back(std::move(surface));
        }
    }
    return set;
}

// ENG-F61: a streamed texture is new: each set that binds it is made again (the old one
// may still be in frames in flight, so it goes once they are done), and the materials
// that hold it take the new one.
void ModelModule::textureReplaced(uint32_t id) {
    TextureStreamer& streamer = m_app->textureStreamer();
    for (StreamSurface& surface : m_streamSurfaces) {
        if (std::find(surface.ids.begin(), surface.ids.end(), id) == surface.ids.end()) continue;
        const rhi::BindGroup group = m_app->gpu().createBindGroup(*m_surfaceLayout);
        if (!group.handle) continue; // keeps the old one
        rhi::BindingWrite writes[5];
        for (uint32_t i = 0; i < 4; ++i) {
            const Texture* t = surface.ids[i] ? streamer.texture(surface.ids[i]) : surface.fixed[i];
            writes[i] = { .binding = i, .texture = t->ref() };
        }
        writes[4] = { .binding = 4, .texture = (surface.emissive ? *surface.emissive : m_app->defaultWhiteTexture()).ref() };
        m_app->gpu().writeBindGroup(group, *m_surfaceLayout, writes);
        const auto old = surface.set, set = group;
        surface.set = set;
        m_surfaceSets[surface.key] = set;
        m_feedbackBySet.erase(old);
        m_feedbackBySet[set] = surface.feedback;
        for (auto& [modelId, lm] : m_models)
            for (GpuMaterial& mat : lm->materials)
                if (mat.textureSet == old) mat.textureSet = set;
        rhi::Device* gpu = &m_app->gpu();
        const rhi::BindGroup oldGroup = old;
        m_app->retire(std::shared_ptr<void>(gpu, [oldGroup](rhi::Device* d) { d->releaseBindGroup(oldGroup); }));
    }
}

ModelModule::ModelId ModelModule::load(const std::string& path, const ModelLoadOptions& options) {
    if (!m_app) {
        log::get(name())->error("load('{}') called before init()", path);
        return 0;
    }
    if (auto it = m_modelByPath.find(path); it != m_modelByPath.end()) return it->second;
    ModelData data;
    try {
        data = loadModel(path, options);
    } catch (const std::exception& e) {
        log::get(name())->error("{}", e.what());
        return 0;
    }
    return add(std::move(data), path);
}

ModelModule::ModelId ModelModule::find(const std::string& key) const {
    const auto it = m_modelByPath.find(key);
    return it == m_modelByPath.end() ? 0 : it->second;
}

std::vector<std::string> ModelModule::modelKeys() const {
    std::vector<std::string> keys;
    keys.reserve(m_modelByPath.size());
    for (const auto& [key, id] : m_modelByPath) keys.push_back(key);
    return keys;
}

// model_cuts.json (setFaceCuts): the faces a game moves into a material of their own, before the GPU parts are made;
// KHY_UV_PROBE=<part of a model's name> logs where that model's faces sit on its atlas (to find a window's rectangle).
void ModelModule::cutAndProbe(ModelData& data, const std::string& key) {
    const std::string stored = m_overrideName ? m_overrideName(key) : std::string();
    std::vector<ModelFaceCut> cuts = m_faceCuts.forModel(stored.empty() ? key : stored);
    if (cuts.empty() && !stored.empty()) cuts = m_faceCuts.forModel(key);
    CutPictures pictures; // the atlas the plain cuts read, decoded once
    for (const ModelFaceCut& cut : cuts) {
        const int n = cutFaces(data, cut, &pictures);
        if (n > 0 && cut.plain) {
            const auto m = std::find_if(data.materials.begin(), data.materials.end(), [&](const ModelMaterial& x) { return x.name == cut.name; });
            const glm::vec3 c = m != data.materials.end() ? m->baseColor : glm::vec3(1.0f);
            log::get(name())->info("'{}': {} face(s) of '{}' cut into '{}' (model_cuts.json), plain {:.3f} {:.3f} {:.3f}", key, n, cut.from,
                                   cut.name, c.r, c.g, c.b);
        } else if (n > 0) log::get(name())->info("'{}': {} face(s) of '{}' cut into '{}' (model_cuts.json)", key, n, cut.from, cut.name);
        else log::get(name())->warn("'{}': model_cuts.json cut '{}' took no faces (no material '{}', or none inside uv {:.3f} {:.3f} .. {:.3f} {:.3f})",
                                    key, cut.name, cut.from, cut.uvMin.x, cut.uvMin.y, cut.uvMax.x, cut.uvMax.y);
    }
    static const std::string probe = [] { const char* p = dev::env("KHY_UV_PROBE"); return p ? std::string(p) : std::string(); }();
    if (probe.empty() || key.find(probe) == std::string::npos) return;
    auto lg = log::get(name());
    lg->info("uv probe '{}': {} material(s); cells of 1/32 by faces (material, uv extent, faces, where, facing)", key, data.materials.size());
    for (size_t i = 0; i < data.materials.size(); ++i) lg->info("uv probe   material {} = '{}'", i, data.materials[i].name);
    for (const UvCell& c : probeUvCells(data, 32))
        lg->info("uv probe   m{} uv {:.4f} {:.4f} .. {:.4f} {:.4f}  {} faces  box ({:.2f},{:.2f},{:.2f})..({:.2f},{:.2f},{:.2f})  n ({:.2f},{:.2f},{:.2f})",
                 c.material, c.uvMin.x, c.uvMin.y, c.uvMax.x, c.uvMax.y, c.faces, c.boxMin.x, c.boxMin.y, c.boxMin.z, c.boxMax.x, c.boxMax.y,
                 c.boxMax.z, c.normal.x, c.normal.y, c.normal.z);
}

ModelModule::ModelId ModelModule::add(ModelData modelData, const std::string& key, bool transient) {
    if (!m_app) {
        log::get(name())->error("add('{}') called before init()", key);
        return 0;
    }
    if (auto it = m_modelByPath.find(key); it != m_modelByPath.end()) return it->second;
    const std::string& path = key;
    auto loaded = std::make_unique<LoadedModel>();
    loaded->data = std::move(modelData);
    loaded->key = key;
    if (!transient) cutAndProbe(loaded->data, key);
    loaded->fileMaterials = loaded->data.materials;
    if (!transient && m_overrideName && !m_materialOverrides.empty())
        if (const int n = m_materialOverrides.apply(m_overrideName(key), loaded->data.materials, m_overrideResolve); n > 0)
            log::get(name())->info("'{}': {} material(s) changed by the game (model_materials.json)", key, n);
    const ModelData& data = loaded->data;
    using Clock = std::chrono::steady_clock;
    const auto texturesFrom = Clock::now();
    for (const ModelMaterial& mat : data.materials) {
        const GpuMaterial gm = gpuMaterial(mat);
        if (!mat.albedoTextureOriginal.empty() && mat.albedoTexture.empty()) {
            log::get(name())->warn("'{}': material '{}' texture '{}' not found — add its folder to ModelLoadOptions::textureSearchPaths",
                                   path, mat.name, mat.albedoTextureOriginal);
        }
        loaded->materials.push_back(gm);
    }
    const auto meshesFrom = Clock::now();
    if (!transient) modelprefetch::addTime(modelprefetch::LoadPart::Textures, std::chrono::duration<double, std::milli>(meshesFrom - texturesFrom).count());
    for (uint32_t i = 0; i < data.meshes.size(); ++i) {
        const ModelMesh& m = data.meshes[i];
        GpuMesh gm;
        gm.material = m.material;
        gm.skinned = m.skinned;
        gm.meshIndex = i;
        if (!m.skinned) {
            // Vertex color stays white: the tint and material color are
            // applied per draw via the material, see render().
            std::vector<Vertex> verts;
            verts.reserve(m.vertices.size());
            for (const ModelVertex& v : m.vertices) verts.push_back(toVertex(v));
            gm.mesh = std::make_unique<Mesh>(m_app->gpu(), verts, m.indices, transient ? Mesh::Memory::HostVisible : Mesh::Memory::DeviceLocal);
        }
        if (m.skinned && m_gpuSkinning && !m.vertices.empty()) {
            // ENG-G08: the bind vertices skin.comp reads, uploaded once.
            const std::vector<glm::vec4> bind = packSkinBind(m.vertices);
            gm.skinBind = m_app->gpu().createBuffer({ bind.size() * sizeof(glm::vec4), rhi::kStorageBuffer, rhi::Memory::Device }, bind.data());
        }
        loaded->meshes.push_back(std::move(gm));
    }
    if (!transient) modelprefetch::addTime(modelprefetch::LoadPart::Meshes, std::chrono::duration<double, std::milli>(Clock::now() - meshesFrom).count());
    ModelId id = m_nextModel++;
    if (!transient) log::get(name())->info("loaded '{}': {} mesh part(s), {} triangles, {} material(s), {} bone(s), {} animation(s), "
                           "bounds ({:.2f},{:.2f},{:.2f})..({:.2f},{:.2f},{:.2f})",
                           path, data.meshes.size(), data.triangleCount(), data.materials.size(), data.bones.size(), data.animations.size(),
                           data.boundsMin.x, data.boundsMin.y, data.boundsMin.z, data.boundsMax.x, data.boundsMax.y, data.boundsMax.z);
    m_models[id] = std::move(loaded);
    m_modelByPath[path] = id;
    return id;
}

bool ModelModule::unload(ModelId id) {
    auto it = m_models.find(id);
    if (it == m_models.end()) return false;
    for (const auto& [iid, inst] : m_instances)
        if (inst.model == id) return false;
    // A command buffer still in flight may draw these buffers: the
    // renderer frees them once those frames are done.
    // Every buffer of it, not only the meshes: skin.comp's descriptor sets still name a skinned part's bind vertices
    // (a Studio copy taken away as Play starts hit vkDestroyBuffer on one in use).
    for (GpuMesh& gm : it->second->meshes) {
        if (gm.mesh) m_app->retire(std::move(gm.mesh));
        if (gm.skinBind) m_app->retire(std::move(gm.skinBind));
        for (GpuLod& lod : gm.lods)
            if (lod.indices) m_app->retire(std::move(lod.indices));
    }
    // Its place in the GPU-culled meshes' shared buffers is not reused (the space stays until they grow).
    if (m_arena)
        for (uint32_t part = 0; part < it->second->meshes.size(); ++part) m_arena->forget((static_cast<uint64_t>(id) << 32) | part);
    for (auto p = m_modelByPath.begin(); p != m_modelByPath.end();) p = p->second == id ? m_modelByPath.erase(p) : std::next(p);
    // Its instances' emptied draw groups stay for the next copy: none may name it once it is gone
    // (the per-frame passes look every group's model up, and a lookup of a gone one threw).
    if (m_drawGroups.dropEmpty([id](const auto& g) { return g.key.model == id; })) {
        // The groups after it moved down: the GPU culling slots hold each copy's group.
        for (auto& [iid, inst] : m_instances)
            if (inst.gpuSlot >= 0) syncGpuSlot(inst);
        m_gpuLayoutDirty = true;
    }
    m_models.erase(it);
    return true;
}

bool ModelModule::freezeRest(ModelId id) {
    const auto it = m_models.find(id);
    if (it == m_models.end() || it->second->data.bones.empty() || it->second->lodsBuilt) return false;
    // Only a model that has a card baked for it (khy_impostor flattened it the same way): the card is what it is for, and a
    // model without one keeps drawing as before (the whole change was left out once for costing the phone meadow 2.3 ms).
    if (!m_impostors || m_impostorPipelineFailed || !findImpostor(it->second->data.sourcePath, m_impostorDirs)) return false;
    for (const auto& [iid, inst] : m_instances)
        if (inst.model == id) return false;
    LoadedModel& lm = *it->second;
    if (!flattenToRestPose(lm.data)) return false;
    for (GpuMesh& gm : lm.meshes) {
        if (!gm.skinned) continue;
        const ModelMesh& m = lm.data.meshes[gm.meshIndex];
        std::vector<Vertex> verts;
        verts.reserve(m.vertices.size());
        for (const ModelVertex& v : m.vertices) verts.push_back(toVertex(v));
        if (gm.skinBind) m_app->retire(std::move(gm.skinBind));
        gm.mesh = std::make_unique<Mesh>(m_app->gpu(), verts, m.indices, Mesh::Memory::DeviceLocal);
        gm.skinned = false;
    }
    log::get(name())->info("'{}': a rig without clips, drawn as a still model (instanced, levels, card)", lm.key);
    return true;
}

void ModelModule::drawStandalone(rhi::CommandList& list, ModelId id, const glm::mat4& transform, rhi::BindGroup lighting, rhi::BindGroup shadowMap,
                                 rhi::BindGroup defaultTexture) {
    auto it = m_models.find(id);
    if (it == m_models.end()) return;
    LoadedModel& lm = *it->second;
    const rhi::BindGroup groups[] = { lighting, shadowMap, m_defaultSurface, defaultTexture };
    list.bindPipeline(*m_pipeline);
    list.bindGroups(*m_pipeline, 0, groups);
    rhi::BindGroup bound = m_defaultSurface;
    for (GpuMesh& gm : lm.meshes) {
        if (!gm.mesh) {
            // Skinned parts are drawn from per-instance skinned copies;
            // standalone they need their rest pose once. Skinned, not the
            // raw vertices: those are in the mesh's own space, which is
            // only the model's in some packs (Quaternius' animals are
            // turned and 100x apart, and would miss the thumbnail).
            const ModelMesh& m = lm.data.meshes[gm.meshIndex];
            if (m.vertices.empty() || m.indices.empty()) continue;
            std::vector<glm::mat4> skin;
            if (!lm.data.bones.empty()) {
                std::vector<glm::mat4> locals(lm.data.bones.size());
                for (size_t b = 0; b < locals.size(); ++b) locals[b] = lm.data.bones[b].localRest;
                skin = computeSkinMatrices(lm.data, locals);
            }
            std::vector<Vertex> verts;
            verts.reserve(m.vertices.size());
            for (const ModelVertex& v : m.vertices) {
                ModelVertex posed = v;
                if (!skin.empty() && v.weights != glm::vec4(0.0f)) skinVertex(v, skin, posed.position, posed.normal);
                verts.push_back(toVertex(posed));
            }
            gm.mesh = std::make_unique<Mesh>(m_app->gpu(), verts, m.indices, Mesh::Memory::HostVisible);
        }
        const GpuMaterial& mat = lm.materials[gm.material];
        rhi::BindGroup tex = mat.textureSet ? mat.textureSet : m_defaultSurface;
        if (tex != bound) {
            list.bindGroups(*m_pipeline, 2, std::span<const rhi::BindGroup>(&tex, 1));
            bound = tex;
        }
        PushConstants pc{ transform, glm::vec4(mat.metallic, mat.roughness, 0.0f, 0.0f), glm::vec4(mat.color, 0.0f),
                          glm::vec4(0.0f, 2.0f, 0.0f, static_cast<float>(tex == mat.textureSet ? mat.feedback : 0u)), glowPush(mat) };
        list.pushConstants(*m_pipeline, rhi::kVertex | rhi::kFragment, 0, sizeof(pc), &pc);
        gm.mesh->bind(list);
        gm.mesh->draw(list);
    }
}

int ModelModule::addAnimations(ModelId id, std::vector<ModelAnimation> clips) {
    auto it = m_models.find(id);
    if (it == m_models.end()) return -1;
    LoadedModel& lm = *it->second;
    const int first = static_cast<int>(lm.data.animations.size());
    for (ModelAnimation& c : clips) lm.data.animations.push_back(std::move(c));
    lm.clipEvents.resize(lm.data.animations.size());
    if (lm.animSet) {
        lm.animSet->appendClips(lm.data, static_cast<size_t>(first)); // players already running can play them too
        if (watch::animEdits()) applyAnimEdits(*lm.animSet, lm.data, *watch::animEdits()); // the new clips' trims and fixes
    }
    return first;
}

const ModelData* ModelModule::model(ModelId id) const {
    auto it = m_models.find(id);
    return it == m_models.end() ? nullptr : &it->second->data;
}

std::vector<ModelModule::InstanceId> ModelModule::instanceIds() const {
    std::vector<InstanceId> ids;
    ids.reserve(m_instances.size());
    for (const auto& [id, inst] : m_instances)
        if (!inst.isTwin) ids.push_back(id); // setModifierViews' twins are the module's own, not the game's copies
    std::sort(ids.begin(), ids.end());
    return ids;
}

std::string ModelModule::modelPath(ModelId model) const {
    for (const auto& [path, id] : m_modelByPath)
        if (id == model) return path;
    return {};
}

bool ModelModule::instanceVisible(InstanceId instance) const {
    const auto it = m_instances.find(instance);
    return it != m_instances.end() && it->second.wanted;
}

glm::vec3 ModelModule::instanceTint(InstanceId instance) const {
    const auto it = m_instances.find(instance);
    return it != m_instances.end() ? it->second.tint : glm::vec3(1.0f);
}

void ModelModule::setLocked(InstanceId instance, bool locked) {
    if (!m_instances.count(instance)) return;
    if (locked) m_locked.insert(instance);
    else m_locked.erase(instance);
}

void ModelModule::setGroup(InstanceId instance, std::string group) {
    if (!m_instances.count(instance)) return;
    if (group.empty()) m_groups.erase(instance);
    else m_groups[instance] = std::move(group);
}

const std::string& ModelModule::group(InstanceId instance) const {
    static const std::string none;
    const auto it = m_groups.find(instance);
    return it != m_groups.end() ? it->second : none;
}

void ModelModule::setName(InstanceId instance, std::string name) {
    if (!m_instances.count(instance)) return;
    if (name.empty()) m_names.erase(instance);
    else m_names[instance] = std::move(name);
}

const std::string& ModelModule::name(InstanceId instance) const {
    static const std::string none;
    const auto it = m_names.find(instance);
    return it != m_names.end() ? it->second : none;
}

std::vector<ModelModule::InstanceId> ModelModule::inGroup(const std::string& group) const {
    std::vector<InstanceId> out;
    if (group.empty()) return out;
    for (const auto& [id, g] : m_groups)
        if (g == group || (g.size() > group.size() && g.compare(0, group.size(), group) == 0 && g[group.size()] == '/')) out.push_back(id);
    std::sort(out.begin(), out.end());
    return out;
}

const char* ModelModule::spawnedBy(InstanceId instance) const {
    const auto it = m_spawnedBy.find(instance);
    return it != m_spawnedBy.end() ? it->second : "";
}

bool ModelModule::instanceBounds(InstanceId instance, glm::vec3& lo, glm::vec3& hi) const {
    const auto it = m_instances.find(instance);
    if (it == m_instances.end()) return false;
    const auto model = m_models.find(it->second.model);
    if (model == m_models.end()) return false;
    transformAabb(model->second->data.boundsMin, model->second->data.boundsMax, it->second.transform, lo, hi);
    return true;
}

float ModelModule::rayHit(InstanceId instance, const glm::vec3& origin, const glm::vec3& direction) const {
    const auto it = m_instances.find(instance);
    if (it == m_instances.end()) return -1.0f;
    const auto model = m_models.find(it->second.model);
    if (model == m_models.end()) return -1.0f;
    const ModelData& data = model->second->data;
    // Into the model's own space: an affine map keeps the distance along the ray.
    const glm::mat4 back = glm::inverse(it->second.transform);
    Ray local;
    local.origin = glm::vec3(back * glm::vec4(origin, 1.0f));
    local.direction = glm::vec3(back * glm::vec4(direction, 0.0f));
    bool anyTriangle = false, anySkinned = false;
    for (const ModelMesh& m : data.meshes) {
        anyTriangle = anyTriangle || m.indices.size() >= 3;
        anySkinned = anySkinned || m.skinned;
    }
    if (!anyTriangle) {
        Ray world;
        world.origin = origin;
        world.direction = direction;
        glm::vec3 lo, hi;
        return instanceBounds(instance, lo, hi) ? rayAabb(world, lo, hi) : -1.0f;
    }
    // A skinned part in its pose now: the skin matrices as skinning makes them (model-space bone x inverse bind).
    std::vector<glm::mat4> skin;
    if (anySkinned && !data.bones.empty()) {
        const std::vector<glm::mat4> bones = boneWorld(instance);
        if (bones.size() == data.bones.size()) {
            skin.resize(bones.size());
            for (size_t b = 0; b < bones.size(); ++b) skin[b] = bones[b] * data.bones[b].inverseBind;
        }
    }
    float best = -1.0f;
    std::vector<glm::vec3> posed;
    for (const ModelMesh& m : data.meshes) {
        if (m.indices.size() < 3) continue;
        const bool pose = m.skinned && !skin.empty();
        if (pose) {
            posed.resize(m.vertices.size());
            glm::vec3 normal;
            for (size_t v = 0; v < m.vertices.size(); ++v) {
                posed[v] = m.vertices[v].position;
                if (m.vertices[v].weights != glm::vec4(0.0f)) skinVertex(m.vertices[v], skin, posed[v], normal);
            }
        }
        const size_t count = m.vertices.size();
        for (size_t t = 0; t + 2 < m.indices.size(); t += 3) {
            const uint32_t i0 = m.indices[t], i1 = m.indices[t + 1], i2 = m.indices[t + 2];
            if (i0 >= count || i1 >= count || i2 >= count) continue;
            const float d = pose ? rayTriangle(local, posed[i0], posed[i1], posed[i2])
                                 : rayTriangle(local, m.vertices[i0].position, m.vertices[i1].position, m.vertices[i2].position);
            if (d > 0.0f && (best < 0.0f || d < best)) best = d;
        }
    }
    return best;
}

ModelModule::InstanceId ModelModule::spawn(ModelId modelId, const glm::mat4& transform, InstanceId wanted) {
    auto it = m_models.find(modelId);
    if (it == m_models.end()) return 0;
    const LoadedModel& lm = *it->second;
    const bool reuse = wanted != 0 && wanted < m_nextInstance && !m_instances.count(wanted);
    const InstanceId id = reuse ? wanted : m_nextInstance;
    Instance inst;
    inst.id = id; // the id it is stored under below
    inst.model = modelId;
    inst.transform = transform;
    inst.prevTransform = transform;
    if (!lm.data.bones.empty()) {
        for (const ModelBone& b : lm.data.bones) inst.locals.push_back(b.localRest);
    }
    for (const GpuMesh& gm : lm.meshes) {
        if (!gm.skinned) continue;
        const ModelMesh& src = lm.data.meshes[gm.meshIndex];
        SkinnedBuffers sb;
        // GPU skinning: skin.comp writes these (device memory); the CPU path
        // writes them from sb.cpu.
        if (!m_gpuSkinning) sb.cpu.resize(src.vertices.size());
        // They're also what classic ray tracing traces (RayScene::addDynamic): by address, with ray query or without (ENG-F86).
        const rhi::BufferDesc desc{ sizeof(Vertex) * std::max<size_t>(1, src.vertices.size()),
                                    m_gpuSkinning ? rhi::kVertexBuffer | rhi::kStorageBuffer : rhi::kVertexBuffer,
                                    m_gpuSkinning ? rhi::Memory::Device : rhi::Memory::Upload };
        const rhi::BufferDesc indexDesc{ src.indices.size() * sizeof(uint32_t), rhi::kIndexBuffer, rhi::Memory::Device };
        // Rays read them too (by address), where the GPU traces any (the GL tier has none).
        rhi::BufferDesc rayDesc = desc, rayIndexDesc = indexDesc;
        rayDesc.usage |= rhi::kRayInput;
        rayIndexDesc.usage |= rhi::kRayInput;
        for (auto& vb : sb.vertices) vb = m_app->gpu().createBuffer(rayDesc, nullptr);
        sb.indices = m_app->gpu().createBuffer(rayIndexDesc, src.indices.data());
        sb.indexCount = static_cast<uint32_t>(src.indices.size());
        inst.skinned.push_back(std::move(sb));
    }
    if (m_gpuSkinning && !inst.skinned.empty()) createGpuSkin(inst);
    if (!reuse) ++m_nextInstance;
    if (const char* owner = editor::watch::currentOwner(); owner && *owner) m_spawnedBy[id] = owner;
    Instance& placed = m_instances[id] = std::move(inst);
    m_drawGroups.insert(&placed, drawKey(placed), glm::vec3(0.0f), glm::vec3(0.0f));
    m_gpuLayoutDirty = true; // its group grew
    refreshDrawEntry(placed);
    if (!placed.locals.empty() || !placed.skinned.empty()) addRigged(id, placed);
    return id;
}

void ModelModule::addRigged(InstanceId id, Instance& inst) {
    if (inst.riggedSlot >= 0) return;
    inst.riggedSlot = static_cast<int32_t>(m_rigged.size());
    m_rigged.emplace_back(id, &inst);
}

void ModelModule::dropRigged(Instance& inst) {
    if (inst.riggedSlot < 0) return;
    const size_t at = static_cast<size_t>(inst.riggedSlot);
    m_rigged[at] = m_rigged.back();
    m_rigged[at].second->riggedSlot = static_cast<int32_t>(at);
    m_rigged.pop_back();
    inst.riggedSlot = -1;
}

void ModelModule::refreshDrawEntry(Instance& inst) {
    const bool loose = !inst.skinned.empty() || !inst.deformed.empty() || !inst.worldOverride.empty();
    // What buildBatches' accept() takes: a shown, rigid, not toon copy. A model with impostor cards stays on the
    // CPU path (its own switch sizes and the card level are not in gpu_cull.comp yet).
    const bool gpu = inst.visible && !loose && !inst.toon && shownOpacity(inst) >= 1.0f && inst.materialColors.empty() && inst.materialTextures.empty() && !inst.hasAlphaParts && !m_models.at(inst.model)->impostor;
    m_drawGroups.setFlags(&inst, static_cast<uint8_t>((inst.visible ? kDrawShown : 0) | (loose ? kDrawLoose : 0) | (gpu ? kDrawGpu : 0)));
    if (!loose) {
        const ModelData& d = m_models.at(inst.model)->data;
        glm::vec3 lo, hi;
        transformAabb(d.boundsMin, d.boundsMax, inst.transform, lo, hi);
        m_drawGroups.setBounds(&inst, lo, hi);
    }
    syncGpuSlot(inst);
}

void ModelModule::syncGpuSlot(Instance& inst) {
    if (inst.gpuSlot < 0) inst.gpuSlot = static_cast<int32_t>(m_gpuSlots.allocate());
    const uint32_t slot = static_cast<uint32_t>(inst.gpuSlot);
    GpuCullSlot& s = m_gpuSlots.at(slot);
    const auto& group = m_drawGroups.groups();
    const bool wasDrawn = (s.info.y & kGpuCullDrawn) != 0;
    const bool drawn = inst.drawSlot.group >= 0 &&
                       (group[static_cast<size_t>(inst.drawSlot.group)].flags[inst.drawSlot.index] & kDrawGpu) != 0;
    if (drawn != wasDrawn) {
        m_gpuEligible = drawn ? m_gpuEligible + 1 : m_gpuEligible - 1;
        // The draws only exist for groups that have a copy the GPU draws.
        m_gpuLayoutDirty = true;
    }
    s.info.y = (drawn ? kGpuCullDrawn : 0u) | (mayHide(inst) ? 0u : kGpuCullNoCutout);
    m_gpuSlots.markDirty(slot);
    if (!drawn) return;
    if (s.info.x != static_cast<uint32_t>(inst.drawSlot.group)) m_gpuLayoutDirty = true;
    s.info.x = static_cast<uint32_t>(inst.drawSlot.group);
    s.model = inst.transform;
    s.tint = glm::vec4(inst.tint, inst.sway); // as InstanceGpu: tint.a is the wind sway
    const auto& g = group[static_cast<size_t>(inst.drawSlot.group)];
    s.lo = glm::vec4(g.lo[inst.drawSlot.index], 0.0f);
    s.hi = glm::vec4(g.hi[inst.drawSlot.index], 0.0f);
    // updateLods' sphere.
    const ModelData& d = m_models.at(inst.model)->data;
    const glm::vec3 centre = glm::vec3(inst.transform * glm::vec4(0.5f * (d.boundsMin + d.boundsMax), 1.0f));
    s.sphere = glm::vec4(centre, 0.5f * glm::length(d.boundsMax - d.boundsMin) * instanceScale(inst.transform));
}

bool ModelModule::drawCandidate(const Frustum& f, const glm::vec3& lo, const glm::vec3& hi, uint8_t flags) {
    if (!(flags & kDrawShown)) return false;
    return (flags & kDrawLoose) || f.intersectsAabb(lo, hi);
}

DrawGroupKey ModelModule::drawKey(const Instance& inst) const {
    return { inst.model, inst.textureOverride.handle, inst.overlay };
}

void ModelModule::remove(InstanceId id) {
    if (auto t = m_instances.find(id); t != m_instances.end() && t->second.twin) {
        const InstanceId twin = t->second.twin; // setModifierViews' twin goes with it
        t->second.twin = 0;
        remove(twin);
    }
    const auto it = m_instances.find(id);
    if (it == m_instances.end()) return;
    // Frames still in flight may draw its skinned vertex buffers: they go
    // once those frames are done (removing a character mid-game).
    Instance& inst = it->second;
    if (m_app && (!inst.skinned.empty() || !inst.deformed.empty())) {
        auto buffers = std::make_shared<std::vector<SkinnedBuffers>>(std::move(inst.skinned));
        for (SkinnedBuffers& b : inst.deformed) buffers->push_back(std::move(b));
        m_app->retire(std::shared_ptr<void>(std::move(buffers)));
        if (inst.gpuSkin) m_app->retire(std::shared_ptr<void>(std::move(inst.gpuSkin))); // its sets, same frames
    }
    if (m_app && !inst.morphParts.empty()) // the blend-shape bind buffers: frames in flight may still read them
        m_app->retire(std::shared_ptr<void>(std::make_shared<std::vector<MorphPart>>(std::move(inst.morphParts))));
    m_drawGroups.erase(&inst);
    if (inst.gpuSlot >= 0) {
        if (m_gpuSlots.at(static_cast<uint32_t>(inst.gpuSlot)).info.y & kGpuCullDrawn) --m_gpuEligible;
        m_gpuSlots.release(static_cast<uint32_t>(inst.gpuSlot));
    }
    m_gpuLayoutDirty = true; // its group shrank
    if (inst.leader)
        if (auto l = m_instances.find(inst.leader); l != m_instances.end() && l->second.followers) --l->second.followers; // frameStart removes it once unfollowed
    if (inst.isLeader) m_leaders.erase(inst.leaderKey);
    dropRigged(inst);
    if (const auto np = std::find(m_noPointShadow.begin(), m_noPointShadow.end(), inst.id); np != m_noPointShadow.end()) m_noPointShadow.erase(np);
    m_groups.erase(inst.id);
    m_names.erase(inst.id);
    m_spawnedBy.erase(inst.id);
    m_locked.erase(inst.id); // an id can be given again (spawn's `wanted`): nothing of this copy may stick to it
    std::erase(m_fading, inst.id);
    m_instances.erase(it);
}

void ModelModule::setTransform(InstanceId id, const glm::mat4& t) {
    auto it = m_instances.find(id);
    if (it == m_instances.end()) return;
    Instance& inst = it->second;
    if (inst.movedEpoch != m_moveEpoch) {
        inst.movedEpoch = m_moveEpoch;
        m_moved.push_back(id);
    }
    inst.transform = t;
    refreshDrawEntry(inst); // the draw groups test what a pass can see by its bounds
}

void ModelModule::attach(InstanceId item, InstanceId body, int bone, const glm::mat4& inBone) {
    if (item == body || !m_instances.count(item) || !m_instances.count(body) || bone < 0) return;
    Attachment& a = m_attached[item];
    const bool same = a.placed && a.body == body && a.bone == bone;
    a = Attachment{ body, bone, inBone, same ? a.drawnBone : glm::mat4(1.0f), same };
}

void ModelModule::detach(InstanceId item) { m_attached.erase(item); }

bool ModelModule::attached(InstanceId item) const { return m_attached.count(item) != 0; }

std::vector<ModelModule::InstanceId> ModelModule::attachedTo(InstanceId body) const {
    std::vector<InstanceId> out;
    for (const auto& [item, a] : m_attached)
        if (a.body == body) out.push_back(item);
    return out;
}

bool ModelModule::attachedBone(InstanceId item, glm::mat4& world) const {
    auto it = m_attached.find(item);
    if (it == m_attached.end() || !it->second.placed) return false;
    world = it->second.drawnBone;
    return true;
}

void ModelModule::placeAttached() {
    for (auto it = m_attached.begin(); it != m_attached.end();) {
        Attachment& a = it->second;
        auto body = m_instances.find(a.body);
        if (body == m_instances.end() || !m_instances.count(it->first)) {
            it = m_attached.erase(it); // either is gone: nothing holds anything
            continue;
        }
        const std::vector<glm::mat4> bones = boneWorld(a.body); // what is drawn: a follower posed as its leader
        if (static_cast<size_t>(a.bone) < bones.size()) {
            a.drawnBone = body->second.transform * bones[static_cast<size_t>(a.bone)];
            a.placed = true;
            setTransform(it->first, a.drawnBone * a.inBone);
        }
        ++it;
    }
}

glm::mat4 ModelModule::transform(InstanceId id) const {
    auto it = m_instances.find(id);
    return it == m_instances.end() ? glm::mat4(1.0f) : it->second.transform;
}

ModelModule::ModelId ModelModule::instanceModel(InstanceId id) const {
    auto it = m_instances.find(id);
    return it == m_instances.end() ? 0 : it->second.model;
}

void ModelModule::setVisible(InstanceId id, bool visible) {
    if (auto it = m_instances.find(id); it != m_instances.end()) {
        // Unchanged: nothing to redo. A game that sets every lamp's bulb a few times a second (the living
        // town's ~900) otherwise dirtied every GPU slot each time, and the frame that followed redid every
        // draw group's bounds: the town's slow frames, every 16th (task 148).
        it->second.wanted = visible;
        visible = visible && it->second.sightAlpha > 0.0f; // faded out by sight: stays undrawn until seen
        if (it->second.visible == visible) return;
        it->second.visible = visible;
        refreshDrawEntry(it->second);
    }
}

// Only a copy on a see-through layer may be hidden; never a character (a skinned copy: Kees 2026-11-26, the dungeon's
// orange fighter lost an arm) nor what one holds (setSeeThrough off).
// A copy whose layers were never set (~0: a bodiless prop, a crate's or an item's model) matches only "every layer":
// with a chosen set (CB: Walls only, Kees 2026-12-07) it stays solid unless models.spawn{layers} or its body put it there.
static bool onSeeThroughLayer(uint32_t layers, uint32_t see) { return see == ~0u || (layers != ~0u && (layers & see) != 0u); }
bool ModelModule::mayHide(const Instance& inst) const {
    return inst.seeThrough && inst.skinned.empty() && inst.layers != 0u && m_seeThroughLayers != 0u && onSeeThroughLayer(inst.layers, m_seeThroughLayers);
}
bool ModelModule::mayFade(const Instance& inst) const {
    return inst.seeThrough && inst.skinned.empty() && onSeeThroughLayer(inst.layers, m_seeThroughLayers);
}

void ModelModule::updateCameraFade(const glm::vec3& eye, const glm::mat4& proj, int own) {
    const Lighting& lit = m_app->lighting();
    const Lighting::CameraCutout* c = nullptr;
    if (lit.seeThroughBlend && m_fadePipeline && m_seeThroughLayers != 0u)
        if (const int at = lit.viewCutout(eye, own); at >= 0) c = &lit.cutouts[size_t(at)]; // the view's own player's (G614)
    ++m_camStamp;
    const float inner = c ? std::clamp(c->inner, 0.0f, 1.0f) : 0.0f;
    const float rim = c ? (c->edge < 0.0f ? inner : std::clamp(c->edge, 0.0f, 1.0f)) : 0.0f;
    if (c) {
        // The cone camera_cutout.glsl fades in (screen circle of screenShare, at least radius m wide at the player, its
        // rim to 1.15), from the camera to 0.2 m in front of the player, from the shins up; everything nearer than the
        // player when the rest of the view fades too (outside). A copy in it by its bounding sphere is in the way.
        glm::vec3 axis = c->point - eye;
        const float len = glm::length(axis);
        if (len > 0.3f) {
            axis /= len;
            const float sx = std::max(std::abs(proj[0][0]), 1e-4f), sy = std::max(std::abs(proj[1][1]), 1e-4f);
            float tanR = std::max(std::sqrt(std::clamp(c->screenShare, 0.0f, 1.0f) * 4.0f / (sx * sy) / 3.14159265f), c->radius / len) * 1.15f;
            if (c->outside > 1e-3f) tanR = 1e3f;
            const float slant = std::sqrt(1.0f + tanR * tanR);
            const float shins = c->point.y - 0.85f;
            // Items in the way (Lighting::seeThroughItemAmount): every other copy that is not a character or held fades
            // whole to that amount, in the cone round you only (never the whole view nearer than you).
            const float items = std::clamp(lit.seeThroughItemAmount, 0.0f, 1.0f);
            const float tanItems = std::max(std::sqrt(std::clamp(c->screenShare, 0.0f, 1.0f) * 4.0f / (sx * sy) / 3.14159265f), c->radius / len) * 1.15f;
            for (auto& [id, inst] : m_instances) {
                if (!inst.visible) continue;
                const bool wall = mayFade(inst);
                if (!wall && !(items > 0.0f && inst.seeThrough && inst.skinned.empty())) continue;
                const float coneR = wall ? tanR : tanItems;
                const float coneSlant = wall ? slant : std::sqrt(1.0f + tanItems * tanItems);
                glm::vec3 lo, hi;
                if (inst.drawSlot.group >= 0) {
                    const auto& g = m_drawGroups.groups()[static_cast<size_t>(inst.drawSlot.group)];
                    lo = g.lo[inst.drawSlot.index]; hi = g.hi[inst.drawSlot.index];
                } else {
                    const ModelData& d = m_models.at(inst.model)->data;
                    transformAabb(d.boundsMin, d.boundsMax, inst.transform, lo, hi);
                }
                if (hi.y < shins) continue; // the ground under the camera stays
                const glm::vec3 v = (lo + hi) * 0.5f - eye;
                const float r = glm::length(hi - lo) * 0.5f;
                const float t = glm::dot(v, axis);
                if (t + r < 0.0f || t - r > len - 0.2f) continue;
                const float off = glm::length(v - axis * t);
                if (off > std::max(t, 0.0f) * coneR + r * coneSlant) continue;
                // A big copy (a pickup beside you, a container) passed by its bounding sphere while its box is clear of
                // the cone: KD 2026-12-07, the whole pickup faded to its wheels with you standing at its door. Its box
                // against the cone: the nearest the box comes to the axis, against the cone's radius there (sampled
                // along the stretch the sphere spans; boxes are world boxes, so a turned one is a little generous).
                float gap = std::max(off - r, 0.0f), tAt = std::max(t, 0.1f);
                if (r > 0.75f) {
                    // All of its box behind you (the pickup you stand facing at its door): not in the way. The sphere's
                    // reach let it in, and the cone near you is wide (KD 2026-12-07: the body vanished, wheels left).
                    float nearT = 1e30f;
                    for (int k = 0; k < 8; ++k) {
                        const glm::vec3 corner((k & 1) ? hi.x : lo.x, (k & 2) ? hi.y : lo.y, (k & 4) ? hi.z : lo.z);
                        nearT = std::min(nearT, glm::dot(corner - eye, axis));
                    }
                    if (nearT > len - 0.2f) continue;
                    const float a0 = std::max(t - r, 0.0f), a1 = std::min(t + r, len - 0.2f);
                    bool inside = false;
                    float best = 1e30f;
                    constexpr int kSteps = 12;
                    for (int k = 0; k <= kSteps && !inside; ++k) {
                        const float at = a0 + (a1 - a0) * static_cast<float>(k) / static_cast<float>(kSteps);
                        const glm::vec3 p = eye + axis * at;
                        const glm::vec3 q = glm::clamp(p, lo, hi);
                        const float d = glm::length(p - q);
                        const float room = d - std::max(at, 0.0f) * coneR;
                        if (room < best) { best = room; gap = d; tAt = std::max(at, 0.1f); }
                        inside = room <= 0.0f;
                    }
                    if (!inside) continue;
                }
                inst.camStamp = m_camStamp;
                if (!wall) { // an item: whole, at the items' amount
                    inst.camCircle = false;
                    inst.camWant = 1.0f - items;
                    if (!inst.camListed) { inst.camListed = true; m_camFaded.push_back(id); }
                    continue;
                }
                inst.camCircle = r > 0.75f;
                // across the circle (0 its middle, 1 its rim at 0.85 of tanR, as camera_cutout.glsl): middle to rim amount
                const float across = r > 0.75f ? std::clamp(gap / std::max(tAt * tanR / 1.15f * 0.85f, 1e-3f), 0.0f, 1.0f)
                                               : std::clamp(std::max(off - r, 0.0f) / std::max(std::max(t, 0.1f) * tanR / 1.15f * 0.85f, 1e-3f), 0.0f, 1.0f);
                const float s = across * across * (3.0f - 2.0f * across);
                inst.camWant = 1.0f - std::clamp(inner + (rim - inner) * s, 0.0f, 1.0f);
                if (!inst.camListed) { inst.camListed = true; m_camFaded.push_back(id); }
            }
        }
    }
    // Eased (about 0.15 s from solid to faded and back), so nothing pops in or out as the camera turns.
    const float step = std::max(m_camFadeDt, 0.0f) * 6.0f;
    size_t kept = 0;
    for (InstanceId id : m_camFaded) {
        const auto it = m_instances.find(id);
        if (it == m_instances.end()) continue;
        Instance& inst = it->second;
        const bool before = shownOpacity(inst) < 1.0f;
        const float want = inst.camStamp == m_camStamp ? inst.camWant : 1.0f;
        inst.camAlpha = inst.camAlpha < want ? std::min(want, inst.camAlpha + step) : std::max(want, inst.camAlpha - step);
        if (before != (shownOpacity(inst) < 1.0f)) refreshDrawEntry(inst); // onto or off the blended path
        if (inst.camAlpha < 1.0f || inst.camStamp == m_camStamp) m_camFaded[kept++] = id;
        else inst.camListed = false;
    }
    m_camFaded.resize(kept);
}

glm::vec2 ModelModule::keepOf(const Instance& inst, glm::vec2 keep) const {
    // see-through: the shaders take the share (model_main.glsl); x 1: a big copy the camera fade fades in its circle only
    if (shownOpacity(inst) < 1.0f) return { inst.camCircle && inst.camAlpha < std::min(inst.opacity, inst.sightAlpha) ? 1.0f : 0.0f, 8.0f + shownOpacity(inst) };
    return mayHide(inst) ? keep : lodKeepNoCutout(keep);
}

void ModelModule::setLayers(InstanceId id, uint32_t layers) {
    auto it = m_instances.find(id);
    if (it == m_instances.end() || it->second.layers == layers) return;
    it->second.layers = layers;
    if (it->second.gpuSlot >= 0) syncGpuSlot(it->second); // the GPU path's copy of the flag
}

void ModelModule::setSeeThrough(InstanceId id, bool seeThrough) {
    auto it = m_instances.find(id);
    if (it == m_instances.end() || it->second.seeThrough == seeThrough) return;
    it->second.seeThrough = seeThrough;
    if (it->second.gpuSlot >= 0) syncGpuSlot(it->second); // the GPU path's copy of the flag
}

void ModelModule::setPointShadowCaster(InstanceId id, bool casts) {
    const auto at = std::find(m_noPointShadow.begin(), m_noPointShadow.end(), id);
    if (casts && at != m_noPointShadow.end()) m_noPointShadow.erase(at);
    if (!casts && at == m_noPointShadow.end() && m_instances.count(id)) m_noPointShadow.push_back(id);
}

void ModelModule::setTextureOverride(InstanceId id, const std::string& texturePath) {
    auto it = m_instances.find(id);
    if (it == m_instances.end()) return;
    it->second.textureOverride = texturePath.empty() ? rhi::BindGroup{} : surfaceSetFor(texturePath, "", "", "");
    it->second.textureOverridePath = texturePath;
    m_drawGroups.rekey(&it->second, drawKey(it->second));
    m_gpuLayoutDirty = true;
    syncGpuSlot(it->second);
}

std::string ModelModule::textureOverride(InstanceId id) const {
    auto it = m_instances.find(id);
    return it == m_instances.end() ? std::string() : it->second.textureOverridePath;
}

void ModelModule::setWorldOverlay(const std::string& texturePath, float tileSizeMetres, float strength) {
    m_overlaySet = texturePath.empty() ? rhi::BindGroup{} : textureSetFor(texturePath);
    m_overlayTile = m_overlaySet ? tileSizeMetres : 0.0f;
    m_overlayStrength = strength;
}

void ModelModule::setOverlayEnabled(InstanceId id, bool enabled) {
    if (auto it = m_instances.find(id); it != m_instances.end()) {
        it->second.overlay = enabled;
        m_drawGroups.rekey(&it->second, drawKey(it->second));
        m_gpuLayoutDirty = true;
        syncGpuSlot(it->second);
    }
}

void ModelModule::setToon(InstanceId id, bool toon, float outline) {
    auto it = m_instances.find(id);
    if (it == m_instances.end()) return;
    it->second.toon = toon;
    it->second.outline = outline;
    refreshDrawEntry(it->second); // toon copies stay on the CPU path
    reassignPose(id, it->second);
    if (!toon || m_toonPipeline) return;
    // Made on first use, so games without toon shading needn't ship its shaders.
    Application& app = *m_app;
    PipelineConfig config;
    config.cullMode = rhi::CullMode::Back;
    config.frontFace = rhi::FrontFace::CounterClockwise;
    config.pushConstantRange = { rhi::kVertex | rhi::kFragment, 0, sizeof(PushConstants) };
    config.bindGroupLayouts = { &app.lightingLayout(), &app.shadowMapLayout(), m_surfaceLayout.get(), &app.materialTextureLayout() };
    config.fullRateShading = true;
    m_toonPipeline = std::make_unique<Pipeline>(app.gpu(), app.scenePass(), "shaders/model.vert.spv", "shaders/model_toon.frag.spv", config);
    // The inverted hull: the mesh pushed out along its normals, only its
    // back faces drawn, so it shows as a rim round the silhouette and creases.
    config.cullMode = rhi::CullMode::Front;
    m_outlinePipeline = std::make_unique<Pipeline>(app.gpu(), app.scenePass(), "shaders/model_outline.vert.spv",
                                                   "shaders/model_outline.frag.spv", config);
}

void ModelModule::setTint(InstanceId id, const glm::vec3& tint) {
    if (auto it = m_instances.find(id); it != m_instances.end()) {
        it->second.tint = tint;
        syncGpuSlot(it->second);
    }
}

bool ModelModule::setMaterialColor(InstanceId id, int material, std::optional<glm::vec3> color) {
    const auto it = m_instances.find(id);
    if (it == m_instances.end()) return false;
    Instance& inst = it->second;
    const size_t count = m_models.at(inst.model)->materials.size();
    if (material < -1 || (material >= 0 && static_cast<size_t>(material) >= count)) return false;
    if (inst.materialColors.size() != count) inst.materialColors.assign(count, std::nullopt);
    if (material < 0) std::fill(inst.materialColors.begin(), inst.materialColors.end(), color);
    else inst.materialColors[static_cast<size_t>(material)] = color;
    if (std::none_of(inst.materialColors.begin(), inst.materialColors.end(), [](const auto& c) { return c.has_value(); }))
        inst.materialColors.clear();
    // An own colour is a push constant per draw: the copy leaves the instanced and GPU-culled paths.
    refreshDrawEntry(inst);
    if (inst.twin) {
        const auto t = m_instances.find(inst.twin);
        if (t != m_instances.end()) {
            t->second.materialColors = inst.materialColors;
            t->second.paint = inst.paint;
            refreshDrawEntry(t->second);
        }
    }
    return true;
}

bool ModelModule::setMaterialAlpha(InstanceId id, int material, float alpha) {
    const auto it = m_instances.find(id);
    if (it == m_instances.end()) return false;
    Instance& inst = it->second;
    const size_t count = m_models.at(inst.model)->materials.size();
    if (material < -1 || (material >= 0 && static_cast<size_t>(material) >= count)) return false;
    alpha = std::clamp(alpha, 0.0f, 1.0f);
    if (inst.materialAlphas.size() != count) inst.materialAlphas.assign(count, 1.0f);
    if (material < 0) std::fill(inst.materialAlphas.begin(), inst.materialAlphas.end(), alpha);
    else inst.materialAlphas[static_cast<size_t>(material)] = alpha;
    inst.hasAlphaParts = std::any_of(inst.materialAlphas.begin(), inst.materialAlphas.end(), [](float a) { return a < 1.0f; });
    if (!inst.hasAlphaParts) inst.materialAlphas.clear();
    refreshDrawEntry(inst); // blended parts: the copy leaves the instanced and GPU-culled paths
    return true;
}

std::optional<glm::vec3> ModelModule::materialColor(InstanceId id, int material) const {
    const auto it = m_instances.find(id);
    if (it == m_instances.end() || material < 0 || size_t(material) >= it->second.materialColors.size()) return std::nullopt;
    return it->second.materialColors[size_t(material)];
}

bool ModelModule::copyLook(InstanceId from, InstanceId to) {
    const auto f = m_instances.find(from);
    if (f == m_instances.end() || m_instances.find(to) == m_instances.end()) return false;
    const glm::vec3 tint = f->second.tint;
    const std::vector<std::optional<glm::vec3>> colors = f->second.materialColors;
    const std::vector<float> alphas = f->second.materialAlphas;
    const std::string texture = f->second.textureOverridePath;
    const std::vector<std::string> pictures = f->second.materialTexturePaths;
    const Paint paint = f->second.paint;
    setTint(to, tint);
    setMaterialColor(to, -1, std::nullopt);
    setMaterialAlpha(to, -1, 1.0f);
    for (size_t i = 0; i < alphas.size(); ++i)
        if (alphas[i] < 1.0f) setMaterialAlpha(to, static_cast<int>(i), alphas[i]);
    for (size_t i = 0; i < colors.size(); ++i)
        if (colors[i]) setMaterialColor(to, static_cast<int>(i), colors[i]);
    setTextureOverride(to, texture);
    setMaterialTexture(to, -1, "");
    for (size_t i = 0; i < pictures.size(); ++i)
        if (!pictures[i].empty()) setMaterialTexture(to, static_cast<int>(i), pictures[i]);
    m_instances.at(to).paint = paint;
    return true;
}

bool ModelModule::setMaterialTexture(InstanceId id, int material, const std::string& texturePath) {
    const auto it = m_instances.find(id);
    if (it == m_instances.end()) return false;
    Instance& inst = it->second;
    const size_t count = m_models.at(inst.model)->materials.size();
    if (material < -1 || (material >= 0 && static_cast<size_t>(material) >= count)) return false;
    if (inst.materialTextures.size() != count) {
        inst.materialTextures.assign(count, rhi::BindGroup{});
        inst.materialTexturePaths.assign(count, std::string());
    }
    const rhi::BindGroup set = texturePath.empty() ? rhi::BindGroup{} : surfaceSetFor(texturePath, "", "", "");
    for (size_t i = 0; i < count; ++i)
        if (material < 0 || i == static_cast<size_t>(material)) {
            inst.materialTextures[i] = set;
            inst.materialTexturePaths[i] = texturePath;
        }
    if (std::all_of(inst.materialTexturePaths.begin(), inst.materialTexturePaths.end(), [](const std::string& p) { return p.empty(); })) {
        inst.materialTextures.clear();
        inst.materialTexturePaths.clear();
    }
    // like an own colour: drawn on its own, not instanced (refreshDrawEntry)
    refreshDrawEntry(inst);
    if (inst.twin) {
        const auto t = m_instances.find(inst.twin);
        if (t != m_instances.end()) {
            t->second.materialTextures = inst.materialTextures;
            t->second.materialTexturePaths = inst.materialTexturePaths;
            refreshDrawEntry(t->second);
        }
    }
    return true;
}

std::string ModelModule::materialTexture(InstanceId id, int material) const {
    const auto it = m_instances.find(id);
    if (it == m_instances.end() || material < 0 || size_t(material) >= it->second.materialTexturePaths.size()) return {};
    return it->second.materialTexturePaths[size_t(material)];
}

int ModelModule::setPaint(InstanceId id, const Paint& paint) {
    const auto it = m_instances.find(id);
    if (it == m_instances.end()) return 0;
    const auto& mats = m_models.at(it->second.model)->data.materials;
    int painted = 0;
    for (size_t i = 0; i < mats.size(); ++i) {
        const PaintSlot slot = paintSlotOf(mats[i].name);
        if (slot == PaintSlot::None) continue;
        ++painted;
        if (slot == PaintSlot::Decal) setMaterialTexture(id, static_cast<int>(i), paint.decal);
        else setMaterialColor(id, static_cast<int>(i), paintColour(paint, slot));
    }
    m_instances.at(id).paint = paint;
    if (const InstanceId twin = m_instances.at(id).twin; twin && m_instances.count(twin)) m_instances.at(twin).paint = paint;
    return painted;
}

Paint ModelModule::paint(InstanceId id) const {
    const auto it = m_instances.find(id);
    return it == m_instances.end() ? Paint{} : it->second.paint;
}

uint32_t ModelModule::paintSlots(ModelId model) const {
    const auto it = m_models.find(model);
    if (it == m_models.end()) return 0;
    uint32_t slots = 0;
    for (const auto& m : it->second->data.materials)
        if (const PaintSlot s = paintSlotOf(m.name); s != PaintSlot::None) slots |= 1u << static_cast<unsigned>(s);
    return slots;
}

int ModelModule::materialIndex(ModelId model, std::string_view name) const {
    const auto it = m_models.find(model);
    if (it == m_models.end()) return -1;
    const auto& mats = it->second->data.materials;
    for (size_t i = 0; i < mats.size(); ++i)
        if (mats[i].name == name) return static_cast<int>(i);
    return -1;
}

bool ModelModule::setOpacity(InstanceId id, float opacity) {
    auto it = m_instances.find(id);
    if (it == m_instances.end()) return false;
    opacity = std::clamp(opacity, 0.0f, 1.0f);
    if (it->second.opacity == opacity) return true;
    const bool path = (shownOpacity(it->second) < 1.0f) != (std::min({ opacity, it->second.camAlpha, it->second.sightAlpha }) < 1.0f);
    it->second.opacity = opacity;
    if (path) refreshDrawEntry(it->second); // see-through copies stay on the CPU path
    return true;
}

bool ModelModule::setSightOpacity(InstanceId id, float opacity) {
    auto it = m_instances.find(id);
    if (it == m_instances.end()) return false;
    Instance& inst = it->second;
    opacity = std::isfinite(opacity) ? std::clamp(opacity, 0.0f, 1.0f) : 1.0f;
    if (inst.sightAlpha == opacity) return true;
    const bool before = shownOpacity(inst) < 1.0f;
    inst.sightAlpha = opacity;
    const bool shown = inst.wanted && opacity > 0.0f; // at 0: not drawn, no shadow (a hidden foe's shadow would tell)
    if (before != (shownOpacity(inst) < 1.0f) || shown != inst.visible) {
        inst.visible = shown;
        refreshDrawEntry(inst); // onto or off the blended path, or out of the draws
    }
    return true;
}

float ModelModule::sightOpacity(InstanceId id) const {
    const auto it = m_instances.find(id);
    return it != m_instances.end() ? it->second.sightAlpha : 1.0f;
}

uint32_t ModelModule::layers(InstanceId id) const {
    const auto it = m_instances.find(id);
    return it != m_instances.end() ? it->second.layers : 0u;
}

int ModelModule::setGlow(ModelId model, const std::string& material, const glm::vec3& emissive, const std::string& texture) {
    auto found = m_models.find(model);
    if (found == m_models.end()) return 0;
    LoadedModel& lm = *found->second;
    const glm::vec3 glow = glm::max(emissive, glm::vec3(0.0f));
    int changed = 0;
    for (size_t i = 0; i < lm.data.materials.size() && i < lm.materials.size(); ++i) {
        ModelMaterial& mat = lm.data.materials[i];
        if (!material.empty() && mat.name != material) continue;
        mat.emissive = glow;
        if (texture == kGlowOwnAlbedo) mat.emissiveTexture = mat.albedoTexture;
        else if (!texture.empty()) mat.emissiveTexture = texture;
        GpuMaterial& gm = lm.materials[i];
        gm.emissive = glow;
        // The set with this map at binding 4 (shared by every material with the same maps).
        const auto set = surfaceSetFor(mat.albedoTexture, mat.normalTexture, mat.roughnessTexture, mat.metallicTexture, true,
                                                  glow != glm::vec3(0.0f) ? mat.emissiveTexture : std::string());
        if (set != gm.textureSet) {
            gm.textureSet = set;
            if (auto f = m_feedbackBySet.find(set); f != m_feedbackBySet.end()) gm.feedback = f->second;
        }
        ++changed;
    }
    if (changed > 0) ++m_materialVersion;
    return changed;
}

ModelModule::GpuMaterial ModelModule::gpuMaterial(const ModelMaterial& mat) {
    GpuMaterial gm{ mat.baseColor, mat.metallic, mat.roughness,
                    surfaceSetFor(mat.albedoTexture, mat.normalTexture, mat.roughnessTexture, mat.metallicTexture, true,
                                  mat.emissive != glm::vec3(0.0f) ? mat.emissiveTexture : std::string()),
                    !mat.albedoTexture.empty(), mat.alphaTest && !mat.albedoTexture.empty() };
    gm.emissive = glm::max(mat.emissive, glm::vec3(0.0f));
    gm.opaque = mat.opaque;
    if (auto f = m_feedbackBySet.find(gm.textureSet); f != m_feedbackBySet.end()) gm.feedback = f->second;
    return gm;
}

bool ModelModule::setModelMaterial(ModelId model, int material, const ModelMaterial& values) {
    auto found = m_models.find(model);
    if (found == m_models.end()) return false;
    LoadedModel& lm = *found->second;
    if (material < 0 || size_t(material) >= lm.data.materials.size() || size_t(material) >= lm.materials.size()) return false;
    ModelMaterial& mat = lm.data.materials[size_t(material)];
    const std::string name = mat.name;
    mat = values;
    mat.name = name;
    lm.materials[size_t(material)] = gpuMaterial(mat);
    ++m_materialVersion;
    return true;
}

const ModelMaterial* ModelModule::fileMaterial(ModelId model, int material) const {
    const auto found = m_models.find(model);
    if (found == m_models.end() || material < 0 || size_t(material) >= found->second->fileMaterials.size()) return nullptr;
    return &found->second->fileMaterials[size_t(material)];
}

std::string ModelModule::storedModelName(ModelId model) const {
    const auto found = m_models.find(model);
    if (found == m_models.end() || !m_overrideName) return {};
    return m_overrideName(found->second->key);
}

void ModelModule::setMaterialOverrides(const ModelMaterialOverrides& overrides, std::function<std::string(const std::string&)> storedName,
                                       std::function<std::string(const std::string&)> resolve, bool applyToLoaded) {
    m_materialOverrides = overrides;
    m_overrideName = std::move(storedName);
    m_overrideResolve = std::move(resolve);
    if (!applyToLoaded) return;
    for (auto& [id, lm] : m_models) {
        if (lm->fileMaterials.size() != lm->data.materials.size()) continue;
        std::vector<ModelMaterial> mats = lm->fileMaterials;
        if (m_overrideName) m_materialOverrides.apply(m_overrideName(lm->key), mats, m_overrideResolve);
        for (size_t i = 0; i < mats.size() && i < lm->materials.size(); ++i) {
            const ModelMaterial& was = lm->data.materials[i];
            const ModelMaterial& now = mats[i];
            if (was.baseColor == now.baseColor && was.metallic == now.metallic && was.roughness == now.roughness && was.emissive == now.emissive &&
                was.albedoTexture == now.albedoTexture && was.normalTexture == now.normalTexture && was.roughnessTexture == now.roughnessTexture &&
                was.metallicTexture == now.metallicTexture && was.emissiveTexture == now.emissiveTexture && was.alphaTest == now.alphaTest &&
                was.opaque == now.opaque)
                continue;
            lm->data.materials[i] = now;
            lm->materials[i] = gpuMaterial(now);
            ++m_materialVersion;
        }
    }
}

void ModelModule::playAnimation(InstanceId id, int clip, bool loop, float speed) {
    auto it = m_instances.find(id);
    if (it == m_instances.end()) return;
    const ModelData& data = m_models[it->second.model]->data;
    Instance& inst = it->second;
    inst.player.reset(); // plain clips again
    inst.animSet.reset();
    inst.clip = (clip >= 0 && clip < static_cast<int>(data.animations.size())) ? clip : -1;
    inst.clipTime = 0.0f;
    inst.clipLoop = loop;
    inst.clipSpeed = speed;
    inst.clipStarted = inst.clip >= 0;
    if (inst.clip < 0) {
        for (size_t b = 0; b < data.bones.size(); ++b) inst.locals[b] = data.bones[b].localRest;
    }
    reassignPose(id, inst);
}

void ModelModule::setAnimationSpeed(InstanceId id, float speed) {
    auto it = m_instances.find(id);
    if (it == m_instances.end() || !std::isfinite(speed)) return;
    it->second.clipSpeed = speed;
}

void ModelModule::setSkinJiggle(InstanceId id, std::vector<SkinJiggleOffset> zones) {
    if (auto it = m_instances.find(id); it != m_instances.end()) {
        it->second.skinJiggle = std::move(zones);
        it->second.skinnedFrame = ~0ull;
    }
}

std::vector<glm::mat4>* ModelModule::boneLocals(InstanceId id) {
    auto it = m_instances.find(id);
    if (it == m_instances.end() || it->second.locals.empty()) return nullptr;
    if (!it->second.ownPose) {
        // Asked for to be edited: it plays on its own from now on.
        it->second.ownPose = true;
        reassignPose(id, it->second);
    }
    return &it->second.locals;
}

void ModelModule::setBoneWorldOverride(InstanceId id, std::vector<glm::mat4> world) {
    if (auto it = m_instances.find(id); it != m_instances.end()) {
        it->second.worldOverride = std::move(world);
        refreshDrawEntry(it->second);
        reassignPose(id, it->second);
    }
}

void ModelModule::setBoneCut(InstanceId id, std::vector<int> bones) {
    auto it = m_instances.find(id);
    if (it == m_instances.end()) return;
    it->second.cutBones = std::move(bones);
    reassignPose(id, it->second); // a cut body has a pose of its own
}

std::vector<int> ModelModule::boneCut(InstanceId id) const {
    auto it = m_instances.find(id);
    return it != m_instances.end() ? it->second.cutBones : std::vector<int>{};
}

void ModelModule::setBoneKeep(InstanceId id, int bone) {
    auto it = m_instances.find(id);
    if (it == m_instances.end()) return;
    it->second.keepBone = bone;
    reassignPose(id, it->second);
}

void ModelModule::cutForDrawing(const Instance& inst, std::vector<glm::mat4>& world) const {
    if (inst.cutBones.empty() && inst.keepBone < 0) return;
    const ModelData& data = m_models.at(inst.model)->data;
    std::vector<int> parents(data.bones.size());
    for (size_t b = 0; b < data.bones.size(); ++b) parents[b] = data.bones[b].parent;
    cutBoneWorld(parents, world, inst.cutBones, inst.keepBone);
}

void ModelModule::setPoseModifier(InstanceId id, PoseModifier modifier) {
    auto it = m_instances.find(id);
    if (it == m_instances.end()) return;
    it->second.modifier = std::move(modifier);
    it->second.modified.clear();
    reassignPose(id, it->second);
}

bool ModelModule::hasPoseModifier(InstanceId id) const {
    auto it = m_instances.find(id);
    return it != m_instances.end() && static_cast<bool>(it->second.modifier);
}

void ModelModule::reposeNow(InstanceId id) {
    auto it = m_instances.find(id);
    if (it == m_instances.end()) return;
    Instance& inst = it->second;
    if (!inst.modifier || !inst.worldOverride.empty() || inst.locals.empty()) return;
    inst.modified.clear();
    std::vector<glm::mat4> world = currentBoneWorld(inst);
    if (inst.modifierViews != ~0u || inst.shadowFromUnmodified) inst.unmodified = world;
    inst.modifier(world, 0.0f);
    inst.modified = std::move(world);
}

std::vector<glm::mat4> ModelModule::currentBoneWorld(const Instance& inst) const {
    const ModelData& data = m_models.at(inst.model)->data;
    if (inst.worldOverride.size() == data.bones.size()) return inst.worldOverride;
    if (inst.modified.size() == data.bones.size()) return inst.modified;
    std::vector<glm::mat4> world(data.bones.size());
    for (size_t b = 0; b < data.bones.size(); ++b) {
        int p = data.bones[b].parent;
        world[b] = p >= 0 ? world[static_cast<size_t>(p)] * inst.locals[b] : inst.locals[b];
    }
    return world;
}

bool ModelModule::hasBoneWorldOverride(InstanceId id) const {
    auto it = m_instances.find(id);
    return it != m_instances.end() && !it->second.worldOverride.empty();
}

std::vector<glm::mat4> ModelModule::animatedBoneWorld(InstanceId id) const {
    auto it = m_instances.find(id);
    if (it == m_instances.end()) return {};
    const Instance& inst = it->second.leader ? m_instances.at(it->second.leader) : it->second;
    const ModelData& data = m_models.at(inst.model)->data;
    if (inst.locals.size() != data.bones.size()) return {};
    std::vector<glm::mat4> world(data.bones.size());
    for (size_t b = 0; b < data.bones.size(); ++b) {
        const int p = data.bones[b].parent;
        world[b] = p >= 0 ? world[static_cast<size_t>(p)] * inst.locals[b] : inst.locals[b];
    }
    return world;
}

std::vector<glm::mat4> ModelModule::boneWorld(InstanceId id) const {
    auto it = m_instances.find(id);
    if (it == m_instances.end()) return {};
    return currentBoneWorld(it->second.leader ? m_instances.at(it->second.leader) : it->second); // a follower is posed as its leader
}

void ModelModule::setSway(InstanceId instance, float sway) {
    if (auto it = m_instances.find(instance); it != m_instances.end()) {
        it->second.sway = std::clamp(sway, 0.0f, 4.0f);
        syncGpuSlot(it->second);
    }
}

glm::vec4 ModelModule::windPush() const {
    const glm::vec2 w(m_wind.x, m_wind.z);
    const float speed = glm::length(w);
    const glm::vec2 dir = speed > 1e-4f ? w / speed : glm::vec2(1.0f, 0.0f);
    return glm::vec4(dir, speed, m_windTime);
}

void ModelModule::frameStart(const UpdateContext&) {
    // The see-through's layers (Lighting::seeThroughLayers): when they change, every GPU-culled copy's flag again.
    if (m_app && m_app->lighting().seeThroughLayers != m_seeThroughLayers) {
        m_seeThroughLayers = m_app->lighting().seeThroughLayers;
        for (auto& [id, inst] : m_instances)
            if (inst.gpuSlot >= 0) syncGpuSlot(inst);
    }
    // Only what moved since: every other instance's prevTransform already is its transform.
    for (InstanceId id : m_moved)
        if (auto it = m_instances.find(id); it != m_instances.end()) it->second.prevTransform = it->second.transform;
    m_moved.clear();
    ++m_moveEpoch;
    m_motionData.clear();
    m_motionBatches.clear();
    // Shared-pose copies nobody follows any more (kept a frame, so a crowd
    // switching between walk and idle doesn't make and drop them).
    std::vector<uint32_t> unfollowed;
    for (const auto& [key, leader] : m_leaders)
        if (!m_instances.at(leader).followers) unfollowed.push_back(leader);
    for (uint32_t leader : unfollowed) remove(leader);
}

namespace {
struct MotionInstancedPush {
    glm::mat4 current;
    glm::mat4 previous;
    glm::vec4 jitter;
    glm::vec4 windNow, windPrev;
};
struct MotionObjectPush {
    glm::mat4 model;    // with viewProj: the scene's own sum, so its depth test passes everywhere (G675)
    glm::mat4 viewProj;
    glm::mat4 previous;
    glm::vec4 jitter;
};
} // namespace

void ModelModule::recordMotionVectors(const Renderer::ObjectMotionPass& pass) {
    recordInstancedMotion(pass);
    if (m_singles.empty()) return;
    // Pushes 208 bytes: devices that only give the guaranteed 128 keep the camera's motion.
    if (m_app->gpu().maxPushConstantBytes() < sizeof(MotionObjectPush)) return;
    if (!m_motionPipe || m_motionPassOf != pass.pass.handle) {
        PipelineConfig c;
        // This frame's positions at binding 0, last frame's at binding 1.
        c.customVertexBindings = { { 0, sizeof(Vertex), false }, { 1, sizeof(Vertex), false } };
        c.customVertexAttributes = { { 0, 0, rhi::VertexFormat::Float3, static_cast<uint32_t>(offsetof(Vertex, position)) },
                                     { 4, 1, rhi::VertexFormat::Float3, static_cast<uint32_t>(offsetof(Vertex, position)) } };
        c.cullMode = rhi::CullMode::None;
        c.depthTestEnable = true; // only where this surface is the one the scene shows
        c.depthWriteEnable = false;
        c.pushConstantRange = { rhi::kVertex | rhi::kFragment, 0, sizeof(MotionObjectPush) };
        m_motionPipe = std::make_unique<Pipeline>(m_app->gpu(), pass.pass, "shaders/motion_objects.vert.spv", "shaders/motion_objects.frag.spv", c);
        m_motionPassOf = pass.pass.handle;
    }
    rhi::CommandList& list = *pass.list;
    m_motionPipe->bind(list);
    const uint32_t slot = pass.frameSlot % Renderer::kMaxFramesInFlight;
    const uint32_t prevSlot = (slot + Renderer::kMaxFramesInFlight - 1) % Renderer::kMaxFramesInFlight;
    // The main view's single draws (instanced batches are scattered, still things: the camera's motion is theirs).
    for (Instance* inst : m_singles) {
        if (!inst->deformed.empty()) continue; // deformed in world space by game code: no previous copy to compare
        const bool movedRigidly = inst->transform != inst->prevTransform;
        if (!movedRigidly && inst->skinned.empty()) continue; // still: the camera's motion is right
        const MotionObjectPush push{ inst->transform, pass.jitteredViewProj, pass.previousViewProj * inst->prevTransform, glm::vec4(pass.jitterNdc, 0.0f, 0.0f) };
        list.pushConstants(*m_motionPipe, rhi::kVertex | rhi::kFragment, 0, sizeof(push), &push);
        const LoadedModel& lm = *m_models[inst->model];
        size_t si = 0;
        for (const GpuMesh& gm : lm.meshes) {
            if (gm.skinned) {
                SkinnedBuffers& sb = drawnSkin(*inst, si++);
                if (!sb.indexCount || !sb.vertices[slot]) continue;
                // Last frame's skinned vertices where they were made, else this frame's (rigid motion only).
                const rhi::Buffer& prev = sb.vertices[prevSlot] ? *sb.vertices[prevSlot] : *sb.vertices[slot];
                list.bindVertexBuffer(0, sb.vertices[slot]->ref(), 0);
                list.bindVertexBuffer(1, prev.ref(), 0);
                list.bindIndexBuffer(sb.indices->ref(), 0, rhi::IndexType::U32);
                list.drawIndexed(sb.indexCount, 1, 0, 0, 0);
            } else {
                gm.mesh->bind(list); // binding 0 and the indices
                list.bindVertexBuffer(1, gm.mesh->vertexBuffer().ref(), 0); // a rigid mesh was the same last frame
                gm.mesh->draw(list);
            }
        }
    }
}

// Motion vectors for the instanced copies that move: grass and trees swaying
// in the wind, and batched copies a game moved (ENG-F14). One instanced draw
// per mesh part with each copy's now and last-frame matrices.
void ModelModule::recordInstancedMotion(const Renderer::ObjectMotionPass& pass) {
    if (m_motionBatches.empty()) return;
    if (m_app->gpu().maxPushConstantBytes() < sizeof(MotionInstancedPush)) return; // 176 bytes; such GPUs keep the camera's motion
    if (!m_motionInstancedPipe || m_motionInstancedPassOf != pass.pass.handle) {
        PipelineConfig c;
        c.customVertexBindings = { { 0, sizeof(Vertex), false }, { 1, sizeof(MotionInstanceGpu), true } };
        c.customVertexAttributes = { { 0, 0, rhi::VertexFormat::Float3, static_cast<uint32_t>(offsetof(Vertex, position)) } };
        for (uint32_t k = 0; k < 4; ++k) {
            c.customVertexAttributes.push_back({ 1 + k, 1, rhi::VertexFormat::Float4, static_cast<uint32_t>(offsetof(MotionInstanceGpu, now) + sizeof(glm::vec4) * k) });
            c.customVertexAttributes.push_back({ 5 + k, 1, rhi::VertexFormat::Float4, static_cast<uint32_t>(offsetof(MotionInstanceGpu, prev) + sizeof(glm::vec4) * k) });
        }
        c.customVertexAttributes.push_back({ 9, 1, rhi::VertexFormat::Float4, static_cast<uint32_t>(offsetof(MotionInstanceGpu, sway)) });
        c.cullMode = rhi::CullMode::None;
        c.depthTestEnable = true;
        c.depthWriteEnable = false;
        c.pushConstantRange = { rhi::kVertex | rhi::kFragment, 0, sizeof(MotionInstancedPush) };
        m_motionInstancedPipe = std::make_unique<Pipeline>(m_app->gpu(), pass.pass, "shaders/motion_instanced.vert.spv", "shaders/motion_objects.frag.spv", c);
        m_motionInstancedPassOf = pass.pass.handle;
    }
    const uint32_t slot = pass.frameSlot % Renderer::kMaxFramesInFlight;
    auto& buf = m_motionInstances[slot];
    const size_t bytes = sizeof(MotionInstanceGpu) * m_motionData.size();
    if (!buf || buf->size() < bytes) {
        if (buf) m_app->retire(std::move(buf)); // a frame in flight may still read it
        buf = m_app->gpu().createBuffer({ std::max<size_t>(bytes * 2, sizeof(MotionInstanceGpu) * 256), rhi::kVertexBuffer, rhi::Memory::Upload });
    }
    buf->upload(m_motionData.data(), bytes);
    rhi::CommandList& list = *pass.list;
    m_motionInstancedPipe->bind(list);
    const MotionInstancedPush push{ pass.jitteredViewProj, pass.previousViewProj, glm::vec4(pass.jitterNdc, 0.0f, 0.0f), windPush(), m_windPrevPush };
    list.pushConstants(*m_motionInstancedPipe, rhi::kVertex | rhi::kFragment, 0, sizeof(push), &push);
    for (const MotionBatch& b : m_motionBatches) {
        const LoadedModel& lm = *m_models[b.model];
        list.bindVertexBuffer(1, buf->ref(), sizeof(MotionInstanceGpu) * b.first);
        auto leader = b.leader ? m_instances.find(b.leader) : m_instances.end();
        size_t si = 0;
        for (const GpuMesh& gm : lm.meshes) {
            if (gm.skinned && leader != m_instances.end()) {
                // Shared-pose followers: the leader's skinned vertices, each moved by its own matrices.
                SkinnedBuffers& sb = leader->second.skinned[si++];
                if (!sb.indexCount || !sb.vertices[slot]) continue;
                list.bindVertexBuffer(0, sb.vertices[slot]->ref(), 0);
                list.bindIndexBuffer(sb.indices->ref(), 0, rhi::IndexType::U32);
                list.drawIndexed(sb.indexCount, b.count, 0, 0, 0);
                continue;
            }
            if (gm.skinned || !gm.mesh) continue;
            gm.mesh->bind(list); // binding 0 and the indices (full detail: a far copy on a lower level differs by a hair)
            gm.mesh->drawInstanced(list, b.count);
        }
    }
}

void ModelModule::update(const UpdateContext& ctx) {
    m_windPrevPush = windPush(); // what last frame's draw swayed with: the motion vectors' "before"
    m_windTime = std::fmod(m_windTime + ctx.dt, 3600.0f); // the waves' clock; wraps long before float precision suffers
    advanceFades(ctx.dt);
    m_camFadeDt = ctx.dt;
    // The project's clip edits changed (the editor's clip viewer): onto every set made, then the players' lengths.
    if (watch::animEditsGeneration() != m_animEditsSeen) {
        m_animEditsSeen = watch::animEditsGeneration();
        static const AnimEdits none;
        const AnimEdits& edits = watch::animEdits() ? *watch::animEdits() : none;
        for (auto& [id, lm] : m_models)
            if (lm->animSet) applyAnimEdits(*lm->animSet, lm->data, edits);
        for (auto& [id, inst] : m_instances)
            if (inst.player) inst.player->refreshClipLengths();
    }
    // GPU culling's copies fade on the GPU by the same step (khy::advanceLodFade's dt / seconds, made here once).
    m_gpuFadeStep = m_lodFade > 0.0f ? std::max(ctx.dt, 0.0f) / m_lodFade : 1.0f;
    advanceClips(ctx);
    // G677 r2 (BUILD 23ff9c932 town1_props: one 153 ms frame, 133.9 ms of it Models.update, when the first tree with a card
    // came into range [theory: the card pipeline made then, ~110 ms, the other first sights 20 ms each]): the card pipeline
    // is made on the first update, under the engine's start cover, not in the frame a card is first wanted.
    // KHY_OPTION_IMPOSTOR_PREWARM=off: made with the first card (before).
    if (!m_impostorPrewarmed) {
        m_impostorPrewarmed = true;
        const char* pre = dev::env("KHY_OPTION_IMPOSTOR_PREWARM");
        if (m_impostors && m_app && !(pre && std::string_view(pre) == "off")) impostorPipelineReady(true);
    }
    // Task 194b: a busy scene draws full detail less far (graphics.lodBusyCopies, khy::busySceneLodBias).
    m_lodBiasNow = busySceneLodBias(m_lodBias, m_instances.size(), m_lodBusyCopies);
    // Levels of detail are made the first time an instance of a model is small enough to want one, here, between
    // frames (the upload waits for the GPU): a hitch of a few milliseconds once per big model.
    // G402 (biomes PC n106: one 63 ms Models update as the flight reached the next biome): every model that came into
    // range that frame built its levels at once. KHY_LOD_BUILDS_PER_FRAME (default 1, 0 = no limit) spreads them over
    // the next frames; a model still waiting is drawn at full detail meanwhile, so nothing looks different.
    static const int lodBuildsPerFrame = [] {
        const char* v = dev::env("KHY_LOD_BUILDS_PER_FRAME");
        return v && *v ? std::max(0, std::atoi(v)) : 1;
    }();
    if (m_autoLod && !m_lodSwitch.empty()) {
        const Camera& cam = m_app->camera();
        const float tanHalf = std::tan(glm::radians(cam.fovDegrees) * 0.5f);
        int built = 0;
        for (const auto& group : m_drawGroups.groups()) {
            if (lodBuildsPerFrame > 0 && built >= lodBuildsPerFrame) break;
            LoadedModel& lm = *m_models.at(static_cast<uint32_t>(group.key.model));
            for (Instance* member : group.members) {
                if (lm.lodsBuilt) break; // built (now or before): the rest of the group needn't be looked at
                const Instance& inst = *member;
                if (!inst.visible) continue;
                const glm::vec3 centre = glm::vec3(inst.transform * glm::vec4(0.5f * (lm.data.boundsMin + lm.data.boundsMax), 1.0f));
                const float radius = 0.5f * glm::length(lm.data.boundsMax - lm.data.boundsMin) * instanceScale(inst.transform);
                if (lodScreenHeight(radius, glm::length(centre - cam.position), tanHalf) * m_lodBiasNow < m_lodSwitch.front() * 1.3f) {
                    ensureLods(lm);
                    ++built;
                }
            }
        }
    }
    // Facial animation: each rig eases its expressions, and a changed face is applied as morph weights.
    for (auto& [id, rigged] : m_rigged) {
        Instance& inst = *rigged;
        if (!inst.face) continue;
        inst.face->update(ctx.dt);
        if (inst.face->version() != inst.faceVersion) {
            inst.faceVersion = inst.face->version();
            if (!inst.clipMorphed) setMorphWeights(id, inst.face->weights()); // else clipMorphs adds the face to the clip's
        }
    }
    // Procedural layers on top of whatever the clip left.
    // By index: a modifier is game code, and may spawn or remove instances.
    for (size_t r = 0; r < m_rigged.size(); ++r) {
        Instance& inst = *m_rigged[r].second;
        if (!inst.modifier || !inst.worldOverride.empty() || inst.locals.empty()) continue;
        inst.modified.clear();
        std::vector<glm::mat4> world = currentBoneWorld(inst);
        if (inst.modifierViews != ~0u || inst.shadowFromUnmodified) inst.unmodified = world; // the twin's pose (setModifierViews, setShadowFromUnmodified)
        inst.modifier(world, ctx.dt);
        inst.modified = std::move(world);
    }
    syncTwins();
}

void ModelModule::setModifierViews(InstanceId id, uint32_t views) {
    auto it = m_instances.find(id);
    if (it == m_instances.end() || it->second.isTwin) return;
    it->second.modifierViews = views;
    if (views != ~0u) {
        if (std::find(m_viewLimited.begin(), m_viewLimited.end(), id) == m_viewLimited.end()) m_viewLimited.push_back(id);
        return;
    }
    it->second.drawViews = ~0u;
    it->second.unmodified.clear();
    if (const InstanceId twin = it->second.twin) {
        it->second.twin = 0;
        remove(twin);
    }
    m_viewLimited.erase(std::remove(m_viewLimited.begin(), m_viewLimited.end(), id), m_viewLimited.end());
}

void ModelModule::setShadowFromUnmodified(InstanceId id, bool on) {
    auto it = m_instances.find(id);
    if (it == m_instances.end() || it->second.isTwin || it->second.shadowFromUnmodified == on) return;
    it->second.shadowFromUnmodified = on;
    if (on) {
        if (std::find(m_viewLimited.begin(), m_viewLimited.end(), id) == m_viewLimited.end()) m_viewLimited.push_back(id);
        return;
    }
    it->second.shadowTwin = false;
    if (it->second.modifierViews == ~0u) setModifierViews(id, ~0u); // (drops the twin and the list entry, as before)
}

uint32_t ModelModule::drawnInViews(InstanceId id) const {
    auto it = m_instances.find(id);
    return it == m_instances.end() ? 0u : it->second.drawViews;
}

ModelModule::ViewSplit ModelModule::splitViews(uint32_t modifierViews, size_t viewCount, bool posed) {
    if (viewCount < 2 || !posed || modifierViews == ~0u) return {};
    return { modifierViews, ~modifierViews };
}

// setModifierViews: while the screen is split, the copy is drawn only in its modifier's views and a twin, posed as the
// clip has it (the pose before the modifier), in the others. One view: the copy everywhere, the twin hidden.
void ModelModule::syncTwins() {
    if (m_viewLimited.empty()) return;
    const size_t viewCount = m_app ? m_app->views().size() : 1;
    for (size_t i = 0; i < m_viewLimited.size(); ++i) {
        const InstanceId id = m_viewLimited[i];
        auto it = m_instances.find(id);
        if (it == m_instances.end()) {
            m_viewLimited.erase(m_viewLimited.begin() + std::ptrdiff_t(i--));
            continue;
        }
        // The modifier didn't run (a ragdoll's override drives it): nothing to split.
        const bool posed = it->second.unmodified.size() == it->second.modified.size() && !it->second.unmodified.empty() &&
                           it->second.worldOverride.empty();
        ViewSplit how = splitViews(it->second.modifierViews, viewCount, posed);
        // setShadowFromUnmodified with no split: the twin is drawn in no view and only casts the shadow (renderShadow)
        const bool shadowTwin = !how.twin && posed && it->second.shadowFromUnmodified;
        it->second.shadowTwin = shadowTwin;
        if (shadowTwin) how = { ~0u, 0u };
        if (!how.twin && !shadowTwin) {
            it->second.drawViews = ~0u;
            if (it->second.twin) setVisible(it->second.twin, false);
            continue;
        }
        if (!it->second.twin || !m_instances.count(it->second.twin)) {
            const InstanceId twin = spawn(it->second.model, it->second.transform);
            if (!twin) continue;
            it = m_instances.find(id); // spawning may have moved things round
            it->second.twin = twin;
            m_instances.at(twin).isTwin = true;
        }
        Instance& inst = it->second;
        Instance& t = m_instances.at(inst.twin);
        inst.drawViews = how.copy;
        t.drawViews = how.twin;
        if (t.transform != inst.transform) setTransform(inst.twin, inst.transform);
        if (t.tint != inst.tint) setTint(inst.twin, inst.tint);
        if (t.textureOverridePath != inst.textureOverridePath) setTextureOverride(inst.twin, inst.textureOverridePath);
        // the copy's own material colours (setMaterialColor: Chaos Buddies' team colours) go to the twin too; a twin made
        // after the colours were set showed the model's own (the mannequin's orange) in the other player's view
        if (t.materialColors != inst.materialColors || t.materialTexturePaths != inst.materialTexturePaths) {
            t.materialColors = inst.materialColors;
            t.materialTextures = inst.materialTextures;
            t.materialTexturePaths = inst.materialTexturePaths;
            t.paint = inst.paint;
            refreshDrawEntry(t);
        }
        if (t.visible != inst.visible) setVisible(inst.twin, inst.visible);
        t.cutBones = inst.cutBones; // a limb cut off is gone in every view (task 177)
        t.keepBone = inst.keepBone;
        setBoneWorldOverride(inst.twin, inst.unmodified);
    }
}

std::vector<ModelModule::Instance*> ModelModule::sitOutOfView(uint32_t view, bool shadow) {
    std::vector<Instance*> out;
    if (m_viewLimited.empty() || view >= 32) return out;
    auto hide = [&](Instance& inst) {
        if (!inst.visible) return;
        inst.visible = false;
        out.push_back(&inst);
    };
    auto sitOut = [&](InstanceId id) {
        auto it = m_instances.find(id);
        if (it == m_instances.end() || (it->second.drawViews & (1u << view))) return;
        hide(it->second);
    };
    for (InstanceId id : m_viewLimited) {
        auto it = m_instances.find(id);
        if (it == m_instances.end()) continue;
        // setShadowFromUnmodified: in a shadow pass the copy (head folded) sits out and its twin (head and all) casts
        if (shadow && it->second.shadowTwin) {
            hide(it->second);
            continue;
        }
        sitOut(id);
        if (it->second.twin) sitOut(it->second.twin);
    }
    return out;
}

void ModelModule::addClipEvent(ModelId model, int clip, float seconds, const std::string& name) {
    auto it = m_models.find(model);
    if (it == m_models.end() || clip < 0 || clip >= static_cast<int>(it->second->data.animations.size())) return;
    LoadedModel& lm = *it->second;
    if (lm.clipEvents.size() < lm.data.animations.size()) lm.clipEvents.resize(lm.data.animations.size());
    addAnimEvent(lm.clipEvents[static_cast<size_t>(clip)], std::max(0.0f, seconds), name);
}

void ModelModule::clearClipEvents(ModelId model, int clip) {
    auto it = m_models.find(model);
    if (it == m_models.end()) return;
    std::vector<std::vector<AnimEvent>>& events = it->second->clipEvents;
    if (clip < 0) events.clear();
    else if (clip < static_cast<int>(events.size())) events[static_cast<size_t>(clip)].clear();
}

std::shared_ptr<AnimationSet> ModelModule::animationSet(ModelId model) {
    auto it = m_models.find(model);
    if (it == m_models.end() || it->second->data.bones.empty()) return nullptr;
    LoadedModel& lm = *it->second;
    if (!lm.animSet) {
        lm.animSet = std::make_shared<AnimationSet>(lm.data);
        lm.animSet->compress(AnimCompressionOptions{}); // within 0.5 mm and 0.05 degrees, about 9x smaller (docs/ANIMATION_COMPRESSION.md)
        if (watch::animEdits()) applyAnimEdits(*lm.animSet, lm.data, *watch::animEdits()); // the project's clip edits (khy/AnimEdits.h)
    }
    return lm.animSet;
}

void ModelModule::setBoneAliases(ModelId model, std::unordered_map<std::string, std::string> aliases) {
    if (auto it = m_models.find(model); it != m_models.end()) it->second->boneAliases = std::move(aliases);
}

const std::unordered_map<std::string, std::string>& ModelModule::boneAliases(ModelId model) const {
    static const std::unordered_map<std::string, std::string> none;
    auto it = m_models.find(model);
    return it == m_models.end() ? none : it->second->boneAliases;
}

AnimPlayer* ModelModule::animPlayer(InstanceId id) {
    auto it = m_instances.find(id);
    if (it == m_instances.end() || it->second.locals.empty()) return nullptr;
    Instance& inst = it->second;
    if (!inst.player) {
        inst.animSet = animationSet(inst.model);
        if (!inst.animSet) return nullptr;
        inst.player = std::make_shared<AnimPlayer>(*inst.animSet);
        inst.clip = -1; // the player poses it now, never a shared clip
        reassignPose(id, inst);
    }
    return inst.player.get();
}

AnimPlayer* ModelModule::findAnimPlayer(InstanceId id) const {
    auto it = m_instances.find(id);
    return it == m_instances.end() ? nullptr : it->second.player.get();
}

std::vector<std::pair<ModelModule::InstanceId, AnimPlayer*>> ModelModule::animatedInstances() const {
    std::vector<std::pair<InstanceId, AnimPlayer*>> out;
    for (const auto& [id, inst] : m_instances)
        if (inst.player) out.emplace_back(id, inst.player.get());
    std::sort(out.begin(), out.end(), [](const auto& a, const auto& b) { return a.first < b.first; });
    return out;
}

void ModelModule::setFeetAboveFloor(InstanceId id, bool on) {
    auto it = m_instances.find(id);
    if (it == m_instances.end()) return;
    it->second.feetAboveFloor = on;
    if (!on) it->second.floorLift = 0.0f;
}

bool ModelModule::feetAboveFloor(InstanceId id) const {
    auto it = m_instances.find(id);
    return it != m_instances.end() && it->second.feetAboveFloor;
}

float ModelModule::floorLift(InstanceId id) const {
    auto it = m_instances.find(id);
    return it != m_instances.end() ? it->second.floorLift : 0.0f;
}

void ModelModule::releaseAnimPlayer(InstanceId id) {
    auto it = m_instances.find(id);
    if (it == m_instances.end() || !it->second.player) return;
    it->second.player.reset();
    it->second.animSet.reset();
}

void ModelModule::advanceClips(const UpdateContext& ctx) {
    m_clipEvents.clear();
    m_playerEvents.clear();
    // Clips keep playing under a world override: a stand-up blends the
    // override from the ragdoll pose to boneLocals(), which has to move.
    for (auto& [id, rigged] : m_rigged) {
        Instance& inst = *rigged;
        if (inst.player) {
            // Callbacks in update() are game code: they may touch other
            // instances, but not remove this one (they run from here).
            std::shared_ptr<AnimPlayer> player = inst.player;
            player->update(ctx.dt);
            poseToLocals(player->pose(), inst.locals);
            inst.floorLift = 0.0f;
            if (inst.feetAboveFloor) { // no toes or heels under the floor from a blend (task 46d-e)
                LoadedModel& lm = *m_models[inst.model];
                if (!lm.footFloor) lm.footFloor = std::make_shared<const FootFloor>(lm.data);
                bool standing = true; // not while a clip that leaves the floor plays (swimming, hanging)
                for (int l = 0; l < player->layerCount() && standing; ++l) {
                    const AnimLayer& layer = player->layer(l);
                    if (layer.weight() <= 0.1f) continue;
                    for (const AnimState* s : layer.states())
                        if (s->kind() == AnimState::Kind::Clip && s->weight() > 0.1f && lm.footFloor->offFloor(s->clip())) standing = false;
                }
                if (standing) inst.floorLift = lm.footFloor->lift(lm.data, inst.locals);
            }
            clipMorphs(id, inst);
            for (const AnimPlayer::Fired& f : player->events()) m_playerEvents.push_back({id, f.state, f.key, f.name, f.end});
            continue;
        }
        if (inst.clip < 0) continue;
        const LoadedModel& lm = *m_models[inst.model];
        const ModelAnimation& anim = lm.data.animations[static_cast<size_t>(inst.clip)];
        if (static_cast<size_t>(inst.clip) < lm.clipEvents.size() && !lm.clipEvents[static_cast<size_t>(inst.clip)].empty()) {
            m_passedEvents.clear();
            passedEvents(lm.clipEvents[static_cast<size_t>(inst.clip)], inst.clipTime, std::max(0.0f, ctx.dt * inst.clipSpeed), anim.duration,
                         inst.clipLoop, inst.clipStarted, m_passedEvents);
            for (const AnimEvent* e : m_passedEvents) m_clipEvents.push_back({id, inst.clip, e->name});
        }
        // The events placed on the clip in the editor (khy/AnimEdits.h ClipEventMark), by the clip's name.
        if (const std::shared_ptr<const AnimEdits>& edits = watch::animEdits(); edits)
            if (const ClipEdit* e = edits->clip(anim.name); e && !e->events.empty()) {
                const float rate = anim.sampleRate > 0.0f ? anim.sampleRate : 30.0f;
                m_editEvents.clear();
                for (const ClipEventMark& v : e->events) m_editEvents.push_back({v.frame / rate, v.name});
                m_passedEvents.clear();
                passedEvents(m_editEvents, inst.clipTime, std::max(0.0f, ctx.dt * inst.clipSpeed), anim.duration, inst.clipLoop,
                             inst.clipStarted, m_passedEvents);
                for (const AnimEvent* ev : m_passedEvents) m_clipEvents.push_back({id, inst.clip, ev->name});
            }
        inst.clipStarted = false;
        inst.clipTime += ctx.dt * inst.clipSpeed;
        if (inst.clipTime > anim.duration) inst.clipTime = inst.clipLoop && anim.duration > 0.0f ? std::fmod(inst.clipTime, anim.duration) : anim.duration;
        if (inst.leader) continue; // posed by its leader: its events above, no pose of its own
        // Linear blend between the two nearest sampled frames.
        float f = inst.clipTime * anim.sampleRate;
        size_t f0 = std::min(static_cast<size_t>(f), anim.frames.size() - 1);
        size_t f1 = std::min(f0 + 1, anim.frames.size() - 1);
        float t = f - static_cast<float>(f0);
        for (size_t b = 0; b < inst.locals.size(); ++b) {
            inst.locals[b] = anim.frames[f0][b] * (1.0f - t) + anim.frames[f1][b] * t;
        }
        clipMorphs(id, inst);
    }
}

void ModelModule::clipMorphs(InstanceId id, Instance& inst) {
    const ModelData& data = m_models.at(inst.model)->data;
    std::map<std::string, float> weights;
    // Adds clip `c` at `time` seconds, scaled by `scale`.
    auto add = [&](int c, float time, bool loop, float scale) {
        if (c < 0 || static_cast<size_t>(c) >= data.animations.size() || scale <= 0.0f) return;
        const ModelAnimation& a = data.animations[static_cast<size_t>(c)];
        if (a.morphFrames.empty()) return;
        if (a.duration > 0.0f) time = loop ? std::fmod(std::max(time, 0.0f), a.duration) : std::clamp(time, 0.0f, a.duration);
        const float f = time * a.sampleRate;
        const size_t f0 = std::min(static_cast<size_t>(std::max(f, 0.0f)), a.morphFrames.size() - 1), f1 = std::min(f0 + 1, a.morphFrames.size() - 1);
        const float u = std::clamp(f - static_cast<float>(f0), 0.0f, 1.0f);
        for (size_t k = 0; k < a.morphNames.size(); ++k)
            weights[a.morphNames[k]] += scale * (a.morphFrames[f0][k] * (1.0f - u) + a.morphFrames[f1][k] * u);
    };
    if (inst.player) {
        // The clip states on each layer (not the ones inside a mixer), by their weight.
        for (int l = 0; l < inst.player->layerCount(); ++l) {
            AnimLayer& layer = inst.player->layer(l);
            for (const AnimState* s : layer.states())
                if (s->kind() == AnimState::Kind::Clip) add(s->clip(), s->time(), s->loop, layer.weight() * s->weight());
        }
    } else if (inst.clip >= 0) {
        add(inst.clip, inst.clipTime, inst.clipLoop, 1.0f);
    }
    // A face rig (face.* in Lua: expressions, blinks, lip sync) and a clip with blend shapes (a face capture take,
    // G893) both show: the clip's weights go on top of the rig's, as the face's last frame left them. Before, the rig
    // made the clip's shapes do nothing at all.
    const std::map<std::string, float>* rig = inst.face ? &inst.face->weights() : nullptr;
    if (weights.empty()) {
        if (inst.clipMorphed) setMorphWeights(id, rig ? *rig : std::map<std::string, float>{});
        inst.clipMorphed = false;
        return;
    }
    if (rig)
        for (const auto& [name, w] : *rig) weights[name] = std::min(1.0f, weights[name] + w);
    inst.clipMorphed = true;
    setMorphWeights(id, weights);
}

void ModelModule::setDeformedVertices(InstanceId id, const std::vector<std::vector<glm::vec3>>& positions,
                                      const std::vector<std::vector<glm::vec3>>& normals, bool modelSpace) {
    auto it = m_instances.find(id);
    if (it == m_instances.end()) return;
    Instance& inst = it->second;
    if (positions.empty()) {
        // Back to the model's own mesh: frames in flight may still draw the
        // deformed buffers, so they go once those frames are done.
        if (m_app && !inst.deformed.empty())
            m_app->retire(std::shared_ptr<void>(std::make_shared<std::vector<SkinnedBuffers>>(std::move(inst.deformed))));
        inst.deformed.clear();
        inst.deformedInModelSpace = false;
        inst.lightmapSet = {};
        inst.lightmapFile.clear();
        refreshDrawEntry(inst);
        reassignPose(id, inst);
        return;
    }
    inst.deformedInModelSpace = modelSpace;
    const LoadedModel& lm = *m_models[inst.model];
    if (inst.deformed.empty()) {
        // First use: CPU mirror + one vertex buffer per frame in flight per
        // mesh part (same scheme as skinned meshes), index buffer shared.
        for (const ModelMesh& src : lm.data.meshes) {
            SkinnedBuffers sb;
            sb.cpu.resize(src.vertices.size());
            for (size_t v = 0; v < src.vertices.size(); ++v) {
                sb.cpu[v] = toVertex(src.vertices[v]);
            }
            for (auto& vb : sb.vertices)
                vb = m_app->gpu().createBuffer({ sizeof(Vertex) * std::max<size_t>(1, src.vertices.size()), rhi::kVertexBuffer, rhi::Memory::Upload });
            sb.indices = m_app->gpu().createBuffer({ std::max<size_t>(1, src.indices.size()) * sizeof(uint32_t), rhi::kIndexBuffer, rhi::Memory::Device },
                                                   src.indices.data());
            sb.indexCount = static_cast<uint32_t>(src.indices.size());
            inst.deformed.push_back(std::move(sb));
        }
    }
    for (size_t m = 0; m < inst.deformed.size() && m < positions.size(); ++m) {
        SkinnedBuffers& sb = inst.deformed[m];
        const size_t n = std::min(sb.cpu.size(), positions[m].size());
        for (size_t v = 0; v < n; ++v) {
            sb.cpu[v].position = positions[m][v];
            if (m < normals.size() && v < normals[m].size()) sb.cpu[v].normal = normals[m][v];
        }
    }
    ++inst.deformVersion;
    refreshDrawEntry(inst);
    reassignPose(id, inst);
}

bool ModelModule::setLightmap(InstanceId id, const std::vector<LightmappedPart>& parts, const std::string& maskFile) {
    auto it = m_instances.find(id);
    if (it == m_instances.end() || !m_app) return false;
    Instance& inst = it->second;
    const LoadedModel& lm = *m_models[inst.model];
    if (parts.size() != lm.data.meshes.size()) return false;
    for (const ModelMesh& mesh : lm.data.meshes)
        if (mesh.skinned) return false; // it moves: baked light would be wrong as soon as it does
    for (const LightmappedPart& part : parts)
        if (part.lightmapUv.size() != part.vertices.size()) return false;
    const rhi::BindGroup mask = lightmapSetFor(maskFile, false);
    if (!mask) return false;
    if (!inst.deformed.empty()) setDeformedVertices(id, {}, {}); // its own deformation goes (frames in flight keep theirs)
    for (const LightmappedPart& part : parts) {
        SkinnedBuffers sb;
        sb.cpu.reserve(part.vertices.size());
        // The colour slot carries the lightmap uv here (model.vert passes it on when material.z < 0, see
        // drawInstanceParts), not the overlay's rest position: a lightmapped copy draws no grid overlay.
        for (size_t v = 0; v < part.vertices.size(); ++v) {
            Vertex out = toVertex(part.vertices[v]);
            out.color = glm::vec3(part.lightmapUv[v], 0.0f);
            sb.cpu.push_back(out);
        }
        for (auto& vb : sb.vertices)
            vb = m_app->gpu().createBuffer({ sizeof(Vertex) * std::max<size_t>(1, sb.cpu.size()), rhi::kVertexBuffer, rhi::Memory::Upload });
        sb.indices = m_app->gpu().createBuffer({ std::max<size_t>(1, part.indices.size()) * sizeof(uint32_t), rhi::kIndexBuffer, rhi::Memory::Device },
                                               part.indices.data());
        sb.indexCount = static_cast<uint32_t>(part.indices.size());
        inst.deformed.push_back(std::move(sb));
    }
    inst.deformedInModelSpace = true;
    inst.lightmapSet = mask;
    inst.lightmapFile = maskFile;
    ++inst.deformVersion;
    refreshDrawEntry(inst);
    reassignPose(id, inst);
    return true;
}

void ModelModule::clearLightmap(InstanceId id) {
    auto it = m_instances.find(id);
    if (it == m_instances.end() || !it->second.lightmapSet) return;
    setDeformedVertices(id, {}, {});
}

ModelModule::LightmapTexture::~LightmapTexture() {
    if (gpu && set.handle) gpu->releaseBindGroup(set);
}

rhi::BindGroup ModelModule::lightmapSetFor(const std::string& file, bool reload) {
    auto it = m_lightmaps.find(file);
    if (it != m_lightmaps.end() && !reload) return it->second->set;
    auto entry = std::make_shared<LightmapTexture>();
    try {
        // Linear data: the mask holds shares (0..1), not colours (khy::writeLightmaskPng).
        entry->texture = std::make_unique<Texture>(m_app->gpu(), file, Texture::LinearData{});
        entry->set = m_app->gpu().createBindGroup(m_app->materialTextureLayout());
        if (!entry->set.handle) return {};
        entry->gpu = &m_app->gpu();
        const rhi::BindingWrite write{ .binding = 0, .texture = entry->texture->ref() };
        m_app->gpu().writeBindGroup(entry->set, m_app->materialTextureLayout(), { &write, 1 });
    } catch (const std::exception& e) {
        log::get("Models")->warn("lightmap '{}' failed to load ({})", file, e.what());
        return {};
    }
    if (it != m_lightmaps.end()) {
        // Frames in flight may still draw with the old one: it goes once they are done. Every copy on it moves over.
        const rhi::BindGroup old = it->second->set;
        m_app->retire(std::shared_ptr<void>(it->second));
        for (auto& [id, inst] : m_instances)
            if (inst.lightmapSet == old) inst.lightmapSet = entry->set;
        it->second = entry;
    } else {
        m_lightmaps.emplace(file, entry);
    }
    return entry->set;
}

std::string ModelModule::lightmapOf(InstanceId id) const {
    auto it = m_instances.find(id);
    return it == m_instances.end() ? std::string() : it->second.lightmapFile;
}

std::string ModelModule::bakeLightmaps(const std::vector<InstanceId>& ids, const LightmapBakeRequest& request) {
    if (ids.empty()) return "no models to bake";
    if (request.maskFile.empty()) return "no file to write the lightmap to";
    std::vector<LightmapMesh> meshes;
    std::vector<const ModelData*> models;
    for (InstanceId id : ids) {
        auto it = m_instances.find(id);
        if (it == m_instances.end()) return "no model copy " + std::to_string(id);
        const ModelData& data = m_models[it->second.model]->data;
        for (const ModelMesh& mesh : data.meshes)
            if (mesh.skinned) return "model copy " + std::to_string(id) + " has skinned parts: it moves, so it is not baked";
        meshes.push_back(lightmapMesh(data, it->second.transform));
        models.push_back(&data);
    }
    // Row 87 round 3: drawing a baked one again uses the layout the bake kept beside it (lightmapLayoutFile) when every
    // mesh still fits it: unwrapping all of them again took about 40 s on the CB arena, the game frozen meanwhile.
    LightmapLayout layout;
    bool kept = false;
    if (request.reuse) {
        std::vector<LightmapLayoutSize> sizes;
        if (readLightmapLayout(lightmapLayoutFile(request.maskFile), layout, sizes) && sizes.size() == meshes.size()) {
            kept = true;
            for (size_t k = 0; k < meshes.size() && kept; ++k) kept = layoutFits(sizes[k], meshes[k]);
        }
    }
    if (!kept) layout = layoutLightmap(meshes, request.layout);
    if (!layout.error.empty()) return layout.error;
    if (request.reuse) {
        std::error_code ec;
        if (!std::filesystem::is_regular_file(request.maskFile, ec)) return "no lightmap " + request.maskFile + " baked yet";
    } else {
        LightmapImage mask = bakeLightmask(meshes, layout, request.sunDirection, request.bake);
        dilateLightmap(mask, request.dilate);
        if (!writeLightmaskPng(mask, request.maskFile)) return "could not write " + request.maskFile;
        if (!writeLightmapLayout(lightmapLayoutFile(request.maskFile), layout, meshes))
            log::get("Models")->warn("lightmap: {} could not be written: the game will unwrap the copies again to draw them (slow)",
                                     lightmapLayoutFile(request.maskFile).string());
    }
    std::vector<std::vector<LightmappedPart>> parts(ids.size());
    for (size_t k = 0; k < ids.size(); ++k) {
        parts[k] = lightmappedParts(*models[k], meshes[k], layout.meshes[k]);
        if (parts[k].empty()) return "model copy " + std::to_string(ids[k]) + ": its parts did not come back from the unwrap";
    }
    // A mask baked again under the same name: the copies baked before with it (not in this bake) go back to their own
    // meshes, as their place in the old atlas is gone; then the new picture replaces the old one.
    std::vector<InstanceId> stale;
    for (const auto& [id, inst] : m_instances)
        if (inst.lightmapFile == request.maskFile && std::find(ids.begin(), ids.end(), id) == ids.end()) stale.push_back(id);
    for (InstanceId id : stale) clearLightmap(id);
    if (!lightmapSetFor(request.maskFile, true)) return "the new " + request.maskFile + " did not load";
    for (size_t k = 0; k < ids.size(); ++k)
        if (!setLightmap(ids[k], parts[k], request.maskFile)) return "model copy " + std::to_string(ids[k]) + ": the mask did not load";
    log::get("Models")->info("lightmap: {} copies {} {} ({} x {} texels, {:.1f} a metre{})", ids.size(), request.reuse ? "drawn with" : "baked into",
                             request.maskFile, layout.width, layout.height, layout.texelsPerMeter,
                             !request.reuse ? "" : kept ? ", the bake's layout" : ", unwrapped again: no layout kept that fits");
    return "";
}

std::vector<ModelModule::InstanceId> ModelModule::stillInstances() const {
    std::vector<InstanceId> ids;
    for (const auto& [id, inst] : m_instances) {
        if (!inst.wanted || inst.toon || inst.isTwin || inst.hasAlphaParts || inst.opacity < 1.0f) continue;
        if (!inst.deformed.empty() && !inst.lightmapSet) continue; // dented, broken or moved by physics
        const auto model = m_models.find(inst.model); // const: no operator[]
        if (model == m_models.end() || !model->second) continue;
        const LoadedModel& lm = *model->second;
        bool suits = !lm.data.meshes.empty();
        for (const ModelMesh& mesh : lm.data.meshes) suits = suits && !mesh.skinned;
        for (const GpuMaterial& mat : lm.materials) suits = suits && !mat.cutout;
        if (suits) ids.push_back(id);
    }
    std::sort(ids.begin(), ids.end());
    return ids;
}

void ModelModule::setDeformedTopology(InstanceId id, const std::vector<std::vector<ModelVertex>>& parts) {
    auto it = m_instances.find(id);
    if (it == m_instances.end()) return;
    Instance& inst = it->second;
    const LoadedModel& lm = *m_models[inst.model];
    inst.deformed.clear();
    const glm::mat4 toModel = glm::inverse(inst.transform);
    for (size_t m = 0; m < lm.data.meshes.size(); ++m) {
        const std::vector<ModelVertex>& src = m < parts.size() ? parts[m] : std::vector<ModelVertex>{};
        SkinnedBuffers sb;
        sb.cpu.reserve(src.size());
        // Parts arrive in world space; the overlay position is the rest
        // position in model space, so the grid stays where it was on the
        // intact object once the parts start moving.
        for (const ModelVertex& v : src) {
            Vertex out = toVertex(v);
            out.color = glm::vec3(toModel * glm::vec4(v.position, 1.0f));
            sb.cpu.push_back(out);
        }
        std::vector<uint32_t> indices(src.size());
        for (uint32_t i = 0; i < indices.size(); ++i) indices[i] = i;
        for (auto& vb : sb.vertices)
            vb = m_app->gpu().createBuffer({ sizeof(Vertex) * std::max<size_t>(1, src.size()), rhi::kVertexBuffer, rhi::Memory::Upload });
        if (indices.empty()) indices.push_back(0);
        sb.indices = m_app->gpu().createBuffer({ indices.size() * sizeof(uint32_t), rhi::kIndexBuffer, rhi::Memory::Device }, indices.data());
        sb.indexCount = static_cast<uint32_t>(src.size());
        inst.deformed.push_back(std::move(sb));
    }
    ++inst.deformVersion;
    refreshDrawEntry(inst);
    reassignPose(id, inst);
}

bool ModelModule::isDeformed(InstanceId id) const {
    auto it = m_instances.find(id);
    return it != m_instances.end() && !it->second.deformed.empty();
}

void ModelModule::uploadDeformed(Instance& inst, uint32_t frameIndex) {
    if (inst.deformed.empty() || inst.deformUploaded[frameIndex] == inst.deformVersion) return;
    for (SkinnedBuffers& sb : inst.deformed) {
        if (!sb.cpu.empty()) sb.vertices[frameIndex]->upload(sb.cpu.data(), sb.cpu.size() * sizeof(Vertex));
    }
    inst.deformUploaded[frameIndex] = inst.deformVersion;
}

// skin.comp's descriptor set layout (bind vertices, skin data, the part's
// vertices: three storage buffers), its pipeline layout and pipeline.
void ModelModule::createSkinPipeline() {
    // The shader first: when it is missing (no compiled shaders where the
    // game started) init() throws before anything below exists, and a
    // module whose init() threw never gets shutdown() (BUG-093).
    const auto shader = m_app->gpu().createShaderModule(loadSpirv("shaders/skin.comp.spv"));
    rhi::BindingLayout bindings[3];
    for (uint32_t i = 0; i < 3; ++i) bindings[i] = { i, rhi::BindingType::StorageBuffer, rhi::kCompute };
    m_skinGroupLayout = m_app->gpu().createBindGroupLayout(bindings);
    const rhi::BindGroupLayout* layouts[] = { m_skinGroupLayout.get() };
    m_skinPipeline = m_app->gpu().createComputePipeline({ .shader = shader.get(), .bindGroupLayouts = layouts, .pushConstantSize = sizeof(SkinPush), .constants = {} });
}

// An instance's own descriptor pool, with one skin.comp set per skinned
// part and frame slot. The sets point at the buffers once packSkin has
// made the slot's data buffer (writeSkinSets).
void ModelModule::createGpuSkin(Instance& inst) {
    auto state = std::make_shared<GpuSkinState>();
    state->gpu = &m_app->gpu();
    for (SkinnedBuffers& sb : inst.skinned) {
        for (rhi::BindGroup& set : sb.skinSets) {
            set = m_app->gpu().createBindGroup(*m_skinGroupLayout);
            state->groups.push_back(set);
        }
    }
    inst.gpuSkin = std::move(state);
}

// Points frame slot `slot`'s sets at the part's bind vertices, the slot's
// skin data and the part's vertex buffer for that slot. Safe while
// recording that slot: its previous frame has finished.
void ModelModule::writeSkinSets(Instance& inst, uint32_t slot) {
    const LoadedModel& lm = *m_models.at(inst.model);
    size_t si = 0;
    for (const GpuMesh& gm : lm.meshes) {
        if (!gm.skinned) continue;
        const size_t part = si;
        SkinnedBuffers& sb = inst.skinned[si++];
        if (!gm.skinBind) continue;
        // A part with blend shapes at work reads its own morphed bind vertices.
        const bool morphed = part < inst.morphParts.size() && inst.morphParts[part].useBind[slot] && inst.morphParts[part].bind[slot];
        const rhi::BindingWrite writes[3] = { { .binding = 0, .buffer = (morphed ? inst.morphParts[part].bind[slot].get() : gm.skinBind.get())->ref() },
                                              { .binding = 1, .buffer = inst.gpuSkin->data[slot]->ref() },
                                              { .binding = 2, .buffer = sb.vertices[slot]->ref() } };
        m_app->gpu().writeBindGroup(sb.skinSets[slot], *m_skinGroupLayout, writes);
    }
}

// The CPU half of GPU skinning, for one instance (runs on the skinning
// threads): the skin matrices as skinInstance makes them, and the jiggle
// zones, into frame slot `slot`'s data buffer.
void ModelModule::packSkin(Instance& inst, uint32_t slot) {
    const LoadedModel& lm = *m_models.at(inst.model); // no operator[]: this runs on several threads at once
    if (inst.morphVersion != 0) uploadMorphBind(inst, slot);
    std::vector<glm::mat4> world = currentBoneWorld(inst);
    cutForDrawing(inst, world);
    std::vector<glm::mat4> skin(world.size());
    for (size_t b = 0; b < world.size(); ++b) skin[b] = world[b] * lm.data.bones[b].inverseBind;
    GpuSkinState& state = *inst.gpuSkin;
    packSkinData(skin, inst.skinJiggle, state.packed);
    if (state.capacity[slot] < state.packed.size() || !state.data[slot]) {
        state.capacity[slot] = std::max<size_t>(state.packed.size(), kSkinVec4sPerBone);
        state.data[slot] = m_app->gpu().createBuffer({ state.capacity[slot] * sizeof(glm::vec4), rhi::kStorageBuffer, rhi::Memory::Upload });
        writeSkinSets(inst, slot);
    }
    if (!state.packed.empty()) state.data[slot]->upload(state.packed.data(), state.packed.size() * sizeof(glm::vec4));
}

// One skin.comp dispatch per skinned part of an instance (the pipeline is
// bound by the caller).
void ModelModule::recordSkin(rhi::CommandList& list, Instance& inst, uint32_t slot) {
    const LoadedModel& lm = *m_models.at(inst.model);
    const SkinPush base{ 0u, static_cast<uint32_t>(lm.data.bones.size()), static_cast<uint32_t>(inst.skinJiggle.size()), 0u };
    size_t si = 0;
    for (const GpuMesh& gm : lm.meshes) {
        if (!gm.skinned) continue;
        SkinnedBuffers& sb = inst.skinned[si++];
        if (!gm.skinBind) continue;
        SkinPush pc = base;
        pc.vertexCount = static_cast<uint32_t>(lm.data.meshes[gm.meshIndex].vertices.size());
        list.bindComputeGroups(*m_skinPipeline, 0, { &sb.skinSets[slot], 1 });
        list.pushComputeConstants(*m_skinPipeline, 0, sizeof(pc), &pc);
        list.dispatch((pc.vertexCount + kSkinGroupSize - 1) / kSkinGroupSize, 1, 1);
    }
}


bool ModelModule::placeInArena(ModelId model, uint32_t part, const GpuMesh& gm) {
    if (gm.skinned || !gm.mesh) return false;
    if (!m_arena) {
        Application& app = *m_app;
        m_arena = std::make_unique<Arena>(
            [&app](uint64_t bytes, bool index) {
                return std::shared_ptr<rhi::Buffer>(app.gpu().createBuffer({ bytes, index ? rhi::kIndexBuffer : rhi::kVertexBuffer, rhi::Memory::Device }, nullptr));
            },
            [](const std::shared_ptr<rhi::Buffer>& b) { return b->ref(); }, static_cast<uint32_t>(sizeof(Vertex)));
    }
    std::vector<Arena::Source> lods;
    lods.reserve(gm.lods.size());
    for (const GpuLod& l : gm.lods) lods.push_back({ l.indices->ref(), l.indices->size() });
    const rhi::Buffer& vb = gm.mesh->vertexBuffer();
    const rhi::Buffer& ib = gm.mesh->indexBuffer();
    return m_arena->place((static_cast<uint64_t>(model) << 32) | part, { vb.ref(), vb.size() },
                          { ib.ref(), ib.size() }, lods);
}

void ModelModule::recordArenaCopies(rhi::CommandList& list) {
    if (!m_arena || !m_arena->pending()) return;
    std::vector<std::shared_ptr<rhi::Buffer>> retired;
    for (const Arena::Copy& c : m_arena->takeCopies(&retired))
        list.copyBuffer(c.src, 0, (c.index ? m_arena->indices() : m_arena->vertices())->ref(), c.to, c.bytes);
    list.barrier(rhi::kTransferWrite, rhi::kVertexRead);
    // Frames in flight, and this frame's moves, read the old buffers: the retire queue frees them after this frame.
    for (std::shared_ptr<rhi::Buffer>& old : retired) m_app->retire(std::shared_ptr<void>(std::move(old)));
}


void ModelModule::gatherGpuGroups(const LodLimits& limits, const glm::vec3& eye, bool lodOn) {
    m_gpuDrawsRecorded = m_gpuDrawsSkipped = 0;
    const auto& groups = m_drawGroups.groups();
    // The boxes change only when a copy does (its slot is dirty) or the groups do: most frames only the levels.
    // A few changed copies redo only their own groups (task 148: a lamp turned on no longer redoes the town's
    // thousands of groups). A copy that left a group can leave its box a little big until the group is redone:
    // that only records a draw that finds nothing, never skips one.
    const std::vector<uint32_t>& dirty = m_gpuSlots.dirty();
    const bool redoAll = m_gpuGroupsStale || m_gpuGroupCull.size() != groups.size() || dirty.size() * 4 > groups.size();
    if (redoAll || !dirty.empty()) {
        m_gpuGroupRedo.clear();
        if (redoAll) {
            m_gpuGroupCull.assign(groups.size(), GpuGroupCull{});
            for (size_t g = 0; g < groups.size(); ++g) m_gpuGroupRedo.push_back(static_cast<uint32_t>(g));
            m_gpuGroupsStale = false;
        } else {
            m_gpuGroupMark.assign(groups.size(), 0);
            for (uint32_t at : dirty) {
                const uint32_t g = m_gpuSlots.at(at).info.x;
                if (g < groups.size() && !m_gpuGroupMark[g]) {
                    m_gpuGroupMark[g] = 1;
                    m_gpuGroupRedo.push_back(g);
                }
            }
        }
        constexpr float kBig = std::numeric_limits<float>::max();
        for (const uint32_t g : m_gpuGroupRedo) {
            const auto& group = groups[g];
            GpuGroupCull& c = m_gpuGroupCull[g];
            c = GpuGroupCull{};
            c.lo = c.centreLo = glm::vec3(kBig);
            c.hi = c.centreHi = glm::vec3(-kBig);
            c.rMin = kBig;
            for (size_t gi = 0; gi < group.members.size(); ++gi) {
                if (!(group.flags[gi] & kDrawGpu)) continue;
                const int32_t at = group.members[gi]->gpuSlot;
                if (at < 0) continue;
                const GpuCullSlot& slot = m_gpuSlots.at(static_cast<uint32_t>(at));
                if (!(slot.info.y & kGpuCullDrawn)) continue;
                // The slot's own floats: the box the shader tests, the sphere it picks the level from.
                const glm::vec3 centre(slot.sphere);
                c.lo = glm::min(c.lo, glm::vec3(slot.lo));
                c.hi = glm::max(c.hi, glm::vec3(slot.hi));
                c.centreLo = glm::min(c.centreLo, centre);
                c.centreHi = glm::max(c.centreHi, centre);
                c.rMin = std::min(c.rMin, slot.sphere.w);
                c.rMax = std::max(c.rMax, slot.sphere.w);
                c.any = true;
            }
        }
    }
    const int top = std::max(static_cast<int>(m_gpuLevels) - 1, 0);
    const uint32_t all = (2u << top) - 1u;
    for (size_t g = 0; g < groups.size(); ++g) {
        GpuGroupCull& c = m_gpuGroupCull[g];
        if (!c.any) {
            c.levels = 0; // nothing of it is drawn on the GPU
            continue;
        }
        const LoadedModel& lm = *m_models.at(static_cast<uint32_t>(groups[g].key.model));
        c.levels = !lodOn || !lm.anyLod || top == 0 ? all : lodLevelsPossible(limits, c.centreLo, c.centreHi, c.rMin, c.rMax, eye, top);
    }
}



void ModelModule::computeEveryFrame(const ComputeContext& ctx) {
    rhi::CommandList& list = *ctx.list;
    placeAttached(); // after every update (clips, modifiers, ragdolls), before the levels, culling and skinning
    if (const Application::FrameViews& fv = m_app->frameViews(); m_showMeshes && fv.count > 0) {
        KHY_PROFILE_SCOPE("Models: levels of detail");
        updateLods(fv.eye[0], fv.proj[0], true);
    }
    if (const Application::FrameViews& fv = m_app->frameViews(); fv.count > 0) updateCameraFade(fv.eye[0], fv.proj[0], fv.cutout[0]); // before the GPU slots go up
    if constexpr (dev::kEnabled) lodDumpCheck(); // before recordGpuCulling: a requested copy is recorded there
    {
        KHY_PROFILE_SCOPE("Models: GPU culling");
        recordGpuCulling(list);
    }
    if (!m_gpuSkinning || !m_showMeshes) return;
    const uint32_t slot = m_app->frameSlot();
    m_toSkin.clear();
    for (auto& [id, inst] : m_rigged)
        if (((inst->visible && !inst->leader) || (inst->isLeader && inst->followers)) && inst->gpuSkin && inst->deformed.empty()) m_toSkin.push_back(inst);
    if (m_toSkin.empty()) return;
    if (!m_skinWorkers || m_toSkin.size() < 4) {
        for (Instance* inst : m_toSkin) packSkin(*inst, slot);
    } else {
        const std::function<void(size_t)> job = [this, slot](size_t i) { packSkin(*m_toSkin[i], slot); };
        m_skinWorkers->run(m_toSkin.size(), job);
    }
    // This slot's previous frame drew from these vertex buffers (write after
    // read: execution is enough) and wrote them here (write after write: that
    // write must be made available too, or sync validation flags it).
    list.barrier(rhi::kComputeWrite | rhi::kVertexRead, rhi::kComputeRead);
    list.bindComputePipeline(*m_skinPipeline);
    for (Instance* inst : m_toSkin) recordSkin(list, *inst, slot);
    // The shadow, main and pick passes read the vertices as vertex input.
    list.barrier(rhi::kComputeWrite, rhi::kVertexRead);
}

void ModelModule::skinInstance(Instance& inst, uint32_t frameIndex, bool upload) {
    if (inst.leader) {
        skinInstance(m_instances.at(inst.leader), frameIndex, upload); // drawn from its leader's vertices
        return;
    }
    if (m_gpuSkinning || inst.skinnedFrame == m_frame || inst.skinned.empty()) return; // GPU skinning: computeEveryFrame did it
    inst.skinnedFrame = m_frame;
    const LoadedModel& lm = *m_models.at(inst.model); // no operator[]: this runs on several threads at once
    if (inst.morphVersion != 0) refreshMorph(inst);
    std::vector<glm::mat4> world = currentBoneWorld(inst);
    cutForDrawing(inst, world);
    std::vector<glm::mat4> skin(world.size());
    for (size_t b = 0; b < world.size(); ++b) skin[b] = world[b] * lm.data.bones[b].inverseBind;
    size_t si = 0;
    for (const GpuMesh& gm : lm.meshes) {
        if (!gm.skinned) continue;
        const ModelMesh& src = lm.data.meshes[gm.meshIndex];
        const size_t part = si;
        SkinnedBuffers& sb = inst.skinned[si++];
        // Blend shapes: this part's vertices at the instance's weights, skinned like any others.
        const std::vector<ModelVertex>& bindVertices = part < inst.morphParts.size() && inst.morphParts[part].active ? inst.morphParts[part].vertices : src.vertices;
        for (size_t v = 0; v < bindVertices.size(); ++v) {
            glm::vec3 p, n;
            skinVertex(bindVertices[v], skin, p, n);
            if (!inst.skinJiggle.empty()) {
                n = skinJiggleNormal(inst.skinJiggle, p, n);
                p += skinJiggleDisplacement(inst.skinJiggle, p);
            }
            sb.cpu[v] = Vertex{ p, bindVertices[v].position, n, bindVertices[v].uv }; // overlay: bind pose
        }
        if (upload) sb.vertices[frameIndex]->upload(sb.cpu.data(), sb.cpu.size() * sizeof(Vertex));
    }
}

void ModelModule::uploadSkinned(Instance& inst, uint32_t frameIndex) {
    for (SkinnedBuffers& sb : inst.skinned) sb.vertices[frameIndex]->upload(sb.cpu.data(), sb.cpu.size() * sizeof(Vertex));
}

// ---- Levels of detail (ENG-F62)

const ModelModule::GpuLod* ModelModule::lodIndices(const GpuMesh& gm, int lod) {
    // Past the last mesh level (the impostor's, in a shadow pass): the coarsest mesh.
    lod = std::min(lod, static_cast<int>(gm.lodSlots.size()));
    if (lod <= 0) return nullptr;
    const int slot = gm.lodSlots[static_cast<size_t>(lod) - 1];
    return slot >= 0 ? &gm.lods[static_cast<size_t>(slot)] : nullptr;
}

// A static part, `instances` copies of it, at a level of detail (the per-instance data is bound by the caller).
void ModelModule::drawStatic(rhi::CommandList& list, const GpuMesh& gm, int lod, uint32_t instances) const {
    if (const GpuLod* level = lodIndices(gm, lod)) {
        list.bindVertexBuffer(0, gm.mesh->vertexBuffer().ref(), 0);
        list.bindIndexBuffer(level->indices->ref(), 0, rhi::IndexType::U32);
        list.drawIndexed(level->count, instances, 0, 0, 0);
    } else {
        gm.mesh->bind(list);
        gm.mesh->drawInstanced(list, instances);
    }
}

void ModelModule::onSettingsChanged(const EngineSettings& settings) {
    // KHY_LOD=0 (a developer's off switch, init) wins over the setting being on.
    const char* env = dev::env("KHY_LOD");
    m_autoLod = settings.graphics.autoLod && !(env && std::string(env) == "0");
    m_lodBias = settings.graphics.lodBias;
    m_lodBusyCopies = settings.graphics.lodBusyCopies;
    // KHY_LOD_BUSY=<copies> (0: off) wins over graphics.lodBusyCopies, for comparisons (task 194b).
    if (const char* busy = dev::env("KHY_LOD_BUSY")) m_lodBusyCopies = std::max(0, khy::toInt(busy));
    m_lodBiasNow = busySceneLodBias(m_lodBias, m_instances.size(), m_lodBusyCopies);
    m_gpuLayoutDirty = true; // levels on or off
    // KHY_LOD_FADE=<seconds> (0: switch at once) wins over graphics.lodFade, for comparisons.
    const char* fade = dev::env("KHY_LOD_FADE");
    m_lodFade = fade ? std::clamp(static_cast<float>(khy::toDouble(fade)), 0.0f, 1.0f) : settings.graphics.lodFade;
    const char* impostors = dev::env("KHY_IMPOSTORS");
    m_impostors = settings.graphics.impostors && !(impostors && std::string(impostors) == "0");
    if (const char* blend = dev::env("KHY_IMPOSTOR_BLEND"); blend && *blend) m_impostorBlend = std::string(blend) != "0";
    if (const char* budget = dev::env("KHY_IMPOSTOR_BUDGET_MB"); budget && *budget) m_impostorBudgetMb = std::max(0.0f, static_cast<float>(khy::toDouble(budget)));
    if (const char* pull = dev::env("KHY_IMPOSTOR_PULL"); pull && *pull) m_impostorPull = std::clamp(static_cast<float>(khy::toDouble(pull)), 0.0f, 1.0f);
}

void ModelModule::advanceFades(float dt) {
    size_t kept = 0;
    for (InstanceId id : m_fading) {
        const auto it = m_instances.find(id);
        if (it == m_instances.end()) continue; // removed mid-fade
        Instance& inst = it->second;
        inst.fade = advanceLodFade(inst.fade, dt, m_lodFade);
        if (inst.fade >= 1.0f || inst.fadeFrom < 0) {
            inst.fadeFrom = -1;
            inst.fade = 1.0f;
            continue;
        }
        m_fading[kept++] = id;
    }
    m_fading.resize(kept);
}

ModelModule::LodReport ModelModule::lodReport() const {
    LodReport r;
    r.biasNow = m_lodBiasNow;
    for (const auto& group : m_drawGroups.groups()) {
        const LoadedModel& lm = *m_models.at(static_cast<uint32_t>(group.key.model));
        uint64_t full = 0, coarse = 0;
        for (const GpuMesh& gm : lm.meshes) {
            const uint64_t t = lm.data.meshes[gm.meshIndex].indices.size() / 3;
            full += t;
            coarse += gm.lods.empty() ? t : gm.lods.back().count / 3;
        }
        const uint64_t n = group.members.size();
        r.copies += n;
        r.fullTriangles += full * n;
        r.coarsestTriangles += coarse * n;
        if (lm.anyLod) r.copiesWithLevels += n;
    }
    for (const auto& [id, model] : m_models) {
        const LoadedModel& lm = *model;
        ++r.models;
        bool big = false;
        for (const GpuMesh& gm : lm.meshes) big = big || lm.data.meshes[gm.meshIndex].indices.size() / 3 >= m_lodSettings.minTriangles;
        if (lm.anyLod) ++r.modelsWithLevels;
        else if (!big) ++r.modelsSmall;
        else if (lm.lodsBuilt) ++r.modelsKeptFull;
    }
    return r;
}

int ModelModule::lodOf(InstanceId id) const {
    const auto it = m_instances.find(id);
    return it == m_instances.end() ? 0 : lodNow(it->second);
}

int ModelModule::lodNow(const Instance& inst) const {
    // A copy the GPU draws never has its level written back (gpu_cull.comp picks it each frame), so the CPU's is
    // whatever it was before; the same choice from the same sphere, eye and limits gives the shader's level.
    if (!m_gpuCulling || !m_lodEyeKnown || !m_autoLod || !inst.visible || inst.gpuSlot < 0 || inst.drawSlot.group < 0) return inst.lod;
    const auto& groups = m_drawGroups.groups();
    if (static_cast<size_t>(inst.drawSlot.group) >= groups.size() ||
        !(groups[static_cast<size_t>(inst.drawSlot.group)].flags[inst.drawSlot.index] & kDrawGpu))
        return inst.lod;
    const GpuCullSlot& slot = m_gpuSlots.at(static_cast<uint32_t>(inst.gpuSlot));
    if (!(slot.info.y & kGpuCullDrawn)) return inst.lod;
    const auto m = m_models.find(inst.model);
    if (m == m_models.end() || !m->second->anyLod) return 0;
    const LoadedModel& lm = *m->second;
    const LodLimits limits = lodLimits(lm.impostor ? lm.lodSwitch : m_lodSwitch, m_lodTanHalf, m_lodBiasNow);
    return selectLodExact(limits, glm::vec3(slot.sphere), slot.sphere.w, m_lodEye, inst.mainLod, LodLimits::kMax);
}

ModelModule::LodCensus ModelModule::lodCensus() const {
    LodCensus c;
    const int card = impostorLevel();
    c.perLevel.assign(static_cast<size_t>(card) + 1, 0);
    for (const auto& [id, inst] : m_instances) {
        if (!inst.visible) continue;
        ++c.shown;
        const int l = std::clamp(lodNow(inst), 0, card);
        ++c.perLevel[static_cast<size_t>(l)];
        if (l == 0) {
            const auto m0 = m_models.find(inst.model);
            if (m0 != m_models.end()) {
                const LoadedModel& lm = *m0->second;
                bool big = false;
                for (const GpuMesh& gm : lm.meshes) big = big || lm.data.meshes[gm.meshIndex].indices.size() / 3 >= m_lodSettings.minTriangles;
                if (!lm.anyLod && !lm.impostor && (!big || lm.lodsBuilt)) ++c.noLevels;
            }
            continue;
        }
        ++c.simpler;
        const auto m = m_models.find(inst.model);
        if (m == m_models.end()) continue;
        const LoadedModel& lm = *m->second;
        const bool isCard = lm.impostor && l == card;
        size_t saved = 0;
        for (const GpuMesh& gm : lm.meshes) {
            const size_t full = lm.data.meshes[gm.meshIndex].indices.size() / 3;
            if (isCard) saved += full;
            else if (const GpuLod* level = lodIndices(gm, l)) saved += full - level->count / 3;
        }
        if (isCard) saved -= std::min<size_t>(saved, 2); // the card's own two triangles
        c.trianglesSaved += saved;
    }
    return c;
}

// Each part's simpler index lists, built once per model. Level i of the model is the coarsest list of the part
// whose error the level allows; a part that is too small (or simplifies no further) draws in full there.
bool ModelModule::hasImpostor(ModelId model) const {
    const auto it = m_models.find(model);
    return it != m_models.end() && it->second->impostor != nullptr;
}

ModelModule::ModelLods ModelModule::modelLods(ModelId model) const {
    ModelLods out;
    const auto it = m_models.find(model);
    if (it == m_models.end()) return out;
    const LoadedModel& lm = *it->second;
    out.built = lm.lodsBuilt;
    out.card = lm.impostor != nullptr;
    const std::vector<float>& switches = lm.impostor ? lm.lodSwitch : m_lodSwitch;
    if (lm.lodsBuilt) out.levels.assign(m_lodSwitch.size(), 0);
    for (const GpuMesh& gm : lm.meshes) {
        const size_t full = lm.data.meshes[gm.meshIndex].indices.size() / 3;
        out.full += full;
        for (size_t i = 0; i < out.levels.size(); ++i) {
            const int slot = i < gm.lodSlots.size() ? gm.lodSlots[i] : -1;
            out.levels[i] += slot >= 0 ? gm.lods[static_cast<size_t>(slot)].count / 3 : full;
        }
    }
    // A level starts where radius * bias / (distance * tan) falls below its switch size (khy::selectLod).
    const float radius = 0.5f * glm::length(lm.data.boundsMax - lm.data.boundsMin);
    const float tanHalf = m_lodTanHalf > 0.0f ? m_lodTanHalf : std::tan(glm::radians(30.0f));
    for (float below : switches) out.fromMetres.push_back(radius * std::max(m_lodBiasNow, 1e-3f) / (tanHalf * std::max(below, 1e-6f)));
    if (!lm.impostor) out.fromMetres.resize(std::min(out.fromMetres.size(), m_lodSwitch.size()));
    return out;
}

void ModelModule::buildLods(ModelId model) {
    const auto it = m_models.find(model);
    if (it != m_models.end()) ensureLods(*it->second);
}

bool ModelModule::findImpostorAgain(ModelId model) {
    const auto it = m_models.find(model);
    if (it == m_models.end()) return false;
    LoadedModel& lm = *it->second;
    lm.impostor.reset();
    lm.lodSwitch.clear();
    findImpostorFor(lm);
    if (lm.lodsBuilt)
        for (const auto& group : m_drawGroups.groups())
            if (m_models.at(static_cast<uint32_t>(group.key.model)).get() == &lm)
                for (Instance* member : group.members) refreshDrawEntry(*member);
    return lm.impostor != nullptr;
}

bool ModelModule::impostorPipelineReady(bool quiet) {
    if (m_impostorPipeline) return true;
    if (m_impostorPipelineFailed) return false;
    {
        // Made with the first impostor (or ahead of it, G677 r2), so a game without impostors needn't ship the shaders.
        KHY_PROFILE_SCOPE("Models: card pipeline");
        try {
            Application& app = *m_app;
            PipelineConfig config;
            config.cullMode = rhi::CullMode::None; // a card: seen from either side
            config.frontFace = rhi::FrontFace::CounterClockwise;
            config.fullRateShading = true; // cut out by alpha
            config.pushConstantRange = { rhi::kVertex | rhi::kFragment, 0, sizeof(PushConstants) };
            config.bindGroupLayouts = { &app.lightingLayout(), &app.shadowMapLayout(), m_surfaceLayout.get(), &app.materialTextureLayout() };
            config.customVertexBindings = { rhi::VertexBinding{ 0, sizeof(InstanceGpu), true } };
            std::vector<rhi::VertexAttribute> attrs;
            attrs.reserve(static_cast<size_t>(4));
            for (uint32_t c = 0; c < 4; ++c) attrs.push_back({ 8 + c, 0, rhi::VertexFormat::Float4, static_cast<uint32_t>(sizeof(glm::vec4) * c) });
            attrs.push_back({ 12, 0, rhi::VertexFormat::Float4, static_cast<uint32_t>(offsetof(InstanceGpu, tint)) });
            attrs.push_back({ 13, 0, rhi::VertexFormat::Float4, static_cast<uint32_t>(offsetof(InstanceGpu, keep)) });
            config.customVertexAttributes = std::move(attrs);
            m_impostorPipeline = std::make_unique<Pipeline>(app.gpu(), app.scenePass(), "shaders/impostor_card.vert.spv",
                                                            "shaders/impostor_card.frag.spv", config);
        } catch (const std::exception& e) {
            if (quiet) { // ahead of need: the first card tries again, and says so then
                log::get(name())->debug("the card pipeline not made ahead: {}", e.what());
                return false;
            }
            log::get(name())->warn("impostors off: {} (the game needs shaders/impostor_card.vert and .frag)", e.what());
            m_impostorPipelineFailed = true;
            return false;
        }
    }
    return true;
}

void ModelModule::findImpostorFor(LoadedModel& lm) {
    if (!m_impostors || m_impostorPipelineFailed || lm.data.sourcePath.empty() || lm.data.splitPart || !lm.data.bones.empty()) return;
    for (const ModelMesh& m : lm.data.meshes)
        if (m.skinned) return; // a card cannot move
    const std::optional<ImpostorFiles> found = findImpostor(lm.data.sourcePath, m_impostorDirs);
    if (!found) return;
    const ImpostorFiles& files = *found;
    // G464: a card of another model with the same file name (SM_Env_Bush_01 is in 8 packs): its size is not this model's.
    if (!impostorMatchesModel(files, lm.data)) {
        log::get(name())->warn("'{}': the impostor card found for it was baked from another model of the same name (its size differs): not used "
                               "(bake it again: khy bake)", lm.data.sourcePath);
        return;
    }
    // G109: a card that records it was baked without the pictures the game draws the model with (a bake that could not
    // find the pack's atlas) draws the model white: it is left out, the mesh levels stay, and the log says so (b68: a
    // plain bake of the town made 172 white cards). A card from before the record (texturedMaterials -1) is used as it was.
    if (files.texturedMaterials >= 0) {
        int textured = 0;
        std::vector<char> used(lm.data.materials.size(), 0);
        for (const ModelMesh& m : lm.data.meshes)
            if (m.material < used.size()) used[m.material] = 1;
        for (size_t i = 0; i < used.size(); ++i)
            if (used[i] && !lm.data.materials[i].albedoTexture.empty()) ++textured;
        if (files.texturedMaterials < textured) {
            log::get(name())->warn("'{}': its impostor card was baked with {} of its {} pictures: not used (bake it again: khy bake, "
                                   "which finds a pack's textures as the game does)",
                                   lm.data.sourcePath, files.texturedMaterials, textured);
            return;
        }
    }
    if (!impostorPipelineReady(false)) return;
    // G894: the atlas budget. Each atlas counts once: two RGBA8 pictures of (frames x frameSize)^2 with mips (4/3).
    if (const std::string atlas = files.albedo.string(); !m_impostorAtlases.count(atlas)) {
        const double side = static_cast<double>(files.frames) * static_cast<double>(files.frameSize);
        const double bytes = side * side * 4.0 * 2.0 * 4.0 / 3.0;
        if (m_impostorBudgetMb > 0.0f && m_impostorBytes + bytes > static_cast<double>(m_impostorBudgetMb) * 1024.0 * 1024.0) {
            log::get(name())->info("'{}': its impostor card ({:.1f} MB) would go over the atlas budget ({:.1f} of {:.0f} MB used): mesh levels only",
                                   lm.data.sourcePath, bytes / (1024.0 * 1024.0), m_impostorBytes / (1024.0 * 1024.0), m_impostorBudgetMb);
            return;
        }
        m_impostorBytes += bytes;
        m_impostorAtlases.emplace(atlas, bytes);
    }
    auto imp = std::make_unique<LoadedModel::Impostor>();
    imp->set = surfaceSetFor(files.albedo.string(), files.normal.string(), "", "");
    imp->centre = files.centre;
    imp->radius = files.radius;
    imp->frames = files.frames;
    imp->depth = files.depth;
    lm.impostor = std::move(imp);
    lm.lodSwitch = impostorSwitches(m_lodSwitch, m_impostorSize, files.switchAt); // G487: a baked house's card says its own
    lm.anyLod = true;
}

void ModelModule::ensureLods(LoadedModel& lm) {
    if (lm.lodsBuilt) return;
    lm.lodsBuilt = true;
    {
        KHY_PROFILE_SCOPE("Models: card files"); // G677 r2: a slow first sight of a model says which part it was
        findImpostorFor(lm);
    }
    KHY_PROFILE_SCOPE("Models: mesh levels");
    if (lm.impostor) {
        // Its copies leave GPU culling (refreshDrawEntry): cards are drawn on the CPU path.
        for (const auto& group : m_drawGroups.groups())
            if (m_models.at(static_cast<uint32_t>(group.key.model)).get() == &lm)
                for (Instance* member : group.members) refreshDrawEntry(*member);
    }
    const size_t slots = m_lodSwitch.size();
    for (GpuMesh& gm : lm.meshes) {
        // G109: a cut-out leaf part is made of small separate cards; simplifying it to a third or less collapses them first
        // and the crown thins out to bare branches at 100 m+ (BUILD's 130 m pictures, biomes and crowd_demo island). Its
        // levels keep at least kLeafLodMinRatio of the triangles; the cards' own far look is the impostor.
        const ModelMesh& source = lm.data.meshes[gm.meshIndex];
        const bool leaves = source.foliage == FoliagePart::Leaves ||
                            (source.material < lm.data.materials.size() && lm.data.materials[source.material].alphaTest);
        LodSettings settings = m_lodSettings;
        if (leaves)
            for (float& r : settings.ratios) r = std::max(r, leafLodMinRatio());
        const std::vector<LodLevel> chain = modelcache::lodChain(source, settings); // OPTIMIZATION.md #53
        if (chain.empty()) continue;
        for (const LodLevel& level : chain) {
            GpuLod lod;
            lod.count = static_cast<uint32_t>(level.indices.size());
            lod.indices = m_app->gpu().createBuffer({ level.indices.size() * sizeof(uint32_t), rhi::kIndexBuffer, rhi::Memory::Device },
                                                    level.indices.data());
            gm.lods.push_back(std::move(lod));
        }
        gm.lodSlots.assign(slots, -1);
        for (size_t i = 0; i < slots; ++i)
            for (size_t k = 0; k < chain.size(); ++k)
                if (chain[k].error <= m_lodSettings.errors[i] + 1e-6f) gm.lodSlots[i] = static_cast<int>(k);
        lm.anyLod = true;
        m_gpuLayoutDirty = true; // its groups' draws get levels
    }
}

// Each instance's level for this view, from how much of the view's height it fills. The first view's runs in
// computeEveryFrame, before the shadow passes, so shadows use this frame's level (as GPU culling's do); later
// split-screen views pick theirs in render().
void ModelModule::updateLods(const glm::vec3& eye, const glm::mat4& proj, bool firstView) {
    if (firstView) m_lodInstances = m_lodSaved = 0;
    const float tanHalf = proj[1][1] != 0.0f ? 1.0f / std::fabs(proj[1][1]) : 0.0f;
    if (firstView) {
        m_lodEye = eye;
        m_lodTanHalf = tanHalf;
        m_lodEyeKnown = true;
    }
    // The exact form of selectLod (khy/LodChain.h), the one gpu_cull.comp uses: same levels either way.
    const LodLimits limits = lodLimits(m_lodSwitch, tanHalf, m_lodBiasNow);
    std::unordered_map<uint32_t, LodLimits> impostorLimits; // per model with impostors: its own switch sizes
    // Group by group (khy/DrawGroups.h): a model without levels is skipped
    // whole, its instances never touched (their level is always 0).
    for (const auto& group : m_drawGroups.groups()) {
        const LoadedModel& lm = *m_models.at(static_cast<uint32_t>(group.key.model));
        if (!lm.anyLod) continue;
        for (size_t gi = 0; gi < group.members.size(); ++gi) {
            if (m_gpuCulling && (group.flags[gi] & kDrawGpu)) continue; // its level is picked on the GPU
            Instance& inst = *group.members[gi];
            if (!m_autoLod || !inst.visible || !inst.deformed.empty() || !inst.worldOverride.empty()) {
                inst.lod = inst.mainLod = 0;
                inst.fadeFrom = -1; // hidden or taken over: nothing to fade (advanceFades drops it)
                continue;
            }
            // A rigid copy's sphere as its GPU slot holds it (the same floats the shader reads).
            glm::vec4 sphere;
            if (inst.gpuSlot >= 0 && (m_gpuSlots.at(static_cast<uint32_t>(inst.gpuSlot)).info.y & kGpuCullDrawn)) {
                sphere = m_gpuSlots.at(static_cast<uint32_t>(inst.gpuSlot)).sphere;
            } else {
                const glm::vec3 centre = glm::vec3(inst.transform * glm::vec4(0.5f * (lm.data.boundsMin + lm.data.boundsMax), 1.0f));
                sphere = glm::vec4(centre, 0.5f * glm::length(lm.data.boundsMax - lm.data.boundsMin) * instanceScale(inst.transform));
            }
            // A model with impostors has its own switch sizes (the card is its last level).
            const LodLimits* own = &limits;
            if (lm.impostor) {
                auto it = impostorLimits.find(static_cast<uint32_t>(group.key.model));
                if (it == impostorLimits.end())
                    it = impostorLimits.emplace(static_cast<uint32_t>(group.key.model), lodLimits(lm.lodSwitch, tanHalf, m_lodBiasNow)).first;
                own = &it->second;
            }
            const LodLimits& use = *own;
            if (firstView) {
                // The first view keeps its own level and cross-fades a change (docs/LOD.md "Cross-fades"); another
                // view (split screen) switches at once, from its last level.
                const int next = selectLodExact(use, glm::vec3(sphere), sphere.w, eye, inst.mainLod, LodLimits::kMax);
                if (next != inst.mainLod && m_lodFade > 0.0f && !inst.toon) {
                    if (inst.fadeFrom < 0) m_fading.push_back(inst.id);
                    // Changing again mid-fade: the level that had the most pixels is the one faded out of.
                    inst.fadeFrom = inst.fadeFrom >= 0 && inst.fade < 0.5f ? inst.fadeFrom : inst.mainLod;
                    inst.fade = 0.0f;
                    if (inst.fadeFrom == next) {
                        inst.fadeFrom = -1; // back where it came from before more than half had changed: no fade
                        inst.fade = 1.0f;
                    }
                }
                inst.mainLod = next;
                inst.lod = next;
            } else {
                inst.lod = selectLodExact(use, glm::vec3(sphere), sphere.w, eye, inst.lod, LodLimits::kMax);
            }
            if (inst.lod == 0) continue;
            ++m_lodInstances;
            const bool card = lm.impostor && inst.lod == impostorLevel();
            for (const GpuMesh& gm : lm.meshes) {
                const size_t full = lm.data.meshes[gm.meshIndex].indices.size() / 3;
                if (card) m_lodSaved += full;
                else if (const GpuLod* level = lodIndices(gm, inst.lod)) m_lodSaved += full - level->count / 3;
            }
            if (card) m_lodSaved -= std::min<size_t>(m_lodSaved, 2); // the card's own two triangles
        }
    }
}

// ---- Blend shapes (ENG-F25)

std::vector<std::string> ModelModule::morphNames(InstanceId id) const {
    const auto it = m_instances.find(id);
    return it == m_instances.end() ? std::vector<std::string>{} : khy::morphNames(m_models.at(it->second.model)->data);
}

void ModelModule::setMorphWeights(InstanceId id, const std::map<std::string, float>& byName) {
    const auto it = m_instances.find(id);
    if (it == m_instances.end() || it->second.skinned.empty()) return;
    Instance& inst = it->second;
    if (inst.morphVersion != 0 && inst.morphByName == byName) return;
    inst.morphByName = byName;
    ++inst.morphVersion;
    if (inst.morphParts.size() != inst.skinned.size()) inst.morphParts.resize(inst.skinned.size());
    reassignPose(id, inst);
}

void ModelModule::setMorphWeight(InstanceId id, const std::string& name, float weight) {
    const auto it = m_instances.find(id);
    if (it == m_instances.end()) return;
    std::map<std::string, float> weights = it->second.morphByName;
    if (weight == 0.0f) weights.erase(name);
    else weights[name] = weight;
    setMorphWeights(id, weights);
}

std::map<std::string, float> ModelModule::morphWeights(InstanceId id) const {
    const auto it = m_instances.find(id);
    return it == m_instances.end() ? std::map<std::string, float>{} : it->second.morphByName;
}

FaceRig& ModelModule::face(InstanceId id) {
    Instance& inst = m_instances.at(id);
    if (!inst.face) {
        addRigged(id, inst); // its face eases every frame
        inst.face = std::make_unique<FaceRig>();
        inst.face->bind(khy::morphNames(m_models.at(inst.model)->data));
        reassignPose(id, inst);
    }
    return *inst.face;
}

bool ModelModule::hasFace(InstanceId id) const {
    const auto it = m_instances.find(id);
    return it != m_instances.end() && it->second.face != nullptr;
}

// The parts' vertices at the instance's weights. Runs on a skinning thread for its own instance only.
void ModelModule::refreshMorph(Instance& inst) {
    const LoadedModel& lm = *m_models.at(inst.model);
    if (inst.morphParts.size() != inst.skinned.size()) inst.morphParts.resize(inst.skinned.size());
    const std::vector<std::vector<float>> weights = meshMorphWeights(lm.data, inst.morphByName);
    size_t si = 0;
    for (const GpuMesh& gm : lm.meshes) {
        if (!gm.skinned) continue;
        MorphPart& part = inst.morphParts[si++];
        if (part.computed == inst.morphVersion) continue;
        const ModelMesh& src = lm.data.meshes[gm.meshIndex];
        part.active = morphActive(src, weights[gm.meshIndex]);
        if (part.active) part.vertices = morphedVertices(src, weights[gm.meshIndex]);
        else part.vertices.clear();
        part.computed = inst.morphVersion;
    }
}

// GPU skinning: frame slot `slot`'s bind buffer for each morphed part, when the weights changed since it
// was written; a part whose weights went back to zero reads the model's shared bind buffer again.
void ModelModule::uploadMorphBind(Instance& inst, uint32_t slot) {
    refreshMorph(inst);
    bool rewrite = false;
    for (MorphPart& part : inst.morphParts) {
        if (part.uploaded[slot] == part.computed) continue;
        part.uploaded[slot] = part.computed;
        rewrite = true;
        if (!part.active) {
            part.useBind[slot] = false;
            continue;
        }
        const std::vector<glm::vec4> bind = packSkinBind(part.vertices);
        const size_t bytes = bind.size() * sizeof(glm::vec4);
        if (!part.bind[slot]) part.bind[slot] = m_app->gpu().createBuffer({ bytes, rhi::kStorageBuffer, rhi::Memory::Upload });
        part.bind[slot]->upload(bind.data(), bytes);
        part.useBind[slot] = true;
    }
    // Before the data buffer exists (the first frame) packSkin writes the sets itself, with this state in place.
    if (rewrite && inst.gpuSkin && inst.gpuSkin->data[slot]) writeSkinSets(inst, slot);
}

// ---- Crowds: shared poses (ENG-F73)

void ModelModule::setSharedPose(InstanceId id, bool shared) {
    auto it = m_instances.find(id);
    if (it == m_instances.end() || it->second.isLeader || it->second.sharePose == shared) return;
    it->second.sharePose = shared;
    reassignPose(id, it->second);
}

bool ModelModule::sharesPose(InstanceId id) const {
    const auto it = m_instances.find(id);
    return it != m_instances.end() && it->second.leader != 0;
}

ModelModule::SkinnedBuffers& ModelModule::drawnSkin(Instance& inst, size_t part) {
    return inst.leader ? m_instances.at(inst.leader).skinned[part] : inst.skinned[part];
}

// Which copy an instance follows now, if any: a looping clip, nothing that
// needs a pose of its own.
void ModelModule::reassignPose(InstanceId id, Instance& inst) {
    if (inst.isLeader) return;
    uint32_t want = 0;
    if (inst.sharePose && !inst.ownPose && inst.clip >= 0 && inst.clipLoop && !inst.skinned.empty() && !inst.modifier && inst.worldOverride.empty() &&
        inst.cutBones.empty() && inst.keepBone < 0 && inst.morphVersion == 0 && !inst.face && !inst.toon && inst.deformed.empty()) {
        // Spread over the copies by id (a hash, so ids in a row aren't copies in a row).
        const uint32_t mix = (id * 2654435761u) >> 16;
        want = leaderFor(inst.model, inst.clip, inst.clipSpeed, static_cast<int>(mix % kPoseCopies));
    }
    if (want == inst.leader) return;
    if (inst.leader)
        if (auto l = m_instances.find(inst.leader); l != m_instances.end() && l->second.followers) --l->second.followers;
    inst.leader = want;
    if (!want) {
        inst.skinnedFrame = ~0ull; // its own pose from the next frame: skinned again
        return;
    }
    Instance& leader = m_instances.at(want);
    ++leader.followers;
    inst.clipTime = leader.clipTime; // events in step with what's drawn
}

uint32_t ModelModule::leaderFor(ModelId model, int clip, float speed, int copy) {
    const std::array<int32_t, 4> key{ static_cast<int32_t>(model), clip, static_cast<int32_t>(std::lround(speed * 1000.0f)), copy };
    if (auto it = m_leaders.find(key); it != m_leaders.end()) return it->second;
    const InstanceId id = spawn(model, glm::mat4(1.0f));
    if (!id) return 0;
    Instance& leader = m_instances.at(id);
    leader.isLeader = true;
    leader.leaderKey = key;
    leader.visible = false; // never drawn itself: only through its followers
    refreshDrawEntry(leader);
    const ModelAnimation& anim = m_models.at(model)->data.animations[static_cast<size_t>(clip)];
    leader.clip = clip;
    leader.clipLoop = true;
    leader.clipSpeed = speed;
    leader.clipTime = anim.duration * static_cast<float>(copy) / static_cast<float>(kPoseCopies);
    m_leaders[key] = id;
    return id;
}

// The followers this pass might see, grouped by leader, level of detail,
// texture and overlay: one instanced draw per group and mesh part.
void ModelModule::buildPoseBatches(const Frustum& f, std::vector<PoseBatch>& out, std::vector<InstanceGpu>& data, bool cameraView) {
    out.clear();
    ++m_poseStamp;
    if (m_leaders.empty() || !m_instancing) return;
    m_poseScratch.clear();
    for (auto& [id, ip] : m_rigged) {
        Instance& inst = *ip;
        if (!inst.leader || !inst.visible || !inst.materialColors.empty() || !inst.materialTextures.empty() || !mightBeVisible(inst, f)) continue;
        const std::array<uint64_t, 4> key{ inst.leader, static_cast<uint64_t>(inst.lod), inst.textureOverride.handle, inst.overlay ? 1u : 0u };
        m_poseScratch.emplace_back(key, &inst);
    }
    // Stable: the same followers in the same order every frame.
    std::stable_sort(m_poseScratch.begin(), m_poseScratch.end(), [](const auto& a, const auto& b) { return a.first < b.first; });
    for (size_t i = 0; i < m_poseScratch.size();) {
        size_t j = i;
        while (j < m_poseScratch.size() && m_poseScratch[j].first == m_poseScratch[i].first) ++j;
        const Instance& first = *m_poseScratch[i].second;
        PoseBatch b{ first.leader, first.model, first.textureOverride, first.overlay, first.lod, static_cast<uint32_t>(data.size()),
                     static_cast<uint32_t>(j - i) };
        MotionBatch moving{ first.model, static_cast<uint32_t>(m_motionData.size()), 0, first.leader, first.lod };
        for (size_t k = i; k < j; ++k) {
            Instance& inst = *m_poseScratch[k].second;
            data.push_back({ inst.transform, glm::vec4(inst.tint, 0.0f), glm::vec4(keepOf(inst, lodKeepAll()), 0.0f, 0.0f) }); // no wind sway on people; no cross-fade
            inst.poseDrawn = m_poseStamp;
            if (cameraView) {
                // Skinned: always its motion vectors (it moves rigidly; its limbs are the copy's).
                m_motionData.push_back({ inst.transform, inst.prevTransform, glm::vec4(0.0f) });
                ++moving.count;
            }
        }
        if (moving.count) m_motionBatches.push_back(moving);
        out.push_back(b);
        i = j;
    }
}

void ModelModule::skinVisible(const Frustum& f, uint32_t frameIndex) {
    if (m_gpuSkinning) return; // computeEveryFrame skinned every visible instance
    m_toSkin.clear();
    for (auto& [id, inst] : m_rigged)
        if (!inst->skinned.empty() && inst->skinnedFrame != m_frame &&
            ((inst->visible && !inst->leader && mightBeVisible(*inst, f)) || (inst->isLeader && inst->followers)))
            m_toSkin.push_back(inst);
    if (!m_skinWorkers || m_toSkin.size() < 4) {
        for (Instance* inst : m_toSkin) skinInstance(*inst, frameIndex);
        return;
    }
    // Vulkan's buffers are written from any thread; GL (a browser) only from the one that owns its context.
    const bool uploadHere = m_app->glTier();
    const std::function<void(size_t)> job = [this, frameIndex, uploadHere](size_t i) { skinInstance(*m_toSkin[i], frameIndex, !uploadHere); };
    m_skinWorkers->run(m_toSkin.size(), job);
    if (uploadHere)
        for (Instance* inst : m_toSkin) uploadSkinned(*inst, frameIndex);
}

float ModelModule::shadowMinRadius(const glm::mat4& lightViewProj) const {
    // The GL tier has no Vulkan shadow map to ask: it skips nothing (it used to crash here when Vulkan could not start and GL took over).
    if (m_shadowMinTexels <= 0.0f || m_app->glTier()) return 0.0f;
    const float perMetre = ShadowMap::texelsPerMetre(lightViewProj, m_app->shadowMap().tileResolution());
    return perMetre > 0.0f ? m_shadowMinTexels / perMetre : 0.0f;
}

bool ModelModule::mightBeVisible(const Instance& inst, const Frustum& f) const {
    // Deformed parts (breakables) and ragdolls can be anywhere: always drawn.
    if ((!inst.deformed.empty() && !inst.deformedInModelSpace) || !inst.worldOverride.empty()) return true;
    const ModelData& d = m_models.at(inst.model)->data;
    glm::vec3 mn = d.boundsMin, mx = d.boundsMax;
    if (!inst.skinned.empty() || !inst.deformed.empty()) {
        // Animation moves limbs past the bind-pose bounds: a margin.
        glm::vec3 pad = (mx - mn) * 0.25f;
        mn -= pad;
        mx += pad;
    }
    glm::vec3 wmn, wmx;
    transformAabb(mn, mx, inst.transform, wmn, wmx);
    if (!f.intersectsAabb(wmn, wmx)) return false;
    if (m_shadowMinRadius > 0.0f && glm::length(wmx - wmn) * 0.5f < m_shadowMinRadius) return false; // PF6: a speck in this cascade
    // ENG-F13: hidden behind what was on screen two frames ago (the camera's view only), worked out once per
    // instance and draw: skinning, batching and the single draws all ask.
    if (m_occlusion) {
        if (inst.occlusionPass != m_viewPass) {
            inst.occlusionPass = m_viewPass;
            inst.occluded = occludedBy(*m_occlusion, wmn, wmx);
        }
        if (inst.occluded) {
            if (m_countOccluded) ++m_occluded;
            return false;
        }
    }
    return true;
}

// Groups visible, rigid (not skinned, not deformed) instances of the same
// model, texture and overlay setting. Groups of 2+ are drawn instanced;
// singles stay on the normal path (no instance buffer for one copy).
void ModelModule::buildBatches(const Frustum& f, std::vector<Batch>& out, std::vector<InstanceGpu>& data, bool markDrawn,
                               const glm::vec3* eye, bool fades) {
    out.clear();
    data.clear();
    if (!m_instancing) return;
    // The groups are kept between frames (m_drawGroups); this only picks each
    // group's instances this pass can see and splits them by level of detail.
    size_t used = 0;
    const int lods = static_cast<int>(m_lodSwitch.size()) + 2; // the full mesh, its levels, the impostor
    m_drawGroups.collect(
        lods,
        // The same bounds mightBeVisible() tests for a rigid instance, read
        // side by side: most instances end here without being touched.
        [&](const glm::vec3& lo, const glm::vec3& hi, uint8_t flags) { return drawCandidate(f, lo, hi, flags); },
        [&](Instance& inst, const DrawGroupKey&) {
            if (!inst.visible || inst.toon || !inst.deformed.empty() || !inst.worldOverride.empty() || !inst.skinned.empty() ||
                !inst.materialColors.empty() || !inst.materialTextures.empty() || inst.hasAlphaParts || (shownOpacity(inst) < 1.0f && m_fadePipeline))
                return false; // an own material colour (setMaterialColor) is drawn on its own; a see-through copy blended
            return mightBeVisible(inst, f);
        },
        [](const Instance& inst) { return inst.lod; },
        [&](const DrawGroupKey& key, int lod, const std::vector<Instance*>& list) {
            if (used == m_batchLists.size()) m_batchLists.emplace_back();
            BatchList& b = m_batchLists[used++];
            const auto texture = rhi::BindGroup{ key.texture };
            b.batch = Batch{ static_cast<ModelId>(key.model), texture, key.overlay, lod, 0, 0 };
            b.items.assign(list.begin(), list.end());
        },
        m_batchScratch);
    std::vector<BatchList*> kept;
    kept.reserve(used);
    for (size_t k = 0; k < used; ++k) kept.push_back(&m_batchLists[k]);
    if (eye) {
        // Nearest first, inside each instanced draw and across draws.
        std::vector<glm::vec3> nearest(kept.size()), pos;
        std::vector<Instance*> sorted;
        for (size_t k = 0; k < kept.size(); ++k) {
            std::vector<Instance*>& list = kept[k]->items;
            pos.resize(list.size());
            for (size_t i = 0; i < list.size(); ++i) pos[i] = glm::vec3(list[i]->transform[3]);
            sorted.clear();
            for (uint32_t i : frontToBackOrder(pos, *eye)) sorted.push_back(list[i]);
            list.swap(sorted);
            nearest[k] = glm::vec3(list.front()->transform[3]);
        }
        std::vector<BatchList*> byDistance;
        byDistance.reserve(kept.size());
        for (uint32_t k : frontToBackOrder(nearest, *eye)) byDistance.push_back(kept[k]);
        kept.swap(byDistance);
    } else {
        ++m_shadowStamp; // a shadow pass: its singles loop skips what is marked with this
    }
    // Cross-fades (first view): an instance fading between levels is drawn
    // again at the level it leaves, in the pixels the new level does not
    // take yet, in a batch of its own per level it fades out of.
    size_t fadeUsed = 0;
    if (fades && !m_fading.empty()) {
        for (BatchList* bl : kept)
            for (Instance* inst : bl->items) {
                if (inst->fadeFrom < 0) continue;
                BatchList* into = nullptr;
                for (size_t k = 0; k < fadeUsed && !into; ++k) {
                    const Batch& x = m_fadeLists[k].batch;
                    if (x.model == bl->batch.model && x.textureOverride == bl->batch.textureOverride && x.overlay == bl->batch.overlay && x.lod == inst->fadeFrom)
                        into = &m_fadeLists[k];
                }
                if (!into) {
                    if (fadeUsed == m_fadeLists.size()) m_fadeLists.emplace_back();
                    into = &m_fadeLists[fadeUsed++];
                    into->batch = bl->batch;
                    into->batch.lod = inst->fadeFrom;
                    into->batch.fadingOut = true;
                    into->items.clear();
                }
                into->items.push_back(inst);
            }
    }
    for (size_t k = 0; k < fadeUsed; ++k) kept.push_back(&m_fadeLists[k]);
    for (BatchList* bl : kept) {
        Batch b = bl->batch;
        b.first = static_cast<uint32_t>(data.size());
        b.count = static_cast<uint32_t>(bl->items.size());
        const bool windy = glm::length(glm::vec2(m_wind.x, m_wind.z)) > 1e-4f;
        MotionBatch moving{ b.model, static_cast<uint32_t>(m_motionData.size()), 0 };
        for (Instance* inst : bl->items) {
            const glm::vec2 keep = fades && inst->fadeFrom >= 0 ? lodFadeKeep(inst->fade, !b.fadingOut) : lodKeepAll();
            data.push_back({ inst->transform, glm::vec4(inst->tint, inst->sway), glm::vec4(keepOf(*inst, keep), 0.0f, 0.0f) }); // tint.a: the wind sway
            if (markDrawn) inst->batchedFrame = m_viewPass;
            else inst->shadowBatched = m_shadowStamp;
            // A camera view's copies that sway or moved: their motion vectors are drawn (recordMotionVectors).
            if (markDrawn && eye && ((windy && inst->sway > 0.0f) || inst->transform != inst->prevTransform)) {
                m_motionData.push_back({ inst->transform, inst->prevTransform, glm::vec4(inst->sway, 0.0f, 0.0f, 0.0f) });
                ++moving.count;
            }
        }
        if (moving.count) m_motionBatches.push_back(moving);
        out.push_back(b);
    }
}

// Impostor cards (docs/LOD.md "Impostors"): the instanced batches at the card level (in this view's instance buffer)
// and single instances' cards (m_cardData), six vertices each, lit by impostor_card.frag.
void ModelModule::drawCards(const RenderContext& ctx, int pass, const rhi::BindGroup* sets) {
    if (m_cardDraws.empty() || !m_impostorPipeline) return;
    if (!m_cardData.empty()) {
        auto& buf = m_cardBuffers[pass][ctx.frameIndex];
        size_t& cap = m_cardCapacity[pass][ctx.frameIndex];
        if (!buf || cap < m_cardData.size()) {
            cap = std::max<size_t>(64, m_cardData.size() * 2);
            buf = m_app->gpu().createBuffer({ sizeof(InstanceGpu) * cap, rhi::kVertexBuffer, rhi::Memory::Upload });
        }
        buf->upload(m_cardData.data(), sizeof(InstanceGpu) * m_cardData.size());
    }
    m_impostorPipeline->bind(*ctx.list);
    ctx.list->bindGroups(*m_impostorPipeline, 0, std::span<const rhi::BindGroup>(sets, 4));
    rhi::BindGroup bound{};
    for (const CardDraw& d : m_cardDraws) {
        const LoadedModel& lm = *m_models[d.model];
        const LoadedModel::Impostor& imp = *lm.impostor;
        if (imp.set != bound) {
            rhi::BindGroup set = imp.set;
            ctx.list->bindGroups(*m_impostorPipeline, 2, std::span<const rhi::BindGroup>(&set, 1));
            bound = imp.set;
        }
        const GpuMaterial& mat = lm.materials.empty() ? GpuMaterial{ glm::vec3(1.0f), 0.0f, 0.8f } : lm.materials.front();
        PushConstants pc{ glm::mat4(glm::vec4(imp.centre, imp.radius), glm::vec4(static_cast<float>(imp.frames), m_impostorBlend ? 1.0f : 0.0f, m_impostorBlend && imp.depth ? 1.0f : 0.0f, m_impostorPull), glm::vec4(0.0f),
                                    glm::vec4(0.0f)),
                          glm::vec4(mat.metallic, mat.roughness, 0.0f, 0.0f), glm::vec4(1.0f) };
        ctx.list->pushConstants(*m_impostorPipeline, rhi::kVertex | rhi::kFragment, 0, sizeof(pc), &pc);
        const rhi::BufferRef buffer = (d.single ? m_cardBuffers[pass][ctx.frameIndex] : m_instanceBuffers[pass][ctx.frameIndex])->ref();
        ctx.list->bindVertexBuffer(0, buffer, sizeof(InstanceGpu) * d.first);
        ctx.list->draw(6, d.count, 0, 0);
        ++m_drawCalls;
        if (ctx.viewIndex == 0) m_impostorsDrawn += d.count;
    }
    m_cardDraws.clear();
}

void ModelModule::uploadInstances(int pass, uint32_t frameIndex, const std::vector<InstanceGpu>& data) {
    if (data.empty()) return;
    auto& buf = m_instanceBuffers[pass][frameIndex];
    size_t& cap = m_instanceCapacity[pass][frameIndex];
    if (!buf || cap < data.size()) {
        cap = std::max<size_t>(64, data.size() * 2);
        buf = m_app->gpu().createBuffer({ sizeof(InstanceGpu) * cap, rhi::kVertexBuffer, rhi::Memory::Upload });
    }
    buf->upload(data.data(), sizeof(InstanceGpu) * data.size());
}

void ModelModule::renderShadow(const ShadowRenderContext& ctx) {
    // Lamp bodies (setPointShadowCaster) sit out a point light's pass: hidden for it, shown again after.
    std::vector<Instance*> sitOut;
    if (ctx.pointLight >= 0)
        for (InstanceId id : m_noPointShadow)
            if (auto it = m_instances.find(id); it != m_instances.end() && it->second.visible) {
                it->second.visible = false;
                sitOut.push_back(&it->second);
            }
    // Split screen (setModifierViews): a copy drawn only in other views casts no shadow in this one either.
    for (Instance* inst : sitOutOfView(ctx.viewIndex, true)) sitOut.push_back(inst);
    renderShadowPass(ctx);
    for (Instance* inst : sitOut) inst->visible = true;
}

void ModelModule::renderShadowPass(const ShadowRenderContext& ctx) {
    m_occlusion = nullptr; // the light sees what the camera's map hides
    // renderShadow runs first each frame (see Application's frame loop), once per view and cascade; with shadows off
    // it does not run at all, and renderView moves the frame on instead (G598).
    if (ctx.tile == 0) frameAtShadows(m_frame, m_frameMoved);
    const int pass = static_cast<int>(kMaxViews + std::min(ctx.tile, kShadowPasses - 1));
    m_shadowPipeline->bind(*ctx.list);
    // Cull against the light's own frustum: things off camera still cast
    // shadows into view, things outside the shadow map can't.
    const Frustum lightFrustum = Frustum::fromViewProj(ctx.lightViewProj);
    // PF6: in a sun cascade, casters under m_shadowMinTexels texels of radius are skipped (mightBeVisible; the
    // GPU culler gets the same radius per pass). Point lights' faces are perspective: all cast.
    m_shadowMinRadius = ctx.pointLight < 0 ? shadowMinRadius(ctx.lightViewProj) : 0.0f;
    struct ResetMinRadius {
        float& r;
        ~ResetMinRadius() { r = 0.0f; }
    } resetMinRadius{ m_shadowMinRadius };
    if (m_showMeshes) skinVisible(lightFrustum, ctx.frameIndex);
    // GPU culling: this cascade's copies were picked on the GPU; the loop
    // below skips them. Point lights stay on the CPU path.
    // Task 148c: a point light's faces walk only the copies within its reach (pointCandidates).
    const std::vector<PointCandidate>* nearLight = m_showMeshes && ctx.pointLight >= 0 && m_pointCull ? &pointCandidates(ctx.pointLight) : nullptr;
    bool gpu = false;
    if (m_showMeshes && ctx.pointLight < 0) {
        const ShadowSplit split(*m_app, ctx, "models gpu-culled");
        gpu = drawGpuCulled(*ctx.list, ctx.viewIndex * (1 + ShadowMap::kCascades) + 1 + ctx.cascade, true, &ctx.lightViewProj);
    }
    if (gpu) m_shadowPipeline->bind(*ctx.list);
    // Instanced groups first; what they drew is skipped below.
    if (m_showMeshes) {
        if (gpu) {
            m_batches.clear();
            m_instanceData.clear();
        } else if (nearLight) {
            buildPointBatches(lightFrustum, *nearLight);
        } else {
            buildBatches(lightFrustum, m_batches, m_instanceData, false);
        }
        buildPoseBatches(lightFrustum, m_poseBatches, m_instanceData, false);
        uploadInstances(pass, ctx.frameIndex, m_instanceData);
        if (!m_batches.empty() || !m_poseBatches.empty()) {
            const ShadowSplit split(*m_app, ctx, "models instanced");
            m_instancedShadowPipeline->bind(*ctx.list);
            ShadowPushConstants pc{ ctx.lightViewProj, glm::mat4(windPush(), glm::vec4(0.0f), glm::vec4(0.0f), glm::vec4(0.0f)) };
            ctx.list->pushConstants(*m_instancedShadowPipeline, rhi::kVertex, 0, sizeof(pc), &pc);
            ShadowBinder caster{ *ctx.list, *m_instancedShadowPipeline, m_cutoutInstancedShadowPipeline.get(), pc, m_instancedShadowPipeline.get() };
            const rhi::BufferRef ib = m_instanceBuffers[pass][ctx.frameIndex]->ref();
            for (const Batch& b : m_batches) {
                const LoadedModel& lm = *m_models[b.model];
                uint64_t off = sizeof(InstanceGpu) * b.first;
                ctx.list->bindVertexBuffer(1, ib, off);
                for (const GpuMesh& gm : lm.meshes) {
                    const GpuMaterial& mat = lm.materials[gm.material];
                    caster.use(mat.cutout, mat.textureSet);
                    drawStatic(*ctx.list, gm, b.lod, b.count);
                }
            }
            for (const PoseBatch& b : m_poseBatches) {
                const LoadedModel& lm = *m_models[b.model];
                Instance& leader = m_instances.at(b.leader);
                ctx.list->bindVertexBuffer(1, ib, sizeof(InstanceGpu) * b.first);
                size_t si = 0;
                for (const GpuMesh& gm : lm.meshes) {
                    if (!gm.skinned) {
                        drawStatic(*ctx.list, gm, b.lod, b.count);
                        continue;
                    }
                    SkinnedBuffers& sb = leader.skinned[si++];
                    const GpuLod* lod = lodIndices(gm, b.lod);
                    ctx.list->bindVertexBuffer(0, sb.vertices[ctx.frameIndex]->ref(), 0);
                    ctx.list->bindIndexBuffer((lod ? lod->indices.get() : sb.indices.get())->ref(), 0, rhi::IndexType::U32);
                    ctx.list->drawIndexed(lod ? lod->count : sb.indexCount, b.count, 0, 0, 0);
                }
            }
            m_shadowPipeline->bind(*ctx.list);
        }
    }
    // Group by group, the stored bounds first: what the light can't see is
    // never touched (khy/DrawGroups.h).
    if (!m_showMeshes) return;
    auto drawSingle = [&](Instance& inst) {
        if (!inst.visible) return;
        if (!mightBeVisible(inst, lightFrustum)) return;
        if (!gpu && !m_batches.empty() && inst.shadowBatched == m_shadowStamp) return; // drawn instanced above
        if (inst.leader && inst.poseDrawn == m_poseStamp) return; // drawn with its shared pose above
        skinInstance(inst, ctx.frameIndex);
        if (!inst.deformed.empty()) {
            uploadDeformed(inst, ctx.frameIndex);
            ShadowPushConstants pc{ ctx.lightViewProj, inst.deformedInModelSpace ? inst.transform : glm::mat4(1.0f) }; // else already world space
            ctx.list->pushConstants(*m_shadowPipeline, rhi::kVertex, 0, sizeof(pc), &pc);
            for (SkinnedBuffers& sb : inst.deformed) {
                if (!sb.indexCount) continue;
                ctx.list->bindVertexBuffer(0, sb.vertices[ctx.frameIndex]->ref(), 0);
                ctx.list->bindIndexBuffer(sb.indices->ref(), 0, rhi::IndexType::U32);
                ctx.list->drawIndexed(sb.indexCount, 1, 0, 0, 0);
            }
            return;
        }
        ShadowPushConstants pc{ ctx.lightViewProj, inst.transform };
        ctx.list->pushConstants(*m_shadowPipeline, rhi::kVertex, 0, sizeof(pc), &pc);
        const LoadedModel& lm = *m_models[inst.model];
        ShadowBinder caster{ *ctx.list, *m_shadowPipeline, m_cutoutShadowPipeline.get(), pc, m_shadowPipeline.get() };
        size_t si = 0;
        for (const GpuMesh& gm : lm.meshes) {
            const GpuMaterial& mat = lm.materials[gm.material];
            caster.use(!gm.skinned && mat.cutout, mat.textureSet);
            if (gm.skinned) {
                SkinnedBuffers& sb = drawnSkin(inst, si++);
                const GpuLod* lod = lodIndices(gm, inst.lod);
                ctx.list->bindVertexBuffer(0, sb.vertices[ctx.frameIndex]->ref(), 0);
                ctx.list->bindIndexBuffer((lod ? lod->indices.get() : sb.indices.get())->ref(), 0, rhi::IndexType::U32);
                ctx.list->drawIndexed(lod ? lod->count : sb.indexCount, 1, 0, 0, 0);
            } else {
                drawStatic(*ctx.list, gm, inst.lod, 1);
            }
        }
        if (caster.bound != m_shadowPipeline.get()) m_shadowPipeline->bind(*ctx.list); // the next instance expects the plain one
    };
    const ShadowSplit singles(*m_app, ctx, "models single");
    if (nearLight) {
        for (const PointCandidate& c : *nearLight)
            if (drawCandidate(lightFrustum, c.lo, c.hi, c.flags)) drawSingle(*c.inst);
        return;
    }
    for (const auto& group : m_drawGroups.groups()) {
        for (size_t gi = 0; gi < group.members.size(); ++gi) {
            if (gpu && (group.flags[gi] & kDrawGpu)) continue; // drawn on the GPU's list above
            if (!drawCandidate(lightFrustum, group.lo[gi], group.hi[gi], group.flags[gi])) continue;
            drawSingle(*group.members[gi]);
        }
    }
}

const std::vector<ModelModule::PointCandidate>& ModelModule::pointCandidates(int light) {
    if (m_pointCandidates.size() <= static_cast<size_t>(light)) m_pointCandidates.resize(static_cast<size_t>(light) + 1);
    PointCandidates& pc = m_pointCandidates[static_cast<size_t>(light)];
    if (pc.frame == m_frame) return pc.list;
    pc.frame = m_frame;
    pc.list.clear();
    const Light& l = m_app->lighting().lights[static_cast<size_t>(light)];
    const glm::vec3 lo = l.position - glm::vec3(l.shadowRange), hi = l.position + glm::vec3(l.shadowRange);
    const auto& groups = m_drawGroups.groups();
    for (size_t g = 0; g < groups.size(); ++g) {
        const auto& group = groups[g];
        for (size_t gi = 0; gi < group.members.size(); ++gi) {
            const uint8_t flags = group.flags[gi];
            if (!(flags & kDrawShown)) continue;
            const glm::vec3& a = group.lo[gi];
            const glm::vec3& b = group.hi[gi];
            const bool loose = (flags & kDrawLoose) != 0; // can be anywhere: every face tests it
            if (!loose && (a.x > hi.x || b.x < lo.x || a.y > hi.y || b.y < lo.y || a.z > hi.z || b.z < lo.z)) continue;
            pc.list.push_back({ group.members[gi], a, b, static_cast<uint32_t>(g), flags });
        }
    }
    return pc.list;
}

// buildBatches for a point light's face, over its candidates: the same copies, grouped the same way (their draw
// group and level, two or more to a batch), so the face draws what it drew before.
void ModelModule::buildPointBatches(const Frustum& f, const std::vector<PointCandidate>& near) {
    m_batches.clear();
    m_instanceData.clear();
    if (!m_instancing) return;
    ++m_shadowStamp; // as buildBatches: the singles loop skips what is marked with this
    auto& pick = m_pointBatchScratch;
    pick.clear();
    const int lods = static_cast<int>(m_lodSwitch.size()) + 2;
    for (const PointCandidate& c : near) {
        if (!drawCandidate(f, c.lo, c.hi, c.flags)) continue;
        Instance& inst = *c.inst;
        if (!inst.visible || inst.toon || !inst.deformed.empty() || !inst.worldOverride.empty() || !inst.skinned.empty()) continue;
        if (!mightBeVisible(inst, f)) continue;
        if (inst.lod < 0 || inst.lod >= lods) continue;
        pick.emplace_back((static_cast<uint64_t>(c.group) << 8) | static_cast<uint64_t>(inst.lod), &inst);
    }
    std::stable_sort(pick.begin(), pick.end(), [](const auto& x, const auto& y) { return x.first < y.first; });
    const auto& groups = m_drawGroups.groups();
    for (size_t i = 0; i < pick.size();) {
        size_t j = i + 1;
        while (j < pick.size() && pick[j].first == pick[i].first) ++j;
        if (j - i >= 2) {
            const auto& key = groups[static_cast<size_t>(pick[i].first >> 8)].key;
            Batch b{ static_cast<ModelId>(key.model), rhi::BindGroup{ key.texture }, key.overlay,
                     static_cast<int>(pick[i].first & 0xffu), static_cast<uint32_t>(m_instanceData.size()), static_cast<uint32_t>(j - i) };
            for (size_t k = i; k < j; ++k) {
                Instance* inst = pick[k].second;
                m_instanceData.push_back({ inst->transform, glm::vec4(inst->tint, inst->sway), glm::vec4(keepOf(*inst, lodKeepAll()), 0.0f, 0.0f) });
                inst->shadowBatched = m_shadowStamp;
            }
            m_batches.push_back(b);
        }
        i = j;
    }
}

// outline > 0: the outline pass (model_outline.vert reads its width from material.z).
// lod: the level to draw; keep: the cross-fade's pixels (khy::lodFadeKeep).
void ModelModule::drawInstanceParts(const RenderContext& ctx, Instance& inst, Pipeline& pipe, float outline, int lod, glm::vec2 keep,
                                    rhi::BindGroup& boundTexture) {
    const uint32_t pcStages = rhi::kVertex | rhi::kFragment;
    skinInstance(inst, ctx.frameIndex);
    uploadDeformed(inst, ctx.frameIndex);
    const LoadedModel& lm = *m_models[inst.model];
    const bool deformed = !inst.deformed.empty();
    const bool worldSpace = deformed && !inst.deformedInModelSpace;
    // setLightmap: its baked mask in set 3 (where the overlay is) and material.z -1 tells the shaders so (model.vert,
    // model_main.glsl); not for an outline or toon pass. The overlay goes back after it.
    const bool baked = inst.lightmapSet && deformed && outline <= 0.0f && !inst.toon;
    if (baked) ctx.list->bindGroups(pipe, 3, std::span<const rhi::BindGroup>(&inst.lightmapSet, 1));
    size_t si = 0;
    for (const GpuMesh& gm : lm.meshes) {
        const GpuMaterial& mat = lm.materials[gm.material];
        // setMaterialAlpha: the solid pass leaves the blended materials out, the blended pass only draws them
        const float partAlpha = inst.hasAlphaParts ? partAlphaOf(inst, gm.material) : 1.0f;
        if ((m_partMode == 1 && partAlpha < 1.0f) || (m_partMode == 2 && partAlpha >= 1.0f)) {
            if (!deformed && gm.skinned) ++si; // (the skin buffers are counted per skinned part)
            continue;
        }
        // A texture variant (e.g. Synty's _Texture_02) replaces the
        // atlas of every textured material; untextured ones keep
        // their plain color.
        rhi::BindGroup tex = mat.textureSet ? mat.textureSet : m_defaultSurface;
        if (inst.textureOverride && mat.albedo) tex = inst.textureOverride;
        // a picture of this copy's own for this one material (setMaterialTexture: a paint decal) wins over both
        if (gm.material < inst.materialTextures.size() && inst.materialTextures[gm.material]) tex = inst.materialTextures[gm.material];
        if (tex != boundTexture) {
            ctx.list->bindGroups(pipe, 2, std::span<const rhi::BindGroup>(&tex, 1));
            boundTexture = tex;
        }
        float tile = baked ? -1.0f : inst.overlay && !inst.toon ? m_overlayTile : 0.0f;
        // Deformed parts are already in world space (identity
        // model matrix) but their overlay positions are in model
        // space: overlayScale carries the object's scale for them.
        PushConstants pc{ worldSpace ? glm::mat4(1.0f) : inst.transform,
                          glm::vec4(mat.metallic, mat.roughness, outline > 0.0f ? outline : tile, m_overlayStrength),
                          glm::vec4(baseColorOf(inst, gm.material, mat) * inst.tint, worldSpace ? instanceScale(inst.transform) : 0.0f),
                          glm::vec4(m_partMode == 2 ? glm::vec2(0.0f, 8.0f + std::min(partAlpha, shownOpacity(inst))) : keep,
                                    inst.skinned.empty() ? 0.0f : 1.0f, static_cast<float>(tex == mat.textureSet ? mat.feedback : 0u)),
                          glowPush(mat) }; // keep.z: a character (no snow); keep.w: streaming's slot
        ctx.list->pushConstants(pipe, pcStages, 0, sizeof(pc), &pc);
        if (deformed) {
            SkinnedBuffers& sb = inst.deformed[gm.meshIndex];
            if (sb.indexCount) {
                ctx.list->bindVertexBuffer(0, sb.vertices[ctx.frameIndex]->ref(), 0);
                ctx.list->bindIndexBuffer(sb.indices->ref(), 0, rhi::IndexType::U32);
                ctx.list->drawIndexed(sb.indexCount, 1, 0, 0, 0);
            }
        } else if (gm.skinned) {
            SkinnedBuffers& sb = drawnSkin(inst, si++);
            const GpuLod* level = lodIndices(gm, lod);
            ctx.list->bindVertexBuffer(0, sb.vertices[ctx.frameIndex]->ref(), 0);
            ctx.list->bindIndexBuffer((level ? level->indices.get() : sb.indices.get())->ref(), 0, rhi::IndexType::U32);
            ctx.list->drawIndexed(level ? level->count : sb.indexCount, 1, 0, 0, 0);
        } else {
            drawStatic(*ctx.list, gm, lod, 1);
        }
        ++m_drawCalls;
    }
    if (baked) {
        const rhi::BindGroup overlay = m_overlaySet ? m_overlaySet : ctx.defaultMaterialGroup;
        ctx.list->bindGroups(pipe, 3, std::span<const rhi::BindGroup>(&overlay, 1));
    }
}

void ModelModule::renderTranslucent(const RenderContext& ctx) {
    if (m_seeThroughDraws.empty() || !m_fadePipeline || !m_fadeDepthPipeline) return;
    // Farthest first, so two see-through copies one behind the other blend in order (Unity's and Godot's transparent queue).
    // Credit: idea only (no code taken): back-to-front sorting of see-through draws, as Godot (https://godotengine.org, MIT) and Unity do.
    std::stable_sort(m_seeThroughDraws.begin(), m_seeThroughDraws.end(), [&](const auto& a, const auto& b) {
        const glm::vec3 da = glm::vec3(a.first->transform[3]) - ctx.cameraPos, db = glm::vec3(b.first->transform[3]) - ctx.cameraPos;
        return glm::dot(da, da) > glm::dot(db, db);
    });
    rhi::BindGroup overlay = m_overlaySet ? m_overlaySet : ctx.defaultMaterialGroup;
    rhi::BindGroup sets[] = { ctx.lightingGroup, ctx.shadowMapGroup, m_defaultSurface, overlay };
    // KHY_SEE_THROUGH_DEPTH=0 (developer builds): colour only, no nearest-surface depth first, as before G388 (the before
    // of a proof film), as DynamicMeshRenderer::drawSeeThroughFade. (BUILD 15ad44dee, G418: the switch was read only
    // there, so CB's faded walls, which are models, gave the same picture with it.)
    static const bool depthFirst = [] { const char* v = dev::env("KHY_SEE_THROUGH_DEPTH"); return !(v && *v == '0'); }();
    for (const auto& [inst, lod] : m_seeThroughDraws)
        for (Pipeline* pipe : { m_fadeDepthPipeline.get(), m_fadePipeline.get() }) {
            if (pipe == m_fadeDepthPipeline.get() && !depthFirst) continue;
            pipe->bind(*ctx.list);
            ctx.list->bindGroups(*pipe, 0, std::span<const rhi::BindGroup>(sets, 4));
            rhi::BindGroup bound = m_defaultSurface;
            m_partMode = inst->hasAlphaParts && shownOpacity(*inst) >= 1.0f ? 2 : 0; // only its glass, unless the whole copy fades
            drawInstanceParts(ctx, *inst, *pipe, 0.0f, lod, keepOf(*inst, lodKeepAll()), bound);
            m_partMode = 0;
        }
    m_seeThroughDraws.clear();
}

void ModelModule::render(const RenderContext& ctx) {
    // Split screen (setModifierViews): the copies not drawn in this view sit it out.
    // (setShadowFromUnmodified: its shadow-only twin sits out every view, one view too)
    const std::vector<Instance*> sitOut = (ctx.viewCount > 1 || !m_viewLimited.empty()) ? sitOutOfView(ctx.viewIndex) : std::vector<Instance*>{};
    renderView(ctx);
    for (Instance* inst : sitOut) inst->visible = true;
}

void ModelModule::renderView(const RenderContext& ctx) {
    // Split screen: once per view; the stats add up the views.
    if (ctx.viewIndex == 0) {
        // A new frame whose shadow pass did not run (shadows off): without this m_frame stood still, and a copy that
        // was drawn instanced once (two bikes alike) kept counting as "drawn instanced above" after it left the batch
        // (a dented body, deformed in place: G598), so it was never drawn again. CPU skinning keyed on it too.
        frameAtView(m_frame, m_frameMoved);
        m_drawCalls = 0;
        m_culled = 0;
        m_occluded = 0;
        m_instancedCount = 0;
    }
    m_viewPass = m_frame * kMaxViews + ctx.viewIndex;
    const int pass = static_cast<int>(std::min(ctx.viewIndex, kMaxViews - 1));
    // Frustum culling (docs/OPTIMIZATION.md #23): an instance entirely outside
    // the view is neither skinned, uploaded nor drawn.
    const Frustum frustum = Frustum::fromViewProj(ctx.proj * ctx.view);
    // Occlusion culling (ENG-F13): the renderer's depth map, for the first view (null in split screen or when off).
    m_occlusion = ctx.viewIndex == 0 && !m_app->glTier() ? m_app->renderer().occlusionMap() : nullptr;
    rhi::BindGroup overlay = m_overlaySet ? m_overlaySet : ctx.defaultMaterialGroup;
    rhi::BindGroup sets[] = { ctx.lightingGroup, ctx.shadowMapGroup, m_defaultSurface, overlay };
    const uint32_t pcStages = rhi::kVertex | rhi::kFragment;
    if (m_showMeshes) {
        if (ctx.viewIndex > 0) updateLods(ctx.cameraPos, ctx.proj, false); // the first view's: computeEveryFrame
        // Instancing (docs/OPTIMIZATION.md #25): 2+ visible copies of the same
        // rigid model (same texture/overlay) are one draw per mesh part.
        // GPU culling: this view's copies were picked on the GPU (computeEveryFrame).
        // Without it (or when it can't), the CPU builds the batches, with LOD
        // cross-fades in the first view and impostor cards for the last level.
        // Task 148c: with the depth prepass, the copies' depth first, then their shading over it without
        // writing depth (each pixel shaded once: early-Z rejects every surface behind the nearest).
        const bool prepass = depthPrepassActive() && m_instancedAfterPrepassPipeline;
        Pipeline* shadedPipe = prepass ? m_instancedAfterPrepassPipeline.get() : m_instancedPipeline.get();
        // 148b: where Models.render spends its GPU time: the prepass, the copies drawn from the GPU's list, and the rest.
        std::optional<Renderer::GpuZone> zone;
        // Vulkan only: the GL tier (and the web) has no Renderer to time them with (calling it there is a crash).
        const auto timeGpu = [&](const char* name) {
            if (!m_app->glTier()) zone.emplace(m_app->renderer(), m_app->gpuZoneId(name));
        };
        if (prepass) timeGpu("models: depth prepass");
        if (prepass) {
            m_prepassPipeline->bind(*ctx.list);
            ctx.list->bindGroups(*m_prepassPipeline, 0, std::span<const rhi::BindGroup>(sets, 4));
            drawGpuCulled(*ctx.list, ctx.viewIndex * (1 + ShadowMap::kCascades), false, nullptr, m_prepassPipeline.get(), true);
        }
        timeGpu("models: copies from the GPU list");
        if (m_gpuCulling) {
            shadedPipe->bind(*ctx.list);
            ctx.list->bindGroups(*shadedPipe, 0, std::span<const rhi::BindGroup>(sets, 4));
        }
        const bool gpu = drawGpuCulled(*ctx.list, ctx.viewIndex * (1 + ShadowMap::kCascades), false, nullptr, shadedPipe);
        // Their cross-fades: the level each fading copy leaves, in the pixels the new one has not taken yet.
        if (gpu && ctx.viewIndex == 0 && m_gpuFadePass != ~0u) drawGpuCulled(*ctx.list, m_gpuFadePass, false, nullptr);
        timeGpu("models: CPU batches, single models, cards");
        const int cardLod = impostorLevel();
        m_cardDraws.clear();
        m_cardData.clear();
        if (ctx.viewIndex == 0) m_impostorsDrawn = 0;
        const bool fades = ctx.viewIndex == 0 && m_lodFade > 0.0f; // cross-fades in the first view
        if (gpu) {
            m_batches.clear();
            m_instanceData.clear();
        } else {
            buildBatches(frustum, m_batches, m_instanceData, true, &ctx.cameraPos, fades);
        }
        // Shared poses (ENG-F73): their copies after the rigid ones, in the same buffer.
        buildPoseBatches(frustum, m_poseBatches, m_instanceData, true);
        uploadInstances(pass, ctx.frameIndex, m_instanceData);
        if (!m_batches.empty()) {
            m_instancedPipeline->bind(*ctx.list);
            ctx.list->bindGroups(*m_instancedPipeline, 0, std::span<const rhi::BindGroup>(sets, 4));
            const rhi::BufferRef ib = m_instanceBuffers[pass][ctx.frameIndex]->ref();
            rhi::BindGroup bound = m_defaultSurface;
            for (const Batch& b : m_batches) {
                const LoadedModel& lm = *m_models[b.model];
                if (lm.impostor && b.lod == cardLod) { // impostors: drawn as cards after the meshes
                    m_cardDraws.push_back({ b.model, b.first, b.count, false });
                    m_instancedCount += b.count;
                    continue;
                }
                uint64_t off = sizeof(InstanceGpu) * b.first;
                ctx.list->bindVertexBuffer(1, ib, off);
                for (const GpuMesh& gm : lm.meshes) {
                    const GpuMaterial& mat = lm.materials[gm.material];
                    rhi::BindGroup tex = mat.textureSet ? mat.textureSet : m_defaultSurface;
                    if (b.textureOverride && mat.albedo) tex = b.textureOverride;
                    if (tex != bound) {
                        ctx.list->bindGroups(*m_instancedPipeline, 2, std::span<const rhi::BindGroup>(&tex, 1));
                        bound = tex;
                    }
                    PushConstants pc{ glm::mat4(windPush(), glm::vec4(0.0f), glm::vec4(0.0f), glm::vec4(0.0f)),
                                      glm::vec4(mat.metallic, mat.roughness, b.overlay ? m_overlayTile : 0.0f, m_overlayStrength),
                                      glm::vec4(mat.color, 0.0f), glm::vec4(0.0f, 2.0f, 0.0f, static_cast<float>(tex == mat.textureSet ? mat.feedback : 0u)),
                                      glowPush(mat) };
                    ctx.list->pushConstants(*m_instancedPipeline, pcStages, 0, sizeof(pc), &pc);
                    drawStatic(*ctx.list, gm, b.lod, b.count);
                    ++m_drawCalls;
                }
                m_instancedCount += b.count;
            }
        }
        if (ctx.viewIndex == 0) m_sharedDrawn = 0;
        if (!m_poseBatches.empty()) {
            m_instancedPipeline->bind(*ctx.list);
            ctx.list->bindGroups(*m_instancedPipeline, 0, std::span<const rhi::BindGroup>(sets, 4));
            const rhi::BufferRef ib = m_instanceBuffers[pass][ctx.frameIndex]->ref();
            rhi::BindGroup bound = m_defaultSurface;
            for (const PoseBatch& b : m_poseBatches) {
                const LoadedModel& lm = *m_models[b.model];
                Instance& leader = m_instances.at(b.leader);
                ctx.list->bindVertexBuffer(1, ib, sizeof(InstanceGpu) * b.first);
                size_t si = 0;
                for (const GpuMesh& gm : lm.meshes) {
                    const GpuMaterial& mat = lm.materials[gm.material];
                    rhi::BindGroup tex = mat.textureSet ? mat.textureSet : m_defaultSurface;
                    if (b.textureOverride && mat.albedo) tex = b.textureOverride;
                    if (tex != bound) {
                        ctx.list->bindGroups(*m_instancedPipeline, 2, std::span<const rhi::BindGroup>(&tex, 1));
                        bound = tex;
                    }
                    PushConstants pc{ glm::mat4(windPush(), glm::vec4(0.0f), glm::vec4(0.0f), glm::vec4(0.0f)),
                                      glm::vec4(mat.metallic, mat.roughness, b.overlay ? m_overlayTile : 0.0f, m_overlayStrength),
                                      glm::vec4(mat.color, 0.0f), glm::vec4(0.0f, 2.0f, 0.0f, 0.0f), glowPush(mat) };
                    ctx.list->pushConstants(*m_instancedPipeline, pcStages, 0, sizeof(pc), &pc);
                    if (gm.skinned) {
                        // The leader's skinned vertices, every follower placed by its own matrix.
                        SkinnedBuffers& sb = leader.skinned[si++];
                        const GpuLod* lod = lodIndices(gm, b.lod);
                        ctx.list->bindVertexBuffer(0, sb.vertices[ctx.frameIndex]->ref(), 0);
                        ctx.list->bindIndexBuffer((lod ? lod->indices.get() : sb.indices.get())->ref(), 0, rhi::IndexType::U32);
                        ctx.list->drawIndexed(lod ? lod->count : sb.indexCount, b.count, 0, 0, 0);
                    } else {
                        drawStatic(*ctx.list, gm, b.lod, b.count);
                    }
                    ++m_drawCalls;
                }
                m_instancedCount += b.count;
                m_sharedDrawn += b.count;
            }
        }
        m_pipeline->bind(*ctx.list);
        ctx.list->bindGroups(*m_pipeline, 0, std::span<const rhi::BindGroup>(sets, 4));
        rhi::BindGroup boundTexture = m_defaultSurface;
        // Single draws nearest first too (early-Z, #37). Deformed parts are
        // in world space already (identity transform): they sort by their
        // own origin, i.e. last among close objects, which is harmless.
        skinVisible(frustum, ctx.frameIndex);
        m_singles.clear();
        m_toons.clear();
        m_seeThroughDraws.clear();
        std::vector<glm::vec3> singlePos;
        for (const auto& group : m_drawGroups.groups())
        for (size_t gi = 0; gi < group.members.size(); ++gi) {
            // The stored bounds first: what the view can't see is never touched (khy/DrawGroups.h).
            if (!(group.flags[gi] & kDrawShown)) continue;
            if (gpu && (group.flags[gi] & kDrawGpu)) continue; // drawn from the GPU's list above
            if (!drawCandidate(frustum, group.lo[gi], group.hi[gi], group.flags[gi])) { ++m_culled; continue; }
            Instance& inst = *group.members[gi];
            if (!inst.visible) continue;
            m_countOccluded = true; // each instance is counted once, here
            const bool visible = mightBeVisible(inst, frustum);
            m_countOccluded = false;
            if (!visible) { ++m_culled; continue; }
            if (inst.batchedFrame == m_viewPass) continue; // drawn instanced above
            if (inst.leader && inst.poseDrawn == m_poseStamp) continue; // drawn with its shared pose above
            if (inst.toon && m_toonPipeline) {
                m_toons.push_back(&inst);
                continue;
            }
            if (shownOpacity(inst) < 1.0f && m_fadePipeline) { // see-through: blended after everything opaque (renderTranslucent)
                if (shownOpacity(inst) > 0.0f) m_seeThroughDraws.push_back({ &inst, inst.lod });
                continue;
            }
            if (inst.hasAlphaParts && m_fadePipeline) m_seeThroughDraws.push_back({ &inst, inst.lod }); // its glass, blended later
            m_singles.push_back(&inst);
            singlePos.push_back(glm::vec3(inst.transform[3]));
        }
        // A level of a single instance: its mesh now, or its impostor card later.
        auto drawLevel = [&](Instance& inst, int lod, glm::vec2 keep) {
            if (lod == cardLod && m_models[inst.model]->impostor) {
                m_cardDraws.push_back({ inst.model, static_cast<uint32_t>(m_cardData.size()), 1, true });
                m_cardData.push_back({ inst.transform, glm::vec4(inst.tint, 0.0f), glm::vec4(keep, 0.0f, 0.0f) });
                return;
            }
            m_partMode = inst.hasAlphaParts && m_fadePipeline ? 1 : 0; // (the blended materials wait for renderTranslucent)
            drawInstanceParts(ctx, inst, *m_pipeline, 0.0f, lod, keep, boundTexture);
            m_partMode = 0;
        };
        for (uint32_t idx : frontToBackOrder(singlePos, ctx.cameraPos)) {
            Instance& inst = *m_singles[idx];
            if (fades && inst.fadeFrom >= 0) {
                // A cross-fade: the new level in its share of the pixels, the old one in the rest.
                drawLevel(inst, inst.lod, keepOf(inst, lodFadeKeep(inst.fade, true)));
                drawLevel(inst, inst.fadeFrom, keepOf(inst, lodFadeKeep(inst.fade, false)));
            } else {
                drawLevel(inst, inst.lod, keepOf(inst, lodKeepAll()));
            }
        }
        drawCards(ctx, pass, sets);
        // Toon instances (setToon): their shading, then their outline.
        for (Instance* inst : m_toons)
            for (Pipeline* pipe : { m_toonPipeline.get(), m_outlinePipeline.get() }) {
                if (pipe == m_outlinePipeline.get() && inst->outline <= 0.0f) continue;
                pipe->bind(*ctx.list);
                ctx.list->bindGroups(*pipe, 0, std::span<const rhi::BindGroup>(sets, 4));
                boundTexture = m_defaultSurface;
                drawInstanceParts(ctx, *inst, *pipe, pipe == m_outlinePipeline.get() ? inst->outline : 0.0f, inst->lod, keepOf(*inst, lodKeepAll()), boundTexture);
            }
    }

    m_occlusion = nullptr; // only this view's draws above use it
    if (!m_showBones) return;
    m_bonePipeline->bind(*ctx.list);
    sets[3] = ctx.defaultMaterialGroup;
    ctx.list->bindGroups(*m_bonePipeline, 0, std::span<const rhi::BindGroup>(sets, 4));
    m_boneMesh->bind(*ctx.list);
    for (auto& [id, inst] : m_instances) {
        if (!inst.visible || inst.locals.empty()) continue;
        const ModelData& data = m_models[inst.model]->data;
        std::vector<glm::mat4> world = currentBoneWorld(inst);
        for (size_t b = 0; b < data.bones.size(); ++b) {
            int p = data.bones[b].parent;
            if (p < 0) continue;
            glm::vec3 a = glm::vec3(inst.transform * world[static_cast<size_t>(p)][3]);
            glm::vec3 c = glm::vec3(inst.transform * world[b][3]);
            glm::vec3 d = c - a;
            float len = glm::length(d);
            if (len < 1e-4f) continue;
            glm::vec3 y = d / len;
            glm::vec3 x = glm::normalize(glm::cross(std::abs(y.y) < 0.99f ? glm::vec3(0, 1, 0) : glm::vec3(1, 0, 0), y));
            glm::vec3 z = glm::cross(x, y);
            float thick = std::clamp(len * 0.12f, 0.006f, 0.03f);
            glm::mat4 m(glm::vec4(x * thick, 0), glm::vec4(y * len, 0), glm::vec4(z * thick, 0), glm::vec4(a, 1));
            PushConstants pc{ m, glm::vec4(0.0f, 1.0f, 0.0f, 0.0f), glm::vec4(1.0f, 0.82f, 0.25f, 0.0f) };
            ctx.list->pushConstants(*m_bonePipeline, pcStages, 0, sizeof(pc), &pc);
            m_boneMesh->draw(*ctx.list);
        }
    }
}

void ModelModule::shutdown() {
    if (m_app && !m_app->glTier()) m_app->renderer().setObjectMotionWriter({});
    m_motionPipe.reset();
    m_motionInstancedPipe.reset();
    for (auto& b : m_motionInstances) b.reset();
    m_skinWorkers.reset();
    m_drawGroups.clear();
    stopGpuCuller();
    m_arena.reset();
    m_gpuSlots = GpuCullSlots{};
    m_gpuDraws.clear();
    m_gpuEligible = 0;
    m_gpuCulling = false;
    m_rigged.clear();
    m_moved.clear();
    m_attached.clear();
    m_instances.clear();
    m_skinPipeline.reset();
    m_skinGroupLayout.reset();
    m_models.clear();
    for (const auto& [key, set] : m_surfaceSets) m_app->gpu().releaseBindGroup(set);
    m_surfaceSets.clear();
    m_lightmaps.clear(); // each releases its set (LightmapTexture's destructor), while the device is still here
    m_streamSurfaces.clear();
    m_feedbackBySet.clear();
    if (m_streamListener) m_app->textureStreamer().onReplaced[m_streamListener - 1] = nullptr; // never set on GL
    m_streamListener = 0;
    m_defaultSurface = {};
    m_surfaceLayout.reset();
    m_flatNormal.reset();
    m_flatNormalGl.reset();
}



const rhi::Buffer* ModelModule::simplifiedIndices(ModelId id, uint32_t meshIndex, uint32_t& count, const std::vector<uint32_t>** cpu) {
    auto& parts = m_simplified[id];
    const LoadedModel& lm = *m_models.at(id);
    if (parts.empty()) {
        parts.resize(lm.data.meshes.size());
        for (size_t i = 0; i < lm.data.meshes.size(); ++i) {
            const ModelMesh& m = lm.data.meshes[i];
            if (!m.skinned || m.indices.size() < 3) continue;
            const std::vector<uint32_t> idx = simplifyIndices(m, kKhyTriangleShare);
            parts[i].count = static_cast<uint32_t>(idx.size());
            parts[i].cpu = idx; // software rays build their tree from it
            parts[i].buffer = m_app->gpu().createBuffer({ idx.size() * sizeof(uint32_t), rhi::kStorageBuffer | rhi::kRayInput, rhi::Memory::Device }, idx.data());
        }
    }
    count = meshIndex < parts.size() ? parts[meshIndex].count : 0;
    if (cpu) *cpu = meshIndex < parts.size() ? &parts[meshIndex].cpu : nullptr;
    return meshIndex < parts.size() ? parts[meshIndex].buffer.get() : nullptr;
}



} // namespace khy
