// The start-up CPU check (task 107, kke/CpuCheck.h): a CPU without what the
// build was compiled for gets a plain message, not "illegal instruction".
// The real thing, on an emulated old CPU, is in the hand-off sheet
// (qemu-x86_64 -cpu Westmere); these hold the parts that need no emulator.
#include "kke/CpuCheck.h"
#include <gtest/gtest.h>
#include <cstdlib>
#include <string>

using namespace kke::cpu;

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
// before anything else runs. KKE_PRETEND_OLD_CPU=1 makes this CPU look old.
TEST(CpuCheck, AnOldCpuGetsTheMessageAndExitCode86) {
    GTEST_FLAG_SET(death_test_style, "threadsafe");
    EXPECT_EXIT(
        {
            setenv("KKE_PRETEND_OLD_CPU", "1", 1);
            const uint32_t missing = missingFeatures(builtFeatures(), cpuFeatures());
            if (missing == 0) std::_Exit(0); // a build for baseline x86-64 needs nothing
            refuseToStart(missing, false);
        },
        ::testing::ExitedWithCode(builtFeatures() == 0 ? 0 : kCpuCheckExitCode), builtFeatures() == 0 ? "" : "needs a");
}
#endif
