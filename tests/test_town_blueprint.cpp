// Task 158-9b: the town's inside walls as the one building model (demos/crowd_demo/src/TownBlueprint.h).
// A hand edit to a house's walls (kke/Blueprint.h Edits) stays when the same house is planned again
// from the same seed: a wall taken out stays out, a doorway put in stays in, nothing else moves.

#include "../demos/crowd_demo/src/FloorPlan.h"
#include "../demos/crowd_demo/src/TownBlueprint.h"
#include "../demos/crowd_demo/src/TownGrammar.h"
#include "../demos/crowd_demo/src/TownLayout.h"

#include <gtest/gtest.h>

#include <memory>
#include <set>
#include <string>
#include <vector>

namespace {

using kke::blueprint::Change;
using kke::blueprint::Edits;
using kke_crowd::PlanWall;
using kke_crowd::StoreyPlan;

std::vector<StoreyPlan> housePlans(uint64_t seed, int which = 0) {
    kke::Rng rng(seed);
    const auto lots = kke_crowd::suburbBlockLots(rng);
    const kke_crowd::KitPlan plan = kke_crowd::housePlan(lots[size_t(which) % lots.size()], glm::vec3(0.0f));
    kke::Rng planRng(seed * 31u + 7u);
    return kke_crowd::planUnit(plan, 0, nullptr, planRng);
}

size_t wallCount(const std::vector<StoreyPlan>& plans) {
    size_t n = 0;
    for (const StoreyPlan& s : plans) n += s.walls.size();
    return n;
}

// The first plain inside wall (not a doorway, not the stair's open side).
bool findWall(const std::vector<StoreyPlan>& plans, const kke::blueprint::Document& doc, std::string& key) {
    for (const kke::blueprint::Edge& e : doc.edges)
        if (e.kind == kke::blueprint::EdgeKind::Wall && e.storey < int(plans.size())) {
            key = e.key();
            return true;
        }
    return false;
}

} // namespace

TEST(TownBlueprint, EveryInsideWallIsOneWallPlace) {
    for (uint64_t seed = 1; seed <= 40; ++seed) {
        const auto plans = housePlans(seed);
        const auto doc = kke_crowd::buildingBlueprint(plans, seed, 2.5f);
        std::set<std::string> keys;
        for (const auto& e : doc.edges) EXPECT_TRUE(keys.insert(e.key()).second) << "twice: " << e.key();
        EXPECT_FALSE(doc.edges.empty()) << "seed " << seed;
    }
}

TEST(TownBlueprint, NoEditsLeavesThePlansAlone) {
    const auto plans = housePlans(5);
    auto copy = plans;
    EXPECT_EQ(kke_crowd::applyBlueprintEdits(copy, 5, 2.5f, Edits{}), 0);
    ASSERT_EQ(copy.size(), plans.size());
    for (size_t s = 0; s < plans.size(); ++s) ASSERT_EQ(copy[s].walls.size(), plans[s].walls.size());
}

TEST(TownBlueprint, AWallTakenOutStaysOutWhenThePlanIsMadeAgain) {
    int checked = 0;
    for (uint64_t seed = 1; seed <= 40; ++seed) {
        auto plans = housePlans(seed);
        const auto doc = kke_crowd::buildingBlueprint(plans, seed, 2.5f);
        std::string key;
        if (!findWall(plans, doc, key)) continue;
        Edits edits;
        ASSERT_TRUE(kke::blueprint::edit(doc, edits, key, Change::Remove));
        auto first = plans;
        EXPECT_EQ(kke_crowd::applyBlueprintEdits(first, seed, 2.5f, edits), 1) << key;
        EXPECT_EQ(wallCount(first) + 1, wallCount(plans));
        // The same seed again (a regenerate): the same wall is out, and nothing else.
        auto again = housePlans(seed);
        EXPECT_EQ(kke_crowd::applyBlueprintEdits(again, seed, 2.5f, edits), 1);
        EXPECT_EQ(kke_crowd::buildingBlueprint(again, seed, 2.5f).edge(key), nullptr) << key;
        EXPECT_EQ(wallCount(again), wallCount(first));
        ++checked;
    }
    EXPECT_GE(checked, 30);
}

TEST(TownBlueprint, ADoorwayPutInStaysIn) {
    const uint64_t seed = 9;
    auto plans = housePlans(seed);
    const auto doc = kke_crowd::buildingBlueprint(plans, seed, 2.5f);
    std::string key;
    ASSERT_TRUE(findWall(plans, doc, key));
    Edits edits;
    ASSERT_TRUE(kke::blueprint::edit(doc, edits, key, Change::Door));
    auto again = housePlans(seed);
    EXPECT_EQ(kke_crowd::applyBlueprintEdits(again, seed, 2.5f, edits), 1);
    const auto now = kke_crowd::buildingBlueprint(again, seed, 2.5f);
    ASSERT_NE(now.edge(key), nullptr);
    EXPECT_EQ(now.edge(key)->kind, kke::blueprint::EdgeKind::Door);
}

TEST(TownBlueprint, AnEditForAnotherBuildingIsIgnored) {
    auto plans = housePlans(3);
    const auto before = wallCount(plans);
    Edits edits;
    kke::blueprint::Document far;
    far.width = far.height = 1000;
    ASSERT_TRUE(kke::blueprint::edit(far, edits, "e:0:900,900:e", Change::Wall)); // a wall far from this house
    kke_crowd::applyBlueprintEdits(plans, 3, 2.5f, edits);
    EXPECT_EQ(wallCount(plans), before);
}

TEST(TownBlueprint, TheTownUsesTheEdits) {
    // The options carry the edits to the builder: a tiny town with an edit that names nothing in it is the same town.
    kke_crowd::TownOptions o;
    o.blocks = 2;
    const auto plain = kke_crowd::buildTown(o);
    auto edits = std::make_shared<Edits>();
    kke::blueprint::Document far;
    far.width = far.height = 10000;
    ASSERT_TRUE(kke::blueprint::edit(far, *edits, "e:0:9000,9000:s", Change::Wall));
    o.edits = edits;
    const auto with = kke_crowd::buildTown(o);
    EXPECT_EQ(with.pieces.size(), plain.pieces.size());
}
