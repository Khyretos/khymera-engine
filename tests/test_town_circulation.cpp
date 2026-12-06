// Task 156i: buildings people can get round (demos/crowd_demo/src/FloorPlan.h, TownGrammar.h, TownValidate.h).
// Kees 2026-11-15: "A building has stairs, and I see that just rooms are generated, not a hallway or a
// stairs or an elevator that you can go up and down with ... if you want to reach the last floor, you
// should be able to reach that, whether it's by stairs or by elevator." Over many seeds: every building
// of two storeys or more has a stair (and the tall ones a lift) on every storey; every room of every
// storey is reached from the street; no bedroom, bathroom, kitchen or office is reached only through
// another such room (a corridor is cut when it would be); and the checks reject a building that fails.
// Also the districts: each its own packs and rules.

#include "../demos/crowd_demo/src/FloorPlan.h"
#include "../demos/crowd_demo/src/TownGrammar.h"
#include "../demos/crowd_demo/src/TownLayout.h"
#include "../demos/crowd_demo/src/TownRules.h"
#include "../demos/crowd_demo/src/TownValidate.h"

#include <gtest/gtest.h>

#include <cstdio>
#include <string>
#include <vector>

namespace {

using namespace khy_crowd;

std::string notes(const TownCheck& c) {
    std::string out;
    for (size_t i = 0; i < c.notes.size() && i < 8; ++i) out += "\n  " + c.notes[i];
    return out;
}

bool has(const std::vector<TownProblem>& problems, const char* check) {
    for (const TownProblem& p : problems)
        if (p.check == check) return true;
    return false;
}

} // namespace

// The whole town over many seeds: no circulation problem, a stair in every building of two storeys or
// more, lifts in the tall ones, corridors where a home or an office floor needed one.
TEST(TownCirculation, EveryRoomAndFloorIsReached) {
    int multi = 0, stairs = 0, lifts = 0, corridors = 0, halls = 0;
    for (uint64_t seed = 1; seed <= 24; ++seed) {
        TownOptions o;
        o.seed = seed;
        const TownLayout t = buildTown(o);
        EXPECT_EQ(t.check.circulationProblems, 0) << "seed " << seed << notes(t.check);
        EXPECT_EQ(t.check.planProblems, 0) << "seed " << seed << notes(t.check);
        EXPECT_GE(t.check.stairs, t.check.multiStorey) << "seed " << seed << ": a building of 2+ storeys without a stair";
        multi += t.check.multiStorey;
        stairs += t.check.stairs;
        lifts += t.check.lifts;
        corridors += t.check.corridors;
        halls += t.check.halls;
    }
    EXPECT_GT(lifts, 24 * 4) << "the tall buildings and the offices have lifts";
    // Task 156m: the flats have a hallway by their type (FlatType one_bedroom...), so fewer need a corridor cut (16 over 24 towns).
    EXPECT_GT(corridors, 8) << "some floors need a corridor";
    std::printf("[ circulation ] %d buildings of 2+ storeys, %d stairs, %d lifts, %d halls and landings, %d corridors over 24 towns\n", multi, stairs, lifts, halls,
                corridors);
}

// A shops block on its own, 300 seeds, its cores from addStairCores: every lot of two storeys or more,
// the corners and the narrow ones too, is reached to its top.
TEST(TownCirculation, EveryLotHasACoreToItsTop) {
    const TownRules& rules = defaultTownRules();
    int lots = 0, lifted = 0;
    for (uint64_t seed = 1; seed <= 300; ++seed) {
        khy::Rng rng(seed), cores(seed * 7u + 1u);
        std::vector<ShopLot> block = shopsBlockLots(rng, static_cast<float>(seed % 5) * 0.25f, true, 2, rules.shops);
        addStairCores(block, cores, rules.flats);
        KitPlan plan;
        plan.cells = glm::ivec2(kBlockCells);
        plan.inside = glm::vec2(15.0f);
        for (const ShopLot& l : block) plan.units.push_back(l.unit);
        const KitBuilt built = buildKit(plan);
        for (const TownProblem& p : validateKit(plan, built)) ADD_FAILURE() << "seed " << seed << ": " << describe(p);
        for (size_t u = 0; u < block.size(); ++u) {
            const KitUnit& k = plan.units[u];
            if (k.storeys < 2) continue;
            ++lots;
            lifted += k.elevatorCell.x >= 0 ? 1 : 0;
            EXPECT_GE(k.stairCell.x, 0) << "seed " << seed << " lot " << u << (block[u].corner ? " (corner)" : "");
            khy::Rng planRng(seed * 131u + u);
            const std::vector<StoreyPlan> plans = planUnit(plan, u, &block[u], planRng);
            for (const TownProblem& p : validatePlan(plan, u, plans)) ADD_FAILURE() << "seed " << seed << ": " << describe(p);
            for (const TownProblem& p : validateCirculation(plan, u, plans)) ADD_FAILURE() << "seed " << seed << ": " << describe(p);
        }
    }
    EXPECT_GT(lots, 300);
    EXPECT_GT(lifted, 0);
}

// The office district's buildings: a lift in each that has room for it, its door on every storey, a
// reception and offices over the lobby, each office off a corridor, the reception or the landing.
TEST(TownCirculation, OfficesHaveALiftAndOfficesOffACorridor) {
    const TownRules& rules = defaultTownRules();
    int offices = 0, withLift = 0, officeRooms = 0;
    for (uint64_t seed = 1; seed <= 120; ++seed) {
        khy::Rng rng(seed), cores(seed * 7u + 1u);
        std::vector<ShopLot> block = shopsBlockLots(rng, 1.0f, true, 2, rules.offices);
        for (ShopLot& l : block) {
            l.unit.use = KitUse::Office;
            l.unit.kit = FacadeKit::Office;
        }
        addStairCores(block, cores, rules.flats);
        KitPlan plan;
        plan.cells = glm::ivec2(kBlockCells);
        plan.inside = glm::vec2(15.0f);
        for (const ShopLot& l : block) plan.units.push_back(l.unit);
        const KitBuilt built = buildKit(plan);
        for (const TownProblem& p : validateKit(plan, built)) ADD_FAILURE() << "seed " << seed << ": " << describe(p);
        for (size_t u = 0; u < block.size(); ++u) {
            const KitUnit& k = plan.units[u];
            ++offices;
            EXPECT_GE(k.storeys, rules.offices.minStoreys);
            EXPECT_LT(k.entryCell.x, 0) << "an office is entered by its lobby";
            const glm::ivec2 size = k.size;
            const int frontage = (block[u].streetSides & (kSideMinusZ | kSidePlusZ)) ? size.x : size.y;
            const int depth = (block[u].streetSides & (kSideMinusZ | kSidePlusZ)) ? size.y : size.x;
            if (frontage >= 3 && depth >= 3) {
                EXPECT_GE(k.elevatorCell.x, 0) << "seed " << seed << " lot " << u;
            }
            withLift += k.elevatorCell.x >= 0 ? 1 : 0;
            khy::Rng planRng(seed * 977u + u);
            const std::vector<StoreyPlan> plans = planUnit(plan, u, &block[u], planRng);
            for (const TownProblem& p : validateCirculation(plan, u, plans)) ADD_FAILURE() << "seed " << seed << ": " << describe(p);
            for (size_t s = 1; s < plans.size(); ++s)
                for (const PlanRoom& r : plans[s].rooms) officeRooms += r.kind == RoomKind::Office ? 1 : 0;
        }
        // Every lift has its door on every storey (the kit's lift door is the plan's forced doorway).
        int doors = 0, cars = 0;
        for (const KitPiece& p : built.pieces) cars += p.role == KitRole::ElevatorCar ? 1 : 0;
        for (size_t u = 0; u < block.size(); ++u) {
            if (plan.units[u].elevatorCell.x < 0) continue;
            khy::Rng planRng(seed * 977u + u);
            for (const StoreyPlan& sp : planUnit(plan, u, &block[u], planRng))
                for (const PlanWall& w : sp.walls) doors += w.lift ? 1 : 0;
        }
        int expected = 0, liftUnits = 0;
        for (const KitUnit& k : plan.units)
            if (k.elevatorCell.x >= 0) {
                expected += k.storeys;
                ++liftUnits;
            }
        EXPECT_EQ(doors, expected) << "seed " << seed;
        EXPECT_EQ(cars, liftUnits) << "seed " << seed;
    }
    EXPECT_GT(withLift, offices / 3); // every lot 2 x 3 cells or more (the shallow ones climb by the stair)
    EXPECT_GT(officeRooms, offices);
}

// Flats and houses on their own: the plan's corridors (Marson and Musse 2010) leave no room that opens
// only onto a bedroom, kitchen or bathroom, over many seeds and sizes.
TEST(TownCirculation, CorridorsLeaveNoRoomWithoutAWayIn) {
    int carved = 0, plans = 0;
    for (uint64_t seed = 1; seed <= 400; ++seed) {
        for (const glm::ivec2 size : { glm::ivec2(2, 3), glm::ivec2(3, 3), glm::ivec2(4, 2), glm::ivec2(4, 3), glm::ivec2(3, 4) }) {
            StoreyBrief brief;
            for (int j = 0; j < size.y; ++j)
                for (int i = 0; i < size.x; ++i) brief.cells.push_back({ i, j });
            brief.entryCell = { 0, size.y - 1 };
            brief.front = { 0, 1 };
            khy::Rng rng(seed * 17u + static_cast<uint64_t>(size.x * 5 + size.y));
            const StoreyPlan sp = planStorey(brief, roomProgram(Program::Flat, size.x * size.y), rng);
            ++plans;
            for (const PlanRoom& r : sp.rooms) carved += r.kind == RoomKind::Corridor ? 1 : 0;
            EXPECT_TRUE(planConnected(sp)) << "seed " << seed;
            for (const int r : roomsWithoutWayIn(sp))
                ADD_FAILURE() << "seed " << seed << " " << size.x << "x" << size.y << ": " << roomKindName(sp.rooms[static_cast<size_t>(r)].kind) << " has no way in";
        }
    }
    std::printf("[ corridors ] %d corridors over %d flat plans\n", carved, plans);
}

// The checks catch what they are for: flats over a shop with no stair or lift, a stair room taken out
// of an upper storey, a bedroom reached only through another.
TEST(TownCirculation, ChecksRejectAnUnreachableBuilding) {
    TownRules rules = defaultTownRules();
    rules.flats.coreMinFrontage = 99; // no cores at all
    khy::Rng rng(5), cores(6);
    std::vector<ShopLot> block = shopsBlockLots(rng, 1.0f, true, 2, rules.shops);
    addStairCores(block, cores, rules.flats);
    KitPlan plan;
    plan.cells = glm::ivec2(kBlockCells);
    plan.inside = glm::vec2(15.0f);
    for (const ShopLot& l : block) plan.units.push_back(l.unit);
    size_t tall = 0;
    while (tall < block.size() && plan.units[tall].storeys < 2) ++tall;
    ASSERT_LT(tall, block.size());
    khy::Rng planRng(1);
    std::vector<StoreyPlan> plans = planUnit(plan, tall, &block[tall], planRng);
    const std::vector<TownProblem> bad = validateCirculation(plan, tall, plans);
    EXPECT_TRUE(has(bad, "no way up"));
    EXPECT_TRUE(has(bad, "unreachable"));

    // With its core: clean; then the stair taken out of the first floor's plan.
    std::vector<ShopLot> good = shopsBlockLots(rng, 1.0f, true, 2, defaultTownRules().shops);
    addStairCores(good, cores, defaultTownRules().flats);
    KitPlan gp;
    gp.cells = glm::ivec2(kBlockCells);
    gp.inside = glm::vec2(15.0f);
    for (const ShopLot& l : good) gp.units.push_back(l.unit);
    size_t g = 0;
    while (g < good.size() && gp.units[g].storeys < 2) ++g;
    ASSERT_LT(g, good.size());
    std::vector<StoreyPlan> gplans = planUnit(gp, g, &good[g], planRng);
    ASSERT_TRUE(validateCirculation(gp, g, gplans).empty());
    for (PlanRoom& r : gplans[1].rooms)
        if (r.kind == RoomKind::Stair) r.kind = RoomKind::Landing;
    EXPECT_TRUE(has(validateCirculation(gp, g, gplans), "stair missing"));

    // A bedroom whose only doorway is to another bedroom.
    StoreyPlan sp;
    sp.rooms = { { RoomKind::Living, { { 0, 0 } }, 0 }, { RoomKind::Bedroom, { { 1, 0 } }, 0 }, { RoomKind::Bedroom, { { 2, 0 } }, 0 } };
    sp.entrance = 0;
    sp.walls = { { { 0, 0 }, { 1, 0 }, true }, { { 1, 0 }, { 1, 0 }, true } };
    const std::vector<int> without = roomsWithoutWayIn(sp);
    ASSERT_EQ(without.size(), 1u);
    EXPECT_EQ(without[0], 2);
}

// The districts: shopping streets, offices and the centre in every town, each in its own packs.
TEST(TownDistricts, EachDistrictHasItsOwnPacksAndBuildings) {
    TownOptions o;
    o.seed = 11;
    const TownLayout t = buildTown(o);
    for (size_t d = 0; d < 3; ++d) EXPECT_GT(t.check.districtBlocks[d], 0) << facadeKitName(static_cast<FacadeKit>(d));
    int mall = 0, office = 0, shops = 0, liftDoors = 0;
    for (const KitPiece& p : t.kit) {
        if (p.role == KitRole::ShopGlass || p.role == KitRole::ShopGlassDoor) {
            mall += p.kit == static_cast<uint8_t>(FacadeKit::Mall) ? 1 : 0;
            office += p.kit == static_cast<uint8_t>(FacadeKit::Office) ? 1 : 0;
            shops += p.kit == static_cast<uint8_t>(FacadeKit::Shops) ? 1 : 0;
        }
        liftDoors += p.role == KitRole::ElevatorDoor ? 1 : 0;
    }
    EXPECT_GT(mall, 0);
    EXPECT_GT(office, 0);
    EXPECT_GT(shops, 0);
    EXPECT_GT(liftDoors, 0);
    int officePlaces = 0;
    for (const TownPlace& p : t.places) officePlaces += p.kind == khy::LifePlaceKind::Office && p.desks > 0 ? 1 : 0;
    EXPECT_GT(officePlaces, 4) << "the office district's buildings are offices";
    // Off: one district, as 156h.
    o.rules.city.districts = false;
    const TownLayout plain = buildTown(o);
    EXPECT_EQ(plain.check.districtBlocks[1] + plain.check.districtBlocks[2], 0);
    auto households = [](const TownLayout& l) {
        int n = 0;
        for (const TownPlace& p : l.places) n += p.homes;
        return n;
    };
    std::printf("[ districts ] blocks: centre %d, shopping %d, offices %d; households %d (one district: %d)\n", t.check.districtBlocks[0], t.check.districtBlocks[1],
                t.check.districtBlocks[2], households(t), households(plain));
}
