# khy/ScriptClock.h

ScriptClock: the time of day Lua scripts run with clock.* (docs/MOODS.md "Time of day").

- `class ScriptClock`: One clock for the game. While it runs, the sun moves every frame and the sky catches up whenever it has changed enough (at most every `skyInterval` seconds: a new sky is re-analysed for ambient light and reflections). Scripts hear "Dawn", "Dusk" and "Hour" hooks.
- `void bind(ScriptVM& vm)`: Adds the clock.* functions to a script.
- `void update(float dt, ScriptVM& vm)`: Advances the clock, fires the hooks, lights the scene.
- `void release(const std::string& source)`: The script that started the clock is gone: it stops and leaves the scene lit as it is.
- `DayNight& clock()`: The day and night clock.
- `bool active() const`: True when scripts are using it.
- `enum class Mode : uint8_t`: How the day goes (G539, clock.mode in Lua): Cycle = time passes; Day = always midday, Night = always midnight, the clock stands still there and clock.start / set / resume leave the hour alone. Meant for a game's own setting.
- `Mode mode() const`: / The day's mode now.
- `void setMode(Mode mode)`: / Sets the mode (Day and Night stand the clock still at midday or midnight).
- `static const char* modeName(Mode mode)`: / "cycle", "day" or "night".
- `struct Sync`: The clock's state to send to others: hour, day length and so on.
- `Sync syncState() const`: The clock's state.
- `void applySync(const Sync& s, float tolerance = 0.05f)`: A client: the host's clock. Snaps when more than `tolerance` hours apart (a join, a jump), else leaves the local clock (already running at the same speed) alone so the sun doesn't stutter.
- `static std::vector<uint8_t> encode(const Sync& s)`: A Sync as 25 bytes: six floats, then running and active as bits.
- `[[nodiscard]] static bool decode(const std::vector<uint8_t>& bytes, Sync& out)`: Reads encode's bytes; false for a wrong size, a non-finite value or an hour outside 0-24 (they come off the network). The rest is clamped.
- `size_t skyUpdates() const`: how many times the sky was re-analysed
