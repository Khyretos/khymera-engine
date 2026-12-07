#include "khy/StallSampler.h"

#include "khy/Log.h"
#include "khy/Platform.h"

#include <algorithm>
#include <cerrno>
#include <chrono>
#include <cstdlib>
#include <map>

#if defined(__linux__) && !defined(__ANDROID__) // Android has no backtrace() below API 33
#include <csignal>
#include <dlfcn.h>
#include <execinfo.h>
#include <pthread.h>
#define KHY_STALL_SAMPLER 1
#else
#define KHY_STALL_SAMPLER 0
#endif

namespace khy {

namespace {

using Clock = std::chrono::steady_clock;

int64_t nowNs() {
    return std::chrono::duration_cast<std::chrono::nanoseconds>(Clock::now().time_since_epoch()).count();
}

constexpr int kMaxFrames = 48;
constexpr int kKeyFrames = 8;       // frames that tell two stacks apart
constexpr size_t kMaxSamples = 16;  // per slow scope
constexpr size_t kMaxStacks = 64;
constexpr int kLoggedScopes = 20;

#if KHY_STALL_SAMPLER
// The handler runs on the watched thread; only the sampler thread sends the signal and reads these,
// one sample at a time, so a plain buffer and a flag are enough.
void* g_frames[kMaxFrames];
std::atomic<int> g_count{ 0 };
std::atomic<bool> g_done{ false };

void onSample(int, siginfo_t*, void*) {
    const int saved = errno;
    g_count.store(backtrace(g_frames, kMaxFrames), std::memory_order_relaxed);
    g_done.store(true, std::memory_order_release);
    errno = saved;
}

int sampleSignal() { return SIGRTMIN + 7; }

// "libwayland-client.so.0 wl_display_dispatch_queue_pending+0x52", or "demo+0x1a2b3" inside a module
// without exported names (addr2line -e demo 0x1a2b3).
std::string frameName(void* address) {
    Dl_info info{};
    char buf[96];
    if (dladdr(address, &info) == 0 || !info.dli_fname) {
        std::snprintf(buf, sizeof(buf), "%p", address);
        return buf;
    }
    std::string module = info.dli_fname;
    if (const size_t slash = module.find_last_of('/'); slash != std::string::npos) module = module.substr(slash + 1);
    const auto addr = reinterpret_cast<uintptr_t>(address);
    if (info.dli_sname && info.dli_saddr) {
        std::snprintf(buf, sizeof(buf), "+0x%zx", static_cast<size_t>(addr - reinterpret_cast<uintptr_t>(info.dli_saddr)));
        return module + " " + info.dli_sname + buf;
    }
    std::snprintf(buf, sizeof(buf), "+0x%zx", static_cast<size_t>(addr - reinterpret_cast<uintptr_t>(info.dli_fbase)));
    return module + buf;
}
#endif

} // namespace

StallSampler& StallSampler::get() {
    static StallSampler sampler;
    return sampler;
}

StallSampler::StallSampler() {
    const std::string env = platform::environment("KHY_STALL_SAMPLE");
    if (!env.empty()) setLimitMs(std::atof(env.c_str()));
}

StallSampler::~StallSampler() {
    m_stop.store(true);
    m_wake.notify_all();
    if (m_thread.joinable()) m_thread.join();
}

bool StallSampler::supported() { return KHY_STALL_SAMPLER != 0; }

void StallSampler::setLimitMs(double ms) {
    if (ms > 0.0 && !supported()) {
        log::get("Profiler")->warn("the stall sampler needs Linux for now: left off");
        ms = 0.0;
    }
    m_limitMs.store(std::max(0.0, ms), std::memory_order_relaxed);
    if (ms > 0.0) startThread();
}

void StallSampler::startThread() {
#if KHY_STALL_SAMPLER
    static std::once_flag once;
    std::call_once(once, [this] {
        struct sigaction action{};
        action.sa_sigaction = onSample;
        action.sa_flags = SA_SIGINFO | SA_RESTART;
        sigemptyset(&action.sa_mask);
        sigaction(sampleSignal(), &action, nullptr);
        // The first backtrace() loads libgcc, which allocates: do it here, not in the handler.
        void* warm[4];
        backtrace(warm, 4);
        m_thread = std::thread([this] { run(); });
    });
#endif
}

void StallSampler::begin(const char* name) {
#if KHY_STALL_SAMPLER
    if (m_target == 0) m_target = static_cast<uintptr_t>(pthread_self());
#endif
    m_name.store(name, std::memory_order_relaxed);
    m_beganNs.store(nowNs(), std::memory_order_relaxed);
    m_generation.fetch_add(1, std::memory_order_release); // odd: running
    m_watched.fetch_add(1, std::memory_order_relaxed);
    m_wake.notify_one();
}

void StallSampler::end() {
    const double ms = static_cast<double>(nowNs() - m_beganNs.load(std::memory_order_relaxed)) / 1.0e6;
    m_lastMs.store(ms, std::memory_order_relaxed);
    if (ms > limitMs()) m_slowScopes.fetch_add(1, std::memory_order_relaxed);
    m_generation.fetch_add(1, std::memory_order_release); // even: done
}

void StallSampler::run() {
#if KHY_STALL_SAMPLER
    uint64_t handled = 0;
    std::vector<std::vector<void*>> samples;
    while (!m_stop.load()) {
        const uint64_t g = m_generation.load(std::memory_order_acquire);
        if ((g & 1u) == 0 || g == handled || !enabled()) {
            std::unique_lock lock(m_wakeMutex);
            m_wake.wait_for(lock, std::chrono::milliseconds(50), [&] {
                const uint64_t now = m_generation.load(std::memory_order_acquire);
                return m_stop.load() || ((now & 1u) != 0 && now != handled);
            });
            continue;
        }
        handled = g;
        const char* name = m_name.load(std::memory_order_relaxed);
        const int64_t deadline = m_beganNs.load(std::memory_order_relaxed) + static_cast<int64_t>(limitMs() * 1.0e6);
        std::this_thread::sleep_until(Clock::time_point(std::chrono::nanoseconds(deadline)));
        samples.clear();
        while (m_generation.load(std::memory_order_acquire) == g && samples.size() < kMaxSamples && !m_stop.load()) {
            g_done.store(false, std::memory_order_relaxed);
            if (pthread_kill(static_cast<pthread_t>(m_target), sampleSignal()) != 0) break;
            const int64_t give_up = nowNs() + 20'000'000;
            while (!g_done.load(std::memory_order_acquire) && nowNs() < give_up) std::this_thread::yield();
            if (!g_done.load(std::memory_order_acquire)) break;
            const int count = g_count.load(std::memory_order_relaxed);
            samples.emplace_back(g_frames, g_frames + std::max(0, count));
            std::this_thread::sleep_for(std::chrono::microseconds(500));
        }
        if (samples.empty()) continue;
        // Wait for the scope to end, for its time (at most 2 s: a scope that hangs is reported as 2 s+).
        const int64_t give_up = nowNs() + 2'000'000'000;
        while (m_generation.load(std::memory_order_acquire) == g && nowNs() < give_up && !m_stop.load())
            std::this_thread::sleep_for(std::chrono::microseconds(200));
        const bool ended = m_generation.load(std::memory_order_acquire) != g;
        record(samples, ended ? m_lastMs.load(std::memory_order_relaxed) : 2000.0, name);
    }
#endif
}

void StallSampler::record(const std::vector<std::vector<void*>>& samples, double ms, const char* name) {
#if KHY_STALL_SAMPLER
    // Frames 0 and 1 are the handler and the kernel's signal return: the stack starts after them.
    std::map<std::vector<std::string>, int> seen;
    for (const std::vector<void*>& s : samples) {
        std::vector<std::string> frames;
        for (size_t i = 2; i < s.size() && frames.size() < static_cast<size_t>(kKeyFrames); ++i) frames.push_back(frameName(s[i]));
        ++seen[frames];
    }
    const std::string scope = name ? name : "?";
    const std::vector<std::string>* most = nullptr;
    int mostCount = 0;
    {
        std::lock_guard lock(m_stacksMutex);
        for (const auto& [frames, count] : seen) {
            auto it = std::find_if(m_stacks.begin(), m_stacks.end(), [&](const Stack& st) { return st.scope == scope && st.frames == frames; });
            if (it == m_stacks.end()) {
                if (m_stacks.size() >= kMaxStacks) continue;
                m_stacks.push_back(Stack{ scope, frames, 0, 0, 0.0 });
                it = m_stacks.end() - 1;
            }
            it->samples += count;
            it->stalls += 1;
            it->worstMs = std::max(it->worstMs, ms);
            if (count > mostCount) {
                mostCount = count;
                most = &frames;
            }
        }
    }
    static std::atomic<int> logged{ 0 };
    if (most && logged.fetch_add(1) < kLoggedScopes) {
        std::string where;
        for (size_t i = 0; i < most->size() && i < 5; ++i) where += (i ? " <- " : "") + (*most)[i];
        log::get("Profiler")->info("stall sampler: {} took {:.2f} ms, {} samples, {} of them in: {}", scope, ms, samples.size(), mostCount, where);
    }
#else
    (void)samples;
    (void)ms;
    (void)name;
#endif
}

std::vector<StallSampler::Stack> StallSampler::stacks(size_t count) const {
    std::vector<Stack> out;
    {
        std::lock_guard lock(m_stacksMutex);
        out = m_stacks;
    }
    std::stable_sort(out.begin(), out.end(), [](const Stack& a, const Stack& b) { return a.samples > b.samples; });
    if (out.size() > count) out.resize(count);
    return out;
}

void StallSampler::clear() {
    std::lock_guard lock(m_stacksMutex);
    m_stacks.clear();
    m_slowScopes.store(0);
    m_watched.store(0);
}

std::string StallSampler::summary(size_t count) const {
    std::string out;
    for (const Stack& s : stacks(count)) {
        char head[128];
        std::snprintf(head, sizeof(head), "%s: %d samples in %d slow calls (worst %.2f ms): ", s.scope.c_str(), s.samples, s.stalls, s.worstMs);
        out += head;
        for (size_t i = 0; i < s.frames.size(); ++i) out += (i ? " <- " : "") + s.frames[i];
        out += "\n";
    }
    return out;
}

} // namespace khy
