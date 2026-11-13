#pragma once

// The crowd demo's town as kke::LifeSim sees it (docs/LIVING_TOWN.md): every
// place TownLayout built, with a name, opening hours and the jobs it offers.
// The town's rules of life are here, in one table each, so they are easy to
// change: who works where, from when to when, on which days.

#include "TownLayout.h"

#include "kke/Application.h"
#include "kke/LifeSim.h"

#include <cstdint>
#include <vector>

namespace kke {
class CrowdTown;
}

namespace kke_crowd {

struct TownLife {
    std::vector<kke::LifePlace> places;
    std::vector<kke::LifeJobSlot> jobs;
};

// `town` has the layout's map (its doors become walkway nodes).
TownLife makeTownLife(const TownLayout& layout, const kke::CrowdTown& town, uint64_t seed);

// Is it dark enough for the street lamps and the flats' evening lights? `key` is the scene's key light
// (lights[0]); `keyIsMoon` says it is the moon now (kke::NightSky::keyIsMoon). A sun under about ten
// degrees is dark; so is any moon, however high it rides (task 133d: read as a sun, the moon at 25
// degrees and up kept every street lamp off all night).
bool townIsDark(const kke::Light& key, bool keyIsMoon);

// A closed shop's window display, as a share of its open light (task 133d: the shop fronts stay lit
// in the evening, as on a real high street, until kShopWindowsOff).
inline constexpr float kShopWindowLight = 0.35f;
inline constexpr float kShopWindowsOff = 23.5f;

// How bright place `p`'s shop light is at `hour` (0 off .. 1 open): full from half an hour before it
// opens to half an hour after it closes (the staff are in), then its window display till
// kShopWindowsOff, then off until the morning. A place without hours (opens == closes) stays lit.
float shopLight(const kke::LifePlace& p, float hour);

// Is place `p` open at `hour` (with its staff in)? A place without hours is always open.
bool placeOpen(const kke::LifePlace& p, float hour);

} // namespace kke_crowd
