#pragma once

// Default place and size for a developer (F1) ImGui window, written in
// the 13 px font's pixels like the rest of the engine's panels: scaled
// with the font (a phone's ImGui is 2-3x larger) and kept on the screen,
// so a tall phone screen gets a window as wide as it can take instead of
// a narrow one off its edge. First use only; a window the player moved
// stays where they put it.
//
// Only for files that already use ImGui (DebugUi.h keeps ImGui out of
// everything else).

#include "kke/Gui.h"

#include <algorithm>

namespace kke {

// size.x 0 = ImGui's own width (fits the contents); size.y 0 = fits too.
//
// A small screen (a phone: not two 350 px panels side by side, or under
// 500 px tall) stacks the panels collapsed down the left edge in the
// order they're first drawn, one title bar each, instead of piling them
// on each other; a tap on a title opens it.
inline void placeNextDebugWindow(glm::vec2 pos, glm::vec2 size = glm::vec2(0.0f, 0.0f)) {
    const float s = gui::fontSize() / 13.0f;
    // The work area is the screen's safe area (DebugUi::beginFrame).
    const glm::vec2 origin = gui::mainViewport()->workPos;
    const glm::vec2 view = gui::mainViewport()->workSize;
    const float margin = 8.0f * s;
    glm::vec2 sz(size.x * s, size.y * s);
    sz.x = std::max(1.0f, std::min(sz.x, view.x - 2.0f * margin));
    if (sz.y > 0.0f) sz.y = std::max(1.0f, std::min(sz.y, view.y - 2.0f * margin));
    if (size.x > 0.0f) gui::setNextWindowSize(sz, gui::Cond::FirstUseEver);

    if (view.x < 700.0f * s || view.y < 500.0f * s) {
        static int frame = -1;
        static float nextY = 0.0f;
        if (gui::frameCount() != frame) { frame = gui::frameCount(); nextY = margin; }
        gui::setNextWindowPos(glm::vec2(origin.x + margin, origin.y + nextY), gui::Cond::FirstUseEver);
        gui::setNextWindowCollapsed(true, gui::Cond::FirstUseEver);
        nextY += gui::frameHeight() + 4.0f * s;
        return;
    }
    glm::vec2 p(pos.x * s, pos.y * s);
    const float w = size.x > 0.0f ? sz.x : view.x * 0.5f;
    p.x = std::clamp(p.x, margin, std::max(margin, view.x - w - margin));
    p.y = std::clamp(p.y, margin, std::max(margin, view.y * 0.75f));
    gui::setNextWindowPos(glm::vec2(origin.x + p.x, origin.y + p.y), gui::Cond::FirstUseEver);
}

} // namespace kke
