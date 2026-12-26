# khy/ui/FormPanel.h

A Build mode panel (Assets, Sandbox) in RmlUi, written like an ImGui window: every frame the sandbox says which rows it holds, between begin() and end(), and a row returns true in the frame the player changed or pressed it. Making things in the game is RmlUi; ImGui is kept for the developer panels behind F1 (docs/DEMO_PANEL.md).

- `class FormPanel`: Everything is a click: the gamepad's cursor is the mouse (A clicks and holds), so a pad, a finger and a mouse use the panel the same way. Holding - or + keeps stepping; a bar can be dragged; the right stick scrolls the panel under the cursor (scroll()).
- `enum class Tone : uint8_t`: How a text line is coloured: normal, muted, good (green) or a warning.
- `void attach(khy::UiModule& ui)`: Shows it with this UI; before the UI runs nothing is shown.
- `void detach()`: Closes the page; before the UI shuts down.
- `void setVisible(bool visible)`: Shows or hides the panel.
- `bool visible() const`: True when the panel is shown.
- `void begin(double now, glm::vec2 mouse, bool mouseDown)`: now: seconds (for + and - repeating); mouse: window points and the left button, the gamepad's cursor included.
- `void end()`: After the frame's rows: the panel's page is rebuilt when the rows changed, else only their values refreshed.
- `bool section(const std::string& title, bool openByDefault = true)`: A title that folds what follows: returns whether it is open.
- `void text(const std::string& text, Tone tone = Tone::Normal)`: A line of text in the panel.
- `bool button(const std::string& label, bool enabled = true)`: Buttons that follow each other sit side by side.
- `bool key(const std::string& label)`: A small square button, for an on-screen keyboard's keys; newline() starts the next row.
- `void newline()`: the next keys start a new row
- `bool toggle(const std::string& label, bool& value)`: An on/off box; true on the frame it changed.
- `bool choice(const std::string& label, int& index, const std::vector<std::string>& options)`: < value >: the arrows step, a click on the value steps forward.
- `bool slider(const std::string& label, float& value, float min, float max, const std::string& format, float step = 0.0f, bool* started = nullptr)`: format: printf for the value ("%.0f deg"); step 0 = 1/50 of the range. started: set in the frame an edit begins (a press, not a repeat or a drag), for one undo step per edit.
- `bool slider(const std::string& label, int& value, int min, int max)`: A whole-number slider from min to max; true on the frame it changed.
- `bool number(const std::string& label, float& value, float step, const std::string& format, bool* started = nullptr)`: - value +, no ends (a position).
- `bool colour(const std::string& label, glm::vec3& value)`: A swatch and three bars (red, green, blue), 0..1.
- `bool textField(const std::string& label, std::string& value)`: A one-line text box; true on the frame its text changed.
- `bool tile(const std::string& label, const std::string& image, const std::string& word, bool on)`: A picture with its name under it; tiles that follow each other flow in rows. image: a PNG on disk, or empty for `word` instead.
- `bool contains(glm::vec2 point) const`: Whether a point (window points, like SDL's mouse) is on the panel.
- `void scroll(float points)`: Scrolls the panel by `points` (the right stick over it).
- `bool typing() const`: A text field has the keyboard: the sandbox's shortcuts wait.
- `void blur()`: Takes the keyboard back from a text field (Enter, Esc).
