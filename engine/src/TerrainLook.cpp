#include "kke/TerrainLook.h"

#include "kke/Application.h"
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
    config.descriptorSetLayouts = { app.lightingBuffer().descriptorSetLayout(), app.shadowMapSetLayout(), rhi::VulkanBindGroupLayout::vk(*m_layout) };
    m_pipeline = std::make_unique<Pipeline>(app.device(), app.renderer().renderPass(), "shaders/terrain.vert.spv", "shaders/terrain.frag.spv", config);
}

TerrainLook::~TerrainLook() {
    // A frame in flight may still sample these: let the renderer drop them once it is done.
    Renderer& r = m_app.renderer();
    if (m_group) {
        rhi::Device* gpu = &m_app.gpu();
        const rhi::BindGroup group{ m_group };
        r.retire(std::shared_ptr<void>(new int(0), [gpu, group](void* p) {
            gpu->releaseBindGroup(group);
            delete static_cast<int*>(p);
        }));
    }
    if (m_controlTexture) r.retire(std::shared_ptr<void>(m_controlTexture));
    for (std::shared_ptr<Texture>& t : m_patterns)
        if (t) r.retire(std::shared_ptr<void>(t));
    if (m_pipeline) r.retire(std::move(m_pipeline));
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
        const Texture* image = nullptr;
        if (!l.texture.empty()) {
            const std::string path = resolve ? resolve(l.texture) : l.texture;
            if (!path.empty()) image = m_app.cachedTexture(path);
            if (!image) log::get("terrain")->warn("layer {} ('{}'): image '{}' not found, showing a {} pattern", i + 1, l.name, l.texture, kind);
        }
        if (m_patterns[size_t(i)]) m_app.renderer().retire(std::shared_ptr<void>(std::move(m_patterns[size_t(i)])));
        if (image) {
            m_layerTextures[size_t(i)] = image;
            m_sources[size_t(i)] = l.texture;
        } else {
            const std::vector<uint8_t> px = terrainGroundPattern(kind, l.color, 256, uint32_t(i + 1));
            m_patterns[size_t(i)] = std::make_shared<Texture>(m_app.device(), px.data(), 256u, 256u);
            m_layerTextures[size_t(i)] = m_patterns[size_t(i)].get();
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
        if (m_controlTexture) m_app.renderer().retire(std::shared_ptr<void>(std::move(m_controlTexture)));
        m_controlTexture = std::make_shared<Texture>(m_app.device(), m_control.data(), uint32_t(n), uint32_t(n), Texture::LinearData{});
        m_controlAll = false;
        m_controlDirty = {};
        m_sinceControl = 0.0f;
        ++m_controlUploads;
        changed = true;
    }
    if (changed) rebuildSet();
}

void TerrainLook::rebuildSet() {
    if (!m_controlTexture) return;
    for (const Texture* l : m_layerTextures)
        if (!l) return;
    rhi::Device& gpu = m_app.gpu();
    const rhi::BindGroup group = gpu.createBindGroup(*m_layout);
    if (!group.handle) {
        log::get("terrain")->warn("no room for the terrain's texture set; keeping the last one");
        return;
    }
    rhi::BindingWrite writes[1 + Terrain::kLayers];
    writes[0] = { .binding = 0, .texture = rhi::VulkanGpuDevice::texture(*m_controlTexture) };
    for (uint32_t i = 0; i < uint32_t(Terrain::kLayers); ++i) writes[i + 1] = { .binding = i + 1, .texture = rhi::VulkanGpuDevice::texture(*m_layerTextures[i]) };
    gpu.writeBindGroup(group, *m_layout, writes);
    if (m_group) {
        rhi::Device* g = &gpu;
        const rhi::BindGroup old{ m_group };
        m_app.renderer().retire(std::shared_ptr<void>(new int(0), [g, old](void* p) {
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
