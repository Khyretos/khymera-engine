# khy/DayNight.h

A day/night clock (ENG-F82, docs/MOODS.md "Time of day"): the sun rises in the east, crosses the south and sets in the west; the sky, the sun's colour and strength, the fill light and the exposure follow it, through golden hour and dusk to a moonlit night and back.

- `class DayNight`: Pure maths and a little state, no GPU: lightingAt(hour) says what the scene looks like at that time, apply() puts it into a Lighting, and advance() moves the clock and reports what it crossed.
- `struct Look`: 
- `enum class Event : uint8_t`: Events of the day: dawn, dusk and each hour.
- `struct Crossed`: A crossing: which event and which hour.
- `static float moonLightAt(float phase)`: How much of a full moon's light a phase gives: 1 full, about 0.4 at a quarter, a little at new (starlight).
- `Look lookAt(float h) const`: What the scene looks like at `h` (wrapped into 0..24).
- `Look look() const`: at the hour now
- `float sunElevationAt(float h) const`: The sun's height at `h`: a sine arc up to noonElevation between sunrise and sunset, below the horizon at night.
- `bool isDay() const`: the sun is up now
- `std::vector<Crossed> advance(float dt)`: Moves the clock by `dt` real seconds when running; returns what it passed, in order (hours, dawn, dusk).
- `static void apply(const Look& look, Lighting& lighting, bool withSky = true)`: Puts the look into `lighting`: lights[0] always; the sky (and so the fog's colour and the ambient light) only with `withSky`, because a new sky is re-analysed for reflections and ambient light (khy::SkyResolver), too slow to do every frame. Turns lights[1] (a mood's fill) off: the sky fills the shadows.
- `static bool skyChanged(const Sky& a, const Sky& b, float tolerance = 0.03f)`: Whether two looks' skies differ enough to be worth a new sky (any colour more than `tolerance` apart, relative).
