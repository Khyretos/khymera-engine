#pragma once

// The crowd demo's town (games/crowd_demo/README.md): a grid of city blocks
// in POLYGON City pieces, the pavements people walk, the crossings they wait
// at and the places they stop. Pure data, no GPU: CrowdDemoModule places the
// pieces with ModelModule and hands the map and spots to kke::CrowdTown.
//
// Every block is 6 x 6 tiles of 5 m (the pack's road and pavement tiles):
// a ring of pavement round 4 x 4 tiles of shops, an office tower, the city
// hall, a park or the plaza. Roads between blocks are two tiles wide.

#include "kke/BigCrowd.h"
#include "kke/LifeSim.h"

#include <glm/glm.hpp>

#include <cstdint>
#include <string>
#include <vector>

namespace kke_crowd {

struct TownPiece {
    std::string model;     // the pack's name, e.g. "SM_Env_Road_01"
    glm::vec3 pos{ 0.0f }; // where its footprint's middle goes, bottom at pos.y
    float yaw = 0.0f;      // degrees
    float scale = 1.0f;    // times the pack's own (cm-sized source files: 100)
    bool stretch = false;  // a tile: scaled to fill exactly tile x tile metres
    int stackOn = -1;      // >= 0: on top of that piece (pos.y is ignored; floors of a building)
    glm::vec3 nudge{ 0.0f }; // moved this much after placing (a stacked floor off its base's middle)
    bool keepPivot = false; // placed by its own pivot, not its bounds (parts made to sit on another: the walk light on its pole)
    float fitHeight = 0.0f; // > 0: scaled evenly to this height in metres (a piece from another pack, whatever its units)
    // When `model` isn't installed: this one instead, `fallbackScale` times, `fallbackLift` metres higher.
    std::string fallback;
    float fallbackScale = 1.0f;
    float fallbackLift = 0.0f;
    // A furnished building's walls (a shop and the flats over it): hidden in the walls-off view.
    bool shell = false;
    // A shops block's middle (a column of shop and flats with nothing inside): it stands right behind
    // the furnished shops, so the walls-off view hides it too, or it fills the gap the shop left.
    bool behind = false;
};

// A crossing's walk light: a lens lit red or green as its crossing's light (kke::CrowdTown::lightGreen).
struct TownSignal {
    glm::vec3 pos{ 0.0f }; // the lens's middle, on the light box's face
    float yaw = 0.0f;      // degrees, as TownPiece: the lens faces its local +z
    int group = 0;         // the crossings it shows
};

// A building or an open space people go to (kke::LifeSim, TownLife.h): what it is and where its
// door is on the pavement. Its name, hours and jobs are TownLife's.
struct TownPlace {
    kke::LifePlaceKind kind = kke::LifePlaceKind::Home;
    glm::vec3 door{ 0.0f };   // on the pavement's walking line in front of it
    int homes = 0;            // Home: households in the flats over it
    int post = -1;            // a spot its outdoor worker stands at (the busker's pitch, behind the stand)
    std::vector<int> seats;   // spots people there take (benches, tables, the audience, the queue)
    bool interior = false;    // furnished (Interiors.h): its people are seen inside, at `seats` and `post`
    int block = 0;            // which block (for names: "Flats 7B")
};

struct TownLayout {
    std::vector<TownPiece> pieces;
    kke::CrowdWalkMap map;
    std::vector<kke::CrowdSpot> spots;
    std::vector<TownSignal> signals;
    std::vector<TownPlace> places;
    float extent = 0.0f;   // the town's side, metres (centred on 0)
    float pavementY = 0.0f;
    // A few points along the streets for the street-level camera (pavement height + 1.7 m).
    std::vector<glm::vec3> streetPath;
    glm::vec3 plaza{ 0.0f }; // the plaza's middle
};

struct TownOptions {
    int blocks = 5;          // blocks per side
    float tile = 5.0f;       // the pack's tile size
    uint64_t seed = 11;      // which shop where, how many floors
};

TownLayout buildTown(const TownOptions& options);

} // namespace kke_crowd
