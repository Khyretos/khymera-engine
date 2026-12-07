// voxel.* (khy/ScriptVoxels.h, docs/VOXELS.md, task 164).
#include "khy/ScriptVoxels.h"
#include "khy/VoxelLod.h"

#include "khy/Application.h"
#include "khy/DevTools.h"
#include "khy/EditorWatch.h"
#include "khy/Log.h"
#include "khy/LuaAux.h"
#include "khy/Mesh.h"
#include "khy/Picking.h"
#include "khy/Platform.h"
#include "khy/ScriptVM.h"
#include "khy/SphereImpostors.h"
#if KHY_ENABLE_JOLT
#include "khy/RigidWorld.h"
#endif

#include <lua.h>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <sstream>

namespace khy {

namespace {

constexpr uint32_t kNoBody = 0xffffffffu;

double nowMs() {
    using namespace std::chrono;
    return duration<double, std::milli>(steady_clock::now().time_since_epoch()).count();
}

// A small, steady colour wobble from the position (the same vertex always gets the same).
float wobble(const glm::vec3& p) {
    const glm::ivec3 q(glm::floor(p * 4.0f));
    uint32_t h = uint32_t(q.x) * 73856093u ^ uint32_t(q.y) * 19349663u ^ uint32_t(q.z) * 83492791u;
    h ^= h >> 13;
    h *= 0x5bd1e995u;
    h ^= h >> 15;
    return float(h & 0xffffu) / 65535.0f * 2.0f - 1.0f;
}

uint8_t materialArg(lua_State* L, int idx, const voxel::Recipe& r, const char* what) {
    if (lua_type(L, idx) == LUA_TNUMBER) {
        const lua_Integer i = luaL_checkinteger(L, idx);
        if (i < 1 || size_t(i) > r.materials.size()) luaError(L, "%s: material %d is not one of the world's 1..%d", what, int(i), int(r.materials.size()));
        return uint8_t(i);
    }
    const std::string name = luaL_checkstring(L, idx);
    for (size_t i = 0; i < r.materials.size(); ++i)
        if (r.materials[i].name == name) return uint8_t(i + 1);
    luaError(L, "%s: the world has no material '%s'", what, name.c_str());
}

uint8_t materialByName(const voxel::Recipe& r, const std::string& name, uint8_t fallback) {
    for (size_t i = 0; i < r.materials.size(); ++i)
        if (r.materials[i].name == name) return uint8_t(i + 1);
    return fallback;
}

void pushMaterial(lua_State* L, const voxel::Field& f, uint8_t id) {
    if (id == 0) lua_pushnil(L);
    else lua_pushstring(L, f.material(id).name.c_str());
}

} // namespace

ScriptVoxels::ScriptVoxels(Application* app, RigidWorld* world) : m_app(app), m_world(world) {}

ScriptVoxels::~ScriptVoxels() {
    m_holes = {}; // the terrain may be gone already: it is going with this
    clear();
}

BackgroundJobs& ScriptVoxels::jobs() {
    if (!m_jobs) {
        const int cores = int(platform::usableCpuCount()); // capped in a browser: its threads come from a fixed pool
        m_jobs = std::make_unique<BackgroundJobs>(settings.threads > 0 ? settings.threads : std::max(1, cores - 2));
    }
    return *m_jobs;
}

ScriptVoxels::World* ScriptVoxels::find(int id) {
    for (auto& w : m_worlds)
        if (w->id == id) return w.get();
    return nullptr;
}

void ScriptVoxels::dropChunk(Chunk& c) {
    if (c.ticket) {
        c.ticket->cancel();
        c.ticket->wait();
        c.ticket.reset();
    }
#if KHY_ENABLE_JOLT
    if (m_world && c.body != kNoBody) m_world->remove(c.body);
#endif
    c.body = kNoBody;
    retireMesh(c);
    c.ready.reset();
    c.triangles = c.vertices = 0;
}

// A chunk's mesh may still be drawn by a frame in flight (its buffers and, with the last chunk, the
// shared pipeline): it goes once no frame reads it (Application::retire), not now. Task 165b: taking a
// voxel demo down freed them under the GPU (vkDestroyBuffer / vkDestroyPipeline "in use" on PC).
void ScriptVoxels::retireMesh(Chunk& c) {
    if (!c.mesh) return;
    if (m_app) m_app->retire(std::move(c.mesh));
    c.mesh.reset();
}

void ScriptVoxels::startFill(World& w) {
    for (auto& t : w.fills) {
        t->cancel();
        t->wait();
    }
    w.fills.clear();
    for (Chunk& c : w.chunks) dropChunk(c);
    w.field = std::make_unique<voxel::Field>(w.recipe);
    w.chunks.clear();
    w.chunks.resize(w.field->chunkCount());
    w.state = State::Filling;
    w.stats = Stats{};
    w.startedAt = w.fillStart = nowMs();
    voxel::Field* field = w.field.get();
    w.pending = w.chunks.size();
    for (size_t i = 0; i < w.chunks.size(); ++i)
        w.fills.push_back(jobs().submit([field, i] {
            field->generateChunk(int(i));
            return true;
        }));
}

void ScriptVoxels::startMesh(World& w, int index, bool gatherHere) {
    Chunk& c = w.chunks[size_t(index)];
    if (c.ticket) c.ticket->cancel(); // its result would be old anyway
    ++c.version;
    const uint64_t version = c.version;
    const voxel::MeshOptions options = w.mesh;
    c.lodMesher = lodOn(w);
    if (c.lodMesher) {
        // Far ground (khy/VoxelLod.h): every chunk of a smooth world is meshed this way while it is on,
        // so a full chunk and a coarser one share their side's vertices.
        voxel::LodBlock block;
        block.lo = w.field->chunkCoord(index) * voxel::kChunk;
        block.lod = c.lod;
        block.cells = voxel::kChunk >> c.lod;
        block.finerSides = c.finerSides;
        auto lin = std::make_shared<voxel::LodInput>();
        const voxel::Field* field = w.field.get();
        if (gatherHere) voxel::gatherLod(*field, block, *lin);
        c.ticketVersion = version;
        c.ticket = jobs().submit([field, block, lin, gatherHere]() {
            if (!gatherHere) voxel::gatherLod(*field, block, *lin); // the field holds still while it is first meshed
            MeshResult r;
            r.mesh = std::make_shared<voxel::ChunkMesh>();
            const double t0 = nowMs();
            voxel::meshLod(*lin, *r.mesh);
            r.ms = nowMs() - t0;
            return r;
        });
        return;
    }
    std::shared_ptr<voxel::ChunkInput> input;
    if (gatherHere) {
        input = std::make_shared<voxel::ChunkInput>();
        voxel::gatherChunk(*w.field, index, *input);
    }
    const voxel::Field* field = w.field.get();
    c.ticketVersion = version;
    c.ticket = jobs().submit([field, index, input, options]() mutable {
        if (!input) {
            input = std::make_shared<voxel::ChunkInput>();
            voxel::gatherChunk(*field, index, *input); // the field holds still while it is first meshed
        }
        MeshResult r;
        r.mesh = std::make_shared<voxel::ChunkMesh>();
        const double t0 = nowMs();
        voxel::meshChunk(*input, options, *r.mesh);
        r.ms = nowMs() - t0;
        return r;
    });
}

void ScriptVoxels::upload(World& w, int index, const voxel::ChunkMesh& m) {
    Chunk& c = w.chunks[size_t(index)];
    const voxel::Field& f = *w.field;
    c.triangles = m.triangles();
    c.vertices = m.positions.size();
    c.lo = m.lo;
    c.hi = m.hi;
    ++w.stats.uploads;
    // The shared material table: each material's terrain layer, looked up once per upload (-1: its colour).
    // w.recipe, not the field's copy: the editor changes the layer there and re-meshes.
    std::vector<int> layerOf(std::min(f.recipe().materials.size(), w.recipe.materials.size()) + 1, -1);
    if (w.groundFromTerrain && m_layers.index)
        for (size_t id = 1; id < layerOf.size(); ++id) {
            const std::string& name = w.recipe.materials[id - 1].layer;
            if (!name.empty()) layerOf[id] = m_layers.index(name);
        }
    auto shownMaterial = [&](size_t i) {
        uint8_t mat = m.materials[i];
        const voxel::Material& base = f.material(mat);
        if (base.steep && m.normals[i].y < settings.steepSlope) mat = base.steep;
        return mat;
    };
    if (c.layered) --w.stats.layeredChunks;
    c.layered = !m.positions.empty();
    for (size_t i = 0; i < m.positions.size() && c.layered; ++i) {
        const uint8_t mat = shownMaterial(i);
        c.layered = mat < layerOf.size() && layerOf[mat] >= 0;
    }
    if (c.layered) ++w.stats.layeredChunks;
    if (m_app && !m.positions.empty()) {
        std::vector<Vertex> verts(m.positions.size());
        for (size_t i = 0; i < m.positions.size(); ++i) {
            const uint8_t mat = shownMaterial(i);
            const glm::vec3 col = f.material(mat).color * (1.0f + settings.tint * wobble(m.positions[i]));
            verts[i].position = m.positions[i];
            verts[i].normal = m.normals[i];
            verts[i].color = glm::clamp(col, glm::vec3(0.0f), glm::vec3(1.0f)); // also when layered: shown if the look can't draw
            if (c.layered) verts[i].uv = layerUv(layerOf[mat]);
        }
        if (!c.mesh) {
            c.mesh = std::make_unique<DynamicMeshRenderer>(*m_app);
            if constexpr (dev::kEnabled) {
                const glm::ivec3 cc = f.chunkCoord(index);
                char name[96];
                std::snprintf(name, sizeof(name), "%s chunk %d,%d,%d", w.name.c_str(), cc.x, cc.y, cc.z);
                editor::watch::name(c.mesh.get(), name);
            }
        }
        c.mesh->upload(verts, m.indices);
    } else if (m_app && c.mesh) {
        retireMesh(c);
    }
#if KHY_ENABLE_JOLT
    if (m_world) {
        if (c.body != kNoBody) m_world->remove(c.body);
        c.body = kNoBody;
        if (settings.collision && m.indices.size() >= 3) {
            RigidWorld::BodyDesc d;
            d.shape = RigidWorld::Shape::Mesh;
            d.motion = RigidWorld::Motion::Static;
            d.points = m.positions;
            d.indices = m.indices;
            d.friction = 0.8f;
            d.restitution = 0.05f;
            // The material most of the chunk is made of decides how steps and hits on it sound.
            size_t count[256] = {};
            for (uint8_t mat : m.materials) ++count[mat];
            const auto most = std::max_element(std::begin(count) + 1, std::end(count));
            d.material = f.material(uint8_t(most - std::begin(count))).physics;
            c.body = m_world->add(d);
        }
    }
#endif
}

void ScriptVoxels::update(float dt) {
    m_clock += double(dt);
    for (auto& wp : m_worlds) {
        World& w = *wp;
        if (w.state == State::Filling) {
            size_t left = 0;
            for (auto& t : w.fills) left += t->done() ? 0 : 1;
            w.pending = left;
            if (left == 0) {
                w.fills.clear();
                w.stats.fillMs = nowMs() - w.fillStart;
                w.state = State::Meshing;
                for (size_t i = 0; i < w.chunks.size(); ++i)
                    if (w.field->chunkHasSurface(int(i))) {
                        startMesh(w, int(i), false);
                        ++w.stats.surfaceChunks;
                    }
            }
            continue;
        }
        // Finished meshes wait for an upload slot; newer changes win over older jobs.
        for (size_t i = 0; i < w.chunks.size(); ++i) {
            Chunk& c = w.chunks[i];
            if (c.ticket && c.ticket->done()) {
                MeshResult m = c.ticket->take();
                if (m.mesh && c.ticketVersion == c.version) {
                    if (w.state == State::Meshing) w.stats.meshMs += m.ms;
                    c.ready = std::move(m.mesh);
                    c.readyVersion = c.ticketVersion;
                }
                c.ticket.reset();
            }
        }
        int budget = std::max(1, settings.uploadsPerFrame);
        // An edit's chunks go first and all together (a dig must not show half re-meshed).
        if (w.editInFlight) budget = int(w.chunks.size());
        for (size_t i = 0; i < w.chunks.size() && budget > 0; ++i) {
            Chunk& c = w.chunks[i];
            if (!c.ready) continue;
            if (w.editInFlight) {
                bool allReady = true;
                for (const Chunk& o : w.chunks)
                    if (o.ticket) allReady = false;
                if (!allReady) break;
            }
            upload(w, int(i), *c.ready);
            c.ready.reset();
            --budget;
        }
        bool busy = false;
        for (const Chunk& c : w.chunks)
            if (c.ticket || c.ready) busy = true;
        if (!busy) {
            if (w.state == State::Meshing) {
                w.state = State::Ready;
                w.stats.readyMs = nowMs() - w.startedAt;
                if (w.holes) applyHoles(w, true); // the terrain gives way once the ground under it is drawn
                w.stats.triangles = w.stats.meshBytes = 0;
                for (const Chunk& c : w.chunks) {
                    w.stats.triangles += c.triangles;
                    w.stats.meshBytes += c.vertices * sizeof(Vertex) + c.triangles * 3 * sizeof(uint32_t);
                }
                log::get("voxels")->info("{}: {} chunks ({} with the surface), cell {:.2f} m, {}: filled in {:.1f} ms, meshed in {:.1f} ms of worker time, ready after {:.1f} ms; {} triangles, field {} KB, meshes {} KB",
                    w.name, w.chunks.size(), w.stats.surfaceChunks, double(w.recipe.cell), voxel::mesherName(w.mesh.mesher), w.stats.fillMs, w.stats.meshMs,
                    w.stats.readyMs, w.stats.triangles, w.field->memoryBytes() / 1024, w.stats.meshBytes / 1024);
                // Edits made while it was being made.
                std::vector<voxel::Edit> waiting;
                waiting.swap(w.waiting);
                for (const voxel::Edit& e : waiting) edit(w, e);
            } else if (w.editInFlight) {
                w.editInFlight = false;
                w.stats.lastRemeshMs = nowMs() - w.editAt;
                w.stats.triangles = w.stats.meshBytes = 0;
                for (const Chunk& c : w.chunks) {
                    w.stats.triangles += c.triangles;
                    w.stats.meshBytes += c.vertices * sizeof(Vertex) + c.triangles * 3 * sizeof(uint32_t);
                }
            }
        }
        // Far ground: four times a second, the levels from where the camera is now.
        if (w.state == State::Ready && !w.editInFlight && m_clock >= m_lodCheckAt) {
            updateLod(w);
            w.stats.triangles = 0;
            for (const Chunk& c : w.chunks) w.stats.triangles += c.triangles;
        }
    }
    if (m_clock >= m_lodCheckAt) m_lodCheckAt = m_clock + 0.25;
}

bool ScriptVoxels::edit(World& w, const voxel::Edit& e, std::string* why) {
    if (!w.field->allowed(e.center) && !w.recipe.deformAll) {
        // The middle may be just outside a zone while the edge reaches in: let the field decide.
        bool any = false;
        for (const voxel::Recipe::Zone& z : w.recipe.deformable)
            any = any || (glm::all(glm::greaterThanEqual(e.center + e.radius, z.min)) && glm::all(glm::lessThanEqual(e.center - e.radius, z.max)));
        if (!any) {
            if (why) *why = "not in a deformable zone";
            return false;
        }
    }
    if (w.state != State::Ready) {
        w.waiting.push_back(e);
        return true;
    }
    const double t0 = nowMs();
    std::vector<int> dirty;
    if (!w.field->edit(e, &dirty)) {
        if (why) *why = "nothing there to change";
        return false;
    }
    for (int i : dirty) startMesh(w, i, true);
    w.stats.lastEditMs = nowMs() - t0;
    if (!w.editInFlight) w.editAt = t0;
    w.editInFlight = true;
    return true;
}

void ScriptVoxels::regenerate(World& w, const voxel::Recipe& recipe, bool keepEdits) {
    std::vector<voxel::Edit> edits;
    if (keepEdits && w.field) {
        edits = w.waiting;
        edits.insert(edits.begin(), w.field->edits().begin(), w.field->edits().end());
    }
    w.recipe = recipe;
    applyHoles(w, false); // the terrain back while it is made again (the box, edge or round zone may change)
    startFill(w);
    w.waiting = std::move(edits);
}

void ScriptVoxels::remesh(World& w, const voxel::MeshOptions& options) {
    w.mesh = options;
    if (w.state == State::Filling) return;
    if (w.state == State::Ready) {
        w.editAt = nowMs();
        w.editInFlight = true;
    }
    for (size_t i = 0; i < w.chunks.size(); ++i)
        if (w.field->chunkHasSurface(int(i)) || w.chunks[i].triangles) startMesh(w, int(i), w.state == State::Ready);
}

bool ScriptVoxels::lodOn(const World& w) const { return settings.lodDistance > 0.0f && w.mesh.mesher == voxel::Mesher::Smooth; }

void ScriptVoxels::updateLod(World& w) {
    const voxel::Field& f = *w.field;
    const glm::ivec3 dims = f.chunks();
    const bool on = lodOn(w) && m_hasEye;
    const int levels = std::clamp(settings.lodLevels, 0, 3); // at least 4 cells a side
    std::vector<int> want(w.chunks.size(), 0);
    if (on) {
        for (size_t i = 0; i < want.size(); ++i) {
            const glm::vec3 centre = f.origin() + (glm::vec3(f.chunkCoord(int(i)) * voxel::kChunk) + float(voxel::kChunk / 2)) * f.cell();
            want[i] = std::min(levels, int(glm::distance(m_eye, centre) / settings.lodDistance));
        }
        // Neighbours differ by one level at most (a transition slab joins one step only).
        for (int pass = 0; pass < levels; ++pass)
            for (size_t i = 0; i < want.size(); ++i) {
                const glm::ivec3 c = f.chunkCoord(int(i));
                for (int s = 0; s < 6; ++s) {
                    glm::ivec3 n = c;
                    n[s / 2] += (s & 1) ? 1 : -1;
                    if (glm::any(glm::lessThan(n, glm::ivec3(0))) || glm::any(glm::greaterThanEqual(n, dims))) continue;
                    want[i] = std::min(want[i], want[size_t(f.chunkIndex(n))] + 1);
                }
            }
    }
    int starts = 0;
    size_t coarse = 0;
    for (size_t i = 0; i < w.chunks.size(); ++i) {
        if (!f.chunkHasSurface(int(i))) continue;
        Chunk& ch = w.chunks[i];
        uint8_t sides = 0;
        const glm::ivec3 c = f.chunkCoord(int(i));
        for (int s = 0; s < 6 && want[i] > 0; ++s) {
            glm::ivec3 n = c;
            n[s / 2] += (s & 1) ? 1 : -1;
            if (glm::any(glm::lessThan(n, glm::ivec3(0))) || glm::any(glm::greaterThanEqual(n, dims))) continue;
            if (want[size_t(f.chunkIndex(n))] == want[i] - 1) sides |= uint8_t(1u << s);
        }
        coarse += want[i] > 0 ? 1 : 0;
        if (want[i] == ch.lod && sides == ch.finerSides && ch.lodMesher == lodOn(w)) continue;
        if (starts >= 16) continue; // the rest next time: a turn of the camera never floods the workers
        ch.lod = want[i];
        ch.finerSides = sides;
        startMesh(w, int(i), true);
        ++starts;
    }
    w.stats.coarseChunks = coarse;
}

void ScriptVoxels::render(const RenderContext& ctx) {
    m_eye = glm::vec3(glm::inverse(ctx.view)[3]);
    m_hasEye = true;
    const Frustum fr = Frustum::fromViewProj(ctx.proj * ctx.view);
    for (auto& w : m_worlds) {
        if (!w->visible) continue;
        for (Chunk& c : w->chunks)
            if (c.mesh && c.triangles && fr.intersectsAabb(c.lo, c.hi) && !(c.layered && m_layers.draw && m_layers.draw(ctx, *c.mesh)))
                c.mesh->draw(ctx, glm::mat4(1.0f), 0.0f, settings.roughness);
    }
}

void ScriptVoxels::renderShadow(const ShadowRenderContext& ctx) {
    const Frustum fr = Frustum::fromViewProj(ctx.lightViewProj);
    for (auto& w : m_worlds) {
        if (!w->visible) continue;
        for (Chunk& c : w->chunks)
            if (c.mesh && c.triangles && fr.intersectsAabb(c.lo, c.hi)) c.mesh->drawShadow(ctx, glm::mat4(1.0f));
    }
}

void ScriptVoxels::finish() {
    for (int guard = 0; guard < 100000; ++guard) {
        bool busy = false;
        for (auto& w : m_worlds) {
            if (w->state != State::Ready || w->editInFlight) busy = true;
            for (auto& t : w->fills) t->wait();
            for (Chunk& c : w->chunks)
                if (c.ticket) c.ticket->wait();
        }
        if (!busy) return;
        const int keep = settings.uploadsPerFrame;
        settings.uploadsPerFrame = 1 << 20;
        update(0.0f);
        settings.uploadsPerFrame = keep;
    }
}

void ScriptVoxels::dropWorld(World& w) {
    for (auto& t : w.fills) {
        t->cancel();
        t->wait();
    }
    for (Chunk& c : w.chunks) dropChunk(c);
    applyHoles(w, false);
}

void ScriptVoxels::release(const std::string& source) {
    for (auto it = m_worlds.begin(); it != m_worlds.end();) {
        if ((*it)->source == source) {
            dropWorld(**it);
            it = m_worlds.erase(it);
        } else {
            ++it;
        }
    }
}

void ScriptVoxels::clear() {
    for (auto& w : m_worlds) dropWorld(*w);
    m_worlds.clear();
}

void ScriptVoxels::ownedGround(const World& w, glm::vec2& lo, glm::vec2& hi, float& radius) {
    const voxel::Recipe& r = w.recipe;
    // Halfway into the edge fade: the voxel ground there is at most half of `sink` under the terrain's heights, so the
    // terrain's cut rim lies just over it (no gap to see through), and the caves and ledges are half back.
    const float edge = 0.5f * std::max(0.0f, r.edge);
    const glm::vec2 a(r.origin.x, r.origin.z), b = a + glm::vec2(r.size.x, r.size.z);
    if (r.round > 0.0f) {
        lo = a;
        hi = b;
        radius = std::max(0.0f, r.round - edge);
    } else {
        lo = a + glm::vec2(edge);
        hi = b - glm::vec2(edge);
        radius = 0.0f;
    }
}

void ScriptVoxels::applyHoles(World& w, bool cut) {
    if (!cut) {
        if (w.holesIn && m_holes.fill) m_holes.fill(w.holesIn, w.holeSamples);
        w.holesIn = 0;
        w.holeSamples.clear();
        return;
    }
    if (w.holesIn || w.state != State::Ready || !m_holes.cut || !w.groundFromTerrain || !w.recipe.hasGround) return;
    glm::vec2 lo, hi;
    float radius = 0.0f;
    ownedGround(w, lo, hi, radius);
    if (w.recipe.round > 0.0f && radius <= 0.0f) return;
    w.holesIn = m_holes.cut(lo, hi, radius, w.holeSamples);
    if (!w.holesIn) w.holeSamples.clear();
}

void ScriptVoxels::cutTerrain(World& w, bool cut) {
    w.holes = cut;
    applyHoles(w, false);
    if (cut) applyHoles(w, true);
}

void ScriptVoxels::readRecipe(lua_State* L, int t, World& w) {
    using V = ScriptVM;
    voxel::Recipe& r = w.recipe;
    r.name = w.name = V::fieldString(L, t, "name", "voxels " + std::to_string(w.id));
    r.seed = uint64_t(std::max(0.0f, V::fieldNumber(L, t, "seed", 1.0f)));
    r.cell = std::clamp(V::fieldNumber(L, t, "cell", 0.5f), 0.1f, 4.0f);
    r.origin = V::fieldVec3(L, t, "pos", glm::vec3(0.0f));
    r.size = glm::max(V::fieldVec3(L, t, "size", glm::vec3(32.0f, 16.0f, 32.0f)), glm::vec3(r.cell * 2.0f));
    r.hasGround = V::fieldBool(L, t, "hasGround", true);
    r.groundY = V::fieldNumber(L, t, "groundY", r.size.y * 0.5f);
    r.hills = V::fieldNumber(L, t, "hills", 3.0f);
    r.hillScale = V::fieldNumber(L, t, "hillScale", 24.0f);
    r.overhang = std::clamp(V::fieldNumber(L, t, "overhang", 0.35f), 0.0f, 2.0f);
    r.overhangScale = std::max(1.0f, V::fieldNumber(L, t, "overhangScale", 7.0f));
    r.caves = std::clamp(V::fieldNumber(L, t, "caves", 0.5f), 0.0f, 2.0f);
    r.caveScale = std::max(2.0f, V::fieldNumber(L, t, "caveScale", 14.0f));
    r.caveRadius = std::max(0.2f, V::fieldNumber(L, t, "caveRadius", 1.6f));
    r.caveDepth = std::max(0.0f, V::fieldNumber(L, t, "caveDepth", 2.5f));
    r.edge = std::max(0.0f, V::fieldNumber(L, t, "edge", 3.0f));
    r.sink = V::fieldNumber(L, t, "sink", 0.0f);
    r.round = std::max(0.0f, V::fieldNumber(L, t, "round", 0.0f));
    r.topDepth = std::max(0.0f, V::fieldNumber(L, t, "topDepth", 0.4f));
    r.soilDepth = std::max(r.topDepth, V::fieldNumber(L, t, "soilDepth", 2.5f));
    std::string mesher = V::fieldString(L, t, "mesher", "smooth");
    if (!voxel::mesherFromName(mesher, w.mesh.mesher)) luaError(L, "voxel.create: mesher = 'smooth', 'sharp', 'nets' or 'blocks', not '%s'", mesher.c_str());
    w.mesh.bias = std::clamp(V::fieldNumber(L, t, "bias", 0.05f), 0.0f, 1.0f);
    w.mesh.flatSharp = V::fieldBool(L, t, "flatSharp", true);
    // Materials: {name, color, sharp, sound, physics, steep}; a default set without them.
    r.materials.clear();
    lua_getfield(L, t, "materials");
    std::vector<std::string> steepNames;
    if (lua_istable(L, -1)) {
        const int mt = lua_gettop(L);
        const lua_Integer n = lua_Integer(lua_rawlen(L, mt));
        if (n > 250) luaError(L, "voxel.create: at most 250 materials, got %d", int(n));
        for (lua_Integer i = 1; i <= n; ++i) {
            lua_rawgeti(L, mt, i);
            const int m = lua_gettop(L);
            if (!lua_istable(L, m)) luaError(L, "voxel.create: materials[%d] is not a table", int(i));
            voxel::Material mat;
            mat.name = V::fieldString(L, m, "name", "material " + std::to_string(i));
            mat.color = V::fieldVec3(L, m, "color", glm::vec3(0.5f));
            mat.sharp = V::fieldBool(L, m, "sharp", false);
            mat.sound = V::fieldString(L, m, "sound", "");
            mat.physics = uint32_t(std::max(0.0f, V::fieldNumber(L, m, "physics", 0.0f)));
            mat.layer = V::fieldString(L, m, "layer", "");
            if (!mat.layer.empty() && V::fieldString(L, t, "ground", "") != "terrain")
                luaError(L, "voxel.create: materials[%d] has layer = '%s', a terrain layer, so the world needs ground = 'terrain'", int(i), mat.layer.c_str());
            steepNames.push_back(V::fieldString(L, m, "steep", ""));
            r.materials.push_back(mat);
            lua_pop(L, 1);
        }
    }
    lua_pop(L, 1);
    if (r.materials.empty()) {
        auto add = [&](const char* name, glm::vec3 c, bool sharp, const char* sound, const char* steep) {
            voxel::Material m;
            m.name = name;
            m.color = c;
            m.sharp = sharp;
            m.sound = sound;
            r.materials.push_back(m);
            steepNames.emplace_back(steep);
        };
        add("grass", { 0.33f, 0.52f, 0.2f }, false, "impact.dirt", "dirt");
        add("dirt", { 0.45f, 0.33f, 0.22f }, false, "impact.dirt", "");
        add("stone", { 0.5f, 0.5f, 0.52f }, true, "break.stone", "");
    }
    for (size_t i = 0; i < r.materials.size(); ++i)
        r.materials[i].steep = steepNames[i].empty() ? 0 : materialByName(r, steepNames[i], 0);
    r.top = materialByName(r, V::fieldString(L, t, "top", r.materials[0].name), 1);
    r.soil = materialByName(r, V::fieldString(L, t, "soil", r.materials[std::min<size_t>(1, r.materials.size() - 1)].name), r.top);
    r.stone = materialByName(r, V::fieldString(L, t, "stone", r.materials[std::min<size_t>(2, r.materials.size() - 1)].name), r.soil);
    // Blocks: {min, max, material, carve}
    r.blocks.clear();
    lua_getfield(L, t, "blocks");
    if (lua_istable(L, -1)) {
        const int bt = lua_gettop(L);
        const lua_Integer n = lua_Integer(lua_rawlen(L, bt));
        for (lua_Integer i = 1; i <= n && i <= 4096; ++i) {
            lua_rawgeti(L, bt, i);
            const int b = lua_gettop(L);
            voxel::Block blk;
            blk.min = V::fieldVec3(L, b, "min", glm::vec3(0.0f));
            blk.max = V::fieldVec3(L, b, "max", glm::vec3(0.0f));
            blk.carve = V::fieldBool(L, b, "carve", false);
            lua_getfield(L, b, "material");
            blk.material = lua_isnil(L, -1) ? r.stone : materialArg(L, lua_gettop(L), r, "voxel.create blocks");
            lua_pop(L, 2);
            r.blocks.push_back(blk);
        }
    }
    lua_pop(L, 1);
    // Deformable: true, or a list of {min, max} boxes.
    r.deformable.clear();
    r.deformAll = false;
    lua_getfield(L, t, "deformable");
    if (lua_isboolean(L, -1)) {
        r.deformAll = lua_toboolean(L, -1) != 0;
    } else if (lua_istable(L, -1)) {
        const int dt = lua_gettop(L);
        const lua_Integer n = lua_Integer(lua_rawlen(L, dt));
        for (lua_Integer i = 1; i <= n && i <= 256; ++i) {
            lua_rawgeti(L, dt, i);
            const int z = lua_gettop(L);
            voxel::Recipe::Zone zone;
            zone.min = V::fieldVec3(L, z, "min", glm::vec3(0.0f));
            zone.max = V::fieldVec3(L, z, "max", glm::vec3(0.0f));
            r.deformable.push_back(zone);
            lua_pop(L, 1);
        }
    }
    lua_pop(L, 1);
    // The ground: the terrain's heights ("terrain"), else noise hills.
    const std::string ground = V::fieldString(L, t, "ground", "");
    w.groundFromTerrain = ground == "terrain";
    if (!ground.empty() && !w.groundFromTerrain) luaError(L, "voxel.create: ground = 'terrain' or left out (noise hills), not '%s'", ground.c_str());
    if (w.groundFromTerrain) {
        if (!m_ground) luaError(L, "voxel.create: ground = 'terrain', but there is no terrain here");
        const Ground g = m_ground;
        const float fallback = r.origin.y + r.groundY;
        r.ground = [g, fallback](float x, float z) {
            float h = fallback;
            return g(x, z, h) ? h : fallback;
        };
    } else {
        r.ground = nullptr;
    }
    // holes = true: the terrain cut away where this world owns the ground (ground = "terrain" only).
    w.holes = V::fieldBool(L, t, "holes", false);
    if (w.holes && !w.groundFromTerrain) luaError(L, "voxel.create: holes = true cuts the terrain, so it needs ground = 'terrain'");
    const glm::dvec3 pts = glm::dvec3(r.size) / double(r.cell) + 1.0;
    if (pts.x * pts.y * pts.z > double(settings.maxPoints))
        luaError(L, "voxel.create: %.0f x %.0f x %.0f points is more than %llu: a bigger cell or a smaller world", pts.x, pts.y, pts.z, static_cast<unsigned long long>(settings.maxPoints));
}

std::string ScriptVoxels::toLua(const World& w) {
    const voxel::Recipe& r = w.recipe;
    std::ostringstream o;
    o.setf(std::ios::fixed);
    o.precision(2);
    auto vec = [&](const glm::vec3& v) {
        std::ostringstream s;
        s.setf(std::ios::fixed);
        s.precision(2);
        s << "Vec(" << v.x << ", " << v.y << ", " << v.z << ")";
        return s.str();
    };
    o << "voxel.create{\n  name = \"" << w.name << "\", seed = " << r.seed << ", cell = " << r.cell << ", mesher = \"" << voxel::mesherName(w.mesh.mesher) << "\",\n";
    o << "  pos = " << vec(r.origin) << ", size = " << vec(r.size) << ",\n";
    if (w.groundFromTerrain) o << "  ground = \"terrain\"," << (w.holes ? " holes = true," : "") << "\n";
    else o << "  groundY = " << r.groundY << ", hills = " << r.hills << ", hillScale = " << r.hillScale << ",\n";
    if (!r.hasGround) o << "  hasGround = false,\n";
    o << "  overhang = " << r.overhang << ", overhangScale = " << r.overhangScale << ",\n";
    o << "  caves = " << r.caves << ", caveScale = " << r.caveScale << ", caveRadius = " << r.caveRadius << ", caveDepth = " << r.caveDepth << ",\n";
    o << "  edge = " << r.edge << ", sink = " << r.sink << ", round = " << r.round << ", topDepth = " << r.topDepth << ", soilDepth = " << r.soilDepth << ",\n";
    auto nameOf = [&](uint8_t id) { return id && id <= r.materials.size() ? r.materials[id - 1].name : std::string(); };
    o << "  top = \"" << nameOf(r.top) << "\", soil = \"" << nameOf(r.soil) << "\", stone = \"" << nameOf(r.stone) << "\",\n";
    o << "  bias = " << w.mesh.bias << ", flatSharp = " << (w.mesh.flatSharp ? "true" : "false") << ",\n";
    o << "  materials = {\n";
    for (const voxel::Material& m : r.materials) {
        o << "    { name = \"" << m.name << "\", color = " << vec(m.color) << (m.sharp ? ", sharp = true" : "");
        if (!m.sound.empty()) o << ", sound = \"" << m.sound << "\"";
        if (m.steep && m.steep <= r.materials.size()) o << ", steep = \"" << r.materials[m.steep - 1].name << "\"";
        if (!m.layer.empty()) o << ", layer = \"" << m.layer << "\"";
        o << " },\n";
    }
    o << "  },\n";
    if (!r.blocks.empty()) {
        o << "  blocks = {\n";
        for (const voxel::Block& b : r.blocks)
            o << "    { min = " << vec(b.min) << ", max = " << vec(b.max) << ", material = " << int(b.material) << (b.carve ? ", carve = true" : "") << " },\n";
        o << "  },\n";
    }
    if (r.deformAll) o << "  deformable = true,\n";
    else if (!r.deformable.empty()) {
        o << "  deformable = {\n";
        for (const auto& z : r.deformable) o << "    { min = " << vec(z.min) << ", max = " << vec(z.max) << " },\n";
        o << "  },\n";
    }
    o << "}\n";
    return o.str();
}

void ScriptVoxels::bind(ScriptVM& vm) {
    auto need = [this](lua_State* L, int idx, const char* what) -> World& {
        const int id = int(luaL_checkinteger(L, idx));
        World* w = find(id);
        if (!w) luaError(L, "%s: %d is not a voxel world (voxel.create makes one)", what, id);
        return *w;
    };
    // voxel.create{...} -> world
    vm.registerFunction("voxel", "create", [this, &vm](lua_State* L) {
        luaL_checktype(L, 1, LUA_TTABLE);
        auto w = std::make_unique<World>();
        w->id = m_nextId++;
        w->source = vm.currentSourceCopy();
        readRecipe(L, 1, *w);
        startFill(*w);
        lua_pushinteger(L, w->id);
        m_worlds.push_back(std::move(w));
        return 1;
    });
    vm.registerFunction("voxel", "remove", [this](lua_State* L) {
        const int id = int(luaL_checkinteger(L, 1));
        for (auto it = m_worlds.begin(); it != m_worlds.end(); ++it)
            if ((*it)->id == id) {
                dropWorld(**it);
                m_worlds.erase(it);
                lua_pushboolean(L, 1);
                return 1;
            }
        lua_pushboolean(L, 0);
        return 1;
    });
    // voxel.ready(w) -> ready, how far (0..1)
    vm.registerFunction("voxel", "ready", [need](lua_State* L) {
        World& w = need(L, 1, "voxel.ready");
        lua_pushboolean(L, w.state == State::Ready);
        double f = 1.0;
        if (w.state == State::Filling) f = 0.5 * (1.0 - double(w.pending) / double(std::max<size_t>(1, w.chunks.size())));
        else if (w.state == State::Meshing) {
            size_t done = 0;
            for (const Chunk& c : w.chunks) done += (c.ticket || c.ready) ? 0 : 1;
            f = 0.5 + 0.5 * double(done) / double(std::max<size_t>(1, w.chunks.size()));
        }
        lua_pushnumber(L, f);
        return 2;
    });
    // voxel.info(w) -> {cell, mesher, chunks, ...}
    vm.registerFunction("voxel", "info", [need](lua_State* L) {
        World& w = need(L, 1, "voxel.info");
        lua_newtable(L);
        auto num = [L](const char* k, double v) {
            lua_pushnumber(L, v);
            lua_setfield(L, -2, k);
        };
        auto count = [L](const char* k, size_t v) {
            lua_pushinteger(L, lua_Integer(v));
            lua_setfield(L, -2, k);
        };
        lua_pushstring(L, w.name.c_str());
        lua_setfield(L, -2, "name");
        lua_pushstring(L, voxel::mesherName(w.mesh.mesher));
        lua_setfield(L, -2, "mesher");
        lua_pushstring(L, w.state == State::Ready ? "ready" : (w.state == State::Meshing ? "meshing" : "filling"));
        lua_setfield(L, -2, "state");
        num("cell", double(w.recipe.cell));
        count("chunks", w.chunks.size());
        count("surfaceChunks", w.stats.surfaceChunks);
        count("mixedChunks", w.field->mixedChunks());
        count("fieldBytes", w.field->memoryBytes());
        count("meshBytes", w.stats.meshBytes);
        count("triangles", w.stats.triangles);
        num("fillMs", w.stats.fillMs);
        num("meshMs", w.stats.meshMs);
        num("readyMs", w.stats.readyMs);
        num("editMs", w.stats.lastEditMs);
        num("remeshMs", w.stats.lastRemeshMs);
        count("edits", w.field->edits().size());
        const glm::ivec3 p = w.field->points();
        num("points", double(p.x) * double(p.y) * double(p.z));
        return 1;
    });
    auto editFn = [this, need](voxel::Edit::Op op, const char* what) {
        return [this, need, op, what](lua_State* L) {
            World& w = need(L, 1, what);
            voxel::Edit e;
            e.op = op;
            e.center = ScriptVM::toVec3(L, 2);
            e.radius = std::clamp(float(luaL_checknumber(L, 3)), 0.05f, 32.0f);
            int opts = 4;
            if (op == voxel::Edit::Build || op == voxel::Edit::Paint) {
                e.material = materialArg(L, 4, w.recipe, what);
                opts = 5;
            }
            if (lua_istable(L, opts)) {
                e.shape = ScriptVM::fieldString(L, opts, "shape", "sphere") == "cube" ? voxel::Edit::Cube : voxel::Edit::Sphere;
                e.strength = ScriptVM::fieldNumber(L, opts, "strength", 1.0f);
            } else if (op == voxel::Edit::Smooth && lua_isnumber(L, 4)) {
                e.strength = float(lua_tonumber(L, 4));
            }
            std::string why;
            const bool ok = edit(w, e, &why);
            lua_pushboolean(L, ok);
            if (ok) return 1;
            lua_pushstring(L, why.c_str());
            return 2;
        };
    };
    // voxel.dig(w, pos, radius [, {shape = "cube"}]) -> changed, why
    vm.registerFunction("voxel", "dig", editFn(voxel::Edit::Dig, "voxel.dig"));
    // voxel.build(w, pos, radius, material [, {shape}]) -> changed, why
    vm.registerFunction("voxel", "build", editFn(voxel::Edit::Build, "voxel.build"));
    // voxel.paint(w, pos, radius, material) -> changed, why
    vm.registerFunction("voxel", "paint", editFn(voxel::Edit::Paint, "voxel.paint"));
    // voxel.smooth(w, pos, radius [, strength]) -> changed, why
    vm.registerFunction("voxel", "smooth", editFn(voxel::Edit::Smooth, "voxel.smooth"));
    // voxel.ray(w, from, dir [, max]) -> pos, normal, material | nil
    vm.registerFunction("voxel", "ray", [need](lua_State* L) {
        World& w = need(L, 1, "voxel.ray");
        const glm::vec3 from = ScriptVM::toVec3(L, 2);
        glm::vec3 dir = ScriptVM::toVec3(L, 3);
        const float len = glm::length(dir);
        if (len < 1e-6f) luaError(L, "voxel.ray: the direction has no length");
        dir /= len;
        const float maxD = lua_isnumber(L, 4) ? float(lua_tonumber(L, 4)) : 100.0f;
        voxel::Field::Hit hit;
        if (!w.field->raycast(from, dir, std::clamp(maxD, 0.0f, 10000.0f), hit)) {
            lua_pushnil(L);
            return 1;
        }
        ScriptVM::pushVec3(L, hit.position);
        ScriptVM::pushVec3(L, hit.normal);
        pushMaterial(L, *w.field, hit.material);
        lua_pushnumber(L, double(hit.distance));
        return 4;
    });
    // voxel.material(w, pos) -> name | nil (air)
    vm.registerFunction("voxel", "material", [need](lua_State* L) {
        World& w = need(L, 1, "voxel.material");
        const glm::vec3 p = ScriptVM::toVec3(L, 2);
        pushMaterial(L, *w.field, w.field->distance(p) < w.recipe.cell ? w.field->materialAt(p) : uint8_t(0));
        return 1;
    });
    // voxel.sound(w, material) -> the material's sound event
    vm.registerFunction("voxel", "sound", [need](lua_State* L) {
        World& w = need(L, 1, "voxel.sound");
        const uint8_t m = materialArg(L, 2, w.recipe, "voxel.sound");
        lua_pushstring(L, w.field->material(m).sound.c_str());
        return 1;
    });
    // voxel.distance(w, pos) -> metres to the surface (negative inside)
    vm.registerFunction("voxel", "distance", [need](lua_State* L) {
        World& w = need(L, 1, "voxel.distance");
        lua_pushnumber(L, double(w.field->distance(ScriptVM::toVec3(L, 2))));
        return 1;
    });
    // voxel.deformable(w, pos) -> true where edits may change it
    vm.registerFunction("voxel", "deformable", [need](lua_State* L) {
        World& w = need(L, 1, "voxel.deformable");
        lua_pushboolean(L, w.field->allowed(ScriptVM::toVec3(L, 2)));
        return 1;
    });
    // voxel.mesher(w [, name]) -> the mesher (changing it re-meshes every chunk)
    vm.registerFunction("voxel", "mesher", [this, need](lua_State* L) {
        World& w = need(L, 1, "voxel.mesher");
        if (lua_isstring(L, 2)) {
            voxel::MeshOptions o = w.mesh;
            if (!voxel::mesherFromName(lua_tostring(L, 2), o.mesher)) luaError(L, "voxel.mesher: 'smooth', 'sharp', 'nets' or 'blocks', not '%s'", lua_tostring(L, 2));
            if (o.mesher != w.mesh.mesher) remesh(w, o);
        }
        lua_pushstring(L, voxel::mesherName(w.mesh.mesher));
        return 1;
    });
    // voxel.farGround([distance, levels]) -> distance, levels (every world; khy/VoxelLod.h)
    vm.registerFunction("voxel", "farGround", [this](lua_State* L) {
        if (lua_isnumber(L, 1)) settings.lodDistance = std::max(0.0f, float(lua_tonumber(L, 1)));
        if (lua_isnumber(L, 2)) settings.lodLevels = std::clamp(int(lua_tointeger(L, 2)), 1, 3);
        lua_pushnumber(L, double(settings.lodDistance));
        lua_pushinteger(L, settings.lodLevels);
        return 2;
    });
    // voxel.show(w, visible)
    vm.registerFunction("voxel", "show", [need](lua_State* L) {
        World& w = need(L, 1, "voxel.show");
        w.visible = lua_isnone(L, 2) || lua_toboolean(L, 2) != 0;
        return 0;
    });
    // voxel.holes(w [, on = true]): the terrain cut away where the world owns the ground (put back with false)
    vm.registerFunction("voxel", "holes", [this, need](lua_State* L) {
        World& w = need(L, 1, "voxel.holes");
        const bool on = lua_isnoneornil(L, 2) || lua_toboolean(L, 2) != 0;
        if (on && !w.groundFromTerrain) luaError(L, "voxel.holes: the world's ground isn't the terrain (ground = 'terrain')");
        cutTerrain(w, on);
        lua_pushinteger(L, lua_Integer(w.holeSamples.size()));
        return 1;
    });
    // voxel.regenerate(w [, {cell, seed, caves, overhang, hills}]) -> remade (edits replayed)
    vm.registerFunction("voxel", "regenerate", [this, need](lua_State* L) {
        World& w = need(L, 1, "voxel.regenerate");
        voxel::Recipe r = w.recipe;
        bool keep = true;
        if (lua_istable(L, 2)) {
            r.cell = std::clamp(ScriptVM::fieldNumber(L, 2, "cell", r.cell), 0.1f, 4.0f);
            r.seed = uint64_t(std::max(0.0f, ScriptVM::fieldNumber(L, 2, "seed", float(r.seed))));
            r.caves = ScriptVM::fieldNumber(L, 2, "caves", r.caves);
            r.overhang = ScriptVM::fieldNumber(L, 2, "overhang", r.overhang);
            r.hills = ScriptVM::fieldNumber(L, 2, "hills", r.hills);
            keep = ScriptVM::fieldBool(L, 2, "keepEdits", true);
        }
        const glm::dvec3 pts = glm::dvec3(r.size) / double(r.cell) + 1.0;
        if (pts.x * pts.y * pts.z > double(settings.maxPoints)) luaError(L, "voxel.regenerate: too many points at a %.2f m cell", double(r.cell));
        regenerate(w, r, keep);
        return 0;
    });
    // voxel.list() -> {w, ...}
    vm.registerFunction("voxel", "list", [this](lua_State* L) {
        lua_newtable(L);
        int i = 1;
        for (auto& w : m_worlds) {
            lua_pushinteger(L, w->id);
            lua_rawseti(L, -2, i++);
        }
        return 1;
    });
}

} // namespace khy
