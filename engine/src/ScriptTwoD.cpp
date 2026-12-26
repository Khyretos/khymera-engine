#include "khy/ScriptTwoD.h"
#include "AssetImage.h"
#include "khy/Isolation.h"
#include "khy/Index.h"
#include "khy/LuaAux.h"

#include "khy/Application.h"
#include "khy/AsepriteFile.h"
#include "khy/Hash.h"
#include "khy/LdtkMap.h"
#include "khy/Log.h"
#include "khy/Module.h"
#include "khy/Pipeline.h"
#include "khy/ScriptVM.h"
#include "khy/TiledMap.h"
#include "khy/Texture.h"
#include "khy/rhi/GlDevice.h"
#include "khy/GlFrame.h"
#include "khy/Gui.h"
#include <glm/gtc/packing.hpp>
#include <stb_image.h>

#include <glm/gtc/matrix_transform.hpp>
#include <lua.h>

#include <stdexcept>
#include <nlohmann/json.hpp>

#include <algorithm>
#include <array>
#include <cctype>
#include <cmath>
#include <fstream>
#include <functional>
#include <iterator>
#include <map>
#include <optional>
#include <system_error>
#include <utility>

namespace khy {

namespace {

struct SpriteVertex {
    glm::vec2 pos;
    glm::vec2 uv;
    glm::vec4 color;
    glm::vec4 axes;  // the texture's right (xy) and up (zw) in the world: normal maps turn and flip with the sprite
    float mode = 0;  // 0 unlit, 1 lit, 2 lit with a normal map
};
static_assert(sizeof(SpriteVertex) == 52, "shaders/sprite2d.vert reads 52-byte vertices");

// engine/shaders/sprite2d.frag's light block.
constexpr int kMaxLights2D = 64;
struct LightsGpu {
    glm::vec4 ambient; // w: how many lights
    glm::vec4 lights[kMaxLights2D * 3]; // position, radius, height; colour; shadow map + 1 (0: none), shadow depth
};
constexpr size_t kShadowBytes = sizeof(float) * size_t(kMaxLights2D) * size_t(ShadowMap2D::kBins);

bool plainPath(const std::string& p) {
    if (p.empty() || p.size() > 255 || p.find("..") != std::string::npos || p[0] == '/' || p[0] == '\\' || p.find(':') != std::string::npos) return false;
    return true;
}

glm::vec2 vec2Field(lua_State* L, int t, const char* key, glm::vec2 fallback) {
    const glm::vec3 v = ScriptVM::fieldVec3(L, t, key, glm::vec3(fallback, 0.0f));
    return glm::vec2(v.x, v.y);
}

glm::vec4 colorField(lua_State* L, int t, const char* key, glm::vec4 fallback) {
    lua_getfield(L, t, key);
    if (lua_istable(L, -1)) {
        const int c = lua_gettop(L);
        for (int i = 0; i < 4; ++i) {
            lua_rawgeti(L, c, i + 1);
            if (lua_isnumber(L, -1)) fallback[i] = float(lua_tonumber(L, -1));
            lua_pop(L, 1);
        }
        // Vec(r, g, b) tables use x, y, z.
        static const char* names[3] = { "x", "y", "z" };
        for (int i = 0; i < 3; ++i) {
            lua_getfield(L, c, names[i]);
            if (lua_isnumber(L, -1)) fallback[i] = float(lua_tonumber(L, -1));
            lua_pop(L, 1);
        }
    }
    lua_pop(L, 1);
    return fallback;
}

// A colour picked in an editor (sRGB, as Tiled saves it) as the linear
// light the shader multiplies by; alpha as it is.
glm::vec4 srgbToLinear(const glm::vec4& c) {
    auto f = [](float v) { return v <= 0.04045f ? v / 12.92f : std::pow((v + 0.055f) / 1.055f, 2.4f); };
    return glm::vec4(f(c.r), f(c.g), f(c.b), c.a);
}

} // namespace

// ---- GPU side: one pipeline, one bind group per atlas, a vertex buffer per frame in flight.
// On the GL tier (docs/plans/rhi.md R2) the textures are the device's own
// (their sampling in the texture: nearest for pixel art) and the shadow
// distances an RGBA16F image (sprite2d.gl.frag: no storage buffers there).
struct ScriptTwoD::Gpu {
    static constexpr uint32_t kShadowRowTexels = uint32_t(ShadowMap2D::kBins) / 4;
    Application& app;
    const bool gl;
    std::unique_ptr<rhi::BindGroupLayout> layout, lightLayout;
    std::unique_ptr<Pipeline> pipeline;
    uint64_t pipelinePass = 0; // the rhi::RenderPassRef it was made for
    std::unique_ptr<rhi::Sampler> nearest, linear;
    std::unique_ptr<Texture> white, flatNormal;
    std::unique_ptr<rhi::Texture> glWhite, glFlatNormal;
    rhi::BindGroup whiteGroup{};
    struct AtlasGpu {
        std::unique_ptr<Texture> texture, normal;
        std::unique_ptr<rhi::Texture> glTexture, glNormal;
        rhi::BindGroup group{};
        bool failed = false;
    };
    std::vector<AtlasGpu> atlases;
    // The atlas picture as the editor's panels draw it (gui::texture), or null before it's loaded.
    static const rhi::Texture* picture(const AtlasGpu& a) { return a.texture ? &a.texture->gpu() : a.glTexture.get(); }
    static void forgetPicture(const AtlasGpu& a) {
        if (const rhi::Texture* t = picture(a)) gui::forgetTexture(*t);
    }
    std::array<std::unique_ptr<rhi::Buffer>, Renderer::kMaxFramesInFlight> vertices{};
    std::array<size_t, Renderer::kMaxFramesInFlight> capacity{};
    std::array<std::unique_ptr<rhi::Buffer>, Renderer::kMaxFramesInFlight> lights{}, shadows{};
    std::array<std::unique_ptr<rhi::Texture>, Renderer::kMaxFramesInFlight> shadowImages{};
    std::array<rhi::BindGroup, Renderer::kMaxFramesInFlight> lightGroups{};


    explicit Gpu(Application& a) : app(a), gl(a.glTier()) {
        const rhi::BindingLayout b[2] = { { 0, rhi::BindingType::Texture, rhi::kFragment }, { 1, rhi::BindingType::Texture, rhi::kFragment } };
        layout = app.gpu().createBindGroupLayout({ b, 2 });
        const rhi::BindingLayout lb[2] = { { 0, rhi::BindingType::UniformBuffer, rhi::kFragment },
                                           { 1, gl ? rhi::BindingType::Texture : rhi::BindingType::StorageBuffer, rhi::kFragment } };
        lightLayout = app.gpu().createBindGroupLayout({ lb, 2 });
        for (uint32_t i = 0; i < Renderer::kMaxFramesInFlight; ++i) {
            lights[i] = app.gpu().createBuffer({ sizeof(LightsGpu), rhi::kUniformBuffer, rhi::Memory::Upload });
            const LightsGpu none{};
            lights[i]->upload(&none, sizeof(none));
            lightGroups[i] = app.gpu().createBindGroup(*lightLayout);
            rhi::BindingWrite w[2];
            w[0].binding = 0;
            w[0].buffer = lights[i]->ref();
            w[0].range = sizeof(LightsGpu);
            w[1].binding = 1;
            if (gl) {
                rhi::TextureDesc d{ kShadowRowTexels, uint32_t(kMaxLights2D), 1, rhi::TextureFormat::RGBA16F, rhi::Wrap::Clamp, false, false, true };
                const std::vector<uint16_t> zero(size_t(kShadowRowTexels) * size_t(kMaxLights2D) * 4, 0);
                shadowImages[i] = app.gpu().createTexture(d, zero.data());
                w[1].texture = shadowImages[i]->ref();
            } else {
                shadows[i] = app.gpu().createBuffer({ kShadowBytes, rhi::kStorageBuffer, rhi::Memory::Upload });
                w[1].buffer = shadows[i]->ref();
                w[1].range = kShadowBytes;
            }
            app.gpu().writeBindGroup(lightGroups[i], *lightLayout, { w, 2 });
        }
        const uint8_t px[4] = { 255, 255, 255, 255 };
        const uint8_t flat[4] = { 128, 128, 255, 255 };
        if (gl) {
            glWhite = makeDeviceTexture(app.gpu(), px, 1, 1, true, rhi::Wrap::Clamp, true);
            glFlatNormal = makeDeviceTexture(app.gpu(), flat, 1, 1, false, rhi::Wrap::Clamp, true);
            whiteGroup = group(glWhite->ref(), glFlatNormal->ref());
            return;
        }
        nearest = app.gpu().createSampler({ .nearest = true, .wrap = rhi::Wrap::Clamp }); // the full-size image: pixel art stays crisp
        linear = app.gpu().createSampler({ .nearest = false, .wrap = rhi::Wrap::Clamp });
        white = std::make_unique<Texture>(app.gpu(), px, 1, 1);
        flatNormal = std::make_unique<Texture>(app.gpu(), flat, 1, 1, Texture::LinearData{});
        whiteGroup = group(*white, nullptr, *nearest);
    }
    ~Gpu() {
        if (!gl) app.gpu().waitIdle();
        for (AtlasGpu& a : atlases) {
            forgetPicture(a);
            if (a.group.handle) app.gpu().releaseBindGroup(a.group);
        }
        if (whiteGroup.handle) app.gpu().releaseBindGroup(whiteGroup);
        for (rhi::BindGroup& lg : lightGroups)
            if (lg.handle) app.gpu().releaseBindGroup(lg);
    }
    // An atlas and its normal map, as the device names them.
    rhi::BindGroup group(rhi::TextureRef atlas, rhi::TextureRef normal) {
        rhi::BindGroup g = app.gpu().createBindGroup(*layout);
        rhi::BindingWrite w[2];
        w[0].binding = 0;
        w[0].texture = atlas;
        w[1].binding = 1;
        w[1].texture = normal;
        app.gpu().writeBindGroup(g, *layout, { w, 2 });
        return g;
    }
    // An atlas and its normal map (null: flat), sampled alike.
    rhi::BindGroup group(const Texture& t, const Texture* normal, const rhi::Sampler& sampler) {
        return group(rhi::TextureRef{ t.ref().view, sampler.handle(), false },
                     rhi::TextureRef{ (normal ? *normal : *flatNormal).ref().view, sampler.handle(), false });
    }
    // The shadow distances (floats, kBins per shadowed light) into this frame's image (GL).
    void uploadShadowImage(uint32_t slot, const std::vector<float>& distances) {
        std::vector<uint16_t> half(size_t(kShadowRowTexels) * size_t(kMaxLights2D) * 4, 0);
        const size_t n = std::min(distances.size(), half.size());
        for (size_t i = 0; i < n; ++i) half[i] = static_cast<uint16_t>(glm::packHalf1x16(std::min(distances[i], 65000.0f)));
        static_cast<rhi::GlDevice&>(app.gpu()).updateTexture(*shadowImages[slot], half.data());
    }
    void ensurePipeline(rhi::RenderPassRef pass) {
        if (pipeline && pipelinePass == pass.handle) return;
        PipelineConfig c;
        c.customVertexBindings = { rhi::VertexBinding{ 0, sizeof(SpriteVertex), false } };
        c.customVertexAttributes = { rhi::VertexAttribute{ 0, 0, rhi::VertexFormat::Float2, 0 }, rhi::VertexAttribute{ 1, 0, rhi::VertexFormat::Float2, 8 },
                                     rhi::VertexAttribute{ 2, 0, rhi::VertexFormat::Float4, 16 }, rhi::VertexAttribute{ 3, 0, rhi::VertexFormat::Float4, 32 },
                                     rhi::VertexAttribute{ 4, 0, rhi::VertexFormat::Float, 48 } };
        c.cullMode = rhi::CullMode::None;
        c.depthTestEnable = false;
        c.depthWriteEnable = false;
        c.blendEnable = true;
        c.pushConstantRange = { rhi::kVertex, 0, sizeof(glm::mat4) };
        if (gl) {
            // Over the tone-mapped 8-bit picture: written sRGB-encoded, as on a UNORM target.
            c.bindGroupLayouts = { layout.get(), lightLayout.get() };
            c.fragmentConstants = { 1u };
            pipeline = std::make_unique<Pipeline>(app.gpu(), app.scenePass(), "shaders/sprite2d.vert.spv", tierShader(true, "shaders/sprite2d.frag.spv"), c);
            pipelinePass = pass.handle;
            return;
        }
        c.bindGroupLayouts = { layout.get(), lightLayout.get() };
        c.fragmentConstants = { app.renderer().outputEncodesSrgb() ? 0u : 1u }; // as the UI: a UNORM target gets sRGB written
        pipeline = std::make_unique<Pipeline>(app.gpu(), pass, "shaders/sprite2d.vert.spv", "shaders/sprite2d.frag.spv", c);
        pipelinePass = pass.handle;
    }
};

ScriptTwoD::ScriptTwoD(Application* app) : m_app(app) {}

ScriptTwoD::~ScriptTwoD() = default;

ScriptTwoD::Sprite* ScriptTwoD::sprite(int id) {
    for (Sprite& s : m_sprites)
        if (s.id == id) return &s;
    return nullptr;
}

void ScriptTwoD::addMap(MapLayer&& m) {
    // A saved edit of this layer (the Nth layer this script made) replaces its tiles when the size still fits.
    int index = 0;
    for (const MapLayer& o : m_maps)
        if (o.source == m.source) ++index;
    std::error_code ec;
    const std::filesystem::path file = mapEditsFile();
    if (std::filesystem::is_regular_file(file, ec)) {
        try {
            isolation::ifstream in(file);
            const nlohmann::json j = nlohmann::json::parse(in);
            for (const auto& l : j.value("layers", nlohmann::json::array())) {
                if (l.value("source", "") != std::filesystem::path(m.source).filename().string() || l.value("index", -1) != index) continue;
                if (l.value("width", 0) != m.map.width() || l.value("height", 0) != m.map.height()) continue;
                const auto& t = l.at("tiles");
                if (!t.is_array() || int(t.size()) != m.map.width() * m.map.height()) continue;
                for (int y = 0; y < m.map.height(); ++y)
                    for (int x = 0; x < m.map.width(); ++x) m.map.set(x, y, uint16_t(t[khy::toIndex(y * m.map.width() + x)].get<int>()));
                const std::string solid = l.value("solid", std::string());
                for (size_t i = 0; i < solid.size(); ++i) m.map.setSolid(uint16_t(i + 1), solid[i] == '1');
            }
        } catch (const std::exception& e) {
            log::get("ScriptTwoD")->warn("{}: {}", file.string(), e.what());
        }
    }
    const std::string owner = m.source;
    m_maps.push_back(std::move(m));
    loadSavedShapes(owner); // the shapes drawn for this script's maps (once)
}

ScriptTwoD::TilePicture ScriptTwoD::tilePicture(int mapId, int cell) const {
    TilePicture out;
    for (const MapLayer& m : m_maps) {
        if (m.id != mapId) continue;
        if (m.atlas < 0 || size_t(m.atlas) >= m_atlases.size()) return out;
        out.uv = m_atlases[size_t(m.atlas)].cellUv(cell);
        if (m_gpu && size_t(m.atlas) < m_gpu->atlases.size())
            if (const rhi::Texture* t = Gpu::picture(m_gpu->atlases[size_t(m.atlas)])) out.texture = gui::texture(*t);
        return out;
    }
    return out;
}

const std::vector<uint32_t>& ScriptTwoD::tileColours(int mapId) const {
    static const std::vector<uint32_t> none;
    for (const MapLayer& m : m_maps) {
        if (m.id != mapId) continue;
        if (m.atlas < 0 || size_t(m.atlas) >= m_atlases.size()) return none;
        const Atlas& a = m_atlases[size_t(m.atlas)];
        auto [it, fresh] = m_tileColourCache.try_emplace({ a.name, a.path });
        if (!fresh) return it->second;
        int w = 0, h = 0, n = 0;
        stbi_uc* px = nullptr;
        const stbi_uc* data = nullptr;
        if (a.pixels && a.width > 0 && a.height > 0 && a.pixels->size() == size_t(a.width) * size_t(a.height) * 4) {
            w = a.width;
            h = a.height;
            data = a.pixels->data();
        } else {
            px = loadAssetImage(a.path, &w, &h, &n, 4);
            data = px;
        }
        if (!data) return it->second;
        const int cells = std::max(1, a.columns * a.rows);
        it->second.assign(size_t(cells), 0u);
        for (int c = 0; c < cells; ++c) {
            const glm::vec4 uv = a.cellUv(c);
            const int x0 = std::clamp(int(std::lround(uv.x * float(w))), 0, w), x1 = std::clamp(int(std::lround(uv.z * float(w))), 0, w);
            const int y0 = std::clamp(int(std::lround(uv.y * float(h))), 0, h), y1 = std::clamp(int(std::lround(uv.w * float(h))), 0, h);
            double sum[3] = { 0, 0, 0 }, weight = 0;
            for (int y = y0; y < y1; ++y)
                for (int x = x0; x < x1; ++x) {
                    const stbi_uc* p = data + (size_t(y) * size_t(w) + size_t(x)) * 4;
                    const double al = p[3] / 255.0; // see-through pixels do not darken the colour
                    for (int k = 0; k < 3; ++k) sum[k] += double(p[k]) * al;
                    weight += al;
                }
            if (weight <= 0.0) continue; // an empty cell stays 0: the editor falls back to the number colour
            const auto b = [&](int k) { return uint32_t(std::clamp(sum[k] / weight, 0.0, 255.0)); };
            it->second[size_t(c)] = b(0) | (b(1) << 8) | (b(2) << 16) | (255u << 24);
        }
        if (px) stbi_image_free(px);
        return it->second;
    }
    return none;
}

std::vector<ScriptTwoD::MapInfo> ScriptTwoD::mapInfos() const {
    std::vector<MapInfo> out;
    for (const MapLayer& m : m_maps) {
        MapInfo i;
        i.id = m.id;
        i.source = m.source;
        i.width = m.map.width();
        i.height = m.map.height();
        i.tileSize = m.map.tileSize();
        i.origin = m.map.origin();
        i.collides = m.collides;
        i.visible = m.visible;
        if (m.atlas >= 0 && size_t(m.atlas) < m_atlases.size()) {
            i.atlas = m_atlases[size_t(m.atlas)].name;
            i.columns = m_atlases[size_t(m.atlas)].columns;
            i.rows = m_atlases[size_t(m.atlas)].rows;
        }
        out.push_back(i);
    }
    return out;
}

Tilemap* ScriptTwoD::editableMap(int id) {
    MapLayer* m = layer(id);
    return m ? &m->map : nullptr;
}

std::vector<ScriptTwoD::Mark> ScriptTwoD::marks() const {
    std::vector<Mark> out;
    out.reserve(m_lights.size() + m_sprites.size() + m_occluders.size());
    for (const Light& l : m_lights) out.push_back({ l.id, "light", l.source, l.light.position, l.light.radius, l.home, true });
    for (const Sprite& s : m_sprites) out.push_back({ s.id, "sprite", s.source, s.position, std::max(s.size.x, s.size.y) * 0.5f, s.home, s.body == 0 && s.rigid == 0 });
    for (const Occluder& o : m_occluders) {
        glm::vec2 c(0.0f);
        for (const glm::vec2& p : o.points) c += p;
        if (!o.points.empty()) c /= float(o.points.size());
        out.push_back({ o.id, "occluder", o.source, c, 0.0f, c, false });
    }
    return out;
}

bool ScriptTwoD::makeShapeBody(EditorShape& e) {
    RigidWorld2D::BodyDef b;
    b.kind = RigidWorld2D::Kind::Static;
    b.position = e.mark.position;
    b.id = m_next;
    RigidWorld2D::ShapeDef sh;
    if (e.mark.type == "circle") {
        sh.type = RigidWorld2D::ShapeDef::Type::Circle;
        sh.radius = e.mark.radius;
    } else if (e.mark.type == "polygon") {
        sh.type = RigidWorld2D::ShapeDef::Type::Polygon;
        sh.points = e.mark.points;
    } else {
        sh.type = RigidWorld2D::ShapeDef::Type::Box;
        sh.size = e.mark.size;
    }
    if (!m_rigid.add(b, sh)) return false;
    ++m_next;
    m_rigids.emplace_back(b.id, e.mark.source);
    e.rigid = b.id;
    return true;
}

const std::vector<ScriptTwoD::ShapeMark>& ScriptTwoD::shapes() const {
    m_shapeView.clear();
    for (const EditorShape& e : m_editorShapes) m_shapeView.push_back(e.mark);
    return m_shapeView;
}

int ScriptTwoD::addShape(const ShapeMark& shape) {
    EditorShape e;
    e.mark = shape;
    e.mark.id = m_next;
    e.mark.deleted = false;
    if (!makeShapeBody(e)) return -1;
    m_editorShapes.push_back(std::move(e));
    m_active = true;
    return int(m_editorShapes.size() - 1);
}

bool ScriptTwoD::moveShape(size_t index, const glm::vec2& position) {
    if (index >= m_editorShapes.size()) return false;
    EditorShape& e = m_editorShapes[index];
    if (e.mark.position == position) return false;
    e.mark.position = position;
    if (e.rigid) m_rigid.setTransform(e.rigid, position, 0.0f);
    return true;
}

bool ScriptTwoD::deleteShape(size_t index, bool deleted) {
    if (index >= m_editorShapes.size()) return false;
    EditorShape& e = m_editorShapes[index];
    if (e.mark.deleted == deleted) return false;
    e.mark.deleted = deleted;
    if (deleted && e.rigid) {
        m_rigid.remove(e.rigid);
        m_rigids.erase(std::remove_if(m_rigids.begin(), m_rigids.end(), [&](const auto& r) { return r.first == e.rigid; }), m_rigids.end());
        e.rigid = 0;
    } else if (!deleted) {
        makeShapeBody(e);
    }
    return true;
}

void ScriptTwoD::loadSavedShapes(const std::string& source) {
    if (!m_shapesLoaded.insert(source).second) return;
    std::error_code ec;
    const std::filesystem::path file = mapEditsFile();
    if (!std::filesystem::is_regular_file(file, ec)) return;
    try {
        isolation::ifstream in(file);
        const nlohmann::json j = nlohmann::json::parse(in);
        const std::string name = std::filesystem::path(source).filename().string();
        for (const auto& e : j.value("shapes", nlohmann::json::array())) {
            if (e.value("source", "") != name) continue;
            ShapeMark m;
            m.source = source;
            m.type = e.value("type", "box");
            const auto pos = e.value("pos", std::vector<float>{});
            if (pos.size() == 2) m.position = { pos[0], pos[1] };
            const auto size = e.value("size", std::vector<float>{});
            if (size.size() == 2) m.size = { size[0], size[1] };
            m.radius = e.value("radius", 0.5f);
            const auto pts = e.value("points", std::vector<std::vector<float>>{});
            for (const auto& q : pts)
                if (q.size() == 2) m.points.emplace_back(q[0], q[1]);
            addShape(m);
        }
    } catch (const std::exception& ex) {
        log::get("ScriptTwoD")->warn("{}: {}", file.string(), ex.what());
    }
}

bool ScriptTwoD::moveMark(const std::string& kind, int id, const glm::vec2& position) {
    if (kind == "light") {
        for (Light& l : m_lights)
            if (l.id == id) {
                if (l.light.position == position) return false;
                l.light.position = position;
                l.edited = true;
                return true;
            }
    } else if (kind == "sprite") {
        for (Sprite& sp : m_sprites)
            if (sp.id == id) {
                if ((sp.body || sp.rigid) || sp.position == position) return false;
                sp.position = position;
                sp.edited = true;
                return true;
            }
    }
    return false;
}

bool ScriptTwoD::savedMarkPosition(const std::string& kind, const std::string& source, size_t index, glm::vec2& out) const {
    std::error_code ec;
    const std::filesystem::path file = mapEditsFile();
    if (!std::filesystem::is_regular_file(file, ec)) return false;
    try {
        isolation::ifstream in(file);
        const nlohmann::json j = nlohmann::json::parse(in);
        const std::string name = std::filesystem::path(source).filename().string();
        for (const auto& e : j.value("marks", nlohmann::json::array())) {
            if (e.value("kind", "") != kind || e.value("source", "") != name || e.value("index", size_t(-1)) != index) continue;
            const auto pos = e.value("pos", std::vector<float>{});
            if (pos.size() != 2) return false;
            out = { pos[0], pos[1] };
            return true;
        }
    } catch (const std::exception& e) {
        log::get("ScriptTwoD")->warn("{}: {}", file.string(), e.what());
    }
    return false;
}

bool ScriptTwoD::moveObject(size_t index, const glm::vec2& position) {
    if (index >= m_objects.size() || m_objects[index].position == position) return false;
    m_objects[index].position = position;
    return true;
}

bool ScriptTwoD::deleteObject(size_t index, bool deleted) {
    if (index >= m_objects.size() || m_objects[index].deleted == deleted) return false;
    m_objects[index].deleted = deleted;
    return true;
}

int ScriptTwoD::addObject(const std::string& file, const std::string& name, const std::string& type, const glm::vec2& position) {
    const ObjectMark* like = nullptr;
    int nextId = 100000;
    for (const ObjectMark& o : m_objects)
        if (o.file == file) {
            like = &o;
            if (o.added) nextId = std::max(nextId, o.id + 1);
        }
    if (!like) return -1;
    ObjectMark n;
    n.id = nextId;
    n.name = name;
    n.type = type;
    n.layer = like->layer;
    n.file = file;
    n.source = like->source;
    n.position = n.home = position;
    n.point = true;
    n.added = true;
    m_objects.push_back(std::move(n));
    return int(m_objects.size() - 1);
}

std::filesystem::path ScriptTwoD::mapEditsFile() const {
    return (searchDirs.empty() ? std::filesystem::path(".") : searchDirs.front()) / "tilemap_edits.json";
}

bool ScriptTwoD::saveMapEdits(std::string* where, std::string* error) const {
    nlohmann::json layers = nlohmann::json::array();
    std::map<std::string, int> next;
    for (const MapLayer& m : m_maps) {
        nlohmann::json l;
        l["source"] = std::filesystem::path(m.source).filename().string(); // the file name, so another machine finds it too
        l["index"] = next[m.source]++;
        l["width"] = m.map.width();
        l["height"] = m.map.height();
        nlohmann::json t = nlohmann::json::array();
        t.get_ref<nlohmann::json::array_t&>().reserve(static_cast<size_t>(m.map.width()) * static_cast<size_t>(m.map.height()));
        for (int y = 0; y < m.map.height(); ++y)
            for (int x = 0; x < m.map.width(); ++x) t.push_back(int(m.map.at(x, y)));
        l["tiles"] = std::move(t);
        // Which tiles stop bodies, for tile 1 up to the atlas's last cell (or the biggest tile used): "1" solid, "0" not.
        int most = m.atlas >= 0 && size_t(m.atlas) < m_atlases.size() ? m_atlases[size_t(m.atlas)].columns * m_atlases[size_t(m.atlas)].rows : 0;
        for (int y = 0; y < m.map.height(); ++y)
            for (int x = 0; x < m.map.width(); ++x) most = std::max(most, int(m.map.at(x, y)));
        std::string solid;
        for (int tile = 1; tile <= most; ++tile) solid += m.map.solid(uint16_t(tile)) ? '1' : '0';
        l["solid"] = solid;
        layers.push_back(std::move(l));
    }
    const std::filesystem::path file = mapEditsFile();
    std::ofstream out(file);
    if (!out) {
        if (error) *error = "cannot write " + file.string();
        return false;
    }
    nlohmann::json objects = nlohmann::json::array();
    for (const ObjectMark& o : m_objects) {
        if (!o.added && !o.deleted && o.position == o.home) continue;
        nlohmann::json e = { { "file", o.file }, { "id", o.id }, { "pos", { o.position.x, o.position.y } } };
        if (o.deleted) e["deleted"] = true;
        if (o.added) e["added"] = { { "name", o.name }, { "type", o.type }, { "layer", o.layer } };
        objects.push_back(std::move(e));
    }
    nlohmann::json marks = nlohmann::json::array();
    {
        std::map<std::string, size_t> nth; // per kind and script
        for (const Light& l : m_lights) {
            const size_t index = nth["light|" + l.source]++;
            if (l.edited && l.light.position != l.home) marks.push_back({ { "kind", "light" }, { "source", std::filesystem::path(l.source).filename().string() }, { "index", index }, { "pos", { l.light.position.x, l.light.position.y } } });
        }
        for (const Sprite& sp : m_sprites) {
            const size_t index = nth["sprite|" + sp.source]++;
            if (sp.edited && !sp.body && !sp.rigid && sp.position != sp.home) marks.push_back({ { "kind", "sprite" }, { "source", std::filesystem::path(sp.source).filename().string() }, { "index", index }, { "pos", { sp.position.x, sp.position.y } } });
        }
    }
    nlohmann::json shapes = nlohmann::json::array();
    for (const EditorShape& e : m_editorShapes) {
        if (e.mark.deleted) continue;
        nlohmann::json q = { { "source", std::filesystem::path(e.mark.source).filename().string() }, { "type", e.mark.type }, { "pos", { e.mark.position.x, e.mark.position.y } } };
        if (e.mark.type == "box") q["size"] = { e.mark.size.x, e.mark.size.y };
        if (e.mark.type == "circle") q["radius"] = e.mark.radius;
        if (e.mark.type == "polygon") {
            nlohmann::json pts = nlohmann::json::array();
            for (const glm::vec2& p : e.mark.points) pts.push_back({ p.x, p.y });
            q["points"] = pts;
        }
        shapes.push_back(std::move(q));
    }
    out << nlohmann::json{ { "format", "khy-tilemap-edits-1" }, { "layers", layers }, { "objects", objects }, { "marks", marks }, { "shapes", shapes } }.dump(1);
    if (where) *where = file.string();
    return true;
}

ScriptTwoD::MapLayer* ScriptTwoD::layer(int id) {
    for (MapLayer& m : m_maps)
        if (m.id == id) return &m;
    return nullptr;
}

std::vector<const Tilemap*> ScriptTwoD::rigidMaps() const {
    std::vector<const Tilemap*> out;
    for (const MapLayer& m : m_maps)
        if (m.collides || m.isoSolid) out.push_back(&m.map);
    return out;
}

std::vector<const Tilemap*> ScriptTwoD::collisionMaps() const {
    std::vector<const Tilemap*> out;
    for (const MapLayer& m : m_maps)
        if (m.collides) out.push_back(&m.map);
    return out;
}

void ScriptTwoD::clear() {
    m_maps.clear();
    m_projectMaps.clear();
    m_projectDungeons.clear();
    m_cameraSet = m_backgroundSet = false;
    m_boundsMin = glm::vec2(1.0f);
    m_boundsMax = glm::vec2(-1.0f);
    m_projectAtlases.clear();
    m_projectLoaded = false;
    m_sprites.clear();
    m_lights.clear();
    for (const auto& b : m_bodies) m_world.remove(b.first);
    m_bodies.clear();
    for (const JointRef& j : m_joints) m_rigid.removeJoint(j.joint);
    m_joints.clear();
    for (const auto& r : m_rigids) m_rigid.remove(r.first);
    m_rigids.clear();
    m_rigidColors.clear();
    m_occluders.clear();
    m_objects.clear();
    m_editorShapes.clear();
    m_shapesLoaded.clear();
    m_active = false;
}

void ScriptTwoD::release(const std::string& source) {
    auto mine = [&](const std::string& s) { return s == source; };
    m_maps.erase(std::remove_if(m_maps.begin(), m_maps.end(), [&](const MapLayer& m) { return mine(m.source); }), m_maps.end());
    m_sprites.erase(std::remove_if(m_sprites.begin(), m_sprites.end(), [&](const Sprite& s) { return mine(s.source); }), m_sprites.end());
    m_lights.erase(std::remove_if(m_lights.begin(), m_lights.end(), [&](const Light& l) { return mine(l.source); }), m_lights.end());
    m_occluders.erase(std::remove_if(m_occluders.begin(), m_occluders.end(), [&](const Occluder& o) { return mine(o.source); }), m_occluders.end());
    m_objects.erase(std::remove_if(m_objects.begin(), m_objects.end(), [&](const ObjectMark& o) { return mine(o.source); }), m_objects.end());
    m_editorShapes.erase(std::remove_if(m_editorShapes.begin(), m_editorShapes.end(), [&](const EditorShape& e) { return mine(e.mark.source); }), m_editorShapes.end());
    m_shapesLoaded.erase(source);
    for (const auto& b : m_bodies)
        if (mine(b.second)) m_world.remove(b.first);
    m_bodies.erase(std::remove_if(m_bodies.begin(), m_bodies.end(), [&](const auto& b) { return mine(b.second); }), m_bodies.end());
    for (const JointRef& j : m_joints)
        if (mine(j.source)) m_rigid.removeJoint(j.joint);
    m_joints.erase(std::remove_if(m_joints.begin(), m_joints.end(), [&](const JointRef& j) { return mine(j.source) || !m_rigid.jointExists(j.joint); }), m_joints.end());
    for (const auto& r : m_rigids)
        if (mine(r.second)) m_rigid.remove(r.first);
    m_rigids.erase(std::remove_if(m_rigids.begin(), m_rigids.end(), [&](const auto& r) { return mine(r.second); }), m_rigids.end());
    m_rigidColors.erase(std::remove_if(m_rigidColors.begin(), m_rigidColors.end(), [this](const auto& c) { return !m_rigid.exists(c.first); }), m_rigidColors.end());
}

void ScriptTwoD::fixedUpdate(float dt) {
    m_fixedDt = dt;
    const std::vector<const Tilemap*> maps = collisionMaps();
    if (m_rigid.count() == 0) {
        m_world.setObstacles({});
        m_world.step(dt, maps);
        return;
    }
    // Characters move against the rigid bodies where they are, push and weigh
    // on them; then the rigid bodies move, with the characters as kinematic boxes.
    std::vector<World2D::Obstacle> obstacles;
    m_rigid.obstacles(obstacles);
    m_world.setObstacles(std::move(obstacles));
    m_world.step(dt, maps);
    m_rigid.applyPushes(m_world.pushes());
    m_rigid.setTiles(rigidMaps());
    m_rigid.syncCharacters(m_world, dt);
    m_rigid.setGravity(m_world.gravity);
    m_rigid.step(dt);
}

uint64_t ScriptTwoD::stateHash() const {
    if (m_world.bodies().empty() && m_rigid.count() == 0) return 0;
    uint64_t h = m_rigid.stateHash();
    for (const Body2D& b : m_world.bodies()) {
        const float values[4] = { b.position.x, b.position.y, b.velocity.x, b.velocity.y };
        h = hash64(values, sizeof values, h ^ uint64_t(b.id));
    }
    return h;
}

glm::vec4 ScriptTwoD::Atlas::cellUv(int cell) const {
    glm::vec4 uv;
    if (tileW <= 0 || tileH <= 0 || width <= 0 || height <= 0) {
        uv = Tilemap::tileUv(uint16_t(std::clamp(cell + 1, 0, 65535)), columns, rows);
    } else {
        if (cell < 0) return glm::vec4(0.0f);
        const int cx = cell % columns, cy = (cell / columns) % rows;
        const float x0 = float(margin + cx * (tileW + spacing)), y0 = float(margin + cy * (tileH + spacing));
        uv = glm::vec4(x0 / float(width), y0 / float(height), (x0 + float(tileW)) / float(width), (y0 + float(tileH)) / float(height));
    }
    // Smooth (blended) sampling reads half a texel past a cell's edge, so a neighbour's picture bleeds in a hair-line: keep half a texel inside.
    if (!pixel && width > 0 && height > 0) {
        const float hu = 0.5f / float(width), hv = 0.5f / float(height);
        uv += glm::vec4(hu, hv, -hu, -hv);
    }
    return uv;
}

float ScriptTwoD::cellAspect(int atlas) const {
    if (atlas < 0 || size_t(atlas) >= m_atlases.size()) return 1.0f;
    const Atlas& a = m_atlases[size_t(atlas)];
    if (a.tileW > 0 && a.tileH > 0) return float(a.tileW) / float(a.tileH);
    if (a.width > 0 && a.height > 0 && a.columns > 0 && a.rows > 0) return (float(a.width) / float(a.columns)) / (float(a.height) / float(a.rows));
    return 1.0f;
}

void ScriptTwoD::update(float dt) {
    m_time += dt;
    if (!m_projectLoaded && !searchDirs.empty()) { // the project's own tilemaps (twod_project.json), once
        std::string why;
        if (!loadProject(&why)) log::get("ScriptTwoD")->warn("twod_project.json: {}", why);
    }
    syncIsoViews();                                                    // an isometric dungeon's picture follows its collision grid
    for (Sprite& s : m_sprites) {
        if (s.animating) {
            s.animTime += dt;
            s.frame = s.anim.frameAt(s.animTime);
        }
        if (s.body)
            if (Body2D* b = m_world.find(s.body)) s.position = b->position;
        if (s.rigid && m_rigid.exists(s.rigid)) {
            s.position = m_rigid.position(s.rigid);
            s.rotation = m_rigid.angle(s.rigid);
        }
    }
}

// A tile's own colour on top of its layer's tint (a project dungeon's floor and wall colours): white where none was set.
glm::vec4 ScriptTwoD::tileTint(const MapLayer& m, uint16_t tile) {
    return tile < m.tileTints.size() ? m.tileTints[tile] : glm::vec4(1.0f);
}

// The editor shows the game in the middle of the window (its scene view); the 2D layer is drawn for the whole window, so the camera is moved and the
// view scaled until the view's part of the window shows what the camera looks at (setViewRect). Whole window: the plain camera.
glm::vec2 ScriptTwoD::effectiveCamera(float aspect) const {
    const float hw = effectiveHeight() * 0.5f; // half the window's height in world units
    const float ox = (m_viewRect.x + m_viewRect.w * 0.5f) * 2.0f - 1.0f, oy = 1.0f - (m_viewRect.y + m_viewRect.h * 0.5f) * 2.0f; // the view's centre, NDC, y up
    glm::vec2 cam = boundedCamera(aspect) - glm::vec2(ox * hw * std::max(aspect, 0.01f), oy * hw);
    if (m_pixelsPerUnit > 0.0f) cam = glm::round(cam * m_pixelsPerUnit) / m_pixelsPerUnit; // whole pixels: the picture does not shimmer as the camera moves
    return cam;
}

glm::vec2 ScriptTwoD::boundedCamera(float aspect) const {
    glm::vec2 cam = m_camera;
    // The part of the window the game is shown in, in world units.
    const float rw = m_viewRect.w > 0.0f ? m_viewRect.w : 1.0f, rh = m_viewRect.w > 0.0f ? std::max(m_viewRect.h, 0.05f) : 1.0f;
    const glm::vec2 half(effectiveHeight() * 0.5f * std::max(aspect, 0.01f) * rw, effectiveHeight() * 0.5f * rh);
    for (int i = 0; i < 2; ++i) {
        if (m_boundsMin[i] > m_boundsMax[i]) continue;
        if (m_boundsMax[i] - m_boundsMin[i] <= 2.0f * half[i]) cam[i] = (m_boundsMin[i] + m_boundsMax[i]) * 0.5f;
        else cam[i] = std::clamp(cam[i], m_boundsMin[i] + half[i], m_boundsMax[i] - half[i]);
    }
    return cam;
}

float ScriptTwoD::effectiveHeight() const {
    // Pixels per unit set: the window shows exactly its height in pixels over that many pixels a unit, so a 64 pixel picture drawn 1 unit big is
    // 64 pixels (or an exact half or double), never a fraction.
    if (m_pixelsPerUnit > 0.0f && m_framePx > 0.0f) return m_framePx / m_pixelsPerUnit;
    const float fh = std::max(m_viewRect.w > 0.0f ? m_viewRect.h : 1.0f, 0.05f);
    return m_viewHeight / fh;
}

glm::mat4 ScriptTwoD::viewProj(float aspect) const {
    const glm::vec2 cam = effectiveCamera(aspect);
    const float h = effectiveHeight() * 0.5f, w = h * std::max(aspect, 0.01f);
    // y up in the world, Vulkan's clip y down: flip.
    return glm::ortho(cam.x - w, cam.x + w, cam.y + h, cam.y - h, -1.0f, 1.0f);
}

glm::vec3 ScriptTwoD::lightAt(const glm::vec2& p, bool lit) const {
    if (!lit) return glm::vec3(1.0f);
    glm::vec3 c = m_ambient;
    std::vector<glm::vec2> edges;
    ShadowMap2D shadowMap;
    for (const Light2D* l : lightsInView(1.0f, size_t(kMaxLights2D))) {
        float seen = 1.0f;
        if (l->shadows) {
            if (edges.empty()) shadowSegments(edges);
            shadowMap.build(*l, edges);
            seen = shadowMap.visibility(*l, p);
        }
        c += l->lightAt(p) * seen;
    }
    return c;
}

void ScriptTwoD::shadowSegments(std::vector<glm::vec2>& out) const {
    out.clear();
    auto outline = [](std::vector<glm::vec2>& to, const std::vector<glm::vec2>& pts, bool closed) {
        for (size_t i = 0; i + 1 < pts.size(); ++i) {
            to.push_back(pts[i]);
            to.push_back(pts[i + 1]);
        }
        if (closed && pts.size() > 2) {
            to.push_back(pts.back());
            to.push_back(pts.front());
        }
    };
    // The tiles: rebuilt only when a colliding map changes.
    const std::vector<const Tilemap*> maps = rigidMaps();
    bool same = maps.size() == m_tileEdgeVersions.size();
    for (size_t i = 0; same && i < maps.size(); ++i) same = m_tileEdgeVersions[i].first == maps[i] && m_tileEdgeVersions[i].second == maps[i]->version();
    if (!same) {
        m_tileEdges.clear();
        m_tileEdgeVersions.clear();
        for (const Tilemap* m : maps) {
            for (const Tilemap::Shape& sh : m->solidShapes())
                if (!sh.oneWay) outline(m_tileEdges, sh.points, true);
            m_tileEdgeVersions.emplace_back(m, m->version());
        }
    }
    out = m_tileEdges;
    for (const auto& r : m_rigids)
        for (const std::vector<glm::vec2>& poly : m_rigid.outlines(r.first)) outline(out, poly, true);
    for (const Occluder& o : m_occluders) outline(out, o.points, o.closed);
}

std::vector<const Light2D*> ScriptTwoD::lightsInView(float aspect, size_t most) const {
    std::vector<const Light2D*> out;
    out.reserve(m_lights.size());
    for (const Light& l : m_lights) out.push_back(&l.light);
    if (out.size() <= most) return out;
    // How far each light's reach is from the view's rectangle; ties keep their order.
    const glm::vec2 cam = effectiveCamera(aspect);
    const float halfH = effectiveHeight() * 0.5f, halfW = halfH * std::max(aspect, 0.01f);
    auto gap = [&](const Light2D* l) {
        const glm::vec2 d = glm::max(glm::abs(l->position - cam) - glm::vec2(halfW, halfH), glm::vec2(0.0f));
        return glm::length(d) - l->radius;
    };
    std::stable_sort(out.begin(), out.end(), [&](const Light2D* a, const Light2D* b) { return gap(a) < gap(b); });
    out.resize(most);
    return out;
}

glm::vec4 ScriptTwoD::textureAxes(const glm::vec2 (&corners)[4], const glm::vec2 (&ab)[4]) {
    // The quad maps (a, b) affinely: corners 1 and 3 from corner 0 give its two edges.
    const glm::vec2 e1 = corners[1] - corners[0], e3 = corners[3] - corners[0];
    const glm::vec2 d1 = ab[1] - ab[0], d3 = ab[3] - ab[0];
    const float det = d1.x * d3.y - d3.x * d1.y;
    if (std::abs(det) < 1e-8f) return glm::vec4(1.0f, 0.0f, 0.0f, 1.0f);
    // World per unit of a, and per unit of b (down the image).
    const glm::vec2 perA = (e1 * d3.y - e3 * d1.y) / det, perB = (e3 * d1.x - e1 * d3.x) / det;
    auto unit = [](const glm::vec2& v, const glm::vec2& fallback) {
        const float len = glm::length(v);
        return len > 1e-8f ? v / len : fallback;
    };
    const glm::vec2 right = unit(perA, glm::vec2(1.0f, 0.0f)), up = unit(-perB, glm::vec2(0.0f, 1.0f));
    return glm::vec4(right, up);
}

void ScriptTwoD::buildQuads(float aspect, std::vector<Quad>& out) const {
    out.clear();
    const glm::vec2 cam = effectiveCamera(aspect);
    const float halfH = effectiveHeight() * 0.5f, halfW = halfH * std::max(aspect, 0.01f);
    if (m_clear.a > 0.0f) {
        Quad q;
        q.corners[0] = cam + glm::vec2(-halfW, -halfH);
        q.corners[1] = cam + glm::vec2(halfW, -halfH);
        q.corners[2] = cam + glm::vec2(halfW, halfH);
        q.corners[3] = cam + glm::vec2(-halfW, halfH);
        q.uv = glm::vec4(0.0f, 0.0f, 1.0f, 1.0f);
        q.color = m_clear;
        q.lit = false;
        out.push_back(q);
    }
    // Everything by z, tilemaps and sprites together; ties keep their order (maps first).
    struct Item { float z; int kind; size_t index; };
    std::vector<Item> items;
    items.reserve(m_maps.size());
    for (size_t i = 0; i < m_maps.size(); ++i) items.push_back({ m_maps[i].z, 0, i });
    for (size_t i = 0; i < m_sprites.size(); ++i)
        if (m_sprites[i].visible) items.push_back({ m_sprites[i].z, 1, i });
    for (size_t i = 0; i < m_rigidColors.size(); ++i) items.push_back({ 1.0f, 2, i });
    std::stable_sort(items.begin(), items.end(), [](const Item& a, const Item& b) { return a.z < b.z; });
    for (const Item& it : items) {
        if (it.kind == 0) {
            const MapLayer& m = m_maps[it.index];
            if (!m.visible) continue;
            const Atlas* atlas = m.atlas >= 0 && m.atlas < int(m_atlases.size()) ? &m_atlases[size_t(m.atlas)] : nullptr;
            // Parallax: the layer shifts with the camera by (1 - factor).
            const glm::vec2 shift = cam * (1.0f - m.parallax);
            const float ts = m.map.tileSize();
            const glm::vec2 lo = cam - glm::vec2(halfW, halfH) - shift, hi = cam + glm::vec2(halfW, halfH) - shift;
            if (m.isoPx > 0.0f) {
                // Isometric (Tiled): a cell's box is isoCell wide and tall, at ((i - j + h - 1) w / 2, (i + j) h / 2) in the map
                // picture; its tile's picture sits on the box's bottom edge and may be taller. Rows from the top, so the near ones cover.
                const float tw = m.isoCell.x, th = m.isoCell.y;
                const float imgW = atlas && atlas->tileW > 0 ? float(atlas->tileW) : tw, imgH = atlas && atlas->tileH > 0 ? float(atlas->tileH) : th;
                const int rows = m.map.height();
                for (int j = 0; j < rows; ++j)
                    for (int i = 0; i < m.map.width(); ++i) {
                        const uint16_t t = m.map.shown(m.map.at(i, rows - 1 - j), m_time);
                        if (!t) continue;
                        const float left = float(i - j + rows - 1) * tw * 0.5f, bottom = float(i + j + 2) * th * 0.5f;
                        if (m.isoWarp) {
                            // A top-down picture laid on the diamond: its lower-left corner at the left vertex, lower-right at the bottom vertex,
                            // upper-right at the right vertex and upper-left at the top vertex, so the grid's +x runs right and down, +y right and up.
                            auto at = [&](float px, float py) { return m.isoBase + shift + glm::vec2(left + px, -(bottom - py)) * m.isoPx; };
                            const glm::vec2 lv = at(0.0f, th * 0.5f), bv = at(tw * 0.5f, 0.0f), rv = at(tw, th * 0.5f), tv = at(tw * 0.5f, th);
                            const float minX = std::min({ lv.x, bv.x, rv.x, tv.x }), maxX = std::max({ lv.x, bv.x, rv.x, tv.x });
                            const float minY = std::min({ lv.y, bv.y, rv.y, tv.y }), maxY = std::max({ lv.y, bv.y, rv.y, tv.y });
                            if (maxX < lo.x + shift.x || minX > hi.x + shift.x || maxY < lo.y + shift.y || minY > hi.y + shift.y) continue;
                            Quad q;
                            q.corners[0] = lv;
                            q.corners[1] = bv;
                            q.corners[2] = rv;
                            q.corners[3] = tv;
                            q.uv = atlas ? atlas->cellUv(int(t) - 1) : glm::vec4(0.0f, 0.0f, 1.0f, 1.0f);
                            q.flip = m.map.flip(i, rows - 1 - j);
                            q.color = m.tint * tileTint(m, t);
                            q.atlas = atlas ? m.atlas : -1;
                            out.push_back(q);
                            continue;
                        }
                        const glm::vec2 a = m.isoBase + shift + glm::vec2(left, -bottom) * m.isoPx; // lower-left
                        const glm::vec2 b = a + glm::vec2(imgW, imgH) * m.isoPx;                       // upper-right
                        if (b.x < lo.x + shift.x || a.x > hi.x + shift.x || b.y < lo.y + shift.y || a.y > hi.y + shift.y) continue;
                        Quad q;
                        q.corners[0] = a;
                        q.corners[1] = { b.x, a.y };
                        q.corners[2] = b;
                        q.corners[3] = { a.x, b.y };
                        q.uv = atlas ? atlas->cellUv(int(t) - 1) : glm::vec4(0.0f, 0.0f, 1.0f, 1.0f);
                        q.flip = m.map.flip(i, rows - 1 - j);
                        q.color = m.tint * tileTint(m, t);
                        q.atlas = atlas ? m.atlas : -1;
                        out.push_back(q);
                    }
                continue;
            }
            const glm::ivec2 c0 = glm::max(m.map.cellAt(lo) - 1, glm::ivec2(0)), c1 = glm::min(m.map.cellAt(hi) + 1, glm::ivec2(m.map.width() - 1, m.map.height() - 1));
            for (int y = c0.y; y <= c1.y; ++y)
                for (int x = c0.x; x <= c1.x; ++x) {
                    const uint16_t t = m.map.shown(m.map.at(x, y), m_time);
                    if (!t) continue;
                    Quad q;
                    const glm::vec2 p = m.map.cellMin(x, y) + shift;
                    q.corners[0] = p;
                    q.corners[1] = p + glm::vec2(ts, 0.0f);
                    q.corners[2] = p + glm::vec2(ts, ts);
                    q.corners[3] = p + glm::vec2(0.0f, ts);
                    q.uv = atlas ? atlas->cellUv(int(t) - 1) : glm::vec4(0.0f, 0.0f, 1.0f, 1.0f);
                    q.flip = m.map.flip(x, y);
                    q.color = m.tint * tileTint(m, t);
                    q.atlas = atlas ? m.atlas : -1;
                    out.push_back(q);
                }
        } else if (it.kind == 2) {
            // A rigid body drawn as its shapes in a flat colour: a fan of triangles
            // (each a quad with its last corner twice).
            const auto& [id, color] = m_rigidColors[it.index];
            for (const std::vector<glm::vec2>& outline : m_rigid.outlines(id)) {
                if (outline.size() < 3) continue;
                glm::vec2 centre(0.0f);
                for (const glm::vec2& p : outline) centre += p;
                centre /= float(outline.size());
                for (size_t k = 0; k < outline.size(); ++k) {
                    Quad q;
                    q.corners[0] = centre;
                    q.corners[1] = outline[k];
                    q.corners[2] = q.corners[3] = outline[(k + 1) % outline.size()];
                    q.uv = glm::vec4(0.0f, 0.0f, 1.0f, 1.0f);
                    q.color = color;
                    out.push_back(q);
                }
            }
        } else {
            const Sprite& s = m_sprites[it.index];
            const Atlas* atlas = s.atlas >= 0 && s.atlas < int(m_atlases.size()) ? &m_atlases[size_t(s.atlas)] : nullptr;
            Quad q;
            const glm::vec2 lo = -s.anchor * s.size, hi = (glm::vec2(1.0f) - s.anchor) * s.size;
            const glm::vec2 local[4] = { lo, { hi.x, lo.y }, hi, { lo.x, hi.y } };
            const float c = std::cos(s.rotation), sn = std::sin(s.rotation);
            for (int k = 0; k < 4; ++k)
                q.corners[k] = s.position + glm::vec2(local[k].x * c - local[k].y * sn, local[k].x * sn + local[k].y * c);
            q.uv = atlas ? atlas->cellUv(s.frame) : glm::vec4(0.0f, 0.0f, 1.0f, 1.0f);
            q.flip = uint8_t((s.flipX ? 1 : 0) | (s.flipY ? 2 : 0));
            q.color = s.color;
            q.lit = s.lit;
            q.atlas = atlas ? s.atlas : -1;
            out.push_back(q);
        }
    }
}

void ScriptTwoD::render(const RenderContext& ctx) {
    if (!m_app || !m_active) return;
    if (!m_gpu) m_gpu = std::make_unique<Gpu>(*m_app);
    Gpu& g = *m_gpu;
    // GL: the window's shape (the tone-mapped picture's, which has the viewport set already).
    const glm::uvec2 extent = g.gl ? m_app->frameSize() : m_app->renderer().size();
    const float aspect = extent.y ? float(extent.x) / float(extent.y) : 1.0f;
    m_framePx = float(extent.y);
    std::vector<Quad> quads;
    buildQuads(aspect, quads);
    if (quads.empty()) return;
    // Two triangles each, lit per pixel in the shader (normal maps turned with the sprite).
    std::vector<SpriteVertex> verts;
    verts.reserve(quads.size() * 6);
    std::vector<std::pair<int, uint32_t>> runs; // atlas, vertex count, in order
    const bool anyLights = !m_lights.empty() || m_ambient != glm::vec3(1.0f);
    for (const Quad& q : quads) {
        // Corners lower-left, lower-right, upper-right, upper-left, in the cell's
        // own (a, b) with b down; flipped upside down, then left-right, then over
        // the diagonal (undoing Tiled's diagonal-then-horizontal-then-vertical).
        glm::vec2 uvs[4], ab[4];
        const glm::vec2 cell[4] = { { 0.0f, 1.0f }, { 1.0f, 1.0f }, { 1.0f, 0.0f }, { 0.0f, 0.0f } };
        for (int k = 0; k < 4; ++k) {
            ab[k] = cell[k];
            if (q.flip & 2) ab[k].y = 1.0f - ab[k].y;
            if (q.flip & 1) ab[k].x = 1.0f - ab[k].x;
            if (q.flip & 4) std::swap(ab[k].x, ab[k].y);
            uvs[k] = glm::vec2(q.uv.x + (q.uv.z - q.uv.x) * ab[k].x, q.uv.y + (q.uv.w - q.uv.y) * ab[k].y);
        }
        const bool bumped = q.atlas >= 0 && size_t(q.atlas) < m_atlases.size() && !m_atlases[size_t(q.atlas)].normal.empty();
        const float mode = !anyLights || !q.lit ? 0.0f : bumped ? 2.0f : 1.0f;
        const glm::vec4 axes = mode == 2.0f ? textureAxes(q.corners, ab) : glm::vec4(1.0f, 0.0f, 0.0f, 1.0f);
        SpriteVertex v[4];
        for (int k = 0; k < 4; ++k) v[k] = { q.corners[k], uvs[k], q.color, axes, mode };
        const int order[6] = { 0, 1, 2, 0, 2, 3 };
        for (int k : order) verts.push_back(v[k]);
        if (runs.empty() || runs.back().first != q.atlas) runs.emplace_back(q.atlas, 0u);
        runs.back().second += 6;
    }
    const uint32_t slot = m_app->frameSlot() % Renderer::kMaxFramesInFlight;
    const size_t bytes = verts.size() * sizeof(SpriteVertex);
    if (!g.vertices[slot] || g.capacity[slot] < bytes) {
        if (g.vertices[slot]) m_app->retire(std::move(g.vertices[slot]));
        g.capacity[slot] = std::max<size_t>(bytes * 2, size_t{64} * 1024);
        g.vertices[slot] = m_app->gpu().createBuffer({ g.capacity[slot], rhi::kVertexBuffer, rhi::Memory::Upload });
    }
    g.vertices[slot]->upload(verts.data(), bytes);
    // The lights: the nearest to the view when there are more than the shader takes.
    LightsGpu lights{};
    lights.ambient = glm::vec4(m_ambient, 0.0f);
    const std::vector<const Light2D*> shown = lightsInView(aspect, size_t(kMaxLights2D));
    std::vector<glm::vec2> edges;
    std::vector<float> shadowData;
    ShadowMap2D shadowMap;
    for (size_t i = 0; i < shown.size(); ++i) {
        const Light2D& l = *shown[i];
        float shadowSlot = 0.0f;
        if (l.shadows) {
            if (shadowData.empty()) shadowSegments(edges);
            shadowMap.build(l, edges);
            const size_t rows = shadowData.size() / size_t(ShadowMap2D::kBins); // whole rows of the shadow texture
            shadowSlot = static_cast<float>(rows + 1);
            shadowData.insert(shadowData.end(), shadowMap.distance.begin(), shadowMap.distance.end());
        }
        lights.lights[3 * i] = glm::vec4(l.position, l.radius, l.height);
        lights.lights[3 * i + 1] = glm::vec4(l.color * l.intensity, 0.0f);
        lights.lights[3 * i + 2] = glm::vec4(shadowSlot, l.shadowDepth, 0.0f, 0.0f);
    }
    lights.ambient.w = float(shown.size());
    g.lights[slot]->upload(&lights, sizeof(lights));
    if (!shadowData.empty()) {
        if (g.gl) g.uploadShadowImage(slot, shadowData);
        else g.shadows[slot]->upload(shadowData.data(), shadowData.size() * sizeof(float));
    }
    // Atlases not loaded yet: load them now (a missing image draws as flat colour).
    g.atlases.resize(m_atlases.size());
    for (size_t i = 0; i < m_atlases.size(); ++i) {
        Gpu::AtlasGpu& a = g.atlases[i];
        if (a.texture || a.glTexture || a.failed) continue;
        try {
            const Atlas& at = m_atlases[i];
            const uint32_t pw = uint32_t(std::max(at.width, 0)), ph = uint32_t(std::max(at.height, 0));
            const bool sized = pw > 0 && ph > 0;
            if (g.gl) {
                // The device's own textures, sampled as the atlas asks (nearest: pixel art).
                rhi::Device& dev = m_app->gpu();
                const bool px = at.pixel;
                if (at.pixels && sized && at.pixels->size() == size_t(pw) * size_t(ph) * 4) a.glTexture = makeDeviceTexture(dev, at.pixels->data(), pw, ph, true, rhi::Wrap::Clamp, px);
                else a.glTexture = loadDeviceTexture(dev, at.path, true, rhi::Wrap::Clamp, px);
                if (!a.glTexture) throw std::runtime_error("can't read '" + at.path + "'");
                if (at.normalPixels && sized && at.normalPixels->size() == size_t(pw) * size_t(ph) * 4) {
                    a.glNormal = makeDeviceTexture(dev, at.normalPixels->data(), pw, ph, false, rhi::Wrap::Clamp, px);
                } else if (!at.normal.empty()) {
                    a.glNormal = loadDeviceTexture(dev, at.normal, false, rhi::Wrap::Clamp, px);
                    if (!a.glNormal) log::get("TwoD")->warn("twod: atlas '{}' normal map ({}) can't be loaded, drawn flat", at.name, at.normal);
                }
                a.group = g.group(a.glTexture->ref(), (a.glNormal ? *a.glNormal : *g.glFlatNormal).ref());
                continue;
            }
            if (at.pixels && sized && at.pixels->size() == size_t(pw) * size_t(ph) * 4) a.texture = std::make_unique<Texture>(m_app->gpu(), at.pixels->data(), pw, ph);
            else a.texture = std::make_unique<Texture>(m_app->gpu(), at.path);
            if (at.normalPixels && sized && at.normalPixels->size() == size_t(pw) * size_t(ph) * 4) {
                a.normal = std::make_unique<Texture>(m_app->gpu(), at.normalPixels->data(), pw, ph, Texture::LinearData{});
            } else if (!at.normal.empty()) {
                try {
                    a.normal = std::make_unique<Texture>(m_app->gpu(), at.normal, Texture::LinearData{});
                } catch (const std::exception& e) {
                    log::get("TwoD")->warn("twod: atlas '{}' normal map ({}) can't be loaded, drawn flat: {}", m_atlases[i].name, m_atlases[i].normal, e.what());
                }
            }
            a.group = g.group(*a.texture, a.normal.get(), m_atlases[i].pixel ? *g.nearest : *g.linear);
        } catch (const std::exception& e) {
            log::get("TwoD")->warn("twod: atlas '{}' ({}) can't be loaded: {}", m_atlases[i].name, m_atlases[i].path, e.what());
            a.failed = true;
        }
    }
    g.ensurePipeline(g.gl ? rhi::RenderPassRef{} : m_app->overlayPass());
    rhi::CommandList& list = *ctx.list;
    list.bindPipeline(*g.pipeline);
    if (!g.gl) {
        list.setViewport(0.0f, 0.0f, float(extent.x), float(extent.y));
        list.setScissor(0, 0, extent.x, extent.y);
    }
    const glm::mat4 vpm = viewProj(aspect);
    list.pushConstants(*g.pipeline, rhi::kVertex, 0, sizeof(vpm), &vpm);
    list.bindVertexBuffer(0, g.vertices[slot]->ref(), 0);
    uint32_t first = 0;
    for (const auto& [atlas, count] : runs) {
        rhi::BindGroup group = g.whiteGroup;
        if (atlas >= 0 && size_t(atlas) < g.atlases.size() && g.atlases[size_t(atlas)].group.handle) group = g.atlases[size_t(atlas)].group;
        const rhi::BindGroup groups[2] = { group, g.lightGroups[slot] };
        list.bindGroups(*g.pipeline, 0, groups);
        list.draw(count, 1, first, 0);
        first += count;
    }
}


int ScriptTwoD::addAtlas(Atlas a) {
    for (size_t k = 0; k < m_atlases.size(); ++k) {
        if (m_atlases[k].name != a.name) continue;
        // Another image (or normal map) under the same name: load it again.
        if ((m_atlases[k].path != a.path || m_atlases[k].normal != a.normal) && m_gpu && k < m_gpu->atlases.size()) {
            auto& g = m_gpu->atlases[k];
            Gpu::forgetPicture(g);
            if (g.texture) m_app->retire(std::move(g.texture));
            if (g.normal) m_app->retire(std::move(g.normal));
            g.glTexture.reset(); // GL: the driver keeps what a queued draw still reads
            g.glNormal.reset();
            g.failed = false;
            g.group = {}; // its old bind group stays until the device goes: rare (a level swapping tilesets)
        }
        m_atlases[k] = std::move(a);
        return int(k);
    }
    m_atlases.push_back(std::move(a));
    return int(m_atlases.size()) - 1;
}

bool ScriptTwoD::inGameFolder(const std::filesystem::path& p) const {
    std::error_code ec;
    const std::filesystem::path full = std::filesystem::weakly_canonical(p, ec);
    if (ec) return false;
    for (const std::filesystem::path& dir : searchDirs) {
        const std::filesystem::path root = std::filesystem::weakly_canonical(dir, ec);
        if (ec) continue;
        const std::filesystem::path rel = full.lexically_relative(root);
        if (!rel.empty() && *rel.begin() != ".." && rel.is_relative()) return true;
    }
    return false;
}

namespace {

void pushProperties(lua_State* L, const TiledProperties& props) {
    lua_createtable(L, 0, int(props.size()));
    for (const auto& [name, p] : props) {
        if (p.type == "bool") lua_pushboolean(L, p.asBool());
        else if (p.type == "int" || p.type == "float" || p.type == "object") lua_pushnumber(L, p.asNumber());
        else lua_pushstring(L, p.value.c_str());
        lua_setfield(L, -2, name.c_str());
    }
}

const TiledProperty* prop(const TiledProperties& props, const char* name) {
    const auto it = props.find(name);
    return it == props.end() ? nullptr : &it->second;
}

} // namespace

// twod.tiled(file [, {tile = 1, origin = Vec(0, 0), z = 0}]) -> map info, or nil and why
int ScriptTwoD::tiled(lua_State* L, const std::string& source) {
    const std::string file = luaL_checkstring(L, 1);
    const bool hasOpts = lua_istable(L, 2);
    const float unit = hasOpts ? std::max(0.001f, ScriptVM::fieldNumber(L, 2, "tile", 1.0f)) : 1.0f;
    const glm::vec2 origin = hasOpts ? vec2Field(L, 2, "origin", glm::vec2(0.0f)) : glm::vec2(0.0f);
    const float baseZ = hasOpts ? ScriptVM::fieldNumber(L, 2, "z", 0.0f) : 0.0f;
    auto fail = [L](const std::string& why) {
        lua_pushnil(L);
        lua_pushstring(L, why.c_str());
        return 2;
    };
    if (!plainPath(file)) return luaL_error(L, "twod.tiled: '%s' must be a relative path inside the game's folder", file.c_str());
    std::filesystem::path path;
    std::error_code ec;
    for (const std::filesystem::path& dir : searchDirs)
        if (std::filesystem::is_regular_file(dir / file, ec)) {
            path = dir / file;
            break;
        }
    if (path.empty()) return fail("no map '" + file + "' in the game's folders");
    // The map and its tilesets are read only from inside the game's folders.
    const TiledReader read = [this](const std::filesystem::path& p) -> std::optional<std::string> {
        std::error_code e;
        if (!inGameFolder(p) || !std::filesystem::is_regular_file(p, e) || std::filesystem::file_size(p, e) > (64u << 20)) return std::nullopt;
        isolation::ifstream in(p, std::ios::binary);
        if (!in) return std::nullopt;
        return std::string(std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>());
    };
    TiledMap map;
    std::string error;
    if (!loadTiledMap(path, read, map, error)) return fail(file + ": " + error);
    const bool iso = map.orientation == "isometric";
    if (!iso && map.tileWidth != map.tileHeight) return fail(file + ": tiles must be square (this map's are " + std::to_string(map.tileWidth) + "x" + std::to_string(map.tileHeight) + ")");
    const float px = unit / float(map.tileWidth); // world units per pixel
    // An isometric map's picture is (w + h) diamonds wide and half that tall; its top-left is where the map's top-left would be.
    const float top = iso ? float(map.width + map.height) * float(map.tileHeight) * 0.5f * px : float(map.y + map.height) * unit;
    // Tiled's pixels (y down, from cell 0) to the world (y up, the map's bottom-left at origin).
    auto world = [&](glm::vec2 p, const glm::vec2& offset) {
        p += offset;
        return origin + glm::vec2(p.x * px - float(map.x) * unit, top - p.y * px);
    };

    // An object's place: an isometric map counts its objects in units where a cell is tileHeight square, and turns them into the diamond picture.
    auto objectWorld = [&](glm::vec2 p, const glm::vec2& offset) {
        if (iso) {
            const float tw = float(map.tileWidth), th = float(map.tileHeight);
            p = glm::vec2((p.x - p.y) * tw / (2.0f * th) + float(map.height) * tw * 0.5f, (p.x + p.y) * 0.5f);
        }
        return world(p, offset);
    };

    // An atlas per tileset (cells cut from its image, gaps and all).
    std::vector<int> atlasOf(map.tilesets.size(), -1);
    for (size_t i = 0; i < map.tilesets.size(); ++i) {
        const TiledTileset& ts = map.tilesets[i];
        if (ts.image.empty()) continue; // a collection of images: its tiles aren't drawn
        if (!inGameFolder(ts.image) || !std::filesystem::is_regular_file(ts.image, ec)) return fail(file + ": tileset '" + ts.name + "' image '" + ts.image.filename().string() + "' is not in the game's folders");
        Atlas a;
        a.name = file + ":" + ts.name;
        a.path = ts.image.string();
        a.source = source;
        a.tileW = ts.tileWidth;
        a.tileH = ts.tileHeight;
        a.margin = ts.margin;
        a.spacing = ts.spacing;
        a.width = ts.imageWidth;
        a.height = ts.imageHeight;
        a.columns = std::max(1, ts.columns > 0 ? ts.columns : (ts.imageWidth - 2 * ts.margin + ts.spacing) / std::max(1, ts.tileWidth + ts.spacing));
        a.rows = std::max(1, ts.tileCount > 0 ? (ts.tileCount + a.columns - 1) / a.columns : (ts.imageHeight - 2 * ts.margin + ts.spacing) / std::max(1, ts.tileHeight + ts.spacing));
        a.pixel = !(prop(ts.properties, "smooth") && prop(ts.properties, "smooth")->asBool());
        if (const TiledProperty* normal = prop(ts.properties, "normal"); normal && !normal->value.empty()) {
            // Relative to the tileset's image (beside it, as a normal map usually is); never outside the game's folders.
            const std::filesystem::path n = ts.image.parent_path() / normal->value;
            if (std::filesystem::path(normal->value).has_root_path()) return fail(file + ": tileset '" + ts.name + "' normal map '" + normal->value + "' must be a relative path");
            if (!inGameFolder(n) || !std::filesystem::is_regular_file(n, ec)) return fail(file + ": tileset '" + ts.name + "' normal map '" + normal->value + "' is not in the game's folders");
            a.normal = n.string();
        }
        atlasOf[i] = addAtlas(std::move(a));
    }

    lua_createtable(L, 0, 8);
    const int result = lua_gettop(L);
    lua_createtable(L, 0, 0);
    const int layersT = lua_gettop(L);
    lua_createtable(L, 0, 0);
    const int mapsT = lua_gettop(L);
    int mapCount = 0;
    lua_createtable(L, 0, 0);
    const int objectsT = lua_gettop(L);
    int objectCount = 0;
    // Saved object edits for this map file (tilemap_edits.json "objects"): where objects were moved to, which were deleted, which were added.
    struct ObjectEdit {
        int id = 0;
        glm::vec2 pos{0.0f};
        bool deleted = false, added = false;
        std::string name, type, layer;
    };
    std::vector<ObjectEdit> objectEdits;
    const std::string fileName = std::filesystem::path(file).filename().string();
    if (std::error_code eec; std::filesystem::is_regular_file(mapEditsFile(), eec)) {
        try {
            isolation::ifstream in(mapEditsFile());
            const nlohmann::json j = nlohmann::json::parse(in);
            for (const auto& e : j.value("objects", nlohmann::json::array())) {
                if (e.value("file", "") != fileName) continue;
                ObjectEdit x;
                x.id = e.value("id", 0);
                const auto pos = e.value("pos", std::vector<float>{});
                if (pos.size() == 2) x.pos = { pos[0], pos[1] };
                x.deleted = e.value("deleted", false);
                if (e.contains("added")) {
                    x.added = true;
                    x.name = e["added"].value("name", "");
                    x.type = e["added"].value("type", "");
                    x.layer = e["added"].value("layer", "");
                }
                objectEdits.push_back(std::move(x));
            }
        } catch (const std::exception& e) {
            log::get("ScriptTwoD")->warn("{}: {}", mapEditsFile().string(), e.what());
        }
    }
    std::string objectLayerName;

    for (size_t li = 0; li < map.layers.size(); ++li) {
        const TiledLayer& l = map.layers[li];
        const float z = prop(l.properties, "z") ? float(prop(l.properties, "z")->asNumber()) : baseZ + float(li) * 0.01f;
        const glm::vec2 offset = l.offset;
        if (l.kind == TiledLayer::Kind::Tiles) {
            // One tilemap per tileset the layer uses (each draws from its own atlas).
            const TiledProperty* layerSolid = prop(l.properties, "solid");
            std::vector<int> ids;
            for (size_t ti = 0; ti < map.tilesets.size(); ++ti) {
                const TiledTileset& ts = map.tilesets[ti];
                const uint32_t next = ti + 1 < map.tilesets.size() ? uint32_t(map.tilesets[ti + 1].firstGid) : 0xFFFFFFFFu;
                MapLayer m;
                m.id = m_next;
                m.source = source;
                m.atlas = atlasOf[ti];
                const glm::vec2 corner = world(glm::vec2(float(l.x), float(l.y + l.height)) * float(map.tileWidth), offset);
                m.map = Tilemap(l.width, l.height, unit, corner);
                if (iso) {
                    m.isoCell = { float(map.tileWidth), float(map.tileHeight) };
                    m.isoPx = px;
                    m.isoBase = origin + glm::vec2(0.0f, top) + glm::vec2(offset.x, -offset.y) * px;
                }
                bool any = false, anyCollision = false;
                std::vector<uint8_t> seen(size_t(std::max(ts.tileCount, 1)) + 1, 0);
                for (int j = 0; j < l.height; ++j)
                    for (int i = 0; i < l.width; ++i) {
                        const uint32_t raw = l.gids[size_t(j) * size_t(l.width) + size_t(i)];
                        const uint32_t gid = tiledGid(raw);
                        if (gid < uint32_t(ts.firstGid) || gid >= next) continue;
                        const uint32_t local = gid - uint32_t(ts.firstGid);
                        if (local + 1 > 65535u) continue;
                        const int y = l.height - 1 - j;
                        m.map.set(i, y, uint16_t(local + 1));
                        m.map.setFlip(i, y, uint8_t(((raw & kTiledFlipH) ? 1 : 0) | ((raw & kTiledFlipV) ? 2 : 0) | ((raw & kTiledFlipD) ? 4 : 0)));
                        any = true;
                        if (local < seen.size()) seen[local] = 1;
                    }
                if (!any) continue;
                // What each tile is: tileset properties solid / oneway / slope = "left,right", collision shapes.
                for (const auto& [local, tile] : ts.tiles) {
                    if (local < 0 || local + 1 > 65535) continue;
                    const uint16_t t = uint16_t(local + 1);
                    const TiledProperty* slope = prop(tile.properties, "slope");
                    const TiledProperty* solid = prop(tile.properties, "solid");
                    const TiledProperty* oneway = prop(tile.properties, "oneway");
                    if (slope) {
                        const size_t comma = slope->value.find(',');
                        if (comma != std::string::npos) {
                            TiledProperty a{ "float", slope->value.substr(0, comma) }, b{ "float", slope->value.substr(comma + 1) };
                            m.map.setSlope(t, float(a.asNumber()), float(b.asNumber()));
                        }
                    }
                    if (oneway && oneway->asBool()) m.map.setOneWay(t, true);
                    if (solid) m.map.setSolid(t, solid->asBool());
                    if ((solid && solid->asBool()) || slope || (oneway && oneway->asBool()) || tile.collision) anyCollision = anyCollision || (size_t(local) < seen.size() && seen[size_t(local)]);
                    if (!tile.animation.empty()) {
                        Tilemap::Animation anim;
                        for (const TiledTileset::Frame& f : tile.animation) {
                            anim.frames.push_back(uint16_t(std::clamp(f.tile + 1, 1, 65535)));
                            anim.seconds.push_back(float(f.ms) / 1000.0f);
                        }
                        m.map.setAnimation(t, std::move(anim));
                    }
                }
                // Which tiles collide: a layer with solid = true, every tile (unless
                // the tile says solid = false); one without the property, only tiles
                // that say how they collide; solid = false, none.
                if (layerSolid) {
                    m.collides = layerSolid->asBool();
                } else {
                    m.collides = anyCollision && l.parallax == glm::vec2(1.0f);
                    if (m.collides)
                        for (uint32_t local = 0; local < seen.size(); ++local) {
                            if (!seen[local]) continue;
                            const auto it = ts.tiles.find(int(local));
                            const bool says = it != ts.tiles.end() &&
                                              (prop(it->second.properties, "solid") || prop(it->second.properties, "slope") || it->second.collision ||
                                               (prop(it->second.properties, "oneway") && prop(it->second.properties, "oneway")->asBool()));
                            if (!says) m.map.setSolid(uint16_t(local + 1), false);
                        }
                }
                if (iso) {
                    // The grid is not turned: characters (which step through grid cells) don't collide with it, but rigid bodies
                    // and the light edges follow the diamonds that are drawn (Tilemap::setIsometric).
                    m.isoSolid = m.collides;
                    m.collides = false;
                    m.map.setIsometric(m.isoCell, m.isoBase, m.isoPx);
                }
                m.z = z;
                m.parallax = l.parallax.x;
                m.visible = l.visible;
                m.tint = srgbToLinear(l.tint) * glm::vec4(1.0f, 1.0f, 1.0f, l.opacity);
                ++m_next;
                ids.push_back(m.id);
                addMap(std::move(m));
                m_active = true;
            }
            lua_createtable(L, 0, 3);
            lua_createtable(L, int(ids.size()), 0);
            for (size_t k = 0; k < ids.size(); ++k) {
                lua_pushinteger(L, ids[k]);
                lua_rawseti(L, -2, int(k + 1));
                lua_pushinteger(L, ids[k]);
                lua_rawseti(L, mapsT, ++mapCount);
            }
            lua_setfield(L, -2, "maps");
            lua_pushnumber(L, static_cast<lua_Number>(z));
            lua_setfield(L, -2, "z");
            pushProperties(L, l.properties);
            lua_setfield(L, -2, "props");
            lua_setfield(L, layersT, l.name.c_str());
        } else if (l.kind == TiledLayer::Kind::Objects) {
            objectLayerName = l.name;
            for (const TiledObject& o : l.objects) {
                // Where the editor left it (moved, deleted), and the editor's record of it.
                const float rad0 = o.rotation * 3.14159265358979f / 180.0f, c0 = std::cos(rad0), s0 = std::sin(rad0);
                const glm::vec2 c0local = o.point ? glm::vec2(0.0f) : glm::vec2(o.width * 0.5f, o.gid ? -o.height * 0.5f : o.height * 0.5f);
                const glm::vec2 home = objectWorld(glm::vec2(o.x, o.y) + glm::vec2(c0local.x * c0 - c0local.y * s0, c0local.x * s0 + c0local.y * c0), offset);
                ObjectMark mark;
                mark.id = o.id;
                mark.name = o.name;
                mark.type = o.type;
                mark.layer = l.name;
                mark.file = fileName;
                mark.source = source;
                mark.position = mark.home = home;
                mark.size = glm::vec2(o.width, o.height) * px;
                mark.point = o.point;
                mark.ellipse = o.ellipse;
                for (const ObjectEdit& e : objectEdits)
                    if (!e.added && e.id == o.id) {
                        mark.position = e.pos;
                        mark.deleted = e.deleted;
                    }
                const glm::vec2 shift = mark.position - home;
                const bool gone = mark.deleted;
                m_objects.push_back(std::move(mark));
                if (gone) continue;
                lua_createtable(L, 0, 12);
                lua_pushinteger(L, o.id);
                lua_setfield(L, -2, "id");
                lua_pushstring(L, o.name.c_str());
                lua_setfield(L, -2, "name");
                lua_pushstring(L, o.type.c_str());
                lua_setfield(L, -2, "type");
                lua_pushstring(L, l.name.c_str());
                lua_setfield(L, -2, "layer");
                // Tiled turns an object clockwise about its x, y (top-left; a tile object's bottom-left).
                const float rad = o.rotation * 3.14159265358979f / 180.0f, c = std::cos(rad), sn = std::sin(rad);
                auto turned = [&](glm::vec2 local) { return glm::vec2(o.x, o.y) + glm::vec2(local.x * c - local.y * sn, local.x * sn + local.y * c); };
                const glm::vec2 centre = o.point ? glm::vec2(o.x, o.y) : turned(glm::vec2(o.width * 0.5f, o.gid ? -o.height * 0.5f : o.height * 0.5f));
                ScriptVM::pushVec3(L, glm::vec3(objectWorld(centre, offset) + shift, 0.0f));
                lua_setfield(L, -2, "pos");
                ScriptVM::pushVec3(L, glm::vec3(o.width * px, o.height * px, 0.0f));
                lua_setfield(L, -2, "size");
                lua_pushnumber(L, static_cast<lua_Number>(-rad));
                lua_setfield(L, -2, "rotation");
                lua_pushboolean(L, o.point);
                lua_setfield(L, -2, "point");
                lua_pushboolean(L, o.ellipse);
                lua_setfield(L, -2, "ellipse");
                lua_pushboolean(L, o.visible);
                lua_setfield(L, -2, "visible");
                for (const auto& [key, pts] : { std::pair<const char*, const std::vector<glm::vec2>*>{ "polygon", &o.polygon }, { "polyline", &o.polyline } }) {
                    if (pts->empty()) continue;
                    lua_createtable(L, int(pts->size()), 0);
                    for (size_t k = 0; k < pts->size(); ++k) {
                        ScriptVM::pushVec3(L, glm::vec3(objectWorld(turned((*pts)[k]), offset) + shift, 0.0f));
                        lua_rawseti(L, -2, int(k + 1));
                    }
                    lua_setfield(L, -2, key);
                }
                if (o.gid) {
                    if (const TiledTileset* ts = map.tilesetFor(o.gid)) {
                        const size_t ti = size_t(ts - map.tilesets.data());
                        if (atlasOf[ti] >= 0) {
                            lua_pushstring(L, m_atlases[size_t(atlasOf[ti])].name.c_str());
                            lua_setfield(L, -2, "atlas");
                        }
                        lua_pushinteger(L, lua_Integer(tiledGid(o.gid) - uint32_t(ts->firstGid)));
                        lua_setfield(L, -2, "frame");
                        lua_pushboolean(L, (o.gid & kTiledFlipH) != 0);
                        lua_setfield(L, -2, "flip");
                    }
                }
                if (!o.text.empty()) {
                    lua_pushstring(L, o.text.c_str());
                    lua_setfield(L, -2, "text");
                }
                pushProperties(L, o.properties);
                lua_setfield(L, -2, "props");
                lua_rawseti(L, objectsT, ++objectCount);
            }
        } else {
            log::get("TwoD")->info("twod.tiled: {}: image layer '{}' is not drawn (use twod.sprite with its image)", file, l.name);
        }
    }
    for (const ObjectEdit& e : objectEdits) { // objects added in the editor: point objects on the map's object layer
        if (!e.added) continue;
        ObjectMark mark;
        mark.id = e.id;
        mark.name = e.name;
        mark.type = e.type;
        mark.layer = e.layer.empty() ? objectLayerName : e.layer;
        mark.file = fileName;
        mark.source = source;
        mark.position = mark.home = e.pos;
        mark.point = true;
        mark.added = true;
        mark.deleted = e.deleted;
        m_objects.push_back(mark);
        if (e.deleted) continue;
        lua_createtable(L, 0, 8);
        lua_pushinteger(L, e.id);
        lua_setfield(L, -2, "id");
        lua_pushstring(L, e.name.c_str());
        lua_setfield(L, -2, "name");
        lua_pushstring(L, e.type.c_str());
        lua_setfield(L, -2, "type");
        lua_pushstring(L, mark.layer.c_str());
        lua_setfield(L, -2, "layer");
        ScriptVM::pushVec3(L, glm::vec3(e.pos, 0.0f));
        lua_setfield(L, -2, "pos");
        ScriptVM::pushVec3(L, glm::vec3(0.0f));
        lua_setfield(L, -2, "size");
        lua_pushnumber(L, 0.0);
        lua_setfield(L, -2, "rotation");
        lua_pushboolean(L, 1);
        lua_setfield(L, -2, "point");
        lua_pushboolean(L, 0);
        lua_setfield(L, -2, "ellipse");
        lua_pushboolean(L, 1);
        lua_setfield(L, -2, "visible");
        lua_createtable(L, 0, 0);
        lua_setfield(L, -2, "props");
        lua_rawseti(L, objectsT, ++objectCount);
    }
    lua_pushvalue(L, layersT);
    lua_setfield(L, result, "layers");
    lua_pushvalue(L, mapsT);
    lua_setfield(L, result, "maps");
    lua_pushvalue(L, objectsT);
    lua_setfield(L, result, "objects");
    lua_settop(L, result);
    pushProperties(L, map.properties);
    lua_setfield(L, result, "props");
    lua_pushnumber(L, static_cast<lua_Number>(float(map.width) * unit));
    lua_setfield(L, result, "width");
    lua_pushnumber(L, static_cast<lua_Number>(float(map.height) * unit));
    lua_setfield(L, result, "height");
    lua_pushnumber(L, static_cast<lua_Number>(unit));
    lua_setfield(L, result, "tile");
    ScriptVM::pushVec3(L, glm::vec3(origin, 0.0f));
    lua_setfield(L, result, "origin");
    if (map.background) {
        lua_createtable(L, 4, 0);
        for (int k = 0; k < 4; ++k) {
            lua_pushnumber(L, static_cast<lua_Number>(srgbToLinear(*map.background)[k]));
            lua_rawseti(L, -2, k + 1);
        }
        lua_setfield(L, result, "background");
    }
    return 1;
}

namespace {

// An LDtk field as Lua: numbers, booleans, text, points as world positions, arrays as lists.
void pushLdtkField(lua_State* L, const LdtkField& f, const std::function<glm::vec2(glm::ivec2)>& cell) {
    if (f.null) {
        lua_pushnil(L);
    } else if (!f.items.empty() || f.type.rfind("Array<", 0) == 0) {
        lua_createtable(L, int(f.items.size()), 0);
        for (size_t i = 0; i < f.items.size(); ++i) {
            pushLdtkField(L, f.items[i], cell);
            lua_rawseti(L, -2, int(i + 1));
        }
    } else if (f.point) {
        ScriptVM::pushVec3(L, glm::vec3(cell(*f.point), 0.0f));
    } else if (f.type == "Bool") {
        lua_pushboolean(L, f.flag);
    } else if (f.type == "Int" || f.type == "Float") {
        lua_pushnumber(L, f.number);
    } else {
        lua_pushstring(L, f.text.c_str());
    }
}

void pushLdtkFields(lua_State* L, const LdtkFields& fields, const std::function<glm::vec2(glm::ivec2)>& cell) {
    lua_createtable(L, 0, int(fields.size()));
    for (const auto& [name, f] : fields) {
        pushLdtkField(L, f, cell);
        lua_setfield(L, -2, name.c_str());
    }
}

std::string lower(std::string s) {
    for (char& c : s) c = char(std::tolower(static_cast<unsigned char>(c)));
    return s;
}

} // namespace

// twod.ldtk(file [, {level = name or index, tile = 1, origin = Vec(0, 0), z = 0, passable = {names}}]) -> level info, or nil and why
int ScriptTwoD::ldtk(lua_State* L, const std::string& source) {
    const std::string file = luaL_checkstring(L, 1);
    const bool hasOpts = lua_istable(L, 2);
    const float unit = hasOpts ? std::max(0.001f, ScriptVM::fieldNumber(L, 2, "tile", 1.0f)) : 1.0f;
    const glm::vec2 origin = hasOpts ? vec2Field(L, 2, "origin", glm::vec2(0.0f)) : glm::vec2(0.0f);
    const float baseZ = hasOpts ? ScriptVM::fieldNumber(L, 2, "z", 0.0f) : 0.0f;
    std::vector<std::string> passable;
    std::string levelName;
    int levelIndex = 1;
    if (hasOpts) {
        lua_getfield(L, 2, "passable");
        if (lua_istable(L, -1))
            for (int i = 1; i <= 256; ++i) {
                lua_rawgeti(L, -1, i);
                const bool more = lua_isstring(L, -1);
                if (more) passable.push_back(lower(lua_tostring(L, -1)));
                lua_pop(L, 1);
                if (!more) break;
            }
        lua_pop(L, 1);
        lua_getfield(L, 2, "level");
        if (lua_type(L, -1) == LUA_TSTRING) levelName = lua_tostring(L, -1);
        else if (lua_isnumber(L, -1)) levelIndex = int(lua_tointeger(L, -1));
        lua_pop(L, 1);
    }
    auto fail = [L](const std::string& why) {
        lua_pushnil(L);
        lua_pushstring(L, why.c_str());
        return 2;
    };
    if (!plainPath(file)) return luaL_error(L, "twod.ldtk: '%s' must be a relative path inside the game's folder", file.c_str());
    std::filesystem::path path;
    std::error_code ec;
    for (const std::filesystem::path& dir : searchDirs)
        if (std::filesystem::is_regular_file(dir / file, ec)) {
            path = dir / file;
            break;
        }
    if (path.empty()) return fail("no LDtk project '" + file + "' in the game's folders");
    const TiledReader read = [this](const std::filesystem::path& p) -> std::optional<std::string> {
        std::error_code e;
        if (!inGameFolder(p) || !std::filesystem::is_regular_file(p, e) || std::filesystem::file_size(p, e) > (64u << 20)) return std::nullopt;
        isolation::ifstream in(p, std::ios::binary);
        if (!in) return std::nullopt;
        return std::string(std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>());
    };
    LdtkProject project;
    std::string error;
    if (!loadLdtk(path, read, project, error)) return fail(file + ": " + error);
    const LdtkLevel* level = nullptr;
    if (!levelName.empty()) {
        for (const LdtkLevel& lv : project.levels)
            if (lv.identifier == levelName) level = &lv;
        if (!level) return fail(file + ": no level '" + levelName + "'");
    } else {
        if (levelIndex < 1 || levelIndex > int(project.levels.size())) return fail(file + ": no level " + std::to_string(levelIndex) + " (it has " + std::to_string(project.levels.size()) + ")");
        level = &project.levels[size_t(levelIndex - 1)];
    }
    const float px = unit / float(project.defaultGridSize); // world units per pixel
    const float levelH = float(level->height);
    auto world = [&](const glm::vec2& p) { return origin + glm::vec2(p.x * px, (levelH - p.y) * px); };
    auto cellCentre = [&](glm::ivec2 c) { return world((glm::vec2(c) + 0.5f) * float(project.defaultGridSize)); };

    // An atlas per tileset (only those a layer or an entity uses get drawn).
    std::map<int, int> atlasOf;
    for (const LdtkTileset& ts : project.tilesets) {
        if (ts.image.empty()) continue;
        if (!inGameFolder(ts.image) || !std::filesystem::is_regular_file(ts.image, ec)) continue; // reported when a layer needs it
        Atlas a;
        a.name = file + ":" + ts.identifier;
        a.path = ts.image.string();
        a.source = source;
        a.tileW = a.tileH = ts.gridSize;
        a.margin = ts.padding;
        a.spacing = ts.spacing;
        a.width = ts.width;
        a.height = ts.height;
        a.columns = ts.columns;
        a.rows = ts.rows;
        // A normal map beside the image, named as the image with _n (tiles.png: tiles_n.png).
        const std::filesystem::path normal = ts.image.parent_path() / (ts.image.stem().string() + "_n" + ts.image.extension().string());
        if (std::filesystem::is_regular_file(normal, ec) && inGameFolder(normal)) a.normal = normal.string();
        atlasOf[ts.uid] = addAtlas(std::move(a));
    }

    // Every tile layer's tileset can be drawn, before anything is made.
    for (const LdtkLayer& l : level->layers)
        if (!l.tiles.empty() && !atlasOf.count(l.tilesetUid)) {
            const LdtkTileset* set = project.tileset(l.tilesetUid);
            return fail(file + ": layer '" + l.identifier + "' uses tileset '" + (set ? set->identifier : std::to_string(l.tilesetUid)) + "', whose image is not in the game's folders");
        }

    lua_createtable(L, 0, 12);
    const int result = lua_gettop(L);
    lua_createtable(L, 0, 0);
    const int layersT = lua_gettop(L);
    lua_createtable(L, 0, 0);
    const int mapsT = lua_gettop(L);
    int mapCount = 0;
    lua_createtable(L, 0, 0);
    const int objectsT = lua_gettop(L);
    int objectCount = 0;

    for (size_t li = 0; li < level->layers.size(); ++li) {
        const LdtkLayer& l = level->layers[li];
        const float z = baseZ + float(li) * 0.01f;
        const float ts = float(l.gridSize) * px;
        // The layer's bottom-left corner in the world (LDtk's offsets are pixels, y down).
        const glm::vec2 corner = world(glm::vec2(l.offset) + glm::vec2(0.0f, float(l.rows * l.gridSize)));
        std::vector<int> ids;
        auto addLayer = [&](MapLayer&& m) {
            m.id = m_next++;
            m.source = source;
            m.z = z;
            m.visible = l.visible;
            m.tint = glm::vec4(1.0f, 1.0f, 1.0f, l.opacity);
            ids.push_back(m.id);
            addMap(std::move(m));
            m_active = true;
        };
        if (l.kind == LdtkLayer::Kind::IntGrid && l.columns > 0 && l.rows > 0) {
            // What collides: every value, but for passable ones; "oneway"/"platform" are one-way,
            // "ramp_up"/"ramp_down" 45-degree slopes. Not drawn (its auto-tiles are).
            MapLayer m;
            m.map = Tilemap(l.columns, l.rows, ts, corner);
            bool any = false;
            for (int j = 0; j < l.rows; ++j)
                for (int i = 0; i < l.columns; ++i) {
                    const int v = l.intGrid[size_t(j) * size_t(l.columns) + size_t(i)];
                    if (v <= 0 || v > 65535) continue;
                    m.map.set(i, l.rows - 1 - j, uint16_t(v));
                    any = true;
                }
            for (const auto& [value, name] : l.intGridNames) {
                if (value <= 0 || value > 65535) continue;
                const std::string n = lower(name);
                const uint16_t t = uint16_t(value);
                if (std::find(passable.begin(), passable.end(), n) != passable.end()) m.map.setSolid(t, false);
                if (n == "oneway" || n == "one_way" || n == "platform") m.map.setOneWay(t, true);
                if (n == "ramp_up" || n == "slope_up") m.map.setSlope(t, 0.0f, 1.0f);
                if (n == "ramp_down" || n == "slope_down") m.map.setSlope(t, 1.0f, 0.0f);
            }
            if (any) {
                m.collides = true;
                addLayer(std::move(m));
                m_maps.back().visible = false; // collision only
            }
        }
        if (!l.tiles.empty()) {
            const auto atlas = atlasOf.find(l.tilesetUid); // there: checked before anything was made
            // Tiles stack where auto-layer rules overlap: one tilemap per depth.
            std::vector<MapLayer> stack;
            for (const LdtkTile& t : l.tiles) {
                const int i = t.px.x / l.gridSize, j = t.px.y / l.gridSize;
                if (i < 0 || j < 0 || i >= l.columns || j >= l.rows || t.id < 0 || t.id >= 65535) continue;
                const int y = l.rows - 1 - j;
                size_t d = 0;
                while (d < stack.size() && stack[d].map.at(i, y) != 0) ++d;
                if (d == stack.size()) {
                    MapLayer m;
                    m.map = Tilemap(l.columns, l.rows, ts, corner);
                    m.atlas = atlas->second;
                    m.collides = false; // art: the IntGrid values collide
                    stack.push_back(std::move(m));
                }
                stack[d].map.set(i, y, uint16_t(t.id + 1));
                stack[d].map.setFlip(i, y, t.flip);
            }
            for (MapLayer& m : stack) addLayer(std::move(m));
        }
        for (const LdtkEntity& e : l.entities) {
            lua_createtable(L, 0, 12);
            lua_pushstring(L, e.iid.c_str());
            lua_setfield(L, -2, "iid");
            lua_pushstring(L, e.identifier.c_str());
            lua_setfield(L, -2, "name");
            lua_pushstring(L, e.identifier.c_str());
            lua_setfield(L, -2, "type");
            lua_pushstring(L, l.identifier.c_str());
            lua_setfield(L, -2, "layer");
            const glm::vec2 size(float(e.width), float(e.height));
            const glm::vec2 topLeft = glm::vec2(e.px + l.offset) - e.pivot * size;
            ScriptVM::pushVec3(L, glm::vec3(world(topLeft + size * 0.5f), 0.0f));
            lua_setfield(L, -2, "pos");
            ScriptVM::pushVec3(L, glm::vec3(size * px, 0.0f));
            lua_setfield(L, -2, "size");
            lua_createtable(L, int(e.tags.size()), 0);
            for (size_t k = 0; k < e.tags.size(); ++k) {
                lua_pushstring(L, e.tags[k].c_str());
                lua_rawseti(L, -2, int(k + 1));
            }
            lua_setfield(L, -2, "tags");
            if (e.tileId >= 0)
                if (const auto atlas = atlasOf.find(e.tilesetUid); atlas != atlasOf.end()) {
                    lua_pushstring(L, m_atlases[size_t(atlas->second)].name.c_str());
                    lua_setfield(L, -2, "atlas");
                    lua_pushinteger(L, e.tileId);
                    lua_setfield(L, -2, "frame");
                }
            pushLdtkFields(L, e.fields, cellCentre);
            lua_setfield(L, -2, "props");
            lua_rawseti(L, objectsT, ++objectCount);
        }
        if (l.kind != LdtkLayer::Kind::Entities) {
            lua_createtable(L, 0, 2);
            lua_createtable(L, int(ids.size()), 0);
            for (size_t k = 0; k < ids.size(); ++k) {
                lua_pushinteger(L, ids[k]);
                lua_rawseti(L, -2, int(k + 1));
                lua_pushinteger(L, ids[k]);
                lua_rawseti(L, mapsT, ++mapCount);
            }
            lua_setfield(L, -2, "maps");
            lua_pushnumber(L, static_cast<lua_Number>(z));
            lua_setfield(L, -2, "z");
            lua_setfield(L, layersT, l.identifier.c_str());
        }
    }
    lua_pushvalue(L, layersT);
    lua_setfield(L, result, "layers");
    lua_pushvalue(L, mapsT);
    lua_setfield(L, result, "maps");
    lua_pushvalue(L, objectsT);
    lua_setfield(L, result, "objects");
    lua_settop(L, result);
    pushLdtkFields(L, level->fields, cellCentre);
    lua_setfield(L, result, "props");
    lua_pushstring(L, level->identifier.c_str());
    lua_setfield(L, result, "level");
    lua_createtable(L, int(project.levels.size()), 0);
    for (size_t k = 0; k < project.levels.size(); ++k) {
        lua_pushstring(L, project.levels[k].identifier.c_str());
        lua_rawseti(L, -2, int(k + 1));
    }
    lua_setfield(L, result, "levels");
    ScriptVM::pushVec3(L, glm::vec3(float(level->worldX) * px, -float(level->worldY + level->height) * px, 0.0f));
    lua_setfield(L, result, "worldPos");
    lua_pushnumber(L, static_cast<lua_Number>(float(level->width) * px));
    lua_setfield(L, result, "width");
    lua_pushnumber(L, static_cast<lua_Number>(levelH * px));
    lua_setfield(L, result, "height");
    lua_pushnumber(L, static_cast<lua_Number>(unit));
    lua_setfield(L, result, "tile");
    ScriptVM::pushVec3(L, glm::vec3(origin, 0.0f));
    lua_setfield(L, result, "origin");
    if (level->background) {
        lua_createtable(L, 4, 0);
        for (int k = 0; k < 4; ++k) {
            lua_pushnumber(L, static_cast<lua_Number>(srgbToLinear(*level->background)[k]));
            lua_rawseti(L, -2, k + 1);
        }
        lua_setfield(L, result, "background");
    }
    return 1;
}

namespace {

// A piece of art inside the game's folders, whole (plain or from a sealed bundle); nothing when it can't be read or is too big.
std::optional<std::vector<uint8_t>> readBytes(const std::filesystem::path& p, size_t most) {
    std::error_code e;
    if (!std::filesystem::is_regular_file(p, e)) return std::nullopt;
    std::vector<uint8_t> bytes;
    if (!cooked::readAssetFile(p.string(), bytes) || bytes.size() > most) return std::nullopt;
    return bytes;
}

} // namespace

// twod.aseprite(name, file [, {smooth = false, normal = "hero_n.aseprite" or ".png"}]) -> {atlas, frames, width, height, seconds, tags}, or nil and why
int ScriptTwoD::aseprite(lua_State* L, const std::string& source) {
    const std::string name = luaL_checkstring(L, 1), file = luaL_checkstring(L, 2);
    if (!plainPath(file)) return luaL_error(L, "twod.aseprite: '%s' must be a relative path inside the game's folder", file.c_str());
    const bool hasOpts = lua_istable(L, 3);
    const std::string normalFile = hasOpts ? ScriptVM::fieldString(L, 3, "normal", "") : std::string();
    if (!normalFile.empty() && !plainPath(normalFile)) return luaL_error(L, "twod.aseprite: normal map '%s' must be a relative path inside the game's folder", normalFile.c_str());
    auto fail = [L](const std::string& why) {
        lua_pushnil(L);
        lua_pushstring(L, why.c_str());
        return 2;
    };
    auto find = [this](const std::string& f) {
        std::error_code ec;
        for (const std::filesystem::path& dir : searchDirs)
            if (std::filesystem::is_regular_file(dir / f, ec)) return dir / f;
        return std::filesystem::path();
    };
    const std::filesystem::path path = find(file);
    if (path.empty()) return fail("no sprite '" + file + "' in the game's folders");
    const std::optional<std::vector<uint8_t>> bytes = readBytes(path, size_t(64) << 20);
    if (!bytes) return fail(file + ": can't read it (or it is over 64 MB)");
    AsepriteFile ase;
    std::string error;
    if (!readAseprite(*bytes, ase, error)) return fail(file + ": " + error);
    // Frames side by side, as many across as fit in 4096 pixels.
    const int columns = std::max(1, std::min(int(ase.frames.size()), 4096 / std::max(ase.width, 1)));
    int sheetW = 0, sheetH = 0;
    auto sheet = std::make_shared<std::vector<uint8_t>>(asepriteSheet(ase, columns, sheetW, sheetH));
    Atlas a;
    a.name = name;
    a.path = path.string();
    a.source = source;
    a.columns = columns;
    a.rows = std::max(1, (int(ase.frames.size()) + columns - 1) / columns);
    a.width = sheetW;
    a.height = sheetH;
    a.tileW = ase.width;
    a.tileH = ase.height;
    a.pixel = !(hasOpts && ScriptVM::fieldBool(L, 3, "smooth", false));
    a.pixels = sheet;
    if (!normalFile.empty()) {
        const std::filesystem::path np = find(normalFile);
        if (np.empty()) return fail("no normal map '" + normalFile + "' in the game's folders");
        const std::string ext = np.extension().string();
        if (ext == ".aseprite" || ext == ".ase") {
            const std::optional<std::vector<uint8_t>> nb = readBytes(np, size_t(64) << 20);
            AsepriteFile n;
            if (!nb || !readAseprite(*nb, n, error)) return fail(normalFile + ": " + (nb ? error : std::string("can't read it")));
            if (n.width != ase.width || n.height != ase.height || n.frames.size() != ase.frames.size())
                return fail(normalFile + ": its frames must match " + file + "'s (size and count)");
            int nw = 0, nh = 0;
            a.normalPixels = std::make_shared<std::vector<uint8_t>>(asepriteSheet(n, columns, nw, nh));
            a.normal = np.string();
        } else {
            a.normal = np.string(); // an image laid out as the sheet
        }
    }
    addAtlas(std::move(a));

    lua_createtable(L, 0, 8);
    lua_pushstring(L, name.c_str());
    lua_setfield(L, -2, "atlas");
    lua_pushinteger(L, lua_Integer(ase.frames.size()));
    lua_setfield(L, -2, "frames");
    lua_pushinteger(L, ase.width);
    lua_setfield(L, -2, "width");
    lua_pushinteger(L, ase.height);
    lua_setfield(L, -2, "height");
    lua_pushinteger(L, columns);
    lua_setfield(L, -2, "columns");
    lua_createtable(L, int(ase.frames.size()), 0);
    for (size_t i = 0; i < ase.frames.size(); ++i) {
        lua_pushnumber(L, double(ase.frames[i].ms) / 1000.0);
        lua_rawseti(L, -2, int(i + 1));
    }
    lua_setfield(L, -2, "seconds");
    // tags[name] = {frames, seconds, loop}: ready for twod.animate.
    lua_createtable(L, 0, int(ase.tags.size()));
    for (const AsepriteFile::Tag& tag : ase.tags) {
        const std::vector<int> seq = tag.sequence();
        lua_createtable(L, 0, 3);
        lua_createtable(L, int(seq.size()), 0);
        for (size_t i = 0; i < seq.size(); ++i) {
            lua_pushinteger(L, seq[i]);
            lua_rawseti(L, -2, int(i + 1));
        }
        lua_setfield(L, -2, "frames");
        lua_createtable(L, int(seq.size()), 0);
        for (size_t i = 0; i < seq.size(); ++i) {
            lua_pushnumber(L, double(ase.frames[size_t(seq[i])].ms) / 1000.0);
            lua_rawseti(L, -2, int(i + 1));
        }
        lua_setfield(L, -2, "seconds");
        lua_pushboolean(L, tag.repeat == 0);
        lua_setfield(L, -2, "loop");
        lua_setfield(L, -2, tag.name.c_str());
    }
    lua_setfield(L, -2, "tags");
    return 1;
}

void ScriptTwoD::bind(ScriptVM& vm) {
    auto src = [&vm] { return vm.currentSource(); };
    // The project's own tilemaps and tile pictures (twod_project.json) are there before any script runs: a script may name them at once.
    if (!m_projectLoaded && !searchDirs.empty()) {
        std::string why;
        if (!loadProject(&why)) log::get("ScriptTwoD")->warn("twod_project.json: {}", why);
    }
    // twod.camera(x, y [, height]): what the view looks at, `height` world units tall (12)
    vm.registerFunction("twod", "camera", [this](lua_State* L) {
        if (lua_gettop(L) >= 2) {
            m_camera = glm::vec2(float(luaL_checknumber(L, 1)), float(luaL_checknumber(L, 2)));
            m_cameraSet = true; // a script's camera wins over the project dungeon's own fit
            if (lua_gettop(L) >= 3) m_viewHeight = std::clamp(float(luaL_checknumber(L, 3)), 0.5f, 10000.0f);
        }
        lua_pushnumber(L, static_cast<lua_Number>(m_camera.x));
        lua_pushnumber(L, static_cast<lua_Number>(m_camera.y));
        lua_pushnumber(L, static_cast<lua_Number>(m_viewHeight));
        return 3;
    });
    // twod.bounds(minX, minY, maxX, maxY): the view never shows past this box of the world (a level's edges); twod.bounds() lifts it
    vm.registerFunction("twod", "bounds", [this](lua_State* L) {
        if (lua_gettop(L) == 0) {
            setCameraBounds(glm::vec2(1.0f), glm::vec2(-1.0f));
            return 0;
        }
        const glm::vec2 a(float(luaL_checknumber(L, 1)), float(luaL_checknumber(L, 2)));
        const glm::vec2 b(float(luaL_checknumber(L, 3)), float(luaL_checknumber(L, 4)));
        setCameraBounds(glm::min(a, b), glm::max(a, b));
        return 0;
    });
    // twod.background(r, g, b [, a]): fill the screen first (a 2D game over no 3D scene); a = 0 draws over the 3D view
    vm.registerFunction("twod", "background", [this](lua_State* L) {
        m_clear = glm::vec4(float(luaL_checknumber(L, 1)), float(luaL_checknumber(L, 2)), float(luaL_checknumber(L, 3)), float(luaL_optnumber(L, 4, 1.0)));
        m_backgroundSet = true;
        m_active = true;
        return 0;
    });
    // twod.atlas(name, image, columns, rows [, {smooth = true, normal = "image_n.png"}]) -> atlas name: a sprite sheet or tileset in the game's folder
    vm.registerFunction("twod", "atlas", [this, src](lua_State* L) {
        const std::string name = luaL_checkstring(L, 1), image = luaL_checkstring(L, 2);
        const int columns = std::max(1, int(luaL_checkinteger(L, 3))), rows = std::max(1, int(luaL_checkinteger(L, 4)));
        if (!plainPath(image)) return luaL_error(L, "twod.atlas: image '%s' must be a relative path inside the game's folder", image.c_str());
        std::filesystem::path found;
        std::error_code ec;
        // The script's folders, then the project's own folder and its assets/ (what Assets > Import and the 2D panel's Tile picture use).
        std::vector<std::filesystem::path> dirs = searchDirs;
        dirs.push_back(projectFolder());
        dirs.push_back(projectFolder() / "assets");
        // Where Import puts a picture (AssetImport: assets/textures/), so twod.atlas("hero", "hero.png") finds an imported
        // hero.png with no folder in front (G69: the lesson's imported pictures were not found).
        dirs.push_back(projectFolder() / "assets" / "textures");
        for (const std::filesystem::path& dir : dirs)
            if (std::filesystem::is_regular_file(dir / image, ec)) {
                found = dir / image;
                break;
            }
        if (found.empty()) {
            lua_pushnil(L);
            lua_pushfstring(L, "no image '%s' in the game's folders (scripts/, the game's folder, assets/ and assets/textures/, where Import puts pictures)",
                            image.c_str());
            return 2;
        }
        Atlas a;
        a.name = name;
        a.path = found.string();
        a.source = src();
        a.columns = columns;
        a.rows = rows;
        if (int pw = 0, ph = 0, pn = 0; assetImageInfo(found.string(), &pw, &ph, &pn)) { // so cells keep their proportions and a smooth atlas can keep inside its cells
            a.width = pw;
            a.height = ph;
        }
        a.pixel = !(lua_istable(L, 5) && ScriptVM::fieldBool(L, 5, "smooth", false));
        if (lua_istable(L, 5)) {
            lua_getfield(L, 5, "normal");
            if (lua_isstring(L, -1)) {
                const std::string normal = lua_tostring(L, -1);
                lua_pop(L, 1);
                if (!plainPath(normal)) return luaL_error(L, "twod.atlas: normal map '%s' must be a relative path inside the game's folder", normal.c_str());
                for (const std::filesystem::path& dir : searchDirs)
                    if (std::filesystem::is_regular_file(dir / normal, ec)) {
                        a.normal = (dir / normal).string();
                        break;
                    }
                if (a.normal.empty()) {
                    lua_pushnil(L);
                    lua_pushfstring(L, "no normal map '%s' in the game's folders", normal.c_str());
                    return 2;
                }
            } else {
                lua_pop(L, 1);
            }
        }
        addAtlas(std::move(a));
        lua_pushstring(L, name.c_str());
        return 1;
    });
    auto atlasArg = [this](lua_State* L, int t, const char* fn) -> int {
        const std::string name = ScriptVM::fieldString(L, t, "atlas", "");
        if (name.empty()) return -1;
        for (size_t i = 0; i < m_atlases.size(); ++i)
            if (m_atlases[i].name == name) return int(i);
        khy::luaError(L, "%s: no atlas '%s' (twod.atlas first)", fn, name.c_str());
        return -1;
    };
    // twod.tilemap{atlas, rows = {"#..#", ...}, legend = "#=", tile = 1, origin = Vec(x, y), z, parallax, solid = true, oneway = "="} -> id
    vm.registerFunction("twod", "tilemap", [this, src, atlasArg](lua_State* L) {
        luaL_checktype(L, 1, LUA_TTABLE);
        MapLayer m;
        m.id = m_next++;
        m.source = src();
        m.atlas = atlasArg(L, 1, "twod.tilemap");
        const float tile = std::max(0.01f, ScriptVM::fieldNumber(L, 1, "tile", 1.0f));
        const glm::vec2 origin = vec2Field(L, 1, "origin", glm::vec2(0.0f));
        std::vector<std::string> rows;
        lua_getfield(L, 1, "rows");
        if (!lua_istable(L, -1)) return luaL_error(L, "twod.tilemap: rows = {\"#..#\", ...} (the top row first)");
        for (int i = 1;; ++i) {
            lua_rawgeti(L, -1, i);
            if (!lua_isstring(L, -1)) {
                lua_pop(L, 1);
                break;
            }
            rows.emplace_back(lua_tostring(L, -1));
            lua_pop(L, 1);
        }
        lua_pop(L, 1);
        const std::string legend = ScriptVM::fieldString(L, 1, "legend", "#");
        m.map = Tilemap(1, 1, tile, origin);
        m.map.fromText(rows, legend);
        const std::string oneway = ScriptVM::fieldString(L, 1, "oneway", "");
        for (char ch : oneway)
            if (const size_t i = legend.find(ch); i != std::string::npos) m.map.setOneWay(uint16_t(i + 1), true);
        const std::string passable = ScriptVM::fieldString(L, 1, "passable", ""); // drawn, not solid (decoration)
        for (char ch : passable)
            if (const size_t i = legend.find(ch); i != std::string::npos) m.map.setSolid(uint16_t(i + 1), false);
        // Slopes: '/' and '\\' are 45-degree ramps unless `slopes` says otherwise;
        // slopes = {a = {0, 0.5}, b = {0.5, 1}} names others (heights at the left and right edge).
        for (const char ch : { '/', '\\' })
            if (const size_t i = legend.find(ch); i != std::string::npos) m.map.setSlope(uint16_t(i + 1), ch == '/' ? 0.0f : 1.0f, ch == '/' ? 1.0f : 0.0f);
        lua_getfield(L, 1, "slopes");
        if (lua_istable(L, -1)) {
            const int t = lua_gettop(L);
            lua_pushnil(L);
            while (lua_next(L, t)) {
                if (lua_type(L, -2) == LUA_TSTRING && lua_istable(L, -1)) {
                    const std::string key = lua_tostring(L, -2);
                    const size_t i = key.size() == 1 ? legend.find(key[0]) : std::string::npos;
                    if (i == std::string::npos) return luaL_error(L, "twod.tilemap: slope '%s' is not a character of the legend", key.c_str());
                    lua_rawgeti(L, -1, 1);
                    lua_rawgeti(L, -2, 2);
                    m.map.setSlope(uint16_t(i + 1), float(luaL_checknumber(L, -2)), float(luaL_checknumber(L, -1)));
                    lua_pop(L, 2);
                }
                lua_pop(L, 1);
            }
        }
        lua_pop(L, 1);
        m.z = ScriptVM::fieldNumber(L, 1, "z", 0.0f);
        m.parallax = ScriptVM::fieldNumber(L, 1, "parallax", 1.0f);
        m.collides = ScriptVM::fieldBool(L, 1, "solid", m.parallax == 1.0f);
        m.tint = colorField(L, 1, "color", glm::vec4(1.0f));
        addMap(std::move(m));
        m_active = true;
        lua_pushinteger(L, m_maps.back().id);
        return 1;
    });
    // twod.pixelsPerUnit([n]) -> n: how many screen pixels one world unit is (0: the camera's height decides). A 64 pixel tile at 64 is drawn 1 to 1.
    vm.registerFunction("twod", "pixelsPerUnit", [this](lua_State* L) {
        if (lua_gettop(L) >= 1) m_pixelsPerUnit = std::clamp(float(luaL_checknumber(L, 1)), 0.0f, 1024.0f);
        lua_pushnumber(L, static_cast<lua_Number>(m_pixelsPerUnit));
        return 1;
    });
    // twod.dungeon(name) -> {map, seed, width, height, tile, start, exit, rooms = {{pos, size}, ...}, enemies = {Vec, ...}, coins = {Vec, ...}}, or nil and why:
    // a dungeon made in the editor's 2D panel (Make dungeon), as places in the world (cell centres).
    vm.registerFunction("twod", "dungeon", [this](lua_State* L) {
        const std::string name = luaL_checkstring(L, 1);
        const ProjectDungeon* found = nullptr;
        for (const ProjectDungeon& d : m_projectDungeons)
            if (d.name == name) found = &d;
        int mapId = 0;
        for (const ProjectMap& pm : m_projectMaps)
            if (pm.name == name) mapId = pm.id;
        const MapLayer* map = mapId ? layer(mapId) : nullptr;
        if (!found || !map) {
            lua_pushnil(L);
            lua_pushfstring(L, "no dungeon '%s' in this project (2D panel > Dungeon > Make dungeon, then Save)", name.c_str());
            return 2;
        }
        const float tile = map->map.tileSize();
        const glm::vec2 origin = map->map.origin();
        auto world = [&](glm::ivec2 c) { return glm::vec3(origin + (glm::vec2(c) + 0.5f) * tile, 0.0f); };
        lua_createtable(L, 0, 10);
        lua_pushinteger(L, mapId);
        lua_setfield(L, -2, "map");
        lua_pushstring(L, found->view.c_str());
        lua_setfield(L, -2, "view");
        lua_pushboolean(L, found->gravity);
        lua_setfield(L, -2, "gravity");
        lua_pushinteger(L, found->floorTile);
        lua_setfield(L, -2, "floorTile");
        lua_pushinteger(L, found->wallTile);
        lua_setfield(L, -2, "wallTile");
        lua_pushinteger(L, found->seed);
        lua_setfield(L, -2, "seed");
        lua_pushinteger(L, found->width);
        lua_setfield(L, -2, "width");
        lua_pushinteger(L, found->height);
        lua_setfield(L, -2, "height");
        lua_pushnumber(L, double(tile));
        lua_setfield(L, -2, "tile");
        ScriptVM::pushVec3(L, world(found->start));
        lua_setfield(L, -2, "start");
        ScriptVM::pushVec3(L, world(found->exit));
        lua_setfield(L, -2, "exit");
        lua_createtable(L, int(found->roomList.size()), 0);
        for (size_t i = 0; i < found->roomList.size(); ++i) {
            const ProjectDungeon::Room& r = found->roomList[i];
            lua_createtable(L, 0, 2);
            ScriptVM::pushVec3(L, glm::vec3(origin + glm::vec2(float(r.x) + float(r.w) * 0.5f, float(r.y) + float(r.h) * 0.5f) * tile, 0.0f));
            lua_setfield(L, -2, "pos");
            ScriptVM::pushVec3(L, glm::vec3(float(r.w) * tile, float(r.h) * tile, 0.0f));
            lua_setfield(L, -2, "size");
            lua_rawseti(L, -2, int(i) + 1);
        }
        lua_setfield(L, -2, "rooms");
        auto list = [&](const std::vector<glm::ivec2>& cells, const char* field) {
            lua_createtable(L, int(cells.size()), 0);
            for (size_t i = 0; i < cells.size(); ++i) {
                ScriptVM::pushVec3(L, world(cells[i]));
                lua_rawseti(L, -2, int(i) + 1);
            }
            lua_setfield(L, -2, field);
        };
        list(found->enemies, "enemies");
        list(found->coinCells, "coins");
        return 1;
    });
    // twod.isoScreen(name, Vec) -> Vec: where a point of an isometric dungeon's collision grid is drawn; nil when the dungeon is not isometric.
    vm.registerFunction("twod", "isoScreen", [this](lua_State* L) {
        const std::string name = luaL_checkstring(L, 1);
        const glm::vec3 p = ScriptVM::toVec3(L, 2);
        glm::vec2 out;
        if (!isoScreen(name, glm::vec2(p.x, p.y), out)) {
            lua_pushnil(L);
            return 1;
        }
        ScriptVM::pushVec3(L, glm::vec3(out, 0.0f));
        return 1;
    });
    // twod.isoPlan(name, Vec) -> Vec: the other way, from a drawn point (the mouse) to the collision grid.
    vm.registerFunction("twod", "isoPlan", [this](lua_State* L) {
        const std::string name = luaL_checkstring(L, 1);
        const glm::vec3 p = ScriptVM::toVec3(L, 2);
        glm::vec2 out;
        if (!isoPlan(name, glm::vec2(p.x, p.y), out)) {
            lua_pushnil(L);
            return 1;
        }
        ScriptVM::pushVec3(L, glm::vec3(out, 0.0f));
        return 1;
    });
    // twod.sprite{atlas, frame = 0, pos = Vec(x, y), size = Vec(w, h), anchor = Vec(0.5, 0.5), z, color, flip, body, unlit} -> id
    vm.registerFunction("twod", "sprite", [this, src, atlasArg](lua_State* L) {
        luaL_checktype(L, 1, LUA_TTABLE);
        Sprite s;
        s.id = m_next++;
        s.source = src();
        s.atlas = atlasArg(L, 1, "twod.sprite");
        s.frame = std::max(0, int(ScriptVM::fieldNumber(L, 1, "frame", 0.0f)));
        s.position = vec2Field(L, 1, "pos", s.position);
        s.size = vec2Field(L, 1, "size", s.size);
        {   // a size of 0 in one direction keeps the picture's proportions: size = Vec(0, 1.8) is 1.8 tall and as wide as the picture says
            const float aspect = cellAspect(s.atlas);
            if (s.size.x <= 0.0f && s.size.y > 0.0f) s.size.x = s.size.y * aspect;
            else if (s.size.y <= 0.0f && s.size.x > 0.0f) s.size.y = s.size.x / aspect;
            else if (s.size.x <= 0.0f && s.size.y <= 0.0f) s.size = glm::vec2(aspect, 1.0f);
        }
        s.anchor = vec2Field(L, 1, "anchor", s.anchor);
        s.z = ScriptVM::fieldNumber(L, 1, "z", 1.0f);
        s.rotation = ScriptVM::fieldNumber(L, 1, "rotation", 0.0f);
        s.flipX = ScriptVM::fieldBool(L, 1, "flip", false);
        s.lit = !ScriptVM::fieldBool(L, 1, "unlit", false);
        s.color = colorField(L, 1, "color", glm::vec4(1.0f));
        s.body = int(ScriptVM::fieldNumber(L, 1, "body", 0.0f));
        s.rigid = int(ScriptVM::fieldNumber(L, 1, "rigid", 0.0f));
        if (s.rigid && m_rigid.exists(s.rigid)) {
            s.position = m_rigid.position(s.rigid);
            s.rotation = m_rigid.angle(s.rigid);
        }
        s.home = s.position;
        if (!s.body && !s.rigid)
            if (glm::vec2 saved; savedMarkPosition("sprite", s.source, size_t(std::count_if(m_sprites.begin(), m_sprites.end(), [&](const Sprite& o) { return o.source == s.source; })), saved)) {
                s.position = saved;
                s.edited = true;
            }
        m_sprites.push_back(s);
        m_active = true;
        lua_pushinteger(L, s.id);
        return 1;
    });
    auto spriteArg = [this](lua_State* L, const char* fn) -> Sprite& {
        Sprite* s = sprite(int(luaL_checkinteger(L, 1)));
        if (!s) khy::luaError(L, "%s: no sprite %d", fn, int(lua_tointeger(L, 1)));
        return *s;
    };
    // twod.set(id, {pos, frame, flip, color, z, visible, rotation, size}) (a sprite)
    vm.registerFunction("twod", "set", [spriteArg](lua_State* L) {
        Sprite& s = spriteArg(L, "twod.set");
        luaL_checktype(L, 2, LUA_TTABLE);
        s.position = vec2Field(L, 2, "pos", s.position);
        s.size = vec2Field(L, 2, "size", s.size);
        s.frame = std::max(0, int(ScriptVM::fieldNumber(L, 2, "frame", float(s.frame))));
        s.flipX = ScriptVM::fieldBool(L, 2, "flip", s.flipX);
        s.z = ScriptVM::fieldNumber(L, 2, "z", s.z);
        s.rotation = ScriptVM::fieldNumber(L, 2, "rotation", s.rotation);
        s.visible = ScriptVM::fieldBool(L, 2, "visible", s.visible);
        s.color = colorField(L, 2, "color", s.color);
        return 0;
    });
    // twod.animate(id, {frames = {..}, fps = 10, loop = true}) / twod.animate(id) to stop
    vm.registerFunction("twod", "animate", [spriteArg](lua_State* L) {
        Sprite& s = spriteArg(L, "twod.animate");
        if (!lua_istable(L, 2)) {
            s.animating = false;
            return 0;
        }
        SpriteAnim a;
        lua_getfield(L, 2, "frames");
        if (lua_istable(L, -1))
            for (int i = 1;; ++i) {
                lua_rawgeti(L, -1, i);
                if (!lua_isnumber(L, -1)) {
                    lua_pop(L, 1);
                    break;
                }
                a.frames.push_back(int(lua_tointeger(L, -1)));
                lua_pop(L, 1);
            }
        lua_pop(L, 1);
        lua_getfield(L, 2, "seconds");
        if (lua_istable(L, -1))
            for (int i = 1; i <= int(a.frames.size()); ++i) {
                lua_rawgeti(L, -1, i);
                const float sec = float(lua_tonumber(L, -1));
                lua_pop(L, 1);
                a.seconds.push_back(std::isfinite(sec) ? std::max(sec, 0.0f) : 0.0f);
            }
        lua_pop(L, 1);
        if (a.seconds.size() != a.frames.size()) a.seconds.clear();
        a.fps = ScriptVM::fieldNumber(L, 2, "fps", a.fps);
        a.loop = ScriptVM::fieldBool(L, 2, "loop", a.loop);
        // The same animation again keeps playing (call it every frame from a state machine).
        if (!(s.animating && s.anim.frames == a.frames && s.anim.fps == a.fps && s.anim.seconds == a.seconds)) s.animTime = 0.0f;
        s.anim = a;
        s.animating = !a.frames.empty();
        return 0;
    });
    vm.registerFunction("twod", "remove", [this](lua_State* L) {
        const int id = int(luaL_checkinteger(L, 1));
        m_sprites.erase(std::remove_if(m_sprites.begin(), m_sprites.end(), [id](const Sprite& s) { return s.id == id; }), m_sprites.end());
        m_maps.erase(std::remove_if(m_maps.begin(), m_maps.end(), [id](const MapLayer& m) { return m.id == id; }), m_maps.end());
        m_lights.erase(std::remove_if(m_lights.begin(), m_lights.end(), [id](const Light& l) { return l.id == id; }), m_lights.end());
        m_occluders.erase(std::remove_if(m_occluders.begin(), m_occluders.end(), [id](const Occluder& o) { return o.id == id; }), m_occluders.end());
        if (m_world.find(id)) {
            m_world.remove(id);
            m_bodies.erase(std::remove_if(m_bodies.begin(), m_bodies.end(), [id](const auto& b) { return b.first == id; }), m_bodies.end());
        }
        if (m_rigid.exists(id)) {
            m_rigid.remove(id);
            m_rigids.erase(std::remove_if(m_rigids.begin(), m_rigids.end(), [id](const auto& r) { return r.first == id; }), m_rigids.end());
            m_rigidColors.erase(std::remove_if(m_rigidColors.begin(), m_rigidColors.end(), [id](const auto& c) { return c.first == id; }), m_rigidColors.end());
        }
        for (const JointRef& j : m_joints)
            if (j.id == id) m_rigid.removeJoint(j.joint);
        m_joints.erase(std::remove_if(m_joints.begin(), m_joints.end(), [this](const JointRef& j) { return !m_rigid.jointExists(j.joint); }), m_joints.end());
        return 0;
    });
    // twod.tiled(file [, {tile = 1, origin, z}]) -> {layers, maps, objects, props, width, height, tile, origin, background}
    vm.registerFunction("twod", "tiled", [this, src](lua_State* L) { return tiled(L, src()); });
    // twod.ldtk(file [, {level, tile = 1, origin, z, passable}]) -> {level, levels, layers, maps, objects, props, width, height, tile, origin, worldPos, background}
    vm.registerFunction("twod", "ldtk", [this, src](lua_State* L) { return ldtk(L, src()); });
    // twod.aseprite(name, file [, {smooth, normal}]) -> {atlas, frames, width, height, columns, seconds, tags = {name = {frames, seconds, loop}}}
    vm.registerFunction("twod", "aseprite", [this, src](lua_State* L) { return aseprite(L, src()); });
    // twod.tileAnim(map, tile, {frames = {..}, fps = 8} or {frames, seconds = {..}}) / twod.tileAnim(map, tile) to stop
    vm.registerFunction("twod", "tileAnim", [this](lua_State* L) {
        MapLayer* m = layer(int(luaL_checkinteger(L, 1)));
        if (!m) return luaL_error(L, "twod.tileAnim: no tilemap %d", int(lua_tointeger(L, 1)));
        const uint16_t tile = uint16_t(std::clamp(int(luaL_checkinteger(L, 2)), 0, 65535));
        Tilemap::Animation a;
        if (lua_istable(L, 3)) {
            const float fps = std::max(0.01f, ScriptVM::fieldNumber(L, 3, "fps", 8.0f));
            lua_getfield(L, 3, "frames");
            if (lua_istable(L, -1))
                for (int i = 1;; ++i) {
                    lua_rawgeti(L, -1, i);
                    if (!lua_isnumber(L, -1)) {
                        lua_pop(L, 1);
                        break;
                    }
                    a.frames.push_back(uint16_t(std::clamp(int(lua_tointeger(L, -1)), 0, 65535)));
                    a.seconds.push_back(1.0f / fps);
                    lua_pop(L, 1);
                }
            lua_pop(L, 1);
            lua_getfield(L, 3, "seconds");
            if (lua_istable(L, -1))
                for (size_t i = 0; i < a.seconds.size(); ++i) {
                    lua_rawgeti(L, -1, int(i + 1));
                    if (lua_isnumber(L, -1)) a.seconds[i] = float(lua_tonumber(L, -1));
                    lua_pop(L, 1);
                }
            lua_pop(L, 1);
        }
        m->map.setAnimation(tile, std::move(a));
        return 0;
    });
    // twod.tile(map, x, y [, tile]) -> the tile there (0 empty); with a tile, sets it (a block broken, a coin taken)
    vm.registerFunction("twod", "tile", [this](lua_State* L) {
        MapLayer* m = layer(int(luaL_checkinteger(L, 1)));
        if (!m) return luaL_error(L, "twod.tile: no tilemap %d", int(lua_tointeger(L, 1)));
        const int x = int(luaL_checkinteger(L, 2)), y = int(luaL_checkinteger(L, 3));
        if (lua_gettop(L) >= 4) m->map.set(x, y, uint16_t(std::clamp(int(luaL_checkinteger(L, 4)), 0, 65535)));
        lua_pushinteger(L, m->map.at(x, y));
        return 1;
    });
    // twod.body{pos, size = Vec(w, h), gravity = 1, solid = true, static = false} -> id: a 2D physics box (khy::World2D)
    vm.registerFunction("twod", "body", [this, src](lua_State* L) {
        luaL_checktype(L, 1, LUA_TTABLE);
        Body2D b;
        b.position = vec2Field(L, 1, "pos", b.position);
        b.half = glm::max(vec2Field(L, 1, "size", b.half * 2.0f) * 0.5f, glm::vec2(0.01f));
        b.gravityScale = ScriptVM::fieldNumber(L, 1, "gravity", 1.0f);
        b.solid = ScriptVM::fieldBool(L, 1, "solid", true);
        b.movable = !ScriptVM::fieldBool(L, 1, "static", false);
        b.snap = ScriptVM::fieldBool(L, 1, "snap", true);
        b.id = m_next++; // one id space with sprites, maps, lights and rigid bodies (bug G19)
        const int id = m_world.add(b);
        m_bodies.emplace_back(id, src());
        lua_pushinteger(L, id);
        return 1;
    });
    auto bodyArg = [this](lua_State* L, const char* fn) -> Body2D& {
        Body2D* b = m_world.find(int(luaL_checkinteger(L, 1)));
        if (!b) khy::luaError(L, "%s: no body %d", fn, int(lua_tointeger(L, 1)));
        return *b;
    };
    // twod.velocity(id [, vx, vy]) -> vx, vy
    vm.registerFunction("twod", "velocity", [bodyArg](lua_State* L) {
        Body2D& b = bodyArg(L, "twod.velocity");
        if (lua_gettop(L) >= 3) b.velocity = glm::vec2(float(luaL_checknumber(L, 2)), float(luaL_checknumber(L, 3)));
        lua_pushnumber(L, static_cast<lua_Number>(b.velocity.x));
        lua_pushnumber(L, static_cast<lua_Number>(b.velocity.y));
        return 2;
    });
    // twod.position(id [, x, y]) -> x, y (a body)
    vm.registerFunction("twod", "position", [bodyArg](lua_State* L) {
        Body2D& b = bodyArg(L, "twod.position");
        if (lua_gettop(L) >= 3) b.position = glm::vec2(float(luaL_checknumber(L, 2)), float(luaL_checknumber(L, 3)));
        lua_pushnumber(L, static_cast<lua_Number>(b.position.x));
        lua_pushnumber(L, static_cast<lua_Number>(b.position.y));
        return 2;
    });
    // twod.state(id) -> {ground, slope, normal, ceiling, wall}: what it touched last step
    vm.registerFunction("twod", "state", [bodyArg](lua_State* L) {
        Body2D& b = bodyArg(L, "twod.state");
        lua_createtable(L, 0, 5);
        lua_pushboolean(L, b.onGround);
        lua_setfield(L, -2, "ground");
        lua_pushboolean(L, b.onSlope);
        lua_setfield(L, -2, "slope");
        ScriptVM::pushVec3(L, glm::vec3(b.groundNormal, 0.0f));
        lua_setfield(L, -2, "normal");
        lua_pushboolean(L, b.hitCeiling);
        lua_setfield(L, -2, "ceiling");
        lua_pushboolean(L, b.hitWall);
        lua_setfield(L, -2, "wall");
        return 1;
    });
    // twod.overlaps() -> {{a, b}, ...}: bodies touching triggers (non-solid bodies) this step
    vm.registerFunction("twod", "overlaps", [this](lua_State* L) {
        lua_createtable(L, int(m_world.overlaps().size()), 0);
        int i = 1;
        for (const auto& [a, b] : m_world.overlaps()) {
            lua_createtable(L, 2, 0);
            lua_pushinteger(L, a);
            lua_rawseti(L, -2, 1);
            lua_pushinteger(L, b);
            lua_rawseti(L, -2, 2);
            lua_rawseti(L, -2, i++);
        }
        return 1;
    });
    // twod.gravity(x, y): for bodies and rigid bodies
    vm.registerFunction("twod", "gravity", [this](lua_State* L) {
        if (lua_gettop(L) >= 2) {
            m_world.gravity = glm::vec2(float(luaL_checknumber(L, 1)), float(luaL_checknumber(L, 2)));
            m_rigid.setGravity(m_world.gravity);
        }
        lua_pushnumber(L, static_cast<lua_Number>(m_world.gravity.x));
        lua_pushnumber(L, static_cast<lua_Number>(m_world.gravity.y));
        return 2;
    });
    // twod.ray(from, dir, length) -> hit point (Vec) and body id (0 = a tile), or nil
    vm.registerFunction("twod", "ray", [this](lua_State* L) {
        const glm::vec3 from = ScriptVM::toVec3(L, 1), dir = ScriptVM::toVec3(L, 2);
        glm::vec2 hit;
        int body = 0;
        const std::vector<const Tilemap*> maps = collisionMaps();
        if (!m_world.raycast(glm::vec2(from), glm::vec2(dir), float(luaL_checknumber(L, 3)), maps, hit, &body)) {
            lua_pushnil(L);
            return 1;
        }
        ScriptVM::pushVec3(L, glm::vec3(hit, 0.0f));
        lua_pushinteger(L, body);
        return 2;
    });

    // ---- Rigid bodies (khy::RigidWorld2D, Box2D)
    // twod.rigid{pos, angle, shape = "box"|"circle"|"capsule"|"polygon", size, radius, points, offset,
    //            density, friction, bounce, sensor, kind = "dynamic"|"static"|"kinematic", velocity, spin,
    //            gravity, damping, angularDamping, fixedRotation, bullet, color} -> id
    auto shapeFrom = [](lua_State* L, int t, const char* fn) {
        RigidWorld2D::ShapeDef sh;
        const std::string type = ScriptVM::fieldString(L, t, "shape", "box");
        if (type == "box") sh.type = RigidWorld2D::ShapeDef::Type::Box;
        else if (type == "circle") sh.type = RigidWorld2D::ShapeDef::Type::Circle;
        else if (type == "capsule") sh.type = RigidWorld2D::ShapeDef::Type::Capsule;
        else if (type == "polygon") sh.type = RigidWorld2D::ShapeDef::Type::Polygon;
        else khy::luaError(L, "%s: shape '%s' is not box, circle, capsule or polygon", fn, type.c_str());
        sh.size = vec2Field(L, t, "size", sh.size);
        sh.radius = ScriptVM::fieldNumber(L, t, "radius", sh.radius);
        sh.offset = vec2Field(L, t, "offset", sh.offset);
        sh.angle = ScriptVM::fieldNumber(L, t, "turn", 0.0f);
        sh.density = ScriptVM::fieldNumber(L, t, "density", sh.density);
        sh.friction = ScriptVM::fieldNumber(L, t, "friction", sh.friction);
        sh.restitution = ScriptVM::fieldNumber(L, t, "bounce", sh.restitution);
        sh.sensor = ScriptVM::fieldBool(L, t, "sensor", false);
        lua_getfield(L, t, "points");
        if (lua_istable(L, -1))
            for (int i = 1;; ++i) {
                lua_rawgeti(L, -1, i);
                if (lua_isnil(L, -1)) {
                    lua_pop(L, 1);
                    break;
                }
                sh.points.push_back(glm::vec2(ScriptVM::toVec3(L, -1)));
                lua_pop(L, 1);
            }
        lua_pop(L, 1);
        return sh;
    };
    vm.registerFunction("twod", "rigid", [this, src, shapeFrom](lua_State* L) {
        luaL_checktype(L, 1, LUA_TTABLE);
        RigidWorld2D::BodyDef b;
        const std::string kind = ScriptVM::fieldString(L, 1, "kind", "dynamic");
        if (kind == "dynamic") b.kind = RigidWorld2D::Kind::Dynamic;
        else if (kind == "static") b.kind = RigidWorld2D::Kind::Static;
        else if (kind == "kinematic") b.kind = RigidWorld2D::Kind::Kinematic;
        else return luaL_error(L, "twod.rigid: kind '%s' is not dynamic, static or kinematic", kind.c_str());
        b.position = vec2Field(L, 1, "pos", b.position);
        b.angle = ScriptVM::fieldNumber(L, 1, "angle", 0.0f);
        b.velocity = vec2Field(L, 1, "velocity", b.velocity);
        b.spin = ScriptVM::fieldNumber(L, 1, "spin", 0.0f);
        b.gravityScale = ScriptVM::fieldNumber(L, 1, "gravity", 1.0f);
        b.linearDamping = ScriptVM::fieldNumber(L, 1, "damping", 0.0f);
        b.angularDamping = ScriptVM::fieldNumber(L, 1, "angularDamping", 0.0f);
        b.fixedRotation = ScriptVM::fieldBool(L, 1, "fixedRotation", false);
        b.bullet = ScriptVM::fieldBool(L, 1, "bullet", false);
        b.id = m_next;
        const RigidWorld2D::ShapeDef sh = shapeFrom(L, 1, "twod.rigid");
        if (!m_rigid.add(b, sh)) return luaL_error(L, "twod.rigid: that shape can't be made (a polygon needs 3 to 8 points that aren't in a line)");
        ++m_next;
        m_rigids.emplace_back(b.id, src());
        lua_getfield(L, 1, "color");
        const bool drawn = lua_istable(L, -1);
        lua_pop(L, 1);
        if (drawn) {
            m_rigidColors.emplace_back(b.id, colorField(L, 1, "color", glm::vec4(1.0f)));
            m_active = true;
        }
        lua_pushinteger(L, b.id);
        return 1;
    });
    auto rigidArg = [this](lua_State* L, const char* fn) -> int {
        const int id = int(luaL_checkinteger(L, 1));
        if (!m_rigid.exists(id)) khy::luaError(L, "%s: no rigid body %d", fn, id);
        return id;
    };
    // twod.shape(id, {shape, size, radius, points, offset, turn, density, friction, bounce, sensor}): another shape on it
    vm.registerFunction("twod", "shape", [this, rigidArg, shapeFrom](lua_State* L) {
        const int id = rigidArg(L, "twod.shape");
        luaL_checktype(L, 2, LUA_TTABLE);
        if (!m_rigid.addShape(id, shapeFrom(L, 2, "twod.shape"))) return luaL_error(L, "twod.shape: that shape can't be made");
        return 0;
    });
    // twod.where(id) -> pos, angle; twod.where(id, pos [, angle]): put it there (a teleport)
    vm.registerFunction("twod", "where", [this, rigidArg](lua_State* L) {
        const int id = rigidArg(L, "twod.where");
        if (lua_gettop(L) >= 2) m_rigid.setTransform(id, glm::vec2(ScriptVM::toVec3(L, 2)), float(luaL_optnumber(L, 3, static_cast<lua_Number>(m_rigid.angle(id)))));
        ScriptVM::pushVec3(L, glm::vec3(m_rigid.position(id), 0.0f));
        lua_pushnumber(L, static_cast<lua_Number>(m_rigid.angle(id)));
        return 2;
    });
    // twod.moveTo(id, pos [, angle]): a kinematic body (a lift, a moving platform) gets there by the next tick
    vm.registerFunction("twod", "moveTo", [this, rigidArg](lua_State* L) {
        const int id = rigidArg(L, "twod.moveTo");
        m_rigid.moveTo(id, glm::vec2(ScriptVM::toVec3(L, 2)), float(luaL_optnumber(L, 3, static_cast<lua_Number>(m_rigid.angle(id)))), m_fixedDt);
        return 0;
    });
    // twod.speed(id [, Vec]) -> Vec: how fast it moves (units per second)
    vm.registerFunction("twod", "speed", [this, rigidArg](lua_State* L) {
        const int id = rigidArg(L, "twod.speed");
        if (lua_gettop(L) >= 2) m_rigid.setVelocity(id, glm::vec2(ScriptVM::toVec3(L, 2)));
        ScriptVM::pushVec3(L, glm::vec3(m_rigid.velocity(id), 0.0f));
        return 1;
    });
    // twod.spin(id [, radians per second]) -> radians per second (counter-clockwise)
    vm.registerFunction("twod", "spin", [this, rigidArg](lua_State* L) {
        const int id = rigidArg(L, "twod.spin");
        if (lua_gettop(L) >= 2) m_rigid.setSpin(id, float(luaL_checknumber(L, 2)));
        lua_pushnumber(L, static_cast<lua_Number>(m_rigid.spin(id)));
        return 1;
    });
    // twod.push(id, Vec [, at]): an impulse (a kick, a blast); twod.force(id, Vec [, at]): a force for the next tick
    vm.registerFunction("twod", "push", [this, rigidArg](lua_State* L) {
        const int id = rigidArg(L, "twod.push");
        const glm::vec2 j(ScriptVM::toVec3(L, 2));
        if (lua_gettop(L) >= 3) m_rigid.impulseAt(id, j, glm::vec2(ScriptVM::toVec3(L, 3)));
        else m_rigid.impulse(id, j);
        return 0;
    });
    vm.registerFunction("twod", "force", [this, rigidArg](lua_State* L) {
        const int id = rigidArg(L, "twod.force");
        const glm::vec2 f(ScriptVM::toVec3(L, 2));
        if (lua_gettop(L) >= 3) m_rigid.forceAt(id, f, glm::vec2(ScriptVM::toVec3(L, 3)));
        else m_rigid.force(id, f);
        return 0;
    });
    // twod.torque(id, t) / twod.twist(id, angular impulse)
    vm.registerFunction("twod", "torque", [this, rigidArg](lua_State* L) {
        m_rigid.torque(rigidArg(L, "twod.torque"), float(luaL_checknumber(L, 2)));
        return 0;
    });
    vm.registerFunction("twod", "twist", [this, rigidArg](lua_State* L) {
        m_rigid.angularImpulse(rigidArg(L, "twod.twist"), float(luaL_checknumber(L, 2)));
        return 0;
    });
    // twod.mass(id) -> mass; twod.awake(id) -> bool
    vm.registerFunction("twod", "mass", [this, rigidArg](lua_State* L) {
        lua_pushnumber(L, static_cast<lua_Number>(m_rigid.mass(rigidArg(L, "twod.mass"))));
        return 1;
    });
    vm.registerFunction("twod", "awake", [this, rigidArg](lua_State* L) {
        lua_pushboolean(L, m_rigid.awake(rigidArg(L, "twod.awake")));
        return 1;
    });
    // twod.joint{type = "hinge"|"rope"|"spring"|"weld"|"slider"|"wheel", a, b (0 or nil: the world), anchor, anchorB,
    //            axis, collide, limit = {lower, upper}, motor = {speed, max}, hertz, damping, length} -> id
    vm.registerFunction("twod", "joint", [this, src](lua_State* L) {
        luaL_checktype(L, 1, LUA_TTABLE);
        RigidWorld2D::JointDef d;
        const std::string type = ScriptVM::fieldString(L, 1, "type", "hinge");
        if (type == "hinge") d.type = RigidWorld2D::JointType::Hinge;
        else if (type == "rope" || type == "spring" || type == "distance") d.type = RigidWorld2D::JointType::Distance;
        else if (type == "weld") d.type = RigidWorld2D::JointType::Weld;
        else if (type == "slider") d.type = RigidWorld2D::JointType::Slider;
        else if (type == "wheel") d.type = RigidWorld2D::JointType::Wheel;
        else return luaL_error(L, "twod.joint: type '%s' is not hinge, rope, spring, weld, slider or wheel", type.c_str());
        d.a = int(ScriptVM::fieldNumber(L, 1, "a", 0.0f));
        d.b = int(ScriptVM::fieldNumber(L, 1, "b", 0.0f));
        // A hinge, weld, slider or wheel sits at b's centre unless told; a rope or spring runs from a's to b's.
        const bool between = d.type == RigidWorld2D::JointType::Distance;
        const glm::vec2 fallback = between ? (d.a ? m_rigid.position(d.a) : glm::vec2(0.0f)) : (d.b ? m_rigid.position(d.b) : m_rigid.position(d.a));
        d.anchor = vec2Field(L, 1, "anchor", fallback);
        d.anchorB = vec2Field(L, 1, "anchorB", d.b ? m_rigid.position(d.b) : d.anchor);
        d.axis = vec2Field(L, 1, "axis", d.type == RigidWorld2D::JointType::Wheel ? glm::vec2(0.0f, 1.0f) : glm::vec2(1.0f, 0.0f));
        d.collide = ScriptVM::fieldBool(L, 1, "collide", false);
        d.hertz = ScriptVM::fieldNumber(L, 1, "hertz", type == "spring" ? 3.0f : 0.0f);
        d.damping = ScriptVM::fieldNumber(L, 1, "damping", type == "spring" ? 0.3f : 0.0f);
        d.length = ScriptVM::fieldNumber(L, 1, "length", -1.0f);
        if (type == "rope") { // slack below its length, taut at it
            d.limit = true;
            d.lower = 0.0f;
            d.upper = d.length >= 0.0f ? d.length : glm::length(d.anchorB - d.anchor);
            d.hertz = 0.0f;
            d.length = d.upper;
        }
        lua_getfield(L, 1, "limit");
        if (lua_istable(L, -1)) {
            d.limit = true;
            lua_rawgeti(L, -1, 1);
            lua_rawgeti(L, -2, 2);
            d.lower = float(lua_tonumber(L, -2));
            d.upper = float(lua_tonumber(L, -1));
            lua_pop(L, 2);
        }
        lua_pop(L, 1);
        lua_getfield(L, 1, "motor");
        if (lua_istable(L, -1)) {
            d.motor = true;
            lua_rawgeti(L, -1, 1);
            lua_rawgeti(L, -2, 2);
            d.motorSpeed = float(lua_tonumber(L, -2));
            d.maxMotor = lua_isnumber(L, -1) ? float(lua_tonumber(L, -1)) : 1000.0f;
            lua_pop(L, 2);
        }
        lua_pop(L, 1);
        const int joint = m_rigid.joint(d);
        if (!joint) return luaL_error(L, "twod.joint: no rigid body %d or %d (0 is the world; a and b must differ)", d.a, d.b);
        m_joints.push_back({ m_next++, joint, src() });
        lua_pushinteger(L, m_joints.back().id);
        return 1;
    });
    auto jointArg = [this](lua_State* L, const char* fn) -> int {
        const int id = int(luaL_checkinteger(L, 1));
        for (const JointRef& j : m_joints)
            if (j.id == id && m_rigid.jointExists(j.joint)) return j.joint;
        khy::luaError(L, "%s: no joint %d", fn, id);
        return 0;
    };
    // twod.motor(joint, speed [, max]): drive a hinge, slider, wheel or spring
    vm.registerFunction("twod", "motor", [this, jointArg](lua_State* L) {
        m_rigid.setMotor(jointArg(L, "twod.motor"), float(luaL_checknumber(L, 2)), float(luaL_optnumber(L, 3, -1.0)));
        return 0;
    });
    // twod.jointAngle(joint) -> radians (a hinge), speed (radians or units per second)
    vm.registerFunction("twod", "jointAngle", [this, jointArg](lua_State* L) {
        const int j = jointArg(L, "twod.jointAngle");
        lua_pushnumber(L, static_cast<lua_Number>(m_rigid.jointAngle(j)));
        lua_pushnumber(L, static_cast<lua_Number>(m_rigid.jointSpeed(j)));
        return 2;
    });
    // twod.contacts() -> {{a, b, point, normal, speed}}: rigid bodies that started touching this tick
    // (0 a tile, -n the body n); twod.sensed() -> {{sensor, visitor, begin}}
    vm.registerFunction("twod", "contacts", [this](lua_State* L) {
        lua_createtable(L, int(m_rigid.contacts().size()), 0);
        int i = 1;
        for (const RigidWorld2D::Contact& c : m_rigid.contacts()) {
            lua_createtable(L, 0, 5);
            lua_pushinteger(L, c.a);
            lua_setfield(L, -2, "a");
            lua_pushinteger(L, c.b);
            lua_setfield(L, -2, "b");
            ScriptVM::pushVec3(L, glm::vec3(c.point, 0.0f));
            lua_setfield(L, -2, "point");
            ScriptVM::pushVec3(L, glm::vec3(c.normal, 0.0f));
            lua_setfield(L, -2, "normal");
            lua_pushnumber(L, static_cast<lua_Number>(c.speed));
            lua_setfield(L, -2, "speed");
            lua_rawseti(L, -2, i++);
        }
        return 1;
    });
    vm.registerFunction("twod", "sensed", [this](lua_State* L) {
        lua_createtable(L, int(m_rigid.sensorHits().size()), 0);
        int i = 1;
        for (const RigidWorld2D::SensorHit& h : m_rigid.sensorHits()) {
            lua_createtable(L, 0, 3);
            lua_pushinteger(L, h.sensor);
            lua_setfield(L, -2, "sensor");
            lua_pushinteger(L, h.visitor);
            lua_setfield(L, -2, "visitor");
            lua_pushboolean(L, h.begin);
            lua_setfield(L, -2, "begin");
            lua_rawseti(L, -2, i++);
        }
        return 1;
    });
    // twod.hit(from, to) -> point, normal, id (a rigid body; 0 a tile), or nil
    vm.registerFunction("twod", "hit", [this](lua_State* L) {
        RigidWorld2D::RayHit hit;
        const std::vector<const Tilemap*> maps = rigidMaps();
        m_rigid.setTiles(maps);
        if (!m_rigid.raycast(glm::vec2(ScriptVM::toVec3(L, 1)), glm::vec2(ScriptVM::toVec3(L, 2)), hit)) {
            lua_pushnil(L);
            return 1;
        }
        ScriptVM::pushVec3(L, glm::vec3(hit.point, 0.0f));
        ScriptVM::pushVec3(L, glm::vec3(hit.normal, 0.0f));
        lua_pushinteger(L, hit.body);
        return 3;
    });
    // twod.pick(Vec) -> {ids}: the rigid bodies under a point (a mouse, a finger)
    vm.registerFunction("twod", "pick", [this](lua_State* L) {
        const std::vector<int> ids = m_rigid.at(glm::vec2(ScriptVM::toVec3(L, 1)));
        lua_createtable(L, int(ids.size()), 0);
        for (size_t i = 0; i < ids.size(); ++i) {
            lua_pushinteger(L, ids[i]);
            lua_rawseti(L, -2, int(i + 1));
        }
        return 1;
    });
    // twod.light{pos, color, intensity, radius, height = 1, shadows = false, shadowDepth = 0.4} -> id (height: how sideways it reaches normal-mapped bumps); twod.ambient(r, g, b): the light everywhere (1, 1, 1 = unlit)
    vm.registerFunction("twod", "light", [this, src](lua_State* L) {
        luaL_checktype(L, 1, LUA_TTABLE);
        Light l;
        l.id = m_next++;
        l.source = src();
        l.light.position = vec2Field(L, 1, "pos", l.light.position);
        l.light.color = glm::vec3(colorField(L, 1, "color", glm::vec4(1.0f)));
        l.light.intensity = ScriptVM::fieldNumber(L, 1, "intensity", 1.0f);
        l.light.radius = std::max(0.01f, ScriptVM::fieldNumber(L, 1, "radius", 6.0f));
        l.light.height = std::max(0.01f, ScriptVM::fieldNumber(L, 1, "height", 1.0f));
        l.light.shadows = ScriptVM::fieldBool(L, 1, "shadows", false);
        l.light.shadowDepth = std::max(0.0f, ScriptVM::fieldNumber(L, 1, "shadowDepth", 0.4f));
        l.home = l.light.position;
        if (glm::vec2 saved; savedMarkPosition("light", l.source, size_t(std::count_if(m_lights.begin(), m_lights.end(), [&](const Light& o) { return o.source == l.source; })), saved)) {
            l.light.position = saved;
            l.edited = true;
        }
        m_lights.push_back(l);
        lua_pushinteger(L, l.id);
        return 1;
    });
    // twod.occluder{points = {Vec, ...}, closed = true} -> id: an outline that casts shadows (a pillar painted in the backdrop, a fence)
    vm.registerFunction("twod", "occluder", [this, src](lua_State* L) {
        luaL_checktype(L, 1, LUA_TTABLE);
        Occluder o;
        o.id = m_next++;
        o.source = src();
        o.closed = ScriptVM::fieldBool(L, 1, "closed", true);
        lua_getfield(L, 1, "points");
        if (lua_istable(L, -1)) {
            const int t = lua_gettop(L);
            for (int i = 1; i <= 4096; ++i) {
                lua_rawgeti(L, t, i);
                if (lua_isnil(L, -1)) {
                    lua_pop(L, 1);
                    break;
                }
                const glm::vec2 p(ScriptVM::toVec3(L, lua_gettop(L)));
                lua_pop(L, 1);
                if (!std::isfinite(p.x) || !std::isfinite(p.y)) return luaL_error(L, "twod.occluder: point %d is not a number", i);
                o.points.push_back(p);
            }
        }
        lua_pop(L, 1);
        if (o.points.size() < 2) return luaL_error(L, "twod.occluder: needs at least 2 points");
        m_occluders.push_back(std::move(o));
        lua_pushinteger(L, m_occluders.back().id);
        return 1;
    });
    // twod.lightAt(id, Vec(x, y)): move a light
    vm.registerFunction("twod", "lightAt", [this](lua_State* L) {
        const int id = int(luaL_checkinteger(L, 1));
        for (Light& l : m_lights)
            if (l.id == id) l.light.position = glm::vec2(ScriptVM::toVec3(L, 2));
        return 0;
    });
    vm.registerFunction("twod", "ambient", [this](lua_State* L) {
        m_ambient = glm::vec3(float(luaL_checknumber(L, 1)), float(luaL_checknumber(L, 2)), float(luaL_checknumber(L, 3)));
        return 0;
    });
}

} // namespace khy
