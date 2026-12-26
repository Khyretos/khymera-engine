# khy/modules/VirtualInputModule.h

Virtual input for games (task 231): an on-screen keyboard and a switch for the on-screen controller, as one module.

- `class VirtualInputModule : public Module`: The on-screen keyboard and the switch for the on-screen controller (see the top of this file).
- `void showKeyboard(bool on)`: Shows or hides the keyboard along the bottom of the screen.
- `bool keyboardShown() const`: the keyboard is shown
- `void raise()`: Draws the keyboard over the other pages again (a page that opened later covers it).
- `void setKeyboardHeight(float share)`: Its height as a share of the window (default 0.4), kept 0.2 to 0.7.
- `void setAutoShow(bool on)`: Opens the keyboard when a text field takes the keyboard and closes it when it lets go (off by default; for touch games).
- `void showPad(bool on)`: The touch controls on a computer with a keyboard and mouse: forces the touch style (on) or lets it follow the device (off).
- `bool padShown() const`: showPad(true) is in force
- `void useGameSettings(const std::string& gameFolder = {})`: Takes the switches from the game's game.json: "virtualInput": {"keyboard": false, "pad": false, "autoShow": false, "height": 0.4}. `gameFolder` as for currentProjectManifest (KHY_PROJECT_DIR wins). A game with no such block keeps the defaults. Every game that uses the module calls this one line, so the switches are data, not code.
- `bool applySettings(const std::string& json, std::string* why = nullptr)`: The same from the block's JSON text; false (and `why`) when it is not an object. Unknown names are ignored.
- `VirtualKeyboard& keyboard()`: The keyboard itself, for tap(), type() and tests.
- `void setPadTyping(bool on)`: A controller types too (on by default; game.json "virtualInput": {"padTyping": false} turns it off): when a text field takes the keyboard and the player's last press was on a pad, the keyboard opens with a cursor on its keys, and the pads reach no game action until the field lets go (InputModule::setPadsTyping). D-pad or left stick moves the cursor, A (south) presses the key under it, B (east) is Backspace, X (west) a space, Y (north) Shift, Start Enter, Back closes.
- `bool padTyping() const`: True while a pad types on this keyboard.
- `bool padHasKeyboard() const`: Whether the keyboard is open for a pad now (its cursor drawn, the pads its own).
- `bool padButton(PadButton button, bool down)`: One pad button while the pad has the keyboard: true when the keyboard used it. Public so a test can drive it.
- `void padStick(float x, float y, double dt)`: The left stick while the pad has the keyboard: moves the cursor with a key repeat (first after 0.35 s, then every 0.1 s).
- `static std::string markupFor(const VirtualKeyboard& kb, float heightShare)`: The page the keyboard draws (markup for the layer shown); a pure function of the layout, so a test can read it.
- `static float bottomCoveredShare(bool shown, bool drawn, float heightShare)`: G683 (GL tier, 4e75ff296): the share of the window's bottom the build line must stay above. Only a keyboard that is open AND drawn covers it: where the page system is not running (the GL tier, a program without UiModule) the keyboard can be "open" with nothing on screen, and the line then stays at the bottom instead of floating over nothing.
- `static float touchControlsAboveFor(bool shown, bool drawn, float heightShare)`: The same rule for the touch controls (InputModule::setTouchControlsAbove): the height (0..1 of the window) under which a finger is the keyboard's, -1 for none. A keyboard nobody can see takes no fingers (G683/G872, GL tier).
- `static std::string traceText(const std::string& utf8)`: G872 round 2: text the keyboard typed, as the touch trace (KHY_TOUCH_TRACE=1) prints it: in quotes, a control character as its escape (\n, \t, \b, \x1b...), so a log shows exactly what a field got.
