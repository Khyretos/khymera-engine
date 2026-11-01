#include "kke/TerrainLook.h"

#include "kke/Application.h"
#include "kke/GlFrame.h"
#include "kke/Log.h"
#include "kke/Module.h"
#include "kke/Pipeline.h"
#include "kke/SphereImpostors.h"
#include "kke/Texture.h"
#include "kke/rhi/VulkanDevice.h"

#include <glm/glm.hpp>

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdio>

namespace kke {

namespace {

// Mirrors terrain.frag's TerrainPush.
struct TerrainPush {
    glm::vec4 area;
    glm::vec4 scale;
    glm::vec4 tint[Terrain::kLayers];
    glm::vec4 options;
};
static_assert(sizeof(TerrainPush) == 112, "terrain.frag's push block");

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
}

TerrainLook::~TerrainLook() {
    // A frame in flight may still sample these: let the frame drop them once it is done.
    if (m_group) {
        rhi::Device* gpu = &m_app.gpu();
        const rhi::BindGroup group{ m_group };
        m_app.retire(std::shared_ptr<void>(new int(0), [gpu, group](void* p) {
            gpu->releaseBindGroup(group);
            delete static_cast<int*>(p);
        }));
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
        std::shared_ptr<Texture> t = linearData ? std::make_shared<Texture>(m_app.device(), rgba, width, height, Texture::LinearData{})
                                                : std::make_shared<Texture>(m_app.device(), rgba, width, height);
        out.ref = rhi::VulkanGpuDevice::texture(*t);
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
    bool changed = false;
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
    }
    // The control map: whole when the terrain is new, else the rectangles painted or sculpted.
    const int n = t.samples();
    if (n != m_controlSamples) {
        m_controlSamples = n;
        m_controlAll = true;
    }
    const bool due = m_controlAll || (!m_controlDirty.empty() && m_sinceControl >= controlInterval);
    if (due) {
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
    m_set = rhi::VulkanGpuDevice::set(group);
}

void TerrainLook::draw(const RenderContext& ctx, DynamicMeshRenderer& mesh, const Terrain& t) {
    if (!ready()) return;
    TerrainPush pc{};
    const glm::vec3 c = t.corner();
    pc.area = glm::vec4(c.x, c.z, t.size(), float(t.samples()));
    for (int i = 0; i < Terrain::kLayers; ++i) {
        const TerrainLayer& l = t.layers[size_t(i)];
        pc.scale[i] = std::max(0.05f, l.scale);
        pc.tint[i] = glm::vec4(glm::max(l.tint, glm::vec3(0.0f)), std::clamp(l.roughness, 0.03f, 1.0f));
    }
    pc.options = glm::vec4(std::max(0.0f, heightBlend), triplanar ? 1.0f : 0.0f, std::clamp(detiling, 0.0f, 1.0f), 0.0f);
    mesh.drawWith(ctx, *m_pipeline, m_set, &pc, sizeof(pc), rhi::kFragment);
}

} // namespace kke
