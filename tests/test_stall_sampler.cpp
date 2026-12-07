#include "khy/StallSampler.h"

#include <gtest/gtest.h>

#include <chrono>
#include <thread>
#include <time.h>

using namespace khy;

namespace {

// Wait for the sampler thread to file the stacks of the scope that just ended.
std::vector<StallSampler::Stack> stacksAfter(int samplesBefore) {
    for (int i = 0; i < 200; ++i) {
        std::vector<StallSampler::Stack> s = StallSampler::get().stacks(16);
        int total = 0;
        for (const auto& st : s) total += st.samples;
        if (total > samplesBefore) return s;
        std::this_thread::sleep_for(std::chrono::milliseconds(5));
    }
    return StallSampler::get().stacks(16);
}

} // namespace

TEST(StallSampler, ASlowCallIsCaughtInTheFunctionItWaitsIn) {
    if (!StallSampler::supported()) GTEST_SKIP() << "the sampler needs Linux";
    StallSampler& s = StallSampler::get();
    s.clear();
    s.setLimitMs(1.0);
    {
        StallSampler::Scope watch("test sleep");
        timespec ts{ 0, 30'000'000 }; // 30 ms in libc's nanosleep
        while (nanosleep(&ts, &ts) != 0) {}
    }
    const std::vector<StallSampler::Stack> stacks = stacksAfter(0);
    s.setLimitMs(0.0);
    ASSERT_FALSE(stacks.empty());
    EXPECT_EQ(stacks[0].scope, "test sleep");
    EXPECT_GE(stacks[0].samples, 3);
    EXPECT_GE(stacks[0].worstMs, 29.0);
    EXPECT_EQ(s.slowScopes(), 1);
    std::string where;
    for (const std::string& f : stacks[0].frames) where += f + "\n";
    std::printf("caught in:\n%s", where.c_str());
    EXPECT_NE(where.find("nanosleep"), std::string::npos) << where;
}

TEST(StallSampler, FastCallsAndOffTakeNoSamples) {
    if (!StallSampler::supported()) GTEST_SKIP() << "the sampler needs Linux";
    StallSampler& s = StallSampler::get();
    s.clear();
    s.setLimitMs(50.0);
    for (int i = 0; i < 200; ++i) {
        StallSampler::Scope watch("fast");
    }
    std::this_thread::sleep_for(std::chrono::milliseconds(80));
    EXPECT_TRUE(s.stacks().empty());
    EXPECT_EQ(s.watchedScopes(), 200);
    EXPECT_EQ(s.slowScopes(), 0);
    s.setLimitMs(0.0);
    {
        StallSampler::Scope watch("off");
        std::this_thread::sleep_for(std::chrono::milliseconds(5));
    }
    EXPECT_EQ(s.watchedScopes(), 200); // off: the scope does not even start
    EXPECT_FALSE(s.enabled());
}
