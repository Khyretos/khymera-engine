#pragma once

// The crowd demo's world (demos/crowd_demo/README.md "World"): the big crowd's
// square with a world round it, built from whatever asset packs are installed.
// A ring road and pavement round the square, four districts of buildings
// facing it (city, sci-fi, fantasy, country: each from its own packs, the
// city's when a district has none), lamps, benches, bins and parked cars,
// nature to the horizon beyond, and things standing in the crowd (fountains,
// statues, stalls, trees) that people walk round (BigCrowdModule::Plane::obstacles).
//
// Pure data and no GPU: the module loads each candidate, keeps the ones whose
// size fits their role (worldSizeFits), and hands their sizes to layoutWorld.

#include "khy/AssetCatalog.h"
#include "khy/ModelAsset.h"

#include <glm/glm.hpp>

#include <array>
#include <cstdint>
#include <string>
#include <vector>

namespace khy_crowd {

enum class WorldRole { Building, Vehicle, Lamp, Bench, Bin, Nature, Landmark };

struct WorldDistrict {
    const char* name;                // "City"
    std::vector<std::string> packs;  // buildings from these (pack names), in this order of liking
    std::vector<std::string> nature; // trees, rocks and bushes beyond its buildings
};
// North (-z), east (+x), south (+z), west (-x).
const std::array<WorldDistrict, 4>& worldDistricts();

// The catalog's models for a role, from `packs` (empty: any pack), in an order shuffled by
// `seed`: whole buildings only (no walls, floors, doors or other kit parts), cars and vans
// but not their wheels, and so on. The module loads them in this order until it has enough.
std::vector<const khy::CatalogAsset*> worldCandidates(const khy::AssetCatalog& catalog, WorldRole role,
                                                      const std::vector<std::string>& packs, uint64_t seed);

// The scale that makes a model metres: 100 for a source file in centimetres (a whole
// building under 0.6 m across), else 1.
float worldUnitScale(WorldRole role, glm::vec3 size);
// Whether a model of this size (metres) suits the role: a building 5..50 m wide and 3..90 m
// tall, a car 2.5..14 m long and under 5 m tall, a lamp 2.5..12 m tall, and so on.
bool worldSizeFits(WorldRole role, glm::vec3 size);

// How much shape each side of a model has: the triangles facing out of its +z (front), -z, +x and -x
// side, near that side. A kit building's front has hundreds; the plain sides and back of a piece made to
// stand in a row (POLYGON City's shops and flats) a handful, and a facade with nothing behind it none.
std::array<int, 4> worldSideDetail(const khy::ModelData& model);
// How many of those sides are detailed (at least 24 triangles and a fifth of the busiest side's), and
// in `plainest` the least detailed one (0..3 as above).
int worldDetailedSides(const std::array<int, 4>& sides, int* plainest = nullptr);
// Degrees to turn a model so its `plainest` side ends up at its back (-z): what a building shows the fields.
float worldTurnFor(int plainest);

struct WorldModel {
    int id = 0;            // the caller's handle
    glm::vec3 size{ 1.0f }; // metres (after worldUnitScale and `turn`)
    float turn = 0.0f;      // degrees, before the piece's yaw: its plainest side to the back (buildings)
};

struct WorldInput {
    float halfSide = 50.0f; // the crowd's square: people walk -halfSide..halfSide
    uint64_t seed = 21;
    std::array<std::vector<WorldModel>, 4> buildings, nature; // per district
    std::vector<WorldModel> vehicles, lamps, benches, bins, landmarks;
};

struct WorldPiece {
    int model = 0;          // WorldModel::id
    glm::vec3 pos{ 0.0f };  // where its footprint's middle goes, bottom at pos.y
    float yaw = 0.0f;       // degrees, the model's `turn` included; a model's front (+z) turns to face (sin yaw, cos yaw)
    float scale = 1.0f;     // on top of worldUnitScale
    bool nature = false;    // out in the fields (stands on whatever ground is there)
};

// A flat coloured rectangle on the ground (the road, the pavement, the fields).
struct WorldStrip {
    glm::vec2 min{ 0.0f }, max{ 0.0f }; // x, z
    float y = 0.0f;
    glm::vec3 colour{ 0.5f };
    bool field = false; // the fields beyond the lots (left out where real land is under them)
};

struct WorldLayout {
    std::vector<WorldPiece> pieces;
    std::vector<WorldStrip> strips;
    std::vector<glm::vec3> obstacles;  // in the crowd: x, z, radius (BigCrowdModule::Plane::obstacles)
    std::vector<glm::vec3> landmarks;  // where they stand (x, y, z): for the drone to visit
    float roadInner = 0.0f, roadOuter = 0.0f; // distance of the ring road's edges from the middle (each side)
    float extent = 0.0f;               // half the side of everything built
};

WorldLayout layoutWorld(const WorldInput& input);

} // namespace khy_crowd
