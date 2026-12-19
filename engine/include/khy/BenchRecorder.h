#pragma once

#include <nlohmann/json_fwd.hpp>

#include <array>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace khy {

// How a benchmark run is set up (BenchRecorder::fromEnvironment()).
struct BenchOptions {
    double seconds = 20.0;  // measured time, after the warm-up
    double warmup = 3.0;    // first seconds not measured (pipelines, first-use uploads)
    std::string dir;        // where the report goes ("" = the default benchmark folder)
    std::string name;       // report file name without extension ("" = <game>_<stamp>)
    bool uncapped = true;   // vsync off, no frame cap: measure what the machine can do
    // A hitch is a frame slower than both hitchFactor x the median of
    // the last second's frames and that median + hitchMinMs.
    double hitchFactor = 2.0;
    double hitchMinMs = 8.0;
    // Pictures of the best and worst moments (KHY_BENCH_SHOTS=0: none).
    bool screenshots = true;
};

// The per-game half of the benchmark (docs/BENCHMARKS.md "Benchmark for
// everyone"): any game started with KHY_BENCHMARK=<seconds> records every
// frame, split into the stages of Application::run() and into what each
// module cost, finds the hitches and what was going on in each one, then
// writes one JSON report and quits. tools/khy_benchmark runs every demo
// this way and joins the reports into the one file people send back.
//
// This class is pure data and maths (unit-tested in
// tests/test_bench_recorder.cpp); Application feeds it timings.
class BenchRecorder {
public:
    // Where a frame's wall time went, in the order Application::run() does it.
    enum Stage : uint8_t {
        Events,    // pollEvents + every module's onEvent
        Simulate,  // frameStart + the fixedUpdate ticks
        Update,    // every module's update()
        GpuWait,   // Renderer::beginFrame: waiting for a free frame (the GPU is behind) + acquiring the image
        Record,    // building the frame: renderUi, compute, shadows, prepass, render, overlay, UI
        Present,   // Renderer::endFrame: submit + present (blocks with vsync)
        Idle,      // frameEnd + the frame-rate limiter's sleep
        kStageCount
    };
    // The name of a stage.
    static const char* stageName(int stage);

    using Options = BenchOptions;
    // KHY_BENCHMARK=<seconds> (1 = the default 20), KHY_BENCH_WARMUP,
    // KHY_BENCH_DIR, KHY_BENCH_NAME, KHY_BENCH_VSYNC=1 (keep the game's
    // vsync and cap), KHY_BENCH_HITCH=<factor>:<ms> (the hitch rule). Nothing set: nullopt. Read with SDL_getenv (UTF-8),
    // not dev::env: a player can run the benchmark in a shipping build.
    [[nodiscard]] static std::optional<Options> fromEnvironment();
    // G946: where a report goes: `benchDir` (KHY_BENCH_DIR; a phone proof run points it at the app's external files folder,
    // which adb can pull) when set, else `fallback`. Console scenarios (KHY_SCENARIO) use it as well as KHY_BENCHMARK runs.
    [[nodiscard]] static std::string reportDir(const std::string& benchDir, const std::string& fallback);
    // "<factor>:<ms>" (KHY_BENCH_HITCH) into o's hitch rule; false (o unchanged) if it doesn't read.
    [[nodiscard]] static bool parseHitchRule(const char* text, Options& o);

    // The time one module took in one lifecycle call.
    struct ModuleTime {
        int module = -1;
        const char* stage = ""; // the lifecycle call ("update", "render", ...)
        double ms = 0.0;
    };

    explicit BenchRecorder(Options options); // warm-up, length and the rest from `options`

    // The options.
    const Options& options() const { return m_options; }

    // Called once before the main loop: which modules run, in init order,
    // and how long each one's init() took.
    void setModules(std::vector<std::string> names, std::vector<double> initMs);
    // Seconds from the process starting (Application's constructor) to
    // the first frame: the loading time a player waits through.
    void setLoadSeconds(double s) { m_loadSeconds = s; }

    // --- One frame ---------------------------------------------------------
    // A frame runs from one pass of the main loop to the next. tSeconds:
    // time since the main loop started. epochMs: wall-clock time now, in
    // ms since 1970 (to line hitches up with the log's time stamps).
    // gameSeconds/gameStep (task 159b): with a fixed time step (KHY_FIXED_DT)
    // the game's clock, where this frame starts and how far it moves it.
    // Given (gameStep > 0), the warm-up, the measured length and the three
    // views count GAME seconds, so a harness run covers the same stretch of
    // the game as a played one (a 90 s tour at 300 fps under KHY_FIXED_DT=60
    // is 18 s of wall time; counted in wall time it ran 460 s of the game).
    // Frame times, fps, hitches and the per-second rows stay wall time.
    void beginFrame(double tSeconds, double epochMs, double gameSeconds = 0.0, double gameStep = 0.0);
    void addStage(Stage s, double ms) { m_frame.stageMs[static_cast<size_t>(s)] += ms; } // time in one main-loop stage this frame
    // One module lifecycle call ("update", "render", ...; a string literal).
    void addModule(int module, const char* stage, double ms);
    // An engine part of the frame that isn't a module call ("sky prepare",
    // "light probes", ...; a string literal): its CPU ms on the main thread.
    // The report's `sections` list them like `modules`, so the engine's own
    // work is ranked next to the modules' (docs/PROFILING.md "Ranking").
    void addSection(const char* name, double ms);
    // A part of one module's call ("Physics: femfx solve"), already inside
    // that module's time: the report's `parts` give each its ms a frame
    // (avg, p50, p95, p99, max), to show where a module's time and its
    // spikes go. Not counted again anywhere (rank_systems.py leaves them
    // out). `name` is a string literal.
    void addPart(const char* name, double ms);
    // A count seen this frame ("physics: touching pairs", "physics: awake bodies"); several in one frame keep the
    // largest. The report's `counts` give each its value a frame (avg, p50, p95, p99, max). `name` is a literal.
    void setCount(const char* name, double value);
    // One GPU pass's time this frame ("sun shadows", "Water.render"), as
    // the renderer's timestamps reported it (a few frames late, so a
    // frame's passes belong to a frame a little earlier: averages are
    // exact, a single frame's are not). The report's `gpu_passes`.
    void addGpuPass(const std::string& name, double ms);
    // Something that happened this frame, kept with a hitch if there is
    // one ("window lost focus", "module Physics disabled", ...), and in
    // the report's event list either way.
    void addEvent(const std::string& what);
    // The "events" stage in parts (Window::PumpTimes): a hitch there then
    // says which part took it ("mostly pads ..."), and the report's
    // `sections` rank "events: pads", "events: system" and "events:
    // handling" like any other engine work. slowestEvent: a name for the
    // slowest single event handled ("" = none).
    struct EventsParts {
        double padsMs = 0.0, systemMs = 0.0, handlingMs = 0.0;
        std::string slowestEvent;
        double slowestEventMs = 0.0;
        double padLockMs = 0.0; // waiting for SDL's joystick lock held by the pad thread (PF6d)
    };
    // Sets which parts of the events file to write.
    void setEventsParts(EventsParts parts);
    // gpuMs < 0 = unknown. fixedSteps: fixedUpdate ticks this frame
    // (hitting maxFixedSteps means the simulation can't keep up).
    void setFrameInfo(double gpuMs, int fixedSteps, int maxFixedSteps);
    // wallMs: the frame's whole time, loop pass to loop pass.
    // residentMb: platform::residentMemoryMb() (sampled; 0 = not sampled
    // this frame, keep the last value).
    void endFrame(double wallMs, double residentMb);

    // --- Screenshots --------------------------------------------------------
    // The recorder picks the moments worth a picture while it measures:
    // the slowest frame, the slowest and the fastest whole second, and
    // three views at 10%, 50% and 90% of the measured time. After
    // endFrame(), takeShotRequests() hands over the new ones; the game
    // captures its next frame for each (the scene a frame after the
    // moment) and, once written, reports the file with shotSaved(). A
    // later request of the same kind replaces an earlier one.
    struct ShotRequest {
        std::string kind;  // "worst-frame", "slowest-second", "fastest-second", "view-2-of-3"
        std::string label; // for the file name: "worst-frame_352ms_at-43.4s"
        double tSeconds = 0.0; // since measuring began
        double value = 0.0;    // ms (worst-frame), fps (the seconds), 0 (views)
    };
    // Takes the requests for screenshots and clears them.
    std::vector<ShotRequest> takeShotRequests();
    // `file` relative to the report's folder ("shots/duel_view-1-of-3_at-2.0s.jpg").
    void shotSaved(const ShotRequest& shot, const std::string& file);
    // The frame now running copies or reads back a screenshot: it isn't
    // measured (nor counted in stats, hitches or the moments above).
    void excludeFrame() { m_excludeFrame = true; }
    int excludedFrames() const { return m_excludedFrames; } // frames excludeFrame() left out so far
    static constexpr int kMaxShotRequests = 40;

    // True while measuring (after the warm-up), and once the measured
    // time is over (the game should quit then).
    bool measuring() const { return m_measureStart >= 0.0 && !done(); }
    bool done() const { // the measured time is over
        if (m_measureStart < 0.0) return false;
        return m_gameClock ? m_lastGame - m_measureStartGame >= m_options.seconds - 1e-9 : m_lastT - m_measureStart >= m_options.seconds;
    }
    // True once a frame came with the game's clock (beginFrame's gameStep > 0).
    bool countsGameTime() const { return m_gameClock; }

    // --- Results -----------------------------------------------------------
    struct Hitch {
        double tSeconds = 0.0; // since measuring began
        double epochMs = 0.0;
        double frameMs = 0.0, medianMs = 0.0;
        std::array<double, kStageCount> stageMs{};
        std::vector<ModuleTime> topModules; // the frame's three most expensive calls
        double gpuMs = -1.0;
        int fixedSteps = 0;
        double residentMb = 0.0, residentDeltaMb = 0.0;
        std::vector<std::string> events;
        // What took the extra time, in words: the stage that grew most
        // over its usual time, and the module call that dominated it.
        std::string cause;
        const char* severity() const; // "minor" < 50 ms <= "major" < 250 ms <= "freeze"
    };
    // The frames that took too long.
    const std::vector<Hitch>& hitches() const { return m_hitches; }
    // How many frames took too long.
    int hitchCount() const { return m_hitchCount; }
    // How many frames were measured.
    int measuredFrames() const { return static_cast<int>(m_frameMs.size()); }

    // The whole report (see docs/BENCHMARKS.md for the keys). `system` and
    // `config` are copied in as given (collectSystemInfo(), game name...).
    nlohmann::json toJson(const std::vector<std::pair<std::string, std::string>>& system,
                          const std::vector<std::pair<std::string, std::string>>& config,
                          const std::vector<std::string>& brokenModules) const;

    // One line from a report for a console or a log: frames, frame ms (avg, p99, max), physics ms (every module's
    // fixedUpdate, a frame's average), GPU ms (avg, p99) and the three costliest modules. "" for no frames.
    static std::string summaryLine(const nlohmann::json& report);
    // One line against a frame budget (16.7 ms = 60 fps by default) for a person comparing PCs: frame ms avg and p95, the 1% low
    // (fps and the ms it means) and whether the run kept within it. "" for no frames (row 33, the crowd benchmark for friends).
    static std::string budgetLine(const nlohmann::json& report, double budgetMs = 1000.0 / 60.0);

    static constexpr size_t kMaxHitchesKept = 200;
    static constexpr size_t kMaxEventsKept = 200;

private:
    struct Frame {
        double t = 0.0, epochMs = 0.0;
        std::array<double, kStageCount> stageMs{};
        std::vector<ModuleTime> modules;
        std::vector<std::string> events;
        double gpuMs = -1.0;
        int fixedSteps = 0, maxFixedSteps = 0;
        EventsParts eventsParts;
    };
    double rollingMedian() const; // median wall ms of the last frames (m_recent)

    Options m_options;
    std::vector<std::string> m_moduleNames;
    std::vector<double> m_moduleInitMs;
    double m_loadSeconds = -1.0;

    Frame m_frame;
    double m_lastT = 0.0;
    double m_measureStart = -1.0;
    // The game's clock (fixed time step): see beginFrame.
    bool m_gameClock = false;
    double m_frameGame = 0.0, m_frameGameStep = 0.0;
    double m_lastGame = 0.0;
    double m_measureStartGame = -1.0;
    double m_lastResidentMb = 0.0;
    std::vector<double> m_recent; // last frames' wall ms, for the rolling median (ring)
    size_t m_recentNext = 0;

    // Measured frames only.
    std::vector<double> m_frameMs, m_gpuMs, m_frameT;
    std::vector<std::array<float, kStageCount>> m_stageMs;
    std::vector<float> m_residentMb;
    std::vector<uint8_t> m_isHitch;
    std::array<double, kStageCount> m_stageTotal{}; // over measured frames, for "usual" stage times
    int m_simBehindFrames = 0;
    double m_residentStartMb = -1.0, m_residentPeakMb = 0.0, m_residentEndMb = 0.0;
    // One module's time over the measured frames.
    struct ModuleTotal {
        double totalMs = 0.0, maxMs = 0.0;
        const char* maxStage = "";
        std::vector<std::pair<const char*, double>> calls; // total ms per lifecycle call ("update", "render", ...)
    };
    // Sections and GPU passes: totals by name over the measured frames.
    struct NamedTotal {
        std::string name;
        double totalMs = 0.0, worstFrameMs = 0.0;
        int frames = 0;      // measured frames it ran in
        double frameMs = 0.0; // this frame's (scratch)
    };
    static NamedTotal& namedTotal(std::vector<NamedTotal>& list, std::string_view name); // found or added
    static void foldNamed(std::vector<NamedTotal>& list, bool measured); // this frame's ms into the totals (measured), then cleared
    static nlohmann::json namedJson(const std::vector<NamedTotal>& list, double frames); // costliest first, per-frame average and worst
    std::vector<NamedTotal> m_sections, m_gpuPasses;
    // A named part (addPart) or count (setCount): one value per measured frame.
    struct PartTotal {
        std::string name;
        std::vector<double> frames; // ms in each measured frame
        double frameMs = 0.0;       // this frame's (scratch)
    };
    std::vector<PartTotal> m_parts;
    std::vector<PartTotal> m_counts; // setCount: the same rows, a value a frame instead of ms
    std::vector<ModuleTotal> m_moduleTotals;
    std::vector<double> m_moduleFrameMs; // this frame's per-module sum (scratch)
    std::vector<double> m_moduleFramePeak; // worst per-frame sum per module
    std::vector<Hitch> m_hitches;
    int m_hitchCount = 0;
    std::array<int, 3> m_hitchBySeverity{};
    double m_hitchExtraMs = 0.0; // time spent above the median in hitches
    // An addEvent() line and when (s from the start of measuring; negative in the warm-up).
    struct Event {
        double t;
        std::string what;
    };
    std::vector<Event> m_events;
    int m_eventCount = 0;

    // Screenshots.
    void pickShots(double tMeasured, double wallMs);
    bool m_excludeFrame = false;
    int m_excludedFrames = 0;
    std::vector<ShotRequest> m_shotRequests;
    int m_shotRequestCount = 0;
    double m_shotWorstMs = 0.0, m_shotSlowFps = 0.0, m_shotFastFps = 0.0;
    double m_lastShotAt = -1e9; // one picture a second at most
    double m_excludedMs = 0.0;  // time the screenshot frames took
    int m_second = 0, m_secondFrames = 0; // the whole second being counted
    double m_secondStart = 0.0;
    int m_viewsTaken = 0;
    std::vector<std::pair<ShotRequest, std::string>> m_shots; // saved, one per kind
};

} // namespace khy
