#pragma once

// Big crowds on the GL tier (khy::BigCrowdModule there, engine/src/BigCrowdGl.cpp): WebGL2 and GLES 3.0 have no
// compute and no storage buffers, so the processor picks who is drawn and how fine, and the vertex shader reads the
// bodies' poses from a texture. The choices, as plain functions.

#include "khy/BigCrowd.h"

#include <glm/glm.hpp>

#include <algorithm>
#include <cmath>
#include <cstdint>

namespace khy {

// The clip an action plays: its own, else idle, walk or whatever the body has (as on Vulkan).
inline const CrowdClipBake& crowdClipOrFallback(const CrowdBodyBake& body, size_t action) {
    if (action < body.clips.size() && body.clips[action].frames > 0) return body.clips[action];
    for (const CrowdAction a : { CrowdAction::Idle, CrowdAction::Walk })
        if (body.clips[static_cast<size_t>(a)].frames > 0) return body.clips[static_cast<size_t>(a)];
    for (const CrowdClipBake& c : body.clips)
        if (c.frames > 0) return c;
    return body.clips[0];
}

// The two palette frames round `seconds` into a clip, and how far between them (shaders/crowd_common.glsl's
// clipFrames).
struct CrowdFramePair {
    uint32_t first = 0, second = 0;
    float between = 0.0f;
};
inline CrowdFramePair crowdFramePair(const CrowdClipBake& clip, float seconds) {
    const float length = std::max(clip.duration, 1e-3f);
    const float t = clip.loop ? seconds - length * std::floor(seconds / length) : std::clamp(seconds, 0.0f, length);
    const float f = std::max(0.0f, t * clip.fps);
    const uint32_t n = std::max(clip.frames, 1u);
    CrowdFramePair out;
    out.first = std::min(static_cast<uint32_t>(f), n - 1u);
    out.second = clip.loop ? (out.first + 1u) % n : std::min(out.first + 1u, n - 1u);
    out.between = f - std::floor(f);
    out.first += clip.firstFrame;
    out.second += clip.firstFrame;
    return out;
}

// Which mesh level a person is drawn at: `size` is their height as a share of the screen's, against the limits below
// which level 1 and level 2 take over (BigCrowdModule::Settings::lodSizes). No cards on this tier: the farthest are
// the coarsest mesh.
inline int crowdGlLevel(float size, float bias, const glm::vec3& limits, bool levels) {
    if (!levels) return 0;
    if (size * bias > limits.x) return 0;
    return size * bias > limits.y ? 1 : 2;
}

} // namespace khy
