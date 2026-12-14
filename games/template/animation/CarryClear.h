#pragma once
#include <algorithm>

namespace starter {

constexpr float kCarryClearMost = 0.1f; // m: carryClearStep's most
constexpr float kCarryClearFirst = 0.035f; // m: a carry's first frame, before any palm was drawn on the piece (a palm's thickness)

// G240: a carrying hand's target is kept this far (m) off the face it holds. `clear` is this frame's value, `depth` how
// deep the drawn palm or a finger's first bone is in the piece (m, khy::surfaceDepth), `dt` the frame (s). While the hand
// is in, the target goes out by the whole depth the next frame (G240 r2: eased over a few frames, the plank pinned up
// onto the hands at the pick-up still had them 52 mm in); while it is clear, it eases back in slowly, so the hand
// settles touching the face. 0..kCarryClearMost.
inline float carryClearStep(float clear, float depth, float dt) {
    constexpr float kTouch = 0.001f;  // m: in less than this is touching
    constexpr float kBackRate = 2.0f; // 1/s: how fast it eases back in while the hand is clear (PlayerBody looks a frame ahead)
    if (depth > kTouch) clear += depth;
    else clear -= clear * std::min(1.0f, kBackRate * dt);
    return std::clamp(clear, 0.0f, kCarryClearMost);
}

} // namespace starter
