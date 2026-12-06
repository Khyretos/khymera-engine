#pragma once
// DayNightModule: clouds and a day/night cycle for a game without scripts (G247). The same clock Lua's clock.start and
// sky.life drive (khy::DayNight, docs/MOODS.md "Time of day"), started from C++:
//
//   khy::DayNightModule::Options day;
//   day.hour = 9.0f;          // where the day starts
//   day.dayLength = 900.0f;   // real seconds for a whole day
//   app.addModule<khy::DayNightModule>(day);
//
// A mood chosen later (app.setMood) stops it, as it stops the Lua clock: that look wins. A game that already runs
// scripts uses scripts/daynight.lua instead (the same knobs). The cycle is local: it is not sent to other players
// (ScriptClock does that for Lua games).
#include "khy/DayNight.h"
#include "khy/Module.h"
#include "khy/Sky.h"

namespace khy {

class DayNightModule : public Module {
public:
    struct Options {
        float hour = 9.0f;          // 0..24 to start at
        float dayLength = 900.0f;   // real seconds for a whole day
        float noon = 62.0f;         // degrees the sun climbs
        float moon = 0.5f;          // moon phase, 0 new .. 0.5 full
        float moonLight = 0.7f;     // the moon's light on the scene (a scale, 1 = the engine's look)
        float moonSky = 0.8f;       // the moonlit sky's glow in the shadows
        // The clouds (khy::SkyLife): volumetric, lit and shadowed. cloudShadows stays under 1: the cloud renderer's full
        // shadows made a top-down ground near black (G247).
        SkyLife life{ [] {
            SkyLife l;
            l.cloudVolume = 1.0f;
            l.cloudLight = 1.0f;
            l.cloudShadows = 0.4f;
            l.cloudGlow = 1.3f;
            l.cloudMotion = 1.0f;
            return l;
        }() };
    };
    DayNightModule();
    explicit DayNightModule(const Options& options) : m_options(options) {}
    const char* name() const override { return "DayNight"; }
    void init(Application& app) override;
    void update(const UpdateContext& ctx) override;
    // The clock, for a game that wants to read or move the hour (clock().hour).
    DayNight& clock() { return m_clock; }

private:
    Options m_options;
    DayNight m_clock;
    Application* m_app = nullptr;
    std::string m_mood;
    Sky m_lastSky;
    float m_sinceSky = 0.0f;
    bool m_active = false;
};

} // namespace khy
