// G361: Jolt's own zones (broad phase, finding collisions, the contact and constraint solves, islands) in khy
// captures, so contact generation can be timed phase by phase before anything in the solver changes. Only built
// with -DKHY_JOLT_PROFILE=ON (Jolt then defines JPH_EXTERNAL_PROFILE and calls these for every JPH_PROFILE scope,
// on its job threads too); a normal build has no Jolt zones and pays nothing. docs/PROFILING.md "Jolt's zones".
#include <Jolt/Jolt.h>

#include <Jolt/Core/Profiler.h>

#include "khy/Profiler.h"

#if defined(JPH_EXTERNAL_PROFILE)

#include <cstring>
#include <string>
#include <unordered_map>

namespace {

struct Measurement {
    uint32_t id = 0;
    double startUs = -1.0; // < 0: no capture running when it started
};
static_assert(sizeof(Measurement) <= 64, "ExternalProfileMeasurement keeps 64 bytes for us");

// Jolt names its zones with string literals (a function's name or a fixed text): one id per pointer, per thread.
uint32_t zoneId(const char* name) {
    thread_local std::unordered_map<const char*, uint32_t> ids;
    if (auto it = ids.find(name); it != ids.end()) return it->second;
    const uint32_t id = khy::Profiler::get().intern(std::string("jolt: ") + name);
    ids.emplace(name, id);
    return id;
}

} // namespace

JPH::ExternalProfileMeasurement::ExternalProfileMeasurement(const char* inName, JPH::uint32 /*inColor*/) {
    Measurement m;
    khy::Profiler& p = khy::Profiler::get();
    if (p.capturing()) {
        m.id = zoneId(inName);
        m.startUs = p.nowUs();
    }
    std::memcpy(mUserData, &m, sizeof m);
}

JPH::ExternalProfileMeasurement::~ExternalProfileMeasurement() {
    Measurement m;
    std::memcpy(&m, mUserData, sizeof m);
    if (m.startUs < 0.0) return;
    khy::Profiler& p = khy::Profiler::get();
    p.zone(m.id, m.startUs, p.nowUs() - m.startUs);
}

#endif
