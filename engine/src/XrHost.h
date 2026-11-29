#pragma once

// The render backend's side of a headset (implemented in engine/src/backends/render/vulkan/XrHost.cpp): XrModule asks it
// to bind the headset to the GPU and to copy each frame into the eyes, without naming the graphics API.

#include <functional>
#include <string>

namespace khy {

class Application;
class XrSession;

namespace xrhost {

// Binds the headset to the renderer's device, lets the headset pace the frames (no vsync), draws the scene at both eyes'
// size side by side, and after each frame copies the left and right halves into the eyes (and the overlay, menus and HUDs,
// onto the panel) while `drawing()` says so. False, with `error`, when the headset can't bind.
bool attach(Application& app, XrSession& session, std::function<bool()> drawing, std::string* error);
// Undoes attach: no copies, the window's size and vsync again.
void detach(Application& app);

} // namespace xrhost
} // namespace khy
