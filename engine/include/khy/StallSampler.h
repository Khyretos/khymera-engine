#pragma once
// StallSampler: when a watched piece of work on a thread runs longer than a limit, a helper thread
// takes stack samples of that thread while it is still stuck, and keeps a count per stack. It is how
// to find what inside a library call (SDL_PumpEvents: the window system, D-Bus, udev) takes the time,
// without a debugger or a profiler: the samples name the function the thread was in.
//
// Off by default; it costs nothing then. Turn it on in the editor's Performance panel ("What stalls
// the event pump"), with KHY_STALL_SAMPLE=<ms> (the limit, e.g. 1.5), or setLimitMs() from code.
// Linux only for now (a signal and backtrace()); elsewhere it stays off and says so.
//
//   { StallSampler::Scope watch("SDL_PumpEvents"); SDL_PumpEvents(); }
//
// Once per slow scope the other threads are sampled too, and those inside the same library are kept
// (Stack::thread): a wait on a shared lock or connection names who holds it.
// Each slow scope is logged (the first 20), and stacks() lists the stacks counted so far; a
// benchmark writes them into its report ("stall_stacks"). The frame names read like
// "libwayland-client.so.0 wl_display_dispatch_queue_pending+0x52", or "demo+0x1a2b3" for code
// inside the program itself (addr2line -e demo 0x1a2b3 names it).

#include <atomic>
#include <condition_variable>
#include <cstdint>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

namespace khy {

// Samples the stack of a thread stuck in a watched scope (see the top of this file).
class StallSampler {
public:
    // One stack and how often slow scopes were caught in it.
    struct Stack {
        std::string scope;              // the watched scope's name
        std::vector<std::string> frames; // innermost first
        int samples = 0;                // samples taken in this stack
        int stalls = 0;                 // slow scopes that had at least one sample here
        double worstMs = 0.0;           // the longest of those scopes
        // "": the watched thread. Else another thread caught meanwhile (its name, /proc comm): once per slow
        // scope every other thread is sampled, and a stack is kept when it is inside a library the watched
        // thread was stuck in (libwayland-client: who else holds the window connection).
        std::string thread;
    };

    // The one sampler (it watches the thread that calls begin(), the main thread for SDL_PumpEvents).
    static StallSampler& get();
    ~StallSampler();
    StallSampler(const StallSampler&) = delete;
    StallSampler& operator=(const StallSampler&) = delete;

    // The limit in ms; 0 turns sampling off. Reads KHY_STALL_SAMPLE the first time get() runs.
    void setLimitMs(double ms);
    // The time over which a call counts as a stall, in milliseconds (0: off).
    double limitMs() const { return m_limitMs.load(std::memory_order_relaxed); }
    // True when the sampler watches for stalls.
    bool enabled() const { return limitMs() > 0.0; }
    // False where this platform cannot sample another thread's stack.
    static bool supported();

    // Watch one piece of work on the calling thread. Not nested: one scope at a time per sampler.
    void begin(const char* name);
    void end();

    // Stacks counted so far, the most sampled first, at most `count`.
    std::vector<Stack> stacks(size_t count = 8) const;
    // How many watched calls went over the limit.
    int slowScopes() const { return m_slowScopes.load(std::memory_order_relaxed); }
    // How many calls are watched.
    int watchedScopes() const { return m_watched.load(std::memory_order_relaxed); }
    void clear();
    // One line per stack, for a log or a report.
    std::string summary(size_t count = 5) const;

    // Watches its own lifetime: begin() when made, end() when it goes, nothing at all while sampling is off.
    class Scope {
    public:
        // Watches the call made while it lives: a stall inside it is sampled.
        explicit Scope(const char* name) : m_on(StallSampler::get().enabled()) {
            if (m_on) StallSampler::get().begin(name);
        }
        ~Scope() {
            if (m_on) StallSampler::get().end();
        }
        Scope(const Scope&) = delete;
        Scope& operator=(const Scope&) = delete;

    private:
        bool m_on;
    };

private:
    StallSampler();
    void run();
    // Starts the sampling thread.
    void startThread();
    // Other threads: their name and one stack each (Linux: /proc/self/task, a signal each).
    struct ThreadSample {
        std::string thread;
        std::vector<void*> frames;
    };
    // Samples the other threads' stacks.
    void sampleOthers(std::vector<ThreadSample>& out);
    // Keeps one stall's stacks and time.
    void record(const std::vector<std::vector<void*>>& samples, const std::vector<ThreadSample>& others, double ms, const char* name);

    std::atomic<double> m_limitMs{ 0.0 };
    std::atomic<uint64_t> m_generation{ 0 }; // odd while a scope runs
    std::atomic<int64_t> m_beganNs{ 0 };
    std::atomic<double> m_lastMs{ 0.0 };
    std::atomic<const char*> m_name{ nullptr };
    std::atomic<int> m_slowScopes{ 0 };
    std::atomic<int> m_watched{ 0 };
    [[maybe_unused]] uintptr_t m_target = 0; // the watched thread (pthread_t on Linux)
    [[maybe_unused]] long m_targetTid = 0;   // its kernel thread id

    std::thread m_thread;
    std::atomic<bool> m_stop{ false };
    std::mutex m_wakeMutex;
    std::condition_variable m_wake;

    mutable std::mutex m_stacksMutex;
    std::vector<Stack> m_stacks;
};

} // namespace khy
