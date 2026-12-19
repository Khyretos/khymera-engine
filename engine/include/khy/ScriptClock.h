#pragma once
// ScriptClock: the time of day Lua scripts run with clock.* (docs/MOODS.md "Time of day").
#include "khy/DayNight.h"

#include <cstdint>
#include <string>
#include <vector>

namespace khy {

class Application;
class ScriptVM;

// One clock for the game. While it runs, the sun moves every frame and the
// sky catches up whenever it has changed enough (at most every
// `skyInterval` seconds: a new sky is re-analysed for ambient light and
// reflections). Scripts hear "Dawn", "Dusk" and "Hour" hooks.
class ScriptClock {
public:
    explicit ScriptClock(Application* app) : m_app(app) {} // lights `app`'s scene (null: keeps time only)
    // Adds the clock.* functions to a script.
    void bind(ScriptVM& vm);
    // Advances the clock, fires the hooks, lights the scene.
    void update(float dt, ScriptVM& vm);
    // The script that started the clock is gone: it stops and leaves the scene lit as it is.
    void release(const std::string& source);

    // The day and night clock.
    DayNight& clock() { return m_clock; }
    // True when scripts are using it.
    bool active() const { return m_active; }

    // How the day goes (G539, clock.mode in Lua): Cycle = time passes; Day = always midday, Night = always midnight, the clock
    // stands still there and clock.start / set / resume leave the hour alone. Meant for a game's own setting.
    enum class Mode : uint8_t {
        Cycle, ///< time passes
        Day,   ///< always midday
        Night  ///< always midnight
    };
    /// The day's mode now.
    Mode mode() const { return m_mode; }
    /// Sets the mode (Day and Night stand the clock still at midday or midnight).
    void setMode(Mode mode);
    /// "cycle", "day" or "night".
    static const char* modeName(Mode mode);

    // Multiplayer (ENG-F82): the host sends its clock (on a join and every
    // few seconds while it runs); clients take it, so everyone has the same
    // time of day. kClockSyncEvent is the NetModule event kind.
    static constexpr uint16_t kClockSyncEvent = 0x4C10;
    // The clock's state to send to others: hour, day length and so on.
    struct Sync {
        float hour = 12.0f, dayLength = 1200.0f, noon = 62.0f, sunrise = 6.0f, sunset = 18.0f, moon = 0.5f;
        bool running = false, active = false;
    };
    // The clock's state.
    Sync syncState() const;
    // A client: the host's clock. Snaps when more than `tolerance` hours apart
    // (a join, a jump), else leaves the local clock (already running at the
    // same speed) alone so the sun doesn't stutter.
    void applySync(const Sync& s, float tolerance = 0.05f);
    // A Sync as 25 bytes: six floats, then running and active as bits.
    static std::vector<uint8_t> encode(const Sync& s);
    // Reads encode's bytes; false for a wrong size, a non-finite value or an
    // hour outside 0-24 (they come off the network). The rest is clamped.
    [[nodiscard]] static bool decode(const std::vector<uint8_t>& bytes, Sync& out);
    size_t skyUpdates() const { return m_skyUpdates; } // how many times the sky was re-analysed

    float skyInterval = 0.5f;

private:
    // Lights the scene for the hour; the sky only when forced, or after
    // skyInterval when it changed enough.
    void light(bool forceSky);
    Application* m_app;
    DayNight m_clock;
    bool m_active = false;      // lighting the scene (running or frozen at an hour)
    Mode m_mode = Mode::Cycle;
    std::string m_owner;        // the script that started it
    std::string m_mood;         // the mood when it started: a new mood stops the clock
    Sky m_lastSky;
    float m_sinceSky = 0.0f;
    size_t m_skyUpdates = 0;
};

} // namespace khy
