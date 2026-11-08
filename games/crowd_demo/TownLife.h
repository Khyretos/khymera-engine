#pragma once

// The crowd demo's town as kke::LifeSim sees it (docs/LIVING_TOWN.md): every
// place TownLayout built, with a name, opening hours and the jobs it offers.
// The town's rules of life are here, in one table each, so they are easy to
// change: who works where, from when to when, on which days.

#include "TownLayout.h"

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

} // namespace kke_crowd
