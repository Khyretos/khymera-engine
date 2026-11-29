#include "khy/VirtualPad.h"
#include "khy/InputKeys.h"

#include "khy/InputDevices.h"
#include "khy/Log.h"

#include <SDL3/SDL.h>

#include <algorithm>

namespace khy {

VirtualPad::~VirtualPad() { detach(); }

bool VirtualPad::attach(const std::string& name, Kind kind, bool steamLike) {
    if (m_joystick) return true;
    SDL_VirtualJoystickDesc d;
    SDL_INIT_INTERFACE(&d);
    SDL_VirtualJoystickSensorDesc sensors[2] = { { SDL_SENSOR_GYRO, 100.0f }, { SDL_SENSOR_ACCEL, 100.0f } };
    d.name = name.c_str();
    if (kind == Kind::Gamepad) {
        d.type = SDL_JOYSTICK_TYPE_GAMEPAD;
        d.naxes = SDL_GAMEPAD_AXIS_COUNT;
        d.nbuttons = SDL_GAMEPAD_BUTTON_COUNT;
        for (int button = 0; button <= SDL_GAMEPAD_BUTTON_LEFT_PADDLE2; ++button) d.button_mask |= 1u << button;
        d.axis_mask = (1u << SDL_GAMEPAD_AXIS_COUNT) - 1u;
        if (steamLike) {
            d.vendor_id = 0x28de; // Valve-style ids so it reads like a Steam Controller
            d.product_id = 0x1302;
        }
        d.nsensors = 2;
        d.sensors = sensors;
        // Haptics reach it: each change is logged, so headless checks can see what a pad would feel.
        d.Rumble = [](void*, Uint16 low, Uint16 high) {
            log::get("Input")->info("virtual gamepad rumble: low {:.2f} high {:.2f}", static_cast<float>(low) / 65535.0f, static_cast<float>(high) / 65535.0f);
            return true;
        };
        d.RumbleTriggers = [](void*, Uint16 left, Uint16 right) {
            if (left || right) log::get("Input")->info("virtual gamepad triggers: left {:.2f} right {:.2f}", static_cast<float>(left) / 65535.0f, static_cast<float>(right) / 65535.0f);
            return true;
        };
    } else {
        d.type = SDL_JOYSTICK_TYPE_FLIGHT_STICK;
        d.vendor_id = 0x231d;
        d.product_id = 0x7777;
        d.naxes = 5;
        d.nbuttons = 24;
        d.nhats = 1;
    }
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
    if (kind == Kind::Gamepad) {
        SDL_SetJoystickVirtualAxis(m_joystick, SDL_GAMEPAD_AXIS_LEFT_TRIGGER, SDL_JOYSTICK_AXIS_MIN);
        SDL_SetJoystickVirtualAxis(m_joystick, SDL_GAMEPAD_AXIS_RIGHT_TRIGGER, SDL_JOYSTICK_AXIS_MIN);
    }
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

void VirtualPad::setStickAxis(int axis, float value) {
    if (m_joystick) SDL_SetJoystickVirtualAxis(m_joystick, axis, static_cast<Sint16>(std::clamp(value, -1.0f, 1.0f) * 32767.0f));
}

void VirtualPad::setStickButton(int button, bool down) {
    if (m_joystick) SDL_SetJoystickVirtualButton(m_joystick, button, down);
}

void VirtualPad::setHat(Hat direction) {
    if (!m_joystick) return;
    const Uint8 hats[] = { SDL_HAT_UP, SDL_HAT_RIGHT, SDL_HAT_DOWN, SDL_HAT_LEFT };
    SDL_SetJoystickVirtualHat(m_joystick, 0, hats[static_cast<int>(direction)]);
}

void VirtualPad::setSensors(const float gyro[3], const float accel[3]) {
    if (!m_joystick) return;
    const Uint64 ns = SDL_GetTicksNS(); // determinism: ok (the sensor event's own time stamp, as a real pad gives it; no game state reads it)
    SDL_SendJoystickVirtualSensorData(m_joystick, SDL_SENSOR_GYRO, ns, gyro, 3);
    SDL_SendJoystickVirtualSensorData(m_joystick, SDL_SENSOR_ACCEL, ns, accel, 3);
}

} // namespace khy
