#pragma once
// The tool wheel (task 220): hold a button and every tool sits on a ring round the middle of the screen; point at one
// with the mouse or the right stick and let go to take it. Instead of a menu in a corner that a player can't always
// reach. kke::DemoControlsModule draws it for every demo's item list; this is the logic, without drawing, so it is
// tested on its own (tests/test_tool_wheel.cpp).
//
//   kke::ToolWheel wheel;
//   if (wheelHeld && !wheel.isOpen()) wheel.open(int(tools.size()), tool);
//   if (wheel.isOpen()) wheel.point(mouseMove, rightStick);          // every frame it is open
//   if (!wheelHeld && wheel.isOpen()) tool = wheel.close();          // the one pointed at, or the one it opened on
//
// Item 0 is at the top, then clockwise (kke::RadialMenu). Near the middle nothing is pointed at.
#include "kke/Orders.h"

#include <glm/glm.hpp>

namespace kke {

// Hold-and-point picking of one item from a ring (see the top of this file).
class ToolWheel {
public:
    // Opens it on `items` items with `current` taken now (it stays taken if nothing else is pointed at).
    void open(int items, int current);
    // Whether it is open.
    bool isOpen() const { return m_open; }
    // One frame of pointing: how far the mouse moved (pixels, y down) and where the right stick is (-1..1, y down).
    // The mouse moves a pointer that stops at `reach` from the middle; a stick pushed past its dead zone points
    // itself, and keeps its pick when let go to the middle; the mouse pointer brought back to the middle points at
    // nothing ("never mind"). Returns the item pointed at, -1 none.
    int point(const glm::vec2& mouseMove, const glm::vec2& stick);
    // Closes it and says which item to take: the one pointed at, else the one it opened on.
    int close();
    // The item pointed at now, -1 none.
    int pointed() const { return m_menu.picked(); }
    // The item taken when it opened.
    int current() const { return m_current; }
    // How many items it has.
    int items() const { return m_menu.items(); }
    // Where item `i` sits from the middle, `radius` out (y down), for drawing it.
    glm::vec2 itemOffset(int i, float radius) const { return m_menu.direction(i) * radius; }
    // How far out `count` labels `slotWidth` wide must sit so neighbours do
    // not overlap (with a small gap), never closer than `least`.
    static float ringRadius(int count, float slotWidth, float least);
    // The mouse pointer's offset from the middle (pixels, y down), for drawing it.
    const glm::vec2& pointer() const { return m_pointer; }
    float reach = 160.0f;     // px the mouse pointer goes from the middle at most
    float deadPixels = 30.0f; // px from the middle where the mouse points at nothing
    float deadStick = 0.45f;  // how far the stick must go before it points

private:
    RadialMenu m_menu;
    glm::vec2 m_pointer{ 0.0f };
    int m_current = -1;
    bool m_open = false;
    bool m_byStick = false; // the stick pointed last
};

} // namespace kke
