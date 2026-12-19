#include "khy/modules/ThumbnailModule.h"

#include "../ThumbnailGpu.h"
#include "khy/Application.h"
#include "khy/Log.h"
#include "khy/modules/ModelModule.h"

#include <glm/gtc/matrix_transform.hpp>

#include <stb_image.h>
#include <stb_image_write.h> // the implementation is in engine/third_party_impl/stb_image_write.cpp

#include <algorithm>
#include <array>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <system_error>

namespace khy {

namespace {
constexpr size_t kTileBytes = size_t(ThumbnailModule::kTile) * ThumbnailModule::kTile * 4;
// A tile as drawn: the scene's HDR format, four half floats per pixel.
constexpr size_t kHdrTileBytes = kTileBytes * 2;
// A cached picture nobody has looked at for this many frames isn't worth
// a tile any more (it's still on disk).
constexpr uint64_t kStaleFrames = 120;
} // namespace

ThumbnailModule::ThumbnailModule() : ThumbnailModule(Settings{}) {}
ThumbnailModule::ThumbnailModule(const Settings& s) : settings(s) {}
ThumbnailModule::~ThumbnailModule() {
    // shutdown() normally ran; this only makes sure the thread never outlives us.
    {
        std::lock_guard<std::mutex> lock(m_mutex);
        m_stop = true;
    }
    m_wake.notify_all();
    if (m_worker.joinable()) m_worker.join();
}

std::vector<ModuleDependency> ThumbnailModule::dependencies() const {
    return { { typeid(ModelModule), true, "thumbnails are drawn with its lit pipeline" } };
}

void ThumbnailModule::init(Application& app) {
    m_app = &app;
    m_models = app.getModule<ModelModule>();
    settings.rendersPerFrame = std::max(1, settings.rendersPerFrame);
    settings.uploadsPerFrame = std::max(1, settings.uploadsPerFrame);
    if (settings.cacheRoot.empty()) settings.cacheRoot = defaultThumbnailCacheRoot();
    if (settings.diskCache && settings.cacheRoot.empty())
        log::get(name())->warn("No cache folder (set KHY_THUMBNAIL_CACHE or HOME): thumbnails will be made again every run");
    createGpu();
    if (m_unavailable.empty()) {
        log::get(name())->info("Thumbnails: {} px, {} in the atlas, cache {}", kTile, m_slots.capacity(),
                               settings.diskCache && !settings.cacheRoot.empty() ? settings.cacheRoot : "off");
    }
    m_worker = std::thread([this] { workerLoop(); });
}

// ------------------------------------------------------------------ GPU

void ThumbnailModule::createGpu() {
    for (auto& pending : m_pendingReadback) pending.clear();
    // A small studio: a warm key light from the upper left, a cool fill
    // from the right, generous ambient; no shadows (there is no floor).
    Lighting light;
    light.shadowsEnabled = false;
    light.toneMapper = m_app->lighting().toneMapper; // thumbnails match the game's look
    light.ambientColor = glm::vec3(0.32f, 0.33f, 0.36f);
    light.lights[0].enabled = true;
    light.lights[0].isDirectional = true;
    light.lights[0].direction = glm::normalize(glm::vec3(0.6f, -0.8f, -0.5f));
    light.lights[0].color = glm::vec3(1.0f, 0.97f, 0.9f);
    light.lights[0].intensity = 1.1f;
    light.lights[1].enabled = true;
    light.lights[1].isDirectional = true;
    light.lights[1].direction = glm::normalize(glm::vec3(-0.8f, -0.2f, -0.4f));
    light.lights[1].color = glm::vec3(0.75f, 0.82f, 1.0f);
    light.lights[1].intensity = 0.35f;
    std::string why;
    m_gpu = ThumbnailGpu::make(*m_app, kTile, kAtlas, uint32_t(settings.rendersPerFrame), uint32_t(settings.uploadsPerFrame), kFrames, light, &why);
    if (!m_gpu) {
        // G939: say why, once; get() and turntable() then answer Failed with this instead of waiting for ever.
        m_unavailable = why.empty() ? std::string("no thumbnails: the GPU side could not be made") : why;
        log::get(name())->warn("{}", m_unavailable);
        return;
    }
    m_turnGpu = ThumbnailGpu::make(*m_app, kTurnTile, kTurnTile, 1, 1, kFrames, light, &why);
    if (!m_turnGpu) log::get(name())->warn("no turntable previews: {}", why);
}

void ThumbnailModule::destroyGpu() {
    m_turnGpu.reset();
    m_gpu.reset();
}

// ------------------------------------------------------------ requests

ThumbnailModule::View ThumbnailModule::get(const std::string& path, const std::string& pack, const std::function<ModelLoadOptions()>& options) {
    View v;
    if (!m_unavailable.empty()) {
        v.state = State::Failed;
        v.error = &m_unavailable;
        return v;
    }
    Entry& e = m_entries[path];
    e.wanted = m_frame;
    if (e.state == State::Ready) {
        const int slot = m_slots.find(path);
        if (slot >= 0) {
            m_slots.touch(slot, m_frame);
            const ThumbnailTileRect r = thumbnailTileRect(slot, kAtlas, kTile);
            v.state = State::Ready;
            v.texture = m_gpu->atlasTexture();
            v.uv0 = r.uv0;
            v.uv1 = r.uv1;
            return v;
        }
        e.state = State::Missing; // its tile went to something else: fetch it again (from disk)
    }
    if (e.state == State::Missing) {
        e.state = State::Working;
        {
            std::lock_guard<std::mutex> lock(m_mutex);
            m_queue.push_back({ path, pack, options ? options() : ModelLoadOptions{} });
        }
        m_wake.notify_one();
    }
    v.state = e.state;
    if (e.state == State::Failed || e.state == State::NoMesh) v.error = &e.error;
    return v;
}

bool ThumbnailModule::boxOf(const std::string& path, glm::vec3& lo, glm::vec3& hi) const {
    const auto it = m_entries.find(path);
    if (it == m_entries.end() || !it->second.boxed) return false;
    lo = it->second.lo;
    hi = it->second.hi;
    return true;
}

ThumbnailModule::View ThumbnailModule::turntable(const std::string& path, const std::function<ModelLoadOptions()>& options, float yawDeg,
                                                 float pitchDeg) {
    View v;
    if (!m_unavailable.empty() || !m_turnGpu) {
        v.state = State::Failed;
        v.error = &m_unavailable;
        return v;
    }
    if (m_turn.path != path) {
        dropTurn();
        m_turn.path = path;
    }
    m_turn.wanted = m_frame;
    m_turn.yaw = yawDeg;
    m_turn.pitch = pitchDeg;
    if (!m_turn.error.empty()) {
        v.state = m_turn.noMesh ? State::NoMesh : State::Failed;
        v.error = &m_turn.error;
        return v;
    }
    if (!m_turn.model && !m_turn.loading) {
        m_turn.loading = true;
        {
            std::lock_guard<std::mutex> lock(m_mutex);
            m_queue.push_back({ path, std::string(), options ? options() : ModelLoadOptions{}, true });
        }
        m_wake.notify_one();
    }
    if (m_turn.model && m_turnShown) {
        v.state = State::Ready;
        v.texture = m_turnGpu->atlasTexture();
        return v;
    }
    v.state = State::Working;
    return v;
}

void ThumbnailModule::dropTurn() {
    if (m_turn.model && m_models) m_models->unload(m_turn.model); // its buffers are freed once this frame is done
    m_turn = Turn{};
    m_turnShown = false;
}

std::string ThumbnailModule::pictureFile(const std::string& path, const std::string& pack, const std::function<ModelLoadOptions()>& options) {
    if (const auto it = m_files.find(path); it != m_files.end()) return it->second;
    const std::string file = thumbnailCacheFile(settings.diskCache ? settings.cacheRoot : std::string(), pack, path);
    std::error_code ec;
    if (!file.empty() && std::filesystem::is_regular_file(file, ec) && std::filesystem::file_size(file, ec) > 0) {
        m_files.emplace(path, file);
        return file;
    }
    get(path, pack, options); // drawn (or read) and written to that file in a frame or two
    return {};
}

std::string ThumbnailModule::pictureFileOf(const std::string& key, const ModelData& model) {
    if (const auto it = m_files.find(key); it != m_files.end()) return it->second;
    if (!m_unavailable.empty() || settings.cacheRoot.empty()) return {};
    std::error_code ec;
    const auto made = m_made.find(key);
    if (made == m_made.end()) {
        const std::string file =
            (std::filesystem::path(settings.cacheRoot) / "_made" / (std::to_string(std::hash<std::string>{}(key)) + ".png")).string();
        std::filesystem::create_directories(std::filesystem::path(file).parent_path(), ec);
        std::filesystem::remove(file, ec); // last run's: drawn again (the model may have changed)
        m_made.emplace(key, file);
        Entry& e = m_entries[key];
        e.state = State::Working;
        e.wanted = m_frame;
        Loaded l;
        l.path = key;
        l.model = std::make_unique<ModelData>(model);
        l.cacheFile = file;
        std::lock_guard<std::mutex> lock(m_mutex);
        m_done.push_back(std::move(l));
        return {};
    }
    m_entries[key].wanted = m_frame; // still wanted: not dropped as scrolled away
    if (std::filesystem::is_regular_file(made->second, ec) && std::filesystem::file_size(made->second, ec) > 0) {
        m_files.emplace(key, made->second);
        return made->second;
    }
    return {};
}

void ThumbnailModule::failed(const std::string& path, const std::string& why) {
    Entry& e = m_entries[path];
    e.state = State::Failed;
    e.error = why;
    log::get(name())->warn("No thumbnail for '{}': {}", path, why);
}

ThumbnailModule::Stats ThumbnailModule::stats() const {
    Stats s;
    for (const auto& [path, e] : m_entries) {
        if (e.state == State::Ready) ++s.ready;
        else if (e.state == State::Working) ++s.working;
        else if (e.state == State::Failed) ++s.failed;
    }
    std::lock_guard<std::mutex> lock(m_mutex);
    s.rendered = m_rendered;
    s.fromDisk = m_fromDisk;
    s.written = m_written;
    return s;
}

// --------------------------------------------------------------- worker

void ThumbnailModule::workerLoop() {
    for (;;) {
        const std::string cacheRoot = settings.diskCache ? settings.cacheRoot : std::string();
        Job job;
        WriteJob write;
        bool haveWrite = false;
        {
            std::unique_lock<std::mutex> lock(m_mutex);
            m_wake.wait(lock, [&] { return m_stop || !m_queue.empty() || !m_writes.empty(); });
            if (!m_writes.empty()) {
                write = std::move(m_writes.front());
                m_writes.pop_front();
                haveWrite = true;
            } else if (m_stop) {
                return; // every write is done
            } else {
                // Newest request first: what's on screen now.
                job = std::move(m_queue.back());
                m_queue.pop_back();
            }
        }
        if (haveWrite) {
            namespace fs = std::filesystem;
            std::error_code ec;
            fs::create_directories(fs::path(write.file).parent_path(), ec);
            if (!ec && !write.text.empty()) { // a picture's box: one line beside it
                std::ofstream box(write.file, std::ios::binary | std::ios::trunc);
                box << write.text << '\n';
                if (!box) log::get(name())->warn("Can't write thumbnail box '{}'", write.file);
                continue;
            }
            if (ec) {
                log::get(name())->warn("Can't create thumbnail cache folder for '{}': {}", write.file, ec.message());
            } else if (const std::string part = write.file + ".part"; // renamed once whole: a game's UI never reads half a file
                       !stbi_write_png(part.c_str(), kTile, kTile, 4, write.rgba.data(), kTile * 4) || (fs::rename(part, write.file, ec), ec)) {
                log::get(name())->warn("Can't write thumbnail '{}'", write.file);
            } else {
                std::lock_guard<std::mutex> lock(m_mutex);
                ++m_written;
            }
            continue;
        }

        const std::string& path = job.path;
        Loaded out;
        out.path = path;
        out.turn = job.turn;
        const std::string cacheFile = job.turn ? std::string() : thumbnailCacheFile(cacheRoot, job.pack, path); // a turn is never saved
        out.cacheFile = cacheFile;
        bool haveCached = false;
        if (!cacheFile.empty() && std::filesystem::exists(cacheFile)) {
            int w = 0, h = 0, n = 0;
            if (stbi_uc* px = stbi_load(cacheFile.c_str(), &w, &h, &n, 4)) {
                if (w == kTile && h == kTile) {
                    out.rgba.assign(px, px + kTileBytes);
                    haveCached = true;
                } else {
                    log::get(name())->warn("Thumbnail cache '{}' is {}x{}, not {}x{}: making it again", cacheFile, w, h, kTile, kTile);
                }
                stbi_image_free(px);
            } else {
                log::get(name())->warn("Thumbnail cache '{}' can't be read ({}): making it again", cacheFile, stbi_failure_reason());
            }
        }
        if (haveCached) {
            // Its box beside it; a picture from before there were boxes (G926) is drawn again once, so the list learns its size.
            std::ifstream box(cacheFile + ".box", std::ios::binary);
            std::string text;
            std::getline(box, text);
            out.boxed = readThumbnailBox(text, out.lo, out.hi);
            if (!out.boxed) {
                haveCached = false;
                out.rgba.clear();
            }
        }
        if (!haveCached) {
            try {
                job.options.loadAnimations = false; // a picture needs no clips (and they're most of the load time)
                job.options.allowNoMeshes = true;   // an animation-only file isn't an error, just has no picture
                out.model = std::make_unique<ModelData>(loadModel(path, job.options));
            } catch (const std::exception& ex) {
                out.error = ex.what();
            }
        }
        std::lock_guard<std::mutex> lock(m_mutex);
        m_done.push_back(std::move(out));
    }
}

// --------------------------------------------------------------- frame

void ThumbnailModule::prepass(const PrepassContext& ctx) {
    if (!m_unavailable.empty() || !m_gpu) return;
    rhi::CommandList& list = *ctx.list;
    const uint32_t f = ctx.frameIndex % kFrames;

    // 1. This frame slot's last renders are read back (its fence was
    //    waited on): tone mapped here, then into the atlas below like a
    //    cached picture, and to the worker to save.
    if (!m_pendingReadback[f].empty()) {
        std::vector<uint16_t> all(size_t(kHdrTileBytes / 2) * m_pendingReadback[f].size());
        m_gpu->readBack(f, all.data(), m_pendingReadback[f].size());
        const PostParams post; // AgX at exposure 1, no look: the cache is shared by every game
        {
            std::lock_guard<std::mutex> lock(m_mutex);
            for (const Readback& rb : m_pendingReadback[f]) {
                Loaded l;
                l.path = rb.path;
                l.cacheFile = rb.cacheFile;
                l.rendered = true;
                l.rgba.resize(size_t(kTileBytes));
                thumbnailToDisplay(all.data() + size_t(kHdrTileBytes / 2) * rb.index, size_t(kTile) * kTile, post, l.rgba.data());
                if (!rb.cacheFile.empty()) m_writes.push_back(WriteJob{ rb.cacheFile, l.rgba, {} });
                m_done.push_front(std::move(l));
            }
        }
        m_wake.notify_one();
        m_pendingReadback[f].clear();
    }

    // 2. What the worker finished, within this frame's budget.
    std::vector<Loaded> uploads, renders, turns;
    {
        std::lock_guard<std::mutex> lock(m_mutex);
        std::deque<Loaded> keep;
        while (!m_done.empty()) {
            Loaded l = std::move(m_done.front());
            m_done.pop_front();
            if (l.turn) {
                turns.push_back(std::move(l));
                continue;
            }
            const bool failed = !l.error.empty() || (l.rgba.empty() && !l.model); // reported below, outside the budget
            if (!failed && !l.rgba.empty() && int(uploads.size()) < settings.uploadsPerFrame) {
                uploads.push_back(std::move(l));
            } else if (failed || (l.model && int(renders.size()) < settings.rendersPerFrame)) {
                renders.push_back(std::move(l));
            } else {
                keep.push_back(std::move(l));
            }
        }
        m_done.swap(keep);
    }

    auto tileFor = [&](const std::string& path) -> int {
        std::string evicted;
        const int slot = m_slots.acquire(path, m_frame, &evicted);
        if (!evicted.empty()) {
            auto it = m_entries.find(evicted);
            if (it != m_entries.end() && it->second.state == State::Ready) it->second.state = State::Missing;
        }
        return slot;
    };
    auto requeue = [&](Loaded&& l) {
        std::lock_guard<std::mutex> lock(m_mutex);
        m_done.push_front(std::move(l));
    };

    // 3. Cached pictures: into the upload buffer, then into their tiles.
    std::vector<uint8_t> staging;
    std::vector<ThumbnailGpu::TileCopy> copies;
    for (Loaded& l : uploads) {
        Entry& e = m_entries[l.path];
        if (l.boxed) { // known from now on, shown or not
            e.lo = l.lo;
            e.hi = l.hi;
            e.boxed = true;
        }
        if (m_frame > e.wanted + kStaleFrames) { // scrolled away long ago: leave it on disk
            e.state = State::Missing;
            continue;
        }
        const int slot = tileFor(l.path);
        if (slot < 0) { requeue(std::move(l)); continue; }
        const uint32_t index = uint32_t(copies.size());
        staging.resize(size_t(kTileBytes) * (index + 1));
        std::memcpy(staging.data() + size_t(kTileBytes) * index, l.rgba.data(), size_t(kTileBytes));
        const ThumbnailTileRect r = thumbnailTileRect(slot, kAtlas, kTile);
        copies.push_back({ r.x, r.y });
        e.state = State::Ready;
        if (l.rendered) continue; // counted when it was drawn
        std::lock_guard<std::mutex> lock(m_mutex);
        ++m_fromDisk;
    }
    m_gpu->uploadTiles(list, f, staging.data(), copies.data(), copies.size());

    // 4. Models: render each into the scratch target and copy it to the
    //    readback buffer (tone mapped, put in its tile and saved two frames
    //    from now, step 1).
    const Application& app = *m_app;
    for (Loaded& l : renders) {
        if (!l.error.empty() || !l.model) {
            failed(l.path, l.error.empty() ? "nothing to draw" : l.error);
            continue;
        }
        if (l.model->meshes.empty() || l.model->triangleCount() == 0) {
            Entry& e = m_entries[l.path];
            e.state = State::NoMesh;
            e.error = "the file has no mesh (an animation?)";
            continue;
        }
        const glm::mat4 framing = thumbnailFraming(l.model->boundsMin, l.model->boundsMax);
        {
            Entry& e = m_entries[l.path];
            e.lo = glm::min(l.model->boundsMin, l.model->boundsMax);
            e.hi = glm::max(l.model->boundsMin, l.model->boundsMax);
            e.boxed = true;
            if (!l.cacheFile.empty()) {
                std::lock_guard<std::mutex> lock(m_mutex);
                m_writes.push_back(WriteJob{ l.cacheFile + ".box", {}, thumbnailBoxText(e.lo, e.hi) });
            }
            m_wake.notify_one();
        }
        const ModelModule::ModelId id = m_models->add(std::move(*l.model), "thumbnail:" + l.path, true);
        if (!id) {
            m_slots.release(l.path);
            failed(l.path, "the model couldn't be uploaded");
            continue;
        }

        const uint32_t index = uint32_t(m_pendingReadback[f].size());
        const rhi::BindGroup lighting = m_gpu->lightingGroup();
        m_gpu->renderTile(list, f, index, [&](rhi::CommandList& tile) {
            m_models->drawStandalone(tile, id, framing, lighting, app.shadowMapGroup(), app.defaultTextureGroup());
        });
        m_models->unload(id); // its buffers are freed once this frame is done

        {
            std::lock_guard<std::mutex> lock(m_mutex);
            ++m_rendered;
        }
        m_pendingReadback[f].push_back({ l.path, l.cacheFile, index });
    }
    // 5. The turntable (the Inspector's model preview), with its own bigger target: last time's render read back, tone
    //    mapped and shown; its model kept loaded and drawn again whenever the angle changed; let go once nobody looks.
    if (m_turnGpu) {
        if (m_turnPending[f]) {
            m_turnPending[f] = false;
            const size_t pixels = size_t(kTurnTile) * kTurnTile;
            std::vector<uint16_t> hdr(pixels * 4);
            m_turnGpu->readBack(f, hdr.data(), 1);
            std::vector<uint8_t> rgba(pixels * 4);
            thumbnailToDisplay(hdr.data(), pixels, PostParams{}, rgba.data());
            const ThumbnailGpu::TileCopy at{ 0, 0 };
            m_turnGpu->uploadTiles(list, f, rgba.data(), &at, 1);
            m_turnShown = m_turn.model != 0;
        }
        for (Loaded& l : turns) {
            if (l.path != m_turn.path || !m_turn.loading) continue; // asked for another model since
            m_turn.loading = false;
            if (!l.error.empty() || !l.model || l.model->meshes.empty() || l.model->triangleCount() == 0) {
                m_turn.noMesh = l.error.empty();
                m_turn.error = l.error.empty() ? "the file has no mesh (an animation?)" : l.error;
                continue;
            }
            m_turn.framing = thumbnailFraming(l.model->boundsMin, l.model->boundsMax);
            m_turn.model = m_models->add(std::move(*l.model), "thumbnail-turn:" + l.path, true);
            if (!m_turn.model) m_turn.error = "the model couldn't be uploaded";
        }
        if (!m_turn.path.empty() && m_frame > m_turn.wanted + kStaleFrames) dropTurn();
        bool drew = false;
        if (m_turn.model && (m_turn.yaw != m_turn.drawnYaw || m_turn.pitch != m_turn.drawnPitch)) {
            const glm::mat4 turn = glm::rotate(glm::mat4(1.0f), glm::radians(m_turn.pitch), glm::vec3(1.0f, 0.0f, 0.0f)) *
                                   glm::rotate(glm::mat4(1.0f), glm::radians(m_turn.yaw), glm::vec3(0.0f, 1.0f, 0.0f));
            const glm::mat4 world = turn * m_turn.framing;
            const rhi::BindGroup lighting = m_turnGpu->lightingGroup();
            const uint32_t model = m_turn.model;
            m_turnGpu->renderTile(list, f, 0, [&](rhi::CommandList& tile) {
                m_models->drawStandalone(tile, model, world, lighting, app.shadowMapGroup(), app.defaultTextureGroup());
            });
            m_turnPending[f] = drew = true;
            m_turn.drawnYaw = m_turn.yaw;
            m_turn.drawnPitch = m_turn.pitch;
        }
        m_turnGpu->endFrame(list, drew);
    }
    m_gpu->endFrame(list, !m_pendingReadback[f].empty());
}

void ThumbnailModule::shutdown() {
    if (m_gpu) {
        // Save what was rendered but not yet read back.
        m_gpu->waitIdle();
        for (uint32_t f = 0; f < kFrames; ++f) {
            if (m_pendingReadback[f].empty()) continue;
            std::vector<uint16_t> all(size_t(kHdrTileBytes / 2) * m_pendingReadback[f].size());
            m_gpu->readBack(f, all.data(), m_pendingReadback[f].size());
            std::lock_guard<std::mutex> lock(m_mutex);
            for (const Readback& rb : m_pendingReadback[f]) {
                if (rb.cacheFile.empty()) continue;
                WriteJob job{ rb.cacheFile, std::vector<uint8_t>(size_t(kTileBytes)), {} };
                thumbnailToDisplay(all.data() + size_t(kHdrTileBytes / 2) * rb.index, size_t(kTile) * kTile, PostParams{}, job.rgba.data());
                m_writes.push_back(std::move(job));
            }
            m_pendingReadback[f].clear();
        }
    }
    {
        std::lock_guard<std::mutex> lock(m_mutex);
        m_stop = true;
        m_queue.clear();
    }
    m_wake.notify_all();
    if (m_worker.joinable()) m_worker.join(); // after the last PNG is written
    if (m_gpu) {
        m_gpu->waitIdle();
        destroyGpu();
    }
}

} // namespace khy
