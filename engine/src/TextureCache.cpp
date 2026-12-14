#include "khy/TextureCache.h"

#include "khy/Ktx2.h"
#include "khy/Log.h"
#include "khy/Platform.h"
#include "khy/RuntimeFolder.h"
#include "khy/TextureCompress.h"

#include <condition_variable>
#include <cstdio>
#include <cstdlib>
#include <deque>
#include <filesystem>
#include <fstream>
#include <mutex>
#include <system_error>
#include <thread>
#include <utility>

namespace khy::texcache {

namespace {

namespace fs = std::filesystem;

struct Job {
    std::string path;
    std::vector<uint8_t> rgba;
    uint32_t width = 0, height = 0;
    bool srgb = true;
};

// Never destroyed: the worker is detached and may still be cooking while the
// process exits; it must not find its queue gone.
struct State {
    std::mutex mutex;
    std::condition_variable wake, idle;
    std::deque<Job> jobs;
    size_t queuedBytes = 0;
    size_t running = 0;
    bool started = false;
};

State& state() {
    static State* s = new State;
    return *s;
}

// Raw pixels waiting at most: four 4096x4096 images.
constexpr size_t kMaxQueuedBytes = size_t(256) << 20;

void cook(const Job& job) {
    std::error_code ec;
    fs::create_directories(fs::path(job.path).parent_path(), ec);
    const ktx2::Image image = cookBc7(job.rgba.data(), job.width, job.height, job.srgb, 1);
    const std::vector<uint8_t> bytes = ktx2::write(image);
    const std::string tmp = job.path + ".tmp" + std::to_string(reinterpret_cast<uintptr_t>(&job) & 0xFFFFFF);
    {
        std::ofstream out(tmp, std::ios::binary);
        out.write(reinterpret_cast<const char*>(bytes.data()), static_cast<std::streamsize>(bytes.size()));
        if (!out) {
            fs::remove(tmp, ec);
            return;
        }
    }
    fs::rename(tmp, job.path, ec);
    if (ec) fs::remove(tmp, ec);
}

[[noreturn]] void worker() { // a detached thread for the life of the process
    State& s = state();
    for (;;) {
        Job job;
        {
            std::unique_lock<std::mutex> lock(s.mutex);
            s.wake.wait(lock, [&] { return !s.jobs.empty(); });
            job = std::move(s.jobs.front());
            s.jobs.pop_front();
            s.queuedBytes -= job.rgba.size();
            ++s.running;
        }
        cook(job);
        {
            std::lock_guard<std::mutex> lock(s.mutex);
            --s.running;
        }
        s.idle.notify_all();
    }
}

} // namespace

std::string folder() {
    if (const char* v = std::getenv("KHY_TEXTURE_CACHE"); v && *v) return std::string(v) == "0" ? std::string() : std::string(v);
    const std::string base = platform::userCacheDir();
    if (base.empty()) return std::string();
    const std::string own = exportedCacheName(); // an exported game has caches of its own (khy/RuntimeFolder.h)
    return base + "/khymera-engine" + (own.empty() ? std::string() : "/" + own) + "/textures";
}

std::string pathFor(const std::string& dir, uint64_t sourceHash, bool srgb) {
    // G109: the name carries the cook's version (kCookVersion). The key was the image bytes only, so a file cooked by an
    // older mip builder (before cut-out alpha kept its coverage in every mip) stayed in use for ever: far leaf crowns
    // read bare on a PC whose cache pre-dates that. Bump kCookVersion whenever the mip chain or the encoder changes.
    constexpr int kCookVersion = 2;
    char name[48];
    std::snprintf(name, sizeof name, "%016llx-m%d%s.ktx2", static_cast<unsigned long long>(sourceHash), kCookVersion, srgb ? "" : "-linear");
    return (fs::path(dir) / name).string();
}

bool cookLater(const std::string& path, std::vector<uint8_t> rgba, uint32_t width, uint32_t height, bool srgb) {
    State& s = state();
    {
        std::lock_guard<std::mutex> lock(s.mutex);
        if (s.queuedBytes + rgba.size() > kMaxQueuedBytes) return false;
        for (const Job& j : s.jobs)
            if (j.path == path) return true; // the same image twice in one start
        if (!s.started) {
            s.started = true;
            std::thread(worker).detach();
        }
        s.queuedBytes += rgba.size();
        s.jobs.push_back(Job{ path, std::move(rgba), width, height, srgb });
    }
    s.wake.notify_one();
    return true;
}

void finish() {
    State& s = state();
    std::unique_lock<std::mutex> lock(s.mutex);
    s.idle.wait(lock, [&] { return s.jobs.empty() && s.running == 0; });
}

size_t pending() {
    State& s = state();
    std::lock_guard<std::mutex> lock(s.mutex);
    return s.jobs.size() + s.running;
}

} // namespace khy::texcache
