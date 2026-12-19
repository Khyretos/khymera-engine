#pragma once
// Learned from, written anew (nothing copied):
// - Steele, Lea, Flood 2014, "Fast Splittable Pseudorandom Number Generators" (OOPSLA 2014): splitmix64.
// - O'Neill 2014, "PCG: A Family of Simple Fast Space-Efficient Statistically Good Algorithms for Random Number Generation"
//   (Harvey Mudd College report HMC-CS-2014-0905, https://www.pcg-random.org, MIT or Apache-2.0): PCG32.
// - Fowler, Noll, Vo, the FNV-1a hash (http://www.isthe.com/chongo/tech/comp/fnv/, public domain).

// Randomness the engine controls (docs/DETERMINISM.md).
//
// Game code never takes entropy from anywhere the engine didn't hand it:
// not the clock, not std::random_device, not an unseeded generator. The
// engine picks one session seed when the game starts and everything random
// is derived from it, so a run can be repeated exactly: the same seed and
// the same inputs give the same game.
//
//   KHY_SEED=12345 ./mygame       repeat a run (developer builds; the log
//                                 prints each run's seed at startup)
//
// Lua's math.random is seeded from it (ScriptVM), so scripts are
// reproducible too.

#include <cmath>
#include <cstdint>
#include <string_view>

namespace khy {

// The seed of this run. Chosen once, on first use: KHY_SEED when it's set
// (decimal or 0x hex; developer builds only, khy::dev::env), otherwise
// fresh entropy from the operating system. Logged once, so any run can be
// replayed with KHY_SEED. Thread-safe.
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

// The seed of one fixed tick (FixedUpdateContext::tickSeed): from the
// session seed and the tick number alone, so a replay gets it back.
constexpr uint64_t tickSeed(uint64_t sessionSeed, uint64_t tickIndex) {
    return splitmix64(deriveSeed(sessionSeed, "tick") + tickIndex);
}

// A small, fast random generator for simulation code: PCG32 (O'Neill,
// pcg-random.org), the same numbers on every platform and compiler, unlike
// std::mt19937's distributions. Copyable: save one with the game state and
// a rewind or a replay draws the same numbers again.
//
//   khy::Rng loot = khy::Rng::named("loot");   // from the session seed
//   if (loot.chance(0.1f)) ...;  int d = loot.range(1, 6);  float t = loot.unit();
//
// Also a UniformRandomBitGenerator, for the rare std:: distribution (whose
// numbers then depend on the standard library, so not in replayed code).
class Rng {
public:
    using result_type = uint32_t;
    // The smallest number it gives.
    static constexpr result_type min() { return 0; }
    // The biggest number it gives.
    static constexpr result_type max() { return 0xffffffffu; }

    constexpr Rng() : Rng(0) {} // seed 0, the default stream
    // `stream` picks one of 2^63 independent sequences for the same seed.
    constexpr explicit Rng(uint64_t seed, uint64_t stream = 0xda3e39cb94b95bdbull) : m_inc((stream << 1u) | 1u) {
        next();
        m_state += seed;
        next();
    }
    // A generator for one purpose, from the session seed.
    static Rng named(std::string_view name) { return Rng(deriveSeed(sessionSeed(), name)); }

    // The next 32-bit number.
    constexpr uint32_t next() {
        const uint64_t old = m_state;
        m_state = old * 6364136223846793005ull + m_inc;
        const uint32_t xorshifted = static_cast<uint32_t>(((old >> 18u) ^ old) >> 27u);
        const uint32_t rot = static_cast<uint32_t>(old >> 59u);
        return (xorshifted >> rot) | (xorshifted << ((32u - rot) & 31u));
    }
    constexpr uint32_t operator()() { return next(); }
    // The next 64-bit number.
    constexpr uint64_t next64() { return (static_cast<uint64_t>(next()) << 32) | next(); }

    // 0 .. n-1 without modulo bias (Lemire); 0 when n is 0.
    constexpr uint32_t below(uint32_t n) {
        if (n == 0) return 0;
        uint64_t m = static_cast<uint64_t>(next()) * n;
        uint32_t low = static_cast<uint32_t>(m);
        if (low < n) {
            const uint32_t threshold = (0u - n) % n;
            while (low < threshold) {
                m = static_cast<uint64_t>(next()) * n;
                low = static_cast<uint32_t>(m);
            }
        }
        return static_cast<uint32_t>(m >> 32);
    }
    // lo .. hi, both included (swapped when hi < lo).
    constexpr int range(int lo, int hi) {
        if (hi < lo) {
            const int t = lo;
            lo = hi;
            hi = t;
        }
        const uint32_t span = static_cast<uint32_t>(static_cast<int64_t>(hi) - lo) + 1u;
        if (span == 0) return static_cast<int>(next()); // the whole int range
        return static_cast<int>(static_cast<int64_t>(lo) + below(span));
    }
    // [0, 1), 24 bits: every value exactly representable as a float.
    constexpr float unit() { return static_cast<float>(next() >> 8) * (1.0f / 16777216.0f); }
    constexpr float range(float lo, float hi) { return lo + (hi - lo) * unit(); } // [lo, hi)
    constexpr bool chance(float p) { return unit() < p; } // true with probability p
    // Roughly normal, mean 0, sd 1, never past +-6: the sum of 12 unit()s
    // minus 6. Only adds, so the same on every platform, unlike
    // std::normal_distribution.
    constexpr float gauss() {
        float sum = 0.0f;
        for (int i = 0; i < 12; ++i) sum += unit();
        return sum - 6.0f;
    }
    // Gamma(shape, 1), shape > 0 (Marsaglia and Tsang), for mixes such as a
    // Dirichlet: gamma(a) / (gamma(a) + gamma(b) + ...). It uses std::log
    // and std::pow, which a C library may round differently in the last
    // bit, so use it for looks, never for simulation state.
    float gamma(float shape) {
        if (!(shape > 0.0f)) return 0.0f;
        if (shape < 1.0f) {
            const float u = unit();
            return gamma(shape + 1.0f) * std::pow(u > 0.0f ? u : 1e-7f, 1.0f / shape);
        }
        const float d = shape - 1.0f / 3.0f, c = 1.0f / std::sqrt(9.0f * d);
        for (;;) {
            const float x = gauss();
            const float v0 = 1.0f + c * x;
            if (v0 <= 0.0f) continue;
            const float v = v0 * v0 * v0, u = unit();
            if (u < 1.0f - 0.0331f * x * x * x * x) return d * v;
            if (u > 0.0f && std::log(u) < 0.5f * x * x + d * (1.0f - v + std::log(v))) return d * v;
        }
    }

    // The whole state, to save and restore (rewind, save games).
    struct State {
        uint64_t state = 0, inc = 1;
        constexpr bool operator==(const State&) const = default;
    };
    // Saves the generator's state.
    constexpr State save() const { return {m_state, m_inc}; }
    // Restores a saved state.
    constexpr void load(const State& s) {
        m_state = s.state;
        m_inc = s.inc | 1u;
    }
    constexpr bool operator==(const Rng& o) const { return m_state == o.m_state && m_inc == o.m_inc; }

private:
    uint64_t m_state = 0;
    uint64_t m_inc = 1;
};

} // namespace khy
