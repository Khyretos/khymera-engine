# khy/VirtualPad.h

A gamepad that isn't there: a program presses its buttons and moves its sticks. For replays and tests; the engine treats it like a real pad (PadAdded arrives, InputModule lists it, bindings read it).

- `class VirtualPad`: A gamepad that is not there: a program presses its buttons and moves its sticks.
- `enum class Kind : uint8_t`: What it pretends to be.
- `bool attach(const std::string& name = "", Kind kind = Kind::Gamepad, bool steamLike = false)`: Plugs it in. False (with error() set) if that failed. `steamLike` gives a gamepad a Steam Controller's ids.
- `void detach()`: Unplugs it (the destructor does this too).
- `[[nodiscard]] bool attached() const`: True while it is plugged in.
- `void setAxis(PadAxis axis, float value)`: Moves a stick or trigger: -1..1 (triggers 0..1).
- `void setButton(PadButton button, bool down)`: Presses or releases a button.
- `void setStickAxis(int axis, float value)`: A flight stick's axis or button by number (axis -1..1, the throttle sweeps the whole range), and its hat.
- `void setStickButton(int button, bool down)`: flight stick button `button` down or up
- `void setHat(Hat direction)`: the stick's hat
- `void setSensors(const float gyro[3], const float accel[3])`: A gamepad's gyro (rad/s) and accelerometer (m/s^2).
- `const std::string& error() const`: Why attach() failed.
