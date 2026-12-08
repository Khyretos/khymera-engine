#pragma once
// The camera fade's easing for script bodies (G433c, Kees 2026-12-08: walking through a house "at a normal pace ... without
// seeing things just randomly disappear ... The things should remain visible but only slightly so").
//
// Each body carries a share of the fade (0 drawn solid .. 1 as faded as the camera fade says). It moves toward 1 while the
// camera's rays meet the body, or any body of its fade group (a storey of a house: met one wall, the whole storey fades,
// its bed with it, so no part of a wall vanishes on its own and nothing upstairs shows solid through a faded roof), and
// back toward 0 once nothing of it is met, over `ease` seconds each way (0: at once).
//
// Used by khy::ScriptModule (its bodies; physics.box fadeGroup, player.cameraFade's 7th) and tests/test_camera_fade_ease.cpp.

#include <glm/vec2.hpp>

#include <algorithm>
#include <cstdint>
#include <vector>

namespace khy::camera_fade {

// One step of a share toward 1 (met) or 0 over `ease` seconds; ease <= 0 jumps there.
inline float step(float share, bool met, float dt, float ease) {
    const float d = ease > 0.0f ? std::max(dt, 0.0f) / ease : 1.0f;
    return met ? std::min(1.0f, share + d) : std::max(0.0f, share - d);
}

// The uv a body's vertices carry for its share (shaders/camera_cutout.glsl cameraFadeShare reads it back): (0, -(1 + share)).
inline glm::vec2 shareUv(float share) { return glm::vec2(0.0f, -1.0f - std::clamp(share, 0.0f, 1.0f)); }
// What cameraFadeShare gives for a uv (the shader's arithmetic, for tests): an uv.y under -0.5 carries a share, else 1.
inline float shareOf(const glm::vec2& uv) { return uv.y < -0.5f ? std::clamp(-uv.y - 1.0f, 0.0f, 1.0f) : 1.0f; }

// Every body's share one step on. `bodies`: anything with `id`, `fadeGroup` (0: none) and `fade` (float) members.
// `met`: the ids the rays met this frame (Lighting::seeThroughBodies). metOnly false: the game fades by layer alone, so
// every body counts as met. The two lists are kept between calls (no allocation once grown).
template <class Bodies>
void ease(Bodies& bodies, const std::vector<uint32_t>& met, bool metOnly, float dt, float seconds,
          std::vector<uint32_t>& sortedMet, std::vector<uint32_t>& groups) {
    sortedMet.assign(met.begin(), met.end());
    std::sort(sortedMet.begin(), sortedMet.end());
    const auto in = [](const std::vector<uint32_t>& v, uint32_t x) { return std::binary_search(v.begin(), v.end(), x); };
    groups.clear();
    if (metOnly)
        for (const auto& b : bodies)
            if (b.fadeGroup != 0u && in(sortedMet, b.id)) groups.push_back(b.fadeGroup);
    std::sort(groups.begin(), groups.end());
    for (auto& b : bodies) {
        const bool on = !metOnly || in(sortedMet, b.id) || (b.fadeGroup != 0u && in(groups, b.fadeGroup));
        b.fade = step(b.fade, on, dt, seconds);
    }
}

} // namespace khy::camera_fade
