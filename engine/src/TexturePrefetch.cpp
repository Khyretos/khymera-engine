// Texture prefetch (khy/TexturePrefetch.h): the last start's textures read and decoded on workers.
#include "khy/Parse.h"
#include "khy/TexturePrefetch.h"
#include "khy/CookedFile.h"
#include "khy/Hash.h"
#include "khy/Isolation.h"
#include "khy/Log.h"
#include "khy/ModelCache.h"
#include "khy/TextureMips.h"

// The implementation is in engine/third_party_impl/stb_image.cpp.
#include <stb_image.h>

#include <algorithm>
#include <chrono>
#include <condition_variable>
#include <cstdio>
#include <cstdlib>
#include <deque>
#include <filesystem>
#include <memory>
#include <mutex>
#include <thread>
#include <unordered_map>
#include <unordered_set>

namespace khy::texprefetch {
namespace {

namespace fs = std::filesystem;

constexpr size_t kMaxList = 128; // textures in a list (a start that asked for more keeps its first ones)

struct Entry {
    enum class State { Queued, Running, Done, Failed } state = State::Queued;
    std::string path;
    std::vector<uint8_t> bytes, rgba;
    uint32_t width = 0, height = 0;
    bool wantMips = false, srgb = true; // queueWithMips: the worker makes the chain too
    Mips mips;
};

struct Prefetch {
    std::mutex mutex;
    std::condition_variable changed;
    std::unordered_map<std::string, std::unique_ptr<Entry>> entries;
    std::deque<std::string> queue;
    std::vector<std::string> asked; // this start's decodes, in order (the next list)
    std::unordered_set<std::string> askedSet;
    bool recording = false, stopping = false;
    std::vector<std::thread> workers;
    int queued = 0, served = 0;
    double waitedMs = 0.0;
    ~Prefetch() { // a program that ends while workers still run: they finish the texture they are on
        {
            std::lock_guard<std::mutex> lock(mutex);
            stopping = true;
        }
        for (std::thread& t : workers)
            if (t.joinable()) t.join();
    }
};

Prefetch& state() {
    static Prefetch p;
    return p;
}

bool decode(Entry& e) {
    if (!cooked::readAssetFile(e.path, e.bytes, nullptr)) return false;
    int w = 0, h = 0, channels = 0;
    stbi_uc* pixels = stbi_load_from_memory(e.bytes.data(), static_cast<int>(e.bytes.size()), &w, &h, &channels, 4);
    if (!pixels) return false;
    e.rgba.assign(pixels, pixels + size_t(w) * size_t(h) * 4);
    stbi_image_free(pixels);
    e.width = static_cast<uint32_t>(w);
    e.height = static_cast<uint32_t>(h);
    if (e.wantMips) {
        e.mips.srgb = e.srgb;
        e.mips.levels = buildMipChainRgba8(e.rgba.data(), e.width, e.height, e.srgb, e.mips.chain);
    }
    return true;
}

void workerLoop() {
    Prefetch& p = state();
    for (;;) {
        Entry* e = nullptr;
        {
            std::lock_guard<std::mutex> lock(p.mutex);
            while (!p.stopping && !p.queue.empty()) {
                const auto it = p.entries.find(p.queue.front());
                p.queue.pop_front();
                if (it != p.entries.end() && it->second->state == Entry::State::Queued) {
                    e = it->second.get();
                    e->state = Entry::State::Running;
                    break;
                }
            }
            if (!e) return;
        }
        bool ok = false;
        try {
            ok = decode(*e);
        } catch (...) {
            ok = false; // Texture::loadFile decodes it again and reports the error the usual way
        }
        {
            std::lock_guard<std::mutex> lock(p.mutex);
            e->state = ok ? Entry::State::Done : Entry::State::Failed;
        }
        p.changed.notify_all();
    }
}

int workerCount() {
    const char* v = std::getenv("KHY_TEXTURE_PREFETCH");
    if (v && *v) return std::max(0, khy::toInt(v));
    return std::max(1, static_cast<int>(std::thread::hardware_concurrency()) / 2);
}

void noteLocked(Prefetch& p, const std::string& path) {
    if (p.recording && p.asked.size() < kMaxList && p.askedSet.insert(path).second) p.asked.push_back(path);
}

} // namespace

int queueWithMips(const std::vector<std::string>& files, bool mips, bool srgb); // queue's and queueWithMips' work

std::string listFile(const std::string& game) {
    if (workerCount() == 0) return {};
    const std::string dir = modelcache::folder();
    if (dir.empty()) return {};
    char name[48];
    std::snprintf(name, sizeof name, "start-%016llx.textures", static_cast<unsigned long long>(hash64(game.data(), game.size())));
    return (fs::path(dir) / name).string();
}

int start(const std::string& file) {
    Prefetch& p = state();
    {
        std::lock_guard<std::mutex> lock(p.mutex);
        p.recording = !file.empty();
        p.queued = p.served = 0;
        p.waitedMs = 0.0;
    }
    if (file.empty()) return 0;
    isolation::ifstream in(file);
    if (!in) return 0;
    std::vector<std::string> paths;
    for (std::string line; std::getline(in, line) && paths.size() < kMaxList;)
        if (!line.empty()) paths.push_back(line);
    if (paths.empty()) return 0;
    {
        std::lock_guard<std::mutex> lock(p.mutex);
        for (const std::string& path : paths) {
            if (p.entries.count(path)) continue;
            auto e = std::make_unique<Entry>();
            e->path = path;
            p.entries[path] = std::move(e);
            p.queue.push_back(path);
        }
        p.queued = static_cast<int>(p.queue.size());
    }
    const int threads = std::min<int>(workerCount(), static_cast<int>(paths.size()));
    for (int i = 0; i < threads; ++i) p.workers.emplace_back(workerLoop);
    log::get("Textures")->info("prefetching {} texture(s) of the last start on {} thread(s) (KHY_TEXTURE_PREFETCH=0: off)", paths.size(), threads);
    return static_cast<int>(paths.size());
}

int queue(const std::vector<std::string>& files) { return queueWithMips(files, false, true); }

int queueWithMips(const std::vector<std::string>& files, bool srgb) { return queueWithMips(files, true, srgb); }

int queueWithMips(const std::vector<std::string>& files, bool mips, bool srgb) {
    const int most = workerCount();
    if (most == 0 || files.empty()) return 0;
    Prefetch& p = state();
    int added = 0;
    {
        std::lock_guard<std::mutex> lock(p.mutex);
        p.stopping = false; // new work asked for after an earlier start's list was finished (finishStart stops its rest)
        for (const std::string& path : files) {
            if (path.empty() || p.entries.count(path)) continue;
            auto e = std::make_unique<Entry>();
            e->path = path;
            e->wantMips = mips;
            e->srgb = srgb;
            p.entries[path] = std::move(e);
            p.queue.push_back(path);
            ++added;
        }
    }
    // Workers leave once the queue is empty: new ones for these (the old ones are joined when the program ends).
    const int threads = std::min(most, added);
    for (int i = 0; i < threads; ++i) p.workers.emplace_back(workerLoop);
    return added;
}

bool take(const std::string& path, std::vector<uint8_t>& bytes, std::vector<uint8_t>& rgba, uint32_t& width, uint32_t& height) {
    return take(path, bytes, rgba, width, height, nullptr);
}

bool take(const std::string& path, std::vector<uint8_t>& bytes, std::vector<uint8_t>& rgba, uint32_t& width, uint32_t& height, Mips* mips) {
    if (mips) *mips = Mips{};
    Prefetch& p = state();
    std::unique_lock<std::mutex> lock(p.mutex);
    noteLocked(p, path);
    const auto it = p.entries.find(path);
    if (it == p.entries.end()) return false;
    Entry* e = it->second.get();
    if (e->state == Entry::State::Queued) { // not started: the caller is faster doing it now than waiting
        p.entries.erase(it);
        return false;
    }
    const auto waitFrom = std::chrono::steady_clock::now(); // determinism: ok (timing for the log only)
    p.changed.wait(lock, [e] { return e->state == Entry::State::Done || e->state == Entry::State::Failed; });
    p.waitedMs += std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - waitFrom).count();
    const bool ok = e->state == Entry::State::Done;
    if (ok) {
        ++p.served;
        bytes = std::move(e->bytes);
        rgba = std::move(e->rgba);
        width = e->width;
        height = e->height;
        if (mips && e->mips.levels > 0) *mips = std::move(e->mips);
    }
    p.entries.erase(path);
    return ok;
}

void note(const std::string& path) {
    Prefetch& p = state();
    std::lock_guard<std::mutex> lock(p.mutex);
    noteLocked(p, path);
}

int finishStart(const std::string& file) {
    Prefetch& p = state();
    std::vector<std::string> asked;
    int queued = 0, served = 0;
    double waitedMs = 0.0;
    {
        std::lock_guard<std::mutex> lock(p.mutex);
        if (!p.recording) return 0;
        queued = p.queued;
        served = p.served;
        waitedMs = p.waitedMs;
        p.recording = false;
        p.stopping = true; // queued ones nobody asked for are not started
        asked = std::move(p.asked);
        p.askedSet.clear();
    }
    for (std::thread& t : p.workers) t.join();
    {
        std::lock_guard<std::mutex> lock(p.mutex);
        p.workers.clear();
        p.entries.clear(); // decoded but never asked for: dropped
        p.queue.clear();
        p.stopping = false;
    }
    if (queued > 0)
        log::get("Textures")->info("texture prefetch: {} of {} texture(s) were read and decoded ahead; the loads waited {:.0f} ms on the workers",
                                   served, queued, waitedMs);
    if (file.empty() || asked.empty()) return 0;
    std::error_code ec;
    fs::create_directories(fs::path(file).parent_path(), ec);
    std::string text;
    for (const std::string& path : asked) text += path + "\n";
    if (!modelcache::writeAtomically(file, std::vector<uint8_t>(text.begin(), text.end()))) return 0;
    return static_cast<int>(asked.size());
}

} // namespace khy::texprefetch
