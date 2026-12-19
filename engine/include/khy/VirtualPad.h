#pragma once

// A gamepad that isn't there: a program presses its buttons and moves its sticks. For replays and tests; the engine treats it like
// a real pad (PadAdded arrives, InputModule lists it, bindings read it).

#include "khy/InputDevices.h"
#include "khy/InputKeys.h"

#include <cstdint>
#include <string>

struct SDL_Joystick;

namespace khy {

// A gamepad that is not there: a program presses its buttons and moves its sticks.
class VirtualPad {
public:
    VirtualPad() = default;
    ~VirtualPad();
    VirtualPad(const VirtualPad&) = delete;
    VirtualPad& operator=(const VirtualPad&) = delete;

    // What it pretends to be.
    enum class Kind : uint8_t {
        Gamepad,      // a standard gamepad: pad buttons, two sticks, two triggers, gyro and accelerometer
        FlightStick,  // a joystick with 5 axes, 24 buttons and a hat (two of them make a HOSAS pair)
    };
    // Plugs it in. False (with error() set) if that failed. `steamLike` gives a gamepad a Steam Controller's ids.
    bool attach(const std::string& name = "KHY virtual gamepad", Kind kind = Kind::Gamepad, bool steamLike = false);
    // Unplugs it (the destructor does this too).
    void detach();
    // True while it is plugged in.
    [[nodiscard]] bool attached() const { return m_joystick != nullptr; }

    // Moves a stick or trigger: -1..1 (triggers 0..1).
    void setAxis(PadAxis axis, float value);
    // Presses or releases a button.
    void setButton(PadButton button, bool down);
    // A flight stick's axis or button by number (axis -1..1, the throttle sweeps the whole range), and its hat.
    void setStickAxis(int axis, float value);
    void setStickButton(int button, bool down); // flight stick button `button` down or up
    void setHat(Hat direction); // the stick's hat
    // A gamepad's gyro (rad/s) and accelerometer (m/s^2).
    void setSensors(const float gyro[3], const float accel[3]);
    // Why attach() failed.
    const std::string& error() const { return m_error; }

private:
    SDL_Joystick* m_joystick = nullptr;
    uint32_t m_id = 0;
    std::string m_error;
};

} // namespace khy
