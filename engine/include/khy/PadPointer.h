#pragma once
// A pointer a controller's stick moves (task 230: the in-game editors on a pad). The stick pushes it the way it points,
// slowly near the middle and fast at full tilt, kept on the screen; the module moves the real mouse there
// (Window::warpMouse) and A presses its button (Window::injectMouseButton), so every page can't tell it from a mouse.
// Plain logic, unit-tested (tests/test_pad_pointer.cpp).
#include <glm/glm.hpp>

#include <algorithm>
#include <cmath>

namespace khy {

// A stick-driven pointer, in window points.
struct PadPointer {
    glm::vec2 at{ -1.0f };    // where it is; x < 0: not placed yet (the first move starts it in the middle)
    glm::vec2 stick{ 0.0f };  // the stick now, -1..1 each way (down is +y, as the window's)
    float speed = 900.0f;     // points a second at full tilt
    float deadZone = 0.18f;   // a stick resting a little off its middle does not move it

    // How far a stick at `s` pushes, 0..1 each way: nothing inside the dead zone, then the rest squared, so small tilts aim.
    static glm::vec2 push(glm::vec2 s, float deadZone) {
        const float len = glm::length(s);
        if (len <= deadZone || deadZone >= 1.0f) return glm::vec2(0.0f);
        const float k = std::min((len - deadZone) / (1.0f - deadZone), 1.0f);
        return s / len * (k * k);
    }

    // Moves it for `dt` seconds on a screen `size` points big; true when it moved.
    bool step(float dt, glm::vec2 size) {
        const glm::vec2 p = push(stick, deadZone);
        if (at.x < 0.0f) {
            if (p == glm::vec2(0.0f)) return false;
            at = size * 0.5f;
        }
        if (p == glm::vec2(0.0f)) return false;
        const glm::vec2 before = at;
        at = glm::clamp(at + p * (speed * dt), glm::vec2(0.0f), glm::max(size - 1.0f, glm::vec2(0.0f)));
        return at != before;
    }
};

} // namespace khy
