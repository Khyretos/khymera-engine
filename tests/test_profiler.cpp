#include "TestEnv.h"
#include "khy/Profiler.h"

#include <gtest/gtest.h>

#include <nlohmann/json.hpp>

#include <algorithm>
#include <chrono>
#include <cstdint>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <set>
#include <sstream>
#include <string>
#include <thread>
#include <vector>

// The profiler (docs/PROFILING.md): zones and counters into a capture, the
// capture into a Chrome Trace file Perfetto opens, rolling per-module
// times for the Performance panel.

namespace {

using khy::Profiler;

void spin(double ms) {
    const auto until = std::chrono::steady_clock::now() + std::chrono::duration<double, std::milli>(ms);
    while (std::chrono::steady_clock::now() < until) {
    }
}

// The compiler may drop a new/delete pair it can see through ([expr.new]); a pointer that
// escapes to a volatile global is a real allocation.
void* volatile g_sink = nullptr;
template <typename T>
T* kept(T* p) {
    g_sink = p;
    return p;
}

nlohmann::json parse(const std::string& text) {
    return nlohmann::json::parse(text);
}

} // namespace

TEST(Profiler, ZonesOutsideACaptureAreFreeAndRecordNothing) {
    Profiler p;
    const uint32_t id = p.intern("idle");
    EXPECT_FALSE(p.capturing());
    {
        Profiler::Scope s(id, p);
        spin(0.2);
    }
    p.counter(id, 1.0);
    ASSERT_TRUE(p.startCapture({}));
    ASSERT_TRUE(p.stopCapture());
    EXPECT_TRUE(p.summary().empty());
}

TEST(Profiler, NamesAreInternedOnce) {
    Profiler p;
    const uint32_t a = p.intern("Physics.update");
    EXPECT_EQ(p.intern("Physics.update"), a);
    EXPECT_NE(p.intern("Audio.update"), a);
    EXPECT_EQ(p.name(a), "Physics.update");
    EXPECT_EQ(p.name(9999), "?");
    // A module call by its two literals: the same id every time, "Module.stage".
    const char* mod = "Physics";
    const char* stage = "update";
    EXPECT_EQ(p.moduleZone(mod, stage), a);
    EXPECT_EQ(p.moduleZone(mod, stage), a);
}

TEST(Profiler, ACaptureHoldsNestedZonesInOrder) {
    Profiler p;
    const uint32_t outer = p.intern("outer"), inner = p.intern("inner");
    ASSERT_TRUE(p.startCapture({}));
    {
        Profiler::Scope o(outer, p);
        spin(0.3);
        {
            Profiler::Scope i(inner, p);
            spin(0.3);
        }
        spin(0.3);
    }
    ASSERT_TRUE(p.stopCapture());
    const auto zones = p.summary();
    ASSERT_EQ(zones.size(), 2u);
    EXPECT_EQ(zones[0].name, "outer"); // longest first
    EXPECT_EQ(zones[1].name, "inner");
    EXPECT_GE(zones[0].totalMs, zones[1].totalMs);
    EXPECT_GE(zones[1].totalMs, 0.25);
    EXPECT_EQ(zones[0].calls, 1u);

    // In the file the outer zone starts first and contains the inner one.
    const auto trace = parse(p.traceJson());
    double outerTs = -1, outerDur = 0, innerTs = -1, innerDur = 0;
    for (const auto& e : trace["traceEvents"]) {
        if (e.value("ph", "") != "X") continue;
        if (e["name"] == "outer") { outerTs = e["ts"]; outerDur = e["dur"]; }
        if (e["name"] == "inner") { innerTs = e["ts"]; innerDur = e["dur"]; }
    }
    ASSERT_GE(outerTs, 0.0);
    ASSERT_GE(innerTs, 0.0);
    EXPECT_LE(outerTs, innerTs);
    EXPECT_GE(outerTs + outerDur, innerTs + innerDur - 0.01);
}

TEST(Profiler, TheTraceIsValidChromeTraceJsonWithASummary) {
    Profiler p;
    const uint32_t z = p.intern("zone \"quoted\"\\path"), c = p.intern("GPU frame ms");
    ASSERT_TRUE(p.startCapture({}));
    { Profiler::Scope s(z, p); spin(0.1); }
    p.counter(c, 4.5);
    p.endFrame(16.0);
    ASSERT_TRUE(p.stopCapture());
    const auto trace = parse(p.traceJson()); // throws if it isn't JSON
    ASSERT_TRUE(trace.contains("traceEvents"));
    EXPECT_EQ(trace["displayTimeUnit"], "ms");
    bool sawName = false, sawCounter = false, sawFrame = false, sawProcess = false, sawThread = false;
    for (const auto& e : trace["traceEvents"]) {
        const std::string ph = e.value("ph", "");
        if (ph == "X" && e["name"] == "zone \"quoted\"\\path") sawName = true;
        if (ph == "C" && e["name"] == "GPU frame ms") { sawCounter = true; EXPECT_DOUBLE_EQ(e["args"]["GPU frame ms"].get<double>(), 4.5); }
        if (ph == "i" && e["name"] == "frame") { sawFrame = true; EXPECT_DOUBLE_EQ(e["args"]["ms"].get<double>(), 16.0); }
        if (ph == "M" && e["name"] == "process_name") sawProcess = true;
        if (ph == "M" && e["name"] == "thread_name") sawThread = true;
    }
    EXPECT_TRUE(sawName && sawCounter && sawFrame && sawProcess && sawThread);
    ASSERT_TRUE(trace["khySummary"].is_array());
    ASSERT_EQ(trace["khySummary"].size(), 1u);
    EXPECT_EQ(trace["khySummary"][0]["calls"], 1);
    EXPECT_EQ(trace["khyCapture"]["frames"], 1);
}

TEST(Profiler, EveryThreadGetsItsOwnNamedTrack) {
    Profiler p;
    p.nameThisThread("main");
    const uint32_t id = p.intern("work");
    ASSERT_TRUE(p.startCapture({}));
    std::vector<std::thread> workers;
    workers.reserve(4);
    for (int t = 0; t < 4; ++t)
        workers.emplace_back([&, t] {
            p.nameThisThread("worker " + std::to_string(t));
            for (int i = 0; i < 50; ++i) {
                Profiler::Scope s(id, p);
                spin(0.01);
            }
        });
    { Profiler::Scope s(id, p); }
    for (auto& w : workers) w.join();
    ASSERT_TRUE(p.stopCapture());
    EXPECT_EQ(p.summary()[0].calls, 201u);
    const auto trace = parse(p.traceJson());
    std::set<int> tids;
    std::set<std::string> names;
    for (const auto& e : trace["traceEvents"]) {
        if (e.value("ph", "") == "X") tids.insert(e["tid"].get<int>());
        if (e.value("ph", "") == "M" && e["name"] == "thread_name") names.insert(e["args"]["name"].get<std::string>());
    }
    EXPECT_EQ(tids.size(), 5u);
    EXPECT_TRUE(names.count("main"));
    EXPECT_TRUE(names.count("worker 0") && names.count("worker 3"));
}

TEST(Profiler, ACaptureStopsAfterItsFramesAndWritesItsFile) {
    namespace fs = std::filesystem;
    Profiler p;
    const fs::path path = khy_test::tempRoot() / "khy_profiler_test.json";
    fs::remove(path);
    Profiler::CaptureOptions o;
    o.path = path.string();
    o.frames = 3;
    ASSERT_TRUE(p.startCapture(o));
    std::string error;
    EXPECT_FALSE(p.startCapture(o, &error)); // one at a time
    EXPECT_FALSE(error.empty());
    for (int f = 0; f < 5; ++f) p.endFrame(10.0);
    EXPECT_FALSE(p.capturing());
    EXPECT_EQ(p.lastCapturePath(), path.string());
    ASSERT_TRUE(fs::exists(path));
    EXPECT_EQ(parse(p.traceJson())["khyCapture"]["frames"], 3);
    std::ifstream in(path);
    std::stringstream text;
    text << in.rdbuf();
    in.close(); // Windows can't remove a file that is still open
    EXPECT_EQ(text.str(), p.traceJson());
    fs::remove(path);
    EXPECT_FALSE(p.stopCapture(&error)); // none running
}

TEST(Profiler, ACaptureStopsAfterItsSeconds) {
    Profiler p;
    Profiler::CaptureOptions o;
    o.seconds = 0.02;
    ASSERT_TRUE(p.startCapture(o));
    spin(30.0);
    p.endFrame(30.0);
    EXPECT_FALSE(p.capturing());
}

TEST(Profiler, AnUnwritableFileIsAnErrorNotACrash) {
    Profiler p;
    Profiler::CaptureOptions o;
    o.path = "/nonexistent-folder/for/sure/trace.json";
    ASSERT_TRUE(p.startCapture(o));
    std::string error;
    EXPECT_FALSE(p.stopCapture(&error));
    EXPECT_NE(error.find("can't write"), std::string::npos);
    EXPECT_FALSE(p.capturing());
    EXPECT_NO_THROW(parse(p.traceJson())); // still kept in memory
}

TEST(Profiler, EventsPastTheLimitAreDroppedAndCounted) {
    Profiler p;
    const uint32_t id = p.intern("many");
    Profiler::CaptureOptions o;
    o.maxEvents = 100;
    ASSERT_TRUE(p.startCapture(o));
    for (int i = 0; i < 250; ++i) { Profiler::Scope s(id, p); }
    const auto state = p.captureState();
    EXPECT_TRUE(state.active);
    EXPECT_EQ(state.events, 100u);
    EXPECT_EQ(state.dropped, 150u);
    ASSERT_TRUE(p.stopCapture());
    EXPECT_EQ(p.summary()[0].calls, 100u);
    EXPECT_EQ(parse(p.traceJson())["khyCapture"]["dropped"], 150);
}

TEST(Profiler, ASecondCaptureStartsClean) {
    Profiler p;
    const uint32_t id = p.intern("once");
    ASSERT_TRUE(p.startCapture({}));
    { Profiler::Scope s(id, p); }
    ASSERT_TRUE(p.stopCapture());
    ASSERT_TRUE(p.startCapture({}));
    ASSERT_TRUE(p.stopCapture());
    EXPECT_TRUE(p.summary().empty());
}

TEST(Profiler, ModuleTimesRollOverTheLastWindow) {
    Profiler p;
    const uint32_t slow = p.moduleZone("Physics", "update"), fast = p.moduleZone("Audio", "update");
    for (int f = 0; f < 10; ++f) {
        p.addModuleTime(slow, 4.0);
        p.addModuleTime(slow, 2.0); // two calls in a frame add up
        p.addModuleTime(fast, 0.5);
        p.endFrame(10.0);
    }
    p.addModuleTime(slow, 20.0); // a spike
    p.endFrame(30.0);
    const auto stats = p.moduleStats();
    ASSERT_EQ(stats.size(), 2u);
    EXPECT_EQ(stats[0].name, "Physics.update"); // slowest first
    EXPECT_NEAR(stats[0].maxMs, 20.0, 1e-9);
    EXPECT_NEAR(stats[0].lastMs, 20.0, 1e-9);
    EXPECT_NEAR(stats[0].avgMs, (6.0 * 10 + 20.0) / 11.0, 1e-9);
    EXPECT_NEAR(stats[1].avgMs, 0.5 * 10 / 11.0, 1e-9);
    EXPECT_NEAR(p.worstFrameMs(), 30.0, 1e-9);
    EXPECT_NEAR(p.averageFrameMs(), (10.0 * 10 + 30.0) / 11.0, 1e-9);
    EXPECT_NEAR(p.lastFrameMs(), 30.0, 1e-9);
    // Older frames fall out of the window.
    for (int f = 0; f < Profiler::kWindow; ++f) p.endFrame(1.0);
    EXPECT_NEAR(p.lastFrameMs(), 1.0, 1e-9); // past the ring's wrap too
    EXPECT_NEAR(p.moduleStats()[0].maxMs, 0.0, 1e-9);
    EXPECT_NEAR(p.worstFrameMs(), 1.0, 1e-9);
    EXPECT_EQ(p.moduleStats(1).size(), 1u);
}

TEST(Profiler, GpuFrameTimeIsUnknownUntilTheRendererSaysSo) {
    Profiler p;
    EXPECT_EQ(p.lastFrameMs(), 0.0);
    EXPECT_LT(p.gpuFrameMs(), 0.0);
    p.setGpuFrameMs(4.25);
    EXPECT_NEAR(p.gpuFrameMs(), 4.25, 1e-9);
}

TEST(Profiler, ModuleTimesBecomeZonesWhileCapturing) {
    Profiler p;
    const uint32_t id = p.moduleZone("Render", "render");
    ASSERT_TRUE(p.startCapture({}));
    spin(3.0); // a call that began before the capture is not part of it: this one began after
    p.addModuleTime(id, 2.5);
    p.endFrame(16.0);
    ASSERT_TRUE(p.stopCapture());
    const auto zones = p.summary();
    ASSERT_EQ(zones.size(), 1u);
    EXPECT_EQ(zones[0].name, "Render.render");
    EXPECT_NEAR(zones[0].totalMs, 2.5, 1e-6);
}

TEST(Profiler, TheCounterSourceRunsOncePerCapturedFrame) {
    Profiler p;
    const uint32_t gpu = p.intern("GPU frame ms");
    int calls = 0;
    p.setCounterSource([&](Profiler& pr) {
        ++calls;
        pr.counter(gpu, 7.0);
    });
    p.endFrame(10.0); // not capturing: not asked
    EXPECT_EQ(calls, 0);
    ASSERT_TRUE(p.startCapture({}));
    p.endFrame(10.0);
    p.endFrame(10.0);
    ASSERT_TRUE(p.stopCapture());
    EXPECT_EQ(calls, 2);
    int counters = 0;
    const auto trace = parse(p.traceJson());
    for (const auto& e : trace["traceEvents"])
        if (e.value("ph", "") == "C") ++counters;
    EXPECT_EQ(counters, 2);
}

TEST(Profiler, TheMacroInternsOnceAndRecords) {
    Profiler& g = Profiler::get();
    ASSERT_TRUE(g.startCapture({}));
    for (int i = 0; i < 3; ++i) {
        KHY_PROFILE_SCOPE("test.macro");
        spin(0.05);
    }
    ASSERT_TRUE(g.stopCapture());
    const auto zones = g.summary();
    ASSERT_EQ(zones.size(), 1u);
    EXPECT_EQ(zones[0].name, "test.macro");
    EXPECT_EQ(zones[0].calls, 3u);
}

TEST(Profiler, AStopwatchTimesLapsWithoutACapture) {
    ASSERT_FALSE(Profiler::get().capturing());
    khy::Stopwatch whole;
    khy::Stopwatch laps;
    spin(2.0);
    const double first = laps.lapMs();
    spin(1.0);
    const double second = laps.lapMs();
    const double total = whole.ms();
    EXPECT_GE(first, 2.0);
    EXPECT_GE(second, 1.0);
    // Laps split the time without overlapping: together no more than the whole. Each is ticks turned into ms on its
    // own, so the sum may round a hair over the same span (WSL: 3.0002000000000004 vs 3.0002): 1 ns of slack.
    EXPECT_LE(first + second, total + 1e-6);
    EXPECT_GE(laps.ms(), 0.0);
}

// ---- GPU time per pass (F67)

TEST(Profiler, GpuPassTimesRollLikeModuleTimes) {
    Profiler p;
    const uint32_t post = p.intern("gpu: post and overlay"), water = p.intern("gpu: Water.render");
    for (int f = 0; f < 4; ++f) {
        p.addGpuTime(post, 0.8);
        p.addGpuTime(water, 2.0);
        p.endFrame(16.0);
    }
    const auto stats = p.gpuStats();
    ASSERT_EQ(stats.size(), 2u);
    EXPECT_EQ(stats[0].name, "gpu: Water.render"); // slowest first
    EXPECT_NEAR(stats[0].avgMs, 2.0, 1e-9);
    EXPECT_NEAR(stats[1].avgMs, 0.8, 1e-9);
    EXPECT_TRUE(p.moduleStats().empty()); // GPU times are not CPU module times
    EXPECT_EQ(p.gpuStats(1).size(), 1u);
}

TEST(Profiler, GpuZonesGetTheirOwnTrackInTheTrace) {
    Profiler p;
    const uint32_t id = p.intern("gpu: sun shadows");
    ASSERT_TRUE(p.startCapture({}));
    const double start = p.nowUs();
    p.gpuZone(id, start + 100.0, 1500.0);
    p.endFrame(16.0);
    ASSERT_TRUE(p.stopCapture());
    const nlohmann::json trace = parse(p.traceJson());
    int gpuTid = -1;
    for (const auto& e : trace["traceEvents"])
        if (e.value("ph", "") == "M" && e.value("name", "") == "thread_name" && e["args"].value("name", "") == "GPU") gpuTid = e.value("tid", -2);
    ASSERT_GE(gpuTid, 0) << "no GPU track";
    bool found = false;
    for (const auto& e : trace["traceEvents"])
        if (e.value("ph", "") == "X" && e.value("name", "") == "gpu: sun shadows") {
            found = true;
            EXPECT_EQ(e.value("tid", -1), gpuTid);
            EXPECT_EQ(e.value("cat", ""), "gpu");
            EXPECT_NEAR(e.value("dur", 0.0), 1500.0, 1.0);
        }
    EXPECT_TRUE(found);
    const auto zones = p.summary();
    ASSERT_EQ(zones.size(), 1u);
    EXPECT_NEAR(zones[0].totalMs, 1.5, 1e-3);
}

// ---- allocations (F67)

TEST(Profiler, AllocationsAreCountedOnlyWhileTracking) {
    namespace alloc = khy::alloc;
    const bool was = alloc::tracking();
    alloc::setTracking(false);
    const alloc::Counts off0 = alloc::thisThread();
    { auto* v = kept(new std::vector<int>(100)); delete v; }
    EXPECT_EQ(alloc::thisThread().count, off0.count); // off: nothing counted

    alloc::setTracking(true);
    const alloc::Counts a = alloc::thisThread();
    const alloc::Counts t = alloc::total();
    for (int i = 0; i < 10; ++i) {
        auto* v = kept(new std::vector<int>(64)); // the vector and its buffer: 2 allocations
        delete v;
    }
    const alloc::Counts b = alloc::thisThread();
    EXPECT_EQ(b.count - a.count, 20u);
    EXPECT_GE(b.bytes - a.bytes, size_t{10} * 64u * sizeof(int));
    EXPECT_GE(alloc::total().count - t.count, 20u);

    // Another thread's allocations go to its own count and to the total, not to ours.
    const alloc::Counts mine = alloc::thisThread();
    uint64_t theirs = 0;
    std::thread([&] {
        const uint64_t before = alloc::thisThread().count;
        for (int i = 0; i < 5; ++i) delete kept(new int(i));
        theirs = alloc::thisThread().count - before;
    }).join();
    EXPECT_EQ(theirs, 5u);
    (void)mine; // starting the thread allocates on ours, so ours is not compared
    alloc::setTracking(was);
}

TEST(Profiler, AlignedAndArrayAllocationsAreCountedAndFreed) {
    namespace alloc = khy::alloc;
    const bool was = alloc::tracking();
    alloc::setTracking(true);
    const uint64_t before = alloc::thisThread().count;
    struct alignas(64) Wide {
        float v[16];
    };
    auto* one = kept(new Wide);
    auto* many = kept(new Wide[4]);
    auto* bytes = kept(new char[100]);
    EXPECT_EQ(reinterpret_cast<uintptr_t>(one) % 64, 0u);
    EXPECT_EQ(reinterpret_cast<uintptr_t>(many) % 64, 0u);
    delete one;
    delete[] many;
    delete[] bytes;
    EXPECT_EQ(alloc::thisThread().count - before, 3u);
    alloc::setTracking(was);
}

TEST(Profiler, FrameAndModuleAllocationsRollOverTheWindow) {
    Profiler p;
    const uint32_t ai = p.moduleZone("Ai", "update"), audio = p.moduleZone("Audio", "update");
    for (int f = 0; f < 4; ++f) {
        p.addModuleAllocations(ai, 12, 3400);
        p.addModuleAllocations(audio, 2, 100);
        p.endFrame(16.0);
    }
    const auto modules = p.moduleAllocations();
    ASSERT_EQ(modules.size(), 2u);
    EXPECT_EQ(modules[0].name, "Ai.update"); // most first
    EXPECT_NEAR(modules[0].avgCount, 12.0, 1e-9);
    EXPECT_NEAR(modules[0].avgBytes, 3400.0, 1e-9);
    EXPECT_EQ(modules[0].maxCount, 12u);
    EXPECT_EQ(p.moduleAllocations(1).size(), 1u);
}

TEST(Profiler, ACaptureRecordsAllocationsPerFrame) {
    // Only the process-wide profiler switches counting on; drive it the way the engine does.
    Profiler& p = Profiler::get();
    const bool was = khy::alloc::tracking();
    ASSERT_TRUE(p.startCapture({}));
    EXPECT_TRUE(khy::alloc::tracking());
    p.endFrame(16.0); // a clean start
    for (int i = 0; i < 50; ++i) delete kept(new int(i));
    p.endFrame(16.0);
    EXPECT_GE(p.frameAllocations().maxCount, 50u);
    ASSERT_TRUE(p.stopCapture());
    EXPECT_EQ(khy::alloc::tracking(), was);
    bool counter = false;
    const nlohmann::json trace = parse(p.traceJson()); // kept: a loop over a temporary's member dangles
    for (const auto& e : trace["traceEvents"])
        if (e.value("ph", "") == "C" && e.value("name", "") == "allocations / frame") counter = true;
    EXPECT_TRUE(counter);
    // The file and the log's summary carry the same numbers: a frame's allocations, and the modules' (task 111).
    ASSERT_TRUE(trace.contains("khyAllocations"));
    EXPECT_GE(trace["khyAllocations"]["frameMax"].get<uint64_t>(), 50u);
    EXPECT_GT(trace["khyAllocations"]["frameAvg"].get<double>(), 0.0);
    EXPECT_TRUE(trace["khyAllocations"]["modules"].is_array());
    EXPECT_NE(p.lastCaptureSummary().find("allocations a frame"), std::string::npos);
}

TEST(Profiler, ACaptureWithoutCountingHasNoAllocationSection) {
    Profiler p; // a profiler of its own never switches counting on
    ASSERT_TRUE(p.startCapture({}));
    p.endFrame(16.0);
    ASSERT_TRUE(p.stopCapture());
    EXPECT_FALSE(parse(p.traceJson()).contains("khyAllocations"));
}

TEST(Profiler, CountingCostsLittle) {
    // Not a benchmark: a guard that tracking does not make new/delete many times slower.
    namespace alloc = khy::alloc;
    const bool was = alloc::tracking();
    auto run = [] {
        const auto t0 = std::chrono::steady_clock::now();
        for (int i = 0; i < 200000; ++i) {
            delete kept(new int(i));
        }
        return std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count();
    };
    // The fastest of eight rounds, taken in turns: a busy machine can only make a round slower (CI 2026-12-22: 13 ms once).
    double off = 1e9, on = 1e9;
    for (int round = 0; round < 8; ++round) {
        alloc::setTracking(false);
        off = std::min(off, run());
        alloc::setTracking(true);
        on = std::min(on, run());
    }
    alloc::setTracking(was);
    std::printf("200k new/delete: tracking off %.2f ms, on %.2f ms\n", off, on);
    EXPECT_LT(on, off * 4.0 + 5.0);
}

// KHY_PROFILE's text: a file, a frame count after a colon, a start frame after
// an @ (a ranking skips the loading and first-use hitches that way).
TEST(Profiler, ReadsKhyProfileWithFramesAndAStartFrame) {
    khy::Profiler::CaptureOptions o;
    int start = -1;
    ASSERT_TRUE(khy::Profiler::parseEnvCapture("trace.json", o, start));
    EXPECT_EQ(o.path, "trace.json");
    EXPECT_EQ(o.frames, 600);
    EXPECT_EQ(start, 0);
    ASSERT_TRUE(khy::Profiler::parseEnvCapture("out/trace.json:300", o, start));
    EXPECT_EQ(o.path, "out/trace.json");
    EXPECT_EQ(o.frames, 300);
    EXPECT_EQ(start, 0);
    ASSERT_TRUE(khy::Profiler::parseEnvCapture("trace.json:300@600", o, start));
    EXPECT_EQ(o.path, "trace.json");
    EXPECT_EQ(o.frames, 300);
    EXPECT_EQ(start, 600);
    ASSERT_TRUE(khy::Profiler::parseEnvCapture("trace.json@90", o, start));
    EXPECT_EQ(o.frames, 600);
    EXPECT_EQ(start, 90);
    // A drive letter is not a frame count; an @ in a folder name is not a start frame.
    ASSERT_TRUE(khy::Profiler::parseEnvCapture("C:\\runs\\trace.json:120", o, start));
    EXPECT_EQ(o.path, "C:\\runs\\trace.json");
    EXPECT_EQ(o.frames, 120);
    ASSERT_TRUE(khy::Profiler::parseEnvCapture("me@home/trace.json", o, start));
    EXPECT_EQ(o.path, "me@home/trace.json");
    EXPECT_EQ(start, 0);
    EXPECT_FALSE(khy::Profiler::parseEnvCapture(":300@600", o, start));
}
