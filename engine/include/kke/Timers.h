#pragma once

// Countdown and count-up timers kept in a plain float, as most modules
// keep them: one call takes the frame's time off (or adds it on) and
// says whether the timer has run out, so a test reads as one condition
// with no assignment hidden inside it.

namespace kke {

// Takes dt off a timer; true when it has run out (reached 0 or less).
inline bool tickDown(float& timer, float dt) {
    timer -= dt;
    return timer <= 0.0f;
}

// Adds dt to a timer; true when it has passed limit.
inline bool tickUp(float& timer, float dt, float limit) {
    timer += dt;
    return timer > limit;
}

} // namespace kke
