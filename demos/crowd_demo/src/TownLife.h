#pragma once

// The crowd demo's town as khy::LifeSim sees it (docs/LIVING_TOWN.md): every
// place TownLayout built, with a name, opening hours and the jobs it offers.
// The town's rules of life are here, in one table each, so they are easy to
// change: who works where, from when to when, on which days.

#include "TownLayout.h"

#include "khy/Application.h"
#include "khy/LifeSim.h"

#include <cstdint>
#include <vector>

namespace khy {
class CrowdTown;
}

namespace khy_crowd {

struct TownLife {
    std::vector<khy::LifePlace> places;
    std::vector<khy::LifeJobSlot> jobs;
};

// `town` has the layout's map (its doors become walkway nodes).
TownLife makeTownLife(const TownLayout& layout, const khy::CrowdTown& town, uint64_t seed);

// Is it dark enough for the street lamps and the flats' evening lights? `key` is the scene's key light
// (lights[0]); `keyIsMoon` says it is the moon now (khy::NightSky::keyIsMoon). A sun under about ten
// degrees is dark; so is any moon, however high it rides (task 133d: read as a sun, the moon at 25
// degrees and up kept every street lamp off all night).
bool townIsDark(const khy::Light& key, bool keyIsMoon);

// A closed shop's window display, as a share of its open light (task 133d: the shop fronts stay lit
// in the evening, as on a real high street, until kShopWindowsOff).
inline constexpr float kShopWindowLight = 0.35f;
inline constexpr float kShopWindowsOff = 23.5f;

// How bright place `p`'s shop light is at `hour` (0 off .. 1 open): full from half an hour before it
// opens to half an hour after it closes (the staff are in), then its window display till
// kShopWindowsOff, then off until the morning. A place without hours (opens == closes) stays lit.
float shopLight(const khy::LifePlace& p, float hour);

// Is place `p` open at `hour` (with its staff in)? A place without hours is always open.
bool placeOpen(const khy::LifePlace& p, float hour);

// Each light's own colour, brightness and reach before the panel's brightness, and whether it fades with
// the square of the distance (khy::Light::inverseSquare).
//
// Task 133f: street lamps fade with distance, as real light does. With only the range's window
// ((1 - (d/range)^4)^2) a lamp lit everything in its 9 m reach almost evenly and stopped at the edge: the
// lamps stand 15 m apart and 4.5 m from the shop fronts, so each lit a round pool on the wall and the
// pavement, and between two pools lay a dark diamond. Seen at an angle the diamonds read as broad dark
// diagonal bands across the shop fronts (133d, 133e). They were never shadows: they stay with every
// shadow off. Fading by 1 / (1 + d^2) out to 12 m, the pools grade into each other: the wall between two
// lamps keeps about a sixth of the light under one instead of none, with no edge, and the street still
// goes brighter under each lamp and dimmer between (at a 12 m window without the fade it was one evenly
// lit street, task 133d). 12 m, not more: a ground pixel by the street walks about 3.3 lamps instead of
// 2 (14 m: 4.4, for a fifth instead of a sixth). 80 keeps the pavement under a lamp near what 4 at 9 m
// gave (1.8 against 2.4).
// KHY_TOWN_LAMP_FADE=0 (the panel's "Lamps fade with distance") brings back the old pools to compare.
struct LampLook {
    glm::vec3 colour;
    float intensity;
    float range;
    bool inverseSquare = false;
};
LampLook lampLook(TownLamp::Kind k, bool fade);

// Task 133i: a shop's light, which has no shadows away from the camera, stays in its room
// (roomLightBox) and kShopSpill metres out over the pavement in front of its window, kShopSpillDown
// under its floor (the pavement's top). 4.5 m: about where its 7 m reach fades out on the pavement
// anyway (from a bulb 2.55 m up and 2.4 m back from the glass), so the pool on the pavement ends as it
// did, and as it does when the shop's light casts shadows (then the window's opening shapes it).
inline constexpr float kShopSpill = 4.5f;
inline constexpr float kShopSpillDown = 0.3f;

} // namespace khy_crowd
