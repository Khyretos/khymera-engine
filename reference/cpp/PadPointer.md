# khy/PadPointer.h

A pointer a controller's stick moves (task 230: the in-game editors on a pad). The stick pushes it the way it points, slowly near the middle and fast at full tilt, kept on the screen; the module moves the real mouse there (Window::warpMouse) and A presses its button (Window::injectMouseButton), so every page can't tell it from a mouse. Plain logic, unit-tested (tests/test_pad_pointer.cpp).

- `struct PadPointer`: A stick-driven pointer, in window points.
- `static glm::vec2 push(glm::vec2 s, float deadZone)`: How far a stick at `s` pushes, 0..1 each way: nothing inside the dead zone, then the rest squared, so small tilts aim.
- `bool step(float dt, glm::vec2 size)`: Moves it for `dt` seconds on a screen `size` points big; true when it moved.
