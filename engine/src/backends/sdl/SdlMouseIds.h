#pragma once

// The mouse ids SDL gives to mouse events it makes from a finger or a pen,
// as typed constants. SDL_TOUCH_MOUSEID and SDL_PEN_MOUSEID are C macros
// with a C cast in them, ((SDL_MouseID)-1) and ((SDL_MouseID)-2)
// (SDL_touch.h, SDL_pen.h), which -Wold-style-cast rightly reports in C++.

#include <SDL3/SDL_mouse.h>

namespace khy {

// A mouse event SDL made from a touch (SDL_TOUCH_MOUSEID).
inline constexpr SDL_MouseID kTouchMouseId = ~SDL_MouseID{ 0 };
// A mouse event SDL made from a pen (SDL_PEN_MOUSEID).
inline constexpr SDL_MouseID kPenMouseId = ~SDL_MouseID{ 1 };

} // namespace khy
