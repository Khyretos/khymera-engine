// Credit: see khy/PathTrace.h.

// The path-traced reference view's switch and settings (task 68b): plain state the editor writes and the render backend
// reads (khy/PathTrace.h). The trace itself is engine/src/backends/render/vulkan/PathTracePass.cpp.
#include "khy/PathTrace.h"

#include "khy/DevTools.h"

#include <algorithm>
#include <mutex>

namespace khy::pathtrace {

namespace {

struct State {
    std::mutex mutex;
    bool on = false;
    bool envRead = false;
    Settings settings;
    Stats stats;
    uint64_t generation = 1;
};

State& state() {
    static State s;
    return s;
}

// KHY_PATH_TRACE=1 turns it on from the start (pictures, the PC's look checks); read once.
void readEnv(State& s) {
    if (s.envRead) return;
    s.envRead = true;
    if (dev::flag("KHY_PATH_TRACE")) s.on = true;
}

} // namespace

void setOn(bool on) {
    State& s = state();
    const std::lock_guard<std::mutex> lock(s.mutex);
    readEnv(s);
    if (s.on == on) return;
    s.on = on;
    ++s.generation;
}

bool on() {
    State& s = state();
    const std::lock_guard<std::mutex> lock(s.mutex);
    readEnv(s);
    return s.on;
}

Settings settings() {
    State& s = state();
    const std::lock_guard<std::mutex> lock(s.mutex);
    return s.settings;
}

void setSettings(const Settings& settings) {
    State& s = state();
    const std::lock_guard<std::mutex> lock(s.mutex);
    Settings clean = settings;
    clean.bounces = std::clamp(clean.bounces, 0, 16);
    clean.maxSamples = std::clamp(clean.maxSamples, 1, 1 << 16);
    clean.sunScale = std::clamp(clean.sunScale, 0.0f, 10.0f);
    clean.skyScale = std::clamp(clean.skyScale, 0.0f, 10.0f);
    s.settings = clean;
    ++s.generation;
}

void restart() {
    State& s = state();
    const std::lock_guard<std::mutex> lock(s.mutex);
    ++s.generation;
}

Stats stats() {
    State& s = state();
    const std::lock_guard<std::mutex> lock(s.mutex);
    return s.stats;
}

uint64_t generation() {
    State& s = state();
    const std::lock_guard<std::mutex> lock(s.mutex);
    return s.generation;
}

void report(const Stats& stats) {
    State& s = state();
    const std::lock_guard<std::mutex> lock(s.mutex);
    s.stats = stats;
}

} // namespace khy::pathtrace
