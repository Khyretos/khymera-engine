// C++ hot reload (khy/HotModule.h, task 74b): a module in a library is swapped for its rebuilt version and keeps its
// state; a broken build is refused and the old one keeps running. The two builds of tests/hot/hot_counter.cpp stand
// for "before" and "after an edit" (step 1, then step 10).
#include "TestEnv.h"
#include "khy/HotModule.h"

#include <gtest/gtest.h>

#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <string>
#include <thread>

#if KHY_HOT_TESTS

using namespace khy;

namespace {

std::filesystem::path scratch() {
    const auto dir = khy_test::tempRoot() / "khy_hot_test";
    std::filesystem::create_directories(dir);
    return dir;
}

#if defined(_WIN32)
constexpr const char* kExt = ".dll";
void setEnv(const char* name, const char* value) { _putenv_s(name, value ? value : ""); }
#else
constexpr const char* kExt = ".so";
void setEnv(const char* name, const char* value) {
    if (value) ::setenv(name, value, 1);
    else ::unsetenv(name);
}
#endif

// Puts a build where the game looks for it, as the linker does, with a newer time.
void build(const char* from, const std::filesystem::path& to) {
    std::filesystem::copy_file(from, to, std::filesystem::copy_options::overwrite_existing);
    // Each build a second later than the last: MinGW's libstdc++ sets file times in whole seconds, so two builds made
    // within one second got the same time and the "rebuild" was never seen (Windows PC, b19).
    static int builds = 0;
    std::filesystem::last_write_time(to, std::filesystem::file_time_type::clock::now() + std::chrono::seconds(++builds));
}

uint64_t step(Module& m, int frames) {
    for (int i = 0; i < frames; ++i) m.update(UpdateContext{ 1.0f / 60.0f, 0.0f });
    return m.stateHash();
}

} // namespace

TEST(HotModule, ARebuildTakesOverAndKeepsTheCount) {
    const auto lib = scratch() / (std::string("libcounter") + kExt);
    build(KHY_HOT_TEST_A, lib);
    HotLibrary hot(lib);
    std::string error;
    ASSERT_TRUE(hot.load(&error)) << error;
    ASSERT_NE(hot.module(), nullptr);
    EXPECT_EQ(step(*hot.module(), 5), 5u * 1000u + 1u) << "the first build counts by 1";
    EXPECT_FALSE(hot.changed()) << "nothing rebuilt yet";

    build(KHY_HOT_TEST_B, lib); // "edit the step to 10 and rebuild"
    bool seen = false;
    for (int i = 0; i < 40 && !seen; ++i) { // the host looks every 0.25 s and waits 0.3 s for the file to settle
        std::this_thread::sleep_for(std::chrono::milliseconds(50));
        seen = hot.changed(std::chrono::milliseconds(100));
    }
    ASSERT_TRUE(seen);
    int retired = 0, started = 0;
    ASSERT_TRUE(hot.load(&error, [&](Module&) { ++retired; }, [&](Module&) { ++started; })) << error;
    EXPECT_EQ(retired, 1);
    EXPECT_EQ(started, 1);
    EXPECT_EQ(hot.loads(), 2);
    EXPECT_EQ(step(*hot.module(), 2), (5u + 20u) * 1000u + 10u) << "the count carried over, the new build counts by 10";
    EXPECT_LT(hot.lastLoadMs(), 2000.0);
}

TEST(HotModule, ABrokenBuildIsRefusedAndTheOldOneKeepsRunning) {
    const auto lib = scratch() / (std::string("libcounter2") + kExt);
    build(KHY_HOT_TEST_A, lib);
    HotLibrary hot(lib);
    std::string error;
    ASSERT_TRUE(hot.load(&error)) << error;
    step(*hot.module(), 3);
    Module* before = hot.module();
    { // a half-written file, as when the linker fails
        std::ofstream(lib, std::ios::binary | std::ios::trunc) << "not a library";
    }
    EXPECT_FALSE(hot.load(&error));
    EXPECT_NE(error.find("did not load"), std::string::npos) << error;
    EXPECT_EQ(hot.module(), before);
    EXPECT_EQ(step(*hot.module(), 1), 4u * 1000u + 1u);
    // A library that is not there.
    EXPECT_FALSE(HotLibrary(lib.parent_path() / "missing.so").load(&error));
    EXPECT_NE(error.find("missing.so"), std::string::npos) << error;
}

TEST(HotModule, TheListComesFromTheEnvironment) {
    setEnv("KHY_HOT_MODULES", "hot/liba.so;hot/libb.so");
    const auto libs = hotModulesFromEnvironment();
    setEnv("KHY_HOT_MODULES", nullptr);
    ASSERT_EQ(libs.size(), 2u);
    EXPECT_EQ(libs[1], "hot/libb.so");
    EXPECT_TRUE(hotModulesFromEnvironment().empty());
}

#endif
