#pragma once

// The town's street pieces by kit tag (task 171, docs/KITS.md): the roads, pavements, lamps,
// bins, trees and park things TownLayout puts down are asked of POLYGON_City's kit
// (assets/kits/POLYGON_City_SourceFiles.kit.json) by role and tag, not by file name. Each thing
// also keeps the name task 133 used, which stands in when the pack has no kit file (and which
// tests/test_kit.cpp holds the kit's answer to, so the town stays the same).

#include <string>

namespace kke_crowd {

enum class CityThing : unsigned char {
    Road, RoadBare, Crossing, Sidewalk,
    Tree1, Tree2, Tree3,
    StreetLamp, PostLamp, CrossLights,
    Bin1, Bin2, Hydrant, Mailbox, BusStop, ParkBench,
    Planter1, Planter2, PotPlant1, PotPlant2, HotdogStand, PicnicTable,
    OfficeSquare, OfficeSquareRoof, OfficeOld, CityHall,
    Count
};

// The piece's file name: the kit's pick, else the built-in name.
const std::string& cityPiece(CityThing thing);
// The name task 133 used (what the kit's pick is checked against).
const char* cityBuiltIn(CityThing thing);
// What the thing asks the kit, for a person ("road, crossing").
std::string cityWant(CityThing thing);
// How many things the kit answered (the rest use their built-in name), and the kit's pack ("" none).
int cityKitPicks(std::string* pack = nullptr);

} // namespace kke_crowd
