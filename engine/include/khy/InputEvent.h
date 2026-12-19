#pragma once

// What a game hears from the player: one small struct, no library types (task 158-21).
// A module overrides Module::onInput(const InputEvent&) and switches on `type`. Names follow SDL's, minus the prefix,
// so what you know from SDL carries over. Keys, pad buttons and so on are the enums of khy/InputKeys.h.

#include "khy/InputKeys.h"

#include <cstdint>
#include <string>

union SDL_Event; // the engine's own side only: a game never sees it

namespace khy {

// The kinds of input event: quit, key, text, mouse, pad, touch and so on.
enum class EventType : uint8_t {
    None,
    Quit,
    KeyDown,
    KeyUp,
    TextInput,
    MouseMove,
    MouseDown,
    MouseUp,
    MouseWheel,
    PadButtonDown,
    PadButtonUp,
    PadAxisMove,
    PadAdded,
    PadRemoved,
    TouchDown,
    TouchUp,
    TouchMove,
    WindowResized,
    WindowFocusGained,
    WindowFocusLost,
    JoystickButtonDown, // a joystick that is not a gamepad (a flight stick): `joyButton`, `device`
    JoystickButtonUp,
    FileDropped,   // a file dragged onto the window: its path is in `text`
    TextEditing,   // a word being composed (Japanese, Chinese ...): `text` so far, the cursor at `editStart`, `editLength` selected
    WindowMoved,   // the window moved (to another screen, too)
    WindowClosed,  // one of the extra windows (Application::openWindow) was closed by the player: its id is in `window`
};

// Held modifier keys, as bit flags: `if (e.mods & Mod::Ctrl)`.
enum class Mod : uint16_t {
    None = 0,
    Shift = 1,
    Ctrl = 2,
    Alt = 4,
    Super = 8,
    CapsLock = 16, // caps lock is on
    NumLock = 32,  // num lock is on
};
constexpr uint16_t operator&(uint16_t a, Mod b) { return a & static_cast<uint16_t>(b); }
constexpr uint16_t operator|(Mod a, Mod b) { return static_cast<uint16_t>(a) | static_cast<uint16_t>(b); }
// The modifier keys held down (Shift, Ctrl, Alt, Super), without Caps Lock and Num Lock: those are states that stay on,
// so "no modifier held" must not count them (Kees 2026-11-29: W and E did nothing in the editor with Num Lock on).
constexpr uint16_t heldMods(uint16_t mods) {
    return static_cast<uint16_t>(mods & (static_cast<uint16_t>(Mod::Shift) | static_cast<uint16_t>(Mod::Ctrl) | static_cast<uint16_t>(Mod::Alt) |
                                         static_cast<uint16_t>(Mod::Super)));
}

// One input event: its type, modifiers and values.
struct InputEvent {
    EventType type = EventType::None;
    uint16_t mods = 0;       // Mod flags held when it happened (keys and mouse buttons)
    uint64_t timestampNs = 0; // when the system saw it (nanoseconds, a steady clock), not the frame's time
    uint32_t device = 0;     // which pad, or which touch device
    // Which window it happened in: 0 the main one, else the id Application::openWindow gave (G640). Keys, mouse,
    // touch, text and the window's own events say it; pads belong to no window and say 0.
    int window = 0;
    bool fromTouch = false;  // a mouse event the system made from a finger (or a pen): a tap, not a real mouse
    // Key
    Key key = Key::Unknown;
    bool repeat = false;     // KeyDown from holding the key, not a new press
    // Mouse and touch (window points; Move gives the change in dx, dy, Wheel the scroll in dx, dy)
    MouseButton button = MouseButton::Left;
    int clicks = 0;          // 1 single, 2 double ...
    float x = 0.0f, y = 0.0f;
    float dx = 0.0f, dy = 0.0f;
    uint64_t finger = 0;     // which finger, for Touch*
    float pressure = 0.0f;
    // Pad
    PadButton padButton = PadButton::Invalid;
    int joyButton = 0;       // JoystickButton*: the button's number on that joystick
    PadAxis padAxis = PadAxis::LeftX;
    float value = 0.0f;      // PadAxisMove: -1 to 1 (triggers 0 to 1)
    // TextInput: the typed text. FileDropped: the file's path. TextEditing: the composition so far.
    std::string text;
    int editStart = 0, editLength = 0; // TextEditing: the cursor and the selected part, in characters
    // WindowResized: the new size in pixels in x, y
};

// Engine side: false when the event is one a game doesn't get (a mouse hover over another window ...).
bool toInputEvent(const SDL_Event& source, InputEvent& out);

} // namespace khy
