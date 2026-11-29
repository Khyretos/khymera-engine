#pragma once
// The start-up CPU check (task 107, docs/PLATFORMS.md "CPUs without AVX2").
//
// Our normal builds are compiled for AVX2 (Jolt's USE_* options reach every
// engine file, and FEMFX needs AVX2 + FMA). On a CPU without it the program
// used to stop at its first AVX2 instruction with "illegal instruction" and no
// word on why. Now a check runs before any of our code: it compares what the
// build was compiled for with what the CPU (and the operating system) can run,
// and on a mismatch it prints a plain message, shows it in a window when there
// is no terminal, and exits with kCpuCheckExitCode.
//
// How it runs first: engine/src/cpu/CpuCheck.cpp is an object library of its
// own, built for baseline x86-64 (SSE2 only, no LTO), and linked into every
// program that links khy_engine. Its start-up function runs before any of our
// code: on Linux from .preinit_array, before even the shared libraries'
// start-up code; elsewhere before every other static constructor (priority
// 101 on GCC/Clang, the .CRT$XCB table on MSVC). It is plain C inside, because
// an inline C++ function can end up as the AVX2 copy from another file
// (CpuCheck.cpp says how that was found). What the build was
// compiled for comes from engine/src/cpu/CpuBuiltFeatures.cpp, a data-only
// file compiled with exactly the flags every khy_engine user gets.
//
// KHY_PRETEND_OLD_CPU=1 makes the check act as if the CPU had SSE2 only, to
// see the message on a new PC.
//
// Only x86 has the check; on other CPUs (arm64 phones, the web) every
// function here reports nothing missing.

#include <cstdint>
#include <string>

namespace khy::cpu {

// The instruction sets a build can be compiled for, as bits.
enum Feature : uint32_t {
    SSE4_1 = 1u << 0,
    SSE4_2 = 1u << 1,
    POPCNT = 1u << 2,
    AVX = 1u << 3,
    AVX2 = 1u << 4,
    FMA = 1u << 5,
    F16C = 1u << 6,
    LZCNT = 1u << 7,
    BMI1 = 1u << 8,
    BMI2 = 1u << 9,
    MOVBE = 1u << 10,
    AVX512F = 1u << 11,
};

inline constexpr int kCpuCheckExitCode = 86;

// What this build's engine code was compiled for (from the compiler's own
// __AVX2__-style macros, not from a list that could go stale).
uint32_t builtFeatures();
// What this CPU and operating system can run. The AVX family also needs the
// OS to save the wide registers (XGETBV), or it counts as missing.
uint32_t cpuFeatures();
// The features the build needs that `have` lacks.
inline uint32_t missingFeatures(uint32_t built, uint32_t have) { return built & ~have; }
// "AVX2, FMA, F16C": the names of the bits in `features`, in the order above.
std::string featureNames(uint32_t features);
// The message a player sees: what is missing, and how to rebuild for an older
// CPU (the low-end-pc preset and the docs page). Empty when nothing is missing.
std::string startupMessage(uint32_t missing);
// Prints `startupMessage(missing)` to stderr, shows it in a window when
// `window` is true and stderr is not a terminal, and exits with
// kCpuCheckExitCode without running anything else. Exposed for the tests.
[[noreturn]] void refuseToStart(uint32_t missing, bool window);

} // namespace khy::cpu
