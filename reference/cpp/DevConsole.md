# khy/DevConsole.h

The developer console: a line to type commands into, over any game (Kees 6 Dec: "a console window in our game or the engine, to set up scenes from a tutorial, a superpower moment, max level, everything unlocked").

- `class DevConsole`: The developer console's commands, flags and log, without any UI (DevConsoleModule draws it).
- `struct Command`: One console command: its help line, what it runs and who added it.
- `static DevConsole& get()`: The one the game's modules and scripts share.
- `void add(const std::string& name, const std::string& help, Fn fn, const std::string& owner = "")`: Adds (or replaces) a command. `owner` names who added it ("engine", "lua:<script>") for removeOwner.
- `void remove(const std::string& name)`: Takes a command away.
- `void removeOwner(const std::string& owner)`: Removes every command `owner` added (a script reloaded).
- `void removeOwnersStartingWith(const std::string& prefix)`: Removes every command whose owner starts with `prefix` ("lua:": all of the scripts').
- `bool has(const std::string& name) const`: True when a command of that name exists.
- `const std::map<std::string, Command>& commands() const`: Every command by name, for help and completion.
- `std::string run(const std::string& line)`: Runs a typed line: "> line" and what it said go to the log, the line to the history. Returns what it said.
- `const std::string& rest() const`: While a command runs: the line after its name exactly as typed, quotes kept (the lua command runs it as code).
- `static std::vector<std::string> split(const std::string& line)`: The words of a line: split at spaces, "quoted words" kept together.
- `std::vector<std::string> complete(const std::string& prefix) const`: The names starting with the line's first word, in order.
- `std::string completeLine(const std::string& line) const`: Tab: the line with its first word finished as far as every match agrees (a single match gets a space after it).
- `const std::vector<std::string>& history() const`: The lines typed before, newest last; Up/Down walk them (historyStep(-1) is the one before).
- `std::string historyStep(int direction)`: -1: an older line, +1: a newer one; "" past the newest.
- `const std::deque<std::string>& log() const`: The console's lines, oldest first (at most kMaxLog).
- `uint64_t printed() const`: Lines printed since the start (the log keeps the last ones): the difference across a call is what it printed.
- `void print(const std::string& text)`: one or more lines
- `void clear()`: Empties the console's lines.
- `bool flag(const std::string& name) const`: Switches the game asks about (god, infinite lives...): console.flag(name) in Lua.
- `void setFlag(const std::string& name, bool on)`: Sets a named on/off flag (the "flag" command).
- `const std::map<std::string, bool>& flags() const`: Every flag by name.
- `void setFlagListener(std::function<void(const std::string&, bool)> listener)`: Told when a flag changes (the scripts get the ConsoleFlag hook).
- `struct Scenario`: ---- scenarios (the "scenario" command, DevConsoleModule): a named test situation a game sets up, measured for some seconds after (frame, physics and GPU ms to a report file). console.scenario(name, help, fn) in Lua. `start` gets the words after "scenario run <name>" and sets the situation up; what it returns is shown.
- `void addScenario(const std::string& name, const std::string& help, Fn start, const std::string& owner = "")`: Adds (or replaces) a scenario; removeOwner / removeOwnersStartingWith take a script's scenarios too.
- `const std::map<std::string, Scenario>& scenarios() const`: Every scenario by name.
- `struct ScenarioRun`: What "scenario run <name> [seconds] [capped] [words...]" asks for: the first number is the measured seconds (default 10, 1..600), "capped" keeps the frame cap and vsync (default: uncapped, what the machine can do), the other words go to the scenario. KHY_SCENARIO's "<name>[:seconds]" reads the same way.
- `static ScenarioRun parseScenarioRun(const std::vector<std::string>& args)`: The words after "run"; an empty name when there is none.
- `bool open() const`: True while the console is open (the game hears no keys).
- `void setOpen(bool open)`: Opens or closes the console.
