#pragma once
// The crowd demo's town as a world generator (task 170, kke/Gen.h, docs/WORLD_GENERATORS.md):
//
//   ./kke gen city --seed 7 --blocks 6
//
// The same buildTown() the demo runs (TownLayout.h), behind the generator brick: its options
// become the parameter schema, its pieces placements, its doors, lamps and kit pieces markers,
// its checks (TownValidate.h) the layout's stats. Registered by the kke_gen tool and the tests;
// the demo itself keeps calling buildTown() directly.
#include "kke/Gen.h"

namespace kke_crowd {

kke::gen::Generator cityGenerator();
inline void registerCityGenerator(kke::gen::Registry& registry) { registry.add(cityGenerator()); }

} // namespace kke_crowd
