# khy/EditorLook.h

The sums behind the editor's Lighting panel (phase 3, docs/EDITOR.md "The Lighting panel"): colours as the screen shows them, the sky dome seen from above (where the sun stands, dragged with the mouse), the sky's light over it, how thick the fog is, and the day through the clock's 24 hours. No ImGui here: the panel (EditorLookUi.cpp) draws what these say, and tests/test_editor_look.cpp checks them.

- `glm::vec3 displayColour(const glm::vec3& light, const PostParams& post, const ColorLut* lut = nullptr)`: The colour `light` (linear scene light) shows as on screen, sRGB-encoded 0..1: the tone curve, exposure and look of `post` (khy::toneMapCpu), then the LUT when there is one. What a swatch must show to match the game.
- `glm::vec2 domeOffset(float azimuthDegrees, float elevationDegrees)`: The sky dome seen from above, like a map: north (-z, azimuth 0) up, east (+x, azimuth 90) right. Straight up is the centre, the horizon the unit circle; below the horizon lies past it (elevation -90 at radius 2). Distance from the centre grows evenly with the angle down from straight up.
- `void domeAngles(const glm::vec2& offset, float& azimuthDegrees, float& elevationDegrees)`: Back: the azimuth (0..360) and elevation (degrees) at a point of the dome.
- `glm::vec3 domeDirection(const glm::vec2& offset)`: The direction (y up, unit) at a point of the dome.
- `std::vector<glm::vec3> skyDomeLight(const Sky& sky, const SkyImage* image, float imageScale, int rings, int segments)`: The sky's light (linear, before exposure) over the dome, `rings` from the zenith out to the horizon by `segments` round, each cell at its middle, ring by ring (ring 0 nearest the zenith), segment 0 at north going east. An image sky is read from `image` (turned by the sky's yaw, times its normalised intensity, `imageScale`); a gradient from its colours. The sun's disc is left out: the panel draws the sun where it stands.
- `float fogDensityAt(const Fog& fog, float y)`: Height fog (khy::Fog, the shaders' fogDepth / fogAmount): how thick it is at height `y` (per metre), and how much of what lies `distance` metres away along `dir` from `from` it hides, 0..maxOpacity (distance < 0: the sky).
- `float fogAmount(const Fog& fog, const glm::vec3& from, const glm::vec3& dir, float distance)`: How much of what lies `distance` m along `dir` from `from` the fog hides, 0..maxOpacity (see above).
- `float fogSoftCap(float amount, float cap)`: Fog::maxOpacity as a soft ceiling (the shaders' fogSoftCap): `amount` unchanged up to half of `cap`, then an exponential approach that never quite reaches `cap` (slope 1 at the join): no hard line where the fog meets its cap. cap >= 1 changes nothing.
- `float fogSeeingDistance(const Fog& fog, float y, float share = 0.95f)`: How far one can see through it looking level from height `y`: the distance at which it hides `share` of what is there; < 0 when it never does.
- `struct DayHour`: The clock's day, `count` evenly spaced hours from 0 (a whole day).
- `std::vector<DayHour> dayHours(const DayNight& clock, int count)`: The hours of the day, for the lighting panel.
- `class WeatherHistory`: The weather over the last minutes, for the panel's live graphs: a sample every `every` seconds of the weather's own time (it stops while the game is paused), at most `most` of them. The flash is its brightest since the last sample, so no strike falls between two of them.
- `enum Channel : uint8_t`: What a graph shows; Count is how many there are.
- `void add(float time, const WeatherState& state)`: `time`: Weather::time(). The first call takes a sample; a time that goes back (a new weather) starts again.
- `void clear()`: Forgets every sample.
- `size_t size() const`: How many samples there are.
- `float at(Channel c, size_t i) const`: Sample `i`, 0 the oldest.
- `float latest(Channel c) const`: The newest sample of a channel (0 with none).
- `float every() const`: Seconds between samples.
- `float span() const`: How many seconds the graphs can hold.
- `static float value(const WeatherState& state, Channel c)`: A channel's value in a state (Rain and Snow: what falls; Visibility: metres; Sunlight: the share let through).
- `class ChannelHistory`: A few named values over the last minutes, for the panel's live graphs (an agent's needs and moods, in the Crowd panel): like WeatherHistory, a sample every `every` seconds of the game's own time (it stops while the game is paused), at most `most` of them.
- `void setChannels(std::vector<std::string> names)`: The channels' names; clears the samples.
- `void add(float time, const std::vector<float>& values)`: `values`: one per channel. The first call takes a sample; a time that goes back starts again.
- `void clear()`: Forgets every sample.
- `size_t size() const`: How many samples there are.
- `size_t channels() const`: How many channels there are.
- `const std::string& name(size_t channel) const`: A channel's name.
- `float at(size_t channel, size_t i) const`: Sample `i` of a channel, 0 the oldest.
- `float latest(size_t channel) const`: The newest sample of a channel (0 with none).
- `float every() const`: Seconds between samples.
- `float span() const`: How many seconds the graphs can hold.
