#pragma once

#include "khy/Application.h"
#include "khy/BenchRecorder.h"
#include "khy/Profiler.h"

namespace khy_showcase {

// Times one part of a Showcase call (PF4), two ways at once: a profiler
// zone ("Showcase.lava step" in a capture, docs/PROFILING.md) and a part
// in the benchmark report ("Showcase: lava step" under `parts`, ms a
// frame). Use the macro; both names must be string literals.
//
//   { KHY_SHOWCASE_PART(m_app, "lava step"); m_lava->fixedUpdate(...); }
//
// Costs two clock reads when no benchmark records, so it stays in.
class PartTimer {
public:
    PartTimer(khy::Application* app, const char* part, uint32_t zone) : m_bench(app ? app->benchmark() : nullptr), m_part(part), m_zone(zone) {}
    ~PartTimer() {
        if (m_bench) m_bench->addPart(m_part, m_watch.ms());
    }
    PartTimer(const PartTimer&) = delete;
    PartTimer& operator=(const PartTimer&) = delete;

private:
    khy::BenchRecorder* m_bench;
    const char* m_part;
    khy::Stopwatch m_watch;
    khy::Profiler::Scope m_zone;
};

} // namespace khy_showcase

#define KHY_SHOWCASE_PART(app, what)                                                                                   \
    static const uint32_t KHY_PROFILE_CONCAT(khyShowcaseZone_, __LINE__) = ::khy::Profiler::get().intern("Showcase." what); \
    const ::khy_showcase::PartTimer KHY_PROFILE_CONCAT(khyShowcasePart_, __LINE__)(app, "Showcase: " what,              \
                                                                                 KHY_PROFILE_CONCAT(khyShowcaseZone_, __LINE__))
