# khy/modules/InputScreenModule.h

The advanced input screen: a live tester for every connected peripheral (buttons light up, axes move, hats, gyro/accel, touchpads; identical twins numbered and nameable, identify/rumble, swap) and the bindings editor (any number of bindings per action, each with its own trigger: press/hold/tap/double tap/toggle/...; chords; capture by pressing the combination). Add it to a game and the pause menu's Controls page gets an "Advanced" row that opens it (GameShellModule::setAdvancedControls); Back or the pause key returns to the menu. The page is engine/ui/input_screen.rml (G261: it was the RmlUi demo's Input screen).

- `class InputScreenModule : public Module`: The advanced input screen: a live tester for every connected peripheral (buttons light up, axes move, hats, gyro/accel, touchpads; identical twins numbered and nameable, identify/rumble, swap) and the bindings editor (any number of bindings per action, each with its own trigger: press/hold/tap/double tap/toggle/...; chords; capture by pressing the combination). Add it to a game and the pause menu's Controls page gets an "Advanced" row that opens it (GameShellModule::setAdvancedControls); Back or the pause key returns to the menu. The page is engine/ui/input_screen.rml (G261: it was the RmlUi demo's Input screen).
- `void open()`: Shows the screen (the game pauses behind it).
- `void close()`: Hides it, and opens the pause menu again when the game has one.
- `bool isOpen() const`: Whether the screen is showing.
- `bool capturing() const`: Whether it is waiting for a key, button or axis to bind.
- `ui::Page* page() const`: The screen; null when it could not load.
- `struct DeviceView`: A device row of the list.
- `struct Cell`: A button, key or hat shown lit or dark.
- `struct AxisView`: An axis bar.
- `struct BindView`: One binding of an action.
- `struct ActionView`: An action row with its bindings.
