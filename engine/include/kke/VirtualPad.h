#pragma once

// A gamepad that isn't there: a program presses its buttons and moves its sticks. For replays and tests; the engine treats it like
// a real pad (PadAdded arrives, InputModule lists it, bindings read it).

#include "kke/InputKeys.h"

#include <cstdint>
#include <string>

struct SDL_Joystick;

namespace kke {

// A gamepad that is not there: a program presses its buttons and moves its sticks.
class VirtualPad {
public:
    VirtualPad() = default;
    ~VirtualPad();
    VirtualPad(const VirtualPad&) = delete;
    VirtualPad& operator=(const VirtualPad&) = delete;

    // Plugs it in. False (with error() set) if that failed.
    bool attach(const std::string& name = "KKE virtual gamepad");
    // Unplugs it (the destructor does this too).
    void detach();
    // True while it is plugged in.
    bool attached() const { return m_joystick != nullptr; }

    // Moves a stick or trigger: -1..1 (triggers 0..1).
    void setAxis(PadAxis axis, float value);
    // Presses or releases a button.
    void setButton(PadButton button, bool down);
    // Why attach() failed.
    const std::string& error() const { return m_error; }

private:
    SDL_Joystick* m_joystick = nullptr;
    uint32_t m_id = 0;
    std::string m_error;
};

} // namespace kke
