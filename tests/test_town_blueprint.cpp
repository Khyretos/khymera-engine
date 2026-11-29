// Task 158-9b: the town's inside walls as the one building model (demos/crowd_demo/src/TownBlueprint.h).
// A hand edit to a house's walls (khy/Blueprint.h Edits) stays when the same house is planned again
// from the same seed: a wall taken out stays out, a doorway put in stays in, nothing else moves.

#include "../demos/crowd_demo/src/FloorPlan.h"
#include "../demos/crowd_demo/src/TownBlueprint.h"
#include "../demos/crowd_demo/src/TownGrammar.h"
#include "../demos/crowd_demo/src/TownLayout.h"

#include <gtest/gtest.h>

#include <memory>
#include <map>
#include <set>
#include <string>
#include <vector>

namespace {

using khy::blueprint::Change;
using khy::blueprint::Edits;
using khy_crowd::StoreyPlan;

std::vector<StoreyPlan> housePlans(uint64_t seed, int which = 0) {
    khy::Rng rng(seed);
    const auto lots = khy_crowd::suburbBlockLots(rng);
    const khy_crowd::KitPlan plan = khy_crowd::housePlan(lots[size_t(which) % lots.size()], glm::vec3(0.0f));
    khy::Rng planRng(seed * 31u + 7u);
    return khy_crowd::planUnit(plan, 0, nullptr, planRng);
}

size_t wallCount(const std::vector<StoreyPlan>& plans) {
    size_t n = 0;
    for (const StoreyPlan& s : plans) n += s.walls.size();
    return n;
}

// The first plain inside wall (not a doorway, not the stair's open side).
bool findWall(const std::vector<StoreyPlan>& plans, const khy::blueprint::Document& doc, std::string& key) {
    for (const khy::blueprint::Edge& e : doc.edges)
        if (e.kind == khy::blueprint::EdgeKind::Wall && e.storey < int(plans.size())) {
            key = e.key();
            return true;
        }
    return false;
}

} // namespace

TEST(TownBlueprint, EveryInsideWallIsOneWallPlace) {
    for (uint64_t seed = 1; seed <= 40; ++seed) {
        const auto plans = housePlans(seed);
        const auto doc = khy_crowd::buildingBlueprint(plans, seed, 2.5f);
        std::set<std::string> keys;
        for (const auto& e : doc.edges) EXPECT_TRUE(keys.insert(e.key()).second) << "twice: " << e.key();
        EXPECT_FALSE(doc.edges.empty()) << "seed " << seed;
    }
}

TEST(TownBlueprint, NoEditsLeavesThePlansAlone) {
    const auto plans = housePlans(5);
    auto copy = plans;
    EXPECT_EQ(khy_crowd::applyBlueprintEdits(copy, 5, 2.5f, Edits{}), 0);
    ASSERT_EQ(copy.size(), plans.size());
    for (size_t s = 0; s < plans.size(); ++s) ASSERT_EQ(copy[s].walls.size(), plans[s].walls.size());
}

TEST(TownBlueprint, AWallTakenOutStaysOutWhenThePlanIsMadeAgain) {
    int checked = 0;
    for (uint64_t seed = 1; seed <= 40; ++seed) {
        auto plans = housePlans(seed);
        const auto doc = khy_crowd::buildingBlueprint(plans, seed, 2.5f);
        std::string key;
        if (!findWall(plans, doc, key)) continue;
        Edits edits;
        ASSERT_TRUE(khy::blueprint::edit(doc, edits, key, Change::Remove));
        auto first = plans;
        EXPECT_EQ(khy_crowd::applyBlueprintEdits(first, seed, 2.5f, edits), 1) << key;
        EXPECT_EQ(wallCount(first) + 1, wallCount(plans));
        // The same seed again (a regenerate): the same wall is out, and nothing else.
        auto again = housePlans(seed);
        EXPECT_EQ(khy_crowd::applyBlueprintEdits(again, seed, 2.5f, edits), 1);
        EXPECT_EQ(khy_crowd::buildingBlueprint(again, seed, 2.5f).edge(key), nullptr) << key;
        EXPECT_EQ(wallCount(again), wallCount(first));
        ++checked;
    }
    EXPECT_GE(checked, 30);
}

TEST(TownBlueprint, ADoorwayPutInStaysIn) {
    const uint64_t seed = 9;
    auto plans = housePlans(seed);
    const auto doc = khy_crowd::buildingBlueprint(plans, seed, 2.5f);
    std::string key;
    ASSERT_TRUE(findWall(plans, doc, key));
    Edits edits;
    ASSERT_TRUE(khy::blueprint::edit(doc, edits, key, Change::Door));
    auto again = housePlans(seed);
    EXPECT_EQ(khy_crowd::applyBlueprintEdits(again, seed, 2.5f, edits), 1);
    const auto now = khy_crowd::buildingBlueprint(again, seed, 2.5f);
    ASSERT_NE(now.edge(key), nullptr);
    EXPECT_EQ(now.edge(key)->kind, khy::blueprint::EdgeKind::Door);
}

TEST(TownBlueprint, AnEditForAnotherBuildingIsIgnored) {
    auto plans = housePlans(3);
    const auto before = wallCount(plans);
    Edits edits;
    khy::blueprint::Document far;
    far.width = far.height = 1000;
    ASSERT_TRUE(khy::blueprint::edit(far, edits, "e:0:900,900:e", Change::Wall)); // a wall far from this house
    khy_crowd::applyBlueprintEdits(plans, 3, 2.5f, edits);
    EXPECT_EQ(wallCount(plans), before);
}

TEST(TownBlueprint, TheTownUsesTheEdits) {
    // The options carry the edits to the builder: a tiny town with an edit that names nothing in it is the same town.
    khy_crowd::TownOptions o;
    o.blocks = 2;
    const auto plain = khy_crowd::buildTown(o);
    auto edits = std::make_shared<Edits>();
    khy::blueprint::Document far;
    far.width = far.height = 10000;
    ASSERT_TRUE(khy::blueprint::edit(far, *edits, "e:0:9000,9000:s", Change::Wall));
    o.editsFor = [edits](int) { return edits; };
    const auto with = khy_crowd::buildTown(o);
    EXPECT_EQ(with.pieces.size(), plain.pieces.size());
}

// Every building's cells start at (0, 0), so two buildings have walls with the same key. An edit for one building must
// not touch the other (the first version applied one list to all of them: taking a wall out of one house took it out of
// every house with that cell).
TEST(TownBlueprint, AnEditForOneBuildingLeavesTheOthersAlone) {
    khy_crowd::TownOptions o;
    o.blocks = 3;
    const auto plain = khy_crowd::buildTown(o);
    ASSERT_GE(plain.buildings.size(), 2u);
    // Two buildings that have a wall place with the same key, each with a wall (not a door) there.
    int first = -1, second = -1;
    std::string key;
    for (size_t i = 0; i < plain.buildings.size() && first < 0; ++i)
        for (size_t j = i + 1; j < plain.buildings.size() && first < 0; ++j)
            for (const auto& e : plain.buildings[i].doc.edges) {
                if (e.kind != khy::blueprint::EdgeKind::Wall) continue;
                const auto* other = plain.buildings[j].doc.edge(e.key());
                if (!other || other->kind != khy::blueprint::EdgeKind::Wall) continue;
                first = int(i);
                second = int(j);
                key = e.key();
                break;
            }
    ASSERT_GE(first, 0) << "no two buildings share a wall key in this town";
    const int unitA = plain.buildings[size_t(first)].unit, unitB = plain.buildings[size_t(second)].unit;
    auto removal = [&](const khy_crowd::TownBuilding& b) {
        auto edits = std::make_shared<Edits>();
        EXPECT_TRUE(khy::blueprint::edit(b.doc, *edits, key, Change::Remove));
        return edits;
    };
    // What the edits changed in each building, by unit.
    auto changed = [&](bool a, bool b) {
        khy_crowd::TownOptions q = o;
        const auto ea = removal(plain.buildings[size_t(first)]);
        const auto eb = removal(plain.buildings[size_t(second)]);
        q.editsFor = [&, a, b](int unit) -> std::shared_ptr<const Edits> {
            if (a && unit == unitA) return ea;
            if (b && unit == unitB) return eb;
            return nullptr;
        };
        std::map<int, int> byUnit;
        for (const auto& building : khy_crowd::buildTown(q).buildings) byUnit[building.unit] = building.handEdits;
        return byUnit;
    };
    const auto onlyA = changed(true, false), both = changed(true, true);
    EXPECT_EQ(onlyA.at(unitA), 1) << "the edit for building A changed nothing there";
    EXPECT_EQ(onlyA.at(unitB), 0) << "building B was changed by A's edit: the edits are not kept apart";
    EXPECT_EQ(both.at(unitB), 1);
}

// 218-31: after taking a wall out, the town log said "5955 -> 5958 pieces" and the PC expected fewer. The piece count is the
// town's furniture and props (TownLayout::pieces); a wall is a kit piece (TownLayout::kit). Taking a wall out drops the kit
// by that wall, and the merged room is furnished again as the bigger room it now is, so its props can add up to a few more.
// What must hold: the kit never grows, and nothing outside the edited building changes.
TEST(TownBlueprint, TakingAWallOutDropsTheKitAndOnlyRefurnishesItsOwnBuilding) {
    khy_crowd::TownOptions o;
    o.blocks = 3;
    const auto plain = khy_crowd::buildTown(o);
    int tried = 0;
    for (const auto& b : plain.buildings) {
        const khy::blueprint::Edge* wall = nullptr;
        for (const auto& e : b.doc.edges)
            if (e.kind == khy::blueprint::EdgeKind::Wall) {
                wall = &e;
                break;
            }
        if (!wall || tried >= 6) continue;
        ++tried;
        auto edits = std::make_shared<Edits>();
        ASSERT_TRUE(khy::blueprint::edit(b.doc, *edits, wall->key(), Change::Remove));
        khy_crowd::TownOptions q = o;
        const int unit = b.unit;
        q.editsFor = [edits, unit](int u) -> std::shared_ptr<const Edits> { return u == unit ? edits : nullptr; };
        const auto with = khy_crowd::buildTown(q);
        EXPECT_LT(with.kit.size(), plain.kit.size()) << "unit " << unit << ": the wall is still there";
        // Props far from the building (more than 60 m from its origin) are the same list, model for model.
        auto far = [&](const khy_crowd::TownLayout& t) {
            std::map<std::string, int> n;
            for (const auto& p : t.pieces)
                if (glm::distance(glm::vec2(p.pos.x, p.pos.z), glm::vec2(b.origin.x, b.origin.z)) > 60.0f) ++n[p.model];
            return n;
        };
        EXPECT_EQ(far(with), far(plain)) << "unit " << unit << ": an edit refurnished other buildings";
    }
    EXPECT_GT(tried, 0);
}
