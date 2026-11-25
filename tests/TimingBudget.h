// The limit of a timing test: written for an optimised build, loosened for an unoptimised (Debug) one, which runs the same code about ten
// times slower (the cloud runs Debug). It still catches a slowdown of several times, not the build type.
#pragma once

namespace kke_test {

// `releaseMs` in an optimised build; twelve times as much in Debug.
constexpr double timingLimitMs(double releaseMs) {
#ifdef NDEBUG
    return releaseMs;
#else
    return releaseMs * 12.0;
#endif
}

} // namespace kke_test
