#include "kke/ScriptTwoD.h"

#include "kke/Application.h"
#include "kke/Buffer.h"
#include "kke/Log.h"
#include "kke/Module.h"
#include "kke/Pipeline.h"
#include "kke/ScriptVM.h"
#include "kke/Texture.h"
#include "kke/VulkanCheck.h"
#include "kke/VulkanDevice.h"
#include "kke/rhi/VulkanCommandList.h"
#include "kke/rhi/VulkanDevice.h"

#include <glm/gtc/matrix_transform.hpp>
#include <lauxlib.h>
#include <lua.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <system_error>
#include <utility>

namespace kke {

namespace {

struct SpriteVertex {
    glm::vec2 pos;
    glm::vec2 uv;
    glm::vec4 color;
};
static_assert(sizeof(SpriteVertex) == 32, "shaders/sprite2d.vert reads 32-byte vertices");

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

} // namespace

// ---- GPU side: one pipeline, one bind group per atlas, a vertex buffer per frame in flight.
struct ScriptTwoD::Gpu {
    Application& app;
    std::unique_ptr<rhi::BindGroupLayout> layout;
    std::unique_ptr<Pipeline> pipeline;
    VkRenderPass pipelinePass = VK_NULL_HANDLE;
    VkSampler nearest = VK_NULL_HANDLE, linear = VK_NULL_HANDLE;
    std::unique_ptr<Texture> white;
    rhi::BindGroup whiteGroup{};
    struct AtlasGpu {
        std::unique_ptr<Texture> texture;
        rhi::BindGroup group{};
        bool failed = false;
    };
    std::vector<AtlasGpu> atlases;
    std::array<std::unique_ptr<Buffer>, Renderer::kMaxFramesInFlight> vertices{};
    std::array<size_t, Renderer::kMaxFramesInFlight> capacity{};

    explicit Gpu(Application& a) : app(a) {
        const rhi::BindingLayout b{ 0, rhi::BindingType::Texture, rhi::kFragment };
        layout = app.gpu().createBindGroupLayout({ &b, 1 });
        VkSamplerCreateInfo si{};
        si.sType = VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO;
        si.magFilter = si.minFilter = VK_FILTER_NEAREST;
        si.mipmapMode = VK_SAMPLER_MIPMAP_MODE_NEAREST;
        si.addressModeU = si.addressModeV = si.addressModeW = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
        si.maxLod = 0.0f; // the full-size image: pixel art stays crisp
        VK_CHECK(vkCreateSampler(app.device().device(), &si, nullptr, &nearest));
        si.magFilter = si.minFilter = VK_FILTER_LINEAR;
        si.mipmapMode = VK_SAMPLER_MIPMAP_MODE_LINEAR;
        si.maxLod = VK_LOD_CLAMP_NONE;
        VK_CHECK(vkCreateSampler(app.device().device(), &si, nullptr, &linear));
        const uint8_t px[4] = { 255, 255, 255, 255 };
        white = std::make_unique<Texture>(app.device(), px, 1, 1);
        whiteGroup = group(*white, nearest);
    }
    ~Gpu() {
        vkDeviceWaitIdle(app.device().device());
        for (AtlasGpu& a : atlases)
            if (a.group.handle) app.gpu().releaseBindGroup(a.group);
        if (whiteGroup.handle) app.gpu().releaseBindGroup(whiteGroup);
        if (nearest) vkDestroySampler(app.device().device(), nearest, nullptr);
        if (linear) vkDestroySampler(app.device().device(), linear, nullptr);
    }
    rhi::BindGroup group(const Texture& t, VkSampler sampler) {
        rhi::BindGroup g = app.gpu().createBindGroup(*layout);
        rhi::BindingWrite w;
        w.binding = 0;
        w.texture = rhi::TextureRef{ rhi::VulkanCommandList::toHandle(t.imageView()), rhi::VulkanCommandList::toHandle(sampler), false };
        app.gpu().writeBindGroup(g, *layout, { &w, 1 });
        return g;
    }
    void ensurePipeline(VkRenderPass pass) {
        if (pipeline && pipelinePass == pass) return;
        PipelineConfig c;
        c.customVertexBindings = { rhi::VertexBinding{ 0, sizeof(SpriteVertex), false } };
        c.customVertexAttributes = { rhi::VertexAttribute{ 0, 0, rhi::VertexFormat::Float2, 0 }, rhi::VertexAttribute{ 1, 0, rhi::VertexFormat::Float2, 8 },
                                     rhi::VertexAttribute{ 2, 0, rhi::VertexFormat::Float4, 16 } };
        c.cullMode = rhi::CullMode::None;
        c.depthTestEnable = false;
        c.depthWriteEnable = false;
        c.blendEnable = true;
        c.pushConstantRange = { rhi::kVertex, 0, sizeof(glm::mat4) };
        c.descriptorSetLayouts = { rhi::VulkanBindGroupLayout::vk(*layout) };
        c.fragmentConstants = { app.renderer().outputEncodesSrgb() ? 0u : 1u }; // as the UI: a UNORM target gets sRGB written
        pipeline = std::make_unique<Pipeline>(app.device(), pass, "shaders/sprite2d.vert.spv", "shaders/sprite2d.frag.spv", c);
        pipelinePass = pass;
    }
};

ScriptTwoD::ScriptTwoD(Application* app) : m_app(app) {}

ScriptTwoD::~ScriptTwoD() = default;

ScriptTwoD::Sprite* ScriptTwoD::sprite(int id) {
    for (Sprite& s : m_sprites)
        if (s.id == id) return &s;
    return nullptr;
}

ScriptTwoD::MapLayer* ScriptTwoD::layer(int id) {
    for (MapLayer& m : m_maps)
        if (m.id == id) return &m;
    return nullptr;
}

std::vector<const Tilemap*> ScriptTwoD::collisionMaps() const {
    std::vector<const Tilemap*> out;
    for (const MapLayer& m : m_maps)
        if (m.collides) out.push_back(&m.map);
    return out;
}

void ScriptTwoD::clear() {
    m_maps.clear();
    m_sprites.clear();
    m_lights.clear();
    for (const auto& b : m_bodies) m_world.remove(b.first);
    m_bodies.clear();
    m_active = false;
}

void ScriptTwoD::release(const std::string& source) {
    auto mine = [&](const std::string& s) { return s == source; };
    m_maps.erase(std::remove_if(m_maps.begin(), m_maps.end(), [&](const MapLayer& m) { return mine(m.source); }), m_maps.end());
    m_sprites.erase(std::remove_if(m_sprites.begin(), m_sprites.end(), [&](const Sprite& s) { return mine(s.source); }), m_sprites.end());
    m_lights.erase(std::remove_if(m_lights.begin(), m_lights.end(), [&](const Light& l) { return mine(l.source); }), m_lights.end());
    for (const auto& b : m_bodies)
        if (mine(b.second)) m_world.remove(b.first);
    m_bodies.erase(std::remove_if(m_bodies.begin(), m_bodies.end(), [&](const auto& b) { return mine(b.second); }), m_bodies.end());
}

void ScriptTwoD::fixedUpdate(float dt) {
    const std::vector<const Tilemap*> maps = collisionMaps();
    m_world.step(dt, maps);
}

void ScriptTwoD::update(float dt) {
    for (Sprite& s : m_sprites) {
        if (s.animating) {
            s.animTime += dt;
            s.frame = s.anim.frameAt(s.animTime);
        }
        if (s.body)
            if (Body2D* b = m_world.find(s.body)) s.position = b->position;
    }
}

glm::mat4 ScriptTwoD::viewProj(float aspect) const {
    const float h = m_viewHeight * 0.5f, w = h * std::max(aspect, 0.01f);
    // y up in the world, Vulkan's clip y down: flip.
    return glm::ortho(m_camera.x - w, m_camera.x + w, m_camera.y + h, m_camera.y - h, -1.0f, 1.0f);
}

glm::vec3 ScriptTwoD::lightAt(const glm::vec2& p, bool lit) const {
    if (!lit) return glm::vec3(1.0f);
    glm::vec3 c = m_ambient;
    for (const Light& l : m_lights) c += l.light.lightAt(p);
    return c;
}

void ScriptTwoD::buildQuads(float aspect, std::vector<Quad>& out) const {
    out.clear();
    const float halfH = m_viewHeight * 0.5f, halfW = halfH * std::max(aspect, 0.01f);
    if (m_clear.a > 0.0f) {
        Quad q;
        q.corners[0] = m_camera + glm::vec2(-halfW, -halfH);
        q.corners[1] = m_camera + glm::vec2(halfW, -halfH);
        q.corners[2] = m_camera + glm::vec2(halfW, halfH);
        q.corners[3] = m_camera + glm::vec2(-halfW, halfH);
        q.uv = glm::vec4(0.0f, 0.0f, 1.0f, 1.0f);
        q.color = m_clear;
        q.lit = false;
        out.push_back(q);
    }
    // Everything by z, tilemaps and sprites together; ties keep their order (maps first).
    struct Item { float z; int kind; size_t index; };
    std::vector<Item> items;
    for (size_t i = 0; i < m_maps.size(); ++i) items.push_back({ m_maps[i].z, 0, i });
    for (size_t i = 0; i < m_sprites.size(); ++i)
        if (m_sprites[i].visible) items.push_back({ m_sprites[i].z, 1, i });
    std::stable_sort(items.begin(), items.end(), [](const Item& a, const Item& b) { return a.z < b.z; });
    for (const Item& it : items) {
        if (it.kind == 0) {
            const MapLayer& m = m_maps[it.index];
            const Atlas* atlas = m.atlas >= 0 && m.atlas < int(m_atlases.size()) ? &m_atlases[size_t(m.atlas)] : nullptr;
            // Parallax: the layer shifts with the camera by (1 - factor).
            const glm::vec2 shift = m_camera * (1.0f - m.parallax);
            const float ts = m.map.tileSize();
            const glm::vec2 lo = m_camera - glm::vec2(halfW, halfH) - shift, hi = m_camera + glm::vec2(halfW, halfH) - shift;
            const glm::ivec2 c0 = glm::max(m.map.cellAt(lo) - 1, glm::ivec2(0)), c1 = glm::min(m.map.cellAt(hi) + 1, glm::ivec2(m.map.width() - 1, m.map.height() - 1));
            for (int y = c0.y; y <= c1.y; ++y)
                for (int x = c0.x; x <= c1.x; ++x) {
                    const uint16_t t = m.map.at(x, y);
                    if (!t) continue;
                    Quad q;
                    const glm::vec2 p = m.map.cellMin(x, y) + shift;
                    q.corners[0] = p;
                    q.corners[1] = p + glm::vec2(ts, 0.0f);
                    q.corners[2] = p + glm::vec2(ts, ts);
                    q.corners[3] = p + glm::vec2(0.0f, ts);
                    q.uv = atlas ? Tilemap::tileUv(t, atlas->columns, atlas->rows) : glm::vec4(0.0f, 0.0f, 1.0f, 1.0f);
                    q.color = m.tint;
                    q.atlas = atlas ? m.atlas : -1;
                    out.push_back(q);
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
            glm::vec4 uv = atlas ? Tilemap::tileUv(uint16_t(s.frame + 1), atlas->columns, atlas->rows) : glm::vec4(0.0f, 0.0f, 1.0f, 1.0f);
            if (s.flipX) std::swap(uv.x, uv.z);
            if (s.flipY) std::swap(uv.y, uv.w);
            q.uv = uv;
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
    const VkExtent2D extent = m_app->renderer().extent();
    const float aspect = extent.height ? float(extent.width) / float(extent.height) : 1.0f;
    std::vector<Quad> quads;
    buildQuads(aspect, quads);
    if (quads.empty()) return;
    // Lit at its corners by the 2D lights (smooth over tile-sized quads), as two triangles each.
    std::vector<SpriteVertex> verts;
    verts.reserve(quads.size() * 6);
    std::vector<std::pair<int, uint32_t>> runs; // atlas, vertex count, in order
    const bool anyLights = !m_lights.empty() || m_ambient != glm::vec3(1.0f);
    for (const Quad& q : quads) {
        const glm::vec2 uvs[4] = { { q.uv.x, q.uv.w }, { q.uv.z, q.uv.w }, { q.uv.z, q.uv.y }, { q.uv.x, q.uv.y } };
        SpriteVertex v[4];
        for (int k = 0; k < 4; ++k) {
            const glm::vec3 light = anyLights ? lightAt(q.corners[k], q.lit) : glm::vec3(1.0f);
            v[k] = { q.corners[k], uvs[k], glm::vec4(glm::vec3(q.color) * light, q.color.a) };
        }
        const int order[6] = { 0, 1, 2, 0, 2, 3 };
        for (int k : order) verts.push_back(v[k]);
        if (runs.empty() || runs.back().first != q.atlas) runs.emplace_back(q.atlas, 0u);
        runs.back().second += 6;
    }
    const uint32_t slot = m_app->renderer().currentFrameIndex() % Renderer::kMaxFramesInFlight;
    const size_t bytes = verts.size() * sizeof(SpriteVertex);
    if (!g.vertices[slot] || g.capacity[slot] < bytes) {
        if (g.vertices[slot]) m_app->renderer().retire(std::move(g.vertices[slot]));
        g.capacity[slot] = std::max<size_t>(bytes * 2, 64 * 1024);
        g.vertices[slot] = std::make_unique<Buffer>(m_app->device(), g.capacity[slot], VK_BUFFER_USAGE_VERTEX_BUFFER_BIT, VMA_MEMORY_USAGE_CPU_TO_GPU);
    }
    g.vertices[slot]->upload(verts.data(), bytes);
    // Atlases not loaded yet: load them now (a missing image draws as flat colour).
    g.atlases.resize(m_atlases.size());
    for (size_t i = 0; i < m_atlases.size(); ++i) {
        Gpu::AtlasGpu& a = g.atlases[i];
        if (a.texture || a.failed) continue;
        try {
            a.texture = std::make_unique<Texture>(m_app->device(), m_atlases[i].path);
            a.group = g.group(*a.texture, m_atlases[i].pixel ? g.nearest : g.linear);
        } catch (const std::exception& e) {
            log::get("TwoD")->warn("twod: atlas '{}' ({}) can't be loaded: {}", m_atlases[i].name, m_atlases[i].path, e.what());
            a.failed = true;
        }
    }
    const VkRenderPass pass = m_app->renderer().overlayRenderPass();
    g.ensurePipeline(pass);
    VkCommandBuffer cmd = ctx.cmd;
    g.pipeline->bind(cmd);
    const VkViewport vp{ 0.0f, 0.0f, float(extent.width), float(extent.height), 0.0f, 1.0f };
    const VkRect2D sc{ { 0, 0 }, extent };
    vkCmdSetViewport(cmd, 0, 1, &vp);
    vkCmdSetScissor(cmd, 0, 1, &sc);
    const glm::mat4 vpm = viewProj(aspect);
    vkCmdPushConstants(cmd, g.pipeline->layout(), VK_SHADER_STAGE_VERTEX_BIT, 0, sizeof(vpm), &vpm);
    const VkBuffer vb = g.vertices[slot]->handle();
    const VkDeviceSize offset = 0;
    vkCmdBindVertexBuffers(cmd, 0, 1, &vb, &offset);
    uint32_t first = 0;
    for (const auto& [atlas, count] : runs) {
        rhi::BindGroup group = g.whiteGroup;
        if (atlas >= 0 && size_t(atlas) < g.atlases.size() && g.atlases[size_t(atlas)].group.handle) group = g.atlases[size_t(atlas)].group;
        const VkDescriptorSet set = rhi::VulkanGpuDevice::set(group);
        vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, g.pipeline->layout(), 0, 1, &set, 0, nullptr);
        vkCmdDraw(cmd, count, 1, first, 0);
        first += count;
    }
}

void ScriptTwoD::bind(ScriptVM& vm) {
    auto src = [&vm] { return vm.currentSource(); };
    // twod.camera(x, y [, height]): what the view looks at, `height` world units tall (12)
    vm.registerFunction("twod", "camera", [this](lua_State* L) {
        if (lua_gettop(L) >= 2) {
            m_camera = glm::vec2(float(luaL_checknumber(L, 1)), float(luaL_checknumber(L, 2)));
            if (lua_gettop(L) >= 3) m_viewHeight = std::clamp(float(luaL_checknumber(L, 3)), 0.5f, 10000.0f);
        }
        lua_pushnumber(L, m_camera.x);
        lua_pushnumber(L, m_camera.y);
        lua_pushnumber(L, m_viewHeight);
        return 3;
    });
    // twod.background(r, g, b [, a]): fill the screen first (a 2D game over no 3D scene); a = 0 draws over the 3D view
    vm.registerFunction("twod", "background", [this](lua_State* L) {
        m_clear = glm::vec4(float(luaL_checknumber(L, 1)), float(luaL_checknumber(L, 2)), float(luaL_checknumber(L, 3)), float(luaL_optnumber(L, 4, 1.0)));
        m_active = true;
        return 0;
    });
    // twod.atlas(name, image, columns, rows [, {smooth = true}]) -> atlas name: a sprite sheet or tileset in the game's folder
    vm.registerFunction("twod", "atlas", [this, src](lua_State* L) {
        const std::string name = luaL_checkstring(L, 1), image = luaL_checkstring(L, 2);
        const int columns = std::max(1, int(luaL_checkinteger(L, 3))), rows = std::max(1, int(luaL_checkinteger(L, 4)));
        if (!plainPath(image)) return luaL_error(L, "twod.atlas: image '%s' must be a relative path inside the game's folder", image.c_str());
        std::filesystem::path found;
        std::error_code ec;
        for (const std::filesystem::path& dir : searchDirs)
            if (std::filesystem::is_regular_file(dir / image, ec)) {
                found = dir / image;
                break;
            }
        if (found.empty()) {
            lua_pushnil(L);
            lua_pushfstring(L, "no image '%s' in the game's folders", image.c_str());
            return 2;
        }
        Atlas a{ name, found.string(), src(), columns, rows, !(lua_istable(L, 5) && ScriptVM::fieldBool(L, 5, "smooth", false)) };
        for (Atlas& old : m_atlases)
            if (old.name == name) {
                const bool same = old.path == a.path;
                old = a;
                if (!same && m_gpu && size_t(&old - m_atlases.data()) < m_gpu->atlases.size()) {
                    auto& gpuAtlas = m_gpu->atlases[size_t(&old - m_atlases.data())];
                    if (gpuAtlas.texture) m_app->renderer().retire(std::move(gpuAtlas.texture));
                    gpuAtlas.failed = false; // its old bind group leaks until the device goes: rare (a script swapping images)
                    gpuAtlas.group = {};
                }
                lua_pushstring(L, name.c_str());
                return 1;
            }
        m_atlases.push_back(a);
        lua_pushstring(L, name.c_str());
        return 1;
    });
    auto atlasArg = [this](lua_State* L, int t, const char* fn) -> int {
        const std::string name = ScriptVM::fieldString(L, t, "atlas", "");
        if (name.empty()) return -1;
        for (size_t i = 0; i < m_atlases.size(); ++i)
            if (m_atlases[i].name == name) return int(i);
        luaL_error(L, "%s: no atlas '%s' (twod.atlas first)", fn, name.c_str());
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
        m_maps.push_back(std::move(m));
        m_active = true;
        lua_pushinteger(L, m_maps.back().id);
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
        s.anchor = vec2Field(L, 1, "anchor", s.anchor);
        s.z = ScriptVM::fieldNumber(L, 1, "z", 1.0f);
        s.rotation = ScriptVM::fieldNumber(L, 1, "rotation", 0.0f);
        s.flipX = ScriptVM::fieldBool(L, 1, "flip", false);
        s.lit = !ScriptVM::fieldBool(L, 1, "unlit", false);
        s.color = colorField(L, 1, "color", glm::vec4(1.0f));
        s.body = int(ScriptVM::fieldNumber(L, 1, "body", 0.0f));
        m_sprites.push_back(s);
        m_active = true;
        lua_pushinteger(L, s.id);
        return 1;
    });
    auto spriteArg = [this](lua_State* L, const char* fn) -> Sprite& {
        Sprite* s = sprite(int(luaL_checkinteger(L, 1)));
        if (!s) luaL_error(L, "%s: no sprite %d", fn, int(lua_tointeger(L, 1)));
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
        a.fps = ScriptVM::fieldNumber(L, 2, "fps", a.fps);
        a.loop = ScriptVM::fieldBool(L, 2, "loop", a.loop);
        // The same animation again keeps playing (call it every frame from a state machine).
        if (!(s.animating && s.anim.frames == a.frames && s.anim.fps == a.fps)) s.animTime = 0.0f;
        s.anim = a;
        s.animating = !a.frames.empty();
        return 0;
    });
    vm.registerFunction("twod", "remove", [this](lua_State* L) {
        const int id = int(luaL_checkinteger(L, 1));
        m_sprites.erase(std::remove_if(m_sprites.begin(), m_sprites.end(), [id](const Sprite& s) { return s.id == id; }), m_sprites.end());
        m_maps.erase(std::remove_if(m_maps.begin(), m_maps.end(), [id](const MapLayer& m) { return m.id == id; }), m_maps.end());
        m_lights.erase(std::remove_if(m_lights.begin(), m_lights.end(), [id](const Light& l) { return l.id == id; }), m_lights.end());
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
    // twod.body{pos, size = Vec(w, h), gravity = 1, solid = true, static = false} -> id: a 2D physics box (kke::World2D)
    vm.registerFunction("twod", "body", [this, src](lua_State* L) {
        luaL_checktype(L, 1, LUA_TTABLE);
        Body2D b;
        b.position = vec2Field(L, 1, "pos", b.position);
        b.half = glm::max(vec2Field(L, 1, "size", b.half * 2.0f) * 0.5f, glm::vec2(0.01f));
        b.gravityScale = ScriptVM::fieldNumber(L, 1, "gravity", 1.0f);
        b.solid = ScriptVM::fieldBool(L, 1, "solid", true);
        b.movable = !ScriptVM::fieldBool(L, 1, "static", false);
        b.snap = ScriptVM::fieldBool(L, 1, "snap", true);
        const int id = m_world.add(b);
        m_bodies.emplace_back(id, src());
        lua_pushinteger(L, id);
        return 1;
    });
    auto bodyArg = [this](lua_State* L, const char* fn) -> Body2D& {
        Body2D* b = m_world.find(int(luaL_checkinteger(L, 1)));
        if (!b) luaL_error(L, "%s: no body %d", fn, int(lua_tointeger(L, 1)));
        return *b;
    };
    // twod.velocity(id [, vx, vy]) -> vx, vy
    vm.registerFunction("twod", "velocity", [bodyArg](lua_State* L) {
        Body2D& b = bodyArg(L, "twod.velocity");
        if (lua_gettop(L) >= 3) b.velocity = glm::vec2(float(luaL_checknumber(L, 2)), float(luaL_checknumber(L, 3)));
        lua_pushnumber(L, b.velocity.x);
        lua_pushnumber(L, b.velocity.y);
        return 2;
    });
    // twod.position(id [, x, y]) -> x, y (a body)
    vm.registerFunction("twod", "position", [bodyArg](lua_State* L) {
        Body2D& b = bodyArg(L, "twod.position");
        if (lua_gettop(L) >= 3) b.position = glm::vec2(float(luaL_checknumber(L, 2)), float(luaL_checknumber(L, 3)));
        lua_pushnumber(L, b.position.x);
        lua_pushnumber(L, b.position.y);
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
    // twod.gravity(x, y)
    vm.registerFunction("twod", "gravity", [this](lua_State* L) {
        if (lua_gettop(L) >= 2) m_world.gravity = glm::vec2(float(luaL_checknumber(L, 1)), float(luaL_checknumber(L, 2)));
        lua_pushnumber(L, m_world.gravity.x);
        lua_pushnumber(L, m_world.gravity.y);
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
    // twod.light{pos, color, intensity, radius} -> id; twod.ambient(r, g, b): the light everywhere (1, 1, 1 = unlit)
    vm.registerFunction("twod", "light", [this, src](lua_State* L) {
        luaL_checktype(L, 1, LUA_TTABLE);
        Light l;
        l.id = m_next++;
        l.source = src();
        l.light.position = vec2Field(L, 1, "pos", l.light.position);
        l.light.color = glm::vec3(colorField(L, 1, "color", glm::vec4(1.0f)));
        l.light.intensity = ScriptVM::fieldNumber(L, 1, "intensity", 1.0f);
        l.light.radius = std::max(0.01f, ScriptVM::fieldNumber(L, 1, "radius", 6.0f));
        m_lights.push_back(l);
        lua_pushinteger(L, l.id);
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

} // namespace kke
