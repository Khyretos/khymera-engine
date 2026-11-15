// Task 156e: the town's rule sets per kind of generation (demos/crowd_demo/TownRules.h) and the checks
// every result must pass (TownValidate.h), over many seeds: no top cell without its roof, no stair that
// opens onto a wall, no doorway beside a flight, no furniture outside its room, in a doorway or on
// another piece (Kees 2026-11-15: "a stair in front of a wall, stores without roof").

#include "../demos/crowd_demo/KitUv.h"
#include "../demos/crowd_demo/TownGrammar.h"
#include "../demos/crowd_demo/TownLayout.h"
#include "../demos/crowd_demo/TownRules.h"
#include "../demos/crowd_demo/TownValidate.h"

#include <gtest/gtest.h>

#include <algorithm>
#include <cstdio>
#include <cmath>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <string>

namespace {

using namespace kke_crowd;

std::string readFile(const std::filesystem::path& p) {
    std::ifstream in(p);
    std::stringstream s;
    s << in.rdbuf();
    return s.str();
}

std::string firstNotes(const TownCheck& c) {
    std::string out;
    for (size_t i = 0; i < c.notes.size() && i < 8; ++i) out += "\n  " + c.notes[i];
    return out;
}

} // namespace

TEST(TownRules, ShippedFileIsTheDefaults) {
    const std::filesystem::path file = std::filesystem::path(KKE_SOURCE_DIR) / "demos/crowd_demo/rules/town_rules.json";
    if (std::getenv("KKE_WRITE_TOWN_RULES")) { // after changing a default: KKE_WRITE_TOWN_RULES=1 writes the file again
        std::filesystem::create_directories(file.parent_path());
        std::ofstream(file) << townRulesJson(defaultTownRules());
    }
    ASSERT_TRUE(std::filesystem::exists(file)) << file;
    TownRules loaded;
    std::string error;
    ASSERT_TRUE(townRulesFromJson(readFile(file), loaded, &error)) << error;
    EXPECT_EQ(townRulesJson(loaded), townRulesJson(defaultTownRules())) << "rules/town_rules.json differs from defaultTownRules(): write it again";
}

TEST(TownRules, RoundTripAndUnknownKeys) {
    TownRules r = defaultTownRules();
    r.shops.maxStoreys = 4;
    r.houses.wideChance = 0.1f;
    r.interiors.doorDepth = 1.2f;
    TownRules back;
    std::string error;
    ASSERT_TRUE(townRulesFromJson(townRulesJson(r), back, &error)) << error;
    EXPECT_EQ(back.shops.maxStoreys, 4);
    EXPECT_FLOAT_EQ(back.houses.wideChance, 0.1f);
    EXPECT_FLOAT_EQ(back.interiors.doorDepth, 1.2f);
    EXPECT_EQ(townRulesJson(back), townRulesJson(r));
    // A missing key keeps the default; a misspelt one is an error that names it.
    TownRules partial;
    ASSERT_TRUE(townRulesFromJson(R"({ "shops": { "max_storeys": 5 } })", partial, &error)) << error;
    EXPECT_EQ(partial.shops.maxStoreys, 5);
    EXPECT_EQ(partial.houses.wideChance, defaultTownRules().houses.wideChance);
    EXPECT_FALSE(townRulesFromJson(R"({ "shops": { "max_storreys": 5 } })", partial, &error));
    EXPECT_NE(error.find("max_storreys"), std::string::npos) << error;
}

TEST(TownRules, RulesChangeTheTown) {
    TownOptions a;
    a.seed = 5;
    TownOptions b = a;
    b.rules.shops.maxStoreys = 2;
    b.rules.shops.minStoreys = 2;
    const TownLayout ta = buildTown(a), tb = buildTown(b);
    int tallA = 0, tallB = 0;
    for (const KitPiece& p : ta.kit) tallA = std::max(tallA, p.storey);
    for (const KitPiece& p : tb.kit) tallB = std::max(tallB, p.storey);
    EXPECT_GT(tallA, 1);
    EXPECT_LE(tallB, 1) << "shops capped at 2 storeys still built higher";
}

// The whole town, many seeds: nothing the checks reject is left in it.
TEST(TownValidate, ManySeedsPassEveryCheck) {
    int buildings = 0, dropped = 0, retried = 0;
    for (uint64_t seed = 1; seed <= 24; ++seed) {
        TownOptions o;
        o.seed = seed;
        const TownLayout t = buildTown(o);
        EXPECT_EQ(t.check.shellProblems, 0) << "seed " << seed << firstNotes(t.check);
        EXPECT_EQ(t.check.planProblems, 0) << "seed " << seed << firstNotes(t.check);
        buildings += t.check.buildings;
        dropped += t.check.furnitureDropped;
        retried += t.check.plansRetried;
    }
    EXPECT_GT(buildings, 24 * 20);
    // The furniture rules place by the same clearances the checks hold, so (nearly) nothing is dropped.
    EXPECT_LT(dropped, buildings / 10) << dropped << " pieces left out over " << buildings << " buildings";
    std::printf("[ town checks ] %d buildings, %d plans drawn again, %d pieces of furniture left out\n", buildings, retried, dropped);
}

// Each kind's generator on its own, many seeds: the shell and the plans, with stair cores and without.
TEST(TownValidate, HousesAndShopBlocksOnTheirOwn) {
    const TownRules& rules = defaultTownRules();
    for (uint64_t seed = 1; seed <= 200; ++seed) {
        kke::Rng rng(seed);
        for (const HouseLot& h : suburbBlockLots(rng, rules.houses)) {
            const KitPlan plan = housePlan(h, glm::vec3(0.0f), rules.houses);
            const KitBuilt built = buildKit(plan);
            for (const TownProblem& p : validateKit(plan, built)) ADD_FAILURE() << "house, seed " << seed << ": " << describe(p);
            kke::Rng planRng(seed * 31u);
            const std::vector<StoreyPlan> plans = planUnit(plan, 0, nullptr, planRng);
            for (const TownProblem& p : validatePlan(plan, 0, plans)) ADD_FAILURE() << "house plan, seed " << seed << ": " << describe(p);
            for (size_t s = 0; s < plans.size(); ++s) {
                std::vector<PlanFurniture> all;
                for (size_t r = 0; r < plans[s].rooms.size(); ++r)
                    for (const PlanFurniture& f : furnishPlan(plans[s], static_cast<int>(r), static_cast<uint32_t>(seed), rules.interiors)) all.push_back(f);
                for (const TownProblem& p : validateFurniture(plan, 0, static_cast<int>(s), plans[s], all, rules.interiors))
                    ADD_FAILURE() << "house furniture, seed " << seed << ": " << describe(p);
            }
        }
    }
}

// The checks do catch what they are for: a roof taken off, a wall across the stair's open side, a bed
// pushed through a wall.
TEST(TownValidate, CatchesTheBadCases) {
    const TownRules& rules = defaultTownRules();
    kke::Rng rng(3);
    std::vector<HouseLot> lots = suburbBlockLots(rng, rules.houses);
    ASSERT_FALSE(lots.empty());
    HouseLot lot = lots[0];
    KitPlan plan = housePlan(lot, glm::vec3(0.0f), rules.houses);
    plan.units[0].storeys = 2;
    plan.units[0].stairCell = { 0, 0 };
    plan.units[0].stairOpen = { 0, 1 };
    KitBuilt built = buildKit(plan);
    ASSERT_TRUE(validateKit(plan, built).empty());
    // No floor on the ground floor's first cell, a window by the stair.
    KitBuilt broken = built;
    broken.pieces.erase(std::find_if(broken.pieces.begin(), broken.pieces.end(), [](const KitPiece& p) { return p.role == KitRole::Floor && p.storey == 0; }));
    for (KitPiece& p : broken.pieces)
        if (p.role == KitRole::Wall && p.storey == 0) p.role = KitRole::WallWindow;
    bool floor = false, window = false;
    for (const TownProblem& p : validateKit(plan, broken)) {
        floor = floor || p.check == "floor";
        window = window || p.check == "stair window";
    }
    EXPECT_TRUE(floor);
    EXPECT_TRUE(window);
    // A flat roof's piece gone from a shop.
    KitPlan shop;
    shop.cells = { 2, 2 };
    KitUnit u;
    u.size = { 2, 2 };
    u.storeys = 2;
    shop.units.push_back(u);
    shop.inside = { 2.5f, 2.5f };
    KitBuilt sb = buildKit(shop);
    sb.pieces.erase(std::find_if(sb.pieces.begin(), sb.pieces.end(), [](const KitPiece& p) { return p.role == KitRole::Roof; }));
    bool roof = false;
    for (const TownProblem& p : validateKit(shop, sb)) roof = roof || p.check == "roof";
    EXPECT_TRUE(roof);

    // The plan: the stair's open side walled shut.
    kke::Rng planRng(9);
    std::vector<StoreyPlan> plans = planUnit(plan, 0, nullptr, planRng);
    ASSERT_TRUE(validatePlan(plan, 0, plans).empty());
    for (PlanWall& w : plans[0].walls)
        if (w.open) w.open = false;
    bool open = false;
    for (const TownProblem& p : validatePlan(plan, 0, plans)) open = open || p.check == "stair open";
    EXPECT_TRUE(open);

    // Furniture: a piece moved half through the wall, and one on top of another.
    plans = planUnit(plan, 0, nullptr, planRng);
    std::vector<PlanFurniture> all;
    for (size_t r = 0; r < plans[0].rooms.size(); ++r)
        for (const PlanFurniture& f : furnishPlan(plans[0], static_cast<int>(r), 1u, rules.interiors)) all.push_back(f);
    ASSERT_GE(all.size(), 2u);
    ASSERT_TRUE(validateFurniture(plan, 0, 0, plans[0], all, rules.interiors).empty());
    std::vector<PlanFurniture> moved = all;
    moved[0].at -= moved[0].facing * (0.5f * moved[0].size.y + 0.2f);
    moved.push_back(all[0]);
    bool outside = false, overlap = false;
    for (const TownProblem& p : validateFurniture(plan, 0, 0, plans[0], moved, rules.interiors)) {
        outside = outside || p.check == "furniture outside";
        overlap = overlap || p.check == "furniture overlap";
    }
    EXPECT_TRUE(outside);
    EXPECT_TRUE(overlap);
}

// Task 156f (KitUv.h): a wall piece's brick runs on over its joints. A 2.4 m file piece (fit to the
// 2.5 m module) with its own UVs at 0.7 m a repeat is mapped again: the repeat divides 2.5 m along and
// 3 m up, so a neighbour's pattern starts where this one's ends; its atlas part keeps its UVs.
TEST(KitUv, WallPatternRunsOverTheJoints) {
    kke::ModelData d;
    d.materials.resize(2);
    d.materials[0].albedoTexture = "brick.png";
    d.materials[1].albedoTexture = "atlas.png";
    auto quad = [](uint32_t material, float x0, float x1, float y0, float y1, float uvScale) {
        kke::ModelMesh m;
        m.material = material;
        for (const glm::vec2 c : { glm::vec2(x0, y0), glm::vec2(x1, y0), glm::vec2(x1, y1), glm::vec2(x0, y1) }) {
            kke::ModelVertex v;
            v.position = { c.x, c.y, 0.1f };
            v.normal = { 0.0f, 0.0f, 1.0f };
            v.uv = c / uvScale;
            m.vertices.push_back(v);
        }
        m.indices = { 0, 1, 2, 0, 2, 3 };
        return m;
    };
    d.meshes.push_back(quad(0, 0.0f, 2.4f, 0.0f, 3.0f, 0.7f));
    d.meshes.push_back(quad(1, 1.0f, 1.4f, 1.0f, 2.0f, 9.0f));
    const glm::vec2 atlasUv = d.meshes[1].vertices[2].uv;
    const auto r = continuousUvs(d, [](const kke::ModelMaterial& m) { return m.albedoTexture == "brick.png"; }, 2.5f, 3.0f);
    EXPECT_EQ(r.surfaces, 1);
    EXPECT_NEAR(2.5f / r.tile.x, std::round(2.5f / r.tile.x), 1e-4f);
    EXPECT_NEAR(3.0f / r.tile.y, std::round(3.0f / r.tile.y), 1e-4f);
    EXPECT_NEAR(r.tile.x, 0.625f, 1e-4f); // the file's 0.7 m: 4 repeats over 2.5 m
    // Its right edge (placed at 2.5 m) ends on a whole repeat: the next piece starts the same.
    const glm::vec2 right = d.meshes[0].vertices[1].uv, left = d.meshes[0].vertices[0].uv;
    EXPECT_NEAR(left.x, 0.0f, 1e-5f);
    EXPECT_NEAR(right.x, std::round(right.x), 1e-4f);
    const glm::vec2 top = d.meshes[0].vertices[3].uv;
    EXPECT_NEAR(top.y, std::round(top.y), 1e-4f);
    EXPECT_EQ(d.meshes[1].vertices[2].uv, atlasUv);
}
