# khy/modules/DevConsoleModule.h

The developer console over any game (khy/DevConsole.h): ~ (Shift + the key left of 1) opens it, the game hears no keys while it is open, Enter runs the line, Up/Down the lines before, Tab finishes a name, Esc closes it. Application adds it to every developer build (not an exported or shipping game). Built-in commands: help, clear, timescale, fps, flag, god; ScriptModule adds lua, scene, reset_progress and the games' own (console.command).

- `class DevConsoleModule : public Module`: Draws and runs the developer console (Shift+` in developer builds).
- `void setOpen(bool open)`: Opens or closes it (as ~ does).
- `bool open() const`: True while the console is open.
- `const std::string& line() const`: The line being typed (tests, pictures).
- `bool handle(const InputEvent& e)`: A key or typed text as if from the keyboard; true when the console took it (the game does not hear it).
- `static void addBuiltIns(Application* app)`: The built-in commands (help, clear, timescale, fps, flag, god), on `app` (may be null: the ones it needs say so).
- `HitchLog& hitches()`: The hitch log (G355, khy/HitchLog.h): fed every frame from the profiler's module times.
- `std::string hitchesCommand(const std::vector<std::string>& args)`: The hitches command: the last slow frames and what took the time.
- `std::string scenarioCommand(const std::vector<std::string>& args)`: The scenario command: list, or run one (DevConsole::parseScenarioRun) and measure it (Application::startMeasure).
