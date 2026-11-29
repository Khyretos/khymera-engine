#pragma once

// The window system's raw events, as far as the engine's own loop needs to look at them (engine-internal: a game uses
// khy::InputEvent). Implemented by the window backend (engine/src/backends/sdl/RawEvent.cpp), so Application never names
// the library.

#include <cstdint>
#include <string>
#include <vector>

union SDL_Event; // the engine's own side only: a game never sees it

namespace khy {

/// Follows a press that began during the intro or the load screen (a tap that skipped the intro): its motion and release
/// must not reach the game as the end of a press it never saw begin (task 218-7: it left the menu stuck).
class PressTracker {
public:
    /// Remembers the event if it starts a press (a finger, a mouse button, a key that is not a repeat).
    void note(const SDL_Event& e);
    /// True for the rest of a remembered press: drop the event. The release ends the bookkeeping.
    bool leftover(const SDL_Event& e);
    /// True for the event that begins a press (key down without repeat, mouse button down, finger down).
    [[nodiscard]] static bool beginsPress(const SDL_Event& e);

private:
    std::vector<uint64_t> m_fingers;
    bool m_mouse = false;
    std::vector<uint32_t> m_keys; // the library's key codes
};

/// A short name for an event type, for the benchmark's hitch causes: its family and number ("joystick event 0x602").
std::string rawEventKind(uint32_t type);

/// The benchmark's note for a window event (focus lost, minimised, resized), or an empty string for any other event.
std::string rawEventBenchNote(const SDL_Event& e);

} // namespace khy
