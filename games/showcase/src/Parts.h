#pragma once

#include "kke/Application.h"
#include "kke/BenchRecorder.h"
#include "kke/Profiler.h"

namespace kke_showcase {

// Times one part of a Showcase call (PF4), two ways at once: a profiler
// zone ("Showcase.lava step" in a capture, docs/PROFILING.md) and a part
// in the benchmark report ("Showcase: lava step" under `parts`, ms a
// frame). Use the macro; both names must be string literals.
//
//   { KKE_SHOWCASE_PART(m_app, "lava step"); m_lava->fixedUpdate(...); }
//
// Costs two clock reads when no benchmark records, so it stays in.
class PartTimer {
public:
    PartTimer(kke::Application* app, const char* part, uint32_t zone) : m_bench(app ? app->benchmark() : nullptr), m_part(part), m_zone(zone) {}
    ~PartTimer() {
        if (m_bench) m_bench->addPart(m_part, m_watch.ms());
    }
    PartTimer(const PartTimer&) = delete;
    PartTimer& operator=(const PartTimer&) = delete;

private:
    kke::BenchRecorder* m_bench;
    const char* m_part;
    kke::Stopwatch m_watch;
    kke::Profiler::Scope m_zone;
};

} // namespace kke_showcase

#define KKE_SHOWCASE_PART(app, what)                                                                                   \
    static const uint32_t KKE_PROFILE_CONCAT(kkeShowcaseZone_, __LINE__) = ::kke::Profiler::get().intern("Showcase." what); \
    const ::kke_showcase::PartTimer KKE_PROFILE_CONCAT(kkeShowcasePart_, __LINE__)(app, "Showcase: " what,              \
                                                                                 KKE_PROFILE_CONCAT(kkeShowcaseZone_, __LINE__))
