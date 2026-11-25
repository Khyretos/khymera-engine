#include "kke/ToolWheel.h"

#include <algorithm>
#include <cmath>

namespace kke {

void ToolWheel::open(int items, int current) {
    m_menu.setItems(std::max(items, 1));
    m_menu.reset();
    m_pointer = glm::vec2(0.0f);
    m_current = std::clamp(current, 0, std::max(items, 1) - 1);
    m_byStick = false;
    m_open = true;
}

int ToolWheel::point(const glm::vec2& mouseMove, const glm::vec2& stick) {
    if (!m_open) return -1;
    if (glm::length(stick) >= deadStick) {
        m_byStick = true;
        return m_menu.updateStick(stick, deadStick);
    }
    // A flicked stick let go to the middle keeps its pick (RadialMenu::updateStick), until the mouse moves.
    if (m_byStick && mouseMove == glm::vec2(0.0f)) return m_menu.picked();
    m_byStick = false;
    m_pointer += mouseMove;
    const float len = glm::length(m_pointer);
    if (len > reach) m_pointer *= reach / len;
    // The pointer brought back to the middle is "never mind": letting go keeps the tool it opened on.
    return m_menu.updatePointer(m_pointer, deadPixels);
}

int ToolWheel::close() {
    if (!m_open) return m_current;
    m_open = false;
    const int picked = m_menu.picked();
    return picked >= 0 ? picked : m_current;
}

float ToolWheel::ringRadius(int count, float slotWidth, float least) {
    // Neighbours are 2 r sin(pi / n) apart (the chord); with labels side by
    // side at the bottom and top that must be wider than one label.
    if (count < 2) return least;
    const float half = std::sin(3.14159265f / static_cast<float>(count));
    return std::max(least, (slotWidth + 12.0f) / (2.0f * half));
}

} // namespace kke
