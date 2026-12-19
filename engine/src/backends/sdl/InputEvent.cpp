#include "khy/InputEvent.h"
#include "SdlMouseIds.h"

#include <SDL3/SDL.h>

namespace khy {

static uint16_t modsOf(SDL_Keymod m) {
    uint16_t r = 0;
    if (m & SDL_KMOD_SHIFT) r |= static_cast<uint16_t>(Mod::Shift);
    if (m & SDL_KMOD_CTRL) r |= static_cast<uint16_t>(Mod::Ctrl);
    if (m & SDL_KMOD_ALT) r |= static_cast<uint16_t>(Mod::Alt);
    if (m & SDL_KMOD_GUI) r |= static_cast<uint16_t>(Mod::Super);
    if (m & SDL_KMOD_CAPS) r |= static_cast<uint16_t>(Mod::CapsLock);
    if (m & SDL_KMOD_NUM) r |= static_cast<uint16_t>(Mod::NumLock);
    return r;
}

bool toInputEvent(const SDL_Event& e, InputEvent& o) {
    o = InputEvent{};
    o.timestampNs = e.common.timestamp;
    switch (e.type) {
    case SDL_EVENT_QUIT: o.type = EventType::Quit; return true;
    case SDL_EVENT_KEY_DOWN:
    case SDL_EVENT_KEY_UP:
        o.type = e.type == SDL_EVENT_KEY_DOWN ? EventType::KeyDown : EventType::KeyUp;
        o.key = static_cast<Key>(e.key.scancode);
        o.repeat = e.key.repeat;
        o.mods = modsOf(e.key.mod);
        o.device = e.key.which;
        return true;
    case SDL_EVENT_TEXT_INPUT:
        o.type = EventType::TextInput;
        o.text = e.text.text ? e.text.text : "";
        return true;
    case SDL_EVENT_MOUSE_MOTION:
        o.type = EventType::MouseMove;
        o.x = e.motion.x; o.y = e.motion.y; o.dx = e.motion.xrel; o.dy = e.motion.yrel;
        o.fromTouch = e.motion.which == kTouchMouseId || e.motion.which == kPenMouseId;
        o.mods = modsOf(SDL_GetModState());
        return true;
    case SDL_EVENT_MOUSE_BUTTON_DOWN:
    case SDL_EVENT_MOUSE_BUTTON_UP:
        o.type = e.type == SDL_EVENT_MOUSE_BUTTON_DOWN ? EventType::MouseDown : EventType::MouseUp;
        o.button = static_cast<MouseButton>(e.button.button);
        o.clicks = e.button.clicks;
        o.x = e.button.x; o.y = e.button.y;
        o.device = e.button.which;
        o.fromTouch = e.button.which == kTouchMouseId || e.button.which == kPenMouseId;
        o.mods = modsOf(SDL_GetModState());
        return true;
    case SDL_EVENT_MOUSE_WHEEL:
        o.type = EventType::MouseWheel;
        o.dx = e.wheel.x; o.dy = e.wheel.y;
        o.x = e.wheel.mouse_x; o.y = e.wheel.mouse_y;
        return true;
    case SDL_EVENT_GAMEPAD_BUTTON_DOWN:
    case SDL_EVENT_GAMEPAD_BUTTON_UP:
        o.type = e.type == SDL_EVENT_GAMEPAD_BUTTON_DOWN ? EventType::PadButtonDown : EventType::PadButtonUp;
        o.padButton = static_cast<PadButton>(e.gbutton.button);
        o.device = e.gbutton.which;
        return true;
    case SDL_EVENT_GAMEPAD_AXIS_MOTION:
        o.type = EventType::PadAxisMove;
        o.padAxis = static_cast<PadAxis>(e.gaxis.axis);
        o.value = static_cast<float>(e.gaxis.value) / (e.gaxis.value >= 0 ? 32767.0f : 32768.0f);
        o.device = e.gaxis.which;
        return true;
    case SDL_EVENT_GAMEPAD_ADDED: o.type = EventType::PadAdded; o.device = e.gdevice.which; return true;
    case SDL_EVENT_GAMEPAD_REMOVED: o.type = EventType::PadRemoved; o.device = e.gdevice.which; return true;
    case SDL_EVENT_JOYSTICK_BUTTON_DOWN:
    case SDL_EVENT_JOYSTICK_BUTTON_UP:
        o.type = e.type == SDL_EVENT_JOYSTICK_BUTTON_DOWN ? EventType::JoystickButtonDown : EventType::JoystickButtonUp;
        o.joyButton = e.jbutton.button;
        o.device = e.jbutton.which;
        return true;
    case SDL_EVENT_FINGER_DOWN:
    case SDL_EVENT_FINGER_UP:
    case SDL_EVENT_FINGER_CANCELED: // a cancelled touch ends it, like lifting the finger
    case SDL_EVENT_FINGER_MOTION:
        o.type = e.type == SDL_EVENT_FINGER_DOWN ? EventType::TouchDown
                 : e.type == SDL_EVENT_FINGER_MOTION ? EventType::TouchMove : EventType::TouchUp;
        o.finger = e.tfinger.fingerID;
        o.device = static_cast<uint32_t>(e.tfinger.touchID);
        o.x = e.tfinger.x; o.y = e.tfinger.y; o.dx = e.tfinger.dx; o.dy = e.tfinger.dy;
        o.pressure = e.tfinger.pressure;
        return true;
    case SDL_EVENT_WINDOW_PIXEL_SIZE_CHANGED:
        o.type = EventType::WindowResized;
        o.x = static_cast<float>(e.window.data1); o.y = static_cast<float>(e.window.data2);
        return true;
    case SDL_EVENT_WINDOW_MOVED: o.type = EventType::WindowMoved; return true;
    case SDL_EVENT_WINDOW_CLOSE_REQUESTED: o.type = EventType::WindowClosed; return true; // Application keeps an extra window's only
    case SDL_EVENT_TEXT_EDITING:
        o.type = EventType::TextEditing;
        o.text = e.edit.text ? e.edit.text : "";
        o.editStart = e.edit.start;
        o.editLength = e.edit.length;
        return true;
    case SDL_EVENT_WINDOW_FOCUS_GAINED: o.type = EventType::WindowFocusGained; return true;
    case SDL_EVENT_WINDOW_FOCUS_LOST: o.type = EventType::WindowFocusLost; return true;
    case SDL_EVENT_DROP_FILE:
        if (!e.drop.data) return false;
        o.type = EventType::FileDropped;
        o.text = e.drop.data;
        o.x = e.drop.x; // where it was let go, in the window (the editor places a model dropped on the scene there)
        o.y = e.drop.y;
        return true;
    default: return false;
    }
}

} // namespace khy
