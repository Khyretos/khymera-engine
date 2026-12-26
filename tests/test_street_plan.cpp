// khy/StreetPlan.h (G485): many houses along streets, each facing its street, every one livable, with numbers.
#include "TestEnv.h"
#include "khy/StreetPlan.h"
#include "khy/ScriptVM.h"

#include <gtest/gtest.h>

#include <algorithm>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <lua.h>
#include <string>
#include <cstdlib>

using namespace khy::streetplan;

TEST(StreetPlan, SampleTownIsTheEighteenHomesOfTheLayout) {
    const Town t = sampleTown();
    EXPECT_EQ(t.lots.size(), 8u);
    EXPECT_EQ(t.homes, 18) << "12 row homes, 4 semi homes, 2 villas";
    const Summary s = build(t);
    EXPECT_EQ(s.houses, 8);
    EXPECT_EQ(s.homes, 18);
    EXPECT_EQ(s.livable, 8) << (s.notLivable.empty() ? "" : s.notLivable.front());
    EXPECT_EQ(s.overlaps, 0);
    if (std::getenv("KHY_TOWN_DUMP")) // lot rows for a picture: street, south, type, plot x0 z0 x1 z1
        for (const Placement& p : t.lots)
            std::printf("[town lot] %d %d %s %.2f %.2f %.2f %.2f\n", p.street, p.south ? 1 : 0, khy::housekit::typeName(p.building.type),
                        double(p.ground.min.x), double(p.ground.min.y), double(p.ground.max.x), double(p.ground.max.y));
    std::printf("[street plan] test town: %d houses, %d homes, %d pieces, %.0f m2 of ground, %zu streets, built in %.0f ms (slowest %.0f ms)\n",
                s.houses, s.homes, s.pieces, s.groundM2, t.streets.size(), s.buildMs, s.slowestMs);
}

TEST(StreetPlan, HousesFaceTheirStreetAndStayOnTheirSide) {
    const Town t = sampleTown();
    for (const Placement& p : t.lots) {
        const Street& st = t.streets[static_cast<size_t>(p.street)];
        if (p.south) {
            EXPECT_FLOAT_EQ(p.yaw, 3.14159265358979f);
            EXPECT_LE(p.ground.max.y, st.z - 3.99f);
        } else {
            EXPECT_FLOAT_EQ(p.yaw, 0.0f);
            EXPECT_GE(p.ground.min.y, st.z + 3.99f);
        }
    }
}

TEST(StreetPlan, TheSameSeedMakesTheSameTownAndAnotherSeedAnotherOne) {
    const Town a = sampleTown(5), b = sampleTown(5), c = sampleTown(6);
    ASSERT_EQ(a.lots.size(), b.lots.size());
    for (size_t i = 0; i < a.lots.size(); ++i) {
        EXPECT_FLOAT_EQ(a.lots[i].origin.x, b.lots[i].origin.x);
        EXPECT_FLOAT_EQ(a.lots[i].origin.y, b.lots[i].origin.y);
    }
    bool differs = false;
    for (size_t i = 0; i < a.lots.size(); ++i) differs = differs || a.lots[i].origin.x != c.lots[i].origin.x;
    EXPECT_TRUE(differs);
}

TEST(StreetPlan, AMassOfHousesIsAllLivableWithNoOverlap) {
    for (uint32_t seed : { 1u, 2u, 3u }) {
        const Town t = layout(massParams(60, seed));
        const Summary s = build(t);
        EXPECT_EQ(s.houses, 60);
        EXPECT_EQ(s.livable, 60) << (s.notLivable.empty() ? "" : s.notLivable.front());
        EXPECT_EQ(s.overlaps, 0) << "seed " << seed;
        EXPECT_GT(t.streets.size(), 1u);
        std::printf("[street plan] mass seed %u: %d houses, %d homes, %d pieces, %zu streets, built in %.0f ms (slowest %.0f ms)\n", seed,
                    s.houses, s.homes, s.pieces, t.streets.size(), s.buildMs, s.slowestMs);
    }
}

namespace {
// Two row houses facing each other across a street (one turned 180 degrees), a villa turned 90 degrees, and keys of the game's own.
const char* kLayout = R"({
  "park": {"x": 10, "z": 10}, "drempels": [[1, 2]],
  "streets": [{"id": "ring", "width": 8, "points": [[0, 0], [60, 0]], "speedBump": true}],
  "lots": [
    {"building": "row", "units": 3, "seed": 5, "pos": [2, 4], "yaw": 0, "street": "ring"},
    {"building": "row", "units": 3, "seed": 6, "pos": [30, -4], "yaw": 180, "street": "ring"},
    {"building": "villa", "seed": 7, "pos": [80, 40], "yaw": 90, "street": "ring", "mood": "x"}
  ]
})";
} // namespace

TEST(StreetPlan, ALayoutFileGivesLotsPlotsAndTheirOwnKeysAreIgnored) {
    Town t;
    std::string why;
    ASSERT_TRUE(parseLayout(kLayout, &t, &why)) << why;
    ASSERT_EQ(t.lots.size(), 3u);
    ASSERT_EQ(t.streets.size(), 1u);
    EXPECT_EQ(t.streets[0].id, "ring");
    EXPECT_EQ(t.streets[0].points.size(), 2u);
    EXPECT_EQ(t.lots[0].streetId, "ring");
    EXPECT_NEAR(t.lots[1].yaw, 3.14159265f, 1e-4f);
    EXPECT_EQ(t.homes, 7);
    const Summary s = build(t);
    EXPECT_EQ(s.livable, 3) << (s.notLivable.empty() ? "" : s.notLivable.front());
    EXPECT_EQ(s.overlaps, 0);
    // The turned villa's ground is a rectangle turned a quarter: its box is wider in z than in x or the other way round as its local one.
    const Placement& v = t.lots[2];
    const float localW = v.groundLocal.max.x - v.groundLocal.min.x, localD = v.groundLocal.max.y - v.groundLocal.min.y;
    EXPECT_NEAR(v.ground.max.x - v.ground.min.x, localD, 0.01f);
    EXPECT_NEAR(v.ground.max.y - v.ground.min.y, localW, 0.01f);
}

TEST(StreetPlan, LotsOnTopOfEachOtherAreCountedAndBadFilesRefused) {
    Town t;
    std::string why;
    ASSERT_TRUE(parseLayout(R"({"lots":[{"building":"row","pos":[0,0]},{"building":"row","pos":[5,3],"yaw":30}]})", &t, &why));
    EXPECT_EQ(build(t).overlaps, 1);
    EXPECT_FALSE(parseLayout("not json", &t, &why));
    EXPECT_FALSE(parseLayout(R"({"lots":[{"building":"castle","pos":[0,0]}]})", &t, &why));
    EXPECT_NE(why.find("lot 1"), std::string::npos);
    EXPECT_FALSE(parseLayout(R"({"lots":[{"building":"row"}]})", &t, &why));
    EXPECT_FALSE(parseLayout(R"({"streets":[{"points":[[1]]}],"lots":[]})", &t, &why));
    // A value of the wrong kind is said, not thrown (review R26: it switched the editor off).
    for (const char* bad : { R"({"lots":[{"building":"row","pos":["0",0]}]})", R"({"lots":[{"building":"row","pos":[0,0],"yaw":"north"}]})",
                             R"({"lots":[{"building":7,"pos":[0,0]}]})", R"({"lots":[3]})", R"({"streets":[5],"lots":[]})" }) {
        why.clear();
        EXPECT_FALSE(parseLayout(bad, &t, &why)) << bad;
        EXPECT_NE(why.find("wrong kind"), std::string::npos) << bad << ": " << why;
    }
}

TEST(StreetPlan, HouseLayoutInLuaGivesTheLotsWithTheirVerdict) {
    const std::filesystem::path dir = khy_test::tempRoot() / "khy_street_plan_lua";
    std::filesystem::create_directories(dir / "levels");
    std::ofstream(dir / "levels" / "t.layout.json") << kLayout;
    khy::ScriptVM vm;
    const std::string folder = dir.string();
    khy::housekit::bindLua(vm, [folder] { return std::string(folder); }, {});
    ASSERT_TRUE(vm.runString(R"(
      local t = house.layout { file = "t" }
      n = #t.lots
      livable = t.livable
      overlaps = t.overlaps
      first = t.lots[1].building .. " " .. t.lots[1].units .. " " .. t.lots[1].seed .. " " .. tostring(t.lots[1].livable) .. " " .. t.lots[1].street
      pos = string.format("%.1f %.1f", t.lots[1].pos.x, t.lots[1].pos.z)
      yaw = t.lots[3].yaw
      local h = house.plan { type = t.lots[1].building, units = t.lots[1].units, seed = t.lots[1].seed }
      samePieces = tostring(#h.pieces == t.lots[1].pieces)
      noFile = tostring(pcall(house.layout, { file = "nothing" }))
      noArg = tostring(pcall(house.layout, {}))
    )", "console")) << (vm.errors().empty() ? std::string() : vm.errors().back().message);
    auto str = [&](const char* name) {
        vm.pushEnv("console");
        lua_getfield(vm.state(), -1, name);
        std::string s = lua_isstring(vm.state(), -1) ? lua_tostring(vm.state(), -1) : "";
        lua_pop(vm.state(), 2);
        return s;
    };
    EXPECT_EQ(str("n"), "3");
    EXPECT_EQ(str("livable"), "3");
    EXPECT_EQ(str("overlaps"), "0");
    EXPECT_EQ(str("first"), "row 3 5 true ring");
    EXPECT_EQ(str("pos"), "2.0 4.0");
    EXPECT_EQ(str("yaw"), "90.0");
    EXPECT_EQ(str("samePieces"), "true");
    EXPECT_EQ(str("noFile"), "false");
    EXPECT_EQ(str("noArg"), "false");
    std::filesystem::remove_all(dir);
}

TEST(StreetPlan, ALotsFrameIsWhereItsGroundStandsAndReadsBack) {
    // G899 follow-up: the editor's Town layout panel puts a gizmo on a lot with lotFrame and writes the drag back with
    // lotFromFrame; its ground lines must be where the game builds the house (the town at `origin`).
    Town t;
    std::string why;
    ASSERT_TRUE(parseLayout(R"({"lots":[{"building":"row","units":3,"seed":4,"pos":[12.5,40],"yaw":30}]})", &t, &why)) << why;
    ASSERT_EQ(t.lots.size(), 1u);
    const Placement& lot = t.lots[0];
    const glm::vec3 origin(300.0f, 2.0f, 180.0f);
    const glm::mat4 frame = lotFrame(origin, lot.origin, 30.0f);
    glm::vec2 corners[4];
    groundCorners(lot, corners);
    const glm::vec2 lo = lot.groundLocal.min, hi = lot.groundLocal.max;
    const glm::vec2 local[4] = { lo, { hi.x, lo.y }, hi, { lo.x, hi.y } };
    for (int i = 0; i < 4; ++i) {
        const glm::vec3 world = glm::vec3(frame * glm::vec4(local[i].x, 0.0f, local[i].y, 1.0f));
        EXPECT_NEAR(world.x, origin.x + corners[i].x, 1e-3f) << i;
        EXPECT_NEAR(world.y, origin.y, 1e-4f) << i;
        EXPECT_NEAR(world.z, origin.z + corners[i].y, 1e-3f) << i;
    }
    glm::vec2 pos;
    float yaw = 0.0f;
    lotFromFrame(frame, origin, pos, yaw);
    EXPECT_FLOAT_EQ(pos.x, 12.5f);
    EXPECT_FLOAT_EQ(pos.y, 40.0f);
    EXPECT_NEAR(yaw, 30.0f, 0.05f);
    lotFromFrame(lotFrame(origin, { -3.0f, 7.25f }, 270.0f), origin, pos, yaw);
    EXPECT_NEAR(yaw, 270.0f, 0.05f) << "a turn past 180 reads 0..360, as the file writes it";
    EXPECT_FLOAT_EQ(pos.y, 7.25f);
}

TEST(StreetPlan, AGeneratedTownIsAllLivableWithCrossStreetsAndTheMixAsked) {
    GenerateParams g;
    g.count = 40;
    g.seed = 7;
    const Town t = generate(g);
    ASSERT_EQ(t.lots.size(), 40u);
    const Summary s = build(t);
    EXPECT_EQ(s.overlaps, 0);
    EXPECT_EQ(s.livable, s.houses) << (s.notLivable.empty() ? "" : s.notLivable.front());
    int kinds[3] = { 0, 0, 0 };
    for (const Placement& p : t.lots) ++kinds[p.building.type == khy::housekit::Type::Row ? 0 : (p.building.type == khy::housekit::Type::Semi ? 1 : 2)];
    EXPECT_NEAR(kinds[0], 40 * 4 / 6, 1) << "4 rows in every 6";
    EXPECT_NEAR(kinds[1], 40 / 6, 1);
    EXPECT_NEAR(kinds[2], 40 / 6, 1);
    int cross = 0;
    float east = 0.0f;
    for (const Street& st : t.streets)
        if (!st.points.empty()) {
            ++cross;
            east = std::max(east, st.points.front().x);
        }
    EXPECT_EQ(cross, 2) << "one cross street at each end";
    for (const Placement& p : t.lots) { // no lot on a cross street (each is 8 m wide)
        EXPECT_GE(p.ground.min.x, -0.01f);
        EXPECT_LE(p.ground.max.x, east - 3.99f);
    }
    GenerateParams villas = g;
    villas.rowWeight = villas.semiWeight = 0.0f;
    for (const Placement& p : generate(villas).lots) EXPECT_EQ(p.building.type, khy::housekit::Type::Villa);
}

TEST(StreetPlan, AGeneratedTownWrittenAsALayoutFileReadsBackAsTheSameTown) {
    GenerateParams g;
    g.count = 18;
    g.seed = 3;
    const Town t = generate(g);
    Town back;
    std::string why;
    ASSERT_TRUE(parseLayout(toLayoutJson(t), &back, &why)) << why;
    ASSERT_EQ(back.lots.size(), t.lots.size());
    EXPECT_EQ(back.streets.size(), t.streets.size());
    for (size_t i = 0; i < t.lots.size(); ++i) {
        EXPECT_NEAR(back.lots[i].origin.x, t.lots[i].origin.x, 1e-3f);
        EXPECT_NEAR(back.lots[i].origin.y, t.lots[i].origin.y, 1e-3f);
        EXPECT_NEAR(back.lots[i].yaw, t.lots[i].yaw, 1e-3f);
        EXPECT_EQ(houseFor(back, i).pieces.size(), houseFor(t, i).pieces.size()) << "lot " << i << ": the file gives the same house";
    }
    const Summary s = build(back);
    EXPECT_EQ(s.overlaps, 0);
    EXPECT_EQ(s.livable, s.houses);
}

TEST(StreetPlan, HouseGenerateInLuaSavesALayoutFileThatHouseLayoutReads) {
    const std::filesystem::path dir = khy_test::tempRoot() / "khy_street_plan_generate";
    std::filesystem::remove_all(dir);
    std::filesystem::create_directories(dir);
    khy::ScriptVM vm;
    const std::string folder = dir.string();
    khy::housekit::bindLua(vm, [folder] { return std::string(folder); }, {});
    ASSERT_TRUE(vm.runString(R"(
      local t = house.generate { count = 12, seed = 5, mix = { row = 1, semi = 1, villa = 0 }, save = "gen" }
      n = #t.lots
      livable = t.livable
      overlaps = t.overlaps
      streets = #t.data.streets
      local back = house.layout { file = "gen" }
      same = tostring(#back.lots == n and back.lots[1].seed == t.lots[1].seed and back.lots[n].pos.x == t.lots[n].pos.x)
      noVilla = "true"
      for _, l in ipairs(t.lots) do if l.building == "villa" then noVilla = "false" end end
      badCount = tostring(pcall(house.generate, { count = 0 }))
      badSave = tostring(pcall(house.generate, { save = "../x" }))
      badMix = tostring(pcall(house.generate, { mix = { row = 0 } }))
    )", "console")) << (vm.errors().empty() ? std::string() : vm.errors().back().message);
    auto str = [&](const char* name) {
        vm.pushEnv("console");
        lua_getfield(vm.state(), -1, name);
        std::string s = lua_isstring(vm.state(), -1) ? lua_tostring(vm.state(), -1) : "";
        lua_pop(vm.state(), 2);
        return s;
    };
    EXPECT_EQ(str("n"), "12");
    EXPECT_EQ(str("livable"), "12");
    EXPECT_EQ(str("overlaps"), "0");
    EXPECT_EQ(str("same"), "true");
    EXPECT_EQ(str("noVilla"), "true");
    EXPECT_EQ(str("badCount"), "false");
    EXPECT_EQ(str("badSave"), "false");
    EXPECT_EQ(str("badMix"), "false");
    EXPECT_GE(std::stoi(str("streets")), 3) << "the long streets and the 2 cross streets";
    EXPECT_TRUE(std::filesystem::exists(dir / "levels" / "gen.layout.json"));
    std::filesystem::remove_all(dir);
}
