// The limit of a timing test: written for an optimised build, loosened for an unoptimised (Debug) one, which runs the same code much
// slower (the cloud runs Debug). It still catches a slowdown of several times, not the build type.
//
// How much slower, measured on one machine (kireserver, 22 December 2026): the reference loop 7.4x (0.130 ms, Debug 0.96 ms), a frame of
// surf breakers 27x (0.172 ms, Debug 4.6 ms), a dent in a box 22x (0.19 ms, Debug 4.3 ms): plain arithmetic loses little without the optimiser, code full of small calls a lot.
#pragma once

#include <algorithm>
#include <chrono>
#include <cmath>

namespace khy_test {

#ifdef NDEBUG
inline constexpr double kDebugLoop = 1.0;
inline constexpr double kDebugCode = 1.0;
#else
inline constexpr double kDebugLoop = 7.5;  // the reference loop: decides when a machine counts as slow or loaded
inline constexpr double kDebugCode = 20.0; // the code under test (12 before: less than the breakers need on a quiet machine)
#endif

// How long a fixed reference workload (float multiply-adds, polynomial sin and sqrt, a little libm) takes on this machine, ms, best of
// five runs. Pure libm read 10x slower on the Windows gate than here while the surf code was 3 to 4x slower, pure arithmetic only 1.3x:
// the mix below sits where the surf code does.
inline double referenceLoopMs() {
    double best = 1e30;
    for (int run = 0; run < 5; ++run) {
        const auto a = std::chrono::steady_clock::now();
        float acc = 0.0f;
        for (int i = 1; i <= 60000; ++i) {
            const float x = float(i) * 0.0137f;
            const float r = x - 6.2831853f * std::floor(x * 0.15915494f) - 3.1415927f; // -pi..pi
            const float r2 = r * r;
            const float s = r * (1.0f - r2 * (0.16666667f - r2 * (0.0083333f - r2 * 0.0001984f)));
            acc += s * (1.0f - x * 0.0001f) + std::sqrt(x) * (1.0f - r2 * 0.1f);
            // One libm sin/exp/cos every 12 steps: the surf code is mostly arithmetic with some libm. Measured against it (Windows gate,
            // 12 Dec): MinGW libm 10x glibc's, plain arithmetic 1.3x, the surf wave 4.3x and breakers 3x; this mix reads about 3.6x there.
            if (i % 12 == 0) acc += std::sin(x) * std::exp(-x * 0.0001f) + std::cos(x * 0.7f);
        }
        volatile float sink = acc; // keeps the loop
        (void)sink;
        best = std::min(best, std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - a).count());
    }
    return best;
}

// How many times slower than the machine the limits were written on this one is, from the reference loop (1 on that machine or a
// faster one, at most 12: a loop that slow means something else is wrong). `referenceMs` is the loop's time on the reference
// machine in this build type. The limit of a timing test is then `releaseMs * machineSlowness(...)`: a slower CPU gets room, a
// 2x slowdown of the code under test on any CPU still fails (the loop is measured on the same machine, just before).
// The reference loop's time on the machine the surf limits were written on (the cloud test machine, an optimised build), ms.
inline constexpr double kReferenceLoopMs = 0.255 * kDebugLoop;

// 5 in an optimised build: the code under test gets at most five times the room.
#ifdef NDEBUG
inline constexpr double kMaxSlowness = 5.0;
#else
inline constexpr double kMaxSlowness = 12.0;
#endif

inline double machineSlowness(double referenceMs) {
    static const double loop = referenceLoopMs();
    return std::clamp(loop / referenceMs, 1.0, kMaxSlowness);
}

// The same, measured again now instead of once per process: for a timing test that may run while the machine is loaded (4 shards, or
// suite-repeat's parallel copies in WSL: Zones, SurfBreakers, SurfWave, Wildlife failed there, 13 Dec). Call it right after the
// measured code, so the loop sees the same load the code did; a 2x slowdown of the code itself still fails.
inline double machineSlownessNow(double referenceMs) {
    return std::clamp(referenceLoopMs() / referenceMs, 1.0, kMaxSlowness);
}

// The fastest of `runs` calls of `once` (each returns its time, in any unit): what the code costs when nothing else takes the CPU; the slower runs
// are other programs. Each timing test checks this, not one run.
template <class F>
double fastestRun(int runs, F&& once) {
    double best = 1e30;
    for (int run = 0; run < runs; ++run) best = std::min(best, static_cast<double>(once()));
    return best;
}

// `releaseMs` in an optimised build; twenty times as much in Debug.
constexpr double timingLimitMs(double releaseMs) { return releaseMs * kDebugCode; }

} // namespace khy_test
