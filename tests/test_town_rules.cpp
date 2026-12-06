// Task 156e: the town's rule sets per kind of generation (demos/crowd_demo/src/TownRules.h) and the checks
// every result must pass (TownValidate.h), over many seeds: no top cell without its roof, no stair that
// opens onto a wall, no doorway beside a flight, no furniture outside its room, in a doorway or on
// another piece (Kees 2026-11-15: "a stair in front of a wall, stores without roof").

#include "../demos/crowd_demo/src/KitUv.h"
#include "khy/Index.h"
#include "../demos/crowd_demo/src/RoomClutter.h"
#include "../demos/crowd_demo/src/TownGrammar.h"
#include "../demos/crowd_demo/src/TownLayout.h"
#include "../demos/crowd_demo/src/TownRules.h"
#include "../demos/crowd_demo/src/TownValidate.h"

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

using namespace khy_crowd;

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
    const std::filesystem::path file = std::filesystem::path(KHY_SOURCE_DIR) / "demos/crowd_demo/rules/town_rules.json";
    if (std::getenv("KHY_WRITE_TOWN_RULES")) { // after changing a default: KHY_WRITE_TOWN_RULES=1 writes the file again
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
    // Task 156i: the shopping and office districts have their own storeys.
    for (ShopRules* r : { &b.rules.shops, &b.rules.shopping, &b.rules.offices }) {
        r->maxStoreys = 2;
        r->minStoreys = 2;
    }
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
        EXPECT_EQ(t.check.circulationProblems, 0) << "seed " << seed << firstNotes(t.check); // task 156i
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
        khy::Rng rng(seed);
        for (const HouseLot& h : suburbBlockLots(rng, rules.houses)) {
            const KitPlan plan = housePlan(h, glm::vec3(0.0f), rules.houses);
            const KitBuilt built = buildKit(plan);
            for (const TownProblem& p : validateKit(plan, built)) ADD_FAILURE() << "house, seed " << seed << ": " << describe(p);
            khy::Rng planRng(seed * 31u);
            const std::vector<StoreyPlan> plans = planUnit(plan, 0, nullptr, planRng);
            for (const TownProblem& p : validatePlan(plan, 0, plans)) ADD_FAILURE() << "house plan, seed " << seed << ": " << describe(p);
            for (const TownProblem& p : validateCirculation(plan, 0, plans)) ADD_FAILURE() << "house circulation, seed " << seed << ": " << describe(p);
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
    khy::Rng rng(3);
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
    khy::Rng planRng(9);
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
    khy::ModelData d;
    d.materials.resize(2);
    d.materials[0].albedoTexture = "brick.png";
    d.materials[1].albedoTexture = "atlas.png";
    auto quad = [](uint32_t material, float x0, float x1, float y0, float y1, float uvScale) {
        khy::ModelMesh m;
        m.material = material;
        for (const glm::vec2 c : { glm::vec2(x0, y0), glm::vec2(x1, y0), glm::vec2(x1, y1), glm::vec2(x0, y1) }) {
            khy::ModelVertex v;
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
    const auto r = continuousUvs(d, [](const khy::ModelMaterial& m) { return m.albedoTexture == "brick.png"; }, 2.5f, 3.0f);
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

// Task 156d (RoomClutter.h): the small things by WFC on a grid: only where their spot is offered, never
// two side by side, no more than their max, and the same seed the same result.
TEST(RoomClutter, ScatterKeepsItsRules) {
    ScatterGrid g;
    g.width = 8;
    g.height = 6;
    const size_t n = 48;
    g.usable.assign(n, 1);
    g.wall.assign(n, 0);
    g.corner.assign(n, 0);
    g.inward.assign(n, glm::vec2(0.0f, 1.0f));
    g.away.assign(n, glm::vec2(0.0f));
    for (int x = 0; x < 8; ++x) g.wall[static_cast<size_t>(x)] = 1; // the row y = 0 along a wall
    g.corner[0] = 1;
    g.usable[20] = 0;
    const std::vector<ClutterRule> items{ { "plant", { 0.4f, 0.4f }, ClutterSpot::Corner, 5.0f, 1 },
                                          { "bin", { 0.4f, 0.4f }, ClutterSpot::Wall, 5.0f, 2 },
                                          { "stool", { 0.4f, 0.4f }, ClutterSpot::Floor, 1.0f, 3 } };
    for (uint64_t seed = 1; seed <= 50; ++seed) {
        std::string failure;
        const std::vector<Scattered> a = wfcScatter(g, items, 2.0f, 5, seed, &failure);
        EXPECT_TRUE(failure.empty()) << failure;
        EXPECT_LE(a.size(), 5u);
        std::vector<int> count(3, 0), at(n, -1);
        for (const Scattered& s : a) {
            const int x = static_cast<int>(std::floor((s.at.x - g.origin.x) / g.cell)), y = static_cast<int>(std::floor((s.at.y - g.origin.y) / g.cell));
            const size_t i = khy::toIndex(x + y * g.width);
            ASSERT_LT(i, n);
            EXPECT_TRUE(g.usable[i]);
            if (items[static_cast<size_t>(s.item)].spot == ClutterSpot::Wall) {
                EXPECT_TRUE(g.wall[i]);
            }
            if (items[static_cast<size_t>(s.item)].spot == ClutterSpot::Corner) {
                EXPECT_TRUE(g.corner[i]);
            }
            ++count[static_cast<size_t>(s.item)];
            at[i] = s.item;
        }
        for (size_t k = 0; k < 3; ++k) EXPECT_LE(count[k], items[k].max);
        for (int y = 0; y < g.height; ++y)
            for (int x = 0; x + 1 < g.width; ++x) {
                const size_t i = khy::toIndex(x + y * g.width);
                EXPECT_FALSE(at[i] >= 0 && at[i + 1] >= 0) << "two things side by side, seed " << seed;
                if (y + 1 < g.height) {
                    EXPECT_FALSE(at[i] >= 0 && at[i + static_cast<size_t>(g.width)] >= 0) << "seed " << seed;
                }
            }
        const std::vector<Scattered> b = wfcScatter(g, items, 2.0f, 5, seed);
        ASSERT_EQ(a.size(), b.size());
        for (size_t k = 0; k < a.size(); ++k) EXPECT_EQ(a[k].at, b[k].at);
    }
}

// The whole town dressed: rooms get their small things, tops and pictures, gardens their things, the
// solver never gives up, and everything still passes the furniture checks (else it was left out).
TEST(RoomClutter, TownIsDressedAndChecked) {
    TownOptions o;
    o.seed = 4;
    const TownLayout dressed = buildTown(o);
    const TownCheck& c = dressed.check;
    EXPECT_EQ(c.clutterFailed, 0) << firstNotes(c);
    // Task 156m: a small thing only goes where every room and every piece can still be walked to (Kees 2026-12-06: the
    // one rule of a livable town), so a few spots a thing used to stand in are now left free: 43 for this seed, was 50+.
    EXPECT_GT(c.clutterPlaced, 40);
    EXPECT_EQ(c.walkProblems, 0) << firstNotes(c);
    EXPECT_GT(c.topsPlaced, 50);
    EXPECT_GT(c.artHung, 20);
    EXPECT_GT(c.gardenItems, 10);
    EXPECT_LT(c.furnitureDropped, c.clutterPlaced / 5 + 5) << firstNotes(c);
    std::printf("[ town dressing ] %d small things, %d on tops, %d pictures, %d garden things, %d left out\n", c.clutterPlaced, c.topsPlaced, c.artHung, c.gardenItems,
                c.furnitureDropped);
    o.dress = false;
    const TownLayout bare = buildTown(o);
    EXPECT_EQ(bare.check.clutterPlaced + bare.check.topsPlaced + bare.check.artHung + bare.check.gardenItems, 0);
    EXPECT_LT(bare.pieces.size(), dressed.pieces.size());
    // The buildings and their furniture are the same either way: dressing draws its own numbers.
    EXPECT_EQ(bare.kit.size(), dressed.kit.size());
    o.dress = true;
    EXPECT_EQ(buildTown(o).pieces.size(), dressed.pieces.size());
}

// Task 156g: the rooms' and gardens' things come from POLYGON Town first (by bare name SM_Prop_Rug_01
// was POLYGON Dungeon's, the drawers Heist's), and a model bigger than the real thing is scaled to its
// rule's footprint (ModelFit: the bath mat 1.66 m wide in the pack, 1.0 m in the room).
TEST(TownRules, RoomThingsTakeTheirPackAndRealSize) {
    const TownRules& r = defaultTownRules();
    EXPECT_EQ(r.interiors.pack, "POLYGON_Town");
    const ModelFit* mat = r.interiors.fitFor("SM_Prop_BathroomRug_01");
    ASSERT_NE(mat, nullptr);
    EXPECT_TRUE(mat->stretch) << "task 156j: the bath mat stretched to its 1.0 x 0.6 m spot";
    EXPECT_EQ(r.interiors.fitFor("SM_Prop_Couch_01"), nullptr);
    // Through the JSON and back, and a fit without a scale is refused.
    TownRules back;
    std::string error;
    ASSERT_TRUE(townRulesFromJson(townRulesJson(r), back, &error)) << error;
    ASSERT_EQ(back.interiors.models.size(), r.interiors.models.size());
    EXPECT_FALSE(townRulesFromJson(R"({ "interiors": { "models": [ { "model": "SM_Prop_Stool_01", "scale": 0 } ] } })", back, &error));

    TownOptions o;
    o.seed = 4;
    const TownLayout town = buildTown(o);
    int inRooms = 0, mats = 0, gardens = 0;
    for (const TownPiece& p : town.pieces) {
        if (p.interior) {
            ++inRooms;
            EXPECT_EQ(p.preferPack, "POLYGON_Town") << p.model;
        }
        if (p.model == "SM_Prop_BathroomRug_01") {
            ++mats;
            EXPECT_FLOAT_EQ(p.fitScale, mat->scale);
            EXPECT_NEAR(p.scale, p.fitScale, 1e-4f) << "placed at its fitted size";
            EXPECT_NEAR(p.stretchTo.x, 1.0f, 1e-4f);
            EXPECT_NEAR(p.stretchTo.y, 0.6f, 1e-4f);
        }
        if (!p.interior && !p.preferPack.empty()) ++gardens;
    }
    EXPECT_GT(inRooms, 100);
    EXPECT_GT(mats, 0);
    EXPECT_GT(gardens, 10);
}
