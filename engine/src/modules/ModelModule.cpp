#include "kke/modules/ModelModule.h"
#include "kke/Parse.h"
#include "kke/AnimCompress.h"
#include "kke/AnimEdits.h"
#include "kke/AnimPlayer.h"
#include "kke/Platform.h"

#include "kke/DevTools.h"
#include "kke/EditorWatch.h"
#include "kke/Impostor.h"
#include "kke/LiveWatch.h"
#include "kke/LodChain.h"
#include "kke/ModelCache.h"
#include "kke/EngineSettings.h"
#include "kke/Morph.h"
#include "../PipelineCache.h"
#include "kke/modules/SettingsModule.h"
#include "kke/DrawOrder.h"

#include "../GpuCuller.h"
#include "kke/Application.h"
#include "kke/GpuSkin.h"
#include "kke/InteriorColor.h"
#include "kke/MeshLod.h"
#include "kke/Occlusion.h"
#include "kke/Log.h"
#include "kke/Picking.h"
#include "kke/Profiler.h"
#include "kke/RayScene.h"
#include "../ShaderUtils.h"
#include "../VulkanCheck.h"
#include "kke/rhi/VulkanCommandList.h"
#include "kke/rhi/VulkanDevice.h"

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
#include <iterator>
#include <utility>

namespace kke {

namespace {
// Matches model.vert/model.frag: material = (metallic, roughness, overlay
// tile size in metres or 0, overlay strength); tint.rgb = the material's
// base colour times the instance tint (sRGB).
// keep: the dither range of a LOD cross-fade (kke::lodFadeKeep): model.frag
// draws a pixel when keep.x <= its threshold < keep.y. emissive.rgb: the
// material's glow (ModelMaterial::emissive). 128 bytes in all: Vulkan's
// smallest guaranteed push-constant size, so nothing more fits here.
struct PushConstants { glm::mat4 model; glm::vec4 material; glm::vec4 tint; glm::vec4 keep{ 0.0f, 2.0f, 0.0f, 0.0f }; glm::vec4 emissive{ 0.0f }; }; // keep.z: 1 = a character (no snow)
static_assert(sizeof(PushConstants) == 128, "model.frag's push constants: 128 bytes at most");
struct ShadowPushConstants { glm::mat4 lightViewProj; glm::mat4 model; };

// The shadow pass part by part: the plain depth pipeline, or for a cut-out
// material the alpha-testing one with the material's maps at set 0. Binds
// and pushes only when that changes.
struct ShadowBinder {
    rhi::CommandList& list;
    Pipeline& plain;
    Pipeline* cutout; // null: none, cut-out parts cast solid shadows
    ShadowPushConstants pc;
    Pipeline* bound;  // what the list has bound now
    VkDescriptorSet maps = VK_NULL_HANDLE;

    void use(bool cut, VkDescriptorSet set) {
        Pipeline* want = cut && cutout && set ? cutout : &plain;
        if (want != bound) {
            want->bind(list);
            list.pushConstants(*want, rhi::kVertex, 0, sizeof(pc), &pc);
            bound = want;
            maps = VK_NULL_HANDLE;
        }
        if (want == cutout && set != maps) {
            list.bindGroups(*want, 0, rhi::VulkanCommandList::groups(&set, 1));
            maps = set;
        }
    }
    void push(const ShadowPushConstants& next) {
        pc = next;
        list.pushConstants(*bound, rhi::kVertex, 0, sizeof(pc), &pc);
    }
};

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
    if (pool) vkDestroyDescriptorPool(device, pool, nullptr);
}

ModelModule::ModelModule() = default;
ModelModule::~ModelModule() = default;

void ModelModule::init(Application& app) {
    m_app = &app;
    // Automatic levels of detail: the model-wide switch sizes (kke/LodChain.h) and the developer's off switch.
    if (const char* lod = dev::env("KKE_LOD"); lod && std::string(lod) == "0") m_autoLod = false;
    // KKE_LOD_FACETED=0: flat-shaded parts keep their full mesh again (task 194's levels), for comparisons (task 194b).
    if (const char* faceted = dev::env("KKE_LOD_FACETED"); faceted && std::string(faceted) == "0") m_lodSettings.faceted = false;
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
        m_device = app.device().device();
        app.renderer().setObjectMotionWriter([this](const Renderer::ObjectMotionPass& pass) { recordMotionVectors(pass); });
    }
    // ENG-G03: set 2 = albedo, normal, roughness and metallic maps (model.frag); 4: the emissive map.
    rhi::BindingLayout bindings[5];
    for (uint32_t i = 0; i < 5; ++i) bindings[i] = { i, rhi::BindingType::Texture, rhi::kFragment };
    m_surfaceLayout = app.gpu().createBindGroupLayout(bindings);
    const uint8_t flat[4] = { 128, 128, 255, 0 };
    if (gl) m_flatNormalGl = app.gpu().createTexture({ 1, 1, 1, rhi::TextureFormat::RGBA8, rhi::Wrap::Repeat, false, false }, flat);
    else m_flatNormal = std::make_unique<Texture>(app.device(), flat, 1, 1, Texture::LinearData{});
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
    {
        // ENG-G08: skinning on the GPU (engine/shaders/skin.comp) unless
        // KKE_CPU_SKINNING=1 (the CPU path, for comparisons).
        const char* cpuSkinning = std::getenv("KKE_CPU_SKINNING");
        // On only once the pipeline exists: other modules still load models
        // through a module whose init() threw, and must get the CPU path.
        const bool gpuSkinning = !gl && !(cpuSkinning && std::string(cpuSkinning) == "1");
        if (gpuSkinning) createSkinPipeline();
        m_gpuSkinning = gpuSkinning;
    }

    PipelineConfig config;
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
    m_pipeline = std::make_unique<Pipeline>(app.gpu(), app.scenePass(), "shaders/model.vert.spv", modelFrag, config);

    // Skeleton overlay: same shader, drawn on top of everything.
    config.cullMode = rhi::CullMode::None;
    config.depthTestEnable = false;
    config.depthWriteEnable = false;
    m_bonePipeline = std::make_unique<Pipeline>(app.gpu(), app.scenePass(), "shaders/model.vert.spv",
                                                gl ? "shaders/model.gl.frag.spv" : "shaders/model.frag.spv", config);

    PipelineConfig shadowConfig = ShadowMap::casterConfig();
    shadowConfig.pushConstantRange = { rhi::kVertex, 0, sizeof(ShadowPushConstants) };
    m_shadowPipeline = std::make_unique<Pipeline>(app.gpu(), app.shadowPass(), "shaders/shadow.vert.spv", "shaders/shadow.frag.spv", shadowConfig);

    // Instanced variants (docs/OPTIMIZATION.md #25): kke::Vertex at binding 0,
    // InstanceGpu (model matrix, tint, fade range) per instance at binding 1; GPU culling writes the same records.
    static_assert(sizeof(InstanceGpu) == GpuCuller::kInstanceStride, "gpu_cull.comp's Instance must match InstanceGpu");
    {
        auto binding0 = Vertex::bindingDescription();
        auto attrs0 = Vertex::attributeDescriptions();
        const rhi::VertexBinding binding1{ 1, sizeof(InstanceGpu), true };
        std::vector<rhi::VertexAttribute> attrs(attrs0.begin(), attrs0.end());
        for (uint32_t c = 0; c < 4; ++c) attrs.push_back({ 8 + c, 1, rhi::VertexFormat::Float4, static_cast<uint32_t>(sizeof(glm::vec4) * c) });
        attrs.push_back({ 12, 1, rhi::VertexFormat::Float4, static_cast<uint32_t>(offsetof(InstanceGpu, tint)) });
        attrs.push_back({ 13, 1, rhi::VertexFormat::Float4, static_cast<uint32_t>(offsetof(InstanceGpu, keep)) });
        PipelineConfig inst;
        inst.cullMode = rhi::CullMode::Back;
        inst.frontFace = rhi::FrontFace::CounterClockwise;
        inst.customVertexBindings = { binding0, binding1 };
        inst.customVertexAttributes = attrs;
        inst.pushConstantRange = config.pushConstantRange;
        inst.bindGroupLayouts = { &app.lightingLayout(), &app.shadowMapLayout(), m_surfaceLayout.get(), &app.materialTextureLayout() };
        m_instancedPipeline = std::make_unique<Pipeline>(app.gpu(), app.scenePass(), "shaders/model_instanced.vert.spv",
                                                         modelFrag, inst);
        // Task 148c: the depth prepass and the shaded pass after it (depth already laid: no writes). Optional, as
        // the cut-out casters below: a game whose shader list predates them draws without a prepass.
        if (const char* v = dev::env("KKE_DEPTH_PREPASS"); v && *v) m_depthPrepass = std::string(v) != "0";
        if (const char* v = dev::env("KKE_POINT_SHADOW_CULL"); v && *v) m_pointCull = std::string(v) != "0";
        try {
            PipelineConfig pre = inst;
            pre.colorWriteEnable = false;
            m_prepassPipeline = std::make_unique<Pipeline>(app.gpu(), app.scenePass(), "shaders/depth_prepass_instanced.vert.spv",
                                                           "shaders/depth_prepass.frag.spv", pre);
            PipelineConfig after = inst;
            after.depthWriteEnable = false;
            m_instancedAfterPrepassPipeline = std::make_unique<Pipeline>(app.gpu(), app.scenePass(), "shaders/model_instanced.vert.spv",
                                                                         modelFrag, after);
        } catch (const std::exception& e) {
            m_prepassPipeline.reset();
            m_instancedAfterPrepassPipeline.reset();
            log::get(name())->info("no depth prepass shaders ({}): the town's copies are shaded without a prepass", e.what());
        }
        PipelineConfig instShadow = shadowConfig;
        instShadow.customVertexBindings = inst.customVertexBindings;
        // Shadows don't cross-fade: the shadow shader reads no fade range (location 13).
        instShadow.customVertexAttributes.assign(attrs.begin(), attrs.end() - 1);
        m_instancedShadowPipeline = std::make_unique<Pipeline>(app.gpu(), app.shadowPass(), "shaders/shadow_instanced.vert.spv",
                                                               "shaders/shadow.frag.spv", instShadow);
        // Cut-out casters (leaves): the same with the material's maps at set 0. Optional: a game whose shader
        // list predates them still runs, its leaves casting solid shadows.
        try {
            PipelineConfig cut = shadowConfig;
            cut.bindGroupLayouts = { m_surfaceLayout.get() };
            m_cutoutShadowPipeline = std::make_unique<Pipeline>(app.gpu(), app.shadowPass(), "shaders/shadow_cutout.vert.spv",
                                                                "shaders/shadow_cutout.frag.spv", cut);
            PipelineConfig cutInst = instShadow;
            cutInst.bindGroupLayouts = cut.bindGroupLayouts;
            m_cutoutInstancedShadowPipeline = std::make_unique<Pipeline>(app.gpu(), app.shadowPass(),
                                                                         "shaders/shadow_cutout_instanced.vert.spv", "shaders/shadow_cutout.frag.spv", cutInst);
        } catch (const std::exception& e) {
            m_cutoutShadowPipeline.reset();
            m_cutoutInstancedShadowPipeline.reset();
            log::get(name())->warn("no cut-out shadow shaders ({}): leaves cast solid shadows", e.what());
        }
    }
    // GPU culling (docs/OPTIMIZATION.md #58): needs indirect draws that start
    // at any instance. KKE_GPU_CULLING=0 off, =1 on, unset: from
    // kGpuCullingFrom rigid copies.
    if (const char* v = dev::env("KKE_GPU_CULLING"); v && *v) m_gpuCullMode = std::string(v) == "0" ? 0 : 1;
    // KKE_GPU_DRAW_SKIP=0: record every GPU-culled draw, even of groups a pass cannot see (to compare).
    if (const char* v = dev::env("KKE_GPU_DRAW_SKIP"); v && *v) m_gpuDrawSkip = std::string(v) != "0";
    // KKE_GPU_ARENA=0: each GPU-culled mesh bound for its own draw, one indirect command per call (to compare).
    if (const char* v = dev::env("KKE_GPU_ARENA"); v && *v) m_arenaOn = std::string(v) != "0";
    if (gl) m_arenaOn = false; // the shared buffers are Vulkan buffers, and the GL tier has no Vulkan device to ask
    m_multiDraw = m_arenaOn && app.device().multiDrawIndirect();
    if (!gl && m_gpuCullMode != 0 && app.device().drawIndirectFirstInstance()) m_gpuCuller = std::make_unique<GpuCuller>(app.device());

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
}

// Shared with every other module through Application's texture cache.
VkDescriptorSet ModelModule::textureSetFor(const std::string& path) { return m_app->textureSet(path); }

VkDescriptorSet ModelModule::surfaceSetFor(const std::string& albedo, const std::string& normal, const std::string& roughness,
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
            refs[i] = rhi::VulkanGpuDevice::texture(*maps[i]);
        }
        const Texture* glow = &white;
        if (!emissive.empty())
            if (const Texture* t = m_app->cachedTexture(emissive, false)) glow = t;
        surface.emissive = glow;
        refs[4] = rhi::VulkanGpuDevice::texture(*glow);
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
    const auto set = rhi::VulkanGpuDevice::set(group);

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
void ModelModule::textureReplaced(TextureStreamer::Id id) {
    TextureStreamer& streamer = m_app->textureStreamer();
    for (StreamSurface& surface : m_streamSurfaces) {
        if (std::find(surface.ids.begin(), surface.ids.end(), id) == surface.ids.end()) continue;
        const rhi::BindGroup group = m_app->gpu().createBindGroup(*m_surfaceLayout);
        if (!group.handle) continue; // keeps the old one
        rhi::BindingWrite writes[5];
        for (uint32_t i = 0; i < 4; ++i) {
            const Texture* t = surface.ids[i] ? streamer.texture(surface.ids[i]) : surface.fixed[i];
            writes[i] = { .binding = i, .texture = rhi::VulkanGpuDevice::texture(*t) };
        }
        writes[4] = { .binding = 4, .texture = rhi::VulkanGpuDevice::texture(surface.emissive ? *surface.emissive : m_app->defaultWhiteTexture()) };
        m_app->gpu().writeBindGroup(group, *m_surfaceLayout, writes);
        const auto old = surface.set, set = rhi::VulkanGpuDevice::set(group);
        surface.set = set;
        m_surfaceSets[surface.key] = set;
        m_feedbackBySet.erase(old);
        m_feedbackBySet[set] = surface.feedback;
        for (auto& [modelId, lm] : m_models)
            for (GpuMaterial& mat : lm->materials)
                if (mat.textureSet == old) mat.textureSet = set;
        rhi::Device* gpu = &m_app->gpu();
        const rhi::BindGroup oldGroup = rhi::VulkanCommandList::group(old);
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

ModelModule::ModelId ModelModule::add(ModelData modelData, const std::string& key, bool transient) {
    if (!m_app) {
        log::get(name())->error("add('{}') called before init()", key);
        return 0;
    }
    if (auto it = m_modelByPath.find(key); it != m_modelByPath.end()) return it->second;
    const std::string& path = key;
    auto loaded = std::make_unique<LoadedModel>();
    loaded->data = std::move(modelData);
    const ModelData& data = loaded->data;
    for (const ModelMaterial& mat : data.materials) {
        GpuMaterial gm{ mat.baseColor, mat.metallic, mat.roughness,
                        surfaceSetFor(mat.albedoTexture, mat.normalTexture, mat.roughnessTexture, mat.metallicTexture, true,
                                      mat.emissive != glm::vec3(0.0f) ? mat.emissiveTexture : std::string()),
                        !mat.albedoTexture.empty(), mat.alphaTest && !mat.albedoTexture.empty() };
        gm.emissive = glm::max(mat.emissive, glm::vec3(0.0f));
        gm.opaque = mat.opaque;
        if (auto f = m_feedbackBySet.find(gm.textureSet); f != m_feedbackBySet.end()) gm.feedback = f->second;
        if (!mat.albedoTextureOriginal.empty() && mat.albedoTexture.empty()) {
            log::get(name())->warn("'{}': material '{}' texture '{}' not found — add its folder to ModelLoadOptions::textureSearchPaths",
                                   path, mat.name, mat.albedoTextureOriginal);
        }
        loaded->materials.push_back(gm);
    }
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
            gm.skinBind = std::make_unique<Buffer>(
                Buffer::createDeviceLocal(m_app->device(), bind.data(), bind.size() * sizeof(glm::vec4), VK_BUFFER_USAGE_STORAGE_BUFFER_BIT));
        }
        loaded->meshes.push_back(std::move(gm));
    }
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
    for (GpuMesh& gm : it->second->meshes)
        if (gm.mesh) m_app->retire(std::move(gm.mesh));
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

void ModelModule::drawStandalone(rhi::CommandList& list, ModelId id, const glm::mat4& transform, rhi::BindGroup lighting, rhi::BindGroup shadowMap,
                                 rhi::BindGroup defaultTexture) {
    auto it = m_models.find(id);
    if (it == m_models.end()) return;
    LoadedModel& lm = *it->second;
    const rhi::BindGroup groups[] = { lighting, shadowMap, rhi::VulkanCommandList::group(m_defaultSurface), defaultTexture };
    list.bindPipeline(*m_pipeline);
    list.bindGroups(*m_pipeline, 0, groups);
    VkDescriptorSet bound = m_defaultSurface;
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
        VkDescriptorSet tex = mat.textureSet ? mat.textureSet : m_defaultSurface;
        if (tex != bound) {
            list.bindGroups(*m_pipeline, 2, rhi::VulkanCommandList::groups(&tex, 1));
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
    for (const auto& [id, inst] : m_instances) ids.push_back(id);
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
    return it != m_instances.end() && it->second.visible;
}

glm::vec3 ModelModule::instanceTint(InstanceId instance) const {
    const auto it = m_instances.find(instance);
    return it != m_instances.end() ? it->second.tint : glm::vec3(1.0f);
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

ModelModule::InstanceId ModelModule::spawn(ModelId modelId, const glm::mat4& transform) {
    auto it = m_models.find(modelId);
    if (it == m_models.end()) return 0;
    const LoadedModel& lm = *it->second;
    Instance inst;
    inst.id = m_nextInstance; // the id it is stored under below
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
        if (m_app->glTier()) { // no rays there
            for (auto& vb : sb.vertices) vb = m_app->gpu().createBuffer(desc, nullptr);
            sb.indices = m_app->gpu().createBuffer(indexDesc, src.indices.data());
        } else {
            const VkBufferUsageFlags rays =
                (m_app->device().bufferAddresses() ? VK_BUFFER_USAGE_SHADER_DEVICE_ADDRESS_BIT : 0) |
                (m_app->device().rayQuery() ? VK_BUFFER_USAGE_ACCELERATION_STRUCTURE_BUILD_INPUT_READ_ONLY_BIT_KHR : 0);
            for (auto& vb : sb.vertices) vb = m_app->vulkanGpu().createBuffer(desc, nullptr, rays);
            sb.indices = m_app->vulkanGpu().createBuffer(indexDesc, src.indices.data(), rays);
        }
        sb.indexCount = static_cast<uint32_t>(src.indices.size());
        inst.skinned.push_back(std::move(sb));
    }
    if (m_gpuSkinning && !inst.skinned.empty()) createGpuSkin(inst);
    InstanceId id = m_nextInstance++;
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
    const bool gpu = inst.visible && !loose && !inst.toon && !m_models.at(inst.model)->impostor;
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
    s.info.y = drawn ? kGpuCullDrawn : 0u;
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
    return { inst.model, rhi::VulkanCommandList::toHandle(inst.textureOverride), inst.overlay };
}

void ModelModule::remove(InstanceId id) {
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
    m_spawnedBy.erase(inst.id);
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
        if (it->second.visible == visible) return;
        it->second.visible = visible;
        refreshDrawEntry(it->second);
    }
}

void ModelModule::setPointShadowCaster(InstanceId id, bool casts) {
    const auto at = std::find(m_noPointShadow.begin(), m_noPointShadow.end(), id);
    if (casts && at != m_noPointShadow.end()) m_noPointShadow.erase(at);
    if (!casts && at == m_noPointShadow.end() && m_instances.count(id)) m_noPointShadow.push_back(id);
}

void ModelModule::setTextureOverride(InstanceId id, const std::string& texturePath) {
    auto it = m_instances.find(id);
    if (it == m_instances.end()) return;
    it->second.textureOverride = texturePath.empty() ? VK_NULL_HANDLE : surfaceSetFor(texturePath, "", "", "");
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
    m_overlaySet = texturePath.empty() ? VK_NULL_HANDLE : textureSetFor(texturePath);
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
    config.bindGroupLayouts = { &app.lightingBuffer().bindGroupLayout(), &app.shadowMapLayout(), m_surfaceLayout.get(), &app.materialTextureLayout() };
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

void ModelModule::setPoseModifier(InstanceId id, PoseModifier modifier) {
    auto it = m_instances.find(id);
    if (it == m_instances.end()) return;
    it->second.modifier = std::move(modifier);
    it->second.modified.clear();
    reassignPose(id, it->second);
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
    glm::mat4 current;
    glm::mat4 previous;
    glm::vec4 jitter;
};
} // namespace

void ModelModule::recordMotionVectors(const Renderer::ObjectMotionPass& pass) {
    recordInstancedMotion(pass);
    if (m_singles.empty()) return;
    // Pushes 144 bytes: devices that only give the guaranteed 128 keep the camera's motion.
    VkPhysicalDeviceProperties props{};
    vkGetPhysicalDeviceProperties(m_app->device().physicalDevice(), &props);
    if (props.limits.maxPushConstantsSize < sizeof(MotionObjectPush)) return;
    if (!m_motionPipeline || m_motionRenderPass != pass.renderPass) {
        if (m_motionPipeline) vkDestroyPipeline(m_device, m_motionPipeline, nullptr);
        if (!m_motionLayout) {
            VkPushConstantRange range{ VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT, 0, sizeof(MotionObjectPush) };
            VkPipelineLayoutCreateInfo pl{};
            pl.sType = VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO;
            pl.pushConstantRangeCount = 1;
            pl.pPushConstantRanges = &range;
            VK_CHECK(vkCreatePipelineLayout(m_device, &pl, nullptr, &m_motionLayout));
        }
        VkShaderModule vs = loadShaderModule(m_app->device(), "shaders/motion_objects.vert.spv");
        VkShaderModule fs = loadShaderModule(m_app->device(), "shaders/motion_objects.frag.spv");
        VkPipelineShaderStageCreateInfo stages[2]{};
        stages[0].sType = stages[1].sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO;
        stages[0].stage = VK_SHADER_STAGE_VERTEX_BIT;
        stages[0].module = vs;
        stages[0].pName = "main";
        stages[1].stage = VK_SHADER_STAGE_FRAGMENT_BIT;
        stages[1].module = fs;
        stages[1].pName = "main";
        const VkVertexInputBindingDescription bindings[2] = { { 0, sizeof(Vertex), VK_VERTEX_INPUT_RATE_VERTEX }, { 1, sizeof(Vertex), VK_VERTEX_INPUT_RATE_VERTEX } };
        const VkVertexInputAttributeDescription attrs[2] = { { 0, 0, VK_FORMAT_R32G32B32_SFLOAT, static_cast<uint32_t>(offsetof(Vertex, position)) },
                                                             { 4, 1, VK_FORMAT_R32G32B32_SFLOAT, static_cast<uint32_t>(offsetof(Vertex, position)) } };
        VkPipelineVertexInputStateCreateInfo vi{};
        vi.sType = VK_STRUCTURE_TYPE_PIPELINE_VERTEX_INPUT_STATE_CREATE_INFO;
        vi.vertexBindingDescriptionCount = 2;
        vi.pVertexBindingDescriptions = bindings;
        vi.vertexAttributeDescriptionCount = 2;
        vi.pVertexAttributeDescriptions = attrs;
        VkPipelineInputAssemblyStateCreateInfo ia{};
        ia.sType = VK_STRUCTURE_TYPE_PIPELINE_INPUT_ASSEMBLY_STATE_CREATE_INFO;
        ia.topology = VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST;
        VkPipelineViewportStateCreateInfo vps{};
        vps.sType = VK_STRUCTURE_TYPE_PIPELINE_VIEWPORT_STATE_CREATE_INFO;
        vps.viewportCount = 1;
        vps.scissorCount = 1;
        VkPipelineRasterizationStateCreateInfo rs{};
        rs.sType = VK_STRUCTURE_TYPE_PIPELINE_RASTERIZATION_STATE_CREATE_INFO;
        rs.polygonMode = VK_POLYGON_MODE_FILL;
        rs.cullMode = VK_CULL_MODE_NONE;
        rs.lineWidth = 1.0f;
        VkPipelineMultisampleStateCreateInfo ms{};
        ms.sType = VK_STRUCTURE_TYPE_PIPELINE_MULTISAMPLE_STATE_CREATE_INFO;
        ms.rasterizationSamples = VK_SAMPLE_COUNT_1_BIT;
        VkPipelineDepthStencilStateCreateInfo ds{};
        ds.sType = VK_STRUCTURE_TYPE_PIPELINE_DEPTH_STENCIL_STATE_CREATE_INFO;
        ds.depthTestEnable = VK_TRUE; // only where this surface is the one the scene shows
        ds.depthWriteEnable = VK_FALSE;
        ds.depthCompareOp = VK_COMPARE_OP_LESS_OR_EQUAL;
        VkPipelineColorBlendAttachmentState blend{};
        blend.colorWriteMask = VK_COLOR_COMPONENT_R_BIT | VK_COLOR_COMPONENT_G_BIT;
        VkPipelineColorBlendStateCreateInfo cb{};
        cb.sType = VK_STRUCTURE_TYPE_PIPELINE_COLOR_BLEND_STATE_CREATE_INFO;
        cb.attachmentCount = 1;
        cb.pAttachments = &blend;
        const VkDynamicState dyn[2] = { VK_DYNAMIC_STATE_VIEWPORT, VK_DYNAMIC_STATE_SCISSOR };
        VkPipelineDynamicStateCreateInfo dy{};
        dy.sType = VK_STRUCTURE_TYPE_PIPELINE_DYNAMIC_STATE_CREATE_INFO;
        dy.dynamicStateCount = 2;
        dy.pDynamicStates = dyn;
        VkGraphicsPipelineCreateInfo gi{};
        gi.sType = VK_STRUCTURE_TYPE_GRAPHICS_PIPELINE_CREATE_INFO;
        gi.stageCount = 2;
        gi.pStages = stages;
        gi.pVertexInputState = &vi;
        gi.pInputAssemblyState = &ia;
        gi.pViewportState = &vps;
        gi.pRasterizationState = &rs;
        gi.pMultisampleState = &ms;
        gi.pDepthStencilState = &ds;
        gi.pColorBlendState = &cb;
        gi.pDynamicState = &dy;
        gi.layout = m_motionLayout;
        gi.renderPass = pass.renderPass;
        VK_CHECK(pipelinecache::createGraphics(m_device, &gi, &m_motionPipeline));
        vkDestroyShaderModule(m_device, vs, nullptr);
        vkDestroyShaderModule(m_device, fs, nullptr);
        m_motionRenderPass = pass.renderPass;
    }
    VkCommandBuffer cmd = pass.cmd;
    vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, m_motionPipeline);
    const uint32_t slot = pass.frameSlot % Renderer::kMaxFramesInFlight;
    const uint32_t prevSlot = (slot + Renderer::kMaxFramesInFlight - 1) % Renderer::kMaxFramesInFlight;
    auto vk = [](const rhi::Buffer& b) { return rhi::VulkanBuffer::handle(b); };
    // The main view's single draws (instanced batches are scattered, still things: the camera's motion is theirs).
    for (Instance* inst : m_singles) {
        if (!inst->deformed.empty()) continue; // deformed in world space by game code: no previous copy to compare
        const bool movedRigidly = inst->transform != inst->prevTransform;
        if (!movedRigidly && inst->skinned.empty()) continue; // still: the camera's motion is right
        const MotionObjectPush push{ pass.jitteredViewProj * inst->transform, pass.previousViewProj * inst->prevTransform, glm::vec4(pass.jitterNdc, 0.0f, 0.0f) };
        vkCmdPushConstants(cmd, m_motionLayout, VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT, 0, sizeof(push), &push);
        const LoadedModel& lm = *m_models[inst->model];
        size_t si = 0;
        for (const GpuMesh& gm : lm.meshes) {
            if (gm.skinned) {
                SkinnedBuffers& sb = drawnSkin(*inst, si++);
                if (!sb.indexCount || !sb.vertices[slot]) continue;
                // Last frame's skinned vertices where they were made, else this frame's (rigid motion only).
                const rhi::Buffer& prev = sb.vertices[prevSlot] ? *sb.vertices[prevSlot] : *sb.vertices[slot];
                const VkBuffer vbs[2] = { vk(*sb.vertices[slot]), vk(prev) };
                const VkDeviceSize offs[2] = { 0, 0 };
                vkCmdBindVertexBuffers(cmd, 0, 2, vbs, offs);
                vkCmdBindIndexBuffer(cmd, vk(*sb.indices), 0, VK_INDEX_TYPE_UINT32);
                vkCmdDrawIndexed(cmd, sb.indexCount, 1, 0, 0, 0);
            } else {
                gm.mesh->bind(cmd); // binding 0 and the indices
                const auto vb = vk(gm.mesh->vertexBuffer());
                const VkDeviceSize off = 0;
                vkCmdBindVertexBuffers(cmd, 1, 1, &vb, &off); // a rigid mesh was the same last frame
                gm.mesh->draw(cmd);
            }
        }
    }
}

// Motion vectors for the instanced copies that move: grass and trees swaying
// in the wind, and batched copies a game moved (ENG-F14). One instanced draw
// per mesh part with each copy's now and last-frame matrices.
void ModelModule::recordInstancedMotion(const Renderer::ObjectMotionPass& pass) {
    if (m_motionBatches.empty()) return;
    VkPhysicalDeviceProperties props{};
    vkGetPhysicalDeviceProperties(m_app->device().physicalDevice(), &props);
    if (props.limits.maxPushConstantsSize < sizeof(MotionInstancedPush)) return; // 176 bytes; such GPUs keep the camera's motion
    if (!m_motionInstancedPipeline || m_motionInstancedRenderPass != pass.renderPass) {
        if (m_motionInstancedPipeline) vkDestroyPipeline(m_device, m_motionInstancedPipeline, nullptr);
        if (!m_motionInstancedLayout) {
            VkPushConstantRange range{ VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT, 0, sizeof(MotionInstancedPush) };
            VkPipelineLayoutCreateInfo pl{};
            pl.sType = VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO;
            pl.pushConstantRangeCount = 1;
            pl.pPushConstantRanges = &range;
            VK_CHECK(vkCreatePipelineLayout(m_device, &pl, nullptr, &m_motionInstancedLayout));
        }
        VkShaderModule vs = loadShaderModule(m_app->device(), "shaders/motion_instanced.vert.spv");
        VkShaderModule fs = loadShaderModule(m_app->device(), "shaders/motion_objects.frag.spv");
        VkPipelineShaderStageCreateInfo stages[2]{};
        stages[0].sType = stages[1].sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO;
        stages[0].stage = VK_SHADER_STAGE_VERTEX_BIT;
        stages[0].module = vs;
        stages[0].pName = "main";
        stages[1].stage = VK_SHADER_STAGE_FRAGMENT_BIT;
        stages[1].module = fs;
        stages[1].pName = "main";
        const VkVertexInputBindingDescription bindings[2] = { { 0, sizeof(Vertex), VK_VERTEX_INPUT_RATE_VERTEX },
                                                              { 1, sizeof(MotionInstanceGpu), VK_VERTEX_INPUT_RATE_INSTANCE } };
        std::vector<VkVertexInputAttributeDescription> attrs{ { 0, 0, VK_FORMAT_R32G32B32_SFLOAT, static_cast<uint32_t>(offsetof(Vertex, position)) } };
        for (uint32_t c = 0; c < 4; ++c) {
            attrs.push_back({ 1 + c, 1, VK_FORMAT_R32G32B32A32_SFLOAT, static_cast<uint32_t>(offsetof(MotionInstanceGpu, now) + sizeof(glm::vec4) * c) });
            attrs.push_back({ 5 + c, 1, VK_FORMAT_R32G32B32A32_SFLOAT, static_cast<uint32_t>(offsetof(MotionInstanceGpu, prev) + sizeof(glm::vec4) * c) });
        }
        attrs.push_back({ 9, 1, VK_FORMAT_R32G32B32A32_SFLOAT, static_cast<uint32_t>(offsetof(MotionInstanceGpu, sway)) });
        VkPipelineVertexInputStateCreateInfo vi{};
        vi.sType = VK_STRUCTURE_TYPE_PIPELINE_VERTEX_INPUT_STATE_CREATE_INFO;
        vi.vertexBindingDescriptionCount = 2;
        vi.pVertexBindingDescriptions = bindings;
        vi.vertexAttributeDescriptionCount = static_cast<uint32_t>(attrs.size());
        vi.pVertexAttributeDescriptions = attrs.data();
        VkPipelineInputAssemblyStateCreateInfo ia{};
        ia.sType = VK_STRUCTURE_TYPE_PIPELINE_INPUT_ASSEMBLY_STATE_CREATE_INFO;
        ia.topology = VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST;
        VkPipelineViewportStateCreateInfo vps{};
        vps.sType = VK_STRUCTURE_TYPE_PIPELINE_VIEWPORT_STATE_CREATE_INFO;
        vps.viewportCount = 1;
        vps.scissorCount = 1;
        VkPipelineRasterizationStateCreateInfo rs{};
        rs.sType = VK_STRUCTURE_TYPE_PIPELINE_RASTERIZATION_STATE_CREATE_INFO;
        rs.polygonMode = VK_POLYGON_MODE_FILL;
        rs.cullMode = VK_CULL_MODE_NONE;
        rs.lineWidth = 1.0f;
        VkPipelineMultisampleStateCreateInfo ms{};
        ms.sType = VK_STRUCTURE_TYPE_PIPELINE_MULTISAMPLE_STATE_CREATE_INFO;
        ms.rasterizationSamples = VK_SAMPLE_COUNT_1_BIT;
        VkPipelineDepthStencilStateCreateInfo ds{};
        ds.sType = VK_STRUCTURE_TYPE_PIPELINE_DEPTH_STENCIL_STATE_CREATE_INFO;
        ds.depthTestEnable = VK_TRUE; // only where this copy is what the scene shows
        ds.depthWriteEnable = VK_FALSE;
        ds.depthCompareOp = VK_COMPARE_OP_LESS_OR_EQUAL;
        VkPipelineColorBlendAttachmentState blend{};
        blend.colorWriteMask = VK_COLOR_COMPONENT_R_BIT | VK_COLOR_COMPONENT_G_BIT;
        VkPipelineColorBlendStateCreateInfo cb{};
        cb.sType = VK_STRUCTURE_TYPE_PIPELINE_COLOR_BLEND_STATE_CREATE_INFO;
        cb.attachmentCount = 1;
        cb.pAttachments = &blend;
        const VkDynamicState dyn[2] = { VK_DYNAMIC_STATE_VIEWPORT, VK_DYNAMIC_STATE_SCISSOR };
        VkPipelineDynamicStateCreateInfo dy{};
        dy.sType = VK_STRUCTURE_TYPE_PIPELINE_DYNAMIC_STATE_CREATE_INFO;
        dy.dynamicStateCount = 2;
        dy.pDynamicStates = dyn;
        VkGraphicsPipelineCreateInfo gi{};
        gi.sType = VK_STRUCTURE_TYPE_GRAPHICS_PIPELINE_CREATE_INFO;
        gi.stageCount = 2;
        gi.pStages = stages;
        gi.pVertexInputState = &vi;
        gi.pInputAssemblyState = &ia;
        gi.pViewportState = &vps;
        gi.pRasterizationState = &rs;
        gi.pMultisampleState = &ms;
        gi.pDepthStencilState = &ds;
        gi.pColorBlendState = &cb;
        gi.pDynamicState = &dy;
        gi.layout = m_motionInstancedLayout;
        gi.renderPass = pass.renderPass;
        VK_CHECK(pipelinecache::createGraphics(m_device, &gi, &m_motionInstancedPipeline));
        vkDestroyShaderModule(m_device, vs, nullptr);
        vkDestroyShaderModule(m_device, fs, nullptr);
        m_motionInstancedRenderPass = pass.renderPass;
    }
    const uint32_t slot = pass.frameSlot % Renderer::kMaxFramesInFlight;
    auto& buf = m_motionInstances[slot];
    const size_t bytes = sizeof(MotionInstanceGpu) * m_motionData.size();
    if (!buf || buf->size() < bytes) {
        if (buf) m_app->retire(std::move(buf)); // a frame in flight may still read it
        buf = m_app->gpu().createBuffer({ std::max<size_t>(bytes * 2, sizeof(MotionInstanceGpu) * 256), rhi::kVertexBuffer, rhi::Memory::Upload });
    }
    buf->upload(m_motionData.data(), bytes);
    VkCommandBuffer cmd = pass.cmd;
    vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, m_motionInstancedPipeline);
    const MotionInstancedPush push{ pass.jitteredViewProj, pass.previousViewProj, glm::vec4(pass.jitterNdc, 0.0f, 0.0f), windPush(), m_windPrevPush };
    vkCmdPushConstants(cmd, m_motionInstancedLayout, VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT, 0, sizeof(push), &push);
    const auto ib = rhi::VulkanBuffer::handle(*buf);
    for (const MotionBatch& b : m_motionBatches) {
        const LoadedModel& lm = *m_models[b.model];
        const VkDeviceSize off = sizeof(MotionInstanceGpu) * b.first;
        vkCmdBindVertexBuffers(cmd, 1, 1, &ib, &off);
        auto leader = b.leader ? m_instances.find(b.leader) : m_instances.end();
        size_t si = 0;
        for (const GpuMesh& gm : lm.meshes) {
            if (gm.skinned && leader != m_instances.end()) {
                // Shared-pose followers: the leader's skinned vertices, each moved by its own matrices.
                SkinnedBuffers& sb = leader->second.skinned[si++];
                if (!sb.indexCount || !sb.vertices[slot]) continue;
                const auto vb = rhi::VulkanBuffer::handle(*sb.vertices[slot]);
                const VkDeviceSize zero = 0;
                vkCmdBindVertexBuffers(cmd, 0, 1, &vb, &zero);
                vkCmdBindIndexBuffer(cmd, rhi::VulkanBuffer::handle(*sb.indices), 0, VK_INDEX_TYPE_UINT32);
                vkCmdDrawIndexed(cmd, sb.indexCount, b.count, 0, 0, 0);
                continue;
            }
            if (gm.skinned || !gm.mesh) continue;
            gm.mesh->bind(cmd); // binding 0 and the indices (full detail: a far copy on a lower level differs by a hair)
            gm.mesh->drawInstanced(cmd, b.count);
        }
    }
}

void ModelModule::update(const UpdateContext& ctx) {
    m_windPrevPush = windPush(); // what last frame's draw swayed with: the motion vectors' "before"
    m_windTime = std::fmod(m_windTime + ctx.dt, 3600.0f); // the waves' clock; wraps long before float precision suffers
    advanceFades(ctx.dt);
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
    // GPU culling's copies fade on the GPU by the same step (kke::advanceLodFade's dt / seconds, made here once).
    m_gpuFadeStep = m_lodFade > 0.0f ? std::max(ctx.dt, 0.0f) / m_lodFade : 1.0f;
    advanceClips(ctx);
    // Task 194b: a busy scene draws full detail less far (graphics.lodBusyCopies, kke::busySceneLodBias).
    m_lodBiasNow = busySceneLodBias(m_lodBias, m_instances.size(), m_lodBusyCopies);
    // Levels of detail are made the first time an instance of a model is small enough to want one, here, between
    // frames (the upload waits for the GPU): a hitch of a few milliseconds once per big model.
    if (m_autoLod && !m_lodSwitch.empty()) {
        const Camera& cam = m_app->camera();
        const float tanHalf = std::tan(glm::radians(cam.fovDegrees) * 0.5f);
        for (const auto& group : m_drawGroups.groups()) {
            LoadedModel& lm = *m_models.at(static_cast<uint32_t>(group.key.model));
            for (Instance* member : group.members) {
                if (lm.lodsBuilt) break; // built (now or before): the rest of the group needn't be looked at
                const Instance& inst = *member;
                if (!inst.visible) continue;
                const glm::vec3 centre = glm::vec3(inst.transform * glm::vec4(0.5f * (lm.data.boundsMin + lm.data.boundsMax), 1.0f));
                const float radius = 0.5f * glm::length(lm.data.boundsMax - lm.data.boundsMin) * instanceScale(inst.transform);
                if (lodScreenHeight(radius, glm::length(centre - cam.position), tanHalf) * m_lodBiasNow < m_lodSwitch.front() * 1.3f) ensureLods(lm);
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
            setMorphWeights(id, inst.face->weights());
        }
    }
    // Procedural layers on top of whatever the clip left.
    // By index: a modifier is game code, and may spawn or remove instances.
    for (size_t r = 0; r < m_rigged.size(); ++r) {
        Instance& inst = *m_rigged[r].second;
        if (!inst.modifier || !inst.worldOverride.empty() || inst.locals.empty()) continue;
        inst.modified.clear();
        std::vector<glm::mat4> world = currentBoneWorld(inst);
        inst.modifier(world, ctx.dt);
        inst.modified = std::move(world);
    }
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
        if (watch::animEdits()) applyAnimEdits(*lm.animSet, lm.data, *watch::animEdits()); // the project's clip edits (kke/AnimEdits.h)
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
    }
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
    VkShaderModule module = loadShaderModule(m_app->device(), "shaders/skin.comp.spv");
    VkDescriptorSetLayoutBinding bindings[3]{};
    for (uint32_t i = 0; i < 3; ++i) bindings[i] = { i, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, 1, VK_SHADER_STAGE_COMPUTE_BIT, nullptr };
    VkDescriptorSetLayoutCreateInfo layoutInfo{};
    layoutInfo.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO;
    layoutInfo.bindingCount = 3;
    layoutInfo.pBindings = bindings;
    VK_CHECK(vkCreateDescriptorSetLayout(m_device, &layoutInfo, nullptr, &m_skinSetLayout));
    const VkPushConstantRange push{ VK_SHADER_STAGE_COMPUTE_BIT, 0, sizeof(SkinPush) };
    VkPipelineLayoutCreateInfo pipelineLayoutInfo{};
    pipelineLayoutInfo.sType = VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO;
    pipelineLayoutInfo.setLayoutCount = 1;
    pipelineLayoutInfo.pSetLayouts = &m_skinSetLayout;
    pipelineLayoutInfo.pushConstantRangeCount = 1;
    pipelineLayoutInfo.pPushConstantRanges = &push;
    VK_CHECK(vkCreatePipelineLayout(m_device, &pipelineLayoutInfo, nullptr, &m_skinLayout));
    VkComputePipelineCreateInfo info{};
    info.sType = VK_STRUCTURE_TYPE_COMPUTE_PIPELINE_CREATE_INFO;
    info.stage.sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO;
    info.stage.stage = VK_SHADER_STAGE_COMPUTE_BIT;
    info.stage.module = module;
    info.stage.pName = "main";
    info.layout = m_skinLayout;
    VK_CHECK(pipelinecache::createCompute(m_device, &info, &m_skinPipeline));
    vkDestroyShaderModule(m_device, module, nullptr);
}

// An instance's own descriptor pool, with one skin.comp set per skinned
// part and frame slot. The sets point at the buffers once packSkin has
// made the slot's data buffer (writeSkinSets).
void ModelModule::createGpuSkin(Instance& inst) {
    const uint32_t sets = static_cast<uint32_t>(inst.skinned.size()) * Renderer::kMaxFramesInFlight;
    auto state = std::make_shared<GpuSkinState>();
    state->device = m_device;
    const VkDescriptorPoolSize size{ VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, 3 * sets };
    VkDescriptorPoolCreateInfo poolInfo{};
    poolInfo.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO;
    poolInfo.maxSets = sets;
    poolInfo.poolSizeCount = 1;
    poolInfo.pPoolSizes = &size;
    VK_CHECK(vkCreateDescriptorPool(m_device, &poolInfo, nullptr, &state->pool));
    for (SkinnedBuffers& sb : inst.skinned) {
        for (VkDescriptorSet& set : sb.skinSets) {
            VkDescriptorSetAllocateInfo alloc{};
            alloc.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO;
            alloc.descriptorPool = state->pool;
            alloc.descriptorSetCount = 1;
            alloc.pSetLayouts = &m_skinSetLayout;
            VK_CHECK(vkAllocateDescriptorSets(m_device, &alloc, &set));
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
        const VkDescriptorBufferInfo infos[3] = { { (morphed ? inst.morphParts[part].bind[slot].get() : gm.skinBind.get())->handle(), 0, VK_WHOLE_SIZE },
                                                  { inst.gpuSkin->data[slot]->handle(), 0, VK_WHOLE_SIZE },
                                                  { rhi::VulkanBuffer::handle(*sb.vertices[slot]), 0, VK_WHOLE_SIZE } };
        VkWriteDescriptorSet writes[3]{};
        for (uint32_t b = 0; b < 3; ++b) {
            writes[b].sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
            writes[b].dstSet = sb.skinSets[slot];
            writes[b].dstBinding = b;
            writes[b].descriptorCount = 1;
            writes[b].descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER;
            writes[b].pBufferInfo = &infos[b];
        }
        vkUpdateDescriptorSets(m_device, 3, writes, 0, nullptr);
    }
}

// The CPU half of GPU skinning, for one instance (runs on the skinning
// threads): the skin matrices as skinInstance makes them, and the jiggle
// zones, into frame slot `slot`'s data buffer.
void ModelModule::packSkin(Instance& inst, uint32_t slot) {
    const LoadedModel& lm = *m_models.at(inst.model); // no operator[]: this runs on several threads at once
    if (inst.morphVersion != 0) uploadMorphBind(inst, slot);
    const std::vector<glm::mat4> world = currentBoneWorld(inst);
    std::vector<glm::mat4> skin(world.size());
    for (size_t b = 0; b < world.size(); ++b) skin[b] = world[b] * lm.data.bones[b].inverseBind;
    GpuSkinState& state = *inst.gpuSkin;
    packSkinData(skin, inst.skinJiggle, state.packed);
    if (state.capacity[slot] < state.packed.size() || !state.data[slot]) {
        state.capacity[slot] = std::max<size_t>(state.packed.size(), kSkinVec4sPerBone);
        state.data[slot] = std::make_unique<Buffer>(m_app->device(), state.capacity[slot] * sizeof(glm::vec4), VK_BUFFER_USAGE_STORAGE_BUFFER_BIT,
                                                    VMA_MEMORY_USAGE_CPU_TO_GPU);
        writeSkinSets(inst, slot);
    }
    if (!state.packed.empty()) state.data[slot]->upload(state.packed.data(), state.packed.size() * sizeof(glm::vec4));
}

// One skin.comp dispatch per skinned part of an instance (the pipeline is
// bound by the caller).
void ModelModule::recordSkin(VkCommandBuffer cmd, Instance& inst, uint32_t slot) {
    const LoadedModel& lm = *m_models.at(inst.model);
    const SkinPush base{ 0u, static_cast<uint32_t>(lm.data.bones.size()), static_cast<uint32_t>(inst.skinJiggle.size()), 0u };
    size_t si = 0;
    for (const GpuMesh& gm : lm.meshes) {
        if (!gm.skinned) continue;
        SkinnedBuffers& sb = inst.skinned[si++];
        if (!gm.skinBind) continue;
        SkinPush pc = base;
        pc.vertexCount = static_cast<uint32_t>(lm.data.meshes[gm.meshIndex].vertices.size());
        vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_COMPUTE, m_skinLayout, 0, 1, &sb.skinSets[slot], 0, nullptr);
        vkCmdPushConstants(cmd, m_skinLayout, VK_SHADER_STAGE_COMPUTE_BIT, 0, sizeof(pc), &pc);
        vkCmdDispatch(cmd, (pc.vertexCount + kSkinGroupSize - 1) / kSkinGroupSize, 1, 1);
    }
}

// GPU skinning, every drawn frame (paused too, so both frame slots hold
// the pose being drawn): the bone matrices of every visible skinned
// instance on the skinning threads, then one dispatch per part. No frustum
// test: the views' frustums aren't known yet and the GPU's share is small.
// The GPU's groups and draws: one draw per group, level and model part, for
// groups with a copy the GPU draws. A group's copies of one pass start at its
// base; room for every member (a copy is in one level at a time).
void ModelModule::rebuildGpuLayout() {
    m_gpuGroupsStale = true; // the groups' boxes are all redone (gatherGpuGroups)
    m_gpuLayoutDirty = false;
    m_gpuDraws.clear();
    if (!m_gpuCuller) return;
    m_gpuLevels = m_autoLod ? static_cast<uint32_t>(m_lodSwitch.size()) + 1 : 1;
    GpuCuller::Layout layout;
    layout.levels = m_gpuLevels;
    const auto& groups = m_drawGroups.groups();
    layout.groups.resize(groups.size());
    std::vector<uint8_t> used(groups.size(), 0);
    for (uint32_t s = 0; s < m_gpuSlots.size(); ++s) {
        const GpuCullSlot& slot = m_gpuSlots.at(s);
        if ((slot.info.y & kGpuCullDrawn) && slot.info.x < used.size()) used[slot.info.x] = 1;
    }
    // Each draw with what decides the state it needs, to sort by: the shadow passes change pipeline only between
    // solid and cut-out parts (and textures between cut-out ones), the camera pass between textures and material
    // values. Sorted that way, a pass is long runs of draws in one state, each run one multi-draw call.
    struct Entry {
        GpuCuller::Draw draw;
        GpuDrawRef ref;
        bool cutout;
        VkDescriptorSet tex;
        const GpuMaterial* mat;
        uint32_t texRank = 0, matRank = 0; // the order tex and mat first came in (handles and addresses differ run to run)
    };
    std::vector<Entry> entries;
    uint32_t base = 0;
    for (uint32_t g = 0; g < groups.size(); ++g) {
        const auto& group = groups[g];
        const LoadedModel& lm = *m_models.at(static_cast<uint32_t>(group.key.model));
        const uint32_t levels = lm.anyLod ? m_gpuLevels : 1;
        layout.groups[g] = glm::uvec2(base, levels);
        base += static_cast<uint32_t>(group.members.size());
        if (!used[g]) continue;
        VkDescriptorSet texture = VK_NULL_HANDLE;
        std::memcpy(&texture, &group.key.texture, sizeof(VkDescriptorSet));
        const ModelId model = static_cast<ModelId>(group.key.model);
        for (uint32_t part = 0; part < lm.meshes.size(); ++part) {
            const GpuMesh& gm = lm.meshes[part];
            const Arena::Part* at = m_arenaOn && placeInArena(model, part, gm) ? m_arena->find((static_cast<uint64_t>(model) << 32) | part) : nullptr;
            const GpuMaterial& mat = lm.materials[gm.material];
            VkDescriptorSet tex = mat.textureSet ? mat.textureSet : m_defaultSurface;
            if (texture && mat.albedo) tex = texture;
            for (uint32_t l = 0; l < levels; ++l) {
                const GpuLod* level = lodIndices(gm, static_cast<int>(l));
                Entry e{};
                e.draw.groupLevel = g * m_gpuLevels + l;
                e.draw.indexCount = level ? level->count : gm.mesh->indexCount();
                if (at) {
                    e.draw.vertexOffset = static_cast<int32_t>(at->vertexBase);
                    e.draw.firstIndex = at->fullFirst;
                    if (level) {
                        const size_t which = static_cast<size_t>(level - gm.lods.data());
                        e.draw.firstIndex = at->lodFirst.at(which);
                    }
                }
                e.ref = { model, part, static_cast<int>(l), texture, group.key.overlay, g, at != nullptr };
                e.cutout = mat.cutout;
                e.tex = tex;
                e.mat = &mat;
                entries.push_back(e);
            }
        }
    }
    // Sorted by rank, never by handle or address: those change from run to run (where the driver and the heap
    // put things), and so did the draw order with them, which coplanar and cut-out copies show (two runs of one
    // build differed by a few pixel levels). Equal ranks are still equal state, so runs of one state stay together.
    {
        std::unordered_map<VkDescriptorSet, uint32_t> texRanks;
        std::unordered_map<const GpuMaterial*, uint32_t> matRanks;
        for (Entry& e : entries) {
            e.texRank = texRanks.try_emplace(e.tex, static_cast<uint32_t>(texRanks.size())).first->second;
            e.matRank = matRanks.try_emplace(e.mat, static_cast<uint32_t>(matRanks.size())).first->second;
        }
    }
    std::stable_sort(entries.begin(), entries.end(), [](const Entry& x, const Entry& y) {
        if (x.ref.arena != y.ref.arena) return x.ref.arena > y.ref.arena; // the arena's first, one binding
        if (x.cutout != y.cutout) return x.cutout < y.cutout;
        if (x.texRank != y.texRank) return x.texRank < y.texRank;
        if (x.ref.overlay != y.ref.overlay) return x.ref.overlay < y.ref.overlay;
        if (x.matRank != y.matRank) return x.matRank < y.matRank;
        return false; // then group, level, part, as made
    });
    for (const Entry& e : entries) {
        layout.draws.push_back(e.draw);
        m_gpuDraws.push_back(e.ref);
    }
    layout.capacity = base;
    m_gpuCuller->setLayout(std::move(layout));
}

bool ModelModule::placeInArena(ModelId model, uint32_t part, const GpuMesh& gm) {
    if (gm.skinned || !gm.mesh) return false;
    if (!m_arena) {
        Application& app = *m_app;
        m_arena = std::make_unique<Arena>(
            [&app](uint64_t bytes, bool index) {
                return std::shared_ptr<rhi::Buffer>(app.gpu().createBuffer({ bytes, index ? rhi::kIndexBuffer : rhi::kVertexBuffer, rhi::Memory::Device }, nullptr));
            },
            [](const std::shared_ptr<rhi::Buffer>& b) { return rhi::VulkanBuffer::handle(*b); }, static_cast<uint32_t>(sizeof(Vertex)));
    }
    std::vector<Arena::Source> lods;
    lods.reserve(gm.lods.size());
    for (const GpuLod& l : gm.lods) lods.push_back({ rhi::VulkanBuffer::handle(*l.indices), l.indices->size() });
    const rhi::Buffer& vb = gm.mesh->vertexBuffer();
    const rhi::Buffer& ib = gm.mesh->indexBuffer();
    return m_arena->place((static_cast<uint64_t>(model) << 32) | part, { rhi::VulkanBuffer::handle(vb), vb.size() },
                          { rhi::VulkanBuffer::handle(ib), ib.size() }, lods);
}

void ModelModule::recordArenaCopies(VkCommandBuffer cmd) {
    if (!m_arena || !m_arena->pending()) return;
    std::vector<std::shared_ptr<rhi::Buffer>> retired;
    for (const Arena::Copy& c : m_arena->takeCopies(&retired)) {
        VkBufferCopy region{};
        region.dstOffset = c.to;
        region.size = c.bytes;
        vkCmdCopyBuffer(cmd, c.src, rhi::VulkanBuffer::handle(*(c.index ? m_arena->indices() : m_arena->vertices())), 1, &region);
    }
    VkMemoryBarrier barrier{};
    barrier.sType = VK_STRUCTURE_TYPE_MEMORY_BARRIER;
    barrier.srcAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT;
    barrier.dstAccessMask = VK_ACCESS_VERTEX_ATTRIBUTE_READ_BIT | VK_ACCESS_INDEX_READ_BIT;
    vkCmdPipelineBarrier(cmd, VK_PIPELINE_STAGE_TRANSFER_BIT, VK_PIPELINE_STAGE_VERTEX_INPUT_BIT, 0, 1, &barrier, 0, nullptr, 0, nullptr);
    // Frames in flight, and this frame's moves, read the old buffers: the retire queue frees them after this frame.
    for (std::shared_ptr<rhi::Buffer>& old : retired) m_app->retire(std::shared_ptr<void>(std::move(old)));
}

void ModelModule::recordGpuCulling(VkCommandBuffer cmd) {
    const Application::FrameViews& fv = m_app->frameViews();
    const bool wanted = m_gpuCullMode == 1 || (m_gpuCullMode < 0 && m_gpuEligible >= kGpuCullingFrom);
    const bool was = m_gpuCulling;
    m_gpuCulling = m_gpuCuller && wanted && m_instancing && m_showMeshes && fv.count > 0 && m_gpuEligible > 0;
    if (m_gpuCulling != was) log::get(name())->info("GPU culling {} ({} rigid copies)", m_gpuCulling ? "on" : "off", m_gpuEligible);
    if (!m_gpuCulling) return;
    if (m_gpuLayoutDirty) {
        KKE_PROFILE_SCOPE("Models: GPU layout rebuilt");
        rebuildGpuLayout();
    }
    {
        KKE_PROFILE_SCOPE("Models: arena copies");
        recordArenaCopies(cmd);
    }
    if (m_gpuDraws.empty()) {
        m_gpuCulling = false;
        return;
    }
    // Each view, then its cascades: pass = view * (1 + cascades) + 0 or 1 + c.
    std::vector<std::array<glm::vec4, 6>> planes;
    planes.reserve(static_cast<size_t>(fv.count) * (1 + ShadowMap::kCascades));
    auto add = [&](const glm::mat4& viewProj) {
        const Frustum f = Frustum::fromViewProj(viewProj);
        std::array<glm::vec4, 6> p;
        for (int i = 0; i < 6; ++i) p[static_cast<size_t>(i)] = f.planes[i];
        planes.push_back(p);
    };
    for (uint32_t v = 0; v < fv.count; ++v) {
        add(fv.viewProj[v]);
        for (uint32_t c = 0; c < ShadowMap::kCascades; ++c) add(fv.cascades[v][c]);
    }
    // Cross-fades (first view, as updateLods and buildBatches): one more pass with view 0's planes holds the
    // fading copies at the level they leave.
    m_gpuFadePass = ~0u;
    if (m_lodFade > 0.0f) {
        m_gpuFadePass = static_cast<uint32_t>(planes.size());
        add(fv.viewProj[0]);
    }
    // updateLods' choice, made on the GPU from the first view's camera.
    GpuCuller::Lod lod;
    lod.on = m_autoLod && !m_lodSwitch.empty();
    lod.eye = fv.eye[0];
    // updateLods' limits for the first view: the shader decides exactly as it would.
    lod.limits = lodLimits(m_lodSwitch, fv.proj[0][1][1] != 0.0f ? 1.0f / std::fabs(fv.proj[0][1][1]) : 0.0f, m_lodBiasNow);
    lod.fadePass = m_gpuFadePass;
    lod.fadeStep = m_gpuFadeStep;
    m_gpuFadeStep = 0.0f; // the next record without an update in between: no time has passed
    if constexpr (dev::kEnabled) {
        // Every ten seconds or so, in development builds: how many indirect draws the passes recorded.
        if (++m_gpuLogTick % 600 == 1 && m_gpuDrawsRecorded + m_gpuDrawsSkipped > 0)
            log::get(name())->info("GPU culling: {} draws recorded last frame, {} skipped (outside the pass or at no copy's level)",
                                   m_gpuDrawsRecorded, m_gpuDrawsSkipped);
    }
    {
        KKE_PROFILE_SCOPE("Models: GPU groups gathered");
        gatherGpuGroups(lod.limits, lod.eye, lod.on);
    }
    {
        KKE_PROFILE_SCOPE("Models: GPU culler recorded");
        m_gpuCuller->record(cmd, m_app->frameSlot(), m_gpuSlots, planes, lod);
    }
    m_gpuPlanes = std::move(planes);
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

bool ModelModule::drawGpuCulled(rhi::CommandList& list, VkCommandBuffer cmd, uint32_t pass, bool shadow, const glm::mat4* lightViewProj,
                                Pipeline* camera, bool prepass) {
    if (!m_gpuCulling || m_gpuDraws.empty()) return false;
    Pipeline& pipe = shadow ? *m_instancedShadowPipeline : camera ? *camera : *m_instancedPipeline;
    pipe.bind(list);
    list.bindVertexBuffer(1, rhi::VulkanCommandList::buffer(m_gpuCuller->instances()), 0);
    const VkBuffer commands = m_gpuCuller->commands();
    std::optional<ShadowBinder> caster;
    if (shadow) {
        ShadowPushConstants pc{ *lightViewProj, glm::mat4(windPush(), glm::vec4(0.0f), glm::vec4(0.0f), glm::vec4(0.0f)) };
        list.pushConstants(pipe, rhi::kVertex, 0, sizeof(pc), &pc);
        caster.emplace(ShadowBinder{ list, pipe, m_cutoutInstancedShadowPipeline.get(), pc, &pipe });
    }
    // The groups this pass can see (their box in its frustum) and, but in the cross-fade pass (it draws the level
    // each fading copy leaves), the levels their copies can be at: the other draws would draw nothing.
    Frustum frustum;
    const bool cull = m_gpuDrawSkip && pass < m_gpuPlanes.size() && m_gpuGroupCull.size() == m_drawGroups.groups().size();
    if (cull) {
        for (int p = 0; p < 6; ++p) frustum.planes[p] = m_gpuPlanes[pass][static_cast<size_t>(p)];
        m_gpuGroupSeen.assign(m_gpuGroupCull.size(), 0);
    }
    const bool allLevels = pass == m_gpuFadePass;
    auto empty = [&](const GpuDrawRef& d) {
        const GpuGroupCull& c = m_gpuGroupCull[d.group];
        uint8_t& seen = m_gpuGroupSeen[d.group];
        if (seen == 0) seen = c.levels != 0 && frustum.intersectsAabb(c.lo, c.hi) ? 1 : 2;
        return seen == 2 || (!allLevels && !((c.levels >> static_cast<uint32_t>(d.lod)) & 1u));
    };
    // Runs: draws in a row that need the same state are one call (several indirect commands when the device
    // draws them so). Draws the culling above knows are empty don't break a run (they draw nothing whatever is
    // bound); a long stretch of them ends it.
    constexpr uint32_t kGap = 32;
    // What a draw needs bound. Shadows: the solid or the cut-out pipeline (and a cut-out's texture). Camera:
    // the texture and the material's push constants.
    struct State {
        const Pipeline* pipeline = nullptr;
        VkDescriptorSet set = VK_NULL_HANDLE;
        PushConstants pc{};
    };
    auto stateOf = [&](const GpuDrawRef& d, const GpuMaterial& mat) {
        State st;
        if (caster) {
            const bool cut = mat.cutout && caster->cutout && mat.textureSet;
            st.pipeline = cut ? caster->cutout : &caster->plain;
            st.set = cut ? mat.textureSet : VK_NULL_HANDLE;
            return st;
        }
        st.set = mat.textureSet ? mat.textureSet : m_defaultSurface;
        if (d.textureOverride && mat.albedo) st.set = d.textureOverride;
        st.pc = PushConstants{ glm::mat4(windPush(), glm::vec4(0.0f), glm::vec4(0.0f), glm::vec4(0.0f)),
                               glm::vec4(mat.metallic, mat.roughness, d.overlay ? m_overlayTile : 0.0f, m_overlayStrength),
                               glm::vec4(mat.color, 0.0f),
                               glm::vec4(0.0f, 2.0f, 0.0f, static_cast<float>(st.set == mat.textureSet ? mat.feedback : 0u)),
                               glowPush(mat) };
        return st;
    };
    State bound;
    bool stateSet = false;
    auto sameAsBound = [&](const State& st) {
        if (!stateSet) return false;
        if (caster) return st.pipeline == bound.pipeline && st.set == bound.set;
        return st.set == bound.set && std::memcmp(&st.pc, &bound.pc, sizeof(PushConstants)) == 0;
    };
    auto apply = [&](const State& st) {
        if (caster) {
            caster->use(st.pipeline == caster->cutout, st.set ? st.set : VK_NULL_HANDLE);
        } else {
            if (!stateSet || st.set != bound.set) list.bindGroups(pipe, 2, rhi::VulkanCommandList::groups(&st.set, 1));
            if (!stateSet || std::memcmp(&st.pc, &bound.pc, sizeof(PushConstants)) != 0)
                list.pushConstants(pipe, rhi::kVertex | rhi::kFragment, 0, sizeof(PushConstants), &st.pc);
        }
        bound = st;
        stateSet = true;
    };
    bool arenaBound = false;
    bool open = false;
    uint32_t runStart = 0, runEnd = 0;
    auto flush = [&] {
        if (!open) return;
        const uint32_t count = runEnd - runStart;
        if (m_multiDraw) {
            vkCmdDrawIndexedIndirect(cmd, commands, m_gpuCuller->commandOffset(pass, runStart), count, GpuCuller::kCommandStride);
            if (!caster && !prepass) ++m_drawCalls;
        } else {
            for (uint32_t k = runStart; k < runEnd; ++k)
                vkCmdDrawIndexedIndirect(cmd, commands, m_gpuCuller->commandOffset(pass, k), 1, GpuCuller::kCommandStride);
            if (!caster && !prepass) m_drawCalls += count;
        }
        open = false;
    };
    for (uint32_t i = 0; i < m_gpuDraws.size(); ++i) {
        const GpuDrawRef& d = m_gpuDraws[i];
        if (cull && empty(d)) {
            if (!prepass) ++m_gpuDrawsSkipped;
            if (open && i - runEnd >= kGap) flush();
            continue;
        }
        if (!prepass) ++m_gpuDrawsRecorded;
        const LoadedModel& lm = *m_models.at(d.model);
        const GpuMesh& gm = lm.meshes[d.part];
        const State st = stateOf(d, lm.materials[gm.material]);
        if (!d.arena) {
            // Not in the shared buffers: its own buffers, one draw.
            flush();
            if (!sameAsBound(st)) apply(st);
            if (const GpuLod* level = lodIndices(gm, d.lod)) {
                list.bindVertexBuffer(0, gm.mesh->vertexBuffer().ref(), 0);
                list.bindIndexBuffer(level->indices->ref(), 0, rhi::IndexType::U32);
            } else {
                gm.mesh->bind(list);
            }
            arenaBound = false;
            vkCmdDrawIndexedIndirect(cmd, commands, m_gpuCuller->commandOffset(pass, i), 1, GpuCuller::kCommandStride);
            if (!caster && !prepass) ++m_drawCalls;
            continue;
        }
        if (open && sameAsBound(st)) {
            runEnd = i + 1; // joins the run, the empty draws before it too
            continue;
        }
        flush();
        if (!sameAsBound(st)) apply(st);
        if (!arenaBound) {
            list.bindVertexBuffer(0, m_arena->vertices()->ref(), 0);
            list.bindIndexBuffer(m_arena->indices()->ref(), 0, rhi::IndexType::U32);
            arenaBound = true;
        }
        open = true;
        runStart = i;
        runEnd = i + 1;
    }
    flush();
    return true;
}

// Developer check, KKE_LOD_DUMP=<frame>:<file>: every rigid copy's first-view level at that frame (slot, level,
// fade-from, fade, sphere), from the GPU's state with GPU culling on and from the CPU's with it off. Two runs, one
// with KKE_GPU_CULLING=0 and one with 1, should write the same file (docs/OPTIMIZATION.md #58).
void ModelModule::lodDumpCheck() {
    if (m_lodDumpAt == 0) {
        m_lodDumpAt = -1;
        const char* v = dev::env("KKE_LOD_DUMP");
        const char* colon = v ? std::strchr(v, ':') : nullptr;
        if (colon && colon[1]) {
            m_lodDumpAt = kke::toInt(v);
            m_lodDumpPath = colon + 1;
        }
    }
    if (m_lodDumpAt < 0) return;
    auto write = [&](const std::vector<std::array<uint32_t, 3>>& rows) {
        std::FILE* f = std::fopen(m_lodDumpPath.c_str(), "w");
        if (!f) return;
        for (uint32_t s = 0; s < rows.size() && s < m_gpuSlots.size(); ++s) {
            const GpuCullSlot& slot = m_gpuSlots.at(s);
            if (!(slot.info.y & kGpuCullDrawn)) continue;
            float fade;
            std::memcpy(&fade, &rows[s][2], sizeof(float));
            std::fprintf(f, "%u %u %d %.9g %.9g %.9g %.9g %.9g\n", s, rows[s][0], static_cast<int>(rows[s][1]), static_cast<double>(fade), static_cast<double>(slot.sphere.x), static_cast<double>(slot.sphere.y),
                         static_cast<double>(slot.sphere.z), static_cast<double>(slot.sphere.w));
        }
        std::fclose(f);
        log::get(name())->info("KKE_LOD_DUMP: frame {} levels ({}) written to {}", m_lodDumpAt, m_gpuCulling ? "GPU" : "CPU", m_lodDumpPath);
        m_lodDumpAt = -1;
    };
    const uint32_t frameSlot = m_app->frameSlot();
    std::vector<uint32_t> raw;
    if (m_gpuCuller && m_gpuCuller->takeLodDump(frameSlot, raw)) {
        std::vector<std::array<uint32_t, 3>> rows(raw.size() / 4);
        for (size_t s = 0; s < rows.size(); ++s) {
            const bool mine = s < m_gpuSlots.size() && (raw[s * 4] >> 4) == m_gpuSlots.at(static_cast<uint32_t>(s)).info.z;
            uint32_t one;
            const float full = 1.0f;
            std::memcpy(&one, &full, sizeof(float));
            rows[s] = mine ? std::array<uint32_t, 3>{ raw[s * 4] & 15u, raw[s * 4 + 1] == 15u ? ~0u : raw[s * 4 + 1], raw[s * 4 + 2] }
                           : std::array<uint32_t, 3>{ 99u, ~0u, one }; // 99: the GPU's state is another copy's
        }
        write(rows);
        return;
    }
    if (++m_lodDumpCount != m_lodDumpAt) return;
    if (m_gpuCulling) {
        m_gpuCuller->requestLodDump(); // this frame's record(); written once it is back
        return;
    }
    std::vector<std::array<uint32_t, 3>> rows(m_gpuSlots.size(), { 0u, ~0u, 0u });
    for (auto& [id, inst] : m_instances) {
        if (inst.gpuSlot < 0) continue;
        uint32_t fade;
        std::memcpy(&fade, &inst.fade, sizeof(float));
        rows[static_cast<size_t>(inst.gpuSlot)] = { static_cast<uint32_t>(inst.mainLod), inst.fadeFrom < 0 ? ~0u : static_cast<uint32_t>(inst.fadeFrom), fade };
    }
    write(rows);
}

void ModelModule::computeEveryFrame(VkCommandBuffer cmd) {
    if (const Application::FrameViews& fv = m_app->frameViews(); m_showMeshes && fv.count > 0) {
        KKE_PROFILE_SCOPE("Models: levels of detail");
        updateLods(fv.eye[0], fv.proj[0], true);
    }
    if constexpr (dev::kEnabled) lodDumpCheck(); // before recordGpuCulling: a requested copy is recorded there
    {
        KKE_PROFILE_SCOPE("Models: GPU culling");
        recordGpuCulling(cmd);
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
    VkMemoryBarrier rewrite{};
    rewrite.sType = VK_STRUCTURE_TYPE_MEMORY_BARRIER;
    rewrite.srcAccessMask = VK_ACCESS_SHADER_WRITE_BIT;
    rewrite.dstAccessMask = VK_ACCESS_SHADER_WRITE_BIT;
    vkCmdPipelineBarrier(cmd, VK_PIPELINE_STAGE_VERTEX_INPUT_BIT | VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT, VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT, 0, 1,
                         &rewrite, 0, nullptr, 0, nullptr);
    vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_COMPUTE, m_skinPipeline);
    for (Instance* inst : m_toSkin) recordSkin(cmd, *inst, slot);
    // The shadow, main and pick passes read the vertices as vertex input.
    VkMemoryBarrier barrier{};
    barrier.sType = VK_STRUCTURE_TYPE_MEMORY_BARRIER;
    barrier.srcAccessMask = VK_ACCESS_SHADER_WRITE_BIT;
    barrier.dstAccessMask = VK_ACCESS_VERTEX_ATTRIBUTE_READ_BIT;
    vkCmdPipelineBarrier(cmd, VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT, VK_PIPELINE_STAGE_VERTEX_INPUT_BIT, 0, 1, &barrier, 0, nullptr, 0, nullptr);
}

void ModelModule::skinInstance(Instance& inst, uint32_t frameIndex) {
    if (inst.leader) {
        skinInstance(m_instances.at(inst.leader), frameIndex); // drawn from its leader's vertices
        return;
    }
    if (m_gpuSkinning || inst.skinnedFrame == m_frame || inst.skinned.empty()) return; // GPU skinning: computeEveryFrame did it
    inst.skinnedFrame = m_frame;
    const LoadedModel& lm = *m_models.at(inst.model); // no operator[]: this runs on several threads at once
    if (inst.morphVersion != 0) refreshMorph(inst);
    std::vector<glm::mat4> world = currentBoneWorld(inst);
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
            if (!inst.skinJiggle.empty()) p += skinJiggleDisplacement(inst.skinJiggle, p);
            sb.cpu[v] = Vertex{ p, bindVertices[v].position, n, bindVertices[v].uv }; // overlay: bind pose
        }
        sb.vertices[frameIndex]->upload(sb.cpu.data(), sb.cpu.size() * sizeof(Vertex));
    }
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
    // KKE_LOD=0 (a developer's off switch, init) wins over the setting being on.
    const char* env = dev::env("KKE_LOD");
    m_autoLod = settings.graphics.autoLod && !(env && std::string(env) == "0");
    m_lodBias = settings.graphics.lodBias;
    m_lodBusyCopies = settings.graphics.lodBusyCopies;
    // KKE_LOD_BUSY=<copies> (0: off) wins over graphics.lodBusyCopies, for comparisons (task 194b).
    if (const char* busy = dev::env("KKE_LOD_BUSY")) m_lodBusyCopies = std::max(0, kke::toInt(busy));
    m_lodBiasNow = busySceneLodBias(m_lodBias, m_instances.size(), m_lodBusyCopies);
    m_gpuLayoutDirty = true; // levels on or off
    // KKE_LOD_FADE=<seconds> (0: switch at once) wins over graphics.lodFade, for comparisons.
    const char* fade = dev::env("KKE_LOD_FADE");
    m_lodFade = fade ? std::clamp(static_cast<float>(kke::toDouble(fade)), 0.0f, 1.0f) : settings.graphics.lodFade;
    const char* impostors = dev::env("KKE_IMPOSTORS");
    m_impostors = settings.graphics.impostors && !(impostors && std::string(impostors) == "0");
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
        if (l == 0) continue;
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
    // A level starts where radius * bias / (distance * tan) falls below its switch size (kke::selectLod).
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

void ModelModule::findImpostorFor(LoadedModel& lm) {
    if (!m_impostors || m_impostorPipelineFailed || lm.data.sourcePath.empty() || !lm.data.bones.empty()) return;
    for (const ModelMesh& m : lm.data.meshes)
        if (m.skinned) return; // a card cannot move
    const std::optional<ImpostorFiles> found = findImpostor(lm.data.sourcePath, m_impostorDirs);
    if (!found) return;
    const ImpostorFiles& files = *found;
    if (!m_impostorPipeline) {
        // Made with the first impostor, so a game without impostors needn't ship the shaders.
        try {
            Application& app = *m_app;
            PipelineConfig config;
            config.cullMode = rhi::CullMode::None; // a card: seen from either side
            config.frontFace = rhi::FrontFace::CounterClockwise;
            config.pushConstantRange = { rhi::kVertex | rhi::kFragment, 0, sizeof(PushConstants) };
            config.bindGroupLayouts = { &app.lightingBuffer().bindGroupLayout(), &app.shadowMapLayout(), m_surfaceLayout.get(), &app.materialTextureLayout() };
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
            log::get(name())->warn("impostors off: {} (the game needs shaders/impostor_card.vert and .frag)", e.what());
            m_impostorPipelineFailed = true;
            return;
        }
    }
    auto imp = std::make_unique<LoadedModel::Impostor>();
    imp->set = surfaceSetFor(files.albedo.string(), files.normal.string(), "", "");
    imp->centre = files.centre;
    imp->radius = files.radius;
    imp->frames = files.frames;
    lm.impostor = std::move(imp);
    lm.lodSwitch = m_lodSwitch;
    lm.lodSwitch.push_back(std::min(m_lodSwitch.empty() ? 1.0f : m_lodSwitch.back() * 0.9f, m_impostorSize));
    lm.anyLod = true;
}

void ModelModule::ensureLods(LoadedModel& lm) {
    if (lm.lodsBuilt) return;
    lm.lodsBuilt = true;
    findImpostorFor(lm);
    if (lm.impostor) {
        // Its copies leave GPU culling (refreshDrawEntry): cards are drawn on the CPU path.
        for (const auto& group : m_drawGroups.groups())
            if (m_models.at(static_cast<uint32_t>(group.key.model)).get() == &lm)
                for (Instance* member : group.members) refreshDrawEntry(*member);
    }
    const size_t slots = m_lodSwitch.size();
    for (GpuMesh& gm : lm.meshes) {
        const std::vector<LodLevel> chain = modelcache::lodChain(lm.data.meshes[gm.meshIndex], m_lodSettings); // OPTIMIZATION.md #53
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
    // The exact form of selectLod (kke/LodChain.h), the one gpu_cull.comp uses: same levels either way.
    const LodLimits limits = lodLimits(m_lodSwitch, tanHalf, m_lodBiasNow);
    std::unordered_map<uint32_t, LodLimits> impostorLimits; // per model with impostors: its own switch sizes
    // Group by group (kke/DrawGroups.h): a model without levels is skipped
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
    return it == m_instances.end() ? std::vector<std::string>{} : kke::morphNames(m_models.at(it->second.model)->data);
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
        inst.face->bind(kke::morphNames(m_models.at(inst.model)->data));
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
        if (!part.bind[slot]) part.bind[slot] = std::make_unique<Buffer>(m_app->device(), bytes, VK_BUFFER_USAGE_STORAGE_BUFFER_BIT, VMA_MEMORY_USAGE_CPU_TO_GPU);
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
        inst.morphVersion == 0 && !inst.face && !inst.toon && inst.deformed.empty()) {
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
        if (!inst.leader || !inst.visible || !mightBeVisible(inst, f)) continue;
        const std::array<uint64_t, 4> key{ inst.leader, static_cast<uint64_t>(inst.lod), rhi::VulkanCommandList::toHandle(inst.textureOverride), inst.overlay ? 1u : 0u };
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
            data.push_back({ inst.transform, glm::vec4(inst.tint, 0.0f), glm::vec4(lodKeepAll(), 0.0f, 0.0f) }); // no wind sway on people; no cross-fade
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
    const std::function<void(size_t)> job = [this, frameIndex](size_t i) { skinInstance(*m_toSkin[i], frameIndex); };
    m_skinWorkers->run(m_toSkin.size(), job);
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
            if (!inst.visible || inst.toon || !inst.deformed.empty() || !inst.worldOverride.empty() || !inst.skinned.empty()) return false;
            return mightBeVisible(inst, f);
        },
        [](const Instance& inst) { return inst.lod; },
        [&](const DrawGroupKey& key, int lod, const std::vector<Instance*>& list) {
            if (used == m_batchLists.size()) m_batchLists.emplace_back();
            BatchList& b = m_batchLists[used++];
            const auto texture = rhi::VulkanCommandList::fromHandle<VkDescriptorSet>(key.texture);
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
            data.push_back({ inst->transform, glm::vec4(inst->tint, inst->sway), glm::vec4(keep, 0.0f, 0.0f) }); // tint.a: the wind sway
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
void ModelModule::drawCards(const RenderContext& ctx, int pass, VkDescriptorSet* sets) {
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
    ctx.list->bindGroups(*m_impostorPipeline, 0, rhi::VulkanCommandList::groups(sets, 4));
    VkDescriptorSet bound = VK_NULL_HANDLE;
    for (const CardDraw& d : m_cardDraws) {
        const LoadedModel& lm = *m_models[d.model];
        const LoadedModel::Impostor& imp = *lm.impostor;
        if (imp.set != bound) {
            VkDescriptorSet set = imp.set;
            ctx.list->bindGroups(*m_impostorPipeline, 2, rhi::VulkanCommandList::groups(&set, 1));
            bound = imp.set;
        }
        const GpuMaterial& mat = lm.materials.empty() ? GpuMaterial{ glm::vec3(1.0f), 0.0f, 0.8f } : lm.materials.front();
        PushConstants pc{ glm::mat4(glm::vec4(imp.centre, imp.radius), glm::vec4(static_cast<float>(imp.frames), 0.0f, 0.0f, 0.0f), glm::vec4(0.0f),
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
    renderShadowPass(ctx);
    for (Instance* inst : sitOut) inst->visible = true;
}

void ModelModule::renderShadowPass(const ShadowRenderContext& ctx) {
    m_occlusion = nullptr; // the light sees what the camera's map hides
    if (ctx.tile == 0) ++m_frame; // renderShadow runs first each frame (see Application's frame loop), once per view and cascade
    const int pass = static_cast<int>(kMaxViews + std::min(ctx.tile, kShadowPasses - 1));
    m_shadowPipeline->bind(*ctx.list);
    // Cull against the light's own frustum: things off camera still cast
    // shadows into view, things outside the shadow map can't.
    const Frustum lightFrustum = Frustum::fromViewProj(ctx.lightViewProj);
    if (m_showMeshes) skinVisible(lightFrustum, ctx.frameIndex);
    // GPU culling: this cascade's copies were picked on the GPU; the loop
    // below skips them. Point lights stay on the CPU path.
    // Task 148c: a point light's faces walk only the copies within its reach (pointCandidates).
    const std::vector<PointCandidate>* nearLight = m_showMeshes && ctx.pointLight >= 0 && m_pointCull ? &pointCandidates(ctx.pointLight) : nullptr;
    const bool gpu = m_showMeshes && ctx.pointLight < 0 &&
                     drawGpuCulled(*ctx.list, ctx.cmd, ctx.viewIndex * (1 + ShadowMap::kCascades) + 1 + ctx.cascade, true, &ctx.lightViewProj);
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
            m_instancedShadowPipeline->bind(*ctx.list);
            ShadowPushConstants pc{ ctx.lightViewProj, glm::mat4(windPush(), glm::vec4(0.0f), glm::vec4(0.0f), glm::vec4(0.0f)) };
            ctx.list->pushConstants(*m_instancedShadowPipeline, rhi::kVertex, 0, sizeof(pc), &pc);
            ShadowBinder caster{ *ctx.list, *m_instancedShadowPipeline, m_cutoutInstancedShadowPipeline.get(), pc, m_instancedShadowPipeline.get() };
            const rhi::BufferRef ib = m_instanceBuffers[pass][ctx.frameIndex]->ref();
            for (const Batch& b : m_batches) {
                const LoadedModel& lm = *m_models[b.model];
                VkDeviceSize off = sizeof(InstanceGpu) * b.first;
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
    // never touched (kke/DrawGroups.h).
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
            Batch b{ static_cast<ModelId>(key.model), rhi::VulkanCommandList::fromHandle<VkDescriptorSet>(key.texture), key.overlay,
                     static_cast<int>(pick[i].first & 0xffu), static_cast<uint32_t>(m_instanceData.size()), static_cast<uint32_t>(j - i) };
            for (size_t k = i; k < j; ++k) {
                Instance* inst = pick[k].second;
                m_instanceData.push_back({ inst->transform, glm::vec4(inst->tint, inst->sway), glm::vec4(lodKeepAll(), 0.0f, 0.0f) });
                inst->shadowBatched = m_shadowStamp;
            }
            m_batches.push_back(b);
        }
        i = j;
    }
}

void ModelModule::render(const RenderContext& ctx) {
    // Split screen: once per view; the stats add up the views.
    if (ctx.viewIndex == 0) {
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
    VkDescriptorSet overlay = m_overlaySet ? m_overlaySet : ctx.defaultMaterialTextureDescriptorSet;
    VkDescriptorSet sets[] = { ctx.lightingDescriptorSet, ctx.shadowMapDescriptorSet, m_defaultSurface, overlay };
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
        if (prepass) {
            m_prepassPipeline->bind(*ctx.list);
            ctx.list->bindGroups(*m_prepassPipeline, 0, rhi::VulkanCommandList::groups(sets, 4));
            drawGpuCulled(*ctx.list, ctx.cmd, ctx.viewIndex * (1 + ShadowMap::kCascades), false, nullptr, m_prepassPipeline.get(), true);
        }
        if (m_gpuCulling) {
            shadedPipe->bind(*ctx.list);
            ctx.list->bindGroups(*shadedPipe, 0, rhi::VulkanCommandList::groups(sets, 4));
        }
        const bool gpu = drawGpuCulled(*ctx.list, ctx.cmd, ctx.viewIndex * (1 + ShadowMap::kCascades), false, nullptr, shadedPipe);
        // Their cross-fades: the level each fading copy leaves, in the pixels the new one has not taken yet.
        if (gpu && ctx.viewIndex == 0 && m_gpuFadePass != ~0u) drawGpuCulled(*ctx.list, ctx.cmd, m_gpuFadePass, false, nullptr);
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
            ctx.list->bindGroups(*m_instancedPipeline, 0, rhi::VulkanCommandList::groups(sets, 4));
            const rhi::BufferRef ib = m_instanceBuffers[pass][ctx.frameIndex]->ref();
            VkDescriptorSet bound = m_defaultSurface;
            for (const Batch& b : m_batches) {
                const LoadedModel& lm = *m_models[b.model];
                if (lm.impostor && b.lod == cardLod) { // impostors: drawn as cards after the meshes
                    m_cardDraws.push_back({ b.model, b.first, b.count, false });
                    m_instancedCount += b.count;
                    continue;
                }
                VkDeviceSize off = sizeof(InstanceGpu) * b.first;
                ctx.list->bindVertexBuffer(1, ib, off);
                for (const GpuMesh& gm : lm.meshes) {
                    const GpuMaterial& mat = lm.materials[gm.material];
                    VkDescriptorSet tex = mat.textureSet ? mat.textureSet : m_defaultSurface;
                    if (b.textureOverride && mat.albedo) tex = b.textureOverride;
                    if (tex != bound) {
                        ctx.list->bindGroups(*m_instancedPipeline, 2, rhi::VulkanCommandList::groups(&tex, 1));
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
            ctx.list->bindGroups(*m_instancedPipeline, 0, rhi::VulkanCommandList::groups(sets, 4));
            const rhi::BufferRef ib = m_instanceBuffers[pass][ctx.frameIndex]->ref();
            VkDescriptorSet bound = m_defaultSurface;
            for (const PoseBatch& b : m_poseBatches) {
                const LoadedModel& lm = *m_models[b.model];
                Instance& leader = m_instances.at(b.leader);
                ctx.list->bindVertexBuffer(1, ib, sizeof(InstanceGpu) * b.first);
                size_t si = 0;
                for (const GpuMesh& gm : lm.meshes) {
                    const GpuMaterial& mat = lm.materials[gm.material];
                    VkDescriptorSet tex = mat.textureSet ? mat.textureSet : m_defaultSurface;
                    if (b.textureOverride && mat.albedo) tex = b.textureOverride;
                    if (tex != bound) {
                        ctx.list->bindGroups(*m_instancedPipeline, 2, rhi::VulkanCommandList::groups(&tex, 1));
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
        ctx.list->bindGroups(*m_pipeline, 0, rhi::VulkanCommandList::groups(sets, 4));
        VkDescriptorSet boundTexture = m_defaultSurface;
        // Single draws nearest first too (early-Z, #37). Deformed parts are
        // in world space already (identity transform): they sort by their
        // own origin, i.e. last among close objects, which is harmless.
        skinVisible(frustum, ctx.frameIndex);
        m_singles.clear();
        m_toons.clear();
        std::vector<glm::vec3> singlePos;
        for (const auto& group : m_drawGroups.groups())
        for (size_t gi = 0; gi < group.members.size(); ++gi) {
            // The stored bounds first: what the view can't see is never touched (kke/DrawGroups.h).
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
            m_singles.push_back(&inst);
            singlePos.push_back(glm::vec3(inst.transform[3]));
        }
        // outline > 0: the outline pass (model_outline.vert reads its width from material.z).
        // lod: the level to draw; keep: the cross-fade's pixels (kke::lodFadeKeep).
        auto drawParts = [&](Instance& inst, Pipeline& pipe, float outline, int lod, glm::vec2 keep) {
            skinInstance(inst, ctx.frameIndex);
            uploadDeformed(inst, ctx.frameIndex);
            const LoadedModel& lm = *m_models[inst.model];
            const bool deformed = !inst.deformed.empty();
            const bool worldSpace = deformed && !inst.deformedInModelSpace;
            size_t si = 0;
            for (const GpuMesh& gm : lm.meshes) {
                const GpuMaterial& mat = lm.materials[gm.material];
                // A texture variant (e.g. Synty's _Texture_02) replaces the
                // atlas of every textured material; untextured ones keep
                // their plain color.
                VkDescriptorSet tex = mat.textureSet ? mat.textureSet : m_defaultSurface;
                if (inst.textureOverride && mat.albedo) tex = inst.textureOverride;
                if (tex != boundTexture) {
                    ctx.list->bindGroups(pipe, 2, rhi::VulkanCommandList::groups(&tex, 1));
                    boundTexture = tex;
                }
                float tile = inst.overlay && !inst.toon ? m_overlayTile : 0.0f;
                // Deformed parts are already in world space (identity
                // model matrix) but their overlay positions are in model
                // space: overlayScale carries the object's scale for them.
                PushConstants pc{ worldSpace ? glm::mat4(1.0f) : inst.transform,
                                  glm::vec4(mat.metallic, mat.roughness, outline > 0.0f ? outline : tile, m_overlayStrength),
                                  glm::vec4(mat.color * inst.tint, worldSpace ? instanceScale(inst.transform) : 0.0f),
                                  glm::vec4(keep, inst.skinned.empty() ? 0.0f : 1.0f, static_cast<float>(tex == mat.textureSet ? mat.feedback : 0u)),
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
        };
        // A level of a single instance: its mesh now, or its impostor card later.
        auto drawLevel = [&](Instance& inst, int lod, glm::vec2 keep) {
            if (lod == cardLod && m_models[inst.model]->impostor) {
                m_cardDraws.push_back({ inst.model, static_cast<uint32_t>(m_cardData.size()), 1, true });
                m_cardData.push_back({ inst.transform, glm::vec4(inst.tint, 0.0f), glm::vec4(keep, 0.0f, 0.0f) });
                return;
            }
            drawParts(inst, *m_pipeline, 0.0f, lod, keep);
        };
        for (uint32_t idx : frontToBackOrder(singlePos, ctx.cameraPos)) {
            Instance& inst = *m_singles[idx];
            if (fades && inst.fadeFrom >= 0) {
                // A cross-fade: the new level in its share of the pixels, the old one in the rest.
                drawLevel(inst, inst.lod, lodFadeKeep(inst.fade, true));
                drawLevel(inst, inst.fadeFrom, lodFadeKeep(inst.fade, false));
            } else {
                drawLevel(inst, inst.lod, lodKeepAll());
            }
        }
        drawCards(ctx, pass, sets);
        // Toon instances (setToon): their shading, then their outline.
        for (Instance* inst : m_toons)
            for (Pipeline* pipe : { m_toonPipeline.get(), m_outlinePipeline.get() }) {
                if (pipe == m_outlinePipeline.get() && inst->outline <= 0.0f) continue;
                pipe->bind(*ctx.list);
                ctx.list->bindGroups(*pipe, 0, rhi::VulkanCommandList::groups(sets, 4));
                boundTexture = m_defaultSurface;
                drawParts(*inst, *pipe, pipe == m_outlinePipeline.get() ? inst->outline : 0.0f, inst->lod, lodKeepAll());
            }
    }

    m_occlusion = nullptr; // only this view's draws above use it
    if (!m_showBones) return;
    m_bonePipeline->bind(*ctx.list);
    sets[3] = ctx.defaultMaterialTextureDescriptorSet;
    ctx.list->bindGroups(*m_bonePipeline, 0, rhi::VulkanCommandList::groups(sets, 4));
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
    if (m_motionPipeline) vkDestroyPipeline(m_device, m_motionPipeline, nullptr);
    if (m_motionLayout) vkDestroyPipelineLayout(m_device, m_motionLayout, nullptr);
    m_motionPipeline = VK_NULL_HANDLE;
    m_motionLayout = VK_NULL_HANDLE;
    if (m_motionInstancedPipeline) vkDestroyPipeline(m_device, m_motionInstancedPipeline, nullptr);
    if (m_motionInstancedLayout) vkDestroyPipelineLayout(m_device, m_motionInstancedLayout, nullptr);
    m_motionInstancedPipeline = VK_NULL_HANDLE;
    m_motionInstancedLayout = VK_NULL_HANDLE;
    for (auto& b : m_motionInstances) b.reset();
    m_skinWorkers.reset();
    m_drawGroups.clear();
    m_gpuCuller.reset();
    m_arena.reset();
    m_gpuSlots = GpuCullSlots{};
    m_gpuDraws.clear();
    m_gpuEligible = 0;
    m_gpuCulling = false;
    m_rigged.clear();
    m_moved.clear();
    m_instances.clear();
    if (m_skinPipeline) vkDestroyPipeline(m_device, m_skinPipeline, nullptr);
    if (m_skinLayout) vkDestroyPipelineLayout(m_device, m_skinLayout, nullptr);
    if (m_skinSetLayout) vkDestroyDescriptorSetLayout(m_device, m_skinSetLayout, nullptr);
    m_skinPipeline = VK_NULL_HANDLE;
    m_skinLayout = VK_NULL_HANDLE;
    m_skinSetLayout = VK_NULL_HANDLE;
    m_models.clear();
    for (const auto& [key, set] : m_surfaceSets) m_app->gpu().releaseBindGroup(rhi::VulkanCommandList::group(set));
    m_surfaceSets.clear();
    m_streamSurfaces.clear();
    m_feedbackBySet.clear();
    if (m_streamListener) m_app->textureStreamer().onReplaced[m_streamListener - 1] = nullptr; // never set on GL
    m_streamListener = 0;
    m_defaultSurface = VK_NULL_HANDLE;
    m_surfaceLayout.reset();
    m_flatNormal.reset();
    m_flatNormalGl.reset();
}

namespace {

constexpr float kKkeTriangleShare = 0.1f; // KKE ray tracing traces about this share of a part's triangles

float linearChannel(float c) { return c <= 0.04045f ? c / 12.92f : std::pow((c + 0.055f) / 1.055f, 2.4f); }

// A mesh part's colour as it mostly looks: the material's colour times its
// texture's dominant colour where the part's UVs fall (a Synty atlas holds
// many colours; this is the one this part uses most).
glm::vec4 partColor(const ModelData& data, const ModelMesh& mesh) {
    glm::vec3 c(1.0f);
    if (mesh.material < data.materials.size()) {
        const ModelMaterial& m = data.materials[mesh.material];
        c = m.baseColor;
        if (!m.albedoTexture.empty()) {
            std::vector<glm::vec2> uvs;
            uvs.reserve(mesh.vertices.size());
            for (const ModelVertex& v : mesh.vertices) uvs.push_back(v.uv);
            const InteriorFill fill = interiorFillFromTexture(m.albedoTexture, uvs);
            if (fill.valid) c *= glm::vec3(linearChannel(fill.dominant.r), linearChannel(fill.dominant.g), linearChannel(fill.dominant.b));
        }
    }
    return glm::vec4(c, 1.0f);
}

} // namespace

const ModelModule::StandIn& ModelModule::rigidFor(ModelId id, RayScene& scene, bool classic) {
    auto& cache = classic ? m_full : m_standIns;
    if (auto it = cache.find(id); it != cache.end()) return it->second;
    StandIn& out = cache[id];
    const auto model = m_models.find(id);
    if (model == m_models.end()) return out;
    const ModelData& data = model->second->data;
    for (const ModelMesh& m : data.meshes) {
        if (m.skinned || m.indices.size() < 3) continue;
        // Classic: every triangle. KKE: about a tenth of them, over the same vertices.
        const std::vector<uint32_t> indices = classic ? m.indices : simplifyIndices(m, kKkeTriangleShare);
        if (indices.size() < 3) continue;
        std::vector<glm::vec3> positions, normals;
        positions.reserve(m.vertices.size());
        normals.reserve(m.vertices.size());
        for (const ModelVertex& v : m.vertices) {
            positions.push_back(v.position);
            normals.push_back(v.normal);
        }
        const uint32_t geometry = scene.addTriangles(positions, indices, &normals);
        out.parts.push_back({ geometry, partColor(data, m), scene.material(geometry, glm::vec4(1.0f)) });
    }
    return out;
}

const Buffer* ModelModule::simplifiedIndices(ModelId id, uint32_t meshIndex, uint32_t& count, const std::vector<uint32_t>** cpu) {
    auto& parts = m_simplified[id];
    const LoadedModel& lm = *m_models.at(id);
    if (parts.empty()) {
        parts.resize(lm.data.meshes.size());
        for (size_t i = 0; i < lm.data.meshes.size(); ++i) {
            const ModelMesh& m = lm.data.meshes[i];
            if (!m.skinned || m.indices.size() < 3) continue;
            const std::vector<uint32_t> idx = simplifyIndices(m, kKkeTriangleShare);
            parts[i].count = static_cast<uint32_t>(idx.size());
            parts[i].cpu = idx; // software rays build their tree from it
            parts[i].buffer = std::make_unique<Buffer>(Buffer::createDeviceLocal(
                m_app->device(), idx.data(), idx.size() * sizeof(uint32_t),
                VK_BUFFER_USAGE_SHADER_DEVICE_ADDRESS_BIT | VK_BUFFER_USAGE_STORAGE_BUFFER_BIT |
                    (m_app->device().rayQuery() ? VK_BUFFER_USAGE_ACCELERATION_STRUCTURE_BUILD_INPUT_READ_ONLY_BIT_KHR : 0)));
        }
    }
    count = meshIndex < parts.size() ? parts[meshIndex].count : 0;
    if (cpu) *cpu = meshIndex < parts.size() ? &parts[meshIndex].cpu : nullptr;
    return meshIndex < parts.size() ? parts[meshIndex].buffer.get() : nullptr;
}

namespace {
constexpr uint32_t kNoRayGeometry = ~0u; // a skinned part with nothing to trace (RayScene ignores it)
} // namespace

void ModelModule::addToRayScene(RayScene& scene, std::vector<RayMaterial>& materials, const RaySceneContext& context) {
    if (scene.id() != m_standInScene || context.classic != m_rayClassic) {
        // A new scene (its geometry was the old one's), or the other kind of ray tracing.
        if (scene.id() == m_standInScene)
            for (const auto& [iid, parts] : m_skinnedRays)
                for (const StandIn::Part& p : parts) scene.remove(p.geometry);
        m_standIns.clear();
        m_full.clear();
        m_skinnedRays.clear();
        m_standInScene = scene.id();
        m_rayClassic = context.classic;
    }
    // Instances gone since last frame: their skinned geometry goes too.
    for (auto it = m_skinnedRays.begin(); it != m_skinnedRays.end();) {
        if (m_instances.count(it->first)) {
            ++it;
            continue;
        }
        for (const StandIn::Part& p : it->second) scene.remove(p.geometry); // (a part never made: no such geometry, nothing done)
        it = m_skinnedRays.erase(it);
    }
    std::unordered_set<InstanceId> refitted;
    uint32_t shown = 0, rigidParts = 0, skinnedParts = 0;
    for (auto& [iid, inst] : m_instances) {
        if (!inst.visible) continue;
        // A carried lamp's own body (setPointShadowCaster false) is left out of the rays too, or the
        // torch would shade its own flame in the ray-traced lamp shadows (Light::rayShadows).
        if (!m_noPointShadow.empty() && std::find(m_noPointShadow.begin(), m_noPointShadow.end(), iid) != m_noPointShadow.end()) continue;
        ++shown;
        for (const StandIn::Part& part : rigidFor(inst.model, scene, context.classic).parts) {
            RayMaterial m = part.material;
            m.color = part.color * glm::vec4(inst.tint, 1.0f);
            materials.push_back(m);
            scene.add(part.geometry, inst.transform, static_cast<uint32_t>(materials.size() - 1));
            ++rigidParts;
        }
        // Skinned parts: their skinned vertices this frame (model space), refitted; KKE over a simplified index list.
        // A shared-pose follower is its leader's geometry, refitted once however many follow it.
        if (inst.skinned.empty()) continue;
        const InstanceId source = inst.leader ? inst.leader : iid;
        Instance& posed = inst.leader ? m_instances.at(inst.leader) : inst;
        const bool refit = refitted.insert(source).second;
        std::vector<StandIn::Part>& parts = m_skinnedRays[source];
        const LoadedModel& lm = *m_models.at(inst.model);
        size_t si = 0;
        for (const GpuMesh& gm : lm.meshes) {
            if (!gm.skinned) continue;
            if (si >= posed.skinned.size()) break;
            SkinnedBuffers& sb = posed.skinned[si];
            rhi::Buffer& vb = *sb.vertices[context.frame % Renderer::kMaxFramesInFlight];
            const uint32_t vertexCount = static_cast<uint32_t>(lm.data.meshes[gm.meshIndex].vertices.size());
            uint32_t indexCount = sb.indexCount;
            VkDeviceAddress indices = 0;
            const ModelMesh& mesh = lm.data.meshes[gm.meshIndex];
            const std::vector<uint32_t>* cpuIndices = &mesh.indices;
            if (context.classic) {
                if (sb.indices) indices = rhi::VulkanBuffer::deviceAddress(*sb.indices);
            } else if (const Buffer* simple = simplifiedIndices(inst.model, gm.meshIndex, indexCount, &cpuIndices)) {
                indices = simple->deviceAddress();
            }
            // One entry per skinned part, in order; a part with nothing to trace keeps an empty one (made once,
            // not again every frame).
            if (parts.size() <= si) parts.resize(si + 1, StandIn::Part{ kNoRayGeometry, glm::vec4(1.0f) });
            if (!indices || indexCount < 3) {
                ++si;
                continue;
            }
            const VkDeviceAddress vbAddress = rhi::VulkanBuffer::deviceAddress(vb);
            if (parts[si].geometry == kNoRayGeometry) {
                // Software rays build the part's tree from the bind pose on the CPU (nothing waits for the GPU);
                // the refits follow the pose.
                std::vector<glm::vec3> bind;
                const bool cpu = scene.software() && cpuIndices && cpuIndices->size() == indexCount;
                if (cpu) {
                    bind.reserve(mesh.vertices.size());
                    for (const ModelVertex& mv : mesh.vertices) bind.push_back(mv.position);
                }
                parts[si] = { scene.addDynamic(vbAddress, sizeof(Vertex), vertexCount, indices, indexCount, cpu ? &bind : nullptr,
                                               cpu ? cpuIndices : nullptr),
                              partColor(lm.data, mesh) };
            }
            if (refit) scene.refit(context.cmd, parts[si].geometry, vbAddress);
            // The hit reads the skinned vertex (kke::Vertex: normal at byte 24; its colour slot isn't a colour here).
            RayMaterial m;
            m.color = parts[si].color * glm::vec4(inst.tint, 1.0f);
            m.vertices = vbAddress;
            m.indices = indices;
            m.stride = sizeof(Vertex);
            m.normalOffset = offsetof(Vertex, normal);
            materials.push_back(m);
            scene.add(parts[si].geometry, inst.transform, static_cast<uint32_t>(materials.size() - 1));
            ++skinnedParts;
            ++si;
        }
    }
    // What the walk did, for a capture (KKE_PROFILE): the instances shown and the parts each kind added.
    Profiler& profiler = Profiler::get();
    static const uint32_t shownId = profiler.intern("rays: model instances"), rigidId = profiler.intern("rays: rigid parts"),
                          skinnedId = profiler.intern("rays: skinned parts");
    profiler.counter(shownId, shown);
    profiler.counter(rigidId, rigidParts);
    profiler.counter(skinnedId, skinnedParts);
}

} // namespace kke
