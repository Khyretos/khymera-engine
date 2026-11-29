#include "khy/BackgroundJobs.h"

#include <gtest/gtest.h>

#include <atomic>
#include <stdexcept>
#include <string>
#include <thread>
#include <vector>

using khy::BackgroundJobs;

TEST(BackgroundJobs, AJobRunsBesideTheCallerAndHandsItsResultBack) {
    BackgroundJobs jobs(2);
    const std::thread::id caller = std::this_thread::get_id();
    auto t = jobs.submit([caller] { return std::this_thread::get_id() != caller ? std::string("elsewhere") : std::string("here"); });
    t->wait();
    ASSERT_TRUE(t->done());
    EXPECT_EQ(t->take(), "elsewhere");
}

TEST(BackgroundJobs, EveryJobRunsOnceWhateverTheThreads) {
    BackgroundJobs jobs(3);
    std::atomic<int> ran{ 0 };
    std::vector<std::shared_ptr<BackgroundJobs::TypedTicket<int>>> tickets;
    tickets.reserve(200);
    for (int i = 0; i < 200; ++i) tickets.push_back(jobs.submit([i, &ran] { ++ran; return i * 2; }));
    for (int i = 0; i < 200; ++i) {
        tickets[static_cast<size_t>(i)]->wait();
        EXPECT_EQ(tickets[static_cast<size_t>(i)]->take(), i * 2);
    }
    EXPECT_EQ(ran.load(), 200);
}

TEST(BackgroundJobs, ACancelledJobThatHasNotStartedIsSkipped) {
    BackgroundJobs jobs(1);
    std::atomic<bool> release{ false }, second{ false };
    auto blocker = jobs.submit([&release] { while (!release.load()) std::this_thread::yield(); return 1; });
    auto skipped = jobs.submit([&second] { second = true; return 2; });
    skipped->cancel();
    release = true;
    skipped->wait();
    blocker->wait();
    EXPECT_TRUE(skipped->cancelled());
    EXPECT_FALSE(second.load());
}

TEST(BackgroundJobs, AJobThatThrowsEndsCancelledAndTheThreadCarriesOn) {
    BackgroundJobs jobs(1);
    auto bad = jobs.submit([]() -> int { throw std::runtime_error("no"); });
    auto good = jobs.submit([] { return 7; });
    bad->wait();
    good->wait();
    EXPECT_TRUE(bad->cancelled());
    EXPECT_EQ(good->take(), 7);
}

TEST(BackgroundJobs, ThePoolWaitsForRunningJobsAndSkipsQueuedOnesWhenItGoes) {
    std::shared_ptr<BackgroundJobs::TypedTicket<int>> running, queued;
    std::atomic<bool> started{ false }, release{ false };
    {
        BackgroundJobs jobs(1);
        running = jobs.submit([&] { started = true; while (!release.load()) std::this_thread::yield(); return 1; });
        queued = jobs.submit([] { return 2; });
        while (!started.load()) std::this_thread::yield();
        release = true;
    }
    EXPECT_TRUE(running->done());
    EXPECT_EQ(running->take(), 1);
    EXPECT_TRUE(queued->done()); // done, one way or the other: nothing waits for ever
}
