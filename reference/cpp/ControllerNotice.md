# khy/ControllerNotice.h

The "controller connected" card (Kees 2026-12-21): when a controller comes in (or goes) while a game runs, a lower third in the bottom right corner says what it is: a title for its kind ("PlayStation controller", "Racing wheel"), the name the system gives it, its number and USB ids in smaller letters, and a picture of that kind of controller. Every kind is welcome: pads, flight sticks, wheels, arcade sticks; nothing here decides what may play. Pure logic (no SDL, no UI), unit-tested in tests/test_controller_notice.cpp; GameShellModule shows the cards (docs/INPUT.md "Controller connected card"), a game may restyle or switch it off (settings: controls.controllerNotice).

- `struct ControllerCard`: What one card says.
- `std::string controllerFamily(const InputDevices::Device& d)`: The family of a controller (see ControllerCard::family).
- `ControllerCard controllerCard(const InputDevices::Device& d, int number)`: The card for device `d`, the `number`th connected controller (from 1).
- `std::string defaultControllerIcon(const std::string& family)`: The default picture for a family (Kenney's CC0 Input Prompts: assets/prompts/kenney/devices, a path from the runtime folder); "" when the pack has none (a wheel, a guitar: the card draws a plain shape).
- `std::string controllerIcon(const InputDevices::Device& d, const std::string& family)`: The picture for device `d` of `family`: its model's own where SDL tells the model (PS4, Xbox 360, Joy-Cons, the 2015 Steam Controller), else the family's.
- `class ControllerNotice`: Turns the list of connected controllers into cards, one at a time in the order they came.
- `struct Options`: When a card shows, and for how long.
- `void update(const std::vector<InputDevices::Device>& devices, double now)`: Once a frame: the controllers (gamepads and joysticks) that came or went since the last call become cards. The first call only notes what is there (unless options.atStart).
- `const ControllerCard* current(double now, float* shown = nullptr) const`: The card on screen at `now`, or nullptr; `shown` 0..1..0 over its time (for the slide).
- `size_t waiting() const`: Cards still to show after the current one.
- `void reset()`: Forgets what was seen (a game that turns the cards back on does not get one for every controller).
