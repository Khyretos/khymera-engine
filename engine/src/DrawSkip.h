#pragma once

#include <cstdint>

namespace khy {

// When a frame is not drawn because there is nothing to draw into (the window is minimised), and how fast the loop
// may then run. Pure, so it is tested without a window (tests/test_draw_skip.cpp).

// Windows reports a minimised window's surface as 0 x 0. No swapchain, depth image or framebuffer can be made at that
// size (the driver and the memory library refuse, which ended the game).
constexpr bool surfaceDrawable(uint32_t width, uint32_t height) { return width > 0 && height > 0; }

// Whether this frame's drawing is left out. `wanted`: somebody needs the picture although the window is minimised (a
// screenshot, a video, a headset, another window); a surface without a size can't be drawn even then.
constexpr bool skipDrawing(bool minimised, bool wanted, uint32_t surfaceWidth, uint32_t surfaceHeight) {
    return !surfaceDrawable(surfaceWidth, surfaceHeight) || (minimised && !wanted);
}

// Frames a second (0 = no limit) for the loop. A frame that showed nothing was not held back by the display's refresh,
// so without a cap of its own the loop would run flat out: it runs at 60 then, the simulation's own rate, so game time,
// sound and networking go on at full speed.
constexpr float kNothingShownFps = 60.0f;
constexpr float loopLimit(float limit, bool nothingShown) {
    if (!nothingShown) return limit;
    return limit > 0.0f && limit < kNothingShownFps ? limit : kNothingShownFps;
}

} // namespace khy
