#pragma once

#include "khy/Ocean.h"

#include <glm/glm.hpp>

#include <cstdint>
#include <string>
#include <vector>

namespace khy {

// A surf spot's waves (G369): the open sea's Gerstner swell (khy/Ocean.h) plus breaking waves that come in sets,
// stand up over a reef or sandbar and peel along their crest. Everything is a pure function of the time, so every
// player computes the same wave from the shared clock (NetClient::serverNow, Lua net.time) and nothing about the
// waves is sent over the network. The parameters are a data file (<game>/surf/<name>.surf.json) the editor edits
// (View > Surf spot); the barrel and the lip are drawn by a separate layer (G370) from face(), because a height
// field cannot fold over itself.
//
//   khy::SurfSpot spot;
//   spot.loadJson("games/surf/surf/reef.surf.json");
//   khy::SurfWaves waves(spot);
//   float h = waves.height({x, z}, net.time);
//   khy::SurfFace f = waves.face({x, z}, t);    // on a face? how steep, where the peel is, broken?

// One breaking wave's place in the schedule and its own size (from the spot's seed and its number).
struct SurfCrest {
    int64_t index = 0;    // which wave since the clock's 0 (the same number on every machine)
    double born = 0.0;    // s: when its crest was at startDistance
    float height = 0.0f;  // m: its face height where it breaks (before the taper at the crest's ends)
    float travelled = 0.0f; // m: from startDistance towards the beach, now
    double breaksAt = 0.0;  // s: when its crest reaches breakDistance and the peel starts
};

// The breaking part of a surf spot. Distances are along the waves' travel (towards the beach) from the spot's
// origin; "along the crest" is sideways, + to the right looking at the beach.
struct SurfBreak {
    glm::vec2 origin{ 0.0f };     // world x, z of the peak: where the first wave of a set starts breaking
    float direction = 0.0f;       // radians: the way the waves travel (towards the beach), from +x towards +z
    float period = 11.0f;         // s between the waves of a set
    int setSize = 4;              // waves in a set
    float lull = 35.0f;           // s of flat water between sets
    float height = 1.6f;          // m: a wave's face height at the break
    float heightSpread = 0.2f;    // 0..1: each wave is up to this share bigger or smaller (from the seed)
    float bigLast = 0.15f;        // the set builds: the last wave is this share bigger than the first
    float speed = 6.0f;           // m/s the crest travels (shallow water: about sqrt(g * depth))
    float width = 14.0f;          // m: how long the wave is front to back (its back slope; the face is steeper)
    float startDistance = -70.0f; // m: where a wave rises out of the swell (seaward of the peak: negative)
    float breakDistance = 0.0f;   // m: where it stands up fully and pitches
    float endDistance = 60.0f;    // m: where the whitewater has run out on the beach
    float standUp = 0.75f;        // 0..1: how much steeper the face gets than the back as it stands up
    float peelAngle = 45.0f;      // degrees between the crest and the peel line: small = closes out fast, big = slow, makeable
    int peelSide = 1;             // +1 peels to the right (looking at the beach, a left-hander for the surfer), -1 to the left
    float crestLength = 90.0f;    // m: how far along the crest it peels before it fades
    float shoulder = 25.0f;       // m: the unbroken crest ahead of the peel that already stands (rideable shoulder)
    float whitewater = 0.45f;     // share of the face height the broken wave keeps as a rolling bore
    float whitewaterFade = 30.0f; // m behind the break over which the bore halves
    float lipCurl = 0.45f;        // how far the lip is thrown: 2 x this x the wave's height ahead of the top (big: a round, open barrel)
    float faceWall = 0.7f;        // 0..1: how much of the face under a thrown lip stands up into a wall
    float spray = 1.0f;           // how much spray flies off the lip and where it lands (0 none .. 3)
    uint32_t seed = 1;            // the sizes' randomness: the same seed is the same waves everywhere

    // The peel line's speed along the crest, m/s.
    float peelSpeed() const;
    // One set and its lull, s.
    float cycle() const { return float(setSize) * period + lull; }
};

// A surf spot: the swell and the break, the file the editor edits.
struct SurfSpot {
    std::string name = "spot";
    float seaLevel = 0.0f;
    std::vector<GerstnerWave> swell; // up to OceanWaves::kMaxWaves; empty = calm between the breakers
    SurfBreak brk;

    // A gentle swell for a new spot, running with the break.
    static SurfSpot standard();
    bool loadJson(const std::string& path, std::string* why = nullptr);
    bool saveJson(const std::string& path, std::string* why = nullptr) const;
    std::string toJson() const;
    bool fromJson(const std::string& text, std::string* why = nullptr);
};

// What a point on the water is doing (for the surfer, the camera, the barrel layer, foam).
struct SurfFace {
    float height = 0.0f;     // m: the water's height there (swell + breakers)
    glm::vec3 normal{ 0.0f, 1.0f, 0.0f };
    glm::vec3 flow{ 0.0f };  // m/s: the water's own movement (pushes a board)
    int64_t wave = -1;       // the breaking wave whose face this is (-1: none near)
    float waveHeight = 0.0f; // m: that wave's height here (after the taper)
    float steepness = 0.0f;  // 0 flat .. 1 vertical: the face's slope
    float stage = 0.0f;      // 0 rising, 1 pitching (at the break line), above 1 broken here
    float toPeel = 0.0f;     // m along the crest from here to the peel: + still unbroken (the shoulder), - already broken
    bool onFace = false;     // in front of the crest, on its slope
    bool broken = false;     // whitewater here
    float lip = 0.0f;        // 0..1: how far the lip is thrown out here (G370 draws the barrel from it)
};

// A surf spot's waves as a pure function of the shared clock: heights, faces and crests at any time.
class SurfWaves {
public:
    // The waves of a surf spot.
    explicit SurfWaves(const SurfSpot& spot = SurfSpot::standard());
    // The spot in use.
    const SurfSpot& spot() const { return m_spot; }
    // Swaps the spot (the editor's live edits).
    void setSpot(const SurfSpot& spot);

    // The breaking waves alive at time t (seen from the shared clock), seaward first.
    void crests(double t, std::vector<SurfCrest>& out) const;
    // Wave number n of the schedule.
    SurfCrest crest(int64_t n, double t) const;

    // The water's height at (x, z) at time t: swell and breakers.
    float height(const glm::vec2& xz, double t) const;
    // Everything about the water at (x, z) at time t (khy::SurfFace).
    SurfFace face(const glm::vec2& xz, double t) const;

    // The breakers alone, without the swell (what the barrel layer and tests look at).
    float breakerHeight(const glm::vec2& xz, double t) const;
    // One breaker's height at a point given in its own frame: `along` the travel from the spot's origin, `side` along
    // the crest (+ right looking at the beach); its stage, distance to the peel and lip there (khy/SurfBreakers.h
    // builds the barrel from these).
    float crestProfile(const SurfCrest& c, float along, float side, double t, float* stage = nullptr, float* toPeel = nullptr, float* lip = nullptr) const;
    // The waves' travel direction and the crest's direction (x, z), unit length.
    glm::vec2 travel() const { return m_dir; }
    // The direction along the crests, sideways to travel().
    glm::vec2 across() const { return m_side; }

private:
    // A point in the spot's own axes: along the travel and to the side.
    struct Local { float along, side; };
    // A world x z point in the spot's own axes.
    Local local(const glm::vec2& xz) const;
    // The height of one crest at a point and time, with how far it has broken (stage), to the peel and its lip.
    float profile(const SurfCrest& c, const Local& p, double t, float* stage, float* toPeel, float* lip) const;
    // The size of wave n of the set (sets grow and fall).
    float waveSize(int64_t n) const;
    SurfSpot m_spot;
    OceanWaves m_swell;
    glm::vec2 m_dir{ 1.0f, 0.0f }, m_side{ 0.0f, 1.0f };
};

} // namespace khy
