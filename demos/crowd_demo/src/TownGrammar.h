#pragma once

// The town's building grammar (task 156b, docs/LIVING_TOWN.md "Varied buildings and the suburb";
// research note research/procedural-buildings-156a.md): what shape each building on a block has.
// Pure data from one seed, no GPU. TownLayout turns the lots into the kit's units (TownKit.h).
//
// Learned from, and written anew (no code copied):
// - Parish and Müller 2001, "Procedural Modeling of Cities": building height follows a population
//   density map, tall in the middle of town, low at its edge (blockDensity).
// - Müller, Wonka, Haegler, Ulmer and Van Gool 2006, "Procedural Modeling of Buildings" (CGA shape):
//   a building is a mass model first (here: which 2.5 m cells, how many storeys, which top storeys
//   step back), then its facades. Splitting the block's frontage into lots is their "subdiv" rule.
// - Wonka, Wimmer, Sillion and Ribarsky 2003, "Instant Architecture": a facade is split into floors
//   and bays by one rule a building, so its windows line up floor over floor (KitUnit::rhythm).
//
// A shops block's buildable square is 8 x 8 cells (cells 2..9 of the block's 12, inside its pavement
// ring). A corner lot is square, 2 or 3 cells a side; between two corners the side is split into lots
// 2 to 4 cells wide, no deeper than the shallower corner (so no two lots share a cell), round a
// courtyard. A suburb block holds four detached houses, one in each quarter, each facing a street.

#include "TownKit.h"
#include "TownRules.h"

#include "khy/Random.h"

#include <glm/glm.hpp>

#include <cstdint>
#include <vector>

namespace khy_crowd {

inline constexpr int kBlockCells = 12;  // a block's side in kit cells (30 m)
inline constexpr int kBuildFirst = 2;   // the first buildable cell (inside the 5 m pavement)
inline constexpr int kBuildCells = 8;   // the buildable square's side
inline constexpr int kFacadeStyles = 6; // KitPiece::style: 0 the pack's own brick, then tints (CrowdDemoTown.cpp)

// One building on a shops block: its unit in the block's kit plan (cells in block-local cells) and
// which of its sides face a street.
struct ShopLot {
    KitUnit unit;
    uint8_t streetSides = 0; // kSide* bits
    bool corner = false;
    // Task 156c: the flats' stair core (addStairCores), the column of cells [coreLo, coreHi) at one end
    // of the frontage, from the street to the back: a hall with its own street door and the stair behind
    // it on the ground, a landing over it. coreLo.x < 0: none (the flats over a corner or a narrow shop).
    glm::ivec2 coreLo{ -1 }, coreHi{ -1 };
};

// How built-up a block is, 0 (the town's edge) to 1 (its middle), from its distance to `centre` (in
// blocks): Parish and Müller's density map, as one number a block.
float blockDensity(glm::vec2 block, glm::vec2 centre, float radius);

// The lots of a shops block: varied widths, depths and heights, taller corners, setbacks over five
// storeys, a facade style and window pattern each. `varied` false: the old ring of twelve 2 x 2
// shops, all `floors` + 1 storeys (task 133's town, for A/B runs: KHY_TOWN_VARIED=0).
std::vector<ShopLot> shopsBlockLots(khy::Rng& rng, float density, bool varied, int floors, const ShopRules& rules = defaultTownRules().shops);

// A suburb house: its lot's quarter of the block (block-local cells), the way it faces (one of the
// four axes, block-local), and the house's own rectangle inside the lot.
// Task 156c: a stair core for the flats over each side lot 3 or more cells along its street and two or
// more storeys high (its own generator: the town's lots stay as they were). The shop keeps the rest of
// the ground floor and its door moves off the core's cell.
// Task 156i: every lot of two storeys or more (corners and two-cell lots too), and a lift beside the
// landing in the tall ones (ApartmentRules::elevatorFromStoreys) and in offices.
void addStairCores(std::vector<ShopLot>& lots, khy::Rng& rng, const ApartmentRules& rules = defaultTownRules().flats);
// The street side a lot's core, plan and shop room are laid out from (its first street side, -z, +z,
// +x, -x in that order): one answer for addStairCores, planUnit and the town.
glm::ivec2 lotStreetDir(uint8_t streetSides);

struct HouseLot {
    glm::ivec2 lotCell{ 0 }, lotSize{ 4 };
    glm::ivec2 face{ 0, -1 };   // its street
    glm::ivec2 cell{ 0 }, size{ 3, 2 }; // the house's cells (block-local)
    int storeys = 1;
    uint8_t style = 0, rhythm = 0, look = 0;
    int doorCell = 1;           // the door's module along the front, from the front's start (the house's own frame)
};

// The four houses of a suburb block, each hugging its lot's corner of the block so that the gaps
// between neighbours face the block's middle: houses never touch (detached), a garden all round.
std::vector<HouseLot> suburbBlockLots(khy::Rng& rng, const HouseRules& rules = defaultTownRules().houses);

// The kit plan of one house: its own grid, turned so its front (the plan's +z) faces `lot.face`, at
// `blockOrigin` (the block's corner, world). Its one unit is lot's house.
KitPlan housePlan(const HouseLot& lot, glm::vec3 blockOrigin, const HouseRules& rules = defaultTownRules().houses);

// Task 156c (FloorPlan.h): each storey's floor plan for unit `u` of `plan` (empty for a storey with
// none). A house (`lot` null): the hall, living room and kitchen under the bedrooms and bathroom, the
// stair behind the front door; on one storey, all of them. A shop's lot: a flat on each floor over
// the shop; with a stair core (ShopLot::coreLo), the hall and stair beside the shop and a landing on
// each floor, the flat's door off it.
struct StoreyPlan;
// `flatTypes`: the flats' types (TownRules ApartmentRules::types; null: defaultFlatTypes()).
std::vector<StoreyPlan> planUnit(const KitPlan& plan, size_t u, const ShopLot* lot, khy::Rng& rng, const std::vector<FlatType>* flatTypes = nullptr);

} // namespace khy_crowd
