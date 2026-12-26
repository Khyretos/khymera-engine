// Credit: original (task 60: origin not found, written here). The script terrain: one heightmap cut into
// square chunks drawn at a detail step that halves with distance, skirts hiding the cracks between steps, and
// tiles streamed in round the player. No source was found in the code, its history, the docs or the notes.
// Related, not known as the source: Thatcher Ulrich 2002, "Rendering Massive Terrains using Chunked Level of
// Detail Control" (SIGGRAPH 2002 course notes), the same chunks-plus-skirts idea. Grass blades and their
// Voronoi clumps follow Wohllaib, GDC 2021 (credited in khy/GrassField.h).

#include "khy/ScriptTerrain.h"
#include "khy/Index.h"
#include "khy/LuaAux.h"
#include "khy/Profiler.h"

#include "khy/Application.h"
#include "khy/DevTools.h"
#include "khy/EditorWatch.h"
#include "khy/GrassField.h"
#include "khy/Log.h"
#include "khy/ModelAsset.h"
#include "khy/Module.h"
#include "khy/Picking.h"
#include "khy/ScriptVM.h"
#include "khy/TreeGrowth.h"
#include "khy/TreeKit.h"
#include "khy/SphereImpostors.h"
#include "TerrainLook.h"
#include "khy/modules/ModelModule.h"
#if KHY_ENABLE_JOLT
#include "khy/RigidWorld.h"
#if KHY_ENABLE_JOLT
#include "khy/modules/PhysicsBridgeModule.h"
#endif
#endif

#include <lua.h>

#include <glm/gtc/matrix_transform.hpp>

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstddef>
#include <exception>
#include <filesystem>
#include <string>
#include <system_error>

namespace khy {

const std::vector<ScriptTerrain::Setting>& ScriptTerrain::settings() {
    static const std::vector<Setting> list = {
        { "pos", "Place", "Where the middle of the land stands.", 3, false, false, 0.0f, 0.0f, "m" },
        { "size", "Size", "How wide and deep the land is. A smaller land is less to keep and draw (a tutorial needs little).", 1, false, false, 4.0f, 16384.0f, "m" },
        { "resolution", "Detail", "Height samples per side (65 to 1025): more is finer hills and more memory.", 1, false, true, 65.0f, 1025.0f, "" },
        { "height", "Mountain height", "How high the highest hills reach.", 1, false, false, 0.0f, 2000.0f, "m" },
        { "seed", "Seed", "Another number, other hills of the same kind.", 1, false, true, 0.0f, 100000.0f, "" },
        { "feature", "Hill width", "How wide one hill is (0: a fifth of the land).", 1, false, false, 0.0f, 5000.0f, "m" },
        { "octaves", "Layers of detail", "How many finer and finer noise layers make the hills (1 to 8).", 1, false, true, 1.0f, 8.0f, "" },
        { "roughness", "Roughness", "How much each finer layer adds: low is smooth, high is rough.", 1, false, false, 0.0f, 1.0f, "" },
        { "ridged", "Ridged", "Sharp mountain ridges instead of round hills.", 1, true, false, 0.0f, 1.0f, "" },
        { "island", "Island", "Lowers the edges into the sea: 0 none, 1 a round island.", 1, false, false, 0.0f, 1.0f, "" },
        { "plain", "Flat middle", "How much of the middle is flat (0 to 0.9 of the land): where a level is built.", 1, false, false, 0.0f, 0.9f, "" },
        { "plainHeight", "Flat middle height", "The flat middle's height.", 1, false, false, 0.0f, 500.0f, "m" },
        { "rim", "Mountain rim", "Mountains round the edge, rising from this share of the way out (0 none).", 1, false, false, 0.0f, 0.9f, "" },
        { "flat", "Flat", "No hills at all: a flat land to build on.", 1, true, false, 0.0f, 1.0f, "" },
        { "rock", "Rock on slopes", "Steep slopes show rock by themselves.", 1, true, false, 0.0f, 1.0f, "" },
        { "rockSlope", "Rock from", "How steep a slope is before it shows rock.", 1, false, false, 5.0f, 89.0f, "deg" },
    };
    return list;
}

namespace {

constexpr uint32_t kNoBody = 0xffffffffu;

// A name a script may give: relative, inside the folders we search.
bool safeRelative(const std::string& path) {
    if (path.empty() || path.size() > 512) return false;
    const std::filesystem::path p(path);
    if (p.is_absolute() || p.has_root_name() || p.has_root_directory()) return false;
    for (const auto& part : p)
        if (part == "..") return false;
    return path.find('\\') == std::string::npos && path.find(':') == std::string::npos;
}

// A layer by number (1-4) or by name.
int layerArg(lua_State* L, int idx, const Terrain& t, const char* what) {
    if (lua_type(L, idx) == LUA_TNUMBER) {
        const lua_Integer i = lua_tointeger(L, idx);
        if (i < 1 || i > Terrain::kLayers) khy::luaError(L, "%s: layer %d: there are layers 1 to %d", what, int(i), Terrain::kLayers);
        return int(i) - 1;
    }
    const std::string name = luaL_checkstring(L, idx);
    for (int i = 0; i < Terrain::kLayers; ++i)
        if (t.layers[size_t(i)].name == name) return i;
    khy::luaError(L, "%s: no layer called '%s'", what, name.c_str());
    return 0;
}

// A layer's fields from the table at idx: name, color, and how it looks up
// close: texture (a relative image path), scale (metres per repeat), tint, roughness.
void readLayer(lua_State* L, int idx, TerrainLayer& l, const char* what) {
    l.name = ScriptVM::fieldString(L, idx, "name", l.name);
    l.color = ScriptVM::fieldVec3(L, idx, "color", l.color);
    lua_getfield(L, idx, "texture");
    if (lua_isstring(L, -1)) {
        const std::string tex = lua_tostring(L, -1);
        if (!tex.empty() && !safeRelative(tex)) khy::luaError(L, "%s: texture '%s' must be a relative path inside the game's folder", what, tex.c_str());
        l.texture = tex;
    } else if (lua_isboolean(L, -1) && !lua_toboolean(L, -1)) {
        l.texture.clear(); // texture = false: back to the pattern
    }
    lua_pop(L, 1);
    const float scale = ScriptVM::fieldNumber(L, idx, "scale", l.scale);
    if (!(scale > 0.0f) || scale > 1000.0f) khy::luaError(L, "%s: scale is metres per repeat (above 0), got %f", what, double(scale));
    l.scale = scale;
    l.tint = glm::max(ScriptVM::fieldVec3(L, idx, "tint", l.tint), glm::vec3(0.0f));
    l.roughness = std::clamp(ScriptVM::fieldNumber(L, idx, "roughness", l.roughness), 0.0f, 1.0f);
}

} // namespace

// terrain.stream's tiles into the world: meshes for the GPU, a height field each for physics (main thread).
class ScriptTerrain::StreamSink : public TerrainStream::Sink {
public:
    explicit StreamSink(ScriptTerrain& owner) : m_owner(owner) {}
    void tileIn(const std::string& name, const Terrain& terrain, std::vector<TerrainStream::ChunkMesh>& chunks) override {
        StreamedTile& tile = m_owner.m_tiles[name];
        tile.meshes.resize(chunks.size());
        tile.indexCounts.assign(chunks.size(), 0);
        tile.bounds.assign(chunks.size(), { glm::vec3(0.0f), glm::vec3(0.0f) });
        for (size_t i = 0; i < chunks.size(); ++i) m_owner.streamMesh(tile, i, chunks[i]);
#if KHY_ENABLE_JOLT
        if (m_owner.m_world) {
            RigidWorld::BodyDesc d;
            d.shape = RigidWorld::Shape::HeightField;
            d.motion = RigidWorld::Motion::Static;
            d.heights = terrain.heights();
            d.heightSamples = uint32_t(terrain.samples());
            d.heightSpacing = terrain.spacing();
            d.position = terrain.corner();
            d.friction = 0.8f;
            d.restitution = 0.05f;
            tile.body = m_owner.m_world->add(d);
            m_owner.notMirrored(tile.body);
        }
#else
        (void)terrain;
#endif
    }
    void chunkChanged(const std::string& name, size_t chunk, TerrainStream::ChunkMesh& mesh) override {
        const auto it = m_owner.m_tiles.find(name);
        if (it != m_owner.m_tiles.end() && chunk < it->second.meshes.size()) m_owner.streamMesh(it->second, chunk, mesh);
    }
    void tileOut(const std::string& name) override {
        const auto it = m_owner.m_tiles.find(name);
        if (it == m_owner.m_tiles.end()) return;
#if KHY_ENABLE_JOLT
        if (m_owner.m_world && it->second.body != kNoBody) m_owner.m_world->remove(it->second.body);
#endif
        if (m_owner.m_app) // frames in flight may still draw its meshes
            m_owner.m_app->retire(std::shared_ptr<void>(std::make_shared<std::vector<std::unique_ptr<DynamicMeshRenderer>>>(std::move(it->second.meshes))));
        m_owner.m_tiles.erase(it);
    }

private:
    ScriptTerrain& m_owner;
};

ScriptTerrain::ScriptTerrain(Application* app, RigidWorld* world) : m_app(app), m_world(world), m_sink(std::make_unique<StreamSink>(*this)) {}

ScriptTerrain::~ScriptTerrain() {
    stopStream();
    clear();
}

void ScriptTerrain::streamMesh(StreamedTile& tile, size_t chunk, TerrainStream::ChunkMesh& mesh) {
    tile.indexCounts[chunk] = mesh.indices.size();
    tile.bounds[chunk] = { mesh.lo, mesh.hi };
    if (!m_app || mesh.indices.empty()) return;
    if (!tile.meshes[chunk]) {
        tile.meshes[chunk] = std::make_unique<DynamicMeshRenderer>(*m_app);
        meshMade(*tile.meshes[chunk], chunk);
    }
    tile.meshes[chunk]->upload(mesh.vertices, mesh.indices);
}

void ScriptTerrain::meshMade(DynamicMeshRenderer& mesh, size_t chunk) {
    mesh.setHidden(m_hidden);
    if constexpr (dev::kEnabled) {
        const std::string by = m_owner.empty() ? std::string("a script") : std::filesystem::path(m_owner).filename().string();
        editor::watch::name(&mesh, "Terrain chunk " + std::to_string(chunk) + " (made by " + by + ")");
    }
}

void ScriptTerrain::setHidden(bool hidden) {
    m_hidden = hidden;
    for (const auto& m : m_meshes)
        if (m) m->setHidden(hidden);
    for (auto& [name, tile] : m_tiles)
        for (const auto& m : tile.meshes)
            if (m) m->setHidden(hidden);
}

bool ScriptTerrain::drawsWith(const void* mesh) const {
    if (!mesh) return false;
    for (const auto& m : m_meshes)
        if (m.get() == mesh) return true;
    for (const auto& [name, tile] : m_tiles)
        for (const auto& m : tile.meshes)
            if (m.get() == mesh) return true;
    return false;
}

void ScriptTerrain::stopStream() {
    if (m_stream) m_stream->clear(); // every tile out through the sink
    m_stream.reset();
    m_tiles.clear();
    m_streamOwner.clear();
}

std::string ScriptTerrain::findFile(const std::string& name) const {
    if (!safeRelative(name)) return {};
    std::error_code ec;
    for (const std::filesystem::path& dir : searchDirs)
        if (std::filesystem::is_regular_file(dir / name, ec)) return (dir / name).string();
    if (std::filesystem::is_regular_file(name, ec)) return name;
    return {};
}

size_t ScriptTerrain::scatteredCount() const {
    size_t n = 0;
    for (const ScatterGroup& g : m_groups) n += g.placed.size();
    return n;
}

void ScriptTerrain::removeGroup(ScatterGroup& g) {
    if (m_models)
        for (uint32_t i : g.instances) m_models->remove(i);
#if KHY_ENABLE_JOLT
    if (m_world)
        for (uint32_t b : g.bodies) m_world->remove(b);
#endif
    g.instances.clear();
    g.bodies.clear();
    g.placed.clear();
    g.grazed.clear();
    g.bitten.clear();
    g.cells.clear();
    g.cellsX = g.cellsZ = 0;
}

glm::mat4 ScriptTerrain::shown(const ScatterGroup& g, size_t i) {
    const glm::mat4 m = g.placed[i].transform();
    if (i >= g.grazed.size() || g.grazed[i] >= 1.0f) return m;
    return m * glm::scale(glm::mat4(1.0f), glm::vec3(1.0f, std::max(0.15f, g.grazed[i]), 1.0f));
}

void ScriptTerrain::indexGrass(ScatterGroup& g) {
    if (g.cellsX > 0 || g.placed.empty()) return;
    glm::vec2 lo(g.placed[0].position.x, g.placed[0].position.z), hi = lo;
    for (const Terrain::Placement& p : g.placed) {
        lo = glm::min(lo, glm::vec2(p.position.x, p.position.z));
        hi = glm::max(hi, glm::vec2(p.position.x, p.position.z));
    }
    g.cellLo = lo;
    g.cellsX = int((hi.x - lo.x) / kGrazeCell) + 1;
    g.cellsZ = int((hi.y - lo.y) / kGrazeCell) + 1;
    g.cells.assign(size_t(g.cellsX) * size_t(g.cellsZ), {});
    for (size_t i = 0; i < g.placed.size(); ++i) {
        const int cx = int((g.placed[i].position.x - lo.x) / kGrazeCell), cz = int((g.placed[i].position.z - lo.y) / kGrazeCell);
        g.cells[size_t(cz) * size_t(g.cellsX) + size_t(cx)].push_back(uint32_t(i));
    }
}

float ScriptTerrain::graze(float x, float z, float radius, float bite) {
    float eaten = 0.0f;
    if (radius <= 0.0f || bite <= 0.0f) return 0.0f;
    const float r2 = radius * radius;
    for (ScatterGroup& g : m_groups) {
        if (!g.grass || g.placed.empty()) continue;
        indexGrass(g);
        const int x0 = std::max(0, int((x - radius - g.cellLo.x) / kGrazeCell)), x1 = std::min(g.cellsX - 1, int((x + radius - g.cellLo.x) / kGrazeCell));
        const int z0 = std::max(0, int((z - radius - g.cellLo.y) / kGrazeCell)), z1 = std::min(g.cellsZ - 1, int((z + radius - g.cellLo.y) / kGrazeCell));
        for (int cz = z0; cz <= z1; ++cz)
            for (int cx = x0; cx <= x1; ++cx)
                for (uint32_t i : g.cells[size_t(cz) * size_t(g.cellsX) + size_t(cx)]) {
                    const glm::vec3& at = g.placed[i].position;
                    const float dx = at.x - x, dz = at.z - z;
                    if (dx * dx + dz * dz > r2) continue;
                    if (g.grazed.empty()) g.grazed.assign(g.placed.size(), 1.0f);
                    float& left = g.grazed[i];
                    if (left <= 0.15f) continue;
                    if (left >= 1.0f) g.bitten.push_back(i);
                    const float before = left;
                    left = std::max(0.15f, left - bite);
                    eaten += before - left;
                    if (m_models && i < g.instances.size()) m_models->setTransform(g.instances[i], shown(g, i));
                }
    }
    return eaten;
}

void ScriptTerrain::regrow(float dt) {
    if (grassRegrowth <= 0.0f || dt <= 0.0f) return;
    for (ScatterGroup& g : m_groups) {
        size_t keep = 0;
        for (uint32_t i : g.bitten) {
            if (i >= g.grazed.size()) continue;
            float& left = g.grazed[i];
            left = std::min(1.0f, left + grassRegrowth * dt);
            if (m_models && i < g.instances.size()) m_models->setTransform(g.instances[i], shown(g, i));
            if (left < 1.0f) g.bitten[keep++] = i;
        }
        g.bitten.resize(keep);
    }
}

int ScriptTerrain::addGrass(std::vector<Terrain::Placement> placed) {
    ScatterGroup g;
    g.id = m_nextGroup++;
    g.grass = true;
    g.placed = std::move(placed);
    m_groups.push_back(std::move(g));
    return m_groups.back().id;
}

size_t ScriptTerrain::grazedCount() const {
    size_t n = 0;
    for (const ScatterGroup& g : m_groups) n += g.bitten.size();
    return n;
}

float ScriptTerrain::grassAt(float x, float z, float radius) {
    float have = 0.0f;
    const float r2 = radius * radius;
    for (ScatterGroup& g : m_groups) {
        if (!g.grass || g.placed.empty()) continue;
        indexGrass(g);
        const int x0 = std::max(0, int((x - radius - g.cellLo.x) / kGrazeCell)), x1 = std::min(g.cellsX - 1, int((x + radius - g.cellLo.x) / kGrazeCell));
        const int z0 = std::max(0, int((z - radius - g.cellLo.y) / kGrazeCell)), z1 = std::min(g.cellsZ - 1, int((z + radius - g.cellLo.y) / kGrazeCell));
        for (int cz = z0; cz <= z1; ++cz)
            for (int cx = x0; cx <= x1; ++cx)
                for (uint32_t i : g.cells[size_t(cz) * size_t(g.cellsX) + size_t(cx)]) {
                    const glm::vec3& at = g.placed[i].position;
                    const float dx = at.x - x, dz = at.z - z;
                    if (dx * dx + dz * dz > r2) continue;
                    have += i < g.grazed.size() ? (g.grazed[i] - 0.15f) / 0.85f : 1.0f;
                }
    }
    return have;
}

void ScriptTerrain::addBody(ScatterGroup& g, const Terrain::Placement& p) {
#if KHY_ENABLE_JOLT
    if (!m_world || g.solidRadius <= 0.0f) return;
    RigidWorld::BodyDesc d;
    d.shape = RigidWorld::Shape::Capsule;
    d.motion = RigidWorld::Motion::Static;
    d.radius = g.solidRadius * p.scale;
    d.halfHeight = std::max(0.01f, g.solidHalfHeight * p.scale - d.radius);
    d.position = p.position + glm::vec3(0.0f, g.solidHalfHeight * p.scale, 0.0f);
    g.bodies.push_back(m_world->add(d));
#else
    (void)g;
    (void)p;
#endif
}

void ScriptTerrain::reground(const Terrain::Rect& r) {
    if (r.empty() || !m_terrain) return;
    const float s = m_terrain->spacing();
    const glm::vec3 c = m_terrain->corner();
    // The rectangle in world x/z, one sample wider (a cell's height depends on both corners).
    const float x0 = c.x + float(r.x0 - 1) * s, x1 = c.x + float(r.x1 + 1) * s;
    const float z0 = c.z + float(r.z0 - 1) * s, z1 = c.z + float(r.z1 + 1) * s;
    for (ScatterGroup& g : m_groups)
        for (size_t i = 0; i < g.placed.size(); ++i) {
            Terrain::Placement& p = g.placed[i];
            if (p.position.x < x0 || p.position.x > x1 || p.position.z < z0 || p.position.z > z1) continue;
            p.position.y = m_terrain->heightAt(p.position.x, p.position.z);
            if (g.align) p.up = m_terrain->normalAt(p.position.x, p.position.z);
            if (m_models && i < g.instances.size()) m_models->setTransform(g.instances[i], shown(g, i));
#if KHY_ENABLE_JOLT
            if (m_world && i < g.bodies.size())
                m_world->setTransform(g.bodies[i], p.position + glm::vec3(0.0f, g.solidHalfHeight * p.scale, 0.0f), glm::quat(1.0f, 0.0f, 0.0f, 0.0f));
#endif
        }
}

void ScriptTerrain::clear() {
    for (ScatterGroup& g : m_groups) removeGroup(g);
    m_groups.clear();
#if KHY_ENABLE_JOLT
    if (m_world && m_body != kNoBody) m_world->remove(m_body);
#endif
    m_body = kNoBody;
    m_blades.reset(); // retires its chunks' meshes
    m_look.reset(); // retires its own pipelines, textures and buffers
    m_terrain.reset();
    m_chunks.reset();
    if (m_app && !m_meshes.empty()) // frames in flight may still draw them (a biome swapped for another)
        m_app->retire(std::shared_ptr<void>(std::make_shared<std::vector<std::unique_ptr<DynamicMeshRenderer>>>(std::move(m_meshes))));
    m_meshes.clear();
    m_meshIndices.clear();
    m_bounds.clear();
    m_owner.clear();
    m_collisionDirty = false;
    m_unstroked = Terrain::Patch{};
    m_strokesBegun = false;
}

void ScriptTerrain::release(const std::string& source) {
    if (m_terrain && m_owner == source) clear();
    if (m_stream && m_streamOwner == source) stopStream();
}

int ScriptTerrain::layerIndex(const std::string& name) const {
    if (!m_terrain || name.empty()) return -1;
    for (int i = 0; i < Terrain::kLayers; ++i)
        if (m_terrain->layers[size_t(i)].name == name) return i;
    return -1;
}

bool ScriptTerrain::drawVoxels(const RenderContext& ctx, DynamicMeshRenderer& mesh) {
    return m_terrain && m_look && m_look->ready() && m_look->drawVoxels(ctx, mesh, *m_terrain);
}

size_t ScriptTerrain::waterAdded(const glm::vec2& lo, const glm::vec2& hi, float bank,
                                 const std::function<bool(const glm::vec2&, float&)>& level) {
    if (!m_terrain) return 0;
    const Terrain::Rect r = m_terrain->markWater(lo, hi, bank, level);
    if (r.empty()) return 0;
    if (m_chunks) m_chunks->touch(r); // the meshes carry the wetness
    if (m_blades) {
        const float sp = m_terrain->spacing();
        const glm::vec3 c = m_terrain->corner();
        m_blades->groundChanged({ c.x + float(r.x0 - 1) * sp, c.z + float(r.z0 - 1) * sp }, { c.x + float(r.x1 + 1) * sp, c.z + float(r.z1 + 1) * sp });
    }
    size_t gone = 0;
    for (ScatterGroup& g : m_groups) {
        if (g.maxWet >= 1.0f) continue;
        size_t keep = 0;
        for (size_t i = 0; i < g.placed.size(); ++i) {
            const glm::vec3 at = g.placed[i].position;
            if (m_terrain->wetAt(at.x, at.z) > g.maxWet) {
                if (m_models && i < g.instances.size()) m_models->remove(g.instances[i]);
#if KHY_ENABLE_JOLT
                if (m_world && i < g.bodies.size()) m_world->remove(g.bodies[i]);
#endif
                ++gone;
                continue;
            }
            if (keep != i) {
                g.placed[keep] = g.placed[i];
                if (i < g.instances.size()) g.instances[keep] = g.instances[i];
                if (i < g.bodies.size()) g.bodies[keep] = g.bodies[i];
                if (i < g.grazed.size()) g.grazed[keep] = g.grazed[i];
            }
            ++keep;
        }
        if (keep != g.placed.size() && g.grass) { // the indices moved: find the bitten ones again
            g.cells.clear();
            g.cellsX = g.cellsZ = 0;
            if (g.grazed.size() > keep) g.grazed.resize(keep);
            g.bitten.clear();
            for (size_t i = 0; i < g.grazed.size(); ++i)
                if (g.grazed[i] < 1.0f) g.bitten.push_back(uint32_t(i));
        }
        g.placed.resize(keep);
        if (g.instances.size() > keep) g.instances.resize(keep);
        if (g.bodies.size() > keep) g.bodies.resize(keep);
    }
    return gone;
}

std::filesystem::path ScriptTerrain::editsFile() const {
    return (searchDirs.empty() ? std::filesystem::path(".") : searchDirs.front()) / "terrain_editor.kkterrain";
}

bool ScriptTerrain::saveEdits(std::string* where, std::string* error) const {
    if (!m_terrain) {
        if (error) *error = "there is no terrain";
        return false;
    }
    const std::filesystem::path file = editsFile();
    if (!m_terrain->save(file, error)) return false;
    if (where) *where = file.string();
    return true;
}

namespace {
Terrain::Patch wholeLand(const Terrain& t) {
    Terrain::Rect all;
    all.x1 = all.z1 = t.samples() - 1;
    return t.copyPatch(all);
}
} // namespace

void ScriptTerrain::beginStrokes() {
    if (!m_terrain || m_strokesBegun) return;
    m_strokesBegun = true;
    if (m_unstroked.heights.empty()) m_unstroked = wholeLand(*m_terrain);
}

bool ScriptTerrain::remake(const std::function<bool()>& run) {
    if (!m_waiting && (!m_terrain || m_unstroked.heights.empty())) return run();
    Strokes s;
    const std::string owner = strokesOwner();
    if (m_waiting) {
        s = std::move(*m_waiting);
        m_waiting.reset();
    } else {
        s.from = std::move(m_unstroked);
        s.size = m_terrain->size();
        s.samples = m_terrain->samples();
        s.corner = m_terrain->corner();
        s.atCreate = m_editsLoaded;
        s.begun = m_strokesBegun;
        if (m_strokesBegun) {
            s.to = wholeLand(*m_terrain);
        } else { // only the saved ones, not what the game itself dug since (a crater)
            std::string err;
            if (const auto e = Terrain::load(editsFile(), &err); e && s.fits(*e)) s.to = wholeLand(*e);
        }
    }
    m_remaking = &s;
    bool ok = false;
    try {
        ok = run();
    } catch (...) {
        m_remaking = nullptr;
        throw;
    }
    m_remaking = nullptr;
    if (!m_terrain) {
        m_waiting = std::move(s);
        m_waitingOwner = owner;
        return ok;
    }
    if (!s.fits(*m_terrain)) return ok;
    m_strokesBegun = s.begun;
    if (s.atCreate) return ok; // terrain.create laid them
    m_unstroked = wholeLand(*m_terrain);
    const Terrain::Rect r = m_terrain->putDifference(s.from, s.to);
    if (!r.empty()) {
        touched(r);
        rebuildCollision();
    }
    return ok;
}

void ScriptTerrain::touched(const Terrain::Rect& r) {
    if (r.empty() || !m_chunks) return;
    m_chunks->touch(r);
    if (m_look) m_look->markControl(r); // autoRock follows the slopes
    if (m_blades && m_terrain) {
        const float sp = m_terrain->spacing();
        const glm::vec3 c = m_terrain->corner();
        m_blades->groundChanged({ c.x + float(r.x0 - 1) * sp, c.z + float(r.z0 - 1) * sp }, { c.x + float(r.x1 + 1) * sp, c.z + float(r.z1 + 1) * sp });
    }
    reground(r);
    m_collisionDirty = true;
    m_sinceEdit = 0.0f;
    m_editFrames = 300;
}

bool ScriptTerrain::updateAfterEdit(const glm::vec3& camera) {
    if (m_editFrames <= 0) return false;
    --m_editFrames;
    const bool chunksDirty = m_chunks && std::any_of(m_chunks->chunks().begin(), m_chunks->chunks().end(),
                                                     [](const TerrainChunks::Chunk& c) { return c.dirty; });
    if (!m_collisionDirty && !chunksDirty) {
        m_editFrames = 0;
        return false;
    }
    m_noRegrow = true;
    update(1.0f / 60.0f, camera); // a frame's time: the collision's delay after the last stroke counts on
    m_noRegrow = false;
    return true;
}

void ScriptTerrain::rebuildCollision() {
    m_collisionDirty = false;
    m_dirtyFor = 0.0f;
#if KHY_ENABLE_JOLT
    if (!m_world || !m_terrain) return;
    if (m_body != kNoBody) m_world->remove(m_body);
    RigidWorld::BodyDesc d;
    d.shape = RigidWorld::Shape::HeightField;
    d.motion = RigidWorld::Motion::Static;
    d.heights = m_terrain->collisionHeights(); // holes: no collision there
    d.heightSamples = uint32_t(m_terrain->samples());
    d.heightSpacing = m_terrain->spacing();
    d.position = m_terrain->corner();
    d.friction = 0.8f;
    d.restitution = 0.05f;
    d.material = m_material;
    m_body = m_world->add(d);
    notMirrored(m_body);
#endif
}

// The ground isn't a box: FEMFX keeps its own (PhysicsModule's ground) and must not get a terrain tile's bounds as one
// (PhysicsBridgeModule mirrors the Jolt bodies near its pieces as boxes). G389: terrain had no Jolt body in a game with
// FEMFX; given one, its bounds box held the destruction demo's FEMFX walls up.
void ScriptTerrain::notMirrored(uint32_t body) {
#if KHY_ENABLE_JOLT
    if (body == kNoBody || !m_app) return;
    if (auto* bridge = m_app->getModule<PhysicsBridgeModule>()) bridge->ignore(body);
#else
    (void)body;
#endif
}

namespace {
// KHY_TERRAIN_LOOK=flat (vertex colours, no textures) or cheap (from above only, no detiling, no height blend), for
// timing weak GPUs (task 205); unset, the game's terrain.look stands.
enum class LookOverride { None, Flat, Cheap };
LookOverride lookOverride() {
    static const LookOverride o = [] {
        const char* v = dev::env("KHY_TERRAIN_LOOK");
        if (!v) return LookOverride::None;
        const std::string s(v);
        return s == "flat" ? LookOverride::Flat : s == "cheap" ? LookOverride::Cheap : LookOverride::None;
    }();
    return o;
}
} // namespace

void ScriptTerrain::applyLook() {
    if (!m_look) return;
    const bool cheap = lookOverride() == LookOverride::Cheap;
    m_look->heightBlend = cheap ? 0.0f : m_lookHeightBlend;
    m_look->triplanar = cheap ? false : m_lookTriplanar;
    m_look->detiling = cheap ? 0.0f : m_lookDetiling;
    m_look->virtualTexture = m_lookVirtual;
    m_look->texelsPerMetre = m_lookTexelsPerMetre;
    m_look->liveSteepness = m_lookLiveSteepness;
    m_look->bakesPerFrame = uint32_t(m_lookBakesPerFrame);
    m_look->virtualOptions = m_lookVirtualOptions;
}

void ScriptTerrain::update(float dt, const glm::vec3& camera) {
    KHY_PROFILE_SCOPE("Terrain.update");
    if (m_stream) {
        KHY_PROFILE_SCOPE("Terrain.stream");
        m_stream->setFocus("camera", camera);
        m_stream->update(dt, camera);
    }
    if (!m_terrain) return;
    {
        KHY_PROFILE_SCOPE("Terrain.regrow");
        if (!m_noRegrow) regrow(dt);
    }
    if (m_blades) {
        KHY_PROFILE_SCOPE("Terrain.blades");
        if (m_models) m_blades->setWind(m_models->wind()); // the same air as the swaying foliage
        m_blades->update(camera, dt);
    }
    if (m_collisionDirty) {
        m_sinceEdit += dt;
        m_dirtyFor += dt;
        if (m_sinceEdit >= collisionDelay || m_dirtyFor >= collisionDelay * 4.0f) {
            KHY_PROFILE_SCOPE("Terrain.collision");
            rebuildCollision();
        }
    }
    if (!m_app) return;
    if (textured && lookOverride() == LookOverride::Flat) textured = false;
    if (textured && !m_look) {
        KHY_PROFILE_SCOPE("Terrain.lookMake"); // its shaders and pipelines
        try {
            m_look = std::make_unique<TerrainLook>(*m_app);
        } catch (const std::exception& e) {
            // A game built without terrain.vert/.frag: the flat colours of before.
            log::get("terrain")->warn("textured terrain unavailable ({}); drawing flat colours", e.what());
            textured = false;
            m_look.reset();
        }
    }
    if (m_look && !m_look->resolve) {
        KHY_PROFILE_SCOPE("Terrain.lookLoad"); // its pictures read and sent to the GPU
        m_look->resolve = [this](const std::string& name) { return findFile(name); };
        applyLook();
    } else if (!textured && m_look) {
        m_look.reset();
    }
    if (m_look) {
        KHY_PROFILE_SCOPE("Terrain.look");
        m_look->sync(*m_terrain, dt);
    }
    static std::vector<Vertex> v;
    static std::vector<uint32_t> idx;
    const float skirt = std::max(0.5f, m_terrain->spacing() * 4.0f);
    // The first frame builds every chunk, so a new terrain never shows holes.
    const bool fresh = m_chunksBuilt == m_freshAt;
    std::vector<size_t> rebuilt;
    KHY_PROFILE_SCOPE("Terrain.chunks");
    for (size_t i : m_chunks->update(camera, fresh ? m_chunks->chunks().size() : chunkBuildsPerFrame)) {
        rebuilt.push_back(i);
        TerrainChunks::Chunk& c = m_chunks->chunks()[i];
        const int step = m_chunks->stepFor(c, camera);
        v.clear();
        idx.clear();
        m_terrain->buildMesh(c.x0, c.z0, m_chunks->cells(), m_chunks->cells(), step, skirt, v, idx);
        if (!m_meshes[i]) {
            m_meshes[i] = std::make_unique<DynamicMeshRenderer>(*m_app);
            meshMade(*m_meshes[i], i);
        }
        if (!idx.empty()) m_meshes[i]->upload(v, idx);
        m_meshIndices[i] = idx.size();
        // Its bounds, for culling (vertices are in world space; skirts included).
        glm::vec3 lo(1e30f), hi(-1e30f);
        for (const Vertex& vert : v) {
            lo = glm::min(lo, vert.position);
            hi = glm::max(hi, vert.position);
        }
        m_bounds[i] = {lo, hi};
        m_chunks->built(i, step);
        ++m_chunksBuilt;
    }
    settle(rebuilt);
}

void ScriptTerrain::settle(const std::vector<size_t>& rebuilt) {
    if (rebuilt.empty() || m_groups.empty() || !m_chunks || !m_terrain) return;
    KHY_PROFILE_SCOPE("Terrain.settle");
    std::vector<int> stepOf(m_chunks->chunks().size(), 0); // 0 = leave alone
    for (size_t i : rebuilt) {
        const TerrainChunks::Chunk& c = m_chunks->chunks()[i];
        stepOf[i] = m_terrain->meshStep(c.x0, c.z0, m_chunks->cells(), m_chunks->cells(), std::max(1, c.step));
    }
    for (ScatterGroup& g : m_groups) settle(g, stepOf, true);
}

std::vector<int> ScriptTerrain::drawnSteps() const {
    std::vector<int> stepOf;
    if (!m_chunks || !m_terrain) return stepOf;
    stepOf.assign(m_chunks->chunks().size(), 0);
    for (size_t i = 0; i < stepOf.size(); ++i) {
        const TerrainChunks::Chunk& c = m_chunks->chunks()[i];
        if (c.step > 0) stepOf[i] = m_terrain->meshStep(c.x0, c.z0, m_chunks->cells(), m_chunks->cells(), c.step);
    }
    return stepOf;
}

void ScriptTerrain::settle(ScatterGroup& g, const std::vector<int>& stepOf, bool move) {
    if (stepOf.empty() || !m_chunks || !m_terrain) return;
    const int cells = m_chunks->cells(), last = m_terrain->samples() - 1;
    const int perRow = (last + cells - 1) / cells;
    const float s = m_terrain->spacing();
    const glm::vec3 corner = m_terrain->corner();
    for (size_t k = 0; k < g.placed.size(); ++k) {
        Terrain::Placement& p = g.placed[k];
        const int sx = std::clamp(int(std::floor((p.position.x - corner.x) / s)), 0, last - 1);
        const int sz = std::clamp(int(std::floor((p.position.z - corner.z) / s)), 0, last - 1);
        const size_t chunk = toIndex((sz / cells) * perRow + sx / cells);
        if (chunk >= stepOf.size() || stepOf[chunk] == 0) continue;
        const TerrainChunks::Chunk& c = m_chunks->chunks()[chunk];
        // On the ground as drawn (coarser far away), not as sampled: no
        // flower floats over a hollow the distant mesh fills in.
        const float y = m_terrain->drawnHeightAt(p.position.x, p.position.z, c.x0, c.z0, stepOf[chunk]);
        if (std::fabs(y - p.position.y) < 1e-3f) continue;
        p.position.y = y;
        if (move && m_models && k < g.instances.size()) m_models->setTransform(g.instances[k], shown(g, k));
    }
}

GrassGround ScriptTerrain::bladesGround(float x, float z) const {
    GrassGround g;
    const Terrain* t = m_terrain.get();
    if (!t || !t->contains(x, z) || t->isHole(x, z)) return g;
    for (const glm::vec4& r : m_bladesKeepOut)
        if (x >= r.x && x <= r.z && z >= r.y && z <= r.w) return g; // under a floor, a road, a building
    g.height = t->heightAt(x, z);
    g.normal = t->normalAt(x, z);
    if (t->slopeAt(x, z) > m_bladesMaxSlope) return g;
    // The layer's share as drawn, between the four samples round (x, z).
    const float sp = t->spacing();
    const float fx = (x - t->corner().x) / sp, fz = (z - t->corner().z) / sp;
    const int x0 = int(std::floor(fx)), z0 = int(std::floor(fz));
    const float ax = fx - float(x0), az = fz - float(z0);
    auto w = [&](int sx, int sz) { return t->shownWeights(sx, sz)[size_t(m_bladesLayer)]; };
    float cover = (w(x0, z0) * (1.0f - ax) + w(x0 + 1, z0) * ax) * (1.0f - az) + (w(x0, z0 + 1) * (1.0f - ax) + w(x0 + 1, z0 + 1) * ax) * az;
    if (t->anyWet()) cover *= std::clamp(1.0f - t->wetAt(x, z) / std::max(m_bladesMaxWet, 1e-3f), 0.0f, 1.0f);
    g.cover = std::clamp((cover - 0.15f) / 0.7f, 0.0f, 1.0f); // a thin wash of paint grows nothing; most of it grows all
    return g;
}

void ScriptTerrain::render(const RenderContext& ctx) {
    // G401: the camera draws 100 m by default, so ground past that is cut off (biomes: rocks floated over a ridge whose far side was
    // clipped, trunks vanished behind it). Say so once when the land is wider than that.
    if (!m_rangeWarned && m_terrain && m_app && m_app->camera().farPlane <= 100.0f && m_terrain->size() > 150.0f) {
        m_rangeWarned = true;
        log::get("terrain")->warn("the land is {:.0f} m across but the camera draws only {:.0f} m: ground and things past that are cut off; camera.range(metres) in Lua, Camera::farPlane in C++",
                                  m_terrain->size(), m_app->camera().farPlane);
    }
    // Only the chunks the camera can see.
    const Frustum f = Frustum::fromViewProj(ctx.proj * ctx.view);
    m_drawnLastFrame = 0;
    for (const auto& [name, tile] : m_tiles)
        for (size_t i = 0; i < tile.meshes.size(); ++i)
            if (tile.meshes[i] && tile.indexCounts[i] && f.intersectsAabb(tile.bounds[i].first, tile.bounds[i].second)) {
                tile.meshes[i]->draw(ctx, glm::mat4(1.0f), 0.0f, 0.9f);
                ++m_drawnLastFrame;
            }
    for (size_t i = 0; i < m_meshes.size(); ++i)
        if (m_meshes[i] && m_meshIndices[i] && f.intersectsAabb(m_bounds[i].first, m_bounds[i].second)) {
            if (m_look && m_look->ready()) m_look->draw(ctx, *m_meshes[i], *m_terrain);
            else m_meshes[i]->draw(ctx, glm::mat4(1.0f), 0.0f, 0.9f);
            ++m_drawnLastFrame;
        }
    if (m_blades && !m_hidden) { // the land's eye off: its grass goes with it, or it floats where the ground was (G917)
        const int zone = m_app->beginSceneSplitNamed("scene Scripts: grass blades");
        m_blades->render(ctx);
        m_app->endSceneSplit(zone);
    }
}

void ScriptTerrain::renderShadow(const ShadowRenderContext& ctx) {
    const Frustum f = Frustum::fromViewProj(ctx.lightViewProj);
    for (const auto& [name, tile] : m_tiles)
        for (size_t i = 0; i < tile.meshes.size(); ++i)
            if (tile.meshes[i] && tile.indexCounts[i] && f.intersectsAabb(tile.bounds[i].first, tile.bounds[i].second)) tile.meshes[i]->drawShadow(ctx, glm::mat4(1.0f));
    for (size_t i = 0; i < m_meshes.size(); ++i)
        if (m_meshes[i] && m_meshIndices[i] && f.intersectsAabb(m_bounds[i].first, m_bounds[i].second)) m_meshes[i]->drawShadow(ctx, glm::mat4(1.0f));
}

namespace {

// A tuft of grass (terrain.grass, ENG-F79): `blades` thin tapered blades
// around a point, leaning out a little, each two-sided, `height` metres
// tall. Normals point up so a field lights like the ground it grows on.
ModelData makeGrassTuft(float height, const glm::vec3& color, int blades) {
    ModelData d;
    ModelMaterial mat;
    mat.name = "grass";
    mat.baseColor = color;
    mat.roughness = 0.9f;
    d.materials.push_back(mat);
    ModelMesh mesh;
    mesh.name = "grass tuft";
    uint32_t seed = 0x9E3779B9u;
    auto rnd = [&seed] {
        seed = seed * 1664525u + 1013904223u;
        return float(seed >> 8) / float(1u << 24);
    };
    for (int b = 0; b < blades; ++b) {
        const float a = (float(b) + 0.3f * rnd()) / float(blades) * 6.2831853f;
        const glm::vec2 out(std::cos(a), std::sin(a));
        const glm::vec2 side(-out.y, out.x);
        const float h = height * (0.7f + 0.3f * rnd());
        const float w = 0.025f + 0.015f * rnd();
        const float lean = 0.15f + 0.2f * rnd();
        const glm::vec2 root = out * 0.04f * rnd();
        // Root left, root right, middle left, middle right, tip.
        const glm::vec3 p[5] = {
            { root.x - side.x * w, 0.0f, root.y - side.y * w },
            { root.x + side.x * w, 0.0f, root.y + side.y * w },
            { root.x - side.x * w * 0.6f + out.x * lean * h * 0.4f, h * 0.55f, root.y - side.y * w * 0.6f + out.y * lean * h * 0.4f },
            { root.x + side.x * w * 0.6f + out.x * lean * h * 0.4f, h * 0.55f, root.y + side.y * w * 0.6f + out.y * lean * h * 0.4f },
            { root.x + out.x * lean * h, h, root.y + out.y * lean * h },
        };
        for (int face = 0; face < 2; ++face) {
            const uint32_t base = uint32_t(mesh.vertices.size());
            for (int k = 0; k < 5; ++k) {
                ModelVertex v;
                v.position = p[k];
                v.normal = glm::vec3(0.0f, 1.0f, 0.0f);
                v.uv = glm::vec2(k % 2 ? 1.0f : 0.0f, p[k].y / height);
                mesh.vertices.push_back(v);
            }
            const uint32_t tris[9] = { 0, 1, 2, 1, 3, 2, 2, 3, 4 };
            for (int k = 0; k < 9; k += 3) {
                if (face == 0) mesh.indices.insert(mesh.indices.end(), { base + tris[k], base + tris[k + 1], base + tris[k + 2] });
                else mesh.indices.insert(mesh.indices.end(), { base + tris[k], base + tris[k + 2], base + tris[k + 1] }); // the back
            }
        }
    }
    d.meshes.push_back(std::move(mesh));
    d.boundsMin = glm::vec3(-height * 0.5f, 0.0f, -height * 0.5f);
    d.boundsMax = glm::vec3(height * 0.5f, height, height * 0.5f);
    return d;
}

} // namespace

int ScriptTerrain::scatterLua(lua_State* L, Terrain& t, uint32_t model, const ModelData* data, float defaultSway, float tintSpread) {
    if (m_models) m_models->freezeRest(model); // a tree whose file came with a rig: scattered copies are never posed (G486); `data` is the same object
    Terrain::ScatterRule rule;
    rule.density = std::clamp(ScriptVM::fieldNumber(L, 1, "density", 1.0f), 0.0f, 10000.0f);
    lua_getfield(L, 1, "layer");
    if (!lua_isnil(L, -1)) rule.layer = layerArg(L, lua_gettop(L), t, "terrain.scatter");
    lua_pop(L, 1);
    rule.minWeight = std::clamp(ScriptVM::fieldNumber(L, 1, "minWeight", 0.5f), 0.01f, 1.0f);
    rule.maxSlope = ScriptVM::fieldNumber(L, 1, "maxSlope", 30.0f);
    rule.minHeight = ScriptVM::fieldNumber(L, 1, "minHeight", -1e30f);
    rule.maxHeight = ScriptVM::fieldNumber(L, 1, "maxHeight", 1e30f);
    lua_getfield(L, 1, "scale");
    if (lua_istable(L, -1)) {
        lua_rawgeti(L, -1, 1);
        lua_rawgeti(L, -2, 2);
        rule.minScale = float(luaL_optnumber(L, -2, 0.8));
        rule.maxScale = float(luaL_optnumber(L, -1, static_cast<lua_Number>(rule.minScale)));
        lua_pop(L, 2);
    } else if (lua_isnumber(L, -1)) {
        rule.minScale = rule.maxScale = float(lua_tonumber(L, -1));
    }
    lua_pop(L, 1);
    rule.minScale = std::clamp(rule.minScale, 0.01f, 100.0f);
    rule.maxScale = std::clamp(rule.maxScale, rule.minScale, 100.0f);
    rule.alignToSlope = ScriptVM::fieldBool(L, 1, "align", false);
    // water = true: also in rivers, lakes and on their wet banks (reeds, water lilies);
    // maxWet = 0..1 for in between. Default: on dry ground only.
    rule.maxWet = ScriptVM::fieldBool(L, 1, "water", false) ? 1.0f : std::clamp(ScriptVM::fieldNumber(L, 1, "maxWet", 0.05f), 0.0f, 1.0f);
    rule.seed = uint32_t(ScriptVM::fieldNumber(L, 1, "seed", float(m_nextGroup)));
    // clump = metres: patches (Voronoi cells) that share a facing and a size; clumpPull and clumpLook 0..1 (Terrain.h).
    rule.clump = std::clamp(ScriptVM::fieldNumber(L, 1, "clump", 0.0f), 0.0f, 1000.0f);
    rule.clumpPull = std::clamp(ScriptVM::fieldNumber(L, 1, "clumpPull", 0.5f), 0.0f, 1.0f);
    rule.clumpLook = std::clamp(ScriptVM::fieldNumber(L, 1, "clumpLook", 0.5f), 0.0f, 1.0f);
    rule.spacing = std::clamp(ScriptVM::fieldNumber(L, 1, "spacing", 0.0f), 0.0f, 1000.0f); // metres between things of this rule
    const float radius = ScriptVM::fieldNumber(L, 1, "radius", 0.0f);
    if (radius > 0.0f) {
        const glm::vec3 at = ScriptVM::fieldVec3(L, 1, "pos", glm::vec3(0.0f));
        rule.centre = {at.x, at.z};
        rule.radius = radius;
    }
    // clear = { {pos = Vec, radius = r}, ... }: left empty
    lua_getfield(L, 1, "clear");
    if (lua_istable(L, -1)) {
        const int list = lua_gettop(L);
        for (lua_Integer i = 1; i <= 256; ++i) {
            lua_rawgeti(L, list, i);
            if (!lua_istable(L, -1)) {
                lua_pop(L, 1);
                break;
            }
            const glm::vec3 at = ScriptVM::fieldVec3(L, lua_gettop(L), "pos", glm::vec3(0.0f));
            rule.keepClear.push_back({at.x, at.z, std::max(0.0f, ScriptVM::fieldNumber(L, lua_gettop(L), "radius", 5.0f))});
            lua_pop(L, 1);
        }
    }
    lua_pop(L, 1);
    const size_t room = maxScattered > scatteredCount() ? maxScattered - scatteredCount() : 0;
    rule.maxCount = std::min(room, size_t(std::max(0.0f, ScriptVM::fieldNumber(L, 1, "max", 5000.0f))));
    ScatterGroup g;
    g.id = m_nextGroup++;
    g.align = rule.alignToSlope;
    g.maxWet = rule.maxWet;
    const float solid = ScriptVM::fieldNumber(L, 1, "solid", 0.0f);
    if (solid > 0.0f) {
        g.solidRadius = solid;
        g.solidHalfHeight = std::max(solid, (data->boundsMax.y - std::min(0.0f, data->boundsMin.y)) * 0.5f);
    }
    g.placed = t.scatter(rule);
    if (&t == m_terrain.get()) settle(g, drawnSteps(), false); // on chunks already drawn coarser: their ground
    const float sway = std::clamp(ScriptVM::fieldNumber(L, 1, "sway", defaultSway), 0.0f, 4.0f);
    uint32_t shade = rule.seed * 2654435761u + 1u;
    for (const Terrain::Placement& p : g.placed) {
        const uint32_t inst = m_models->spawn(model, p.transform());
        g.instances.push_back(inst);
        if (sway > 0.0f) m_models->setSway(inst, sway);
        if (tintSpread > 0.0f) { // each tuft a slightly different green
            shade = shade * 1664525u + 1013904223u;
            const float k = 1.0f - tintSpread + 2.0f * tintSpread * float(shade >> 8) / float(1u << 24);
            m_models->setTint(inst, glm::vec3(k));
        }
        addBody(g, p);
    }
    lua_pushinteger(L, g.id);
    lua_pushinteger(L, lua_Integer(g.placed.size()));
    m_groups.push_back(std::move(g));
    return 2;
    }

void ScriptTerrain::bind(ScriptVM& vm) {
    // The terrain, or a clear error (made by another script is fine to read).
    auto need = [this](lua_State* L, const char* what) -> Terrain& {
    if (!m_terrain) khy::luaError(L, "%s: there is no terrain (make one with terrain.create)", what);
    return *m_terrain;
    };
    auto mine = [this, &vm, need](lua_State* L, const char* what) -> Terrain& {
    Terrain& t = need(L, what);
    if (m_owner != vm.currentSource()) khy::luaError(L, "%s: the terrain belongs to %s", what, m_owner.c_str());
    return t;
    };
    auto xz = [](lua_State* L, int idx) -> glm::vec2 {
    if (lua_type(L, idx) == LUA_TNUMBER) return {float(luaL_checknumber(L, idx)), float(luaL_checknumber(L, idx + 1))};
    const glm::vec3 p = ScriptVM::toVec3(L, idx);
    return {p.x, p.z};
    };

    // terrain.create{size, resolution, pos, height, seed, feature, octaves,
    // roughness, ridged, image, flat, rock, rockSlope, layers} -> true, or nil + why
    vm.registerFunction("terrain", "create", [this, &vm](lua_State* L) {
    luaL_checktype(L, 1, LUA_TTABLE);
    const std::string src = vm.currentSourceCopy(); // it changes when Lua calls back
    if (m_terrain && m_owner != src) return luaL_error(L, "terrain.create: %s already made the terrain", m_owner.c_str());
    if (m_stream) return luaL_error(L, "terrain.create: the terrain is streamed (terrain.stream); terrain.streamStop() first");
    // Each generator setting: the script's value, or the editor's change to it (settingsOverride), kept in made (madeWith).
    std::map<std::string, std::vector<float>> made, given; // (given: the script's own numbers, the editor's reset arrows)
    auto changed = [this](const char* key, size_t count) -> const std::vector<float>* {
        if (!settingsOverride) return nullptr;
        const auto it = settingsOverride->find(key);
        return it != settingsOverride->end() && it->second.size() == count ? &it->second : nullptr;
    };
    auto num = [&](const char* key, float fallback) {
        float v = ScriptVM::fieldNumber(L, 1, key, fallback);
        given[key] = { v };
        if (const std::vector<float>* c = changed(key, 1)) v = (*c)[0];
        made[key] = { v };
        return v;
    };
    auto flag = [&](const char* key, bool fallback) {
        bool v = ScriptVM::fieldBool(L, 1, key, fallback);
        given[key] = { v ? 1.0f : 0.0f };
        if (const std::vector<float>* c = changed(key, 1)) v = (*c)[0] != 0.0f;
        made[key] = { v ? 1.0f : 0.0f };
        return v;
    };
    auto place = [&](const char* key, const glm::vec3& fallback) {
        glm::vec3 v = ScriptVM::fieldVec3(L, 1, key, fallback);
        given[key] = { v.x, v.y, v.z };
        if (const std::vector<float>* c = changed(key, 3)) v = glm::vec3((*c)[0], (*c)[1], (*c)[2]);
        made[key] = { v.x, v.y, v.z };
        return v;
    };
    const float size = std::clamp(num("size", 256.0f), 4.0f, 16384.0f);
    const int samples = std::clamp(int(num("resolution", 257.0f)), Terrain::kMinSamples, std::min(maxSamples, Terrain::kMaxSamples));
    auto t = std::make_unique<Terrain>(size, samples, place("pos", glm::vec3(0.0f)));
    const float height = std::max(0.0f, num("height", 20.0f));
    // The hills' settings are read (and kept in made) even for a flat land, so the editor can turn the hills on.
    const bool flat = flag("flat", false);
    Terrain::Noise n;
    n.seed = uint32_t(num("seed", 1.0f));
    n.height = height;
    n.feature = num("feature", 0.0f);
    n.octaves = int(num("octaves", 5.0f));
    n.roughness = num("roughness", 0.5f);
    n.ridged = flag("ridged", false);
    n.island = std::clamp(num("island", 0.0f), 0.0f, 1.0f);
    n.plain = std::clamp(num("plain", 0.0f), 0.0f, 0.9f);
    n.plainHeight = std::max(0.0f, num("plainHeight", 0.0f));
    n.rim = std::clamp(num("rim", 0.0f), 0.0f, 0.9f);
    const std::string image = ScriptVM::fieldString(L, 1, "image", "");
    const std::string saved = ScriptVM::fieldString(L, 1, "saved", "");
    if (!saved.empty()) {
        // A terrain kept with terrain.save (ENG-F75): the game's folders first, then terrain/.
        if (saved.find_first_of("/\\:.") != std::string::npos || saved.size() > 64)
            return luaL_error(L, "terrain.create: saved = a plain name from terrain.save, got '%s'", saved.c_str());
        std::vector<std::filesystem::path> where;
        where.reserve(searchDirs.size());
        for (const std::filesystem::path& dir : searchDirs) where.push_back(dir / "terrain" / (saved + ".kkterrain"));
        where.push_back(std::filesystem::path("terrain") / (saved + ".kkterrain"));
        std::string err = "no saved terrain '" + saved + "'";
        std::unique_ptr<Terrain> loaded;
        std::error_code ec;
        for (const std::filesystem::path& file : where) {
            if (!std::filesystem::is_regular_file(file, ec)) continue;
            loaded = Terrain::load(file, &err);
            if (loaded) break;
        }
        if (!loaded) {
            lua_pushnil(L);
            lua_pushstring(L, err.c_str());
            return 2;
        }
        t = std::move(loaded);
    } else if (!image.empty()) {
        if (!safeRelative(image)) return luaL_error(L, "terrain.create: image '%s' must be a relative path inside the game's folder", image.c_str());
        std::filesystem::path found;
        std::error_code ec;
        for (const std::filesystem::path& dir : searchDirs)
            if (std::filesystem::is_regular_file(dir / image, ec)) {
                found = dir / image;
                break;
            }
        std::string err = "'" + image + "' not found";
        if (found.empty() || !t->loadImage(found, height, &err)) {
            lua_pushnil(L);
            lua_pushstring(L, err.c_str());
            return 2;
        }
    } else if (!flat) {
        t->generate(n);
    }
    // The editor's brush work from last time (saveEdits) goes on top when it is the same land, unless the script asks for
    // its own land only (edits = false: a game's "before" run, G960: a saved cut showed as a grey patch there).
    m_editsLoaded = false;
    Terrain::Patch unstroked;
    const bool wantsEdits = ScriptVM::fieldBool(L, 1, "edits", true);
    if (wantsEdits && m_remaking && m_remaking->fits(*t)) {
        // The editor makes the land again (remake()): its strokes as a difference, on these hills. Else the file would put
        // the old hills back over the new ones.
        if (m_remaking->atCreate) {
            unstroked = wholeLand(*t);
            t->putDifference(m_remaking->from, m_remaking->to);
            m_editsLoaded = true;
        } // else once the script is done, as they were made on top of what it does
    } else if (wantsEdits) {
        std::error_code ec;
        const std::filesystem::path edits = editsFile();
        if (std::filesystem::is_regular_file(edits, ec)) {
            std::string err;
            if (auto e = Terrain::load(edits, &err); e && e->samples() == t->samples() && e->size() == t->size() && e->corner() == t->corner()) {
                if (dev::kEnabled) unstroked = wholeLand(*t); // for remake(); a shipped game has no editor
                t->putPatch(wholeLand(*e));
                m_editsLoaded = true; // terrain.info().edited: scripts leave the saved brush work alone
            }
        }
    }
    // A land from a picture has no hills to set, a saved one not even its size: the editor shows only what counts.
    if (!saved.empty() || !image.empty())
        for (const char* key : { "flat", "seed", "feature", "octaves", "roughness", "ridged", "island", "plain", "plainHeight", "rim" }) made.erase(key);
    if (!saved.empty())
        for (const char* key : { "pos", "size", "resolution", "height" }) made.erase(key);
    t->autoRock = flag("rock", t->autoRock);
    t->rockSlope = std::clamp(num("rockSlope", t->rockSlope), 5.0f, 89.0f);
    // What it is made of for sound (audio.materials(): footsteps and impacts on it; task 122).
    m_material = uint32_t(std::max(0.0f, ScriptVM::fieldNumber(L, 1, "material", 0.0f)));
    lua_getfield(L, 1, "layers");
    if (lua_istable(L, -1)) {
        for (int i = 0; i < Terrain::kLayers; ++i) {
            lua_rawgeti(L, -1, i + 1);
            if (lua_istable(L, -1)) {
                readLayer(L, lua_gettop(L), t->layers[size_t(i)], "terrain.create");
            }
            lua_pop(L, 1);
        }
    }
    lua_pop(L, 1);
    clear();
    m_terrain = std::move(t);
    m_unstroked = std::move(unstroked);
    ++m_made;
    m_owner = src;
    m_madeWith = std::move(made);
    m_given = std::move(given);
    m_from = ScriptVM::fieldString(L, 1, "from", "");
    // Chunks of 32 cells, bigger on big terrains so there are never more than 16 x 16 to draw.
    const int cells = std::max(32, (m_terrain->samples() - 1 + 15) / 16);
    m_chunks = std::make_unique<TerrainChunks>(*m_terrain, cells, std::max(30.0f, m_terrain->spacing() * 48.0f));
    m_meshes.resize(m_chunks->chunks().size());
    m_meshIndices.assign(m_chunks->chunks().size(), 0);
    m_bounds.assign(m_chunks->chunks().size(), {glm::vec3(0.0f), glm::vec3(0.0f)});
    m_freshAt = m_chunksBuilt;
    rebuildCollision(); // at once: things placed next line land on it
    lua_pushboolean(L, 1);
    return 1;
    });
    // terrain.save(name) -> path (terrain/<name>.kkterrain): its heights and paint, to load with terrain.create{saved = name}
    vm.registerFunction("terrain", "save", [this](lua_State* L) {
        const std::string name = luaL_checkstring(L, 1);
        if (name.empty() || name.size() > 64 || name.find_first_of("/\\:.") != std::string::npos)
            return luaL_error(L, "terrain.save: a plain name please (letters, digits, - and _), got '%s'", name.c_str());
        if (!m_terrain) {
            lua_pushnil(L);
            lua_pushstring(L, "there is no terrain (terrain.create first)");
            return 2;
        }
        std::error_code ec;
        std::filesystem::create_directories("terrain", ec);
        const std::string path = "terrain/" + name + ".kkterrain";
        std::string err;
        if (!m_terrain->save(path, &err)) {
            lua_pushnil(L);
            lua_pushstring(L, err.c_str());
            return 2;
        }
        lua_pushstring(L, path.c_str());
        return 1;
    });
    // terrain.stream{tile, resolution, base, seed, height, feature, octaves, roughness, ridged, files, x = {a, b},
    // z = {a, b}, loadRadius, unloadRadius, requiredRadius} -> true, or false + why (ENG-F78, docs/TERRAIN.md
    // "Streaming"): a world of terrain tiles that load around the camera on worker threads.
    vm.registerFunction("terrain", "stream", [this, &vm](lua_State* L) {
    luaL_checktype(L, 1, LUA_TTABLE);
    auto fail = [L](const std::string& why) {
        lua_pushboolean(L, 0);
        lua_pushstring(L, why.c_str());
        return 2;
    };
    const std::string src = vm.currentSourceCopy(); // it changes when Lua calls back
    if (m_stream && m_streamOwner != src) return fail("the streamed terrain belongs to " + m_streamOwner);
    if (m_terrain) return fail("there is a terrain made with terrain.create already (one or the other)");
    TerrainStreamConfig c;
    c.tileSize = float(ScriptVM::fieldNumber(L, 1, "tile", c.tileSize));
    c.samples = int(ScriptVM::fieldNumber(L, 1, "resolution", float(c.samples)));
    c.baseHeight = float(ScriptVM::fieldNumber(L, 1, "base", c.baseHeight));
    c.noise.seed = uint32_t(ScriptVM::fieldNumber(L, 1, "seed", float(c.noise.seed)));
    c.noise.height = float(ScriptVM::fieldNumber(L, 1, "height", c.noise.height));
    c.noise.feature = float(ScriptVM::fieldNumber(L, 1, "feature", 256.0f));
    c.noise.octaves = int(ScriptVM::fieldNumber(L, 1, "octaves", float(c.noise.octaves)));
    c.noise.roughness = float(ScriptVM::fieldNumber(L, 1, "roughness", c.noise.roughness));
    lua_getfield(L, 1, "ridged");
    c.noise.ridged = lua_toboolean(L, -1);
    lua_pop(L, 1);
    c.stream.loadRadius = float(ScriptVM::fieldNumber(L, 1, "loadRadius", c.stream.loadRadius));
    c.stream.unloadRadius = std::max(c.stream.loadRadius, float(ScriptVM::fieldNumber(L, 1, "unloadRadius", c.stream.loadRadius * 1.25f)));
    c.stream.requiredRadius = float(ScriptVM::fieldNumber(L, 1, "requiredRadius", c.stream.requiredRadius));
    if (!(c.tileSize >= 8.0f && c.tileSize <= 8192.0f)) return fail("tile is the metres per side of a tile, 8 to 8192");
    if (c.samples < Terrain::kMinSamples || c.samples > maxSamples) return fail("resolution is " + std::to_string(Terrain::kMinSamples) + " to " + std::to_string(maxSamples));
    if (!(c.stream.loadRadius > 0.0f) || !std::isfinite(c.stream.unloadRadius)) return fail("loadRadius is metres above 0");
    for (const char* axis : { "x", "z" }) {
        lua_getfield(L, 1, axis);
        if (lua_istable(L, -1)) {
            lua_rawgeti(L, -1, 1);
            lua_rawgeti(L, -2, 2);
            const int a = int(luaL_optinteger(L, -2, 0)), b = int(luaL_optinteger(L, -1, 0));
            lua_pop(L, 2);
            (axis[0] == 'x' ? c.x0 : c.z0) = std::min(a, b);
            (axis[0] == 'x' ? c.x1 : c.z1) = std::max(a, b);
        }
        lua_pop(L, 1);
    }
    if (int64_t(c.x1 - c.x0 + 1) * int64_t(c.z1 - c.z0 + 1) > int64_t(maxStreamTiles)) return fail("too many tiles (" + std::to_string(maxStreamTiles) + " at most)");
    lua_getfield(L, 1, "files");
    if (lua_isstring(L, -1)) {
        const std::string files = lua_tostring(L, -1);
        lua_pop(L, 1);
        if (!safeRelative(files)) return fail("files must be a relative path in the game's folder");
        c.files = searchDirs.empty() ? std::filesystem::path(files) : searchDirs.front() / files;
    } else {
        lua_pop(L, 1);
    }
    // Fixed frame times (replays, bot duels): tiles land on the same frame every run.
    if (const char* f = dev::env("KHY_FIXED_DT"); f && *f) c.deterministic = true;
    stopStream();
    m_stream = std::make_unique<TerrainStream>(c, m_sink.get());
    m_streamOwner = src;
    lua_pushboolean(L, 1);
    return 1;
    });
    // terrain.streamInfo() -> {loaded, loading, progress, ready, tiles = {names}} or nil when not streaming
    vm.registerFunction("terrain", "streamInfo", [this](lua_State* L) {
    if (!m_stream) {
        lua_pushnil(L);
        return 1;
    }
    lua_newtable(L);
    lua_pushinteger(L, lua_Integer(m_stream->tilesLoaded()));
    lua_setfield(L, -2, "loaded");
    lua_pushinteger(L, lua_Integer(m_stream->tilesLoading()));
    lua_setfield(L, -2, "loading");
    lua_pushnumber(L, static_cast<lua_Number>(m_stream->progress()));
    lua_setfield(L, -2, "progress");
    lua_pushboolean(L, m_stream->ready());
    lua_setfield(L, -2, "ready");
    lua_newtable(L);
    int k = 1;
    for (const std::string& n : m_stream->loaded()) {
        lua_pushstring(L, n.c_str());
        lua_rawseti(L, -2, k++);
    }
    lua_setfield(L, -2, "tiles");
    return 1;
    });
    vm.registerFunction("terrain", "streamStop", [this, &vm](lua_State*) {
    if (m_stream && m_streamOwner == vm.currentSource()) stopStream();
    return 0;
    });
    vm.registerFunction("terrain", "exists", [this](lua_State* L) {
    lua_pushboolean(L, m_terrain != nullptr);
    return 1;
    });
    // terrain.info() -> {size, resolution, spacing, corner, centre, owner, holes, edited}
    vm.registerFunction("terrain", "info", [this, need](lua_State* L) {
    const Terrain& t = need(L, "terrain.info");
    lua_newtable(L);
    lua_pushnumber(L, static_cast<lua_Number>(t.size()));
    lua_setfield(L, -2, "size");
    lua_pushinteger(L, t.samples());
    lua_setfield(L, -2, "resolution");
    lua_pushnumber(L, static_cast<lua_Number>(t.spacing()));
    lua_setfield(L, -2, "spacing");
    ScriptVM::pushVec3(L, t.corner());
    lua_setfield(L, -2, "corner");
    ScriptVM::pushVec3(L, t.centre());
    lua_setfield(L, -2, "centre");
    lua_pushstring(L, m_owner.c_str());
    lua_setfield(L, -2, "owner");
    lua_pushstring(L, m_from.c_str()); // terrain.create's from = "data/land.json#/town1": where the game keeps its settings
    lua_setfield(L, -2, "from");
    lua_pushinteger(L, lua_Integer(t.holeCount()));
    lua_setfield(L, -2, "holes");
    // The editor's saved brush work (terrain_editor.kkterrain) was put on this land when it was made: a script that
    // paints, flattens or cuts the land on every run should not do it again over what was edited by hand.
    lua_pushboolean(L, m_editsLoaded ? 1 : 0);
    lua_setfield(L, -2, "edited");
    return 1;
    });
    // terrain.height(x, z) or (pos) -> y, on (false past the edge: the edge's height)
    vm.registerFunction("terrain", "height", [this, need, xz](lua_State* L) {
    const glm::vec2 p = xz(L, 1);
    if (!m_terrain && m_stream) { // streamed: the loaded tile there, or nil when none is in yet
        float h = 0.0f;
        if (!m_stream->heightAt(p.x, p.y, h)) {
            lua_pushnil(L);
            lua_pushboolean(L, 0);
            return 2;
        }
        lua_pushnumber(L, static_cast<lua_Number>(h));
        lua_pushboolean(L, 1);
        return 2;
    }
    const Terrain& t = need(L, "terrain.height");
    lua_pushnumber(L, static_cast<lua_Number>(t.heightAt(p.x, p.y)));
    lua_pushboolean(L, t.contains(p.x, p.y));
    return 2;
    });
    vm.registerFunction("terrain", "normal", [this, need, xz](lua_State* L) {
    const glm::vec2 p = xz(L, 1);
    glm::vec3 n(0.0f, 1.0f, 0.0f);
    if (!m_terrain && m_stream) {
        if (!m_stream->normalAt(p.x, p.y, n)) lua_pushnil(L);
        else ScriptVM::pushVec3(L, n);
        return 1;
    }
    ScriptVM::pushVec3(L, need(L, "terrain.normal").normalAt(p.x, p.y));
    return 1;
    });
    vm.registerFunction("terrain", "slope", [need, xz](lua_State* L) {
    const glm::vec2 p = xz(L, 1);
    lua_pushnumber(L, static_cast<lua_Number>(need(L, "terrain.slope").slopeAt(p.x, p.y)));
    return 1;
    });
    // terrain.ground(pos) -> pos with y on the ground (for placing things)
    vm.registerFunction("terrain", "ground", [this, need](lua_State* L) {
    glm::vec3 p = ScriptVM::toVec3(L, 1);
    if (!m_terrain && m_stream) { // streamed: unchanged where no tile is in yet
        m_stream->heightAt(p.x, p.z, p.y);
        ScriptVM::pushVec3(L, p);
        return 1;
    }
    p.y = need(L, "terrain.ground").heightAt(p.x, p.z);
    ScriptVM::pushVec3(L, p);
    return 1;
    });
    auto radiusArg = [](lua_State* L, int idx, const char* what) {
    const float r = float(luaL_checknumber(L, idx));
    if (!(r > 0.0f) || r > 10000.0f) khy::luaError(L, "%s: the radius must be above 0 (metres)", what);
    return r;
    };
    // terrain.erode{droplets, seed, ...} (ENG-F77): rain wearing the land
    vm.registerFunction("terrain", "erode", [this, mine](lua_State* L) {
    Terrain& t = mine(L, "terrain.erode");
    Terrain::Erosion e;
    if (lua_istable(L, 1)) {
        e.droplets = std::clamp(int(ScriptVM::fieldNumber(L, 1, "droplets", float(e.droplets))), 0, 2000000);
        e.seed = uint32_t(ScriptVM::fieldNumber(L, 1, "seed", float(e.seed)));
        e.lifetime = std::clamp(int(ScriptVM::fieldNumber(L, 1, "lifetime", float(e.lifetime))), 1, 200);
        e.inertia = ScriptVM::fieldNumber(L, 1, "inertia", e.inertia);
        e.capacity = std::clamp(ScriptVM::fieldNumber(L, 1, "capacity", e.capacity), 0.0f, 50.0f);
        e.erosion = ScriptVM::fieldNumber(L, 1, "erosion", e.erosion);
        e.deposition = ScriptVM::fieldNumber(L, 1, "deposition", e.deposition);
        e.evaporation = ScriptVM::fieldNumber(L, 1, "evaporation", e.evaporation);
        e.radius = std::clamp(int(ScriptVM::fieldNumber(L, 1, "radius", float(e.radius))), 1, 8);
    }
    if (m_app) e.progress = [app = m_app](float done) { app->reportLoading(done, "Wearing the land down (erosion)"); };
    touched(t.erode(e));
    return 0;
    });
    // terrain.river{source = pos, width, depth, layer} -> the river's points (its water line), down to the edge or a lake
    vm.registerFunction("terrain", "river", [this, mine](lua_State* L) {
    Terrain& t = mine(L, "terrain.river");
    luaL_checktype(L, 1, LUA_TTABLE);
    Terrain::River r;
    r.source = ScriptVM::fieldVec3(L, 1, "source", r.source);
    r.width = std::clamp(ScriptVM::fieldNumber(L, 1, "width", r.width), 0.5f, 200.0f);
    r.depth = std::clamp(ScriptVM::fieldNumber(L, 1, "depth", r.depth), 0.05f, 50.0f);
    lua_getfield(L, 1, "layer");
    if (lua_isboolean(L, -1) && !lua_toboolean(L, -1)) r.layer = -1; // layer = false: don't paint
    else if (!lua_isnil(L, -1)) r.layer = layerArg(L, lua_gettop(L), t, "terrain.river");
    lua_pop(L, 1);
    r.maxLength = std::clamp(ScriptVM::fieldNumber(L, 1, "length", r.maxLength), 1.0f, 100000.0f);
    Terrain::Rect changed;
    const std::vector<glm::vec3> path = t.carveRiver(r, &changed);
    touched(changed);
    lua_createtable(L, int(path.size()), 0);
    for (size_t i = 0; i < path.size(); ++i) {
        ScriptVM::pushVec3(L, path[i]);
        lua_rawseti(L, -2, static_cast<lua_Integer>(i) + 1);
    }
    return 1;
    });
    // terrain.biomes{seed, scale, blend, {layer=, height={lo, hi}, slope={lo, hi}, moisture={lo, hi}}, ...} (ENG-F83)
    vm.registerFunction("terrain", "biomes", [this, mine](lua_State* L) {
    Terrain& t = mine(L, "terrain.biomes");
    luaL_checktype(L, 1, LUA_TTABLE);
    Terrain::Biomes b;
    b.seed = uint32_t(ScriptVM::fieldNumber(L, 1, "seed", float(b.seed)));
    b.moistureScale = std::max(0.0f, ScriptVM::fieldNumber(L, 1, "scale", b.moistureScale));
    b.blend = ScriptVM::fieldNumber(L, 1, "blend", b.blend);
    auto range = [&](int rule, const char* key, float& lo, float& hi) {
        lua_getfield(L, rule, key);
        if (lua_istable(L, -1)) {
            lua_rawgeti(L, -1, 1);
            if (lua_isnumber(L, -1)) lo = float(lua_tonumber(L, -1));
            lua_pop(L, 1);
            lua_rawgeti(L, -1, 2);
            if (lua_isnumber(L, -1)) hi = float(lua_tonumber(L, -1));
            lua_pop(L, 1);
        }
        lua_pop(L, 1);
    };
    for (int i = 1;; ++i) {
        lua_rawgeti(L, 1, i);
        if (!lua_istable(L, -1)) {
            lua_pop(L, 1);
            break;
        }
        const int rule = lua_gettop(L);
        Terrain::Biome r;
        lua_getfield(L, rule, "layer");
        r.layer = layerArg(L, lua_gettop(L), t, "terrain.biomes"); // a number from 1 or a layer's name, as terrain.paint
        lua_pop(L, 1);
        range(rule, "height", r.minHeight, r.maxHeight);
        range(rule, "slope", r.minSlope, r.maxSlope);
        range(rule, "moisture", r.minMoisture, r.maxMoisture);
        b.rules.push_back(r);
        lua_pop(L, 1);
    }
    if (b.rules.empty()) return luaL_error(L, "terrain.biomes: give at least one rule, e.g. {layer = 4, height = {120, 1000}}");
    touched(t.paintBiomes(b));
    return 0;
    });
    // terrain.raise(pos, radius, metres) / lower(pos, radius, metres)
    vm.registerFunction("terrain", "raise", [this, mine, radiusArg](lua_State* L) {
    Terrain& t = mine(L, "terrain.raise");
    touched(t.raise(ScriptVM::toVec3(L, 1), radiusArg(L, 2, "terrain.raise"), float(luaL_checknumber(L, 3))));
    return 0;
    });
    vm.registerFunction("terrain", "lower", [this, mine, radiusArg](lua_State* L) {
    Terrain& t = mine(L, "terrain.lower");
    touched(t.raise(ScriptVM::toVec3(L, 1), radiusArg(L, 2, "terrain.lower"), -float(luaL_checknumber(L, 3))));
    return 0;
    });
    // terrain.smooth(pos, radius [, strength 0..1])
    vm.registerFunction("terrain", "smooth", [this, mine, radiusArg](lua_State* L) {
    Terrain& t = mine(L, "terrain.smooth");
    touched(t.smooth(ScriptVM::toVec3(L, 1), radiusArg(L, 2, "terrain.smooth"), float(luaL_optnumber(L, 3, 0.5))));
    return 0;
    });
    // terrain.flatten(pos, radius [, height (pos.y), strength 0..1])
    vm.registerFunction("terrain", "flatten", [this, mine, radiusArg](lua_State* L) {
    Terrain& t = mine(L, "terrain.flatten");
    const glm::vec3 at = ScriptVM::toVec3(L, 1);
    touched(t.flatten(at, radiusArg(L, 2, "terrain.flatten"), float(luaL_optnumber(L, 3, static_cast<lua_Number>(at.y))), float(luaL_optnumber(L, 4, 1.0))));
    return 0;
    });
    // terrain.paint(pos, radius, layer [, strength 0..1])
    vm.registerFunction("terrain", "paint", [this, mine, radiusArg](lua_State* L) {
    Terrain& t = mine(L, "terrain.paint");
    const int layer = layerArg(L, 3, t, "terrain.paint");
    const Terrain::Rect r = t.paint(ScriptVM::toVec3(L, 1), radiusArg(L, 2, "terrain.paint"), layer, float(luaL_optnumber(L, 4, 1.0)));
    if (m_chunks) m_chunks->touch(r); // colour only: the collision stays
    if (m_look) m_look->markControl(r);
    return 0;
    });
    // terrain.layer(layer, {name, color, texture, scale, tint, roughness}): rename,
    // recolour or texture one (texture = an image in the game's folder, false = the pattern again)
    vm.registerFunction("terrain", "layer", [this, mine](lua_State* L) {
    Terrain& t = mine(L, "terrain.layer");
    const int layer = layerArg(L, 1, t, "terrain.layer");
    luaL_checktype(L, 2, LUA_TTABLE);
    const glm::vec3 before = t.layers[size_t(layer)].color;
    readLayer(L, 2, t.layers[size_t(layer)], "terrain.layer");
    if (m_chunks && t.layers[size_t(layer)].color != before) m_chunks->touchAll(); // vertex colours (shadows, rays, untextured)
    return 0;
    });
    // terrain.look{textured, heightBlend, triplanar, detiling, virtual, texelsPerMetre, liveSteepness, bakesPerFrame,
    // virtualMips, virtualCompressed, virtualFeedback}: how the layers are drawn
    vm.registerFunction("terrain", "look", [this](lua_State* L) {
    luaL_checktype(L, 1, LUA_TTABLE);
    textured = ScriptVM::fieldBool(L, 1, "textured", textured);
    m_lookHeightBlend = std::clamp(ScriptVM::fieldNumber(L, 1, "heightBlend", m_lookHeightBlend), 0.0f, 4.0f);
    m_lookTriplanar = ScriptVM::fieldBool(L, 1, "triplanar", m_lookTriplanar);
    m_lookDetiling = std::clamp(ScriptVM::fieldNumber(L, 1, "detiling", m_lookDetiling), 0.0f, 1.0f);
    // Virtual texturing (ENG-F09): the layers baked once into pages of one huge texture.
    m_lookVirtual = ScriptVM::fieldBool(L, 1, "virtual", m_lookVirtual);
    m_lookTexelsPerMetre = std::clamp(ScriptVM::fieldNumber(L, 1, "texelsPerMetre", m_lookTexelsPerMetre), 1.0f, 4096.0f);
    m_lookLiveSteepness = std::clamp(ScriptVM::fieldNumber(L, 1, "liveSteepness", m_lookLiveSteepness), 0.0f, 1.0f);
    m_lookBakesPerFrame = std::clamp(int(ScriptVM::fieldNumber(L, 1, "bakesPerFrame", float(m_lookBakesPerFrame))), 1, 63);
    VirtualTextureOptions& o = m_lookVirtualOptions;
    o.atlasMips = ScriptVM::fieldBool(L, 1, "virtualMips", o.atlasMips);
    o.compressed = ScriptVM::fieldBool(L, 1, "virtualCompressed", o.compressed);
    o.feedbackSide = ScriptVM::fieldNumber(L, 1, "virtualFeedback", float(o.feedbackSide)) >= 8.0f ? 8u : 4u;
    applyLook();
    return 0;
    });
    // terrain.blades{layer, density, height, heightSpread, width, bend, tilt, clumpSize, clumpPull, clumpHeight,
    // rootColor, tipColor, dryColor, dry, roughness, translucency, wind, radius, near, chunk, seed, maxSlope, maxWet}
    // -> true: grass drawn blade by blade (khy::GrassField, Ghost of Tsushima's way: Bezier blades in Voronoi clumps,
    // bent by the wind, fewer and wider far off) wherever `layer` (name or 1..4, default 1) is painted, not on holes,
    // water or slopes steeper than maxSlope degrees. Called again it changes the look in place; terrain.blades(false)
    // takes it away. Colours are Vec(r, g, b) 0..1 (sRGB). Nothing is drawn without a terrain or a screen.
    vm.registerFunction("terrain", "blades", [this, mine](lua_State* L) {
    Terrain& t = mine(L, "terrain.blades");
    if (lua_isboolean(L, 1) && !lua_toboolean(L, 1)) {
        m_blades.reset();
        lua_pushboolean(L, 1);
        return 1;
    }
    luaL_checktype(L, 1, LUA_TTABLE);
    if (!m_app) {
        lua_pushboolean(L, 0);
        return 1;
    }
    GrassSettings g = m_blades ? m_blades->settings() : GrassSettings{};
    lua_getfield(L, 1, "layer");
    if (!lua_isnil(L, -1)) m_bladesLayer = layerArg(L, lua_gettop(L), t, "terrain.blades");
    lua_pop(L, 1);
    g.density = ScriptVM::fieldNumber(L, 1, "density", g.density);
    g.height = std::clamp(ScriptVM::fieldNumber(L, 1, "height", g.height), 0.01f, 3.0f);
    g.heightSpread = std::clamp(ScriptVM::fieldNumber(L, 1, "heightSpread", g.heightSpread), 0.0f, 0.9f);
    g.width = std::clamp(ScriptVM::fieldNumber(L, 1, "width", g.width), 0.002f, 0.5f);
    g.bend = std::clamp(ScriptVM::fieldNumber(L, 1, "bend", g.bend), 0.0f, 2.0f);
    g.tilt = std::clamp(ScriptVM::fieldNumber(L, 1, "tilt", g.tilt), 0.0f, 2.0f);
    g.clumpSize = std::clamp(ScriptVM::fieldNumber(L, 1, "clumpSize", g.clumpSize), 0.2f, 20.0f);
    g.clumpPull = std::clamp(ScriptVM::fieldNumber(L, 1, "clumpPull", g.clumpPull), 0.0f, 1.0f);
    g.clumpHeight = std::clamp(ScriptVM::fieldNumber(L, 1, "clumpHeight", g.clumpHeight), 0.0f, 0.9f);
    g.rootColor = glm::clamp(ScriptVM::fieldVec3(L, 1, "rootColor", g.rootColor), 0.0f, 1.0f);
    g.tipColor = glm::clamp(ScriptVM::fieldVec3(L, 1, "tipColor", g.tipColor), 0.0f, 1.0f);
    g.dryColor = glm::clamp(ScriptVM::fieldVec3(L, 1, "dryColor", g.dryColor), 0.0f, 1.0f);
    g.dry = std::clamp(ScriptVM::fieldNumber(L, 1, "dry", g.dry), 0.0f, 1.0f);
    g.roughness = std::clamp(ScriptVM::fieldNumber(L, 1, "roughness", g.roughness), 0.0f, 1.0f);
    g.translucency = std::clamp(ScriptVM::fieldNumber(L, 1, "translucency", g.translucency), 0.0f, 2.0f);
    g.wind = std::clamp(ScriptVM::fieldNumber(L, 1, "wind", g.wind), 0.0f, 4.0f);
    g.radius = ScriptVM::fieldNumber(L, 1, "radius", g.radius);
    g.fullDensityTo = std::clamp(ScriptVM::fieldNumber(L, 1, "near", g.fullDensityTo), 0.0f, 200.0f);
    g.chunk = ScriptVM::fieldNumber(L, 1, "chunk", g.chunk);
    g.seed = uint32_t(std::max(0.0f, ScriptVM::fieldNumber(L, 1, "seed", float(g.seed))));
    m_bladesMaxSlope = std::clamp(ScriptVM::fieldNumber(L, 1, "maxSlope", m_bladesMaxSlope), 0.0f, 90.0f);
    m_bladesMaxWet = std::clamp(ScriptVM::fieldNumber(L, 1, "maxWet", m_bladesMaxWet), 0.0f, 1.0f);
    if (m_blades) {
        m_blades->setSettings(g);
        m_blades->groundChanged({ -1e9f, -1e9f }, { 1e9f, 1e9f }); // the layer or the rules may have changed
    } else {
        try {
            m_blades = std::make_unique<GrassField>(*m_app, g, [this](float x, float z) { return bladesGround(x, z); });
            m_blades->setSettings(g);
        } catch (const std::exception& e) {
            return luaL_error(L, "terrain.blades: no grass shaders in this build (%s)", e.what());
        }
    }
    lua_pushboolean(L, 1);
    return 1;
    });
    // terrain.bladesPush({pos, radius}, ...): up to two things pressing the blades down this frame (the player's
    // feet, a wheel); terrain.bladesPush() lets them stand again.
    vm.registerFunction("terrain", "bladesPush", [this](lua_State* L) {
    std::vector<glm::vec4> p;
    for (int i = 1; i <= std::min(lua_gettop(L), GrassField::kPushers); ++i) {
        if (!lua_istable(L, i)) continue;
        lua_getfield(L, i, "pos");
        const glm::vec3 at = ScriptVM::toVec3(L, -1);
        lua_pop(L, 1);
        p.emplace_back(at, std::max(0.0f, ScriptVM::fieldNumber(L, i, "radius", 0.6f)));
    }
    if (m_blades) m_blades->setPushers(p);
    return 0;
    });
    // terrain.bladesKeepOut{ {lo = Vec, hi = Vec}, ... } -> how many: no blades in these world rectangles (x and z of lo and
    // hi; a floor, a slab, a road a script draws itself). Replaces the last list; terrain.bladesKeepOut{} clears it.
    vm.registerFunction("terrain", "bladesKeepOut", [this](lua_State* L) {
    luaL_checktype(L, 1, LUA_TTABLE);
    std::vector<glm::vec4> rects;
    const lua_Integer n = lua_Integer(lua_rawlen(L, 1));
    for (lua_Integer i = 1; i <= n && rects.size() < 4096; ++i) {
        lua_rawgeti(L, 1, i);
        if (lua_istable(L, -1)) {
            const int at = lua_gettop(L);
            const glm::vec3 lo = ScriptVM::fieldVec3(L, at, "lo", glm::vec3(0.0f)), hi = ScriptVM::fieldVec3(L, at, "hi", glm::vec3(0.0f));
            rects.push_back({ std::min(lo.x, hi.x), std::min(lo.z, hi.z), std::max(lo.x, hi.x), std::max(lo.z, hi.z) });
        }
        lua_pop(L, 1);
    }
    // The chunks under the old and the new rectangles are built again.
    for (const auto* list : { &m_bladesKeepOut, &rects })
        for (const glm::vec4& r : *list)
            if (m_blades) m_blades->groundChanged({ r.x, r.y }, { r.z, r.w });
    m_bladesKeepOut = std::move(rects);
    lua_pushinteger(L, lua_Integer(m_bladesKeepOut.size()));
    return 1;
    });
    // terrain.bladesInfo() -> {chunks, blades, drawn} (drawn: blades in the chunks drawn last frame), or nil when off
    vm.registerFunction("terrain", "bladesInfo", [this](lua_State* L) {
    if (!m_blades) return 0;
    lua_newtable(L);
    lua_pushinteger(L, lua_Integer(m_blades->chunks()));
    lua_setfield(L, -2, "chunks");
    lua_pushinteger(L, lua_Integer(m_blades->blades()));
    lua_setfield(L, -2, "blades");
    lua_pushinteger(L, lua_Integer(m_blades->drawnBlades()));
    lua_setfield(L, -2, "drawn");
    return 1;
    });
    // terrain.virtualStats() -> {pages, capacity, wanted, missing, made, madeLastFrame, evicted,
    // mipBias, texels, atlasMb, tableMb, compressed, mips, feedback} while the terrain draws from its virtual texture, else nil
    vm.registerFunction("terrain", "virtualStats", [this](lua_State* L) {
    if (!m_look || !m_look->hasVirtualTex() || !m_look->drawsVirtual()) {
        lua_pushnil(L);
        return 1;
    }
    const VirtualTextureStats st = m_look->virtualStats();
    lua_newtable(L);
    const auto field = [L](const char* name, double value) {
        lua_pushnumber(L, value);
        lua_setfield(L, -2, name);
    };
    field("pages", st.resident);
    field("capacity", st.capacity);
    field("wanted", st.wanted);
    field("missing", st.missing);
    field("made", double(st.baked));
    field("madeLastFrame", st.bakedLastFrame);
    field("evicted", double(st.evicted));
    field("mipBias", st.mipBias);
    field("texels", st.texels);
    field("atlasMb", double(st.atlasBytes) / 1048576.0);
    lua_pushboolean(L, m_look->virtualOptionsInUse().compressed);
    lua_setfield(L, -2, "compressed");
    lua_pushboolean(L, m_look->virtualOptionsInUse().atlasMips);
    lua_setfield(L, -2, "mips");
    field("feedback", double(m_look->virtualOptionsInUse().feedbackSide));
    field("tableMb", double(st.tableBytes) / 1048576.0);
    return 1;
    });
    // terrain.settle() -> true when the collision was behind: the ground's collision made now from the heights as they
    // are, not a quarter second after the last edit (row 163: a player put on a just-flattened street found no ground
    // under it, the spawn guard's exit 3). For a script that edits the land and then places things on it at once.
    vm.registerFunction("terrain", "settle", [this](lua_State* L) {
        const bool behind = m_collisionDirty;
        if (behind) rebuildCollision();
        lua_pushboolean(L, behind);
        return 1;
    });
    // terrain.hole(pos, radius [, cut = true]): take the ground away (false puts it back)
    vm.registerFunction("terrain", "hole", [this, mine, radiusArg](lua_State* L) {
    Terrain& t = mine(L, "terrain.hole");
    const bool cut = lua_isnoneornil(L, 3) ? true : lua_toboolean(L, 3) != 0;
    const Terrain::Rect r = t.hole(ScriptVM::toVec3(L, 1), radiusArg(L, 2, "terrain.hole"), cut);
    if (!r.empty() && m_chunks) {
        m_chunks->touch(r);
        rebuildCollision(); // at once: whatever stands there falls in now
    }
    lua_pushinteger(L, lua_Integer(t.holeCount()));
    return 1;
    });
    // terrain.isHole(x, z) or (pos) -> true over ground a hole took away
    vm.registerFunction("terrain", "isHole", [need, xz](lua_State* L) {
    const glm::vec2 p = xz(L, 1);
    lua_pushboolean(L, need(L, "terrain.isHole").isHole(p.x, p.y));
    return 1;
    });
    // terrain.scatter{model, layer, density, maxSlope, minHeight, maxHeight, scale,
    // align, seed, pos, radius, max, solid} -> group, count
    vm.registerFunction("terrain", "scatter", [this, mine](lua_State* L) {
    Terrain& t = mine(L, "terrain.scatter");
    luaL_checktype(L, 1, LUA_TTABLE);
    if (!m_models) return luaL_error(L, "terrain.scatter: this game has no models module");
    lua_getfield(L, 1, "model");
    if (!lua_isinteger(L, -1)) return luaL_error(L, "terrain.scatter: model must be a model from models.load");
    const auto model = ModelModule::ModelId(lua_tointeger(L, -1));
    lua_pop(L, 1);
    const ModelData* data = m_models->model(model);
    if (!data) return luaL_error(L, "terrain.scatter: %d is not a loaded model (use models.load)", int(model));
    return scatterLua(L, t, model, data, 0.0f, 0.0f);
    });
    // terrain.tree{crownBottom, crownTop, crownRadius, crownShape, points, influence, kill, step, up, seed, sides, leafSize,
    // bark, leaves} -> model: a tree grown by space colonisation (khy/TreeGrowth.h), to place with terrain.scatter{model =}
    // or models.spawn. The same fields give the same tree (it is made once and kept).
    vm.registerFunction("terrain", "tree", [this](lua_State* L) {
        if (!m_models) return luaL_error(L, "terrain.tree: this game has no models module");
        if (!lua_istable(L, 1)) {
            if (!lua_isnoneornil(L, 1)) return luaL_error(L, "terrain.tree: the argument is a table {crownTop =, crownRadius =, ...}");
            lua_settop(L, 0);
            lua_newtable(L);
        }
        TreeGrowthSettings g;
        g.crownTop = std::clamp(ScriptVM::fieldNumber(L, 1, "crownTop", g.crownTop), 0.5f, 80.0f);
        g.crownBottom = std::clamp(ScriptVM::fieldNumber(L, 1, "crownBottom", std::min(g.crownBottom, g.crownTop * 0.3f)), 0.0f, g.crownTop - 0.25f);
        g.crownRadius = std::clamp(ScriptVM::fieldNumber(L, 1, "crownRadius", g.crownRadius), 0.2f, 40.0f);
        g.crownShape = std::clamp(ScriptVM::fieldNumber(L, 1, "crownShape", g.crownShape), 0.05f, 0.95f);
        g.points = int(std::clamp(ScriptVM::fieldNumber(L, 1, "points", float(g.points)), 20.0f, 5000.0f));
        g.influence = std::clamp(ScriptVM::fieldNumber(L, 1, "influence", g.influence), 0.1f, 20.0f);
        g.kill = std::clamp(ScriptVM::fieldNumber(L, 1, "kill", g.kill), 0.02f, g.influence);
        g.step = std::clamp(ScriptVM::fieldNumber(L, 1, "step", g.step), 0.02f, 2.0f);
        g.tropism.y = std::clamp(ScriptVM::fieldNumber(L, 1, "up", g.tropism.y), -1.0f, 1.0f);
        g.seed = uint32_t(ScriptVM::fieldNumber(L, 1, "seed", 1.0f));
        const int sides = int(std::clamp(ScriptVM::fieldNumber(L, 1, "sides", 6.0f), 3.0f, 16.0f));
        const float leafSize = std::clamp(ScriptVM::fieldNumber(L, 1, "leafSize", 0.35f), 0.0f, 3.0f);
        const glm::vec3 bark = ScriptVM::fieldVec3(L, 1, "bark", glm::vec3(0.30f, 0.22f, 0.15f));
        const glm::vec3 leaves = ScriptVM::fieldVec3(L, 1, "leaves", glm::vec3(0.22f, 0.42f, 0.14f));
        char key[320];
        std::snprintf(key, sizeof key, "khy:tree:%.2f:%.2f:%.2f:%.2f:%d:%.2f:%.2f:%.2f:%.2f:%u:%d:%.2f:%.2f:%.2f:%.2f:%.2f:%.2f:%.2f",
                      double(g.crownBottom), double(g.crownTop), double(g.crownRadius), double(g.crownShape), g.points, double(g.influence),
                      double(g.kill), double(g.step), double(g.tropism.y), g.seed, sides, double(leafSize), double(bark.r), double(bark.g),
                      double(bark.b), double(leaves.r), double(leaves.g), double(leaves.b));
        const uint32_t model = m_models->add(treeModel(growTree(g), sides, leafSize, bark, leaves, g.seed), key);
        lua_pushinteger(L, lua_Integer(model));
        return 1;
    });
    // terrain.treeKit{species, seed, maxTriangles} -> model: one of the kit's low-poly trees (khy/TreeKit.h), to place with
    // terrain.scatter{model =}. species is a name ("oak", "tall oak", "birch", "spruce", "pine", "willow", "bushy", "gnarled") or
    // 1..8; seed any whole number (8 species x 7 seeds = 56 different trees); maxTriangles 100..4000, default 1400.
    vm.registerFunction("terrain", "treeKit", [this](lua_State* L) {
        if (!m_models) return luaL_error(L, "terrain.treeKit: this game has no models module");
        if (!lua_istable(L, 1)) return luaL_error(L, "terrain.treeKit: the argument is a table {species =, seed =, maxTriangles =}");
        int species = 0;
        lua_getfield(L, 1, "species");
        if (lua_type(L, -1) == LUA_TNUMBER) {
            species = std::clamp(int(lua_tointeger(L, -1)) - 1, 0, kTreeSpeciesCount - 1);
        } else if (lua_type(L, -1) == LUA_TSTRING) {
            const std::string want = lua_tostring(L, -1);
            bool found = false;
            for (int k = 0; k < kTreeSpeciesCount; ++k)
                if (want == treeSpeciesName(TreeSpecies(k))) { species = k; found = true; }
            if (!found) {
                lua_pop(L, 1);
                return luaL_error(L, "terrain.treeKit: species is oak, tall oak, birch, spruce, pine, willow, bushy or gnarled (or 1 to 8)");
            }
        }
        lua_pop(L, 1);
        const uint32_t seed = uint32_t(ScriptVM::fieldNumber(L, 1, "seed", 1.0f));
        LowPolyTreeOptions o;
        o.maxTriangles = int(std::clamp(ScriptVM::fieldNumber(L, 1, "maxTriangles", float(o.maxTriangles)), 100.0f, 4000.0f));
        // G464: leaves / bark colours (to stand in for another pack's trees); left out, the species' own.
        o.leaves = glm::clamp(ScriptVM::fieldVec3(L, 1, "leaves", o.leaves), glm::vec3(-1.0f), glm::vec3(1.0f));
        o.bark = glm::clamp(ScriptVM::fieldVec3(L, 1, "bark", o.bark), glm::vec3(-1.0f), glm::vec3(1.0f));
        char key[160];
        std::snprintf(key, sizeof key, "khy:treekit:%d:%u:%d:%.3f,%.3f,%.3f:%.3f,%.3f,%.3f", species, seed, o.maxTriangles, double(o.leaves.x),
                      double(o.leaves.y), double(o.leaves.z), double(o.bark.x), double(o.bark.y), double(o.bark.z));
        lua_pushinteger(L, lua_Integer(m_models->add(lowPolyTree(TreeSpecies(species), seed, o), key)));
        return 1;
    });
    // terrain.bushKit{style, seed, size, maxTriangles, leaves} -> model: one of the kit's low-poly bushes (khy/TreeKit.h), to place
    // with terrain.scatter{model =} or models.spawn. style is "round", "hedge", "flowering", "wild" or 1..4.
    vm.registerFunction("terrain", "bushKit", [this](lua_State* L) {
        if (!m_models) return luaL_error(L, "terrain.bushKit: this game has no models module");
        if (!lua_isnoneornil(L, 1) && !lua_istable(L, 1)) return luaL_error(L, "terrain.bushKit: the argument is a table {style =, seed =, size =, maxTriangles =, leaves =}");
        if (lua_isnoneornil(L, 1)) {
            lua_settop(L, 0);
            lua_newtable(L);
        }
        int style = 0;
        lua_getfield(L, 1, "style");
        if (lua_type(L, -1) == LUA_TNUMBER) {
            style = std::clamp(int(lua_tointeger(L, -1)) - 1, 0, kBushStyleCount - 1);
        } else if (lua_type(L, -1) == LUA_TSTRING) {
            const std::string want = lua_tostring(L, -1);
            bool found = false;
            for (int k = 0; k < kBushStyleCount; ++k)
                if (want == bushStyleName(BushStyle(k))) { style = k; found = true; }
            if (!found) {
                lua_pop(L, 1);
                return luaL_error(L, "terrain.bushKit: style is round, hedge, flowering or wild (or 1 to 4)");
            }
        }
        lua_pop(L, 1);
        const uint32_t seed = uint32_t(std::max(0.0f, ScriptVM::fieldNumber(L, 1, "seed", 1.0f)));
        LowPolyBushOptions o;
        o.maxTriangles = int(std::clamp(ScriptVM::fieldNumber(L, 1, "maxTriangles", float(o.maxTriangles)), 80.0f, 4000.0f));
        o.size = std::clamp(ScriptVM::fieldNumber(L, 1, "size", o.size), 0.2f, 5.0f);
        o.leaves = int(std::clamp(ScriptVM::fieldNumber(L, 1, "leaves", float(o.leaves)), -1.0f, 400.0f));
        char key[112];
        std::snprintf(key, sizeof key, "khy:bushkit:%d:%u:%d:%.3f:%d", style, seed, o.maxTriangles, static_cast<double>(o.size), o.leaves);
        lua_pushinteger(L, lua_Integer(m_models->add(lowPolyBush(BushStyle(style), seed, o), key)));
        return 1;
    });
    // terrain.grass{layer, density, height, color, blades, sway, pos, radius, max, maxSlope, ...}
    // -> group, count: tufts of grass that bend in the wind (ENG-F79). The
    // other fields are terrain.scatter's.
    vm.registerFunction("terrain", "grass", [this, mine](lua_State* L) {
        Terrain& t = mine(L, "terrain.grass");
        if (!lua_istable(L, 1)) {
            if (!lua_isnoneornil(L, 1)) return luaL_error(L, "terrain.grass: the argument is a table {layer =, density =, height =, ...}");
            lua_settop(L, 0);
            lua_newtable(L);
        }
        if (!m_models) return luaL_error(L, "terrain.grass: this game has no models module");
        const float height = std::clamp(ScriptVM::fieldNumber(L, 1, "height", 0.35f), 0.05f, 3.0f);
        const glm::vec3 color = ScriptVM::fieldVec3(L, 1, "color", glm::vec3(0.30f, 0.50f, 0.16f));
        const int blades = int(std::clamp(ScriptVM::fieldNumber(L, 1, "blades", 7.0f), 1.0f, 32.0f));
        char key[96];
        std::snprintf(key, sizeof key, "khy:grass:%.3f:%.3f:%.3f:%.3f:%d", static_cast<double>(height), static_cast<double>(color.r), static_cast<double>(color.g), static_cast<double>(color.b), blades);
        const uint32_t model = m_models->add(makeGrassTuft(height, color, blades), key);
        const ModelData* data = m_models->model(model);
        if (!data) return luaL_error(L, "terrain.grass: the tuft model couldn't be made");
        // Grass defaults: dense, leaning with the ground, a modest number.
        auto setDefault = [L](const char* k, lua_Number v) {
            lua_getfield(L, 1, k);
            const bool missing = lua_isnil(L, -1);
            lua_pop(L, 1);
            if (missing) {
                lua_pushnumber(L, v);
                lua_setfield(L, 1, k);
            }
        };
        setDefault("density", 300.0);
        setDefault("max", 30000.0);
        setDefault("maxSlope", 40.0);
        lua_getfield(L, 1, "align");
        if (lua_isnil(L, -1)) {
            lua_pushboolean(L, 1);
            lua_setfield(L, 1, "align");
        }
        lua_pop(L, 1);
        lua_getfield(L, 1, "scale");
        if (lua_isnil(L, -1)) {
            lua_createtable(L, 2, 0);
            lua_pushnumber(L, 0.7);
            lua_rawseti(L, -2, 1);
            lua_pushnumber(L, 1.3);
            lua_rawseti(L, -2, 2);
            lua_setfield(L, 1, "scale");
        }
        lua_pop(L, 1);
        const int pushed = scatterLua(L, t, model, data, 1.0f, 0.15f);
        if (!m_groups.empty()) m_groups.back().grass = true; // animals can graze it (graze)
        return pushed;
    });
    // terrain.unscatter(group): takes those things away again
    vm.registerFunction("terrain", "unscatter", [this, mine](lua_State* L) {
    mine(L, "terrain.unscatter");
    const lua_Integer id = luaL_checkinteger(L, 1);
    for (size_t i = 0; i < m_groups.size(); ++i)
        if (m_groups[i].id == id) {
            removeGroup(m_groups[i]);
            m_groups.erase(m_groups.begin() + std::ptrdiff_t(i));
            return 0;
        }
    return luaL_error(L, "terrain.unscatter: %d is not a scatter group", int(id));
    });
    // terrain.graze(x, z, radius, bite) or (pos, radius, bite) -> tufts eaten:
    // grazing (ScriptTerrain::graze); the grass grows back by itself
    vm.registerFunction("terrain", "graze", [this, xz](lua_State* L) {
    const glm::vec2 p = xz(L, 1);
    const int at = lua_type(L, 1) == LUA_TNUMBER ? 3 : 2;
    lua_pushnumber(L, lua_Number(graze(p.x, p.y, float(luaL_optnumber(L, at, 1.0)), float(luaL_optnumber(L, at + 1, 0.3)))));
    return 1;
    });
    vm.registerFunction("terrain", "scattered", [this](lua_State* L) {
    lua_pushinteger(L, lua_Integer(scatteredCount()));
    return 1;
    });
    vm.registerFunction("terrain", "remove", [this, mine](lua_State* L) {
    mine(L, "terrain.remove");
    clear();
    return 0;
    });
}

} // namespace khy
