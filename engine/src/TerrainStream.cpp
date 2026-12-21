// Credit: original (task 60: origin not found, written here). Streamed terrain tiles: tiles near a focus made
// or read on worker threads, each cut into chunks at a distance detail step with skirts, re-cut on a worker when
// the step changes. No source was found in the code, its history, the docs or the notes. Related, not known as
// the source: Thatcher Ulrich 2002, "Rendering Massive Terrains using Chunked Level of Detail Control"
// (SIGGRAPH 2002 course notes).

#include "khy/TerrainStream.h"
#include "khy/Text.h"

#include <algorithm>
#include <cmath>
#include <system_error>

namespace khy {

// The streamer's hands: a tile's load is a job on the pool; it is Ready once the job is done (and, deterministic,
// once its frame has come); activate hands it to the sink.
class TerrainStream::Backend : public StreamBackend {
public:
    explicit Backend(TerrainStream& owner) : m_owner(owner) {}

    bool begin(const StreamCell& cell, std::string*) override {
        TerrainStream& o = m_owner;
        int x = 0, z = 0;
        parse(cell.data, x, z);
        const TerrainStreamConfig config = o.m_config;
        std::atomic<uint64_t>* cut = &o.m_chunksCut;
        const float lod = o.lodDistance();
        const glm::vec3 camera = o.m_camera; // where the camera was when the load began: each chunk is cut for it
        Load load;
        load.askedAt = o.m_frame;
        load.job = o.m_pool->submit([config, x, z, cut, lod, camera] {
            auto p = std::make_shared<Prepared>();
            std::unique_ptr<Terrain> t = makeTile(config, x, z, &p->error);
            if (!t) return p;
            p->terrain = std::move(t);
            TerrainChunks chunks(*p->terrain, config.cells, lod);
            p->meshes.resize(chunks.chunks().size());
            for (size_t i = 0; i < chunks.chunks().size(); ++i) {
                cutChunk(*p->terrain, chunks.chunks()[i], chunks.cells(), chunks.stepFor(chunks.chunks()[i], camera), p->meshes[i]);
                ++*cut;
            }
            return p;
        });
        o.m_loads[cell.name] = std::move(load);
        return true;
    }

    CellLoad poll(const StreamCell& cell, std::string* error) override {
        TerrainStream& o = m_owner;
        const auto it = o.m_loads.find(cell.name);
        if (it == o.m_loads.end()) return CellLoad::Failed;
        Load& l = it->second;
        if (o.m_config.deterministic) {
            if (o.m_frame < l.askedAt + static_cast<uint64_t>(std::max(1, o.m_config.settleFrames))) return CellLoad::Pending;
            l.job->wait();
        } else if (!l.job->done()) {
            return CellLoad::Pending;
        }
        if (!l.result) l.result = l.job->cancelled() ? nullptr : l.job->take();
        if (!l.result || !l.result->terrain) {
            if (error) *error = l.result && !l.result->error.empty() ? l.result->error : "the tile could not be made";
            o.m_loads.erase(it);
            return CellLoad::Failed;
        }
        return CellLoad::Ready;
    }

    void activate(const StreamCell& cell) override {
        TerrainStream& o = m_owner;
        const auto it = o.m_loads.find(cell.name);
        if (it == o.m_loads.end() || !it->second.result) return;
        std::shared_ptr<Prepared> p = std::move(it->second.result);
        o.m_loads.erase(it);
        Tile tile;
        parse(cell.data, tile.x, tile.z);
        tile.terrain = p->terrain;
        tile.chunks = std::make_unique<TerrainChunks>(*tile.terrain, o.m_config.cells, o.lodDistance());
        for (size_t i = 0; i < tile.chunks->chunks().size() && i < p->meshes.size(); ++i) tile.chunks->built(i, p->meshes[i].step);
        Tile& in = o.m_tiles[cell.name] = std::move(tile);
        if (o.m_sink) o.m_sink->tileIn(cell.name, *in.terrain, p->meshes);
    }

    void unload(const StreamCell& cell) override {
        TerrainStream& o = m_owner;
        if (const auto it = o.m_loads.find(cell.name); it != o.m_loads.end()) {
            it->second.job->cancel(); // not wanted any more: a job not started is skipped
            o.m_loads.erase(it);
        }
        if (const auto it = o.m_tiles.find(cell.name); it != o.m_tiles.end()) {
            for (Rebuild& r : o.m_rebuilds)
                if (r.tile == cell.name) r.job->cancel();
            o.m_rebuilds.erase(std::remove_if(o.m_rebuilds.begin(), o.m_rebuilds.end(), [&](const Rebuild& r) { return r.tile == cell.name; }),
                               o.m_rebuilds.end());
            o.m_tiles.erase(it);
            if (o.m_sink) o.m_sink->tileOut(cell.name);
        }
    }

    static void parse(const std::string& data, int& x, int& z) {
        // "x z", as update() writes it into each cell's data.
        x = z = 0;
        const size_t sp = data.find(' ');
        if (sp == std::string::npos) return;
        x = std::stoi(data.substr(0, sp));
        z = std::stoi(data.substr(sp + 1));
    }
    static void cutChunk(const Terrain& t, const TerrainChunks::Chunk& c, int cells, int step, ChunkMesh& out) { TerrainStream::cut(t, c, cells, step, out); }

private:
    TerrainStream& m_owner;
};

TerrainStream::TerrainStream(const TerrainStreamConfig& config, Sink* sink, BackgroundJobs* pool)
    : m_config(config), m_sink(sink), m_pool(pool), m_backend(std::make_unique<Backend>(*this)) {
    m_config.tileSize = std::isfinite(m_config.tileSize) ? std::max(8.0f, m_config.tileSize) : 256.0f;
    m_config.samples = std::clamp(m_config.samples, Terrain::kMinSamples, Terrain::kMaxSamples);
    m_config.cells = std::clamp(m_config.cells, 4, m_config.samples - 1);
    if (!m_pool) {
        m_ownPool = std::make_unique<BackgroundJobs>(std::max(1, m_config.threads));
        m_pool = m_ownPool.get();
    }
    m_streamer = WorldStreamer(m_backend.get(), m_config.stream);
    for (int z = m_config.z0; z <= m_config.z1; ++z)
        for (int x = m_config.x0; x <= m_config.x1; ++x) {
            StreamCell c;
            c.name = tileName(x, z);
            c.data = std::to_string(x) + " " + std::to_string(z);
            c.min = { static_cast<float>(x) * m_config.tileSize, static_cast<float>(z) * m_config.tileSize };
            c.max = c.min + glm::vec2(m_config.tileSize);
            if (!m_streamer.addCell(c)) break; // past WorldStreamer::kMaxCells
        }
}

TerrainStream::~TerrainStream() {
    for (auto& [name, l] : m_loads) l.job->cancel();
    for (Rebuild& r : m_rebuilds) r.job->cancel();
    m_sink = nullptr; // the game may be going too: no tileOut calls from here
    m_streamer.clear();
    // Jobs still running hold their terrain themselves; the pool (ours, or the caller's) outlives them or waits.
    m_ownPool.reset();
}

std::string TerrainStream::tileName(int x, int z) { return "tile_" + std::to_string(x) + "_" + std::to_string(z); }

std::filesystem::path TerrainStream::tileFile(int x, int z) const {
    std::string pattern = m_config.files.generic_string();
    if (pattern.empty()) return {};
    for (const auto& [key, value] : { std::pair<std::string, int>{ "{x}", x }, { "{z}", z } })
        for (size_t at = pattern.find(key); at != std::string::npos; at = pattern.find(key, at)) pattern.replace(at, key.size(), std::to_string(value));
    return pattern;
}

float TerrainStream::lodDistance() const {
    const float spacing = m_config.tileSize / static_cast<float>(m_config.samples - 1);
    return m_config.lodDistance > 0.0f ? m_config.lodDistance : std::max(30.0f, spacing * 48.0f);
}

std::unique_ptr<Terrain> TerrainStream::makeTile(const TerrainStreamConfig& config, int x, int z, std::string* error) {
    const glm::vec3 centre((static_cast<float>(x) + 0.5f) * config.tileSize, config.baseHeight, (static_cast<float>(z) + 0.5f) * config.tileSize);
    std::string pattern = config.files.generic_string();
    if (!pattern.empty()) {
        for (const auto& [key, value] : { std::pair<std::string, int>{ "{x}", x }, { "{z}", z } })
            for (size_t at = pattern.find(key); at != std::string::npos; at = pattern.find(key, at)) pattern.replace(at, key.size(), std::to_string(value));
        std::error_code ec;
        if (std::filesystem::is_regular_file(pattern, ec)) {
            std::unique_ptr<Terrain> t = Terrain::load(pattern, error);
            if (!t) return nullptr;
            // A painted tile from the editor: placed where the grid says, whatever it was saved at.
            if (std::abs(t->size() - config.tileSize) > 1e-3f * config.tileSize) {
                if (error) *error = pattern + " is " + khy::floatText(double(t->size())) + " m across, the tiles are " + khy::floatText(double(config.tileSize));
                return nullptr;
            }
            auto placed = std::make_unique<Terrain>(config.tileSize, t->samples(), centre);
            placed->layers = t->layers;
            placed->autoRock = t->autoRock;
            placed->rockSlope = t->rockSlope;
            for (int sz = 0; sz < t->samples(); ++sz)
                for (int sx = 0; sx < t->samples(); ++sx) placed->setSample(sx, sz, t->sample(sx, sz));
            return placed;
        }
    }
    auto t = std::make_unique<Terrain>(config.tileSize, config.samples, centre);
    const int64_t n = config.samples - 1;
    t->generateTile(config.noise, static_cast<int64_t>(x) * n, static_cast<int64_t>(z) * n);
    return t;
}

void TerrainStream::cut(const Terrain& t, const TerrainChunks::Chunk& c, int cells, int step, ChunkMesh& out) {
    out.step = step;
    out.vertices.clear();
    out.indices.clear();
    t.buildMesh(c.x0, c.z0, cells, cells, step, std::max(0.5f, t.spacing() * 4.0f), out.vertices, out.indices);
    glm::vec3 lo(1e30f), hi(-1e30f);
    for (const Vertex& v : out.vertices) {
        lo = glm::min(lo, v.position);
        hi = glm::max(hi, v.position);
    }
    out.lo = lo;
    out.hi = hi;
}

void TerrainStream::update(float dt, const glm::vec3& camera) {
    ++m_frame;
    m_camera = camera;
    m_streamer.update(dt);
    // Re-cuts that are done (deterministic: the update after they started), to the sink.
    for (auto it = m_rebuilds.begin(); it != m_rebuilds.end();) {
        const bool due = m_config.deterministic ? m_frame > it->startedAt : it->job->done();
        if (!due) {
            ++it;
            continue;
        }
        it->job->wait();
        const auto tile = m_tiles.find(it->tile);
        if (tile != m_tiles.end() && !it->job->cancelled()) {
            ChunkMesh mesh = it->job->take();
            tile->second.chunks->built(it->chunk, mesh.step);
            if (m_sink) m_sink->chunkChanged(it->tile, it->chunk, mesh);
        }
        it = m_rebuilds.erase(it);
    }
    // Chunks whose detail should change for the camera: nearest tiles first, a few re-cuts started per update, one
    // in flight per chunk.
    std::vector<std::pair<float, std::string>> byDistance;
    for (const auto& [name, t] : m_tiles) {
        const glm::vec3 c = t.terrain->centre();
        byDistance.push_back({ glm::length(glm::vec2(c.x - camera.x, c.z - camera.z)), name });
    }
    std::sort(byDistance.begin(), byDistance.end());
    size_t started = 0;
    for (const auto& [dist, name] : byDistance) {
        if (started >= m_config.rebuildsPerUpdate) break;
        Tile& t = m_tiles.at(name);
        for (size_t i : t.chunks->update(camera, m_config.rebuildsPerUpdate)) {
            if (started >= m_config.rebuildsPerUpdate) break;
            const bool busy = std::any_of(m_rebuilds.begin(), m_rebuilds.end(), [&](const Rebuild& r) { return r.tile == name && r.chunk == i; });
            if (busy) continue;
            const TerrainChunks::Chunk chunk = t.chunks->chunks()[i];
            const int step = t.chunks->stepFor(chunk, camera), cells = t.chunks->cells();
            std::shared_ptr<Terrain> terrain = t.terrain;
            std::atomic<uint64_t>* cutCount = &m_chunksCut;
            Rebuild r;
            r.tile = name;
            r.chunk = i;
            r.startedAt = m_frame;
            r.job = m_pool->submit([terrain, chunk, cells, step, cutCount] {
                ChunkMesh m;
                cut(*terrain, chunk, cells, step, m);
                ++*cutCount;
                return m;
            });
            m_rebuilds.push_back(std::move(r));
            ++started;
        }
    }
}

void TerrainStream::clear() {
    m_streamer.clear(); // unload() for each: tileOut, loads and re-cuts cancelled
    m_loads.clear();
    m_rebuilds.clear();
    m_tiles.clear();
}

const Terrain* TerrainStream::tileAt(float x, float z) const {
    const int tx = static_cast<int>(std::floor(x / m_config.tileSize)), tz = static_cast<int>(std::floor(z / m_config.tileSize));
    const auto it = m_tiles.find(tileName(tx, tz));
    return it == m_tiles.end() ? nullptr : it->second.terrain.get();
}

bool TerrainStream::heightAt(float x, float z, float& height) const {
    const Terrain* t = tileAt(x, z);
    if (!t) return false;
    height = t->heightAt(x, z);
    return true;
}

bool TerrainStream::normalAt(float x, float z, glm::vec3& normal) const {
    const Terrain* t = tileAt(x, z);
    if (!t) return false;
    normal = t->normalAt(x, z);
    return true;
}

std::vector<std::string> TerrainStream::loaded() const {
    std::vector<std::string> out;
    out.reserve(m_tiles.size());
    for (const auto& [name, t] : m_tiles) out.push_back(name);
    return out;
}

} // namespace khy
