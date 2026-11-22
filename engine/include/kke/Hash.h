#pragma once

// hash64: a fast 64-bit hash of bytes, the same on every platform the engine
// runs on (all little-endian). For noticing that data changed (a baked
// file's source, a state checksum), not for security: PackSeal's BLAKE2b is
// the one to use against tampering.

#include "kke/Random.h"

#include <cstddef>
#include <cstdint>
#include <cstring>
#include <string_view>

namespace kke {

// A fast 64-bit hash of bytes.
inline uint64_t hash64(const void* data, size_t size, uint64_t seed = 0) {
    const auto* p = static_cast<const unsigned char*>(data);
    uint64_t h = splitmix64(seed ^ (static_cast<uint64_t>(size) * 0x9e3779b97f4a7c15ull));
    size_t n = size;
    while (n >= 8) {
        uint64_t word;
        std::memcpy(&word, p, 8);
        h ^= splitmix64(word);
        h = ((h << 31) | (h >> 33)) * 0x9e3779b97f4a7c15ull;
        p += 8;
        n -= 8;
    }
    if (n > 0) {
        uint64_t word = 0;
        std::memcpy(&word, p, n);
        h ^= splitmix64(word ^ (static_cast<uint64_t>(n) << 56));
    }
    return splitmix64(h);
}

// A fast 64-bit hash of text.
inline uint64_t hash64(std::string_view text, uint64_t seed = 0) { return hash64(text.data(), text.size(), seed); }

} // namespace kke
