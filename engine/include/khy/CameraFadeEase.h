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
#include <cmath>
#include <cstdint>
#include <vector>

namespace khy::camera_fade {

// One step of a share toward 1 (met) or 0 over `ease` seconds; ease <= 0 jumps there.
inline float step(float share, bool met, float dt, float ease) {
    const float d = ease > 0.0f ? std::max(dt, 0.0f) / ease : 1.0f;
    return met ? std::min(1.0f, share + d) : std::max(0.0f, share - d);
}

// Steps of the whole share in the uv (shaders/camera_cutout.glsl kFadeWholeSteps).
inline constexpr float kWholeSteps = 64.0f;
// Where the shares start in uv.y (camera_cutout.glsl kFadeUvBase): far below any texture's uv. CB n135 phone: at -1 a
// textured wall's own uv.y (block texture tiled by world position) read as a share, so bands of the outer wall stayed
// solid in front of the player while the camera's rays met it.
inline constexpr float kShareUvBase = 1000.0f;
// The uv a body's vertices carry for its shares (shaders/camera_cutout.glsl cameraFadeShare and cameraFadeWhole read them
// back): uv.y = -(1000 + share + 2 k), k = whole in 64ths; uv.x is left to the caller (glow.frag's glow).
// share: the fade of what of it lies between the camera and you (the usual fade); whole: of all of it, past you and under
// your shins too (a storey above you: its far walls and floor would stand solid behind the faded near ones, PC n134).
inline glm::vec2 shareUv(float share, float whole = 0.0f) {
    const float k = std::floor(std::clamp(whole, 0.0f, 1.0f) * kWholeSteps + 0.5f);
    return glm::vec2(0.0f, -kShareUvBase - std::clamp(share, 0.0f, 1.0f) - 2.0f * k);
}
// What cameraFadeShare gives for a uv (the shader's arithmetic, for tests): an uv.y under -999.5 carries a share, else 1.
inline float shareOf(const glm::vec2& uv) {
    if (uv.y >= 0.5f - kShareUvBase) return 1.0f;
    const float t = -uv.y - kShareUvBase;
    return std::clamp(t - 2.0f * std::floor(t * 0.5f), 0.0f, 1.0f);
}
// What cameraFadeWhole gives for a uv: 0 unless the uv carries a whole share.
inline float wholeOf(const glm::vec2& uv) {
    if (uv.y >= 0.5f - kShareUvBase) return 0.0f;
    return std::clamp(std::floor((-uv.y - kShareUvBase) * 0.5f) / kWholeSteps, 0.0f, 1.0f);
}

// Every body's shares one step on. `bodies`: anything with `id`, `fadeGroup` (0: none), `fade` and `fadeWhole` (float)
// members; fadeWhole moves toward 1 while the body's group is one of `forced`.
// `met`: the ids the rays met this frame (Lighting::seeThroughBodies). metOnly false: the game fades by layer alone, so
// every body counts as met. `forced`: groups the game fades met or not (Lighting::seeThroughGroups). The other lists are
// scratch, kept between calls (no allocation once grown).
template <class Bodies>
void ease(Bodies& bodies, const std::vector<uint32_t>& met, bool metOnly, float dt, float seconds,
          std::vector<uint32_t>& sortedMet, std::vector<uint32_t>& groups, const std::vector<uint32_t>& forced,
          std::vector<uint32_t>& sortedForced) {
    sortedMet.assign(met.begin(), met.end());
    std::sort(sortedMet.begin(), sortedMet.end());
    const auto in = [](const std::vector<uint32_t>& v, uint32_t x) { return std::binary_search(v.begin(), v.end(), x); };
    groups.clear();
    if (metOnly) groups.insert(groups.end(), forced.begin(), forced.end());
    sortedForced.assign(forced.begin(), forced.end());
    std::sort(sortedForced.begin(), sortedForced.end());
    if (metOnly)
        for (const auto& b : bodies)
            if (b.fadeGroup != 0u && in(sortedMet, b.id)) groups.push_back(b.fadeGroup);
    std::sort(groups.begin(), groups.end());
    for (auto& b : bodies) {
        const bool on = !metOnly || in(sortedMet, b.id) || (b.fadeGroup != 0u && in(groups, b.fadeGroup));
        b.fade = step(b.fade, on, dt, seconds);
        b.fadeWhole = step(b.fadeWhole, metOnly && b.fadeGroup != 0u && in(sortedForced, b.fadeGroup), dt, seconds);
    }
}

} // namespace khy::camera_fade
