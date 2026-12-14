#pragma once
#include <algorithm>

namespace starter {

// G240: a carrying hand's target is kept this far (m) off the face it holds. `clear` is this frame's value, `depth` how
// deep the drawn palm or a finger's first bone is in the piece (m, khy::surfaceDepth), `dt` the frame (s). While the hand
// is in, the target goes out quickly (most of the depth in a few frames, never faster than 0.6 m/s); while it is clear,
// it eases back in slowly, so the hand settles touching the face. 0..0.1 m.
inline float carryClearStep(float clear, float depth, float dt) {
    constexpr float kTouch = 0.001f;  // m: in less than this is touching
    constexpr float kOutRate = 15.0f; // 1/s: how fast the target leaves the piece
    constexpr float kOutMax = 0.6f;   // m/s: and never faster (as the palm fix)
    constexpr float kBackRate = 0.5f; // 1/s: how fast it eases back in while the hand is clear
    constexpr float kMost = 0.1f;     // m
    if (depth > kTouch) clear += std::min(depth * std::min(1.0f, kOutRate * dt), kOutMax * dt);
    else clear -= clear * std::min(1.0f, kBackRate * dt);
    return std::clamp(clear, 0.0f, kMost);
}

} // namespace starter
