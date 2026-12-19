#include "khy/BenchRecorder.h"

#include <gtest/gtest.h>
#include <algorithm>
#include <string>
#include <vector>
#include <nlohmann/json.hpp>

using khy::BenchRecorder;

namespace {

// Feeds `frames` frames of `ms` each, starting at time t; returns the new t.
double feed(BenchRecorder& r, int frames, double ms, double t0, double gpuMs = 2.0) {
    for (int i = 0; i < frames; ++i) {
        const double t = t0 + i * ms / 1000.0;
        r.beginFrame(t, 1.7e12 + t * 1000.0);
        r.addStage(BenchRecorder::Update, ms * 0.25);
        r.addStage(BenchRecorder::Record, ms * 0.5);
        r.addStage(BenchRecorder::Present, ms * 0.25);
        r.addModule(0, "update", ms * 0.2);
        r.setFrameInfo(gpuMs, 1, 2);
        r.endFrame(ms, 100.0);
    }
    return t0 + frames * ms / 1000.0;
}

BenchRecorder make(double seconds, double warmup) {
    khy::BenchOptions o;
    o.seconds = seconds;
    o.warmup = warmup;
    BenchRecorder r(o);
    r.setModules({ "Game", "UI" }, { 12.0, 3.0 });
    return r;
}

} // namespace

TEST(BenchRecorder, WarmupIsNotMeasuredAndItEndsOnTime) {
    BenchRecorder r = make(2.0, 1.0);
    double t = feed(r, 100, 10.0, 0.0); // the 1 s warm-up
    EXPECT_FALSE(r.measuring() && r.measuredFrames() > 0);
    EXPECT_EQ(r.measuredFrames(), 0);
    t = feed(r, 150, 10.0, t);
    EXPECT_EQ(r.measuredFrames(), 150);
    EXPECT_FALSE(r.done());
    feed(r, 60, 10.0, t);
    EXPECT_TRUE(r.done());
    EXPECT_NEAR(r.measuredFrames(), 200, 1); // frames after the end aren't counted
    const nlohmann::json j = r.toJson({ { "cpu", "test" } }, { { "game", "t" } }, {});
    EXPECT_NEAR(j["summary"]["fps_avg"].get<double>(), 100.0, 1e-6);
    EXPECT_NEAR(j["summary"]["seconds"].get<double>(), 2.0, 0.011);
    EXPECT_EQ(j["summary"]["hitches"]["count"].get<int>(), 0);
    EXPECT_EQ(j["summary"]["verdict"], "smooth");
    EXPECT_EQ(j["system"]["cpu"], "test");
    EXPECT_GE(j["per_second"]["rows"].size(), 2u);
    EXPECT_EQ(j["modules"][0]["name"], "Game"); // the busiest first
    EXPECT_NEAR(j["modules"][0]["init_ms"].get<double>(), 12.0, 1e-9);
}

TEST(BenchRecorder, AHitchIsFoundWithItsCause) {
    BenchRecorder r = make(10.0, 0.0);
    double t = feed(r, 100, 10.0, 0.0);
    // One slow frame: the GPU wait grew, with an event in the same frame.
    r.beginFrame(t, 1.7e12);
    r.addStage(BenchRecorder::Update, 2.5);
    r.addStage(BenchRecorder::Record, 5.0);
    r.addStage(BenchRecorder::GpuWait, 70.0);
    r.addStage(BenchRecorder::Present, 2.5);
    r.addEvent("window lost focus");
    r.setFrameInfo(60.0, 1, 2);
    r.endFrame(80.0, 140.0);
    t += 0.08;
    feed(r, 100, 10.0, t);

    ASSERT_EQ(r.hitchCount(), 1);
    const BenchRecorder::Hitch& h = r.hitches().front();
    EXPECT_NEAR(h.frameMs, 80.0, 1e-9);
    EXPECT_NEAR(h.medianMs, 10.0, 1e-9);
    EXPECT_STREQ(h.severity(), "major");
    EXPECT_NE(h.cause.find("gpu_wait"), std::string::npos) << h.cause;
    EXPECT_NE(h.cause.find("window lost focus"), std::string::npos) << h.cause;
    EXPECT_NEAR(h.residentDeltaMb, 40.0, 1e-9);
    const nlohmann::json j = r.toJson({}, {}, { "Physics update(): boom" });
    EXPECT_EQ(j["summary"]["hitches"]["major"].get<int>(), 1);
    EXPECT_NEAR(j["summary"]["hitches"]["time_lost_ms"].get<double>(), 70.0, 1e-9);
    EXPECT_EQ(j["hitches"][0]["events"][0], "window lost focus");
    EXPECT_EQ(j["broken_modules"][0], "Physics update(): boom");
    EXPECT_EQ(j["events"].size(), 1u);
}

// PF6b: an events-stage hitch says which part of the pump took it, and the
// parts are ranked as sections.
TEST(BenchRecorder, AnEventsHitchNamesThePartOfThePump) {
    BenchRecorder r = make(10.0, 0.0);
    double t = feed(r, 100, 10.0, 0.0);
    auto slow = [&](BenchRecorder::EventsParts parts) {
        r.beginFrame(t, 1.7e12);
        r.addStage(BenchRecorder::Events, parts.padsMs + parts.systemMs + parts.handlingMs + parts.padLockMs);
        r.setEventsParts(std::move(parts));
        r.addStage(BenchRecorder::Update, 2.5);
        r.addStage(BenchRecorder::Record, 5.0);
        r.addStage(BenchRecorder::Present, 2.5);
        r.setFrameInfo(2.0, 1, 2);
        r.endFrame(25.0, 100.0);
        t += 0.025;
        t = feed(r, 100, 10.0, t);
    };
    slow({ 14.0, 0.5, 0.5, "", 0.0 });
    slow({ 0.2, 14.5, 0.3, "", 0.0 });
    slow({ 0.2, 0.3, 14.5, "joystick event 0x602", 14.0 });
    slow({ 5.0, 5.0, 5.0, "", 0.0 }); // no part took most of it
    slow({ 0.2, 0.3, 0.3, "", 0.0, 14.5 }); // waiting for the pad thread's lock (PF6d)
    ASSERT_EQ(r.hitchCount(), 5);
    EXPECT_NE(r.hitches()[0].cause.find("events took 15.0 ms"), std::string::npos) << r.hitches()[0].cause;
    EXPECT_NE(r.hitches()[0].cause.find("mostly pads"), std::string::npos) << r.hitches()[0].cause;
    EXPECT_NE(r.hitches()[1].cause.find("mostly system"), std::string::npos) << r.hitches()[1].cause;
    EXPECT_NE(r.hitches()[2].cause.find("slowest: joystick event 0x602 14.0 ms"), std::string::npos) << r.hitches()[2].cause;
    EXPECT_EQ(r.hitches()[3].cause.find("mostly"), std::string::npos) << r.hitches()[3].cause;
    EXPECT_NE(r.hitches()[4].cause.find("mostly waiting for the pad thread"), std::string::npos) << r.hitches()[4].cause;
    const nlohmann::json j = r.toJson({}, {}, {});
    std::vector<std::string> names;
    for (const auto& s : j["sections"]) names.push_back(s["name"]);
    EXPECT_NE(std::find(names.begin(), names.end(), "events: pads"), names.end());
    EXPECT_NE(std::find(names.begin(), names.end(), "events: pad lock"), names.end());
    EXPECT_NE(std::find(names.begin(), names.end(), "events: system"), names.end());
    EXPECT_NE(std::find(names.begin(), names.end(), "events: handling"), names.end());
}

TEST(BenchRecorder, SteadySlowFramesAreNotHitchesButFallingBehindIsCounted) {
    BenchRecorder r = make(10.0, 0.0);
    double t = feed(r, 50, 40.0, 0.0); // 25 fps, every frame alike
    for (int i = 0; i < 30; ++i) {
        r.beginFrame(t, 0.0);
        r.setFrameInfo(-1.0, 2, 2); // the fixed-step cap: the simulation can't keep up
        r.endFrame(40.0, 0.0);
        t += 0.04;
    }
    EXPECT_EQ(r.hitchCount(), 0);
    const nlohmann::json j = r.toJson({}, {}, {});
    EXPECT_EQ(j["summary"]["sim_behind_frames"].get<int>(), 30);
    EXPECT_EQ(j["summary"]["verdict"], "struggles");
    EXPECT_NEAR(j["summary"]["memory_mb"]["peak"].get<double>(), 100.0, 1e-9); // 0 = keep the last sample
}

TEST(BenchRecorder, ModuleCostIsPerFrameAndItsWorstCallIsNamed) {
    BenchRecorder r = make(10.0, 0.0);
    double t = 0.0;
    for (int i = 0; i < 100; ++i) {
        r.beginFrame(t, 0.0);
        r.addModule(1, "renderUi", 1.0);
        r.addModule(1, "renderOverlay", i == 50 ? 9.0 : 1.0);
        r.endFrame(10.0, 0.0);
        t += 0.01;
    }
    const nlohmann::json j = r.toJson({}, {}, {});
    const nlohmann::json& ui = j["modules"][0];
    EXPECT_EQ(ui["name"], "UI");
    EXPECT_NEAR(ui["avg_ms_per_frame"].get<double>(), 2.08, 1e-9);
    EXPECT_NEAR(ui["worst_frame_ms"].get<double>(), 10.0, 1e-9);
    EXPECT_NEAR(ui["worst_call_ms"].get<double>(), 9.0, 1e-9);
    EXPECT_EQ(ui["worst_call"], "renderOverlay");
}

// PF2c: parts of a module's call (FEMFX's stages) get ms a frame with their
// spikes, and a part first seen late counts 0 in the frames before it.
TEST(BenchRecorder, PartsGiveMsPerFrameWithTheirSpikes) {
    BenchRecorder r = make(10.0, 0.0);
    double t = 0.0;
    for (int i = 0; i < 100; ++i) {
        r.beginFrame(t, 0.0);
        r.addPart("Physics: femfx solve", 0.5);
        r.addPart("Physics: femfx solve", i == 99 ? 9.5 : 0.5); // two steps in a frame add up
        if (i >= 50) r.addPart("Physics: femfx contacts", 2.0);
        r.endFrame(10.0, 0.0);
        t += 0.01;
    }
    const nlohmann::json j = r.toJson({}, {}, {});
    ASSERT_EQ(j["parts"].size(), 2u);
    const nlohmann::json& solve = j["parts"][0];
    EXPECT_EQ(solve["name"], "Physics: femfx solve");
    EXPECT_NEAR(solve["ms_per_frame"]["p50"].get<double>(), 1.0, 1e-9);
    EXPECT_NEAR(solve["ms_per_frame"]["max"].get<double>(), 10.0, 1e-9);
    const nlohmann::json& contacts = j["parts"][1];
    EXPECT_NEAR(contacts["ms_per_frame"]["avg"].get<double>(), 1.0, 1e-9); // 0 in the first 50 frames
    // Parts are inside their module's time: not sections, not ranked again.
    EXPECT_TRUE(j["sections"].empty());
}

TEST(BenchRecorder, PicksTheMomentsWorthAScreenshot) {
    BenchRecorder r = make(10.0, 0.0);
    double t = feed(r, 300, 10.0, 0.0); // 3 s at 100 fps
    t = feed(r, 1, 120.0, t);          // the worst frame
    t = feed(r, 100, 20.0, t);         // 2 slow seconds at 50 fps
    feed(r, 500, 10.0, t);             // back to 100 fps to the end
    std::vector<BenchRecorder::ShotRequest> shots = r.takeShotRequests();
    auto last = [&](const std::string& kind) {
        const BenchRecorder::ShotRequest* found = nullptr;
        for (const auto& s : shots)
            if (s.kind == kind) found = &s;
        return found;
    };
    ASSERT_NE(last("worst-frame"), nullptr);
    EXPECT_NEAR(last("worst-frame")->value, 120.0, 1e-9);
    EXPECT_EQ(last("worst-frame")->label, "worst-frame_120ms_at-3.0s");
    ASSERT_NE(last("slowest-second"), nullptr);
    EXPECT_NEAR(last("slowest-second")->value, 45.0, 1.0); // the 120 ms frame and 44 of 20 ms
    ASSERT_NE(last("fastest-second"), nullptr);
    EXPECT_NEAR(last("fastest-second")->value, 100.0, 3.0);
    for (const char* view : { "view-1-of-3", "view-2-of-3", "view-3-of-3" }) EXPECT_NE(last(view), nullptr) << view;
    EXPECT_LE(static_cast<int>(shots.size()), BenchRecorder::kMaxShotRequests);
    EXPECT_TRUE(r.takeShotRequests().empty()); // handed over once

    r.shotSaved(*last("worst-frame"), "shots/x_worst-frame_120ms_at-3.0s.jpg");
    r.shotSaved(*last("view-1-of-3"), "shots/x_view-1-of-3_at-1.0s.jpg");
    r.shotSaved(*last("worst-frame"), "shots/x_worst-frame_120ms_at-3.0s.jpg"); // a kind is listed once
    const nlohmann::json j = r.toJson({}, {}, {});
    ASSERT_EQ(j["screenshots"].size(), 2u);
    EXPECT_EQ(j["screenshots"][0]["kind"], "worst-frame");
    EXPECT_EQ(j["screenshots"][0]["file"], "shots/x_worst-frame_120ms_at-3.0s.jpg");
}

TEST(BenchRecorder, AScreenshotFrameIsNotMeasured) {
    BenchRecorder r = make(10.0, 0.0);
    double t = feed(r, 200, 10.0, 0.0);
    r.beginFrame(t, 1.7e12 + t * 1000.0);
    r.excludeFrame(); // this one copied a screenshot
    r.endFrame(200.0, 100.0);
    t += 0.2;
    feed(r, 200, 10.0, t);
    EXPECT_EQ(r.measuredFrames(), 400);
    EXPECT_EQ(r.excludedFrames(), 1);
    EXPECT_EQ(r.hitchCount(), 0);
    const nlohmann::json j = r.toJson({}, {}, {});
    EXPECT_EQ(j["summary"]["screenshot_frames"].get<int>(), 1);
    EXPECT_NEAR(j["summary"]["seconds"].get<double>(), 4.2, 0.01); // the measured stretch, picture frame included
    EXPECT_NEAR(j["summary"]["frame_ms"]["max"].get<double>(), 10.0, 1e-9);
}

TEST(BenchRecorder, ASlowMachineTakesAtMostOnePictureASecond) {
    BenchRecorder r = make(3.0, 0.0);
    double t = 0.0;
    for (int i = 0; i < 15; ++i) t = feed(r, 1, 200.0 + (i % 3) * 40.0, t); // 5 fps, uneven
    const auto shots = r.takeShotRequests();
    EXPECT_GE(shots.size(), 2u);
    for (size_t i = 1; i < shots.size(); ++i) EXPECT_GE(shots[i].tSeconds - shots[i - 1].tSeconds, 0.99);
}

// The engine's own work (sections) and the GPU per pass are ranked like the
// modules, per measured frame; a module's cost is also split per call.
TEST(BenchRecorder, SectionsGpuPassesAndCallsArePerFrame) {
    BenchRecorder r = make(1.0, 0.5);
    for (int i = 0; i < 300; ++i) {
        const double t = i * 0.01;
        r.beginFrame(t, 1.7e12 + t * 1000.0);
        r.addModule(0, "update", 1.0);
        r.addModule(0, "render", 0.5);
        r.addSection("sky prepare", 0.25);
        r.addSection("light probes", 2.0);
        r.addSection("light probes", 1.0); // twice in a frame adds up
        if (i % 2 == 0) r.addGpuPass("sun shadows", 4.0); // every other frame
        r.addGpuPass("post and overlay", 1.0);
        r.endFrame(10.0, 100.0);
    }
    const nlohmann::json j = r.toJson({}, {}, {});
    ASSERT_EQ(j["sections"].size(), 2u);
    EXPECT_EQ(j["sections"][0]["name"], "light probes"); // the costliest first
    EXPECT_NEAR(j["sections"][0]["avg_ms_per_frame"].get<double>(), 3.0, 1e-9);
    EXPECT_NEAR(j["sections"][0]["worst_frame_ms"].get<double>(), 3.0, 1e-9);
    EXPECT_NEAR(j["sections"][1]["avg_ms_per_frame"].get<double>(), 0.25, 1e-9);
    ASSERT_EQ(j["gpu_passes"].size(), 2u);
    EXPECT_EQ(j["gpu_passes"][0]["name"], "sun shadows");
    EXPECT_NEAR(j["gpu_passes"][0]["avg_ms_per_frame"].get<double>(), 2.0, 0.05); // 4 ms in half the frames
    EXPECT_NEAR(j["gpu_passes"][0]["worst_frame_ms"].get<double>(), 4.0, 1e-9);
    const int measured = j["summary"]["frames"].get<int>();
    EXPECT_NEAR(j["gpu_passes"][0]["frames"].get<int>(), measured / 2, 1);
    EXPECT_EQ(j["gpu_passes"][1]["frames"].get<int>(), measured);
    EXPECT_NEAR(j["modules"][0]["calls"]["update"].get<double>(), 1.0, 1e-9);
    EXPECT_NEAR(j["modules"][0]["calls"]["render"].get<double>(), 0.5, 1e-9);
    EXPECT_NEAR(j["modules"][0]["avg_ms_per_frame"].get<double>(), 1.5, 1e-9);
}

// Warm-up frames add nothing to the sections' and passes' totals.
TEST(BenchRecorder, WarmupSectionsAreNotCounted) {
    BenchRecorder r = make(1.0, 0.5);
    for (int i = 0; i < 100; ++i) { // 1 s at 10 ms: the first half is warm-up
        const double t = i * 0.01;
        r.beginFrame(t, 1.7e12 + t * 1000.0);
        r.addSection("light probes", t < 0.5 ? 50.0 : 1.0);
        r.addGpuPass("sun shadows", t < 0.5 ? 50.0 : 1.0);
        r.endFrame(10.0, 100.0);
    }
    const nlohmann::json j = r.toJson({}, {}, {});
    EXPECT_NEAR(j["sections"][0]["worst_frame_ms"].get<double>(), 1.0, 1e-9);
    EXPECT_NEAR(j["gpu_passes"][0]["avg_ms_per_frame"].get<double>(), 1.0, 1e-9);
}

// Task 159b: under a fixed time step (KHY_FIXED_DT=60) a frame moves the game 1/60 s however fast it
// draws. Counted in wall seconds, a 300 fps harness run of a 90 s tour played 460 s of the game (the
// tour ended after 18 s and the rest sat at its last station), so it measured another part of the game
// than play did. With the game's clock it measures the same stretch: here 2 s of game = 120 frames
// after a 1 s (60 frame) warm-up, at any wall pace.
TEST(BenchRecorder, AFixedTimeStepRunMeasuresGameSecondsNotWallSeconds) {
    for (const double wallMs : { 3.0, 40.0 }) { // faster and slower than the 16.7 ms the game moves
        BenchRecorder r = make(2.0, 1.0);
        double t = 0.0, game = 0.0;
        int frames = 0;
        while (!r.done() && frames < 10000) {
            r.beginFrame(t, 1.7e12 + t * 1000.0, game, 1.0 / 60.0);
            r.addStage(BenchRecorder::Record, wallMs);
            r.endFrame(wallMs, 100.0);
            t += wallMs / 1000.0;
            game += 1.0 / 60.0;
            ++frames;
        }
        EXPECT_TRUE(r.countsGameTime());
        EXPECT_EQ(frames, 60 + 120) << wallMs;
        EXPECT_EQ(r.measuredFrames(), 120) << wallMs;
        const nlohmann::json j = r.toJson({}, {}, {});
        EXPECT_EQ(j["config"]["clock"], "game");
        EXPECT_NEAR(j["summary"]["game_seconds"].get<double>(), 2.0, 1e-6);
        // fps and the measured seconds stay wall time: what the machine did.
        EXPECT_NEAR(j["summary"]["fps_avg"].get<double>(), 1000.0 / wallMs, 1e-3) << wallMs; // rounded to 3 places
        EXPECT_NEAR(j["summary"]["seconds"].get<double>(), 120 * wallMs / 1000.0, 0.002) << wallMs;
    }
}

// Played runs keep the wall clock: no game clock given, nothing changes.
TEST(BenchRecorder, APlayedRunStillCountsWallSeconds) {
    BenchRecorder r = make(2.0, 1.0);
    feed(r, 310, 10.0, 0.0);
    EXPECT_FALSE(r.countsGameTime());
    EXPECT_TRUE(r.done());
    EXPECT_NEAR(r.measuredFrames(), 200, 1);
    const nlohmann::json j = r.toJson({}, {}, {});
    EXPECT_EQ(j["config"]["clock"], "wall");
    EXPECT_FALSE(j["summary"].contains("game_seconds"));
}

// The three views are spread over the game's measured seconds: at 10%, 50% and 90% of the game.
TEST(BenchRecorder, FixedTimeStepViewsAreSpreadOverTheGame) {
    BenchRecorder r = make(10.0, 0.0);
    double t = 0.0, game = 0.0;
    std::vector<BenchRecorder::ShotRequest> shots;
    while (!r.done()) {
        r.beginFrame(t, 1.7e12 + t * 1000.0, game, 1.0 / 60.0);
        r.endFrame(10.0, 100.0); // 100 fps: 10 s of game in 6 s of wall time
        for (auto& s : r.takeShotRequests()) shots.push_back(s);
        t += 0.01;
        game += 1.0 / 60.0;
    }
    std::vector<double> viewsAtWall;
    for (const auto& s : shots)
        if (s.kind.rfind("view-", 0) == 0) viewsAtWall.push_back(s.tSeconds);
    ASSERT_EQ(viewsAtWall.size(), 3u);
    // 50% and 90% of the game = 3.0 s and 5.4 s of wall time (counted in wall time they would be 5 s and 9 s,
    // past the run's end). The one-picture-a-second rule (wall time, shared with the other kinds) may hold one back.
    EXPECT_GE(viewsAtWall[1], 3.0 - 0.011);
    EXPECT_LE(viewsAtWall[1], 4.5);
    EXPECT_GE(viewsAtWall[2], 5.4 - 0.011);
    EXPECT_LT(viewsAtWall[2], 6.0);
}

// The scenario command's line: frames, frame ms, physics (every module's fixedUpdate), GPU ms, the costliest modules.
TEST(BenchRecorder, TheSummaryLineSaysFramePhysicsAndGpuMs) {
    BenchRecorder r = make(1.0, 0.0);
    double t = 0.0;
    for (int i = 0; i < 120; ++i) {
        r.beginFrame(t, 1.7e12 + t * 1000.0);
        r.addModule(0, "fixedUpdate", 3.0);
        r.addModule(0, "update", 1.0);
        r.addModule(1, "renderUi", 0.5);
        r.setFrameInfo(4.0, 1, 2);
        r.endFrame(10.0, 100.0);
        t += 0.010;
    }
    const std::string line = BenchRecorder::summaryLine(r.toJson({}, {}, {}));
    EXPECT_NE(line.find("frame 10.00 ms"), std::string::npos) << line;
    EXPECT_NE(line.find("physics 3.00 ms"), std::string::npos) << line;
    EXPECT_NE(line.find("gpu 4.00 ms"), std::string::npos) << line;
    EXPECT_NE(line.find("most: Game 4.00, UI 0.50"), std::string::npos) << line;
    EXPECT_TRUE(BenchRecorder::summaryLine(nlohmann::json::object()).empty());
}

TEST(BenchRecorder, CountsKeepTheLargestOfAFrameAndGoInTheReportAndSummary) {
    BenchRecorder r = make(1.0, 0.0);
    double t = 0.0;
    for (int i = 0; i < 120; ++i) {
        r.beginFrame(t, 1.7e12 + t * 1000.0);
        r.addModule(0, "fixedUpdate", 3.0);
        if (i >= 60) r.setCount("Jolt: touching pairs", 40.0); // a count that starts late gets 0 for the frames before
        r.setCount("Jolt: awake bodies", 10.0); // no setFrameInfo: no GPU times, as on GL
        r.setCount("Jolt: awake bodies", double(i % 2 ? 30 : 20)); // two steps in one frame: the larger
        r.endFrame(10.0, 100.0);
        t += 0.010;
    }
    const nlohmann::json j = r.toJson({}, {}, {});
    ASSERT_EQ(j["counts"].size(), 2u);
    double awakeMax = 0.0, awakeAvg = 0.0, pairsAvg = -1.0;
    for (const auto& c : j["counts"]) {
        if (c["name"] == "Jolt: awake bodies") {
            awakeMax = c["per_frame"]["max"].get<double>();
            awakeAvg = c["per_frame"]["avg"].get<double>();
        } else {
            pairsAvg = c["per_frame"]["avg"].get<double>();
        }
    }
    EXPECT_DOUBLE_EQ(awakeMax, 30.0);
    EXPECT_NEAR(awakeAvg, 25.0, 0.6);
    EXPECT_GT(pairsAvg, 5.0);
    EXPECT_LT(pairsAvg, 39.0);
    const std::string line = BenchRecorder::summaryLine(j);
    EXPECT_NE(line.find("gpu 0.00 ms"), std::string::npos) << line;
    EXPECT_NE(line.find("counts: Jolt: awake bodies 25/30, Jolt: touching pairs 16/40"), std::string::npos) << line;
}

// G946: a console scenario (KHY_SCENARIO) wrote its report to the app's private folder even when a phone proof run set
// KHY_BENCH_DIR to the external files folder adb can pull; both kinds of run now take the folder from reportDir.
TEST(BenchRecorder, KhyBenchDirSaysWhereEveryReportGoes) {
    EXPECT_EQ(BenchRecorder::reportDir("", "app/benchmark"), "app/benchmark");
    EXPECT_EQ(BenchRecorder::reportDir("/sdcard/Android/data/com.example/files", "app/benchmark"),
              "/sdcard/Android/data/com.example/files");
    EXPECT_EQ(BenchRecorder::reportDir("", ""), "") << "a KHY_BENCHMARK run's own default stays as it was";
}

// Row 33 (the crowd benchmark for friends' PCs): one line a person reads against the 60 fps budget.
TEST(BenchRecorder, TheBudgetLineSaysAvgP95AndTheOnePercentLowAgainst16Point7Ms) {
    using json = nlohmann::json;
    auto report = [](double avg, double p95, double low) {
        return json{ { "summary", { { "frames", 600 }, { "fps_1pct_low", low }, { "frame_ms", { { "avg", avg }, { "p95", p95 } } } } } };
    };
    const std::string smooth = BenchRecorder::budgetLine(report(10.0, 12.0, 80.0));
    EXPECT_EQ(smooth, "frame 10.00 ms avg, 12.00 ms p95, 1% low 80.0 fps (12.50 ms), against a 16.7 ms budget (60 fps): within it, even the slowest 1% of frames");
    EXPECT_NE(BenchRecorder::budgetLine(report(12.0, 14.0, 40.0)).find("within it for 95% of frames, over it in the slowest moments"), std::string::npos);
    EXPECT_NE(BenchRecorder::budgetLine(report(15.0, 20.0, 30.0)).find("within it on average, over it in more than 5% of frames"), std::string::npos);
    EXPECT_NE(BenchRecorder::budgetLine(report(25.0, 30.0, 20.0)).find("over it on average"), std::string::npos);
    EXPECT_NE(BenchRecorder::budgetLine(report(25.0, 30.0, 20.0), 1000.0 / 30.0).find("against a 33.3 ms budget (30 fps)"), std::string::npos);
    EXPECT_TRUE(BenchRecorder::budgetLine(json::object()).empty());
    // From a real run: 10 ms frames.
    BenchRecorder r = make(1.0, 0.0);
    double t = 0.0;
    for (int i = 0; i < 120; ++i) {
        r.beginFrame(t, 1.7e12 + t * 1000.0);
        r.endFrame(10.0, 100.0);
        t += 0.010;
    }
    const std::string line = BenchRecorder::budgetLine(r.toJson({}, {}, {}));
    EXPECT_NE(line.find("frame 10.00 ms avg, 10.00 ms p95, 1% low 100.0 fps (10.00 ms)"), std::string::npos) << line;
}
