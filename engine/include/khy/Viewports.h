#pragma once

#include <cstdint>
#include <vector>

namespace khy {

// Split screen and picture-in-picture (docs/ACTION_PLAN.md 1.3): where each
// view goes in the window. Pure layout, unit-tested in
// tests/test_viewports.cpp; Application::views() draws them.

// A part of the window, as fractions of its size (0..1, top-left origin).
struct ViewRect {
    float x = 0.0f, y = 0.0f, w = 1.0f, h = 1.0f;
};

// The usual split screen for 1-4 players: 1 = whole window; 2 = side by
// side (or stacked, top and bottom, with sideBySide = false); 3 = two on
// top, one bottom left (the fourth quarter stays empty); 4 = quarters.
// Out-of-range counts are clamped to 1..4.
std::vector<ViewRect> splitScreen(int count, bool sideBySide = true);

// The views of the players on one screen (G517, the shared player's LocalPlayersModule): `in` says which of them play
// now (player 1 first); each one in gets its part of splitScreen(how many are in), in their order, or the whole window
// while `split` is off or only one plays. A player not in gets no part (w = h = 0). Same size as `in`.
std::vector<ViewRect> playerViews(const std::vector<bool>& in, bool split = true, bool sideBySide = true);

// A small view in a corner over the others (a rear-view mirror, a map, a
// security camera): `size` is its width as a fraction of the window's,
// `margin` the gap to the edges (same units); the height keeps the
// window's aspect ratio. corner: 0 = top left, 1 = top right,
// 2 = bottom left, 3 = bottom right.
ViewRect pictureInPicture(int corner, float size = 0.3f, float margin = 0.02f);

// A size in pixels.
struct PixelSize {
    uint32_t width = 0, height = 0;
};
// A rectangle in pixels: top left corner and size.
struct PixelRect {
    int32_t x = 0, y = 0;
    uint32_t width = 0, height = 0;
};

// The rect in pixels of an image `extent` big. Neighbouring views share
// their edge pixel for pixel (both round the same fraction), so there is
// neither a gap nor an overlap between them.
PixelRect viewPixels(const ViewRect& r, PixelSize extent);
// Width over height of the rect in pixels (the view's projection aspect).
float viewAspect(const ViewRect& r, PixelSize extent);

// Several OS windows drawn as one picture (G640, Application::openWindow): the renderer draws every window's views into
// one canvas that holds the windows side by side, then shows each window its own part. Window 0 (the main one) sits at
// the left; each next one starts where the one before it ends; the canvas is as tall as the tallest.
struct WindowCanvas {
    // The whole canvas, in pixels.
    PixelSize size;
    // Each window's part of it, in the order given.
    std::vector<PixelRect> windows;
};
// The canvas for windows of these sizes (pixels). A window of size 0 (minimised) takes no room.
WindowCanvas windowCanvas(const std::vector<PixelSize>& windows);
// A view's rect, given as fractions of its own window, as fractions of the canvas that window sits in.
ViewRect viewInCanvas(const ViewRect& r, const PixelRect& window, PixelSize canvas);

} // namespace khy
