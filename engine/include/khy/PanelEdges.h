#pragma once

// One look for every panel's scrolled parts (19 Dec, Kees: "Why is the margin of the scroll bar of the project and the
// scene viewer so far to the left? ... the scroll bar should be tied to the corner always ... If you have a divider,
// make it ... get to the end"). Plain numbers, no UI library: gui::beginChild and gui::separator (khy/Gui.h) use them,
// so every panel gets the same edges without code of its own, and tests check the rules.
//
// A scrolled part with no border of its own that reaches the panel's right side (or, filling the rest, its bottom)
// grows over the panel's padding there, so its scroll bar sits on the panel's edge.
// A part with a border (the Assistant's chat, the Output lines) keeps the padding round its border. A divider runs
// from the panel's left edge to its right edge, less a small inset.

#include <algorithm>
#include <cmath>

namespace khy::gui::edges {

// Where the parent panel's room ends, in screen pixels: its work area (inside the padding) and its inner area (inside
// its border and its own scroll bars).
struct Room {
    float workRight = 0.0f, workBottom = 0.0f;
    float innerRight = 0.0f, innerBottom = 0.0f;
    float padX = 0.0f, padY = 0.0f; // the panel's padding (the most a part may grow by)
};

// How far a part ending at (right, bottom) grows to the panel's edges: `fillsHeight` when it was asked for the rest of
// the height (size y 0), `parentScrolls` when the panel itself scrolls up and down (then growing down would scroll it).
struct Grow {
    float right = 0.0f, bottom = 0.0f;
};
// The part's growth: over the padding only, to the right when it ends at the work area's right side, down too when it
// fills the rest of a panel that does not scroll.
inline Grow grow(float right, float bottom, const Room& r, bool fillsHeight, bool parentScrolls) {
    Grow g;
    const float toRight = r.innerRight - r.workRight;
    if (std::abs(right - r.workRight) <= 1.0f && toRight > 0.0f && toRight <= r.padX + 1.0f) g.right = toRight;
    const float toBottom = r.innerBottom - bottom;
    if (fillsHeight && !parentScrolls && bottom >= r.workBottom - 1.0f && toBottom > 0.0f && toBottom <= r.padY + 1.0f) g.bottom = toBottom;
    return g;
}

// A divider's ends: from the panel's left edge to its right edge, each `inset` in (the inner area, less the inset).
struct Span {
    float left = 0.0f, right = 0.0f;
};
// The divider's span for a panel whose inner area runs from innerLeft to innerRight.
inline Span divider(float innerLeft, float innerRight, float inset) {
    const float in = std::max(0.0f, inset);
    return { innerLeft + in, std::max(innerLeft + in, innerRight - in) };
}

} // namespace khy::gui::edges
