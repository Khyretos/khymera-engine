// The start-up CPU check (task 107, khy/CpuCheck.h): a CPU without what the
// build was compiled for gets a plain message, not "illegal instruction".
// The real thing, on an emulated old CPU, is in the hand-off sheet
// (qemu-x86_64 -cpu Westmere); these hold the parts that need no emulator.
#include "TestEnv.h"
#include "khy/CpuCheck.h"
#include <gtest/gtest.h>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <string>
#include <system_error>
#if defined(__linux__) && !defined(__ANDROID__)
#include <sys/wait.h>
#include <unistd.h>
#endif

using namespace khy::cpu;

// This file is compiled with the same flags as every engine user, so its own
// macros say what the check must ask for.
TEST(CpuCheck, TheBuildAsksForWhatItWasCompiledWith) {
    const uint32_t built = builtFeatures();
#if defined(__x86_64__) || defined(_M_X64)
#if defined(__AVX2__)
    EXPECT_TRUE(built & AVX2);
#else
    EXPECT_FALSE(built & AVX2);
#endif
#if defined(__FMA__)
    EXPECT_TRUE(built & FMA);
#else
    EXPECT_FALSE(built & FMA);
#endif
#if defined(__SSE4_2__)
    EXPECT_TRUE(built & SSE4_2);
#else
    EXPECT_FALSE(built & SSE4_2);
#endif
#else
    EXPECT_EQ(built, 0u); // only x86 has the check
#endif
}

// Task 107c: on soucouyant the engine needed AVX2 but nothing showed it.
// This holds the build-features constant to what the CMake options say
// (tests/CMakeLists.txt, KHY_TEST_NEEDS_AVX2): AVX2 on the normal build, none
// on low-end-pc.
TEST(CpuCheck, TheBuildAsksForAvx2ExactlyWhenTheOptionsNeedIt) {
#if defined(__x86_64__) || defined(_M_X64)
    EXPECT_EQ((builtFeatures() & AVX2) != 0, KHY_TEST_NEEDS_AVX2 != 0) << featureNames(builtFeatures());
#if KHY_TEST_NEEDS_AVX2
    EXPECT_TRUE(builtFeatures() & FMA) << featureNames(builtFeatures());
#else
    EXPECT_EQ(builtFeatures() & (AVX | AVX2 | FMA | F16C), 0u) << featureNames(builtFeatures());
#endif
#else
    GTEST_SKIP() << "x86 only";
#endif
}

TEST(CpuCheck, TheMachineRunningTheTestsHasEverything) {
    // We got here, so the check passed; it must also say so.
    EXPECT_EQ(missingFeatures(builtFeatures(), cpuFeatures()), 0u) << featureNames(missingFeatures(builtFeatures(), cpuFeatures()));
}

TEST(CpuCheck, TheMessageSaysWhatIsMissingAndHowToRebuild) {
    EXPECT_EQ(startupMessage(0), "");
    const std::string m = startupMessage(AVX2 | FMA | F16C);
    EXPECT_NE(m.find("needs a CPU with AVX2"), std::string::npos) << m;
    EXPECT_NE(m.find("Missing: AVX2, FMA, F16C."), std::string::npos) << m;
    EXPECT_NE(m.find("cmake --preset low-end-pc"), std::string::npos) << m;
    EXPECT_NE(m.find("docs/PLATFORMS.md"), std::string::npos) << m;
    EXPECT_NE(m.find("#cpus-without-avx2"), std::string::npos) << m;
    // Only SSE4 missing (a preset for an older -march on an even older CPU).
    const std::string old = startupMessage(SSE4_1 | SSE4_2);
    EXPECT_EQ(old.find("needs a CPU with AVX2"), std::string::npos) << old;
    EXPECT_NE(old.find("made for a newer CPU"), std::string::npos) << old;
    EXPECT_NE(old.find("Missing: SSE4.1, SSE4.2."), std::string::npos) << old;
    EXPECT_EQ(featureNames(AVX512F | SSE4_1), "SSE4.1, AVX-512");
}

#if defined(__x86_64__) && GTEST_HAS_DEATH_TEST
// What a player on an old CPU sees: the message on stderr and exit code 86,
// before anything else runs. KHY_PRETEND_OLD_CPU=1 makes this CPU look old.
TEST(CpuCheck, AnOldCpuGetsTheMessageAndExitCode86) {
    GTEST_FLAG_SET(death_test_style, "threadsafe");
    EXPECT_EXIT(
        {
#ifdef _WIN32
            _putenv_s("KHY_PRETEND_OLD_CPU", "1"); // setenv is POSIX
#else
            setenv("KHY_PRETEND_OLD_CPU", "1", 1);
#endif
            const uint32_t missing = missingFeatures(builtFeatures(), cpuFeatures());
            if (missing == 0) std::_Exit(0); // a build for baseline x86-64 needs nothing
            refuseToStart(missing, false);
        },
        ::testing::ExitedWithCode(builtFeatures() == 0 ? 0 : kCpuCheckExitCode), builtFeatures() == 0 ? "" : "needs a");
}
#endif

#if defined(__linux__) && !defined(__ANDROID__) && defined(__x86_64__)
namespace {
std::string slurp(const std::filesystem::path& p) {
    std::ifstream f(p);
    std::stringstream ss;
    ss << f.rdbuf();
    return ss.str();
}
} // namespace

// Task 107c: the real start-up path, not refuseToStart() called by hand.
// This test program starts itself again with KHY_PRETEND_OLD_CPU=1, so the
// check in .preinit_array runs as it does for a player. Before the fix it
// read the switch with getenv(), which sees nothing that early, and the
// program started normally (exit 0). Also: with a desktop (DISPLAY) and no
// terminal it shows the window, here a stand-in zenity on PATH that writes
// down what it got.
TEST(CpuCheck, TheStartUpPathReadsTheEnvironmentAndShowsTheWindow) {
    if (builtFeatures() == 0) GTEST_SKIP() << "a baseline x86-64 build needs nothing";
    namespace fs = std::filesystem;
    const fs::path dir = khy_test::tempRoot() / ("khy_cpu_check_" + std::to_string(getpid()));
    fs::create_directories(dir);
    const fs::path got = dir / "zenity-args.txt";
    {
        std::ofstream z(dir / "zenity");
        z << "#!/bin/sh\nfor a in \"$@\"; do printf '%s\\n' \"$a\"; done > '" << got.string() << "'\nexit 0\n";
    }
    fs::permissions(dir / "zenity", fs::perms::owner_all);
    const fs::path out = dir / "stderr.txt";
    const std::string self = fs::read_symlink("/proc/self/exe").string();
    const std::string cmd = "env -u WAYLAND_DISPLAY DISPLAY=:khy-test PATH='" + dir.string() + ":/usr/bin:/bin' KHY_PRETEND_OLD_CPU=1 '" + self +
                            "' --gtest_list_tests < /dev/null > '" + out.string() + "' 2>&1";
    const int status = std::system(cmd.c_str());
    ASSERT_TRUE(WIFEXITED(status)) << cmd;
    EXPECT_EQ(WEXITSTATUS(status), kCpuCheckExitCode) << slurp(out);
    const std::string err = slurp(out);
    EXPECT_NE(err.find("needs a CPU with AVX2"), std::string::npos) << err;
    EXPECT_EQ(err.find("CpuCheck."), std::string::npos) << "the tests were listed: the program started";
    const std::string args = slurp(got);
    EXPECT_NE(args.find("--error"), std::string::npos) << "no window: " << args;
    EXPECT_NE(args.find("needs a CPU with AVX2"), std::string::npos) << args;

    // KHY_PRETEND_OLD_CPU=0 starts normally.
    const std::string ok = "KHY_PRETEND_OLD_CPU=0 '" + self + "' --gtest_list_tests > /dev/null 2>&1";
    const int st2 = std::system(ok.c_str());
    EXPECT_TRUE(WIFEXITED(st2) && WEXITSTATUS(st2) == 0);
    std::error_code ec;
    fs::remove_all(dir, ec);
}
#endif

#if defined(__linux__) && !defined(__ANDROID__) && defined(__x86_64__)
namespace {
// Task 107d: starts this test program with KHY_PRETEND_OLD_CPU=1 and stand-in
// zenity and kdialog tools that write down that they ran and exit with the
// given codes. Returns which ones ran ("zenity", "kdialog", one per line).
std::string dialogsShownWhenZenityExits(int zenityExit, int* programExit) {
    namespace fs = std::filesystem;
    const fs::path dir = khy_test::tempRoot() / ("khy_cpu_check_107d_" + std::to_string(getpid()) + "_" + std::to_string(zenityExit));
    fs::create_directories(dir);
    const fs::path ran = dir / "ran.txt";
    for (const char* tool : {"zenity", "kdialog"}) {
        std::ofstream z(dir / tool);
        z << "#!/bin/sh\necho " << tool << " >> '" << ran.string() << "'\nexit " << (std::string(tool) == "zenity" ? zenityExit : 0) << "\n";
    }
    fs::permissions(dir / "zenity", fs::perms::owner_all);
    fs::permissions(dir / "kdialog", fs::perms::owner_all);
    const std::string self = fs::read_symlink("/proc/self/exe").string();
    const std::string cmd = "env -u WAYLAND_DISPLAY DISPLAY=:khy-test PATH='" + dir.string() + ":/usr/bin:/bin' KHY_PRETEND_OLD_CPU=1 '" + self +
                            "' --gtest_list_tests < /dev/null > /dev/null 2>&1";
    const int status = std::system(cmd.c_str());
    *programExit = WIFEXITED(status) ? WEXITSTATUS(status) : -1;
    std::string shown = slurp(ran);
    std::error_code ec;
    fs::remove_all(dir, ec);
    return shown;
}
} // namespace

// Closing the zenity box with the window's X or Esc makes zenity exit 1 (5 on
// a timeout). Before task 107d that counted as "no window" and the same
// message came up a second time from kdialog.
TEST(CpuCheck, ClosingTheBoxWithTheWindowXShowsItOnlyOnce) {
    if (builtFeatures() == 0) GTEST_SKIP() << "a baseline x86-64 build needs nothing";
    for (int code : {1, 5}) {
        int exitCode = 0;
        EXPECT_EQ(dialogsShownWhenZenityExits(code, &exitCode), "zenity\n") << "zenity exit " << code;
        EXPECT_EQ(exitCode, kCpuCheckExitCode);
    }
}

// zenity that cannot run (127 = not found, from a wrapper script) still
// falls back to kdialog.
TEST(CpuCheck, AZenityThatCannotRunFallsBackToKdialog) {
    if (builtFeatures() == 0) GTEST_SKIP() << "a baseline x86-64 build needs nothing";
    int exitCode = 0;
    EXPECT_EQ(dialogsShownWhenZenityExits(127, &exitCode), "zenity\nkdialog\n");
    EXPECT_EQ(exitCode, kCpuCheckExitCode);
}
#endif
