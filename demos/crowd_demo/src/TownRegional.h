#pragma once

// Task 206: regional style packs for the town generator. A pack is a switchable rule set (TownOptions::region, KHY_TOWN_REGION):
// "none" keeps the town as it was, "dutch" lays the suburb out the Dutch way, as rows of joined houses (rijtjeshuizen) with
// near-identical plans, a front garden or a parking spot in front of each, a back garden behind, and a separate bike path beside
// every road. Sources and the reasons for each number: docs/REGIONAL_STYLES.md. The pack is data; the same rule book engine that
// checks dungeons (khy/RuleBook.h, book "regional-dutch") checks that every house can be reached and every house is near a bike path.

#include "TownGrammar.h"
#include "TownValidate.h"


#include <glm/glm.hpp>

#include <string>
#include <vector>

namespace khy_crowd {

struct RegionalPack {
    std::string name = "none";   // "none" or "dutch"
    int rowLength = 4;           // houses joined in one row (a rijtje)
    int houseWidth = 2;          // cells along the front (2.5 m each)
    int houseDepth = 2;          // cells front to back
    int frontYard = 1;           // cells in front: a garden or a parking spot
    int backGarden = 1;          // cells behind
    int storeys = 2;             // every house of a row has the same
    float parkingChance = 0.4f;  // the front yard is paved for a car or bikes instead of a garden
    float bikePathWidth = 2.0f;  // m, a one-way path beside the road (CROW: 2.0 m where mopeds may use it)
    float bikeVerge = 0.0f;      // m between kerb and path: the road is the verge here, the path starts at the kerb
    float maxBikeDistance = 30.5f; // m from a bike path to every building (Alexander, 56: 100 feet)
    int lookVariants = 3;        // near-identical: the plan is the same, only the look (colour, window rhythm) draws from this many
};

// "none" and "dutch".
const std::vector<std::string>& regionNames();
// The pack of that name (nullptr when there is none).
const RegionalPack* findRegionalPack(const std::string& name);

// One house of a row.
struct RegionalHouse {
    HouseLot lot;          // its own yard rectangle: front yard + house + back garden (block-local cells)
    int row = 0;           // 0 the south row, 1 the north row
    int index = 0;         // place in its row
    bool parking = false;  // the front yard is paved
    bool mirrored = false; // door on the other side than its neighbour: pairs share a party wall and a stair wall
};

// A bike path along one side of a block, on the road side of the kerb (block-local metres, the kerb at 0 and `side`).
struct RegionalBikePath {
    glm::vec2 from{ 0.0f }, to{ 0.0f }; // the strip's centre line
    glm::ivec2 out{ 0, -1 };            // towards the road
    float width = 2.0f;
};

struct RegionalBlock {
    std::vector<RegionalHouse> houses;
    std::vector<RegionalBikePath> bikePaths;
};

// The suburb block of a pack: two rows of rijtjes back to back (the south row facing the south street, the north row the north
// street), the four bike paths of its sides. `side` is the block's side in metres.
RegionalBlock regionalBlock(const RegionalPack& pack, khy::Rng& rng, float side);

// The rule book's check ("regional-dutch" in khy/RuleBook.h's engine): every house reachable from the street through its front yard
// and its back garden reached from the house, a bike path within reach of every house, rows alike, yards and gardens where the pack
// says, the pavement left for walkers wide enough. One TownProblem for each broken rule; none means the block is as the pack says.
std::vector<TownProblem> validateRegionalBlock(const RegionalPack& pack, const RegionalBlock& block, float side);

} // namespace khy_crowd
