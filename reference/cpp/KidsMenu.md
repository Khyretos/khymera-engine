# khy/KidsMenu.h

The kids' build menu (task 209g, docs/PROCESS.md "The kids' menu"): pick a goal, change a few numbers and names, and the game's process diagram is made. Designed for a gamepad first: six inputs (up, down, left, right, accept, back), no text entry (numbers by stepper, names from a list), every screen short. It only decides what to show and what an input does; a game, the editor or a test draws and feeds it. The diagram it makes is a normal one (ProcessEdit), so a kid can open it in the Game process window and change it.

- `enum class MenuInput : uint8_t`: What a pad (or keys) say to the menu.
- `bool menuInputFromName(const std::string& name, MenuInput& out)`: "up", "down", "left", "right", "accept", "back"
- `struct GoalParam`: A goal a kid can pick: it makes a small diagram from a few choices.
- `struct Goal`: One goal a kid can pick ("Race to the end"): its words and the settings it asks for.
- `const std::vector<Goal>& goals()`: Every goal the menu offers, in the order it shows them.
- `bool makeGoal(const std::string& id, const std::map<std::string, std::string>& names, const std::map<std::string, double>& numbers, ProcessEdit& into, std::string* error = nullptr)`: Makes the preset's diagram into `into` with these values (number params by key; name params by key as text). False with why.
- `struct MenuRow`: One line on the screen.
- `struct MenuView`: What the menu shows now: a title, a hint, the rows and where the pad is.
- `class KidsMenu`: The kids' goal menu: six pad inputs walk it from a goal to a playable game (kidsmenu.* in Lua).
- `void setNames(const std::string& kind, std::vector<std::string> names)`: The names a kid can pick from, for a kind ("zone", "item", "set", "group"): the game's own, in the order to show. Kinds with none offer the preset's default name.
- `void open()`: Starts again from the goals.
- `bool input(MenuInput in)`: One press. True when the screen changed.
- `MenuView view() const`: what to draw now
- `bool done() const`: the kid chose to play the made game
- `ProcessEdit& edit()`: The diagram made (empty game until the kid has made one).
