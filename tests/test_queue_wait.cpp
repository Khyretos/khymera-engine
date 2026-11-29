#include "khy/BenchRecorder.h"
#include "QueueWaits.h"

#include <gtest/gtest.h>

#include <source_location>
#include <string>
#include <thread>
#include <vector>

// Task 148: every whole-GPU wait is counted by place, so a slow frame can say where it stalled.

namespace {
std::source_location here(std::source_location l = std::source_location::current()) { return l; }
} // namespace

TEST(QueueWait, PlacesAreTheFileNameAndLine) {
    EXPECT_EQ(khy::queuewait::placeName("/home/x/engine/src/SkyRenderer.cpp", 78), "SkyRenderer.cpp:78");
    EXPECT_EQ(khy::queuewait::placeName("C:\\kk\\engine\\src\\Buffer.cpp", 137), "Buffer.cpp:137");
    EXPECT_EQ(khy::queuewait::placeName("Plain.cpp", 1), "Plain.cpp:1");
    EXPECT_EQ(khy::queuewait::placeName(nullptr, 2), "?:2");
}

TEST(QueueWait, AFrameSumsEachPlaceAndTakeEmptiesIt) {
    khy::queuewait::take(); // whatever an earlier test left
    const std::source_location a = here();
    const std::source_location b = here(); // another line: another place
    khy::queuewait::note(a, 2.0);
    khy::queuewait::note(b, 1.0);
    khy::queuewait::note(a, 3.5);
    const std::vector<khy::queuewait::Place> frame = khy::queuewait::take();
    ASSERT_EQ(frame.size(), 2u);
    EXPECT_EQ(frame[0].where, khy::queuewait::placeName(a.file_name(), a.line()));
    EXPECT_EQ(frame[0].count, 2u);
    EXPECT_DOUBLE_EQ(frame[0].ms, 5.5);
    EXPECT_EQ(frame[1].count, 1u);
    EXPECT_TRUE(khy::queuewait::take().empty());
}

TEST(QueueWait, NotesFromManyThreadsAllCount) {
    khy::queuewait::take();
    const std::source_location a = here();
    std::vector<std::thread> threads;
    threads.reserve(static_cast<size_t>(4));
    for (int t = 0; t < 4; ++t)
        threads.emplace_back([&] {
            for (int i = 0; i < 250; ++i) khy::queuewait::note(a, 0.5);
        });
    for (std::thread& t : threads) t.join();
    const std::vector<khy::queuewait::Place> frame = khy::queuewait::take();
    ASSERT_EQ(frame.size(), 1u);
    EXPECT_EQ(frame[0].count, 1000u);
    EXPECT_DOUBLE_EQ(frame[0].ms, 500.0);
}

TEST(BenchRecorder, AFinerHitchRuleReadsFromText) {
    khy::BenchOptions o;
    EXPECT_TRUE(khy::BenchRecorder::parseHitchRule("1.1:2", o));
    EXPECT_DOUBLE_EQ(o.hitchFactor, 1.1);
    EXPECT_DOUBLE_EQ(o.hitchMinMs, 2.0);
    for (const char* bad : { "", "1.1", "x:2", "1.1:", "0.5:2", "1.1:-1", "1.1:2ms", "2:3:4" }) {
        khy::BenchOptions b;
        EXPECT_FALSE(khy::BenchRecorder::parseHitchRule(bad, b)) << bad;
        EXPECT_DOUBLE_EQ(b.hitchFactor, 2.0) << bad;
        EXPECT_DOUBLE_EQ(b.hitchMinMs, 8.0) << bad;
    }
    EXPECT_FALSE(khy::BenchRecorder::parseHitchRule(nullptr, o));
}

TEST(BenchRecorder, TheFinerRuleFindsFramesThatJustMissVsync) {
    khy::BenchOptions o;
    o.seconds = 2.0;
    o.warmup = 0.0;
    ASSERT_TRUE(khy::BenchRecorder::parseHitchRule("1.1:2", o));
    khy::BenchRecorder r(o);
    double t = 0.0;
    int n = 0;
    for (; n < 100; ++n) {
        const double ms = n % 30 == 29 ? 19.2 : 16.67; // a 19 ms frame twice a second, as in the town
        r.beginFrame(t, 1.7e12 + t * 1000.0);
        r.addStage(khy::BenchRecorder::Present, ms);
        r.endFrame(ms, 100.0);
        t += ms / 1000.0;
    }
    EXPECT_EQ(r.hitchCount(), 3);
}
