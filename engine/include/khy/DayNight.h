#pragma once

#include "khy/Sky.h"

#include <glm/glm.hpp>

#include <cstdint>
#include <vector>

namespace khy {

struct Lighting;

// A day/night clock (ENG-F82, docs/MOODS.md "Time of day"): the sun rises
// in the east, crosses the south and sets in the west; the sky, the sun's
// colour and strength, the fill light and the exposure follow it, through
// golden hour and dusk to a moonlit night and back.
//
// Pure maths and a little state, no GPU: lightingAt(hour) says what the
// scene looks like at that time, apply() puts it into a Lighting, and
// advance() moves the clock and reports what it crossed.
class DayNight {
public:
    struct Look {
        float sunElevation = 0.0f;  // degrees; below 0 the sun is down
        float sunAzimuth = 0.0f;    // degrees round from north (-z) towards east (+x)
        glm::vec3 towardsSun{0.0f, 1.0f, 0.0f};
        Sky sky;                    // a gradient sky
        // The key light (lights[0]): the sun by day, the moon by night.
        glm::vec3 keyDirection{0.0f, -1.0f, 0.0f}; // the way the light travels
        glm::vec3 keyColor{1.0f};
        float keyIntensity = 0.0f;
        bool moonlit = false;
        float exposure = 1.0f;
        // The colour left in the picture (lighting.grade.saturation) when the game asks for a night look
        // (nightSaturation below 1): 1 by day, down to nightSaturation in deep night. `grades` says it is asked.
        float saturation = 1.0f;
        bool grades = false;
        NightSky night; // stars and moon
    };

    // Events of the day: dawn, dusk and each hour.
    enum class Event : uint8_t { Dawn, Dusk, Hour };
    // A crossing: which event and which hour.
    struct Crossed {
        Event event;
        int hour; // the hour just reached (Hour), or the clock's hour then (Dawn, Dusk)
    };

    float hour = 12.0f;            // 0..24
    float dayLengthSeconds = 1200; // real seconds for a whole day (20 minutes)
    bool running = false;
    float noonElevation = 62.0f;   // how high the sun climbs (lower = northern winter)
    float sunrise = 6.0f;          // the hour the sun crosses the horizon going up
    float sunset = 18.0f;          // and going down
    float moonPhase = 0.5f;        // 0 new .. 0.5 full .. 1 new again (a game moves it day by day)
    // How orange the low sun, its light and the horizon are at dawn and dusk: 1 = the engine's look, 0 = the day's colours
    // at every height, up to 1.5 (Kreative Destruction: warm textures under an orange sun turned the site brown).
    float warmth = 1.0f;
    // Night light (task 133b, docs/MOODS.md "Moonlight"), each a scale: 0 = none, 1 = the engine's look, up to 3.
    float moonLight = 1.0f;        // the moon's light on the scene (lights[0] at night): its strength follows the phase
    float moonSky = 1.0f;          // the moonlit sky's glow: the soft blue fill in the shadows on a moonlit night
    // How much of the night's exposure lift (2.2 at deep night) a game keeps: 1 = the engine's look, 0 = none (exposure 1).
    // A lamp-lit street at night washes out under the full lift (G593, CB): its pools read as one even glow.
    float nightExposure = 1.0f;
    // How much colour is left at night, 0 grey .. 1 the engine's look (no grading; the default). Eyes see little colour
    // by moonlight: a green field under a blue moon stays green in the light's maths and reads as day beside walls that go
    // blue (G611, Kreative Destruction). Below 1 the picture's saturation eases to this from dusk to deep night.
    float nightSaturation = 1.0f;
    // 0 clear .. 1 overcast: clouds in front of the moon dim the sky's glow (khy::ScriptModule copies the
    // weather's cloud cover here every frame; the weather dims lights[0] itself, khy::WeatherType::sunlight).
    float cloudCover = 0.0f;

    // How much of a full moon's light a phase gives: 1 full, about 0.4 at a quarter, a little at new (starlight).
    static float moonLightAt(float phase);

    // What the scene looks like at `h` (wrapped into 0..24).
    Look lookAt(float h) const;
    Look look() const { return lookAt(hour); } // at the hour now
    // The sun's height at `h`: a sine arc up to noonElevation between sunrise and sunset, below the horizon at night.
    float sunElevationAt(float h) const;
    bool isDay() const { return sunElevationAt(hour) > 0.0f; } // the sun is up now

    // Moves the clock by `dt` real seconds when running; returns what it
    // passed, in order (hours, dawn, dusk).
    std::vector<Crossed> advance(float dt);

    // Puts the look into `lighting`: lights[0] always; the sky (and so the
    // fog's colour and the ambient light) only with `withSky`, because a new
    // sky is re-analysed for reflections and ambient light (khy::SkyResolver),
    // too slow to do every frame. Turns lights[1] (a mood's fill) off: the sky
    // fills the shadows.
    static void apply(const Look& look, Lighting& lighting, bool withSky = true);
    // Whether two looks' skies differ enough to be worth a new sky (any
    // colour more than `tolerance` apart, relative).
    static bool skyChanged(const Sky& a, const Sky& b, float tolerance = 0.03f);
};

} // namespace khy
