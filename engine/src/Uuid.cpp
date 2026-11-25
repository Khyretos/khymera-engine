#include "kke/Uuid.h"

#include "kke/Hash.h"

#include <atomic>
#include <chrono>
#include <cstdio>
#include <random>

namespace kke {

namespace {

// Sets the version nibble and the RFC 4122 variant bits.
Uuid stamp(uint64_t hi, uint64_t lo, unsigned version) {
    hi = (hi & 0xffffffffffff0fffull) | (uint64_t(version) << 12);
    lo = (lo & 0x3fffffffffffffffull) | 0x8000000000000000ull;
    return { hi, lo };
}

int hexValue(char c) {
    if (c >= '0' && c <= '9') return c - '0';
    if (c >= 'a' && c <= 'f') return c - 'a' + 10;
    if (c >= 'A' && c <= 'F') return c - 'A' + 10;
    return -1;
}

} // namespace

Uuid Uuid::make() {
    // The OS source, plus the clock and a counter so a broken source still gives different ids.
    static std::random_device device; // determinism: ok (asset ids must be unique, never replayed)
    static std::atomic<uint64_t> counter{ 0 };
    const uint64_t a = (uint64_t(device()) << 32) | device();
    const uint64_t b = (uint64_t(device()) << 32) | device();
    // determinism: ok (mixed into a unique id, not game state)
    const uint64_t now = uint64_t(std::chrono::steady_clock::now().time_since_epoch().count());
    const uint64_t mixed = splitmix64(now + 0x9e3779b97f4a7c15ull * (counter.fetch_add(1) + 1));
    return stamp(a ^ mixed, b ^ splitmix64(mixed), 4);
}

Uuid Uuid::derive(const Uuid& parent, std::string_view name) {
    const uint64_t seedHi = hash64(name, parent.hi);
    const uint64_t seedLo = hash64(name, parent.lo ^ 0xa5a5a5a5a5a5a5a5ull);
    return stamp(seedHi, seedLo, 8);
}

std::string Uuid::str() const {
    char buf[40];
    std::snprintf(buf, sizeof buf, "%08x-%04x-%04x-%04x-%012llx", unsigned(hi >> 32), unsigned((hi >> 16) & 0xffff), unsigned(hi & 0xffff),
                  unsigned(lo >> 48), static_cast<unsigned long long>(lo & 0xffffffffffffull));
    return buf;
}

std::optional<Uuid> Uuid::parse(std::string_view text) {
    if (text.size() != 36) return std::nullopt;
    uint64_t digits[2] = { 0, 0 };
    int count = 0;
    for (size_t i = 0; i < text.size(); ++i) {
        if (i == 8 || i == 13 || i == 18 || i == 23) {
            if (text[i] != '-') return std::nullopt;
            continue;
        }
        const int v = hexValue(text[i]);
        if (v < 0) return std::nullopt;
        digits[count / 16] = (digits[count / 16] << 4) | uint64_t(v);
        ++count;
    }
    Uuid id{ digits[0], digits[1] };
    if (id.isNil()) return std::nullopt;
    return id;
}

bool Uuid::looks(std::string_view text) { return parse(text).has_value(); }

} // namespace kke
