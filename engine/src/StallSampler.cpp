#include "khy/Parse.h"
#include "khy/StallSampler.h"

#include "khy/Log.h"
#include "khy/Platform.h"

#include <algorithm>
#include <cerrno>
#include <cstdio>
#include <cstring>
#include <chrono>
#include <cstdlib>
#include <map>

#if defined(__linux__) && !defined(__ANDROID__) // Android has no backtrace() below API 33
#include <csignal>
#include <cxxabi.h>
#include <dirent.h>
#include <elf.h>
#include <dlfcn.h>
#include <execinfo.h>
#include <fstream>
#include <pthread.h>
#include <set>
#include <sys/syscall.h>
#include <unistd.h>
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

#if KHY_STALL_SAMPLER
constexpr int kMaxFrames = 48;
constexpr int kKeyFrames = 8;       // frames that tell two stacks apart
constexpr size_t kMaxSamples = 16;  // per slow scope
constexpr size_t kMaxStacks = 64;
constexpr int kLoggedScopes = 20;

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

// The program's own functions by address, from its symbol table (.symtab in /proc/self/exe): dladdr only knows
// exported names, and a game exports none, so without this its frames (SDL is linked in) read "demo+0x1a2b3".
// Read once, on the sampler thread, the first time a frame inside the program needs a name; a stripped
// program has no .symtab and keeps the raw offsets (addr2line on an unstripped copy names them).
class ProgramSymbols {
public:
    static const ProgramSymbols& get() {
        static const ProgramSymbols symbols;
        return symbols;
    }
    // The function holding `offset` (from the program's load address) and how far into it; false when none does.
    bool find(uint64_t offset, std::string& name, uint64_t& into) const {
        auto it = std::upper_bound(m_funcs.begin(), m_funcs.end(), offset, [](uint64_t o, const Func& f) { return o < f.addr; });
        if (it == m_funcs.begin()) return false;
        --it;
        if (offset >= it->addr + std::max<uint64_t>(it->size, 1)) return false;
        const char* raw = m_names.data() + it->name;
        int status = 0;
        char* nice = abi::__cxa_demangle(raw, nullptr, nullptr, &status);
        name = status == 0 && nice ? nice : raw;
        std::free(nice);
        into = offset - it->addr;
        return true;
    }
    size_t size() const { return m_funcs.size(); }

private:
    struct Func {
        uint64_t addr = 0;
        uint32_t size = 0, name = 0;
    };
    ProgramSymbols() {
        std::ifstream f("/proc/self/exe", std::ios::binary);
        Elf64_Ehdr eh{};
        if (!f.read(reinterpret_cast<char*>(&eh), sizeof(eh)) || std::memcmp(eh.e_ident, ELFMAG, SELFMAG) != 0 || eh.e_ident[EI_CLASS] != ELFCLASS64) return;
        std::vector<Elf64_Shdr> sections(eh.e_shnum);
        f.seekg(static_cast<std::streamoff>(eh.e_shoff));
        if (sections.empty() || !f.read(reinterpret_cast<char*>(sections.data()), static_cast<std::streamsize>(sections.size() * sizeof(Elf64_Shdr)))) return;
        for (const Elf64_Shdr& sh : sections) {
            if (sh.sh_type != SHT_SYMTAB || sh.sh_link >= sections.size()) continue;
            const Elf64_Shdr& str = sections[sh.sh_link];
            m_names.resize(str.sh_size);
            f.seekg(static_cast<std::streamoff>(str.sh_offset));
            if (!f.read(m_names.data(), static_cast<std::streamsize>(m_names.size()))) return;
            std::vector<Elf64_Sym> syms(sh.sh_size / sizeof(Elf64_Sym));
            f.seekg(static_cast<std::streamoff>(sh.sh_offset));
            if (!f.read(reinterpret_cast<char*>(syms.data()), static_cast<std::streamsize>(syms.size() * sizeof(Elf64_Sym)))) return;
            for (const Elf64_Sym& sym : syms)
                if (ELF64_ST_TYPE(sym.st_info) == STT_FUNC && sym.st_value != 0 && sym.st_name < m_names.size())
                    m_funcs.push_back(Func{ sym.st_value, static_cast<uint32_t>(std::min<uint64_t>(sym.st_size, 0xffffffffu)), sym.st_name });
            break;
        }
        // A position-independent program's symbols count from its load address, as dladdr's dli_fbase gives it.
        if (eh.e_type != ET_DYN) m_absolute = true;
        std::sort(m_funcs.begin(), m_funcs.end(), [](const Func& a, const Func& b) { return a.addr < b.addr; });
    }

public:
    bool absolute() const { return m_absolute; }

private:
    std::vector<Func> m_funcs;
    std::vector<char> m_names;
    bool m_absolute = false;
};

// "libwayland-client.so.0 wl_display_dispatch_queue_pending+0x52", "Wayland_PumpEvents+0x8c (demo)" inside the
// program (ProgramSymbols), or "demo+0x1a2b3" where no name is known (addr2line -e demo 0x1a2b3).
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
        // Exported C++ names come mangled ("_Z21stallSamplerTestSleepv": a program linked with its symbols exported,
        // EDITOR's n105 build, 2026-12-07); the .symtab path below demangles too.
        int status = 0;
        char* nice = abi::__cxa_demangle(info.dli_sname, nullptr, nullptr, &status);
        std::string name = status == 0 && nice ? nice : info.dli_sname;
        std::free(nice);
        return module + " " + name + buf;
    }
    const uint64_t offset = addr - reinterpret_cast<uintptr_t>(info.dli_fbase);
    static const std::string program = [] {
        Dl_info self{};
        static const int marker = 0;
        return dladdr(&marker, &self) && self.dli_fname ? std::string(self.dli_fname) : std::string();
    }();
    if (!program.empty() && program == info.dli_fname) {
        const ProgramSymbols& symbols = ProgramSymbols::get();
        std::string fn;
        uint64_t into = 0;
        if (symbols.find(symbols.absolute() ? addr : offset, fn, into)) {
            std::snprintf(buf, sizeof(buf), "+0x%zx (", static_cast<size_t>(into));
            return fn + buf + module + ")";
        }
    }
    std::snprintf(buf, sizeof(buf), "+0x%zx", static_cast<size_t>(offset));
    return module + buf;
}

// "libwayland-client.so.0" of "libwayland-client.so.0 wl_display_read_events+0x8c" or of "demo+0x1a2b".
// A named frame of the program itself, "Wayland_PumpEvents+0x8c (demo)", has its module in the last brackets.
std::string moduleOf(const std::string& frame) {
    if (!frame.empty() && frame.back() == ')')
        if (const size_t open = frame.rfind(" ("); open != std::string::npos) return frame.substr(open + 2, frame.size() - open - 3);
    return frame.substr(0, frame.find_first_of(" +"));
}

long threadId() { return static_cast<long>(syscall(SYS_gettid)); }

// Asks thread `tid` for its stack through the handler; false when it didn't answer in time.
bool sampleThread(long tid, std::vector<void*>& out) {
    g_done.store(false, std::memory_order_relaxed);
    if (syscall(SYS_tgkill, static_cast<long>(getpid()), tid, sampleSignal()) != 0) return false;
    const int64_t give_up = nowNs() + 20'000'000;
    while (!g_done.load(std::memory_order_acquire) && nowNs() < give_up) std::this_thread::yield();
    if (!g_done.load(std::memory_order_acquire)) return false;
    const int count = g_count.load(std::memory_order_relaxed);
    out.assign(g_frames, g_frames + std::max(0, count));
    return true;
}
#endif

} // namespace

StallSampler& StallSampler::get() {
    static StallSampler sampler;
    return sampler;
}

StallSampler::StallSampler() {
    const std::string env = platform::environment("KHY_STALL_SAMPLE");
    if (!env.empty()) setLimitMs(khy::toDouble(env.c_str()));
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
    if (m_target == 0) {
        m_target = static_cast<uintptr_t>(pthread_self());
        m_targetTid = threadId();
    }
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
    std::vector<ThreadSample> others;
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
        others.clear();
        while (m_generation.load(std::memory_order_acquire) == g && samples.size() < kMaxSamples && !m_stop.load()) {
            std::vector<void*> one;
            if (!sampleThread(m_targetTid, one)) break;
            samples.push_back(std::move(one));
            // Once, while it is still stuck: what every other thread is doing right now.
            if (samples.size() == 1) sampleOthers(others);
            std::this_thread::sleep_for(std::chrono::microseconds(500));
        }
        if (samples.empty()) continue;
        // Wait for the scope to end, for its time (at most 2 s: a scope that hangs is reported as 2 s+).
        const int64_t give_up = nowNs() + 2'000'000'000;
        while (m_generation.load(std::memory_order_acquire) == g && nowNs() < give_up && !m_stop.load())
            std::this_thread::sleep_for(std::chrono::microseconds(200));
        const bool ended = m_generation.load(std::memory_order_acquire) != g;
        record(samples, others, ended ? m_lastMs.load(std::memory_order_relaxed) : 2000.0, name);
    }
#endif
}

void StallSampler::sampleOthers(std::vector<ThreadSample>& out) {
#if KHY_STALL_SAMPLER
    const long self = threadId();
    DIR* dir = opendir("/proc/self/task");
    if (!dir) return;
    std::vector<long> tids;
    while (const dirent* e = readdir(dir)) {
        const long tid = static_cast<long>(khy::toInt64(e->d_name));
        if (tid > 0 && tid != self && tid != m_targetTid) tids.push_back(tid);
    }
    closedir(dir);
    for (long tid : tids) {
        if (out.size() >= 64) break;
        ThreadSample t;
        if (!sampleThread(tid, t.frames)) continue;
        std::ifstream comm("/proc/self/task/" + std::to_string(tid) + "/comm");
        std::getline(comm, t.thread);
        if (t.thread.empty()) t.thread = std::to_string(tid);
        out.push_back(std::move(t));
    }
#else
    (void)out;
#endif
}

void StallSampler::record(const std::vector<std::vector<void*>>& samples, const std::vector<ThreadSample>& others, double ms, const char* name) {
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
            auto it = std::find_if(m_stacks.begin(), m_stacks.end(), [&](const Stack& st) { return st.scope == scope && st.thread.empty() && st.frames == frames; });
            if (it == m_stacks.end()) {
                if (m_stacks.size() >= kMaxStacks) continue;
                m_stacks.push_back(Stack{ scope, frames, 0, 0, 0.0, {} });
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
    // The libraries the watched thread was in (not libc, not the program itself): another thread inside one of
    // them at the same moment is kept, with its name.
    std::set<std::string> libraries;
    static const int marker = 0; // an address inside the program itself
    const std::string program = moduleOf(frameName(const_cast<int*>(&marker)));
    for (const auto& [frames, count] : seen)
        for (const std::string& f : frames) {
            const std::string m = moduleOf(f);
            const bool common = m.rfind("libc.so", 0) == 0 || m.rfind("libstdc++", 0) == 0 || m.rfind("libgcc", 0) == 0 || m.rfind("0x", 0) == 0;
            if (!common && m != program) libraries.insert(m);
        }
    std::string meanwhile;
    for (const ThreadSample& t : others) {
        std::vector<std::string> frames;
        bool shares = false;
        for (size_t i = 2; i < t.frames.size() && frames.size() < static_cast<size_t>(kKeyFrames); ++i) {
            frames.push_back(frameName(t.frames[i]));
            shares |= libraries.count(moduleOf(frames.back())) != 0;
        }
        if (!shares) continue;
        std::lock_guard lock(m_stacksMutex);
        auto it = std::find_if(m_stacks.begin(), m_stacks.end(), [&](const Stack& st) { return st.scope == scope && st.thread == t.thread && st.frames == frames; });
        if (it == m_stacks.end()) {
            if (m_stacks.size() >= kMaxStacks) continue;
            m_stacks.push_back(Stack{ scope, frames, 0, 0, 0.0, t.thread });
            it = m_stacks.end() - 1;
        }
        it->samples += 1;
        it->stalls += 1;
        it->worstMs = std::max(it->worstMs, ms);
        if (meanwhile.size() < 400) meanwhile += "; meanwhile thread '" + t.thread + "' in: " + frames[0] + (frames.size() > 1 ? " <- " + frames[1] : std::string());
    }
    static std::atomic<int> logged{ 0 };
    if (most && logged.fetch_add(1) < kLoggedScopes) {
        std::string where;
        for (size_t i = 0; i < most->size() && i < 5; ++i) where += (i ? " <- " : "") + (*most)[i];
        log::get("Profiler")->info("stall sampler: {} took {:.2f} ms, {} samples, {} of them in: {}{}", scope, ms, samples.size(), mostCount, where, meanwhile);
    }
#else
    (void)samples;
    (void)others;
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
        if (!s.thread.empty()) out += "[meanwhile in thread '" + s.thread + "'] ";
        for (size_t i = 0; i < s.frames.size(); ++i) out += (i ? " <- " : "") + s.frames[i];
        out += '\n';
    }
    return out;
}

} // namespace khy
