// Credit: see khy/BenchRecorder.h.
#include "khy/BenchRecorder.h"
#include "khy/Text.h"
#include "khy/Log.h"
#include "khy/StallSampler.h"
#include "khy/Platform.h"
#include "khy/BenchmarkReport.h"
#include "khy/FrameStats.h"

#include <nlohmann/json.hpp>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <ctime>
#include <functional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace khy {

namespace {

// ", mostly pads (SDL reading the joysticks) 14.1 ms": the part of the
// events stage that took over half of it, or "" when none did.
std::string eventsPartCause(const BenchRecorder::EventsParts& p, double stageMs) {
    char buf[160];
    if (p.padsMs > 0.5 * stageMs) {
        std::snprintf(buf, sizeof(buf), ", mostly pads (SDL reading the joysticks and gamepads) %.1f ms", p.padsMs);
    } else if (p.padLockMs > 0.5 * stageMs) {
        std::snprintf(buf, sizeof(buf), ", mostly waiting for the pad thread's joystick lock %.1f ms", p.padLockMs);
    } else if (p.systemMs > 0.5 * stageMs) {
        std::snprintf(buf, sizeof(buf), ", mostly system (SDL_PumpEvents: window system, D-Bus, udev) %.1f ms", p.systemMs);
    } else if (p.handlingMs > 0.5 * stageMs) {
        std::snprintf(buf, sizeof(buf), ", mostly handling events %.1f ms (slowest: %s %.1f ms)", p.handlingMs,
                      p.slowestEvent.empty() ? "?" : p.slowestEvent.c_str(), p.slowestEventMs);
    } else {
        return {};
    }
    return buf;
}

// platform::environment, not std::getenv: UTF-8 on every OS, so a results folder
// under a user name like "José" survives the trip from the launcher.
double envNumber(const char* name, double fallback) {
    const std::string vs = platform::environment(name);
    const char* v = vs.c_str();
    if (!v || !*v) return fallback;
    char* end = nullptr;
    const double d = std::strtod(v, &end);
    return end != v && std::isfinite(d) ? d : fallback;
}

// Which Stage a module lifecycle call belongs to (Application::run()).
BenchRecorder::Stage stageOfCall(const char* call) {
    auto is = [call](const char* s) { return std::strcmp(call, s) == 0; };
    if (is("onEvent") || is("onInput")) return BenchRecorder::Events;
    if (is("frameStart") || is("fixedUpdate")) return BenchRecorder::Simulate;
    if (is("update")) return BenchRecorder::Update;
    if (is("frameEnd")) return BenchRecorder::Idle;
    return BenchRecorder::Record; // renderUi, compute, renderShadow, prepass, render, renderOverlay
}

// "2026-09-27 08:30:12.345" in local time: the log's own time stamp format.
std::string localTime(double epochMs) {
    const std::time_t secs = static_cast<std::time_t>(epochMs / 1000.0);
    const int ms = static_cast<int>(std::fmod(epochMs, 1000.0));
    char buf[40] = "unknown";
    if (const std::tm* tm = std::localtime(&secs)) {
        char date[32];
        std::strftime(date, sizeof(date), "%Y-%m-%d %H:%M:%S", tm);
        std::snprintf(buf, sizeof(buf), "%s.%03d", date, ms);
    }
    return buf;
}

double round3(double v) { return std::round(v * 1000.0) / 1000.0; }

nlohmann::json stats(std::vector<double> v) {
    if (v.empty()) return nullptr;
    double sum = 0.0;
    for (double x : v) sum += x;
    return { { "avg", round3(sum / static_cast<double>(v.size())) }, { "p50", round3(percentile(v, 50)) }, { "p95", round3(percentile(v, 95)) },
             { "p99", round3(percentile(v, 99)) }, { "max", round3(*std::max_element(v.begin(), v.end())) } };
}

// Frames per second over the slowest `fraction` of frames (their mean time).
double lowFps(std::vector<double> ms, double fraction) {
    if (ms.empty()) return 0.0;
    std::sort(ms.begin(), ms.end(), std::greater<double>());
    const size_t n = std::max<size_t>(1, static_cast<size_t>(static_cast<double>(ms.size()) * fraction));
    double total = 0.0;
    for (size_t i = 0; i < n; ++i) total += ms[i];
    return total > 0.0 ? 1000.0 * static_cast<double>(n) / total : 0.0;
}

} // namespace

const char* BenchRecorder::stageName(int stage) {
    static const char* const kNames[kStageCount] = { "events", "simulate", "update", "gpu_wait", "record", "present", "idle" };
    return stage >= 0 && stage < kStageCount ? kNames[stage] : "?";
}

std::string BenchRecorder::reportDir(const std::string& benchDir, const std::string& fallback) {
    return benchDir.empty() ? fallback : benchDir;
}

std::optional<BenchRecorder::Options> BenchRecorder::fromEnvironment() {
    const std::string vs = platform::environment("KHY_BENCHMARK");
    const char* v = vs.c_str();
    if (!v || !*v || std::strcmp(v, "0") == 0) return std::nullopt;
    Options o;
    const double seconds = envNumber("KHY_BENCHMARK", o.seconds);
    if (seconds > 1.0) o.seconds = seconds; // "1" = on, default length
    o.warmup = std::max(0.0, envNumber("KHY_BENCH_WARMUP", o.warmup));
    o.dir = reportDir(platform::environment("KHY_BENCH_DIR"), o.dir);
    if (const std::string n = platform::environment("KHY_BENCH_NAME"); !n.empty()) o.name = n;
    if (const std::string s = platform::environment("KHY_BENCH_VSYNC"); !s.empty() && s != "0") o.uncapped = false;
    if (platform::environment("KHY_BENCH_SHOTS") == "0") o.screenshots = false;
    // KHY_BENCH_HITCH=<factor>:<ms>: a finer hitch rule, e.g. 1.1:2 with vsync on finds the frames that
    // just miss 16.7 ms (task 148); the default 2:8 only finds the big ones.
    if (const std::string s = platform::environment("KHY_BENCH_HITCH"); !s.empty() && !parseHitchRule(s.c_str(), o))
        log::get("Bench")->warn("KHY_BENCH_HITCH \"{}\" is not a hitch rule: ignored", s);
    return o;
}

bool BenchRecorder::parseHitchRule(const char* text, Options& o) {
    if (!text) return false;
    char* end = nullptr;
    const double factor = std::strtod(text, &end);
    if (end == text || *end != ':') return false;
    const char* msText = end + 1;
    const double ms = std::strtod(msText, &end);
    if (end == msText || *end != '\0' || !(factor >= 1.0) || !(ms >= 0.0) || factor > 100.0 || ms > 10000.0) return false;
    o.hitchFactor = factor;
    o.hitchMinMs = ms;
    return true;
}

BenchRecorder::BenchRecorder(Options options) : m_options(std::move(options)) { m_recent.reserve(61); }

void BenchRecorder::setModules(std::vector<std::string> names, std::vector<double> initMs) {
    m_moduleNames = std::move(names);
    m_moduleInitMs = std::move(initMs);
    m_moduleInitMs.resize(m_moduleNames.size(), 0.0);
    m_moduleTotals.assign(m_moduleNames.size(), {});
    m_moduleFrameMs.assign(m_moduleNames.size(), 0.0);
    m_moduleFramePeak.assign(m_moduleNames.size(), 0.0);
}

void BenchRecorder::beginFrame(double tSeconds, double epochMs, double gameSeconds, double gameStep) {
    m_frame.t = tSeconds;
    m_gameClock = m_gameClock || gameStep > 0.0;
    m_frameGame = gameSeconds;
    m_frameGameStep = gameStep;
    m_frame.epochMs = epochMs;
    m_frame.stageMs.fill(0.0);
    m_frame.modules.clear();
    m_frame.events.clear();
    m_frame.eventsParts = {};
    m_frame.gpuMs = -1.0;
    m_frame.fixedSteps = m_frame.maxFixedSteps = 0;
    if (m_measureStart < 0.0 && (m_gameClock ? gameSeconds >= m_options.warmup - 1e-9 : tSeconds >= m_options.warmup)) {
        m_measureStart = tSeconds;
        m_measureStartGame = gameSeconds;
    }
}

void BenchRecorder::setEventsParts(EventsParts parts) {
    addSection("events: pads", parts.padsMs);
    addSection("events: pad lock", parts.padLockMs);
    addSection("events: system", parts.systemMs);
    addSection("events: handling", parts.handlingMs);
    m_frame.eventsParts = std::move(parts);
}

void BenchRecorder::addModule(int module, const char* stage, double ms) {
    if (module < 0 || module >= static_cast<int>(m_moduleNames.size())) return;
    m_frame.modules.push_back({ module, stage, ms });
}

BenchRecorder::NamedTotal& BenchRecorder::namedTotal(std::vector<NamedTotal>& list, std::string_view name) {
    for (NamedTotal& t : list)
        if (t.name == name) return t;
    list.push_back({});
    list.back().name = std::string(name);
    return list.back();
}

void BenchRecorder::addSection(const char* name, double ms) { namedTotal(m_sections, name).frameMs += ms; }

void BenchRecorder::addGpuPass(const std::string& name, double ms) { namedTotal(m_gpuPasses, name).frameMs += ms; }

void BenchRecorder::addPart(const char* name, double ms) {
    for (PartTotal& p : m_parts)
        if (p.name == name) {
            p.frameMs += ms;
            return;
        }
    // A part seen first part-way through counts 0 ms in the frames before.
    const size_t before = m_parts.empty() ? 0 : m_parts.front().frames.size();
    m_parts.push_back({});
    m_parts.back().name = name;
    m_parts.back().frames.assign(before, 0.0);
    m_parts.back().frameMs = ms;
}

void BenchRecorder::setCount(const char* name, double value) {
    for (PartTotal& p : m_counts)
        if (p.name == name) {
            p.frameMs = std::max(p.frameMs, value);
            return;
        }
    const size_t before = m_counts.empty() ? 0 : m_counts.front().frames.size();
    m_counts.push_back({});
    m_counts.back().name = name;
    m_counts.back().frames.assign(before, 0.0);
    m_counts.back().frameMs = value;
}

// Ends a frame for the sections or the GPU passes: a measured frame adds to
// the totals; every frame clears its scratch.
void BenchRecorder::foldNamed(std::vector<NamedTotal>& list, bool measured) {
    for (NamedTotal& t : list) {
        if (measured) {
            t.totalMs += t.frameMs;
            t.worstFrameMs = std::max(t.worstFrameMs, t.frameMs);
            if (t.frameMs > 0.0) ++t.frames;
        }
        t.frameMs = 0.0;
    }
}

void BenchRecorder::addEvent(const std::string& what) {
    m_frame.events.push_back(what);
    ++m_eventCount;
    if (m_events.size() < kMaxEventsKept) m_events.push_back({ m_measureStart >= 0.0 ? m_frame.t - m_measureStart : m_frame.t - m_options.warmup, what });
}

void BenchRecorder::setFrameInfo(double gpuMs, int fixedSteps, int maxFixedSteps) {
    m_frame.gpuMs = gpuMs;
    m_frame.fixedSteps = fixedSteps;
    m_frame.maxFixedSteps = maxFixedSteps;
}

double BenchRecorder::rollingMedian() const {
    if (m_recent.empty()) return 0.0;
    std::vector<double> v = m_recent;
    std::nth_element(v.begin(), v.begin() + static_cast<std::ptrdiff_t>(v.size() / 2), v.end());
    return v[v.size() / 2];
}

void BenchRecorder::endFrame(double wallMs, double residentMb) {
    if (residentMb <= 0.0) residentMb = m_lastResidentMb;
    const double median = rollingMedian();
    const bool excluded = m_excludeFrame;
    m_excludeFrame = false;
    const bool measured = m_measureStart >= 0.0 && !done() && !excluded;
    if (excluded && m_measureStart >= 0.0 && !done()) {
        ++m_excludedFrames;
        m_excludedMs += wallMs;
    }
    m_lastT = m_frame.t + wallMs / 1000.0;
    m_lastGame = m_frameGame + m_frameGameStep;

    if (measured) {
        const size_t n = m_frameMs.size();
        const bool hitch = m_recent.size() >= 10 && wallMs > median * m_options.hitchFactor && wallMs > median + m_options.hitchMinMs;

        m_frameMs.push_back(wallMs);
        m_frameT.push_back(m_frame.t - m_measureStart);
        m_gpuMs.push_back(m_frame.gpuMs);
        std::array<float, kStageCount> st{};
        for (int s = 0; s < kStageCount; ++s) st[static_cast<size_t>(s)] = static_cast<float>(m_frame.stageMs[static_cast<size_t>(s)]);
        m_stageMs.push_back(st);
        m_residentMb.push_back(static_cast<float>(residentMb));
        m_isHitch.push_back(hitch ? 1 : 0);
        if (m_frame.maxFixedSteps > 0 && m_frame.fixedSteps >= m_frame.maxFixedSteps) ++m_simBehindFrames;
        if (m_residentStartMb < 0.0) m_residentStartMb = residentMb;
        m_residentPeakMb = std::max(m_residentPeakMb, residentMb);
        m_residentEndMb = residentMb;

        std::fill(m_moduleFrameMs.begin(), m_moduleFrameMs.end(), 0.0);
        for (const ModuleTime& m : m_frame.modules) {
            ModuleTotal& t = m_moduleTotals[static_cast<size_t>(m.module)];
            t.totalMs += m.ms;
            auto call = std::find_if(t.calls.begin(), t.calls.end(), [&](const auto& c) { return std::strcmp(c.first, m.stage) == 0; });
            if (call == t.calls.end()) t.calls.emplace_back(m.stage, m.ms);
            else call->second += m.ms;
            if (m.ms > t.maxMs) {
                t.maxMs = m.ms;
                t.maxStage = m.stage;
            }
            m_moduleFrameMs[static_cast<size_t>(m.module)] += m.ms;
        }
        for (size_t i = 0; i < m_moduleFrameMs.size(); ++i) m_moduleFramePeak[i] = std::max(m_moduleFramePeak[i], m_moduleFrameMs[i]);

        if (hitch) {
            ++m_hitchCount;
            m_hitchExtraMs += wallMs - median;
            Hitch h;
            h.tSeconds = m_frame.t - m_measureStart;
            h.epochMs = m_frame.epochMs;
            h.frameMs = wallMs;
            h.medianMs = median;
            h.stageMs = m_frame.stageMs;
            h.gpuMs = m_frame.gpuMs;
            h.fixedSteps = m_frame.fixedSteps;
            h.residentMb = residentMb;
            h.residentDeltaMb = residentMb - m_lastResidentMb;
            h.events = m_frame.events;
            ++m_hitchBySeverity[wallMs < 50.0 ? 0 : wallMs < 250.0 ? 1 : 2];

            std::vector<ModuleTime> calls = m_frame.modules;
            std::sort(calls.begin(), calls.end(), [](const ModuleTime& a, const ModuleTime& b) { return a.ms > b.ms; });
            if (calls.size() > 3) calls.resize(3);
            h.topModules = calls;

            // The stage that grew most over its usual time.
            int worst = -1;
            double worstExtra = 0.0, accounted = 0.0;
            for (int s = 0; s < kStageCount; ++s) {
                accounted += m_frame.stageMs[static_cast<size_t>(s)];
                const double usual = n ? m_stageTotal[static_cast<size_t>(s)] / static_cast<double>(n) : 0.0;
                const double extra = m_frame.stageMs[static_cast<size_t>(s)] - usual;
                if (extra > worstExtra) {
                    worstExtra = extra;
                    worst = s;
                }
            }
            char buf[256];
            const double unaccounted = wallMs - accounted;
            if (worst < 0 || unaccounted > worstExtra) {
                std::snprintf(buf, sizeof(buf), "%.1f ms outside the engine's own work (the OS paused the game, or the window was busy)",
                              unaccounted);
                h.cause = buf;
            } else {
                const double usual = n ? m_stageTotal[static_cast<size_t>(worst)] / static_cast<double>(n) : 0.0;
                std::snprintf(buf, sizeof(buf), "%s took %.1f ms (usually %.1f ms)", stageName(worst), m_frame.stageMs[static_cast<size_t>(worst)], usual);
                h.cause = buf;
                if (worst == GpuWait) h.cause += ": the GPU was behind";
                // The module call that dominated that stage, if one did.
                const ModuleTime* top = nullptr;
                for (const ModuleTime& m : m_frame.modules)
                    if (stageOfCall(m.stage) == worst && (!top || m.ms > top->ms)) top = &m;
                if (top && top->ms > 0.5 * m_frame.stageMs[static_cast<size_t>(worst)]) {
                    std::snprintf(buf, sizeof(buf), ", mostly %s %s() %.1f ms", m_moduleNames[static_cast<size_t>(top->module)].c_str(), top->stage, top->ms);
                    h.cause += buf;
                } else if (worst == Events) {
                    h.cause += eventsPartCause(m_frame.eventsParts, m_frame.stageMs[static_cast<size_t>(Events)]);
                }
            }
            if (!h.events.empty()) h.cause += "; also this frame: " + h.events.front();
            if (m_hitches.size() < kMaxHitchesKept) m_hitches.push_back(std::move(h));
        }
        for (int s = 0; s < kStageCount; ++s) m_stageTotal[static_cast<size_t>(s)] += m_frame.stageMs[static_cast<size_t>(s)];
        if (m_options.screenshots) pickShots(m_frame.t - m_measureStart, wallMs);
    }
    foldNamed(m_sections, measured);
    foldNamed(m_gpuPasses, measured);
    for (std::vector<PartTotal>* list : { &m_parts, &m_counts })
        for (PartTotal& p : *list) {
            if (measured) p.frames.push_back(p.frameMs);
            p.frameMs = 0.0;
        }
    if (excluded) {
        m_lastResidentMb = residentMb;
        return; // a screenshot frame says nothing about the game's usual pace
    }

    // Every frame (warm-up too) primes the median, hitches included: a
    // lasting slow-down becomes the new normal after a second or so.
    constexpr size_t kWindow = 61;
    if (m_recent.size() < kWindow) m_recent.push_back(wallMs);
    else m_recent[m_recentNext] = wallMs;
    m_recentNext = (m_recentNext + 1) % kWindow;
    m_lastResidentMb = residentMb;
}

// Called for each measured frame. tMeasured: when it began, in seconds
// since measuring started.
void BenchRecorder::pickShots(double tMeasured, double wallMs) {
    // At most one picture a second, so a slow machine (a few frames a
    // second) still measures mostly game frames.
    // `unit` names the value in the label ("worst-frame_23ms_at-4.0s"); a
    // view has no value and passes nullptr.
    auto request = [&](const std::string& kind, const char* unit, double value, double at) {
        if (m_shotRequestCount >= kMaxShotRequests || tMeasured - m_lastShotAt < 1.0) return false;
        m_lastShotAt = tMeasured;
        ++m_shotRequestCount;
        char buf[96];
        std::string label = kind;
        if (unit) {
            std::snprintf(buf, sizeof(buf), "%.0f%s", value, unit);
            label += '_';
            label += buf;
        }
        std::snprintf(buf, sizeof(buf), "_at-%.1fs", at);
        label += buf;
        m_shotRequests.push_back({ kind, label, at, value });
        return true;
    };
    // The slowest frame: each new record at least 10% worse than the last
    // picture (the first second sets records often).
    if (wallMs > m_shotWorstMs * 1.1 && request("worst-frame", "ms", wallMs, tMeasured)) m_shotWorstMs = wallMs;
    // Whole seconds: the slowest and the fastest so far (3% apart from the
    // last picture of that kind, so a steady game isn't pictured twice a second).
    const int second = static_cast<int>(tMeasured);
    if (second != m_second) {
        const double span = tMeasured - m_secondStart;
        if (m_secondFrames > 0 && span > 0.5) {
            const double fps = m_secondFrames / span;
            const double at = tMeasured; // the picture is of the frame right after that second
            if ((m_shotSlowFps <= 0.0 || fps < m_shotSlowFps * 0.97) && request("slowest-second", "fps", fps, at)) m_shotSlowFps = fps;
            if (fps > m_shotFastFps * 1.03 && request("fastest-second", "fps", fps, at)) m_shotFastFps = fps;
        }
        m_second = second;
        m_secondStart = tMeasured;
        m_secondFrames = 0;
    }
    ++m_secondFrames;
    // Three views spread over the run: what the demo looks like.
    static constexpr double kViewAt[3] = { 0.1, 0.5, 0.9 };
    // With the game's clock the views are spread over the game's measured seconds (the run's own pace varies).
    const double progress = m_gameClock ? m_frameGame - m_measureStartGame : tMeasured;
    if (m_viewsTaken < 3 && progress >= kViewAt[m_viewsTaken] * m_options.seconds &&
        request("view-" + std::to_string(m_viewsTaken + 1) + "-of-3", nullptr, 0.0, tMeasured))
        ++m_viewsTaken;
}

std::vector<BenchRecorder::ShotRequest> BenchRecorder::takeShotRequests() {
    std::vector<ShotRequest> out;
    out.swap(m_shotRequests);
    return out;
}

void BenchRecorder::shotSaved(const ShotRequest& shot, const std::string& file) {
    for (auto& [s, f] : m_shots) {
        if (s.kind == shot.kind) {
            s = shot;
            f = file;
            return;
        }
    }
    m_shots.emplace_back(shot, file);
}

nlohmann::json BenchRecorder::namedJson(const std::vector<NamedTotal>& list, double frames) {
    std::vector<const NamedTotal*> order;
    order.reserve(list.size());
    for (const NamedTotal& t : list) order.push_back(&t);
    std::sort(order.begin(), order.end(), [](const NamedTotal* a, const NamedTotal* b) { return a->totalMs > b->totalMs; });
    nlohmann::json out = nlohmann::json::array();
    for (const NamedTotal* t : order)
        out.push_back({ { "name", t->name }, { "avg_ms_per_frame", round3(t->totalMs / frames) }, { "worst_frame_ms", round3(t->worstFrameMs) }, { "frames", t->frames } });
    return out;
}

const char* BenchRecorder::Hitch::severity() const {
    if (frameMs < 50.0) return "minor";
    if (frameMs < 250.0) return "major";
    return "freeze";
}

nlohmann::json BenchRecorder::toJson(const std::vector<std::pair<std::string, std::string>>& system,
                                     const std::vector<std::pair<std::string, std::string>>& config,
                                     const std::vector<std::string>& brokenModules) const {
    using nlohmann::json;
    json j;
    j["format"] = "khy-benchmark-game/1";
    j["system"] = json::object();
    for (const auto& [k, v] : system) j["system"][k] = v;
    j["config"] = json::object();
    for (const auto& [k, v] : config) j["config"][k] = v;
    j["config"]["measure_s"] = m_options.seconds;
    j["config"]["warmup_s"] = m_options.warmup;
    // "game": measure_s and warmup_s are seconds of the game (a fixed time step, KHY_FIXED_DT); "wall": real seconds.
    j["config"]["clock"] = m_gameClock ? "game" : "wall";
    j["config"]["uncapped"] = m_options.uncapped;
    j["config"]["hitch_rule"] = "frame > " + khy::floatText(m_options.hitchFactor).substr(0, 4) + " x median of the last 61 frames and > median + " +
                                std::to_string(static_cast<int>(m_options.hitchMinMs)) + " ms";
    j["broken_modules"] = brokenModules;
    j["load_s"] = m_loadSeconds >= 0.0 ? json(round3(m_loadSeconds)) : json(nullptr);

    // --- Summary -----------------------------------------------------------
    json s;
    double total = 0.0;
    for (double ms : m_frameMs) total += ms;
    s["frames"] = m_frameMs.size();
    s["screenshot_frames"] = m_excludedFrames; // not measured: they copied or read back a screenshot
    // The measured stretch of time, screenshot frames included (they only
    // leave the frame statistics): a slow machine that took pictures still
    // ran for as long as it was asked.
    s["seconds"] = round3((total + m_excludedMs) / 1000.0);
    // The game's clock: how much of the game those wall seconds covered (= measure_s).
    if (m_gameClock && m_measureStartGame >= 0.0) s["game_seconds"] = round3(std::min(m_lastGame - m_measureStartGame, m_options.seconds));
    s["fps_avg"] = round3(total > 0.0 ? 1000.0 * static_cast<double>(m_frameMs.size()) / total : 0.0);
    s["fps_1pct_low"] = round3(lowFps(m_frameMs, 0.01));
    s["fps_0_1pct_low"] = round3(lowFps(m_frameMs, 0.001));
    s["frame_ms"] = stats(m_frameMs);
    std::vector<double> gpu;
    for (double g : m_gpuMs)
        if (g >= 0.0) gpu.push_back(g);
    s["gpu_ms"] = stats(gpu);
    FrameStats::Summary fs;
    fs.frames = static_cast<int>(m_frameMs.size());
    fs.low1Fps = s["fps_1pct_low"].get<double>();
    s["verdict"] = FrameStats::verdict(fs);
    s["sim_behind_frames"] = m_simBehindFrames;
    s["memory_mb"] = { { "start", round3(std::max(0.0, m_residentStartMb)) }, { "peak", round3(m_residentPeakMb) }, { "end", round3(m_residentEndMb) } };
    const double minutes = total / 60000.0;
    s["hitches"] = { { "count", m_hitchCount },
                     { "minor", m_hitchBySeverity[0] },
                     { "major", m_hitchBySeverity[1] },
                     { "freeze", m_hitchBySeverity[2] },
                     { "per_minute", round3(minutes > 0.0 ? m_hitchCount / minutes : 0.0) },
                     { "time_lost_ms", round3(m_hitchExtraMs) } };
    j["summary"] = s;

    // --- Where the time goes -------------------------------------------------
    json stages = json::object();
    for (int st = 0; st < kStageCount; ++st) {
        std::vector<double> v;
        v.reserve(m_stageMs.size());
        for (const auto& f : m_stageMs) v.push_back(static_cast<double>(f[static_cast<size_t>(st)]));
        stages[stageName(st)] = stats(v);
    }
    j["stages_ms"] = stages;

    std::vector<size_t> order(m_moduleNames.size());
    for (size_t i = 0; i < order.size(); ++i) order[i] = i;
    std::sort(order.begin(), order.end(), [&](size_t a, size_t b) { return m_moduleTotals[a].totalMs > m_moduleTotals[b].totalMs; });
    json modules = json::array();
    const double frames = static_cast<double>(std::max<size_t>(1, m_frameMs.size()));
    for (size_t i : order) {
        const ModuleTotal& t = m_moduleTotals[i];
        modules.push_back({ { "name", m_moduleNames[i] },
                            { "avg_ms_per_frame", round3(t.totalMs / frames) },
                            { "worst_frame_ms", round3(m_moduleFramePeak[i]) },
                            { "worst_call_ms", round3(t.maxMs) },
                            { "worst_call", t.maxStage },
                            { "init_ms", round3(m_moduleInitMs[i]) } });
        json calls = json::object();
        for (const auto& [stage, ms] : t.calls) calls[stage] = round3(ms / frames);
        modules.back()["calls"] = calls; // ms per frame for each lifecycle call
    }
    j["modules"] = modules;
    // The engine's own CPU work outside module calls, and the GPU per pass.
    j["sections"] = namedJson(m_sections, frames);
    j["gpu_passes"] = namedJson(m_gpuPasses, frames);
    // Parts of module calls (addPart): ms a frame, inside their module's time.
    json parts = json::array();
    for (const PartTotal& p : m_parts) parts.push_back({ { "name", p.name }, { "ms_per_frame", stats(p.frames) } });
    j["parts"] = parts;
    json counts = json::array();
    for (const PartTotal& p : m_counts) counts.push_back({ { "name", p.name }, { "per_frame", stats(p.frames) } });
    j["counts"] = counts;

    // --- Per second ------------------------------------------------------------
    json cols = { "t_s", "fps", "frame_avg_ms", "frame_max_ms", "gpu_avg_ms" };
    for (int st = 0; st < kStageCount; ++st) cols.push_back(std::string(stageName(st)) + "_avg_ms");
    cols.push_back("rss_mb");
    cols.push_back("hitches");
    json rows = json::array();
    size_t i = 0;
    while (i < m_frameMs.size()) {
        const double second = std::floor(m_frameT[i]);
        double sum = 0.0, max = 0.0, gpuSum = 0.0;
        int gpuN = 0, hitches = 0;
        std::array<double, kStageCount> stSum{};
        size_t j0 = i;
        for (; i < m_frameMs.size() && std::floor(m_frameT[i]) == second; ++i) {
            sum += m_frameMs[i];
            max = std::max(max, m_frameMs[i]);
            if (m_gpuMs[i] >= 0.0) {
                gpuSum += m_gpuMs[i];
                ++gpuN;
            }
            for (int st = 0; st < kStageCount; ++st) stSum[static_cast<size_t>(st)] += static_cast<double>(m_stageMs[i][static_cast<size_t>(st)]);
            hitches += m_isHitch[i];
        }
        const double n = static_cast<double>(i - j0);
        json row = { second, round3(sum > 0.0 ? 1000.0 * n / sum : 0.0), round3(sum / n), round3(max), gpuN ? json(round3(gpuSum / gpuN)) : json(nullptr) };
        for (int st = 0; st < kStageCount; ++st) row.push_back(round3(stSum[static_cast<size_t>(st)] / n));
        row.push_back(round3(static_cast<double>(m_residentMb[i - 1])));
        row.push_back(hitches);
        rows.push_back(row);
    }
    j["per_second"] = { { "columns", cols }, { "rows", rows } };

    // --- Hitches and events --------------------------------------------------
    json hitches = json::array();
    for (const Hitch& h : m_hitches) {
        json st = json::object();
        for (int k = 0; k < kStageCount; ++k) st[stageName(k)] = round3(h.stageMs[static_cast<size_t>(k)]);
        json top = json::array();
        for (const ModuleTime& m : h.topModules) top.push_back({ { "module", m_moduleNames[static_cast<size_t>(m.module)] }, { "call", m.stage }, { "ms", round3(m.ms) } });
        hitches.push_back({ { "t_s", round3(h.tSeconds) },
                            { "time", localTime(h.epochMs) },
                            { "frame_ms", round3(h.frameMs) },
                            { "median_ms", round3(h.medianMs) },
                            { "severity", h.severity() },
                            { "cause", h.cause },
                            { "stages_ms", st },
                            { "top_calls", top },
                            { "gpu_ms", h.gpuMs >= 0.0 ? json(round3(h.gpuMs)) : json(nullptr) },
                            { "fixed_steps", h.fixedSteps },
                            { "rss_mb", round3(h.residentMb) },
                            { "rss_delta_mb", round3(h.residentDeltaMb) },
                            { "events", h.events } });
    }
    j["hitches"] = hitches;
    j["hitches_not_listed"] = m_hitchCount - static_cast<int>(m_hitches.size());
    json events = json::array();
    for (const Event& e : m_events) events.push_back({ { "t_s", round3(e.t) }, { "what", e.what } });
    j["events"] = events;
    json shots = json::array();
    for (const auto& [shot, file] : m_shots) shots.push_back({ { "kind", shot.kind }, { "file", file }, { "t_s", std::round(shot.tSeconds * 10.0) / 10.0 }, { "value", std::round(shot.value * 10.0) / 10.0 } });
    j["screenshots"] = shots;
    j["events_not_listed"] = m_eventCount - static_cast<int>(m_events.size());
    // KHY_STALL_SAMPLE runs: the stacks a slow SDL_PumpEvents (or other watched call) was caught in.
    if (StallSampler::get().enabled() || StallSampler::get().slowScopes() > 0) {
        json stalls = json::array();
        for (const StallSampler::Stack& sHere : StallSampler::get().stacks(16)) {
            json one = { { "scope", sHere.scope }, { "samples", sHere.samples }, { "slow_calls", sHere.stalls }, { "worst_ms", round3(sHere.worstMs) }, { "frames", sHere.frames } };
            if (!sHere.thread.empty()) one["meanwhile_thread"] = sHere.thread; // another thread inside the same library then
            stalls.push_back(one);
        }
        j["stall_stacks"] = stalls;
        j["stall_limit_ms"] = StallSampler::get().limitMs();
        j["stall_slow_calls"] = StallSampler::get().slowScopes();
    }
    return j;
}

std::string BenchRecorder::summaryLine(const nlohmann::json& report) {
    using json = nlohmann::json;
    const json& s = report.value("summary", json::object());
    const int frames = s.value("frames", 0);
    if (frames <= 0) return {};
    const auto stat = [&](const char* key, const char* which) {
        const auto it = s.find(key); // null when nothing was measured (no GPU timings on GL)
        return it != s.end() && it->is_object() ? it->value(which, 0.0) : 0.0;
    };
    double physics = 0.0;
    std::vector<std::pair<double, std::string>> modules;
    for (const json& m : report.value("modules", json::array())) {
        const json& calls = m.value("calls", json::object());
        physics += calls.value("fixedUpdate", 0.0);
        modules.emplace_back(m.value("avg_ms_per_frame", 0.0), m.value("name", std::string("?")));
    }
    std::sort(modules.begin(), modules.end(), [](const auto& a, const auto& b) { return a.first > b.first; });
    char line[512];
    int n = std::snprintf(line, sizeof line, "%d frames: frame %.2f ms (p99 %.2f, max %.2f), physics %.2f ms, gpu %.2f ms (p99 %.2f)", frames,
                          stat("frame_ms", "avg"), stat("frame_ms", "p99"), stat("frame_ms", "max"), physics, stat("gpu_ms", "avg"), stat("gpu_ms", "p99"));
    for (size_t i = 0; i < modules.size() && i < 3 && n > 0 && n < int(sizeof line); ++i)
        n += std::snprintf(line + n, sizeof line - size_t(n), "%s%s %.2f", i == 0 ? "; most: " : ", ", modules[i].second.c_str(), modules[i].first);
    std::string out = line;
    // Counts (setCount) as "name avg/max".
    for (const json& c : report.value("counts", json::array())) {
        const json& f = c.value("per_frame", json::object());
        if (!f.is_object()) continue;
        std::snprintf(line, sizeof line, "%s%s %.0f/%.0f", out.find("; counts: ") == std::string::npos ? "; counts: " : ", ",
                      c.value("name", std::string("?")).c_str(), f.value("avg", 0.0), f.value("max", 0.0));
        out += line;
    }
    return out;
}

std::string BenchRecorder::budgetLine(const nlohmann::json& report, double budgetMs) {
    using json = nlohmann::json;
    const json& s = report.value("summary", json::object());
    if (s.value("frames", 0) <= 0 || !(budgetMs > 0.0)) return {};
    const auto it = s.find("frame_ms");
    const double avg = it != s.end() && it->is_object() ? it->value("avg", 0.0) : 0.0;
    const double p95 = it != s.end() && it->is_object() ? it->value("p95", 0.0) : 0.0;
    const double low = s.value("fps_1pct_low", 0.0);
    const double lowMs = low > 0.0 ? 1000.0 / low : 0.0;
    // Smooth: even the slowest 1% of frames came in on time. Then: the usual frame did, the slow moments didn't. Else: it didn't.
    const char* verdict = p95 <= budgetMs && lowMs <= budgetMs ? "within it, even the slowest 1% of frames"
                          : p95 <= budgetMs                     ? "within it for 95% of frames, over it in the slowest moments"
                          : avg <= budgetMs                     ? "within it on average, over it in more than 5% of frames"
                                                                : "over it on average";
    char line[320];
    std::snprintf(line, sizeof line, "frame %.2f ms avg, %.2f ms p95, 1%% low %.1f fps (%.2f ms), against a %.1f ms budget (%.0f fps): %s", avg, p95,
                  low, lowMs, budgetMs, 1000.0 / budgetMs, verdict);
    return line;
}

} // namespace khy
