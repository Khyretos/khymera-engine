# khy/Random.h

Learned from, written anew (nothing copied): Steele, Lea, Flood 2014, "Fast Splittable Pseudorandom Number Generators" (OOPSLA 2014): splitmix64. O'Neill 2014, "PCG: A Family of Simple Fast Space-Efficient Statistically Good Algorithms for Random Number Generation" (Harvey Mudd College report HMC-CS-2014-0905, https://www.pcg-random.org, MIT or Apache-2.0): PCG32. Fowler, Noll, Vo, the FNV-1a hash (http://www.isthe.com/chongo/tech/comp/fnv/, public domain).

- `uint64_t sessionSeed()`: The seed of this run. Chosen once, on first use: KHY_SEED when it's set (decimal or 0x hex; developer builds only, khy::dev::env), otherwise fresh entropy from the operating system. Logged once, so any run can be replayed with KHY_SEED. Thread-safe.
- `void setSessionSeed(uint64_t seed)`: Replaces the session seed (a replay, a server's match seed, tests). Only what derives a seed after this call sees the new one.
- `constexpr uint64_t splitmix64(uint64_t x)`: splitmix64: one well-mixed 64-bit value from another. The same on every platform and compiler.
- `constexpr uint64_t deriveSeed(uint64_t seed, std::string_view name)`: A seed for one named purpose ("lua", "loot", "ai"), derived from `seed`: different names give unrelated sequences, the same name the same one.
- `constexpr uint64_t tickSeed(uint64_t sessionSeed, uint64_t tickIndex)`: The seed of one fixed tick (FixedUpdateContext::tickSeed): from the session seed and the tick number alone, so a replay gets it back.
- `class Rng`: Also a UniformRandomBitGenerator, for the rare std:: distribution (whose numbers then depend on the standard library, so not in replayed code).
- `static constexpr result_type min()`: The smallest number it gives.
- `static constexpr result_type max()`: The biggest number it gives.
- `static Rng named(std::string_view name)`: A generator for one purpose, from the session seed.
- `constexpr uint32_t next()`: The next 32-bit number.
- `constexpr uint64_t next64()`: The next 64-bit number.
- `constexpr uint32_t below(uint32_t n)`: 0 .. n-1 without modulo bias (Lemire); 0 when n is 0.
- `constexpr int range(int lo, int hi)`: lo .. hi, both included (swapped when hi < lo).
- `constexpr float unit()`: [0, 1), 24 bits: every value exactly representable as a float.
- `constexpr float range(float lo, float hi)`: [lo, hi)
- `constexpr bool chance(float p)`: true with probability p
- `constexpr float gauss()`: Roughly normal, mean 0, sd 1, never past +-6: the sum of 12 unit()s minus 6. Only adds, so the same on every platform, unlike std::normal_distribution.
- `float gamma(float shape)`: Gamma(shape, 1), shape > 0 (Marsaglia and Tsang), for mixes such as a Dirichlet: gamma(a) / (gamma(a) + gamma(b) + ...). It uses std::log and std::pow, which a C library may round differently in the last bit, so use it for looks, never for simulation state.
- `struct State`: The whole state, to save and restore (rewind, save games).
- `constexpr State save() const`: Saves the generator's state.
- `constexpr void load(const State& s)`: Restores a saved state.
