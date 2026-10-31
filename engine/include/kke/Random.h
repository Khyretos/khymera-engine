#pragma once

// Randomness the engine controls (docs/DETERMINISM.md).
//
// Game code never takes entropy from anywhere the engine didn't hand it:
// not the clock, not std::random_device, not an unseeded generator. The
// engine picks one session seed when the game starts and everything random
// is derived from it, so a run can be repeated exactly: the same seed and
// the same inputs give the same game.
//
//   KKE_SEED=12345 ./mygame       repeat a run (developer builds; the log
//                                 prints each run's seed at startup)
//
// Lua's math.random is seeded from it (ScriptVM), so scripts are
// reproducible too.

#include <cstdint>
#include <string_view>

namespace kke {

// The seed of this run. Chosen once, on first use: KKE_SEED when it's set
// (decimal or 0x hex; developer builds only, kke::dev::env), otherwise
// fresh entropy from the operating system. Logged once, so any run can be
// replayed with KKE_SEED. Thread-safe.
uint64_t sessionSeed();

// Replaces the session seed (a replay, a server's match seed, tests).
// Only what derives a seed after this call sees the new one.
void setSessionSeed(uint64_t seed);

// splitmix64: one well-mixed 64-bit value from another. The same on every
// platform and compiler.
constexpr uint64_t splitmix64(uint64_t x) {
    x += 0x9e3779b97f4a7c15ull;
    x = (x ^ (x >> 30)) * 0xbf58476d1ce4e5b9ull;
    x = (x ^ (x >> 27)) * 0x94d049bb133111ebull;
    return x ^ (x >> 31);
}

// A seed for one named purpose ("lua", "loot", "ai"), derived from `seed`:
// different names give unrelated sequences, the same name the same one.
constexpr uint64_t deriveSeed(uint64_t seed, std::string_view name) {
    uint64_t h = 0xcbf29ce484222325ull; // FNV-1a
    for (char c : name) {
        h ^= static_cast<unsigned char>(c);
        h *= 0x100000001b3ull;
    }
    return splitmix64(seed ^ splitmix64(h));
}

} // namespace kke
