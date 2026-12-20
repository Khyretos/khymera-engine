#pragma once

#include <glm/glm.hpp>

#include <array>
#include <cmath>
#include <cstdint>
#include <future>
#include <memory>
#include <string>
#include <vector>

namespace khy {

// What's behind everything, and the air in between: the sky, fog and the
// colour look of a scene. Part of khy::Lighting (Application.h), so every
// lit shader sees it through the same lighting buffer. A khy::Mood
// (Mood.h) fills all of it in from one small data file.
//
// Nothing here is on by default: a game that never touches it looks
// exactly as before (the renderer's clear colour, flat ambient, no fog,
// plain AgX).

// The sky drawn behind the scene.
struct Sky {
    // What is drawn behind the scene.
    enum class Kind : uint8_t {
        None = 0,     // the renderer's clear colour (setClearColor)
        Gradient = 1, // zenith / horizon / ground colours plus a sun disc
        Image = 2,    // an equirectangular HDR image (.hdr), e.g. a CC0 Poly Haven sky
    };
    Kind kind = Kind::None;

    // Gradient colours, linear scene light (not sRGB). Also used for an
    // image sky: khy::SkyImage::analyse() fills them in from the picture,
    // so fog and water reflections match it.
    glm::vec3 zenith{0.16f, 0.36f, 0.75f};
    glm::vec3 horizon{0.62f, 0.74f, 0.86f};
    glm::vec3 ground{0.18f, 0.17f, 0.16f};
    // How quickly the horizon colour gives way to the zenith going up:
    // 1 = evenly, larger = a thinner band of horizon glow.
    float horizonFalloff = 2.0f;

    // Sun disc and the glow around it (gradient skies; an image sky has its
    // own sun). The sun's direction is lights[0]'s.
    glm::vec3 sunColor{1.0f, 0.92f, 0.78f};
    float sunDiscIntensity = 40.0f; // times sunColor, inside the disc
    float sunSizeDegrees = 0.8f;    // angular diameter (the real sun is ~0.53)
    float sunGlow = 0.6f;           // strength of the halo (Henyey-Greenstein, g = 0.76)

    // Image sky. `image` is a path to a .hdr file (see Mood.h for where
    // relative names are looked up). Its sun sits wherever the photo had
    // it; `yawDegrees` turns the whole sky about the vertical axis.
    std::string image;
    float yawDegrees = 0.0f;
    float intensity = 1.0f; // multiplies the image (after it's normalised: SkyImage)

    // The scene's ambient (fill) light comes from the sky itself: its
    // colours spread over directions (blue from above, warm or dark from
    // below) instead of the flat Lighting::ambientColor. `ambientStrength`
    // scales it.
    bool lightsScene = true;
    float ambientStrength = 1.0f;
    // How much of the sky's colour the fill light keeps: 1 = all of it
    // (a blue sky fills shadows with blue), 0 = none (grey fill as bright
    // as the sky). Below 1 stands in for the light bounced off the ground
    // and everything around, which a sky alone leaves out.
    float ambientSaturation = 0.6f;
};

// The night sky over a gradient sky (ENG-F82): stars and the moon. Kept
// apart from Sky because it changes every frame with the clock, while a
// new Sky is re-analysed for the ambient light (khy::DayNight sets both).
struct NightSky {
    float stars = 0.0f;                   // 0 (day) .. 1 (a clear night): how much of the starfield shows
    float rotation = 0.0f;                // radians the stars have turned about the pole (the hour)
    glm::vec3 towardsMoon{0.0f};          // unit, world; zero = no moon
    float moonBrightness = 0.0f;          // 0..1 (the disc; its light is lights[0]'s at night)
    float moonPhase = 0.5f;               // 0 new, 0.25 first quarter, 0.5 full, 0.75 last quarter
    float moonSizeDegrees = 1.6f;         // drawn larger than the real 0.52: it reads better on screen
    bool keyIsMoon = false;               // lights[0] is the moon now: no sun disc there
};

// What the weather does to surfaces and the sky (ENG-F81), set by
// khy::ScriptWeather from khy::WeatherState: wet ground darkens, turns glossy
// and puddles where it is flat; snow lies on faces that point up; clouds cover
// the gradient sky and drift with the wind. All zero: nothing changes.
struct WeatherLook {
    float wetness = 0.0f;           // 0 dry .. 1 soaked
    float snowCover = 0.0f;         // 0 bare .. 1 white
    float clouds = 0.0f;            // 0 clear .. 1 overcast
    glm::vec2 cloudOffset{ 0.0f };  // metres the cloud layer has drifted (x, z)
    float cloudHeight = 1500.0f;    // metres above the camera
    // The living sky: what the clouds are doing, not only where they are.
    float cloudMorph = 0.0f;        // how far their shapes have changed (grows with time and wind, khy::ScriptWeather)
    glm::vec2 wind{ 0.0f };         // the wind at the ground (m/s, x and z): clouds stretch and tear along it
    float flash = 0.0f;             // 0..1 lightning right now: the clouds light up from inside
};

// How alive the sky is, as the game wants it (Lua sky.*, docs/MOODS.md "A living sky").
// Each is a scale, 0 = off, 1 = the engine's look, up to 2 = more. Only what is drawn
// changes. The player's khy::SkyQuality multiplies them again.
struct SkyLife {
    float twinkle = 1.0f;      // stars twinkle (more near the horizon, where there is more air)
    float starColors = 1.0f;   // the spread of star colours (blue-white to red) and brightness: 0 = all alike
    float milkyWay = 1.0f;     // the faint band of the galaxy across a clear night
    float meteors = 1.0f;      // shooting stars: about two a minute at 1, a shower at 15
    float cloudMotion = 1.0f;  // clouds change shape as they drift (faster in wind): 0 = fixed shapes
    float cloudLight = 1.0f;   // sun and moon light through the clouds: lit tops, dark bases, bright edges. 0 = flat
    float cloudShadows = 1.0f; // cloud shadows moving over the ground
    float cloudGlow = 1.0f;    // around sunset the low sun lights the clouds' undersides warm orange to pink. 0 = off
    // How the clouds are drawn: 0 = the flat painted layer (cheap, the engine's look since ENG-F81),
    // up to 1 = volumetric: ray-marched through a real 3D layer, heaped cumulus that light
    // through, dark bases, tall storm towers, shadows cast by the same shapes. Between
    // 0 and 1: volumetric with fewer steps. Neither replaces the other; the game picks.
    float cloudVolume = 0.0f;
    // G398: 1 = the engine's clouds (the flat layer or the volumetric one, as the weather asks) are drawn over the
    // mood's sky picture too. 0 (the default) = only over the gradient sky: a picture brings its own sky, and the
    // Poly Haven "Pure Sky" pictures the moods use have none, so a cloudy weather showed no clouds where they are.
    float cloudsOverPicture = 0.0f;
};

// The player's sky settings (settings.json graphics.skyTwinkle, cloudDetail, cloudShadows, cloudVolume, cloudGlow;
// the Settings menu's SKY rows), each 0 (off) .. 1 (all of it). For slower machines,
// for taste, and for players who are bothered by flicker (twinkle 0 also stops meteors).
struct SkyQuality {
    float twinkle = 1.0f;      // twinkling stars and shooting stars
    float cloudDetail = 1.0f;  // cloud shape changes and their light (steps marched through them): 0 = the flat layer
    float cloudShadows = 1.0f; // cloud shadows on the ground
    float cloudVolume = 1.0f;  // 3D clouds where the game uses them: fewer steps, 0 = the flat layer instead
    float cloudGlow = 1.0f;    // the sunset glow under the clouds, 0 = none
};

// What the sky shader gets: the game's SkyLife times the player's SkyQuality.
SkyLife drawnSkyLife(const SkyLife& game, const SkyQuality& player);

// G398: whether the engine's clouds are drawn with this sky (the gradient always; the mood's picture when the game set
// SkyLife::cloudsOverPicture), and the sky kind the shaders get (lighting.skyZenith.a, sky.frag skyKind): the Kind's number,
// or 3 for a picture with the clouds over it.
bool engineCloudsDrawn(Sky::Kind kind, float cloudsOverPicture);
// The sky kind the shaders get: the Kind's number, or 3 for a picture with the engine's clouds over it (G398).
float skyKindForShader(Sky::Kind kind, float cloudsOverPicture);

// How much of the weather the player wants to see (settings.json graphics.weatherParticles,
// weatherSurfaces, weatherClouds; the Settings menu's WEATHER rows): each 0 (off) .. 1 (all of it).
// Visual only: the weather itself (wetness, temperature, events) runs the same.
struct WeatherQuality {
    float particles = 1.0f; // rain and snow falling on screen: fewer drops, 0 none
    float surfaces = 1.0f;  // wet, puddled and snowy ground: fainter, 0 none
    float clouds = 1.0f;    // the cloud layer: thinner, 0 none
};

// The shader's weather maths on the CPU (engine/shaders/pbr_common.glsl applyWeather,
// engine/shaders/sky.frag clouds), for tests and for games that ask "is it white here".
// `noise` is the shader's 0..1 value noise at that spot; `up` the normal's y.
float snowAmount(float snowCover, float up, float noise);    // 0..1 snow on the surface
float puddleAmount(float wetness, float up, float noise);    // 0..1 standing water
float cloudDensity(float clouds, float noise);               // 0..1 cloud in front of the sky
// How bright a star is right now (engine/shaders/sky.frag starTwinkle): 1 = steady. `t` in seconds,
// `seed` the star's own 0..1 number, `up` the direction's y (low stars twinkle more).
float starTwinkle(float twinkle, float t, float seed, float up);

// Height fog: thicker near the ground, thinning out upward, towards the
// sky's horizon colour (with a warm glow looking into the sun). Analytic
// per pixel (Inigo Quilez, "Better Fog"): no noise, no temporal blending.
struct Fog {
    bool enabled = false;
    float density = 0.01f;       // per metre, at `height`
    float heightFalloff = 0.08f; // per metre above `height`: larger = fog hugs the ground
    float height = 0.0f;         // world y where fog is `density` thick
    float maxOpacity = 1.0f;     // cap, so far mountains don't vanish entirely
    bool colorFromSky = true;    // use the sky's horizon colour
    glm::vec3 color{0.6f, 0.68f, 0.76f}; // when colorFromSky is false (linear)
    float sunScatter = 0.6f;     // how strongly fog glows towards the sun
    float skyDistance = 600.0f;  // metres of air the sky is seen through (0 = all the way to infinity). The fog thickens like 1/elevation towards the
                                 // horizon and is flat below it: to infinity that is a hard line across an empty sky (G387); 600 m removes it
};

// The colour look, applied inside the tone curve. The standard ASC CDL
// (slope, offset, power per channel) plus saturation, the same controls
// film graders use and the "look" stage of AgX (Wrensch's minimal AgX:
// "punchy" and "golden"). All-identity by default (no change).
struct ColorGrade {
    glm::vec3 slope{1.0f};
    glm::vec3 offset{0.0f};
    glm::vec3 power{1.0f};
    float saturation = 1.0f;

    // True when the grade changes nothing.
    bool isIdentity() const {
        return slope == glm::vec3(1.0f) && offset == glm::vec3(0.0f) && power == glm::vec3(1.0f) && saturation == 1.0f;
    }
    // Named looks: "none", "punchy" (more contrast and colour), "golden"
    // (warm, soft), "cool" (blue-green shadows), "faded" (low contrast,
    // lifted blacks). False (and unchanged) for an unknown name.
    static bool preset(const std::string& name, ColorGrade& out);
};

// Order-2 spherical harmonics (9 coefficients per colour channel) of the
// light arriving from every direction: the standard compact way to light
// diffuse surfaces from an environment (Ramamoorthi & Hanrahan, "An
// Efficient Representation for Irradiance Environment Maps", 2001).
// The coefficients stored are already convolved with the cosine lobe and
// divided by pi, so irradiance(n) is the colour a white matte surface
// facing n shows: what Lighting::ambientColor meant for a flat ambient.
struct SkySH {
    std::array<glm::vec3, 9> c{};

    // A constant colour from every direction (the old flat ambient).
    static SkySH constant(const glm::vec3& color);
    // Sky colour `up` above the horizon, `down` below: a hemisphere light.
    static SkySH hemisphere(const glm::vec3& up, const glm::vec3& down);
    // Projects radiance(dir) sampled on a regular grid of directions.
    template <typename Fn>
    static SkySH project(Fn&& radiance, int thetaSteps = 32, int phiSteps = 64);

    // The light that arrives from a direction.
    glm::vec3 irradiance(const glm::vec3& n) const;
    SkySH operator*(float s) const;
};

// The radiance a gradient sky (Sky::Kind::Gradient, no sun disc) sends
// along `dir`: the same function as shaders/sky_common.glsl.
glm::vec3 gradientSkyRadiance(const Sky& sky, const glm::vec3& dir);

// An equirectangular HDR image sky, decoded on the CPU (stb_image, .hdr).
// Also reads a sky cropped below the horizon: an image less than half as
// tall as it is wide covers the top of the sphere, and the last row
// continues down to the nadir (the ground hides it anyway), which halves
// the file size of a "pure sky".
class SkyImage {
public:
    // Nullptr with `error` set when the file can't be read.
    static std::unique_ptr<SkyImage> load(const std::string& path, std::string* error = nullptr);
    // From pixels already in memory (tests; procedural skies).
    SkyImage(uint32_t width, uint32_t height, std::vector<float> rgb);

    // The width of the image.
    uint32_t width() const { return m_width; }
    // The height of the image.
    uint32_t height() const { return m_height; }
    // Rows of the full equirect sphere this image covers (>= height()).
    uint32_t fullHeight() const { return m_width / 2 > m_height ? m_width / 2 : m_height; }
    const std::vector<float>& rgb() const { return m_rgb; } // linear RGB floats, row by row from the top

    // Bilinear sample towards `dir` (y up), before any yaw or intensity.
    glm::vec3 sample(const glm::vec3& dir) const;

    // Loads once per path and keeps it: moods, the renderer and every
    // view share one decoded copy. Thread safe.
    static std::shared_ptr<const SkyImage> cached(const std::string& path, std::string* error = nullptr);

    // Measurements used to fit the rest of the scene to the picture.
    struct Analysis {
        float normalise = 1.0f;       // scale that brings the sky's average above the horizon (sun left out) to 0.7
        glm::vec3 zenith{0.0f}, horizon{0.0f}, ground{0.0f}; // average colours (after `normalise`): above 50 degrees, 3 to 15, below 0
        glm::vec3 sunDirection{0.0f, 1.0f, 0.0f}; // towards the brightest spot (before yaw)
        float sunElevationDegrees = 90.0f;
        glm::vec3 sunColor{1.0f};     // normalised colour of the brightest spot
        bool hasSun = false;          // a clear bright spot stands out
        float sunClamp = 1e30f;       // texels brighter than this (before `normalise`) are the sun: left out of averages
    };
    // Worked out once, when the image is made.
    const Analysis& analysis() const { return m_analysis; }

    // The same image resampled to width x (width/2), full sphere, RGBA
    // half floats ready for the GPU (see khy::SkyRenderer).
    std::vector<uint16_t> toHalfRgba(float scale) const;

private:
    glm::vec3 texel(int x, int y) const; // one pixel (x wraps, y clamped)
    Analysis analyse() const;            // works out analysis() from the pixels
    uint32_t m_width = 0, m_height = 0;
    std::vector<float> m_rgb;
    Analysis m_analysis;
};

// Turns a direction about the vertical axis by `degrees` (counter-
// clockwise seen from above), the way Sky::yawDegrees turns an image sky.
glm::vec3 rotateYaw(const glm::vec3& v, float degrees);

class EnvMap; // khy/EnvMap.h

// Everything the GPU needs about the sky, worked out from khy::Sky and
// khy::Fog: an image sky's colours measured, the ambient light projected
// to spherical harmonics, the fog colour chosen. khy::SkyResolver makes
// it and caches the slow parts.
struct SkyEnvironment {
    Sky::Kind kind = Sky::Kind::None;
    glm::vec3 zenith{0.0f}, horizon{0.0f}, ground{0.0f};
    float horizonFalloff = 2.0f;
    float yawRadians = 0.0f;
    float imageScale = 1.0f;       // normalise x intensity
    glm::vec3 sunDisc{0.0f};       // colour x disc intensity (gradient skies)
    float sunCosRadius = 1.0f;
    glm::vec3 sunGlow{0.0f};
    glm::vec3 fogColor{0.0f};
    SkySH ambient;                 // what lit surfaces are filled with
    glm::vec3 ambientAverage{0.0f}; // its average, for shaders that want one colour
    std::shared_ptr<const SkyImage> image; // set when kind == Image
    std::shared_ptr<const EnvMap> reflections; // the fill light prefiltered for reflections; null when the ambient is flat
};

// The light a sky fills the scene with, as a function of direction: the sky
// without its sun, times ambientStrength, keeping ambientSaturation of its
// colour. Copyable, so a worker can prefilter it (SkyResolver).
struct SkyFill {
    Sky sky;
    std::shared_ptr<const SkyImage> image; // null: the gradient
    float cap = 0.0f, scale = 1.0f, keep = 1.0f;
    glm::vec3 operator()(const glm::vec3& dir) const;
};

// Works out what the sky looks like from its settings.
class SkyResolver {
public:
    SkyResolver();
    ~SkyResolver();
    SkyResolver(const SkyResolver&) = delete;
    SkyResolver& operator=(const SkyResolver&) = delete;

    // `flatAmbient` is Lighting::ambientColor, used when the sky doesn't
    // light the scene. Image load failures are logged once per path and
    // fall back to the gradient. When only the sky's colours change, the
    // reflections are rebuilt on a worker and swapped in by a later call
    // (KHY_SKY_ASYNC=0: always here, as before).
    const SkyEnvironment& resolve(const Sky& sky, const Fog& fog, const glm::vec3& flatAmbient);
    // Waits for reflections being built on the worker and takes them (tests, screenshots).
    void finish();
    [[nodiscard]] bool building() const;          // reflections are being built (or waiting to be)
    void setAsync(bool on) { m_async = on; }      // false: build them in resolve() itself (KHY_SKY_ASYNC=0)

    // How many times resolve() built the sky again (for tests and the log).
    unsigned rebuilds() const { return m_rebuilds; }

private:
    void startJob();         // the newest waiting sky goes to the worker (one job at a time)
    void collect(bool wait); // takes a finished job's reflections (`wait`: waits for it)

    std::future<std::shared_ptr<const EnvMap>> m_job;
    std::unique_ptr<SkyFill> m_wanted; // the newest sky waiting for the worker
    uint64_t m_generation = 0, m_jobGeneration = 0;
    bool m_async = true;
    Sky::Kind m_lastKind = Sky::Kind::None;
    std::shared_ptr<const SkyImage> m_lastImage;
    SkyEnvironment m_env;
    bool m_valid = false;
    Sky m_lastSky;
    Fog m_lastFog;
    glm::vec3 m_lastAmbient{-1.0f};
    unsigned m_rebuilds = 0; // how many times resolve() built the sky again (logged: first 10, then every 200th)
    std::string m_failedImage;
    unsigned m_lateFiles = 0; // khy::lateFilesArrived() at the last try: a web export's skies come after the start
};

// Direction <-> equirect coordinates, shared with shaders/sky_common.glsl:
// u = 0.5 + atan(x, -z) / 2pi, v = acos(y) / pi.
glm::vec2 equirectUv(const glm::vec3& dir);
glm::vec3 equirectDir(const glm::vec2& uv); // (and back)

// ---------------------------------------------------------------- inline

// Projects the light a function gives from every direction.
template <typename Fn>
SkySH SkySH::project(Fn&& radiance, int thetaSteps, int phiSteps) {
    // Plain Riemann sum over the sphere, weighted by each cell's solid
    // angle. Basis constants from Ramamoorthi & Hanrahan (2001), eq. 3.
    std::array<glm::vec3, 9> L{};
    const float pi = 3.14159265358979f;
    float total = 0.0f;
    for (int t = 0; t < thetaSteps; ++t) {
        const float theta = (static_cast<float>(t) + 0.5f) * pi / static_cast<float>(thetaSteps);
        const float dOmega = std::sin(theta) * (pi / static_cast<float>(thetaSteps)) * (2.0f * pi / static_cast<float>(phiSteps));
        for (int p = 0; p < phiSteps; ++p) {
            const float phi = (static_cast<float>(p) + 0.5f) * 2.0f * pi / static_cast<float>(phiSteps);
            const glm::vec3 d(std::sin(theta) * std::cos(phi), std::cos(theta), std::sin(theta) * std::sin(phi)); // the cell's direction
            const glm::vec3 r = radiance(d) * dOmega;
            L[0] += r * 0.282095f;
            L[1] += r * (0.488603f * d.y);
            L[2] += r * (0.488603f * d.z);
            L[3] += r * (0.488603f * d.x);
            L[4] += r * (1.092548f * d.x * d.y);
            L[5] += r * (1.092548f * d.y * d.z);
            L[6] += r * (0.315392f * (3.0f * d.z * d.z - 1.0f));
            L[7] += r * (1.092548f * d.x * d.z);
            L[8] += r * (0.546274f * (d.x * d.x - d.y * d.y));
            total += dOmega;
        }
    }
    // Correct the sum's small solid-angle error, then convolve with the
    // clamped cosine (A0 = pi, A1 = 2pi/3, A2 = pi/4) and divide by pi.
    const float fix = 4.0f * pi / total;
    const float a[9] = { 1.0f, 2.0f / 3.0f, 2.0f / 3.0f, 2.0f / 3.0f, 0.25f, 0.25f, 0.25f, 0.25f, 0.25f };
    SkySH out;
    for (int i = 0; i < 9; ++i) out.c[static_cast<size_t>(i)] = L[static_cast<size_t>(i)] * fix * a[i];
    return out;
}

} // namespace khy
