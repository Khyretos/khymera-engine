#pragma once
// ScriptWeather: the weather.* Lua API over khy::Weather (docs/MOODS.md "Weather").
#include "khy/Sky.h"
#include "khy/Weather.h"

#include <glm/glm.hpp>

#include <functional>
#include <string>
#include <utility>

namespace khy {

class ScriptVM;
struct Lighting;

// Runs a Weather for a game and turns it into what the player sees: rain,
// downpour and snow emitters that follow the camera, a wind for the particles,
// and the lighting dimmed, greyed and fogged (with the lightning's flashes on
// top). It stays quiet until a script uses it (weather.set, weather.random),
// so a game that has no weather is not touched.
//
// The lighting is changed without fighting whoever else sets it (a mood, the
// day/night clock): it remembers the values it wrote, and when it finds
// something else there it takes that as the new base and applies the weather
// over it.
class ScriptWeather {
public:
    // The particles are the game's to start: `family` is "rain" or "snow", `effect` the effect that
    // should be playing for it ("rain", "downpour", "snow"; "" for none), `count` how many emitters
    // of it, at `position` with the ground at `floor`, `density` times the effect's own rate (the game's
    // weather.particles(x) times the player's setting). Called every update (it moves them).
    std::function<void(const std::string& family, const std::string& effect, int count, const glm::vec3& position, float floor, float density)>
        precipitation;
    std::function<void(const glm::vec3& wind)> wind; // for the particles that drift
    // The game asked for volumetric clouds (sky.cloudVolume > 0): get their noise ready while it loads.
    std::function<void()> wantsCloudVolume;
    // The scene lighting the weather darkens, fogs and flashes (null: none).
    void attach(Lighting* lighting) { m_lighting = lighting; }
    // The player's weather settings (Application::weatherQuality), on top of the game's own scales.
    void setQuality(const WeatherQuality* quality) { m_quality = quality; }
    // The player's sky settings: cloud detail 0 stops the clouds changing shape (khy/Sky.h).
    void setSkyQuality(const SkyQuality* quality) { m_skyQuality = quality; }
    // The game's own scales (weather.particles(x), weather.surfaces(x), weather.clouds(x)): 0 = off.
    float particleScale() const { return m_particleScale; }
    float surfaceScale() const { return m_surfaceScale; } // wet and snowy surfaces
    float cloudScale() const { return m_cloudScale; }     // cloud cover
    // Keeps the game's folder. Nothing calls it or reads the folder yet.
    void setFolder(std::string f) { m_folder = std::move(f); }

    // Adds the weather.* functions to a script.
    void bind(ScriptVM& vm);
    // `hour`: the clock's, when one runs (-1: none).
    void update(float dt, ScriptVM& vm, const glm::vec3& camera, float hour);
    // The script that started it is gone: the weather stops and the lighting goes back.
    void release(const std::string& source);

    // The weather.
    Weather& weather() { return m_weather; }
    // The weather (read only).
    const Weather& weather() const { return m_weather; }
    // True when scripts are using it.
    bool active() const { return m_active; }
    // Starts it as a script's weather.start() does, for `owner` (the editor: "editor"); no change when it runs.
    void start(const std::string& owner);
    // Who started it ("" when it is off).
    const std::string& owner() const { return m_owner; }
    // Stops it whoever started it: the particles go and the lighting goes back.
    void stop() { release(m_owner); }
    // Whether the temperature's hour follows the clock (weather.time(nil)) or was set by hand.
    bool hourFromClock() const { return m_hourFromClock; }
    // Half the height above the camera the particles are born and the ground below it.
    float rainHeight = 10.0f, snowHeight = 7.5f, groundBelow = 1.8f;

private:
    // The lighting fields the weather changes, as last read or written.
    struct Applied {
        float sun = 0.0f, exposure = 1.0f, fogDensity = 0.0f, saturation = 1.0f;
        bool fogEnabled = false, sunEnabled = false;
        glm::vec3 ambient{ 0.0f };
        bool operator==(const Applied& o) const {
            return sun == o.sun && exposure == o.exposure && fogDensity == o.fogDensity && saturation == o.saturation && fogEnabled == o.fogEnabled &&
                   sunEnabled == o.sunEnabled && ambient == o.ambient;
        }
    };
    static Applied read(const Lighting& l);         // those fields of `l`
    static void write(Lighting& l, const Applied& a); // sets them on `l`
    // The base lighting scaled by the weather (sun, exposure, ambient, fog,
    // flash); a field something else changed since becomes the new base.
    void applyLighting();
    // Each field goes back to its base unless something else changed it since.
    void restoreLighting();
    // Rain, snow and wind particles off.
    void stopParticles();

    Weather m_weather;
    Lighting* m_lighting = nullptr;
    std::string m_folder, m_owner;
    bool m_active = false, m_particles = true, m_lightingOn = true;
    bool m_haveSet = false;
    Applied m_base, m_set;
    glm::vec3 m_lastWind{ 1.0e9f };
    glm::vec2 m_cloudOffset{ 0.0f }; // metres the clouds have drifted
    bool m_hourFromClock = true;
    const WeatherQuality* m_quality = nullptr;
    const SkyQuality* m_skyQuality = nullptr;
    float m_cloudMorph = 0.0f; // how far the clouds' shapes have changed (khy::WeatherLook::cloudMorph)
    float m_particleScale = 1.0f, m_surfaceScale = 1.0f, m_cloudScale = 1.0f;
};

} // namespace khy
