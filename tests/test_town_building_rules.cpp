// Task 204: the building rule book (demos/crowd_demo/src/TownValidate.h validateBuildingRules, book "building" on
// khy/RuleBook.h's engine): from the street every room, floor and the roof; whole flats; room before the stairs.
// Kees 2026-11-15: "from the entrance of the building, you should be able to enter into any apartment ... the roof
// should be accessible". Many seeds report none; a building with a cut-off room, a flat torn apart or a stair onto
// a bedroom is named.
#include <utility>
#include <cstdio>
#include "../demos/crowd_demo/src/FloorPlan.h"
#include "../demos/crowd_demo/src/TownGrammar.h"
#include "../demos/crowd_demo/src/TownLayout.h"
#include "../demos/crowd_demo/src/TownRules.h"
#include "../demos/crowd_demo/src/TownValidate.h"
#include "khy/RuleBook.h"

#include <gtest/gtest.h>

#include <algorithm>
#include <string>
#include <vector>

namespace {

using namespace khy_crowd;

struct Case {
    KitPlan plan;
    size_t unit = 0;
    std::vector<StoreyPlan> plans;
};

// A shops block's lots, planned: the first with the wanted trait (or nothing when no seed has one).
template <typename Pick>
bool findCase(Case& out, Pick pick) {
    const TownRules& rules = defaultTownRules();
    for (uint64_t seed = 1; seed <= 400; ++seed) {
        khy::Rng rng(seed), cores(seed * 7u + 1u);
        std::vector<ShopLot> block = shopsBlockLots(rng, static_cast<float>(seed % 5) * 0.25f, true, 2, rules.shops);
        addStairCores(block, cores, rules.flats);
        KitPlan plan;
        plan.cells = glm::ivec2(kBlockCells);
        plan.inside = glm::vec2(15.0f);
        for (const ShopLot& l : block) plan.units.push_back(l.unit);
        for (size_t u = 0; u < block.size(); ++u) {
            khy::Rng planRng(seed * 131u + u);
            std::vector<StoreyPlan> plans = planUnit(plan, u, &block[u], planRng);
            if (pick(plan.units[u], plans)) {
                out.plan = std::move(plan);
                out.unit = u;
                out.plans = std::move(plans);
                return true;
            }
        }
    }
    return false;
}

bool says(const std::vector<TownProblem>& problems, const char* text) {
    return std::any_of(problems.begin(), problems.end(), [&](const TownProblem& p) { return p.detail.find(text) != std::string::npos; });
}

} // namespace

TEST(BuildingRules, TheBookIsRegisteredWithItsRules) {
    Case c;
    ASSERT_TRUE(findCase(c, [](const KitUnit&, const std::vector<StoreyPlan>&) { return true; }));
    validateBuildingRules(c.plan, c.unit, c.plans);
    const khy::rulebook::Book* book = khy::rulebook::findBook("building");
    ASSERT_NE(book, nullptr);
    EXPECT_NE(std::find(book->rules.begin(), book->rules.end(), "street-reaches-every-room"), book->rules.end());
    EXPECT_NE(std::find(book->rules.begin(), book->rules.end(), "flats-are-whole"), book->rules.end());
}

// A shops block on its own, 300 seeds, and the office district's: every lot walkable.
TEST(BuildingRules, EveryGeneratedBuildingIsWalkable) {
    const TownRules& rules = defaultTownRules();
    int buildings = 0, tall = 0, withFlats = 0, tight = 0;
    for (int office = 0; office < 2; ++office) {
        for (uint64_t seed = 1; seed <= (office ? 100u : 300u); ++seed) {
            khy::Rng rng(seed), cores(seed * 7u + 1u);
            std::vector<ShopLot> block = shopsBlockLots(rng, office ? 1.0f : static_cast<float>(seed % 5) * 0.25f, true, 2, office ? rules.offices : rules.shops);
            if (office) {
                for (ShopLot& l : block) {
                    l.unit.use = KitUse::Office;
                    l.unit.kit = FacadeKit::Office;
                }
            }
            addStairCores(block, cores, rules.flats);
            KitPlan plan;
            plan.cells = glm::ivec2(kBlockCells);
            plan.inside = glm::vec2(15.0f);
            for (const ShopLot& l : block) plan.units.push_back(l.unit);
            for (size_t u = 0; u < block.size(); ++u) {
                khy::Rng planRng(seed * 131u + u);
                const std::vector<StoreyPlan> plans = planUnit(plan, u, &block[u], planRng);
                for (const TownProblem& p : validateBuildingRules(plan, u, plans)) {
                    if (p.check == "tight stair front") {
                        ++tight; // counted, not failed: a block's core is one cell wide (see TownLayout::checkedPlans)
                        continue;
                    }
                    ADD_FAILURE() << (office ? "office" : "shops") << " seed " << seed << " lot " << u << ": " << describe(p);
                }
                ++buildings;
                tall += plan.units[u].storeys >= 2 ? 1 : 0;
                for (const StoreyPlan& sp : plans)
                    for (const PlanRoom& r : sp.rooms) withFlats += r.flat >= 0 ? 1 : 0;
            }
        }
    }
    std::printf("[ building rules ] %d lots walked, %d of 2+ storeys, %d tight stair fronts counted (one-cell block cores)\n", buildings, tall, tight);
    EXPECT_GT(buildings, 600);
    EXPECT_GT(tall, 200);
    EXPECT_GT(withFlats, 0) << "the sweep must include flats, or the flats rule is untried";
}

// The whole town: the plans that fail the book are made again (TownLayout), so none is left.
TEST(BuildingRules, TheTownKeepsNoBuildingThatFailsTheBook) {
    for (uint64_t seed = 1; seed <= 8; ++seed) {
        TownOptions o;
        o.seed = seed;
        const TownLayout t = buildTown(o);
        EXPECT_EQ(t.check.circulationProblems, 0) << "seed " << seed;
    }
}

TEST(BuildingRules, ARoomWithNoDoorIsNamed) {
    Case c;
    ASSERT_TRUE(findCase(c, [](const KitUnit& k, const std::vector<StoreyPlan>& p) { return k.storeys >= 2 && p.size() >= 2; }));
    StoreyPlan& top = c.plans.back();
    top.walls.erase(std::remove_if(top.walls.begin(), top.walls.end(), [](const PlanWall& w) { return w.door; }), top.walls.end());
    const auto problems = validateBuildingRules(c.plan, c.unit, c.plans);
    EXPECT_TRUE(says(problems, "street-reaches-every-room")) << (problems.empty() ? "none" : problems.front().detail);
}

TEST(BuildingRules, AFlatTornApartIsNamed) {
    Case c;
    ASSERT_TRUE(findCase(c, [](const KitUnit&, const std::vector<StoreyPlan>& p) {
        for (const StoreyPlan& sp : p)
            for (const PlanRoom& r : sp.rooms)
                if (r.flat >= 0) return true;
        return false;
    }));
    // Take the doors between rooms of the same flat away.
    for (StoreyPlan& sp : c.plans)
        sp.walls.erase(std::remove_if(sp.walls.begin(), sp.walls.end(), [&](const PlanWall& w) {
                           const int a = sp.roomAt(w.cell), b = sp.roomAt(w.cell + w.dir);
                           return w.door && a >= 0 && b >= 0 && sp.rooms[static_cast<size_t>(a)].flat >= 0 && sp.rooms[static_cast<size_t>(a)].flat == sp.rooms[static_cast<size_t>(b)].flat;
                       }), sp.walls.end());
    const auto problems = validateBuildingRules(c.plan, c.unit, c.plans);
    EXPECT_TRUE(says(problems, "flats-are-whole")) << (problems.empty() ? "none" : problems.front().detail);
}

TEST(BuildingRules, AStairOntoABedroomIsNamed) {
    Case c;
    ASSERT_TRUE(findCase(c, [](const KitUnit& k, const std::vector<StoreyPlan>& p) { return k.stairCell.x >= 0 && p.size() >= 2; }));
    const KitUnit& k = c.plan.units[c.unit];
    StoreyPlan& sp = c.plans[0];
    const int r = sp.roomAt(k.stairCell + k.stairOpen);
    ASSERT_GE(r, 0);
    sp.rooms[static_cast<size_t>(r)].kind = RoomKind::Bedroom;
    const auto problems = validateBuildingRules(c.plan, c.unit, c.plans);
    bool named = false;
    for (const TownProblem& p : problems) named = named || p.check == "stair front";
    EXPECT_TRUE(named);
}
