#pragma once

#include "khy/ImpactSynth.h"

#include <glm/glm.hpp>

#include <cstdint>
#include <functional>
#include <vector>

namespace khy {

// Ray-traced room acoustics (docs/AUDIO.md "Reverb and openings"): what the
// listener's surroundings sound like, measured with a few dozen rays the
// way WhoStoleMyCoffee/raytraced-audio (MIT) does it in Godot: rays that
// hit something close all around mean a small, live room; level rays that
// escape, or pass a wall their neighbours hit, are openings (doors,
// windows), and sounds from outside come in through them; nothing overhead
// means outdoors, where there is next to no reverb whatever the ground is
// made of. The walls' distances give the echoes. Pure logic with a ray
// callback (Jolt in the engine, a fake in tests/test_room_acoustics.cpp).

// What one acoustic ray found: whether it hit, how far and what material.
struct AcousticRay {
    bool hit = false;        // false: it escaped
    float distance = 0.0f;   // m to the hit
    uint32_t material = 0;   // AudioMaterialTable id of what was hit
    glm::vec3 normal{0.0f, 1.0f, 0.0f}; // of the surface hit: floors aren't walls
};
// Casts one ray for probeRoom (AudioModule: a ray into the physics world).
using AcousticRayFn = std::function<AcousticRay(const glm::vec3& from, const glm::vec3& dir, float maxDistance)>;

// A way out of the listener's room found by the level ring of rays: a ray
// that escaped, or one that went through a gap in the wall its neighbours
// hit (a door into the next room).
struct RoomOpening {
    glm::vec3 dir{0.0f};  // unit, level
    float through = 0.0f; // m from the listener to where it passes the walls (0: out in the open)
    float reach = 0.0f;   // m it stays free (settings.maxDistance when it escaped)
};

// One ray of the level ring, kept for echoes.
struct RoomSample {
    glm::vec3 dir{0.0f}; // unit, level
    AcousticRay ray;     // what it hit
};

// What the listener's surroundings are like: enclosure, size and how much they absorb.
struct RoomAcoustics {
    float enclosure = 0.0f;     // 0..1, share of all rays that hit something
    float walls = 0.0f;         // 0..1, share of the level ring that hit a wall (not an opening)
    float ceiling = 0.0f;       // 0..1, share of the upward rays that hit (a roof)
    float meanDistance = 0.0f;  // m, average distance of the hits (room size)
    float absorption = 1.0f;    // average per-bounce absorption; an escaping ray counts as 1
    float surfaceAbsorption = 0.0f; // average absorption of what the rays hit (hard or soft room)
    float rt60 = 0.0f;          // s, time for the reverb to die away by 60 dB
    float wet = 0.0f;           // 0..~0.5, reverb level
    float damping = 0.3f;       // 0..1, how fast the tail loses its highs (soft rooms: more)
    float preDelay = 0.0f;      // s, before the first reflections
    float openness = 0.0f;      // 0..1, share of the level ring that found a way out
    float ceilingHeight = 0.0f; // m above the listener (0: none found)
    uint32_t ceilingMaterial = 0; // AudioMaterialTable id of the ceiling
    glm::vec3 openingDir{0.0f}; // unit, the average way out (0 if none)
    std::vector<RoomOpening> openings; // every way out found
    std::vector<RoomSample> ring;      // the level ring's rays, for echoes
};

// How to probe a room: how many rays and how far.
struct RoomProbeSettings {
    int rays = 32;               // spread evenly over the sphere: size, roof, absorption
    int ringRays = 24;           // level, at ear height: walls, openings, echoes (never hit a flat floor)
    float maxDistance = 30.0f;   // m; a ray that goes further escaped
    float minAbsorption = 0.12f; // real rooms have furniture and people: never a perfect echo chamber
    // Radians both ray sets are turned about the vertical. Turning each
    // probe a little (AudioModule uses the golden angle) makes successive
    // probes look between each other's rays: a door narrower than the
    // gap between two rays is found within a few probes.
    float rotation = 0.0f;
    float openingDepth = 0.5f;   // m a ray must go past its neighbours' wall to count as a way through it
};

// Evenly spread unit directions (a Fibonacci sphere): same set every time.
std::vector<glm::vec3> fibonacciSphere(int count);

// Works out the room around a point by casting rays.
RoomAcoustics probeRoom(const glm::vec3& at, const AcousticRayFn& ray, const AudioMaterialTable& materials,
                        const RoomProbeSettings& settings = {});

// An echo off one wall: from `dir` (unit, world), `delay` s after the
// sound, `gain` relative to it.
struct EchoTap {
    glm::vec3 dir{0.0f};  // unit, world
    float delay = 0.0f;   // s after the sound
    float gain = 0.0f;    // relative to the sound
};

// Probes over time -> the room the listener is in, steady. Each probe is
// only a few rays, turned a little from the last (RoomProbeSettings::
// rotation); the tracker blends the numbers so the reverb doesn't wobble,
// remembers openings from the last few probes (a narrow door seen once
// stays found), and keeps the distance to the walls in each of `bins`
// directions for echoes. Moving further than snapDistance between probes
// (a teleport, a respawn) starts over instead of blending.
class RoomTracker {
public:
    struct Settings {
        float blend = 0.4f;        // share of a new probe in the result
        float snapDistance = 2.0f; // m
        int openingMemory = 6;     // probes an opening is remembered for
        int bins = 24;             // echo directions around the listener
    };
    RoomTracker() : RoomTracker(Settings{}) {} // the default Settings
    explicit RoomTracker(const Settings& s);   // starts with no room (reset)
    // Moves the room tracking forward with a new probe.
    void update(const glm::vec3& listener, const RoomAcoustics& probe, const AudioMaterialTable& materials);
    // Forgets the room.
    void reset();
    // The room now.
    const RoomAcoustics& room() const { return m_room; }
    // The strongest distinct echoes: one per wall (bins with delays within
    // 4 ms merge), plus the ceiling. Gains fall with the extra path (there
    // and back) and the surface's absorption. At most `maxTaps`.
    std::vector<EchoTap> echoes(int maxTaps, const AudioMaterialTable& materials) const;

    Settings settings; // may be changed between updates

private:
    // What lies in one echo direction around the listener.
    struct Bin {
        bool hit = false;          // a wall there
        float distance = 0.0f;     // m to it
        uint32_t material = 0;     // what it is made of
        int age = 1 << 20;         // probes since a ray last landed here
    };
    struct Remembered { RoomOpening opening; int age; }; // an opening and the probes since it was seen
    RoomAcoustics m_room;             // room()
    bool m_have = false;              // a probe has come in since reset
    glm::vec3 m_at{0.0f};             // where the last probe was
    std::vector<Bin> m_bins;          // settings.bins directions (at least 4)
    std::vector<Remembered> m_openings; // openings of the last few probes
};

// A Freeverb-style reverb (Jezar's public-domain algorithm): per channel 8
// damped feedback combs in parallel, then 4 all-passes in series, the right
// channel's delays spread a little for width. Each comb's feedback is set
// from the room's RT60 (g = 10^(-3 d / RT60)), so the tail lasts as long as
// the room says. Mono send in, stereo wet added to the output.
class Reverb {
public:
    explicit Reverb(int sampleRate = 48000); // delay lengths for this rate (8000 at least)
    // Targets; the reverb glides to them over a block (no zipper noise).
    void setRoom(float rt60, float damping, float wet, float preDelay);
    // `in`: the mono send, `frames` samples. Adds the wet stereo signal to
    // `out` (interleaved L R).
    void process(const float* in, float* out, int frames);
    void clear();                              // silences the tail (every delay line to 0)
    float wet() const { return m_wet; }        // the wet level now (gliding to the target)

private:
    // A damped feedback comb filter.
    struct Comb {
        std::vector<float> buf;  // the delay line
        size_t idx = 0;          // where it reads and writes
        float store = 0.0f, feedback = 0.0f; // the damping filter's last value; gain per pass
    };
    // An all-pass filter: smears the echoes without colouring them.
    struct AllPass {
        std::vector<float> buf;  // the delay line
        size_t idx = 0;          // where it reads and writes
    };
    void updateFeedback();       // each comb's gain from m_rt60: g = 10^(-3 d / RT60), at most 0.985
    int m_rate;                  // samples a second
    Comb m_comb[2][8];           // per channel
    AllPass m_allpass[2][4];     // per channel
    std::vector<float> m_pre;     // pre-delay ring
    size_t m_preIdx = 0;
    float m_rt60 = 0.5f, m_damp = 0.3f, m_wet = 0.0f, m_preDelay = 0.0f; // now
    float m_targetRt60 = 0.5f, m_targetDamp = 0.3f, m_targetWet = 0.0f, m_targetPre = 0.0f; // setRoom()
};

} // namespace khy
