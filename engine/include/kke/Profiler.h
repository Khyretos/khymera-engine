#pragma once

#include <atomic>
#include <chrono>
#include <cstdint>
#include <functional>
#include <map>
#include <memory>
#include <mutex>
#include <string>
#include <string_view>
#include <thread>
#include <unordered_map>
#include <vector>

namespace kke {

// A runtime CPU/GPU/memory profiler with capture files (docs/PROFILING.md).
//
// Always on, almost free: Application times every module call (update,
// fixedUpdate, render, ...) and keeps a rolling average and worst case per
// module for the Performance panel. A *capture* records more, only while it
// runs: every KKE_PROFILE_SCOPE zone from every thread, and once a frame the
// frame time, GPU time and memory. It ends in one file that Perfetto
// (ui.perfetto.dev) and chrome://tracing open, with a summary table inside.
// Outside a capture a zone costs one relaxed atomic load.
//
// Pure data and timing: unit-tested in tests/test_profiler.cpp. Application
// feeds it from safeInvoke() and its frame loop.
#ifndef KKE_HAS_TRACY
#define KKE_HAS_TRACY 0 // set to 1 by build-setup/cmake/tracy.cmake (KKE_ENABLE_TRACY)
#endif

// Measures where CPU, GPU and memory time goes, and can record a capture file.
class Profiler {
// The profiler everything uses.
public:
    // The process-wide instance KKE_PROFILE_SCOPE and Application use.
    // Tests make their own.
    static Profiler& get();

    Profiler();
    ~Profiler();
    Profiler(const Profiler&) = delete;
    Profiler& operator=(const Profiler&) = delete;

    // ---- names: a zone or counter is a number, made once per name
    uint32_t intern(std::string_view name);
    // A module's call, "Physics.update": the pointers are the literals
    // Module::name() and the stage argument return, so after the first call
    // this is one lookup and no string building.
    uint32_t moduleZone(const char* module, const char* stage);
    // The name behind `id` ("?" for an id never made).
    std::string name(uint32_t id) const;

    // ---- zones
    bool capturing() const { return m_capturing.load(std::memory_order_relaxed); }
    // Microseconds since this profiler was made (steady clock).
    double nowUs() const;
    // Records a finished zone on the calling thread's track (a capture only).
    void zone(uint32_t id, double startUs, double durUs);
    // A value over time (a capture only): GPU ms, memory, a count.
    void counter(uint32_t id, double value);
    // Names the calling thread's track ("main", "physics worker 2").
    void nameThisThread(std::string_view name);

    // ---- Tracy (KKE_ENABLE_TRACY, docs/PROFILING.md "Tracy"): the same zones,
    // frames and plots, live in Tracy's viewer. Without the option these are
    // compiled out (kTracy is false) and cost nothing.
    static constexpr bool kTracy = KKE_HAS_TRACY != 0;
    // One Tracy zone being tracked.
    struct TracyZone {
        uint32_t id = 0;
        int32_t active = 0;
        // Which viewer connection the zone began under (Tracy 0.15, on-demand
        // mode): Tracy drops a zone end whose number is not the current one.
        uint64_t connection = 0;
    };
    // A zone named after `id`, on the calling thread. Only the process-wide
    // profiler sends; other instances (tests) return an inactive zone.
    TracyZone tracyBegin(uint32_t id);
    // Ends a zone tracyBegin() started (nothing for an inactive one).
    void tracyEnd(TracyZone zone);

    // RAII zone. Prefer the macro, which interns the name once.
    class Scope {
    public:
        // Starts timing `id` (when a capture runs) and its Tracy zone.
        explicit Scope(uint32_t id, Profiler& p = Profiler::get()) : m_p(p), m_id(id) {
            if (m_p.capturing()) m_start = m_p.nowUs();
            else m_start = -1.0;
            if constexpr (kTracy) m_tracy = m_p.tracyBegin(id);
        }
        ~Scope() {
            if constexpr (kTracy) m_p.tracyEnd(m_tracy);
            if (m_start >= 0.0) m_p.zone(m_id, m_start, m_p.nowUs() - m_start);
        }
        Scope(const Scope&) = delete;
        Scope& operator=(const Scope&) = delete;

    private:
        Profiler& m_p;
        uint32_t m_id;
        double m_start;
        TracyZone m_tracy{};
    };

    // ---- the always-on module timings (main thread only)
    // Adds `ms` to the module call's total for this frame. Also a zone when
    // capturing, ending now.
    void addModuleTime(uint32_t id, double ms);
    // Ends the frame: folds this frame's module times into the rolling
    // stats, samples counters and counts a captured frame (stopping the
    // capture when its frames are done). `frameMs` is the frame's wall time.
    void endFrame(double frameMs);

    // One module's timing: average, worst and last frame time.
    struct ModuleStat {
        std::string name;
        double avgMs = 0.0;  // over the last kWindow frames
        double maxMs = 0.0;  // worst frame in that window
        double lastMs = 0.0; // the latest frame
    };
    static constexpr int kWindow = 120;
    // Slowest first (by average), at most `limit`.
    std::vector<ModuleStat> moduleStats(size_t limit = 12) const;
    // The average frame over the last kWindow frames, ms (0 before any).
    double averageFrameMs() const;
    // The slowest of those frames, ms.
    double worstFrameMs() const;
    // The latest frame's wall time (0 before the first endFrame).
    double lastFrameMs() const;
    // The whole GPU frame, from the renderer's first and last timestamps (a
    // few frames late); negative until the GPU has reported one.
    void setGpuFrameMs(double ms) { m_gpuFrameMs = ms; }
    // That GPU frame, ms (negative until there is one).
    double gpuFrameMs() const { return m_gpuFrameMs; }

    // ---- GPU time per pass (Renderer's timestamp queries, a few frames late)
    // Adds a pass's GPU time to this frame's total for it ("Water.render",
    // "post"); kept like the module times, for the panel and profile.gpu().
    void addGpuTime(uint32_t id, double ms);
    // A finished GPU zone on the capture's "GPU" track, at CPU time
    // `startUs` (placed from the frame's submit: the offset is approximate,
    // the lengths are exact).
    void gpuZone(uint32_t id, double startUs, double durUs);
    // Slowest first (by average), at most `limit`.
    std::vector<ModuleStat> gpuStats(size_t limit = 12) const;

    // ---- allocations (kke::alloc below): counted while the Performance
    // panel is open, a capture runs, or KKE_ALLOC_STATS=1
    void setAllocationTracking(bool wanted); // the panel's request
    // Allocations a module call made (main thread), for the panel's table.
    void addModuleAllocations(uint32_t id, uint64_t count, uint64_t bytes);
    // Allocations by one module call or by the whole frame.
    struct AllocationStat {
        std::string name;    // a module call, or "frame" for the whole frame (all threads)
        double avgCount = 0; // allocations a frame, over the last kWindow frames
        double avgBytes = 0; // bytes asked for a frame
        uint64_t maxCount = 0;
    };
    // What was allocated in the last frame.
    AllocationStat frameAllocations() const;
    // Most allocations first, at most `limit`.
    std::vector<AllocationStat> moduleAllocations(size_t limit = 12) const;

    // ---- captures
    struct CaptureOptions {
        std::string path;         // the trace file (.json); "" = keep in memory (tests)
        int frames = 0;           // stop after this many frames; 0 = until stopCapture()
        double seconds = 0.0;     // or after this long (whichever comes first); 0 = no limit
        size_t maxEvents = 2000000; // across all threads; later ones are dropped and counted
    };
    // False (with `error`) when one is already running.
    [[nodiscard]] bool startCapture(const CaptureOptions& options, std::string* error = nullptr);
    // KKE_PROFILE's text: "trace.json" (600 frames), "trace.json:300"
    // (300 frames), "trace.json:300@600" (300 frames from frame 600, after
    // the loading and the first-use hitches: what a ranking wants). Fills
    // `out.path` and `out.frames` and the frame to start at; false when no
    // path is left.
    [[nodiscard]] static bool parseEnvCapture(std::string_view text, CaptureOptions& out, int& startFrame);
    // Ends the capture and writes its file. False (with `error`) when none
    // runs or the file can't be written.
    bool stopCapture(std::string* error = nullptr);
    // Samples run once a frame while capturing (the GPU time, memory).
    void setCounterSource(std::function<void(Profiler&)> source);

    // How a capture is going: whether it runs, where it saves, and how much it has.
    struct CaptureState {
        bool active = false;
        std::string path;
        double elapsedSeconds = 0.0;
        int frames = 0;
        size_t events = 0;
        size_t dropped = 0;
    };
    // How the capture is going.
    CaptureState captureState() const;
    // Where the last finished capture went ("" before the first).
    std::string lastCapturePath() const;
    // The last capture's table as text: the ten longest zones (calls, total, avg, p95, max), then allocations a frame.
    std::string lastCaptureSummary() const;

    // ---- what a capture holds
    struct ZoneSummary {
        std::string name;
        uint64_t calls = 0;
        double totalMs = 0.0, avgMs = 0.0, p95Ms = 0.0, maxMs = 0.0;
    };
    // A fresh file name for a capture: profiles/profile-YYYYMMDD-HHMMSS.json
    // in the game's user data folder (the working folder when there is none).
    static std::string newCapturePath();

    // The trace as Chrome Trace Event JSON (what stopCapture writes), with
    // the per-zone summary under "kkeSummary". Empty before a capture.
    std::string traceJson() const;
    std::vector<ZoneSummary> summary() const; // by total time, longest first

private:
    // One recorded thing on a track: a zone, a counter value, a frame or a GPU pass.
    struct Event {
        // What the event is.
        enum Kind : uint8_t { Zone, Counter, Frame, GpuZone };
        Kind kind;
        uint32_t id;
        uint32_t thread;
        double startUs;
        double durUs; // Zone: duration. Counter: the value. Frame: the frame's ms.
    };
    // One thread's events, with its track number and name.
    struct ThreadBuffer {
        std::mutex mutex;
        std::vector<Event> events;
        uint32_t thread = 0;
        std::string name;
    };
    // The calling thread's buffer, made ("thread N") the first time.
    ThreadBuffer& threadBuffer();
    // The GPU's track, made the first time.
    ThreadBuffer& gpuTrack();
    // Turns allocation counting on while the panel wants it, a capture runs, or KKE_ALLOC_STATS is set (process-wide profiler only).
    void updateAllocationTracking();
    // Adds `e` to the calling thread's buffer; dropped (and counted) past the event cap.
    void push(const Event& e);
    // Every buffer's events.
    std::vector<Event> collect() const;
    // Chrome Trace Event JSON for `events`, by thread then start time.
    std::string buildJson(const std::vector<Event>& events, double endUs) const;

    std::chrono::steady_clock::time_point m_epoch;
    uint64_t m_serial; // tells this profiler's thread caches from another's (tests make several)
    std::atomic<bool> m_capturing{ false };

    mutable std::mutex m_namesMutex;
    std::unordered_map<std::string, uint32_t> m_ids;
    std::vector<std::string> m_names;
    // Hashes a pair of name pointers (moduleZone's key).
    struct PairHash {
        size_t operator()(const std::pair<const void*, const void*>& p) const {
            return std::hash<const void*>()(p.first) * 31u + std::hash<const void*>()(p.second);
        }
    };
    std::unordered_map<std::pair<const void*, const void*>, uint32_t, PairHash> m_moduleIds;

    mutable std::mutex m_buffersMutex;
    std::vector<std::shared_ptr<ThreadBuffer>> m_buffers;
    std::unordered_map<std::thread::id, std::shared_ptr<ThreadBuffer>> m_byThread;
    std::atomic<uint32_t> m_nextThread{ 1 };

    // Rolling module stats (main thread).
    struct Rolling {
        double frameTotal = 0.0;
        double ring[kWindow] = {};
        int filled = 0, next = 0;
        double last = 0.0;
    };
    std::unordered_map<uint32_t, Rolling> m_rolling;
    std::unordered_map<uint32_t, Rolling> m_gpuRolling;
    std::shared_ptr<ThreadBuffer> m_gpuTrack;
    // One ModuleStat per id in `rolling` with frames, slowest average first, at most `limit`.
    std::vector<ModuleStat> rollingStats(const std::unordered_map<uint32_t, Rolling>& rolling, size_t limit) const;
    // Allocations: per module call (count and bytes as two rollings) and per frame.
    std::unordered_map<uint32_t, Rolling> m_allocCount, m_allocBytes;
    Rolling m_frameAllocCount, m_frameAllocBytes;
    uint64_t m_lastAllocCount = 0, m_lastAllocBytes = 0;
    bool m_allocWanted = false;
    double m_frameRing[kWindow] = {};
    int m_frameFilled = 0, m_frameNext = 0;
    double m_gpuFrameMs = -1.0;

    // The capture.
    mutable std::mutex m_captureMutex;
    CaptureOptions m_options;
    std::atomic<double> m_captureStartUs{ 0.0 };
    std::atomic<size_t> m_maxEvents{ 2000000 };
    int m_capturedFrames = 0;
    std::atomic<size_t> m_eventCount{ 0 };
    std::atomic<size_t> m_dropped{ 0 };
    std::function<void(Profiler&)> m_counterSource;
    std::string m_lastPath;
    std::string m_lastSummary;
    std::string m_lastJson;
    std::vector<ZoneSummary> m_lastZones;
};

// Counting allocations (docs/PROFILING.md "Allocations"): the engine
// replaces the global operator new and delete, and while tracking is on each
// allocation adds to a per-thread and a process-wide count. Off, it costs one
// relaxed atomic load per allocation. Frees are not counted (a block made
// before tracking began would make the numbers lie); the process's memory
// counter shows what stays.
namespace alloc {
// A count of allocations and their bytes.
struct Counts {
    uint64_t count = 0; // allocations
    uint64_t bytes = 0; // bytes asked for
};
// Turns allocation counting on or off.
void setTracking(bool on);
// True when allocations are being counted.
bool tracking();
Counts total();      // every thread, since the process started (only while tracking)
Counts thisThread(); // the calling thread's
} // namespace alloc

// Times work for a number a game shows or logs ("water step 1.2 ms"),
// always, not only in a capture. Use it instead of reading a clock in game
// code: tools/ci/check_determinism.py then has only real clock reads left
// to report, the ones that could change what the game does
// (docs/DETERMINISM.md). What it measures must never feed back into the
// simulation.
//
//   kke::Stopwatch sw;
//   m_fluid->step(dt);
//   const double fluidMs = sw.lapMs();
//   m_block->step(dt, *m_fluid);
//   const double meltMs = sw.lapMs();
class Stopwatch {
public:
    Stopwatch();
    // Milliseconds since the start or the last lap.
    double ms() const;
    // ms(), then starts the next lap.
    double lapMs();

private:
    std::chrono::steady_clock::time_point m_start;
};

} // namespace kke

#define KKE_PROFILE_CONCAT_(a, b) a##b
#define KKE_PROFILE_CONCAT(a, b) KKE_PROFILE_CONCAT_(a, b)
// A zone round the rest of the enclosing block:
//   void Thing::update() { KKE_PROFILE_SCOPE("Thing.update"); ... }
// `name` must be a string literal (it is interned once, on first pass).
#define KKE_PROFILE_SCOPE(name)                                                                                        \
    static const uint32_t KKE_PROFILE_CONCAT(kkeProfileId_, __LINE__) = ::kke::Profiler::get().intern(name);           \
    ::kke::Profiler::Scope KKE_PROFILE_CONCAT(kkeProfileScope_, __LINE__)(KKE_PROFILE_CONCAT(kkeProfileId_, __LINE__))
