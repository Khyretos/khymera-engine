#pragma once

// The sums behind the editor's Lighting panel (phase 3, docs/EDITOR.md "The
// Lighting panel"): colours as the screen shows them, the sky dome seen from
// above (where the sun stands, dragged with the mouse), the sky's light over
// it, how thick the fog is, and the day through the clock's 24 hours. No
// ImGui here: the panel (EditorLookUi.cpp) draws what these say, and
// tests/test_editor_look.cpp checks them.

#include "khy/DayNight.h"
#include "khy/Sky.h"
#include "khy/ToneMap.h"
#include "khy/Weather.h"

#include <glm/glm.hpp>

#include <array>
#include <cstddef>
#include <cstdint>
#include <deque>
#include <string>
#include <vector>

namespace khy {

struct ColorLut;

namespace editor {

// The colour `light` (linear scene light) shows as on screen, sRGB-encoded
// 0..1: the tone curve, exposure and look of `post` (khy::toneMapCpu), then
// the LUT when there is one. What a swatch must show to match the game.
glm::vec3 displayColour(const glm::vec3& light, const PostParams& post, const ColorLut* lut = nullptr);

// The sky dome seen from above, like a map: north (-z, azimuth 0) up, east
// (+x, azimuth 90) right. Straight up is the centre, the horizon the unit
// circle; below the horizon lies past it (elevation -90 at radius 2).
// Distance from the centre grows evenly with the angle down from straight up.
glm::vec2 domeOffset(float azimuthDegrees, float elevationDegrees);
// Back: the azimuth (0..360) and elevation (degrees) at a point of the dome.
void domeAngles(const glm::vec2& offset, float& azimuthDegrees, float& elevationDegrees);
// The direction (y up, unit) at a point of the dome.
glm::vec3 domeDirection(const glm::vec2& offset);

// The sky's light (linear, before exposure) over the dome, `rings` from the
// zenith out to the horizon by `segments` round, each cell at its middle,
// ring by ring (ring 0 nearest the zenith), segment 0 at north going east.
// An image sky is read from `image` (turned by the sky's yaw, times its
// normalised intensity, `imageScale`); a gradient from its colours. The sun's
// disc is left out: the panel draws the sun where it stands.
std::vector<glm::vec3> skyDomeLight(const Sky& sky, const SkyImage* image, float imageScale, int rings, int segments);

// Height fog (khy::Fog, the shaders' fogDepth / fogAmount): how thick it is at
// height `y` (per metre), and how much of what lies `distance` metres away
// along `dir` from `from` it hides, 0..maxOpacity (distance < 0: the sky).
float fogDensityAt(const Fog& fog, float y);
// How much of what lies `distance` m along `dir` from `from` the fog hides, 0..maxOpacity (see above).
float fogAmount(const Fog& fog, const glm::vec3& from, const glm::vec3& dir, float distance);
// Fog::maxOpacity as a soft ceiling (the shaders' fogSoftCap): `amount` unchanged well below `cap`, easing into `cap` over the last 0.2
// (cubic smooth minimum, so no hard line where the fog meets its cap), exactly `cap` from 0.2 past it; cap >= 1 changes nothing.
float fogSoftCap(float amount, float cap);
// How far one can see through it looking level from height `y`: the
// distance at which it hides `share` of what is there; < 0 when it never does.
float fogSeeingDistance(const Fog& fog, float y, float share = 0.95f);

// The clock's day, `count` evenly spaced hours from 0 (a whole day).
struct DayHour {
    float hour = 0.0f;
    float sunElevation = 0.0f; // degrees
    glm::vec3 zenith{ 0.0f }, horizon{ 0.0f }; // the gradient sky then (linear)
    glm::vec3 keyColour{ 0.0f };
    float keyIntensity = 0.0f;
    bool moonlit = false;
    float exposure = 1.0f;
};
// The hours of the day, for the lighting panel.
std::vector<DayHour> dayHours(const DayNight& clock, int count);

// The weather over the last minutes, for the panel's live graphs: a sample
// every `every` seconds of the weather's own time (it stops while the game
// is paused), at most `most` of them. The flash is its brightest since the
// last sample, so no strike falls between two of them.
class WeatherHistory {
public:
    // What a graph shows; Count is how many there are.
    enum Channel : uint8_t { Clouds, Rain, Snow, Visibility, Wind, Temperature, Wetness, SnowCover, Flash, Sunlight, Count };
    // A sample every `every` seconds (at least 1 ms), at most `most` (at least 2).
    explicit WeatherHistory(float every = 0.2f, size_t most = 600);
    // `time`: Weather::time(). The first call takes a sample; a time that goes back (a new weather) starts again.
    void add(float time, const WeatherState& state);
    // Forgets every sample.
    void clear();
    // How many samples there are.
    size_t size() const { return m_samples.size(); }
    // Sample `i`, 0 the oldest.
    float at(Channel c, size_t i) const { return m_samples[i][c]; }
    // The newest sample of a channel (0 with none).
    float latest(Channel c) const { return m_samples.empty() ? 0.0f : m_samples.back()[c]; }
    // Seconds between samples.
    float every() const { return m_every; }
    // How many seconds the graphs can hold.
    float span() const { return m_every * float(m_most); }
    // A channel's value in a state (Rain and Snow: what falls; Visibility: metres; Sunlight: the share let through).
    static float value(const WeatherState& state, Channel c);

private:
    float m_every;
    size_t m_most;
    float m_last = -1.0f, m_flash = 0.0f;
    std::deque<std::array<float, Count>> m_samples;
};

// A few named values over the last minutes, for the panel's live graphs (an
// agent's needs and moods, in the Crowd panel): like WeatherHistory, a sample
// every `every` seconds of the game's own time (it stops while the game is
// paused), at most `most` of them.
class ChannelHistory {
public:
    // A sample every `every` seconds (at least 1 ms), at most `most` (at least 2).
    explicit ChannelHistory(float every = 0.25f, size_t most = 240);
    // The channels' names; clears the samples.
    void setChannels(std::vector<std::string> names);
    // `values`: one per channel. The first call takes a sample; a time that goes back starts again.
    void add(float time, const std::vector<float>& values);
    // Forgets every sample.
    void clear();
    // How many samples there are.
    size_t size() const { return m_samples.size(); }
    // How many channels there are.
    size_t channels() const { return m_names.size(); }
    // A channel's name.
    const std::string& name(size_t channel) const { return m_names[channel]; }
    // Sample `i` of a channel, 0 the oldest.
    float at(size_t channel, size_t i) const { return m_samples[i][channel]; }
    // The newest sample of a channel (0 with none).
    float latest(size_t channel) const { return m_samples.empty() ? 0.0f : m_samples.back()[channel]; }
    // Seconds between samples.
    float every() const { return m_every; }
    // How many seconds the graphs can hold.
    float span() const { return m_every * float(m_most); }

private:
    float m_every;
    size_t m_most;
    float m_last = -1.0f;
    std::vector<std::string> m_names;
    std::deque<std::vector<float>> m_samples;
};

} // namespace editor
} // namespace khy
