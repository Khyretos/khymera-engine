#include "khy/ShadowRays.h"

#include <cmath>

namespace khy {

ShadowRays shadowRaysFromName(const std::string& name, ShadowRays fallback) {
    if (name == "off") return ShadowRays::Off;
    if (name == "khy") return ShadowRays::Khy;
    if (name == "classic") return ShadowRays::Classic;
    if (name == "khy_software") return ShadowRays::Khy;
    if (name == "classic_software") return ShadowRays::Classic;
    return fallback;
}

bool shadowRaysSoftwareFromName(const std::string& name) { return name == "khy_software" || name == "classic_software"; }

bool shadowRayTraced(ShadowRays mode, float distance, const ShadowRaySettings& settings) {
    if (mode == ShadowRays::Off || distance > settings.maxDistance) return false;
    return mode == ShadowRays::Classic || distance >= settings.khyFrom;
}

float shadowRayLookup(float lit, float tracedDepth, float expectedDepth, const ShadowRaySettings& settings) {
    if (tracedDepth <= 0.0f) return -1.0f;
    return std::abs(tracedDepth - expectedDepth) <= settings.reprojectSlack * expectedDepth + 0.05f ? lit : -1.0f;
}

} // namespace khy
