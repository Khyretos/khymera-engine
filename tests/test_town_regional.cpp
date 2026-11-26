// Task 206: the Dutch style pack (demos/crowd_demo/src/TownRegional.h): rows of joined houses with the same plan, a front yard and a back
// garden each, a bike path along every side of a block, every house reached from the street and from a bike path.
#include "TownLayout.h"
#include "TownRegional.h"

#include <gtest/gtest.h>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <vector>

using namespace kke_crowd;

namespace {

bool says(const std::vector<TownProblem>& problems, const char* check) {
    return std::any_of(problems.begin(), problems.end(), [&](const TownProblem& p) { return p.check == check; });
}

RegionalBlock block(uint64_t seed) {
    const RegionalPack* pack = findRegionalPack("dutch");
    kke::Rng rng(seed);
    return regionalBlock(*pack, rng, 30.0f);
}

} // namespace

TEST(RegionalPacks, TheDutchPackIsThereAndNoneChangesNothing) {
    ASSERT_NE(findRegionalPack("dutch"), nullptr);
    ASSERT_NE(findRegionalPack("none"), nullptr);
    EXPECT_EQ(findRegionalPack("atlantis"), nullptr);
    EXPECT_EQ(regionNames().size(), 2u);
    TownOptions plain, none;
    none.region = "none";
    const TownLayout a = buildTown(plain), b = buildTown(none);
    EXPECT_EQ(a.pieces.size(), b.pieces.size());
    EXPECT_EQ(a.kit.size(), b.kit.size());
    EXPECT_TRUE(a.bikePaths.empty());
    EXPECT_EQ(a.check.regionalBlocks, 0);
}

// 300 blocks: two rows of four joined houses, the rows alike, the yards where the pack puts them, a bike path along each side.
TEST(RegionalPacks, EveryDutchBlockIsAsThePackSays) {
    const RegionalPack& pack = *findRegionalPack("dutch");
    int parking = 0, gardens = 0;
    for (uint64_t seed = 1; seed <= 300; ++seed) {
        const RegionalBlock b = block(seed);
        ASSERT_EQ(b.houses.size(), 8u);
        EXPECT_EQ(b.bikePaths.size(), 4u);
        for (const TownProblem& p : validateRegionalBlock(pack, b, 30.0f)) ADD_FAILURE() << "seed " << seed << ": " << describe(p);
        for (const RegionalHouse& h : b.houses) (h.parking ? parking : gardens)++;
    }
    std::printf("[ regional ] 300 blocks, 2400 houses: %d with a parking spot in front, %d with a front garden\n", parking, gardens);
    EXPECT_GT(parking, 400);
    EXPECT_GT(gardens, 400);
}

TEST(RegionalPacks, ABlockThatBreaksThePackIsNamed) {
    const RegionalPack& pack = *findRegionalPack("dutch");
    {
        RegionalBlock b = block(3);
        b.houses[2].lot.style = static_cast<uint8_t>((b.houses[2].lot.style + 1) % 6);
        EXPECT_TRUE(says(validateRegionalBlock(pack, b, 30.0f), "rijtje"));
    }
    {
        RegionalBlock b = block(3);
        b.houses[1].lot.cell.x += 1; // a gap in the row
        EXPECT_TRUE(says(validateRegionalBlock(pack, b, 30.0f), "rijtje"));
    }
    {
        RegionalBlock b = block(3);
        b.bikePaths.erase(b.bikePaths.begin()); // the south path: the south row has no bike way in
        const auto problems = validateRegionalBlock(pack, b, 30.0f);
        EXPECT_TRUE(std::any_of(problems.begin(), problems.end(), [](const TownProblem& p) { return p.check == "regional rule" && p.detail.find("bike-path-reaches-every-house") == 0; }));
    }
    {
        RegionalBlock b = block(3);
        b.bikePaths.clear();
        EXPECT_TRUE(says(validateRegionalBlock(pack, b, 30.0f), "bike path"));
    }
    {
        RegionalBlock b = block(3);
        for (RegionalBikePath& p : b.bikePaths) p.width = 4.5f; // two of these leave the road under two lanes
        EXPECT_TRUE(says(validateRegionalBlock(pack, b, 30.0f), "bike path"));
    }
    {
        RegionalBlock b = block(3);
        b.houses[0].lot.cell.y = b.houses[0].lot.lotCell.y; // the house stands on the street: no front yard
        EXPECT_TRUE(says(validateRegionalBlock(pack, b, 30.0f), "front yard"));
    }
    {
        RegionalBlock b = block(3);
        b.houses[4].lot.lotCell.y = b.houses[0].lot.lotCell.y; // the two rows on top of each other
        EXPECT_TRUE(says(validateRegionalBlock(pack, b, 30.0f), "lot"));
    }
}

// The whole town with the pack on: the suburb's blocks are rows, the usual building checks pass, every road side has its bike path.
TEST(RegionalPacks, TheDutchTownPassesEveryCheck) {
    int rowHouses = 0, bikePaths = 0;
    for (uint64_t seed = 1; seed <= 6; ++seed) {
        TownOptions o;
        o.seed = seed;
        o.region = "dutch";
        const TownLayout t = buildTown(o);
        EXPECT_GT(t.check.regionalBlocks, 0);
        EXPECT_EQ(t.check.regionalProblems, 0) << "seed " << seed;
        EXPECT_EQ(t.check.rowHouses, 8 * t.check.regionalBlocks);
        EXPECT_EQ(t.check.shellProblems, 0) << "seed " << seed;
        EXPECT_EQ(t.check.planProblems, 0) << "seed " << seed;
        EXPECT_EQ(t.check.circulationProblems, 0) << "seed " << seed;
        EXPECT_EQ(t.bikePaths.size(), static_cast<size_t>(t.check.bikePaths));
        EXPECT_EQ(t.check.bikePaths, 4 * o.blocks * o.blocks) << "a path along every side of every block";
        for (const TownBikePath& p : t.bikePaths) EXPECT_GE(p.width, 1.5f);
        rowHouses += t.check.rowHouses;
        bikePaths += t.check.bikePaths;
    }
    std::printf("[ regional ] 6 towns: %d row houses, %d bike path sides\n", rowHouses, bikePaths);
    EXPECT_GT(rowHouses, 0);
}

// KKE_CROWD_VIEW=block frames the middle suburb block: the layout says where it is, inside the town and beside a bike path with the pack.
TEST(RegionalPack, TheLayoutNamesTheSuburbBlockForTheBlockCamera) {
    for (const char* region : { "none", "dutch" }) {
        TownOptions o;
        o.region = region;
        const TownLayout town = buildTown(o);
        EXPECT_GT(town.suburbBlockSide, 0.0f) << region;
        EXPECT_LT(std::abs(town.suburbBlock.x), town.extent * 0.5f) << region;
        EXPECT_LT(std::abs(town.suburbBlock.z), town.extent * 0.5f) << region;
        // The block is on the town's south edge, the suburb: south of the plaza.
        EXPECT_GT(std::abs(town.suburbBlock.z - town.plaza.z), 20.0f) << region;
    }
    TownOptions none;
    none.suburb = false;
    EXPECT_EQ(buildTown(none).suburbBlockSide, 0.0f) << "no suburb, no block to frame";
}
