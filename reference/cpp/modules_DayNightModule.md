# khy/modules/DayNightModule.h

DayNightModule: clouds and a day/night cycle for a game without scripts (G247). The same clock Lua's clock.start and sky.life drive (khy::DayNight, docs/MOODS.md "Time of day"), set by data: the game's game.json "dayNight" block, which the editor's Inspector > The game > Time of day edits and saves. No block, no cycle.

- `class DayNightModule : public Module`: Runs a day/night cycle and clouds from the "dayNight" block of a game.json, with no script.
- `struct Options`: The knobs of the cycle; each has the default shown and the range in its comment.
- `static bool parseOptions(const std::string& json, Options& out, std::string* error = nullptr)`: Reads a "dayNight" block (as json text); what it leaves out keeps the default. False (and `error`) when the text is not a JSON object or a value is not a number in range.
- `static std::string optionsJson(const Options& options)`: The block as json text (what the editor saves).
- `static void configure(const Options& options, DayNight& clock, SkyLife& life, bool keepHour = false)`: Puts the options into a clock and a SkyLife (what init and setOptions do; apart from the game, for tests).
- `DayNight& clock()`: The clock, for a game that wants to read or move the hour (clock().hour).
- `bool active() const`: Whether the cycle runs (a "dayNight" block was found and no mood has taken over since).
- `const Options& options() const`: The options now in use.
- `void setOptions(const Options& options)`: Changes the day now (the editor's Time of day section); the hour is kept unless the start hour changed.
