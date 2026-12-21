#include <gtest/gtest.h>

#include <atomic>
#include <string>
#include <thread>
#include <vector>

#include "khy/Log.h"

// Loading threads ask for a new logger at the same moment (the showcase's course art did): all get the same one,
// nothing throws "logger with name ... already exists".
TEST(Log, ManyThreadsAskForANewNameAtOnce) {
    for (int round = 0; round < 50; ++round) {
        const std::string name = "log-race-" + std::to_string(round);
        std::atomic<bool> go{ false };
        std::atomic<int> failed{ 0 };
        std::vector<std::thread> threads;
        threads.reserve(8);
        for (int t = 0; t < 8; ++t)
            threads.emplace_back([&] {
                while (!go.load()) std::this_thread::yield();
                try {
                    if (!khy::log::get(name)) ++failed;
                } catch (const std::exception&) {
                    ++failed;
                }
            });
        go = true;
        for (std::thread& thread : threads) thread.join();
        ASSERT_EQ(failed.load(), 0) << "round " << round;
    }
}
