#include "kke/VirtualPad.h"

#include "kke/InputDevices.h"

#include <SDL3/SDL.h>

#include <algorithm>

namespace kke {

VirtualPad::~VirtualPad() { detach(); }

bool VirtualPad::attach(const std::string& name) {
    if (m_joystick) return true;
    SDL_VirtualJoystickDesc d;
    SDL_INIT_INTERFACE(&d);
    d.type = SDL_JOYSTICK_TYPE_GAMEPAD;
    d.name = name.c_str();
    d.naxes = SDL_GAMEPAD_AXIS_COUNT;
    d.nbuttons = SDL_GAMEPAD_BUTTON_COUNT;
    for (int button = 0; button <= SDL_GAMEPAD_BUTTON_DPAD_RIGHT; ++button) d.button_mask |= 1u << button;
    d.axis_mask = (1u << SDL_GAMEPAD_AXIS_COUNT) - 1u;
    InputDevices::finishEarly(); // SDL's joystick subsystem must be up
    m_id = SDL_AttachVirtualJoystick(&d);
    m_joystick = m_id ? SDL_OpenJoystick(m_id) : nullptr;
    if (!m_joystick) {
        m_error = SDL_GetError();
        if (m_id) SDL_DetachVirtualJoystick(m_id);
        m_id = 0;
        return false;
    }
    // Triggers rest at the bottom of the axis (0 would read half pulled).
    SDL_SetJoystickVirtualAxis(m_joystick, SDL_GAMEPAD_AXIS_LEFT_TRIGGER, SDL_JOYSTICK_AXIS_MIN);
    SDL_SetJoystickVirtualAxis(m_joystick, SDL_GAMEPAD_AXIS_RIGHT_TRIGGER, SDL_JOYSTICK_AXIS_MIN);
    return true;
}

void VirtualPad::detach() {
    if (m_joystick) SDL_CloseJoystick(m_joystick);
    if (m_id) SDL_DetachVirtualJoystick(m_id);
    m_joystick = nullptr;
    m_id = 0;
}

void VirtualPad::setAxis(PadAxis axis, float value) {
    if (!m_joystick) return;
    const bool trigger = axis == PadAxis::LeftTrigger || axis == PadAxis::RightTrigger;
    const float v = std::clamp(value, trigger ? 0.0f : -1.0f, 1.0f);
    const Sint16 raw = trigger ? static_cast<Sint16>(SDL_JOYSTICK_AXIS_MIN + v * (32767.0f - SDL_JOYSTICK_AXIS_MIN)) : static_cast<Sint16>(v * 32767.0f);
    SDL_SetJoystickVirtualAxis(m_joystick, static_cast<int>(axis), raw);
}

void VirtualPad::setButton(PadButton button, bool down) {
    if (m_joystick) SDL_SetJoystickVirtualButton(m_joystick, static_cast<int>(button), down);
}

} // namespace kke
