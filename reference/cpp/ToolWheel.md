# khy/ToolWheel.h

The tool wheel (task 220): hold a button and every tool sits on a ring round the middle of the screen; point at one with the mouse or the right stick and let go to take it. Instead of a menu in a corner that a player can't always reach. khy::DemoControlsModule draws it for every demo's item list; this is the logic, without drawing, so it is tested on its own (tests/test_tool_wheel.cpp).

- `class ToolWheel`: Hold-and-point picking of one item from a ring (see the top of this file).
- `void open(int items, int current)`: Opens it on `items` items with `current` taken now (it stays taken if nothing else is pointed at).
- `bool isOpen() const`: Whether it is open.
- `int point(const glm::vec2& mouseMove, const glm::vec2& stick)`: One frame of pointing: how far the mouse moved (pixels, y down) and where the right stick is (-1..1, y down). The mouse moves a pointer that stops at `reach` from the middle; a stick pushed past its dead zone points itself, and keeps its pick when let go to the middle; the mouse pointer brought back to the middle points at nothing ("never mind"). Returns the item pointed at, -1 none.
- `int close()`: Closes it and says which item to take: the one pointed at, else the one it opened on.
- `int pointed() const`: The item pointed at now, -1 none.
- `int current() const`: The item taken when it opened.
- `int items() const`: How many items it has.
- `glm::vec2 itemOffset(int i, float radius) const`: Where item `i` sits from the middle, `radius` out (y down), for drawing it.
- `static float ringRadius(int count, float slotWidth, float least)`: How far out `count` labels `slotWidth` wide must sit so neighbours do not overlap (with a small gap), never closer than `least`.
- `const glm::vec2& pointer() const`: The mouse pointer's offset from the middle (pixels, y down), for drawing it.
