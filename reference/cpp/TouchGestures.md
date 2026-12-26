# khy/TouchGestures.h

Two-finger gestures from raw touches (SDL_EVENT_FINGER_*): drag, pinch and twist, accumulated between take() calls. One finger is not a gesture here: SDL turns it into the mouse (touch-to-mouse emulation), which is how ImGui and click/drag code already see it. Pure logic, tested in tests/test_touch_gestures.cpp; OrbitCameraModule uses it (two fingers turn the view, pinch zooms) and games can too.

- `class TouchGestures`: Positions are in pixels (or anything with the same scale on both axes, so pinch and twist aren't skewed by the screen's aspect).
- `void fingerDown(uint64_t id, const glm::vec2& pos)`: A finger landed (a repeated down just moves it); a second one starts multi-touch.
- `void fingerMove(uint64_t id, const glm::vec2& pos)`: A finger moved: adds to this frame's pan, pinch and twist when it is one of the first two.
- `void fingerUp(uint64_t id)`: A finger lifted; multi-touch ends when none are left.
- `void clear()`: e.g. the window lost focus
- `int fingers() const`: How many fingers are down.
- `bool multiTouch() const`: True from the moment a second finger lands until every finger is up: what one finger started (a drag, a placement) should be dropped.
- `struct Frame`: What the fingers did this frame: the pan of their midpoint, the pinch and the twist.
- `Frame take()`: What happened since the last take(); resets it.
- `struct TouchGesture`: Taps, holds and swipes (ENG-F47): what a finger does over time, from the same raw touches (positions in pixels, times in seconds), for actions bound to a gesture (InputModule::bindGesture, Lua input.gesture). Pure logic, tested in tests/test_touch_gestures.cpp. tap         down and up within tapTime, moved less than slop double_tap  a second tap within doubleTapTime, near the first (the first still reports tap: a game binding both acts twice) long_press  held still for longPressTime (once, while still down) swipe_up/down/left/right  up within swipeTime after moving at least swipeDistance, mostly along one axis two_finger_tap  two fingers down and up together, neither moving A finger that becomes part of a two-finger gesture (pinch, twist) makes none of the one-finger ones.
- `enum class Kind : uint8_t`: What the finger did (see the list above).
- `static const char* name(Kind kind)`: "tap", "swipe_up", ...
- `[[nodiscard]] static bool fromName(const std::string& name, Kind& kind)`: The kind with this name ("hold" too, for long_press); false when unknown.
- `class GestureRecognizer`: Turns touches into taps, double taps and holds.
- `struct Settings`: The times and distances that count as a tap, double tap or hold.
- `void fingerDown(uint64_t id, const glm::vec2& pos, double t)`: A finger touched at a place and time.
- `void fingerMove(uint64_t id, const glm::vec2& pos, double t)`: A finger moved.
- `void fingerUp(uint64_t id, double t)`: A finger lifted.
- `void update(double t)`: long presses fire here
- `void clear()`: Forgets every finger and anything not yet taken.
- `std::vector<TouchGesture> take()`: What was recognised since the last take(), in order.
