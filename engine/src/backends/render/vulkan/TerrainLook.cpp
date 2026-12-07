// Credit: see VirtualTexture.h.
#include "../../../TerrainLook.h"
#include "VirtualTexture.h"

#include "khy/Application.h"
#include "khy/GlFrame.h"
#include "khy/Log.h"
#include "khy/Module.h"
#include "khy/Pipeline.h"
#include "khy/SphereImpostors.h"
#include "khy/Texture.h"

#include <glm/glm.hpp>

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <memory>

namespace khy {

namespace {

// Gives a bind group back to the device when the last frame that may use it
// is done: handed to Application::retire, which drops it then.
struct BindGroupRelease {
    BindGroupRelease(rhi::Device* device, rhi::BindGroup bindGroup) : gpu(device), group(bindGroup) {}
    BindGroupRelease(const BindGroupRelease&) = delete;
    BindGroupRelease& operator=(const BindGroupRelease&) = delete;
    ~BindGroupRelease() { gpu->releaseBindGroup(group); }
    rhi::Device* gpu;
    rhi::BindGroup group;
};

// Mirrors terrain.frag's TerrainPush.
struct TerrainPush {
    glm::vec4 area;
    glm::vec4 scale;
    glm::vec4 tint[Terrain::kLayers];
    glm::vec4 options;
};
static_assert(sizeof(TerrainPush) == 112, "terrain.frag's push block");

// Mirrors terrain_vt.frag's TerrainVtPush: TerrainPush and the virtual texture's numbers.
struct TerrainVtPush {
    TerrainPush look;
    glm::vec4 vt; // pages per side at mip 0, the last mip, mip bias, frame number
};
static_assert(sizeof(TerrainVtPush) == 128, "terrain_vt.frag's push block");

// A pattern kind from a layer's name, else by its place (grass, rock, dirt, snow).
std::string patternKind(const TerrainLayer& l, int index) {
    static const char* kinds[] = { "grass", "rock", "dirt", "sand", "snow" };
    std::string name = l.name;
    for (char& c : name) c = char(std::tolower(static_cast<unsigned char>(c)));
    for (const char* k : kinds)
        if (name.find(k) != std::string::npos) return k;
    static const char* byIndex[Terrain::kLayers] = { "grass", "rock", "dirt", "snow" };
    return byIndex[index];
}

} // namespace

TerrainLook::TerrainLook(Application& app) : m_app(app) {
    // Set 2: the control map and the four layers.
    rhi::BindingLayout bindings[1 + Terrain::kLayers];
    for (uint32_t i = 0; i < 1 + Terrain::kLayers; ++i) bindings[i] = { i, rhi::BindingType::Texture, rhi::kFragment };
    m_layout = app.gpu().createBindGroupLayout(bindings);
    PipelineConfig config;
    config.cullMode = rhi::CullMode::None; // the skirts face out either way
    config.pushConstantRange = { rhi::kFragment, 0, sizeof(TerrainPush) };
    config.bindGroupLayouts = { &app.lightingLayout(), &app.shadowMapLayout(), m_layout.get() };
    m_pipeline = std::make_unique<Pipeline>(app.gpu(), app.scenePass(), "shaders/terrain.vert.spv", tierShader(app.glTier(), "shaders/terrain.frag.spv"), config);
    // Voxel worlds that share the terrain's layers (163 P2): the same set and push, weights from the mesh.
    try {
        m_voxelPipeline = std::make_unique<Pipeline>(app.gpu(), app.scenePass(), "shaders/terrain.vert.spv", tierShader(app.glTier(), "shaders/voxel_ground.frag.spv"), config);
    } catch (const std::exception& e) {
        log::get("terrain")->warn("voxel ground with the terrain's layers is off ({}): voxel materials show their colours", e.what());
    }

    // Virtual texturing (ENG-F09): set 2 is the live set plus page table, atlas and feedback;
    // the bake's set 0 is the layers plus the heights and the pages to make.
    if (VirtualTexture::supported(app)) {
        try {
            rhi::BindingLayout vtBindings[8];
            for (uint32_t i = 0; i < 7; ++i) vtBindings[i] = { i, rhi::BindingType::Texture, rhi::kFragment };
            vtBindings[7] = { 7, rhi::BindingType::StorageBuffer, rhi::kFragment };
            m_vtLayout = app.gpu().createBindGroupLayout(vtBindings);
            PipelineConfig vtConfig = config;
            vtConfig.pushConstantRange = { rhi::kFragment, 0, sizeof(TerrainVtPush) };
            vtConfig.bindGroupLayouts = { &app.lightingLayout(), &app.shadowMapLayout(), m_vtLayout.get() };
            m_vtPipeline = std::make_unique<Pipeline>(app.gpu(), app.scenePass(), "shaders/terrain.vert.spv", "shaders/terrain_vt.frag.spv", vtConfig);
            rhi::BindingLayout bakeBindings[7];
            for (uint32_t i = 0; i < 5; ++i) bakeBindings[i] = { i, rhi::BindingType::Texture, rhi::kFragment };
            bakeBindings[5] = { 5, rhi::BindingType::StorageBuffer, rhi::kFragment };
            bakeBindings[6] = { 6, rhi::BindingType::StorageBuffer, rhi::kVertex };
            m_bakeLayout = app.gpu().createBindGroupLayout(bakeBindings);
            app.addFrameCompute(this, [this](const ComputeContext& ctx) {
                if (m_vt) m_vt->frame(*ctx.list);
            });
        } catch (const std::exception& e) {
            log::get("terrain")->warn("virtual texturing unavailable ({}); the layers blend live", e.what());
            m_vtPipeline.reset();
            m_vtLayout.reset();
            m_bakeLayout.reset();
        }
    }
}

void TerrainLook::retireGroup(uint64_t& group) {
    if (!group) return;
    rhi::Device* gpu = &m_app.gpu();
    const rhi::BindGroup old{ group };
    m_app.retire(std::shared_ptr<void>(new int(0), [gpu, old](void* p) {
        gpu->releaseBindGroup(old);
        delete static_cast<int*>(p);
    }));
    group = 0;
}

TerrainLook::~TerrainLook() {
    // A frame in flight may still sample these: let the frame drop them once it is done.
    if (m_bakeLayout) m_app.removeFrameCompute(this);
    retireGroup(m_vtGroup);
    retireGroup(m_bakeGroup);
    if (m_vt) m_app.retire(std::move(m_vt));
    if (m_vtPipeline) m_app.retire(std::move(m_vtPipeline));
    if (m_bakePipeline) m_app.retire(std::move(m_bakePipeline));
    if (m_heights) m_app.retire(std::shared_ptr<void>(m_heights));
    if (m_jobs) m_app.retire(std::shared_ptr<void>(m_jobs));
    if (m_group) {
        rhi::Device* gpu = &m_app.gpu();
        const rhi::BindGroup group{ m_group };
        // Released when the frames that may still use it are done.
        m_app.retire(std::make_shared<BindGroupRelease>(gpu, group));
    }
    if (m_controlTexture.keep) m_app.retire(std::move(m_controlTexture.keep));
    for (Made& t : m_patterns)
        if (t.keep) m_app.retire(std::move(t.keep));
    if (m_pipeline) m_app.retire(std::move(m_pipeline));
}

TerrainLook::Made TerrainLook::make(const uint8_t* rgba, uint32_t width, uint32_t height, bool linearData) {
    Made out;
    if (m_app.glTier()) {
        std::shared_ptr<rhi::Texture> t = makeDeviceTexture(m_app.gpu(), rgba, width, height, !linearData);
        out.ref = t->ref();
        out.keep = std::move(t);
    } else {
        std::shared_ptr<Texture> t = linearData ? std::make_shared<Texture>(m_app.gpu(), rgba, width, height, Texture::LinearData{})
                                                : std::make_shared<Texture>(m_app.gpu(), rgba, width, height);
        out.ref = t->ref();
        out.keep = std::move(t);
    }
    return out;
}

void TerrainLook::markControl(const Terrain::Rect& r) {
    if (r.empty()) return;
    m_controlDirty.add(r);
}

void TerrainLook::markAll() {
    m_controlAll = true;
    m_keys = {};
}

void TerrainLook::sync(const Terrain& t, float dt) {
    m_sinceControl += dt;
    bool changed = false, layersChanged = false;
    Terrain::Rect controlTouched;
    bool controlAll = false;
    // Layers whose look changed.
    for (int i = 0; i < Terrain::kLayers; ++i) {
        const TerrainLayer& l = t.layers[size_t(i)];
        char colour[64];
        std::snprintf(colour, sizeof(colour), "%.4f %.4f %.4f", double(l.color.r), double(l.color.g), double(l.color.b));
        const std::string kind = patternKind(l, i);
        const std::string key = l.texture + "\n" + kind + "\n" + colour;
        if (key == m_keys[size_t(i)]) continue;
        m_keys[size_t(i)] = key;
        rhi::TextureRef image{};
        if (!l.texture.empty()) {
            const std::string path = resolve ? resolve(l.texture) : l.texture;
            if (!path.empty()) image = m_app.materialTexture(path, false);
            if (!image.view) log::get("terrain")->warn("layer {} ('{}'): image '{}' not found, showing a {} pattern", i + 1, l.name, l.texture, kind);
        }
        if (m_patterns[size_t(i)].keep) m_app.retire(std::move(m_patterns[size_t(i)].keep));
        m_patterns[size_t(i)] = {};
        m_layerReady[size_t(i)] = true;
        if (image.view) {
            m_layerTextures[size_t(i)] = image;
            m_sources[size_t(i)] = l.texture;
        } else {
            const std::vector<uint8_t> px = terrainGroundPattern(kind, l.color, 256, uint32_t(i + 1));
            m_patterns[size_t(i)] = make(px.data(), 256u, 256u, false);
            m_layerTextures[size_t(i)] = m_patterns[size_t(i)].ref;
            m_sources[size_t(i)] = "pattern:" + kind;
        }
        changed = true;
        layersChanged = true;
    }
    // The control map: whole when the terrain is new, else the rectangles painted or sculpted.
    const int n = t.samples();
    if (n != m_controlSamples) {
        m_controlSamples = n;
        m_controlAll = true;
    }
    const bool due = m_controlAll || (!m_controlDirty.empty() && m_sinceControl >= controlInterval);
    if (due) {
        controlTouched = m_controlDirty;
        controlAll = m_controlAll || m_control.size() != size_t(n) * size_t(n) * 4;
        if (m_controlAll || m_control.size() != size_t(n) * size_t(n) * 4) {
            m_control = t.controlMap();
        } else {
            for (int z = std::max(0, m_controlDirty.z0); z <= std::min(n - 1, m_controlDirty.z1); ++z)
                for (int x = std::max(0, m_controlDirty.x0); x <= std::min(n - 1, m_controlDirty.x1); ++x) {
                    const std::array<float, Terrain::kLayers> w = t.shownWeights(x, z);
                    uint8_t* p = &m_control[(size_t(z) * size_t(n) + size_t(x)) * 4];
                    for (int i = 0; i < Terrain::kLayers; ++i) p[i] = uint8_t(std::lround(std::clamp(w[size_t(i)], 0.0f, 1.0f) * 255.0f));
                }
        }
        if (m_controlTexture.keep) m_app.retire(std::move(m_controlTexture.keep));
        m_controlTexture = make(m_control.data(), uint32_t(n), uint32_t(n), true);
        m_controlAll = false;
        m_controlDirty = {};
        m_sinceControl = 0.0f;
        ++m_controlUploads;
        changed = true;
    }
    if (changed) rebuildSet();
    syncVirtual(t, layersChanged, controlTouched, controlAll);
}

VirtualTextureStats TerrainLook::virtualStats() const { return m_vt ? m_vt->stats() : VirtualTextureStats{}; }
VirtualTextureOptions TerrainLook::virtualOptionsInUse() const { return m_vt ? m_vt->options() : VirtualTextureOptions{}; }
bool TerrainLook::drawsVirtual() const { return m_vt && m_vt->ready() && m_vtSet && m_bakeSet; }

void TerrainLook::syncVirtual(const Terrain& t, bool layersChanged, const Terrain::Rect& controlTouched, bool controlAll) {
    const VirtualTextureQuality& q = m_app.virtualTextureQuality();
    // KHY_VIRTUAL_TEXTURE=1 turns it on whatever the game says (to compare a game both ways).
    static const bool forced = [] {
        const char* env = std::getenv("KHY_VIRTUAL_TEXTURE");
        return env && std::strcmp(env, "1") == 0;
    }();
    const bool want = (virtualTexture || forced) && q.enabled && m_vtPipeline && ready();
    const uint32_t pages = vt::pagesFor(t.size(), std::clamp(texelsPerMetre, 1.0f, 4096.0f));
    const size_t cacheBytes = size_t(std::clamp(q.cacheMb, 8, 1024)) << 20;
    if (!want || (m_vt && (m_vt->layout().pages != pages || m_vtCacheBytes != cacheBytes || !(m_vtOptions == virtualOptions)))) {
        // Off, or a new size: the live blend until a new one is made.
        retireGroup(m_vtGroup);
        retireGroup(m_bakeGroup);
        m_vtSet = m_bakeSet = {};
        if (m_vt) m_app.retire(std::move(m_vt));
        if (m_bakePipeline) m_app.retire(std::move(m_bakePipeline));
        m_vtKey.clear();
        if (!want) return;
    }
    bool fresh = false;
    if (!m_vt) {
        try {
            auto made = std::make_unique<VirtualTexture>(m_app, pages, cacheBytes, true, virtualOptions);
            PipelineConfig bc;
            bc.useVertexInput = false;
            bc.depthTestEnable = false;
            bc.depthWriteEnable = false;
            bc.cullMode = rhi::CullMode::None;
            bc.pushConstantRange = { rhi::kVertex | rhi::kFragment, 0, sizeof(BakePushData) };
            bc.bindGroupLayouts = { m_bakeLayout.get() };
            m_bakePipeline = std::make_unique<Pipeline>(m_app.gpu(), made->pass(), "shaders/terrain_vt_bake.vert.spv",
                                                         "shaders/terrain_vt_bake.frag.spv", bc);
            m_vt = std::move(made);
        } catch (const std::exception& e) {
            log::get("terrain")->warn("no virtual texture for the terrain ({}); the layers blend live", e.what());
            virtualTexture = false;
            return;
        }
        m_vt->bake = [this](rhi::CommandList& list, std::span<const vt::BakeJob> jobs) { bakePages(list, jobs); };
        m_vtCacheBytes = cacheBytes;
        m_vtOptions = virtualOptions;
        if (!m_jobs)
            m_jobs = std::shared_ptr<rhi::Buffer>(
                m_app.gpu().createBuffer({ uint64_t(kMaxJobs) * Renderer::kMaxFramesInFlight * sizeof(vt::BakeJob), rhi::kStorageBuffer, rhi::Memory::Upload }));
        fresh = true;
    }
    m_vt->bakesPerFrame = std::clamp(bakesPerFrame, 1u, kMaxJobs - 1);

    // The heights, when they changed and the control map follows (sculpting marks both).
    bool rebind = fresh || layersChanged;
    const int n = t.samples();
    if (t.version() != m_heightsVersion && (fresh || controlAll || !controlTouched.empty() || !m_heights)) {
        if (m_heights) m_app.retire(std::shared_ptr<void>(std::move(m_heights)));
        m_heights = std::shared_ptr<rhi::Buffer>(
            m_app.gpu().createBuffer({ uint64_t(n) * uint64_t(n) * sizeof(float), rhi::kStorageBuffer, rhi::Memory::Upload }, t.heights().data()));
        m_heightsVersion = t.version();
        rebind = true;
    }

    // The look the pages are made with: the push block and the layers' sources.
    const glm::vec3 c = t.corner();
    m_bakePush.area = glm::vec4(c.x, c.z, t.size(), float(n));
    for (int i = 0; i < Terrain::kLayers; ++i) {
        const TerrainLayer& l = t.layers[size_t(i)];
        m_bakePush.scale[i] = std::max(0.05f, l.scale);
        m_bakePush.tint[i] = glm::vec4(glm::max(l.tint, glm::vec3(0.0f)), std::clamp(l.roughness, 0.03f, 1.0f));
    }
    m_bakePush.options = glm::vec4(std::max(0.0f, heightBlend), triplanar ? 1.0f : 0.0f, std::clamp(detiling, 0.0f, 1.0f), 0.0f);
    m_bakePush.bake = glm::vec4(0.0f, c.y, float(m_vt->bakeTargetSize()), 0.0f);
    std::string key(reinterpret_cast<const char*>(&m_bakePush), sizeof(glm::vec4) * (2 + Terrain::kLayers + 1));
    for (const std::string& k : m_keys) key += "\n" + k;
    const bool lookChanged = key != m_vtKey;
    m_vtKey = key;

    if (!fresh) {
        if (lookChanged || layersChanged || controlAll) {
            m_vt->invalidateAll();
        } else if (!controlTouched.empty()) {
            // A sample's change reaches one sample further (normals, the blend between samples).
            const float last = float(std::max(1, n - 1));
            m_vt->invalidate(glm::vec2(float(controlTouched.x0 - 1), float(controlTouched.z0 - 1)) / last,
                             glm::vec2(float(controlTouched.x1 + 1), float(controlTouched.z1 + 1)) / last);
        }
    }
    if (rebind || controlAll || !controlTouched.empty()) rebuildVirtualSets();
}

void TerrainLook::rebuildVirtualSets() {
    if (!m_vt || !m_controlTexture.keep || !m_heights || !m_jobs) return;
    for (bool ready : m_layerReady)
        if (!ready) return;
    rhi::Device& gpu = m_app.gpu();
    const rhi::BindGroup vtGroup = gpu.createBindGroup(*m_vtLayout);
    const rhi::BindGroup bakeGroup = gpu.createBindGroup(*m_bakeLayout);
    if (!vtGroup.handle || !bakeGroup.handle) {
        log::get("terrain")->warn("no room for the terrain's virtual texture sets; keeping the last ones");
        if (vtGroup.handle) gpu.releaseBindGroup(vtGroup);
        if (bakeGroup.handle) gpu.releaseBindGroup(bakeGroup);
        return;
    }
    const rhi::TextureRef table = m_vt->table();
    const rhi::TextureRef atlas = m_vt->atlas();
    rhi::BindingWrite writes[8];
    writes[0] = { .binding = 0, .texture = m_controlTexture.ref };
    for (uint32_t i = 0; i < uint32_t(Terrain::kLayers); ++i) writes[i + 1] = { .binding = i + 1, .texture = m_layerTextures[i] };
    writes[5] = { .binding = 5, .texture = table };
    writes[6] = { .binding = 6, .texture = atlas };
    writes[7] = { .binding = 7, .buffer = m_vt->feedback() };
    gpu.writeBindGroup(vtGroup, *m_vtLayout, writes);
    writes[5] = { .binding = 5, .buffer = m_heights->ref() };
    writes[6] = { .binding = 6, .buffer = m_jobs->ref() };
    gpu.writeBindGroup(bakeGroup, *m_bakeLayout, std::span<const rhi::BindingWrite>(writes, 7));
    retireGroup(m_vtGroup);
    retireGroup(m_bakeGroup);
    m_vtGroup = vtGroup.handle;
    m_bakeGroup = bakeGroup.handle;
    m_vtSet = vtGroup;
    m_bakeSet = bakeGroup;
}

// Inside the atlas's pass (khy::VirtualTexture::frame): one instance per page.
void TerrainLook::bakePages(rhi::CommandList& list, std::span<const vt::BakeJob> jobs) {
    if (!m_bakeSet || !m_bakePipeline || jobs.empty()) return;
    const uint32_t f = m_app.renderer().currentFrameIndex() % uint32_t(Renderer::kMaxFramesInFlight);
    const size_t count = std::min<size_t>(jobs.size(), kMaxJobs);
    m_jobs->upload(jobs.data(), count * sizeof(vt::BakeJob), uint64_t(f) * kMaxJobs * sizeof(vt::BakeJob));
    BakePushData push = m_bakePush;
    push.bake.x = float(f * kMaxJobs);
    m_bakePipeline->bind(list);
    list.bindGroups(*m_bakePipeline, 0, { &m_bakeSet, 1 });
    list.pushConstants(*m_bakePipeline, rhi::kVertex | rhi::kFragment, 0, sizeof(push), &push);
    list.draw(6, uint32_t(count), 0, 0);
}

void TerrainLook::rebuildSet() {
    if (!m_controlTexture.keep) return;
    for (bool ready : m_layerReady)
        if (!ready) return;
    rhi::Device& gpu = m_app.gpu();
    const rhi::BindGroup group = gpu.createBindGroup(*m_layout);
    if (!group.handle) {
        log::get("terrain")->warn("no room for the terrain's texture set; keeping the last one");
        return;
    }
    rhi::BindingWrite writes[1 + Terrain::kLayers];
    writes[0] = { .binding = 0, .texture = m_controlTexture.ref };
    for (uint32_t i = 0; i < uint32_t(Terrain::kLayers); ++i) writes[i + 1] = { .binding = i + 1, .texture = m_layerTextures[i] };
    gpu.writeBindGroup(group, *m_layout, writes);
    if (m_group) {
        rhi::Device* g = &gpu;
        const rhi::BindGroup old{ m_group };
        m_app.retire(std::shared_ptr<void>(new int(0), [g, old](void* p) {
            g->releaseBindGroup(old);
            delete static_cast<int*>(p);
        }));
    }
    m_group = group.handle;
    m_set = group;
}

namespace {
TerrainPush lookPush(const Terrain& t, float heightBlend, bool triplanar, float detiling) {
    TerrainPush pc{};
    const glm::vec3 c = t.corner();
    pc.area = glm::vec4(c.x, c.z, t.size(), float(t.samples()));
    for (int i = 0; i < Terrain::kLayers; ++i) {
        const TerrainLayer& l = t.layers[size_t(i)];
        pc.scale[i] = std::max(0.05f, l.scale);
        pc.tint[i] = glm::vec4(glm::max(l.tint, glm::vec3(0.0f)), std::clamp(l.roughness, 0.03f, 1.0f));
    }
    pc.options = glm::vec4(std::max(0.0f, heightBlend), triplanar ? 1.0f : 0.0f, std::clamp(detiling, 0.0f, 1.0f), 0.0f);
    return pc;
}
} // namespace

bool TerrainLook::drawVoxels(const RenderContext& ctx, DynamicMeshRenderer& mesh, const Terrain& t) {
    if (!ready() || !m_voxelPipeline) return false;
    TerrainPush pc = lookPush(t, heightBlend, true, detiling); // caves have walls and roofs: always from the sides too
    mesh.drawWith(ctx, *m_voxelPipeline, m_set, &pc, sizeof(pc), rhi::kFragment);
    return true;
}

void TerrainLook::draw(const RenderContext& ctx, DynamicMeshRenderer& mesh, const Terrain& t) {
    if (!ready()) return;
    TerrainPush pc = lookPush(t, heightBlend, triplanar, detiling);
    if (drawsVirtual()) {
        TerrainVtPush vp{ pc, {} };
        vp.look.options.w = std::clamp(liveSteepness, 0.0f, 1.0f);
        vp.vt = glm::vec4(float(m_vt->layout().pages), float(m_vt->layout().mips() - 1), m_vt->mipBias(), m_vt->shaderFlags());
        mesh.drawWith(ctx, *m_vtPipeline, m_vtSet, &vp, sizeof(vp), rhi::kFragment);
        return;
    }
    mesh.drawWith(ctx, *m_pipeline, m_set, &pc, sizeof(pc), rhi::kFragment);
}

} // namespace khy
