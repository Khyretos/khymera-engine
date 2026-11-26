#pragma once

// Application's private parts that both of its source files need: Application.cpp
// (the game loop) and backends/render/vulkan/ApplicationVulkan.cpp (the Vulkan frame).

#include "kke/Application.h"
#include "kke/BenchRecorder.h"
#include "kke/DevTools.h"
#include "kke/LightProbes.h"
#include "kke/Log.h"
#include "kke/ProbeTransfer.h"
#include "kke/Parse.h"
#include "kke/Profiler.h"
#include "kke/Renderer.h"
#include "kke/Video.h"
#include "CloudNoiseData.h"
#include "backends/sdl/TestHarness.h"

#include <atomic>
#include <chrono>
#include <cstdint>
#include <cstdlib>
#include <future>
#include <map>
#include <memory>
#include <optional>
#include <string>
#include <thread>
#include <utility>
#include <vector>

namespace kke {

// saveScreenshot()'s capture tags (the benchmark's are small numbers, the harness's have bit 62).
inline constexpr uint64_t kScreenshotTag = 1ull << 61;
// KKE ray tracing: meshes up to this many triangles are traced as they are.
inline constexpr uint32_t kKkeMeshTriangles = 20000;

// The start, step by step (task 217b): markStart notes a step, noteFirstPicture logs them all once.
void markStart(const char* what);
void noteFirstPicture();

// Defined before the constructor, which makes one: C++23 make_unique is
// constexpr, so it needs the whole type where it is called (task 117).
struct Application::ReplayRun {
    Replay recording;
    bool record = true;
    Replay playback;
    bool playing = false;
    // Verifying (KKE_REPLAY_VERIFY=verdict.json): play as fast as possible,
    // stop at the end or the first difference, write the verdict.
    bool verifying = false;
    std::string playbackPath, verdictPath;
    bool reachedEnd = false, quitPushed = false;
    ReplayCheck check; // playback: the recording's state checks and claims, compared

    bool claim(const std::string& key, const std::string& value) {
        if (!Replay::validClaimKey(key) || value.size() > Replay::kMaxClaimValue || value.find_first_of("\r\n") != std::string::npos) return false;
        if (record) {
            if (recording.claims.size() >= Replay::kMaxClaims) return false;
            recording.claims.push_back({ frame, key, value });
        }
        if (playing) check.claim(frame, key, value);
        return true;
    }
    uint64_t frame = 0;
    double time = 0.0; // seconds of recorded time steps so far (replay playback's clock)
    size_t nextCut = 0; // playback: the next recorded cut
    std::optional<ReplayDivergence> divergence;

    // Whether to drop the rest of this frame's catch-up after `tick`. Live,
    // the real clock decides (`slow`) and the choice is recorded; a replay
    // takes the recorded choice instead.
    bool cutAfter(uint64_t tick, bool slow) {
        bool cut = slow;
        if (playing) {
            const std::vector<uint64_t>& cuts = playback.cutTicks;
            while (nextCut < cuts.size() && cuts[nextCut] < tick) ++nextCut;
            cut = nextCut < cuts.size() && cuts[nextCut] == tick;
        }
        if (cut && record) recording.cutTicks.push_back(tick);
        return cut;
    }

    // Every Replay::kStateCheckTicks ticks: record each module's state hash,
    // and on playback compare it with the recording's.
    void checkState(uint64_t tick, const std::vector<Module*>& modules) {
        if (tick % Replay::kStateCheckTicks != 0 || (!record && !playing)) return;
        for (Module* m : modules) {
            const uint64_t h = m->stateHash();
            if (h == 0) continue;
            if (record) recording.checks.push_back({ tick, m->name(), h });
            if (!playing) continue;
            if (const ReplayCheck::Divergence* d = check.state(tick, m->name(), h)) {
                divergence = ReplayDivergence{ d->tick, d->module, d->recorded, d->replayed };
                log::get("Replay")->error("the replay differs from the recording at tick {} in {} (recorded {:016x}, now {:016x}): "
                                          "something read a clock, a random number or data the recording didn't have (docs/DETERMINISM.md)",
                                          d->tick, d->module, d->recorded, d->replayed);
            }
        }
    }

    // Data lines of the replay being played, per stream (indices into
    // playback.data), and how far each stream has been taken.
    std::map<std::string, std::vector<size_t>, std::less<>> dataIndex;
    std::map<std::string, size_t, std::less<>> dataNext;
    void indexData() {
        dataIndex.clear();
        dataNext.clear();
        for (size_t i = 0; i < playback.data.size(); ++i) dataIndex[playback.data[i].stream].push_back(i);
    }
    const Replay::DataLine* dueData(const std::string& stream) const {
        if (!playing) return nullptr;
        const auto it = dataIndex.find(stream);
        if (it == dataIndex.end()) return nullptr;
        const auto next = dataNext.find(stream);
        const size_t at = next == dataNext.end() ? 0 : next->second;
        if (at >= it->second.size()) return nullptr;
        const Replay::DataLine& d = playback.data[it->second[at]];
        return d.frame <= frame ? &d : nullptr;
    }
    void recordData(const std::string& stream, const std::string& line) {
        if (!record || !Replay::validClaimKey(stream) || line.find_first_of("\r\n") != std::string::npos) return;
        recording.data.push_back({ frame, stream, line });
    }

    void pushDue(Window& window) {
        if (!playing) return;
        harness::pushTapeEvents(playback.tape.due(frame), window);
    }
};

// Times an engine part of the frame that isn't a module call (the sky, the
// light probes, the ray scene, ...), the way safeInvoke times a module
// call: the Performance panel's table, a capture's zone and the benchmark
// report's `sections` (docs/PROFILING.md "Ranking"). Two clock reads.
// Use it only round work with no module calls inside, so no time is
// counted twice.
class EngineSection {
public:
    EngineSection(uint32_t zone, const char* name, BenchRecorder* bench)
        : m_zone(zone), m_name(name), m_bench(bench), m_start(std::chrono::steady_clock::now()) {}
    ~EngineSection() {
        const double ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - m_start).count();
        Profiler::get().addModuleTime(m_zone, ms);
        if (m_bench) m_bench->addSection(m_name, ms);
    }
    EngineSection(const EngineSection&) = delete;
    EngineSection& operator=(const EngineSection&) = delete;

private:
    uint32_t m_zone;
    const char* m_name;
    BenchRecorder* m_bench;
    std::chrono::steady_clock::time_point m_start;
};

// `name` is a string literal, interned once; shown as "engine: <name>".
#define KKE_ENGINE_SECTION(name)                                                                                                            \
    static const uint32_t KKE_PROFILE_CONCAT(kkeSectionId_, __LINE__) = ::kke::Profiler::get().intern("engine: " name);                \
    const EngineSection KKE_PROFILE_CONCAT(kkeSection_, __LINE__)(KKE_PROFILE_CONCAT(kkeSectionId_, __LINE__), name, m_bench.get())

struct Application::BenchShots {
    std::vector<BenchRecorder::ShotRequest> requests; // index = capture tag
    // The newest picture of each kind, in the order kinds first appeared.
    std::vector<std::pair<BenchRecorder::ShotRequest, Renderer::FrameCapture>> latest;
    void keep(uint64_t tag, Renderer::FrameCapture&& capture) {
        if (tag >= requests.size()) return;
        const BenchRecorder::ShotRequest& r = requests[tag];
        for (auto& [req, cap] : latest) {
            if (req.kind == r.kind) {
                // Captures arrive in request order, so this one is newer.
                req = r;
                cap = std::move(capture);
                return;
            }
        }
        latest.emplace_back(r, std::move(capture));
    }
};

struct Application::CloudNoiseJob {
    std::chrono::steady_clock::time_point asked;
    double madeMs = 0.0; // written by the worker before the future is ready
    std::future<CloudNoiseData> data;
};

struct Application::Harness {
    static constexpr uint64_t kTag = 1ull << 62; // capture tags that are ours, not the benchmark's
    std::optional<float> fixedDt;
    std::string recordPath;
    harness::InputTape tape;     // being recorded
    harness::InputTape playback; // being played
    bool recording = false, playing = false;
    std::vector<harness::ShotPlan> shots;
    size_t nextShot = 0;
    size_t handedShots = 0; // pictures given to the writer (the quit waits for these, not for the files: the same frame count every run)
    std::unique_ptr<harness::ShotWriter> writer; // KKE_SHOTS: packs the PNG files (KKE_SHOT_THREADS)
    // What the frame-rate readout shows in a recording, summed from frame kSettleFrames on for the closing log line.
    static constexpr uint64_t kSettleFrames = 120;
    double pendingSaving = 0.0; // spent on pictures since the loop last read its clock
    double loopSeconds = 0.0, savingSeconds = 0.0;
    uint64_t loopFrames = 0;
    uint64_t quitAt = 0;
    uint64_t frame = 0; // frames run so far (the one running now)

    static std::unique_ptr<Harness> fromEnvironment() {
        auto logger = log::get("TestHarness");
        auto h = std::make_unique<Harness>();
        bool any = false;
        if (const char* v = dev::env("KKE_FIXED_DT"); v && *v) {
            h->fixedDt = harness::parseFixedDt(v);
            if (const std::optional<float> dt = h->fixedDt) logger->info("fixed frame time {:.6f} s", *dt);
            else logger->error("KKE_FIXED_DT='{}': expected frames a second (60) or seconds (0.0166)", v);
            any = true;
        }
        if (const char* v = dev::env("KKE_INPUT_RECORD"); v && *v) {
            h->recordPath = v;
            h->recording = any = true;
            logger->info("recording input to {}", v);
        }
        if (const char* v = dev::env("KKE_INPUT_PLAYBACK"); v && *v) {
            std::string error;
            if (h->playback.load(v, &error)) {
                h->playing = true;
                logger->info("playing input from {}: {} event(s) up to frame {}", v, h->playback.events().size(), h->playback.lastFrame());
            } else {
                logger->error("KKE_INPUT_PLAYBACK: {}", error);
            }
            any = true;
        }
        if (const char* v = dev::env("KKE_SHOTS"); v && *v) {
            std::string error;
            const std::optional<std::string> spec = harness::shotSpecFrom(v, &error); // "@file": the list in a file (task 122e)
            if (auto plan = spec ? harness::parseShotPlan(*spec, &error) : std::nullopt) h->shots = std::move(*plan);
            else logger->error("KKE_SHOTS: {}", error);
            int threads = harness::ShotWriter::defaultThreads(std::thread::hardware_concurrency());
            if (const char* t = dev::env("KKE_SHOT_THREADS"); t && *t) threads = kke::toInt(t);
            h->writer = std::make_unique<harness::ShotWriter>(threads);
            any = true;
        }
        if (const char* v = dev::env("KKE_QUIT_AT_FRAME"); v && *v) {
            h->quitAt = std::strtoull(v, nullptr, 10);
            any = true;
        }
        return any ? std::move(h) : nullptr;
    }

    // Hands this frame's recorded events to the window's queue: the next poll reads them.
    void pushDue(Window& window) {
        if (!playing) return;
        harness::pushTapeEvents(playback.due(frame), window, true);
    }

    void save(Renderer::FrameCapture&& c) {
        const size_t index = static_cast<size_t>(c.tag & ~kTag);
        if (index >= shots.size() || !writer) return;
        writer->write({ shots[index].frame, shots[index].path, c.width, c.height, std::move(c.rgba), std::move(c.rgb16) });
        ++handedShots;
    }

    // One frame of the loop took `seconds`, `saving` of them for the recording's pictures.
    void count(double seconds) {
        const double saving = std::exchange(pendingSaving, 0.0);
        if (shots.empty() || frame < kSettleFrames) return;
        loopSeconds += seconds;
        savingSeconds += std::min(saving, seconds);
        ++loopFrames;
    }
};

struct Application::LightProbeBake {
    ProbeBakeSettings settings;
    ProbeScene scene;
    LightProbeGrid previous, current;
    int bounce = 0;
    size_t next = 0;
    size_t total = 0; // probes x bounces
};

struct Application::LiveLightProbes {
    ProbeBakeSettings settings;
    float keep = 0.85f, budgetMs = 2.0f;
    // Instant bounce: `transfer` relights the grid every frame; `pending` is built over frames
    // (first for the grid, then again once the level has moved), the old one used meanwhile.
    bool instant = false;
    std::unique_ptr<ProbeTransfer> transfer, pending;
    float instantMs = 0.0f;
    ProbeScene scene;
    uint64_t geometry = 0, seenGeometry = 0; // probeSceneSignature(false) at the last gather / the last look
    float lookIn = 0.0f, stillFor = 0.0f;
    size_t next = 0;
    uint64_t sweeps = 0;
    bool upload = false; // relit probes not on the GPU yet
    // Off the main thread (players' frames): a copy of the grid relit on a worker from a copy of the
    // scene, swapped in when done. Joined before the next frame's physics, which the rays read.
    struct Slice {
        LightProbeGrid grid;
        ProbeScene scene;
        size_t next = 0, done = 0;
        uint64_t sweeps = 0;
        std::atomic<bool> stop{false}; // the frame wants the world back: drop the probe being traced and go
        size_t fixed = 0; // under the harness: exactly this many probes, waited for in full (the same every run)
        float slowestProbeMs = 0.0f;
    };
    float slowestProbeMs = 0.0f; // the last slice's slowest probe (probes.info().probeMs)
    float joinWaitMs = 0.0f;     // how long the frame last waited for the worker to stop (probes.info().waitMs)
    std::unique_ptr<Slice> slice;
    std::future<void> job; // last: destroyed (waited for) before what it uses
};

// startVideoRecording()'s capture tags (beside kScreenshotTag; the harness has bit 62).
inline constexpr uint64_t kVideoTag = 1ull << 60;

// A video recording (Application::startVideoRecording, ApplicationVideo.cpp).
struct Application::VideoRecording {
    std::string path;
    int fps = 30, quality = 30, speed = 8;
    std::unique_ptr<video::Recorder> recorder; // made with the first picture (its size is the window's then)
    double clock = 0.0;                        // game seconds since it started
    double next = 0.0;                         // the next picture is taken once the clock reaches this
    std::vector<std::pair<uint64_t, double>> asked; // pictures asked of the renderer: tag, and the time each shows
    uint64_t serial = 0;
    int waited = 0;                            // frames waited for the window to turn readable
    bool sound = false;                        // the mixer is capturing for it
    double stopAt = -1.0;                      // KKE_VIDEO_RECORD_SECONDS: stops by itself then (game seconds)
    std::string error;                         // the first thing that went wrong
};

} // namespace kke
