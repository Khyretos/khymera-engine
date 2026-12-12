#pragma once

// The developer console: a line to type commands into, over any game (Kees 6 Dec: "a console window in our game or
// the engine, to set up scenes from a tutorial, a superpower moment, max level, everything unlocked").
//
// ~ (Shift + the key left of 1) opens and closes it in developer builds; an exported or shipping game has none
// (khy/DevTools.h). Up and Down walk the lines typed before, Tab finishes a command's name, Esc closes it. While it
// is open the game hears no keys.
//
// Built in: help, clear, timescale, fps, flag, god, lua, scene, reset_progress (khy::DevConsoleModule and
// ScriptModule add them). A game adds its own from Lua:
//
//   console.command("max_level", "Every level and tool unlocked", function(args) progress.level = 50 return "level 50" end)
//   console.command("lives", "Set the lives: lives 99", function(args) lives = tonumber(args[1]) or 99 end)
//   if console.flag("god") then health = max_health end   -- god (or flag god) switches it
//
// A command's function gets the words after its name (as text) and may return text to show. A script that is
// reloaded or removed takes its commands with it.

#include <cstddef>
#include <deque>
#include <functional>
#include <map>
#include <cstdint>
#include <string>
#include <utility>
#include <vector>

namespace khy {

// The developer console's commands, flags and log, without any UI (DevConsoleModule draws it).
class DevConsole {
public:
    // The words after the command's name -> what to show ("" for nothing).
    using Fn = std::function<std::string(const std::vector<std::string>& args)>;
    // One console command: its help line, what it runs and who added it.
    struct Command {
        std::string name, help, owner;
        Fn fn;
    };

    // The one the game's modules and scripts share.
    static DevConsole& get();

    // Adds (or replaces) a command. `owner` names who added it ("engine", "lua:<script>") for removeOwner.
    void add(const std::string& name, const std::string& help, Fn fn, const std::string& owner = "engine");
    // Takes a command away.
    void remove(const std::string& name);
    // Removes every command `owner` added (a script reloaded).
    void removeOwner(const std::string& owner);
    // Removes every command whose owner starts with `prefix` ("lua:": all of the scripts').
    void removeOwnersStartingWith(const std::string& prefix);
    // True when a command of that name exists.
    bool has(const std::string& name) const { return m_commands.count(name) != 0; }
    // Every command by name, for help and completion.
    const std::map<std::string, Command>& commands() const { return m_commands; }

    // Runs a typed line: "> line" and what it said go to the log, the line to the history. Returns what it said.
    std::string run(const std::string& line);
    // While a command runs: the line after its name exactly as typed, quotes kept (the lua command runs it as code).
    const std::string& rest() const { return m_rest; }
    // The words of a line: split at spaces, "quoted words" kept together.
    static std::vector<std::string> split(const std::string& line);

    // The names starting with the line's first word, in order.
    std::vector<std::string> complete(const std::string& prefix) const;
    // Tab: the line with its first word finished as far as every match agrees (a single match gets a space after it).
    std::string completeLine(const std::string& line) const;

    // The lines typed before, newest last; Up/Down walk them (historyStep(-1) is the one before).
    const std::vector<std::string>& history() const { return m_history; }
    // -1: an older line, +1: a newer one; "" past the newest.
    std::string historyStep(int direction);

    // What was shown, oldest first (the last kMaxLog lines).
    static constexpr size_t kMaxLog = 200;
    // The console's lines, oldest first (at most kMaxLog).
    const std::deque<std::string>& log() const { return m_log; }
    // Lines printed since the start (the log keeps the last ones): the difference across a call is what it printed.
    uint64_t printed() const { return m_printed; }
    void print(const std::string& text); // one or more lines
    // Empties the console's lines.
    void clear() { m_log.clear(); }

    // Switches the game asks about (god, infinite lives...): console.flag(name) in Lua.
    bool flag(const std::string& name) const;
    // Sets a named on/off flag (the "flag" command).
    void setFlag(const std::string& name, bool on);
    // Every flag by name.
    const std::map<std::string, bool>& flags() const { return m_flags; }
    // Told when a flag changes (the scripts get the ConsoleFlag hook).
    void setFlagListener(std::function<void(const std::string&, bool)> listener) { m_onFlag = std::move(listener); }

    // ---- scenarios (the "scenario" command, DevConsoleModule): a named test situation a game sets up, measured
    // for some seconds after (frame, physics and GPU ms to a report file). console.scenario(name, help, fn) in Lua.
    // `start` gets the words after "scenario run <name>" and sets the situation up; what it returns is shown.
    struct Scenario {
        std::string name, help, owner;
        Fn start;
    };
    // Adds (or replaces) a scenario; removeOwner / removeOwnersStartingWith take a script's scenarios too.
    void addScenario(const std::string& name, const std::string& help, Fn start, const std::string& owner = "engine");
    // Every scenario by name.
    const std::map<std::string, Scenario>& scenarios() const { return m_scenarios; }
    // What "scenario run <name> [seconds] [capped] [words...]" asks for: the first number is the measured seconds
    // (default 10, 1..600), "capped" keeps the frame cap and vsync (default: uncapped, what the machine can do), the
    // other words go to the scenario. KHY_SCENARIO's "<name>[:seconds]" reads the same way.
    struct ScenarioRun {
        std::string name;
        double seconds = 10.0;
        bool capped = false;
        std::vector<std::string> words;
    };
    // The words after "run"; an empty name when there is none.
    static ScenarioRun parseScenarioRun(const std::vector<std::string>& args);

    // True while the console is open (the game hears no keys).
    bool open() const { return m_open; }
    // Opens or closes the console.
    void setOpen(bool open) { m_open = open; }

private:
    std::map<std::string, Command> m_commands;
    std::map<std::string, Scenario> m_scenarios;
    std::vector<std::string> m_history;
    std::string m_rest;
    uint64_t m_printed = 0;
    int m_historyAt = 0; // m_history.size(): the line being typed
    std::deque<std::string> m_log;
    std::map<std::string, bool> m_flags;
    std::function<void(const std::string&, bool)> m_onFlag;
    bool m_open = false;
};

} // namespace khy
