// Credit: see khy/Random.h.
#include "khy/Random.h"

#include "khy/DevTools.h"
#include "khy/Log.h"

#include <cerrno>
#include <cstdlib>
#include <mutex>
#include <optional>
#include <random>

namespace khy {

namespace {

std::mutex g_mutex;
std::optional<uint64_t> g_seed;

// KHY_SEED as a number: decimal or 0x hex, the whole text.
std::optional<uint64_t> seedFromEnv() {
    const char* text = dev::env("KHY_SEED");
    if (!text || !*text) return std::nullopt;
    errno = 0;
    char* end = nullptr;
    const unsigned long long value = std::strtoull(text, &end, 0);
    if (errno != 0 || !end || *end != '\0' || *text == '-') {
        log::get("random")->warn("KHY_SEED='{}' is not a number; using a fresh seed", text);
        return std::nullopt;
    }
    return static_cast<uint64_t>(value);
}

uint64_t freshSeed() {
    // The platform layer is the one place entropy comes from.
    std::random_device device;
    uint64_t seed = (static_cast<uint64_t>(device()) << 32) ^ device();
    return splitmix64(seed);
}

} // namespace

uint64_t sessionSeed() {
    std::lock_guard lock(g_mutex);
    if (!g_seed) {
        if (auto fromEnv = seedFromEnv()) {
            g_seed = fromEnv;
            log::get("random")->info("Session seed {} (from KHY_SEED)", *g_seed);
        } else {
            g_seed = freshSeed();
            log::get("random")->info("Session seed {} (KHY_SEED={} repeats this run)", *g_seed, *g_seed);
        }
    }
    return *g_seed;
}

void setSessionSeed(uint64_t seed) {
    std::lock_guard lock(g_mutex);
    g_seed = seed;
}

} // namespace khy
