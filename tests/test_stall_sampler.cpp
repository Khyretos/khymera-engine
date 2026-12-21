#include "khy/StallSampler.h"

#include <gtest/gtest.h>

#include <atomic>
#include <chrono>
#include <cstdio>
#include <thread>
#include <time.h>
#include <vector>
#include <cmath>
#if defined(__linux__)
#include <pthread.h>
#endif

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

// A function of the program itself: its frame is named from the program's symbol table, not "khy_tests+0x...".
__attribute__((noinline)) void stallSamplerTestSleep() {
    timespec ts{ 0, 30'000'000 }; // 30 ms in libc's nanosleep
    while (nanosleep(&ts, &ts) != 0) {}
    asm volatile("" ::: "memory"); // keeps the call a call
}

TEST(StallSampler, ASlowCallIsCaughtInTheFunctionItWaitsIn) {
    if (!StallSampler::supported()) GTEST_SKIP() << "the sampler needs Linux";
    StallSampler& s = StallSampler::get();
    s.clear();
    s.setLimitMs(1.0);
    {
        StallSampler::Scope watch("test sleep");
        stallSamplerTestSleep();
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
    // The program's own frame has its name (PF6d: the editor showed raw offsets).
    EXPECT_NE(where.find("stallSamplerTestSleep()+0x"), std::string::npos) << where;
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

// PF6d: a wait names who else is in the same library. Here the watched thread and a helper both work in libm
// at once (a shared library; libc and libstdc++ are left out as too common): the helper is filed by name. A
// sample can land between two calls, outside libm, so a few slow scopes are allowed to find it.
TEST(StallSampler, AnotherThreadInTheSameLibraryIsNamed) {
    if (!StallSampler::supported()) GTEST_SKIP() << "the sampler needs Linux";
    StallSampler& s = StallSampler::get();
    s.clear();
    static double (*volatile mathCall)(double) = &::lgamma; // through a pointer: a real call into libm, not a builtin
    auto spin = [](double ms) {
        const auto until = std::chrono::steady_clock::now() + std::chrono::duration<double, std::milli>(ms);
        volatile double sink = 0.0;
        while (std::chrono::steady_clock::now() < until)
            for (int i = 0; i < 2000; ++i) sink = sink + mathCall(1.5 + i * 1e-3);
    };
    std::atomic<bool> stop{ false }, started{ false };
    std::thread helper([&] {
#if defined(__linux__)
        pthread_setname_np(pthread_self(), "libm helper");
#endif
        started = true;
        while (!stop) spin(1.0);
    });
    while (!started) std::this_thread::yield();
    s.setLimitMs(1.0);
    const StallSampler::Stack* named = nullptr;
    std::vector<StallSampler::Stack> stacks;
    for (int attempt = 0; attempt < 60 && !named; ++attempt) {
        {
            StallSampler::Scope watch("test libm");
            spin(20.0);
        }
        std::this_thread::sleep_for(std::chrono::milliseconds(30)); // the sampler files the scope after it ends
        stacks = s.stacks(32);
        for (const auto& st : stacks)
            if (st.thread == "libm helper") named = &st;
    }
    s.setLimitMs(0.0);
    stop = true;
    helper.join();
    ASSERT_NE(named, nullptr) << s.summary(32);
    std::string where;
    for (const std::string& f : named->frames) where += f + "\n";
    EXPECT_NE(where.find("libm"), std::string::npos) << where;
    EXPECT_NE(s.summary(32).find("meanwhile in thread 'libm helper'"), std::string::npos);
}
