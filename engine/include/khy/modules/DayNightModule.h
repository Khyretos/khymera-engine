#pragma once
// DayNightModule: clouds and a day/night cycle for a game without scripts (G247). The same clock Lua's clock.start and
// sky.life drive (khy::DayNight, docs/MOODS.md "Time of day"), set by data: the game's game.json "dayNight" block, which
// the editor's Inspector > The game > Time of day edits and saves. No block, no cycle.
//
//   app.addModule<khy::DayNightModule>("sandbox");   // reads marketplace/sandbox/game.json (or KHY_PROJECT_DIR's)
//
//   "dayNight": { "hour": 9, "dayLength": 900, "noon": 62, "moon": 0.5, "moonLight": 0.7, "moonSky": 0.8,
//                 "clouds": 1, "cloudShadows": 0.4, "cloudLight": 1, "cloudGlow": 1.3, "cloudMotion": 1 }
//
// A mood chosen later (app.setMood) stops it, as it stops the Lua clock: that look wins, unless the block says "keepMood": 1. A game that already runs
// scripts uses scripts/daynight.lua instead (the same knobs). The cycle is local: it is not sent to other players
// (ScriptClock does that for Lua games).
#include "khy/DayNight.h"
#include "khy/Module.h"
#include "khy/Sky.h"

#include <string>
#include <utility>

namespace khy {

// Runs a day/night cycle and clouds from the "dayNight" block of a game.json, with no script.
class DayNightModule : public Module {
// The knobs of the cycle; each has the default shown and the range in its comment.
public:
    struct Options {
        float hour = 9.0f;          // 0..24 to start at
        float dayLength = 900.0f;   // real seconds for a whole day
        float noon = 62.0f;         // degrees the sun climbs (5..90)
        float moon = 0.5f;          // moon phase, 0 new .. 0.5 full
        float moonLight = 0.7f;     // the moon's light on the scene (a scale, 0..3, 1 = the engine's look)
        float moonSky = 0.8f;       // the moonlit sky's glow in the shadows (0..3)
        float clouds = 1.0f;        // 0 the flat cloud layer, 1 volumetric clouds (SkyLife::cloudVolume)
        float cloudShadows = 0.4f;  // under 1: the cloud renderer's full shadows made a top-down ground near black (G247)
        float cloudLight = 1.0f;
        float cloudGlow = 1.3f;
        float cloudMotion = 1.0f;
        float keepMood = 0.0f;      // 1: a mood the game picks later (Climb Race: one per mountain) does not stop the cycle; it keeps lighting over it
    };
    // Reads a "dayNight" block (as json text); what it leaves out keeps the default. False (and `error`) when the text is
    // not a JSON object or a value is not a number in range.
    static bool parseOptions(const std::string& json, Options& out, std::string* error = nullptr);
    // The block as json text (what the editor saves).
    static std::string optionsJson(const Options& options);
    // Puts the options into a clock and a SkyLife (what init and setOptions do; apart from the game, for tests).
    static void configure(const Options& options, DayNight& clock, SkyLife& life, bool keepHour = false);

    // `game`: the folder name under marketplace/ ("sandbox"), or "" with options given by code.
    explicit DayNightModule(std::string game = {}) : m_game(std::move(game)) {}
    // A day/night module with these options (no game's own file read).
    explicit DayNightModule(const Options& options) : m_options(options), m_haveOptions(true) {}
    // The module's name.
    const char* name() const override { return "DayNight"; }
    bool drawsOnGlTier() const override { return true; } // only lights the scene; GL has the flat cloud layer (task 205)
    void init(Application& app) override;
    void update(const UpdateContext& ctx) override;
    // The clock, for a game that wants to read or move the hour (clock().hour).
    DayNight& clock() { return m_clock; }
    // Whether the cycle runs (a "dayNight" block was found and no mood has taken over since).
    bool active() const { return m_active; }
    // The options now in use.
    const Options& options() const { return m_options; }
    // Changes the day now (the editor's Time of day section); the hour is kept unless the start hour changed.
    void setOptions(const Options& options);

private:
    void start();
    std::string m_game;
    Options m_options;
    bool m_haveOptions = false;
    DayNight m_clock;
    Application* m_app = nullptr;
    std::string m_mood;
    Sky m_lastSky;
    float m_sinceSky = 0.0f;
    bool m_active = false;
};

} // namespace khy
