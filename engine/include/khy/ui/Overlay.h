#pragma once

// Drawing on top of everything for one frame, and asking what the tools (the debug and editor panels) are doing with the mouse and
// keyboard. For a pad pointer, a crosshair, a hint next to the player. Call the draw functions while the frame's tool UI is built
// (Module::ui). Points are window points; colours come from khy::ui::rgba (khy/EditorUi.h).

#include <glm/glm.hpp>

#include <cstdint>
#include <string>

namespace khy::ui::overlay {

// The size of the screen, in pixels.
glm::vec2 displaySize();
// Where the mouse is.
glm::vec2 mousePos();
float scale(); // 1 at the default text size: multiply sizes by it so the overlay follows the UI scale

// Draws a circle outline.
void circle(glm::vec2 center, float radius, float thickness, uint32_t colour);
// Draws a filled circle.
void circleFilled(glm::vec2 center, float radius, uint32_t colour);
// Draws a filled rectangle.
void rectFilled(glm::vec2 min, glm::vec2 max, uint32_t colour, float rounding = 0.0f);
// Draws text.
void text(glm::vec2 at, const std::string& s, uint32_t colour);
// How big the text would be.
glm::vec2 textSize(const std::string& s);

// True when the mouse is over a tool window now (even mid-drag).
bool mouseOverToolWindow();
// True when a tool field wants typed text.
bool toolWantsText();

} // namespace khy::ui::overlay
