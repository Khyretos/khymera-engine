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

#include "TownKit.h"

#include <memory>
#include <string>
#include <vector>

namespace kke_crowd {

kke::gen::Generator cityGenerator();

// The kit pieces of the last few towns this generator made, by the layout's command (task 165b).
// The layout carries the buildings only as markers (kit.wall at a place); a demo that dresses them
// with the real pieces (TownDresser) needs each piece's variant, style, size and facade kit too:
//   city.kit(layout.command)  (the worlds demo's city scene)
// nullptr when no town with that command was made lately (the last 3 are kept).
std::shared_ptr<const std::vector<KitPiece>> recentCityKit(const std::string& command);
inline void registerCityGenerator(kke::gen::Registry& registry) { registry.add(cityGenerator()); }

} // namespace kke_crowd
