// Kit tags (kke/Kit.h, docs/KITS.md, task 171): the guess, the files, the shipped kits, and the
// generators that read them.
#include "../demos/crowd_demo/src/CityKit.h"

#include "kke/Gen.h"
#include "kke/Kit.h"

#include <gtest/gtest.h>

#include <cmath>
#include <filesystem>
#include <fstream>
#include <map>
#include <set>
#include <sstream>

using namespace kke;

namespace {

std::filesystem::path kitsDir() { return std::filesystem::path(KKE_SOURCE_DIR) / "assets" / "kits"; }

// The shipped kits, from the source tree (whatever the runtime folder holds).
struct ShippedKits {
    ShippedKits() { kit::setFolders({ kitsDir() }); }
};
const ShippedKits& shipped() {
    static ShippedKits s;
    return s;
}

std::map<std::string, kit::Role> truthOf(const std::string& pack) {
    std::map<std::string, kit::Role> t;
    std::ifstream in(kitsDir() / "checked" / (pack + ".truth.tsv"));
    std::string line;
    while (std::getline(in, line)) {
        if (line.empty() || line[0] == '#') continue;
        std::istringstream s(line);
        std::string name, role;
        kit::Role r{};
        if (s >> name >> role && kit::roleFromName(role, r)) t[name] = r;
    }
    return t;
}

kit::Bounds box(glm::vec3 lo, glm::vec3 hi) {
    kit::Bounds b;
    b.min = lo;
    b.max = hi;
    b.known = true;
    return b;
}

} // namespace

TEST(Kit, NamesSplitIntoWordsTheWayAPersonReadsThem) {
    EXPECT_EQ(kit::words("SM_Env_DoorDouble_Flat_02"), (std::vector<std::string>{ "SM", "Env", "Door", "Double", "Flat", "02" }));
    EXPECT_EQ(kit::words("SM_Env_Wall_End_Coner_Inner_01"), (std::vector<std::string>{ "SM", "Env", "Wall", "End", "Corner", "Inner", "01" }));
    EXPECT_EQ(kit::words("PT_Sword_01_a"), (std::vector<std::string>{ "PT", "Sword", "01", "a" }));
}

TEST(Kit, TheGuessReadsTheCategoryAndTheFirstWordThatNamesAThing) {
    const std::map<std::string, kit::Role> want = {
        { "SM_Env_Tiles_01", kit::Role::Floor },
        { "SM_Env_Wall_01", kit::Role::Wall },
        { "SM_Env_Wall_Window_Bars_01", kit::Role::Wall },
        { "SM_Env_Wall_DoorFrame_01", kit::Role::Door },   // a wall with a doorway is the doorway piece
        { "SM_Env_Wall_End_Coner_Inner_01", kit::Role::Corner },
        { "SM_Env_Wall_Trim_Floor_01", kit::Role::Trim },
        { "SM_Env_Door_Bars_01", kit::Role::Door },
        { "SM_Env_SpiralStairs_01", kit::Role::Stair },
        { "SM_Env_Ceiling_Stone_Stairs_01", kit::Role::Ceiling },
        { "SM_Env_GrassPath_Corner_01", kit::Role::Path }, // a strong word wins over the grass before it
        { "SM_Env_Sidewalk_Corner_01", kit::Role::Sidewalk },
        { "SM_Prop_Wall_Banner_01", kit::Role::Prop },      // a prop's "Wall" says where it hangs
        { "SM_Prop_Torch_Ornate_01", kit::Role::Light },
        { "SM_Env_Stone_Lantern_01", kit::Role::Light },    // "Stone" is only a weak word
        { "SM_Prop_Chest_01", kit::Role::Container },
        { "SM_Bld_Apartment_Roof_01", kit::Role::Roof },
        { "SM_Bld_Shop_01", kit::Role::Building },
        { "SK_Chr_Goblin_Shaman", kit::Role::Character },
        { "SM_Wep_Shield_Heater_01", kit::Role::Weapon },
        { "SM_Item_Potion_01", kit::Role::Item },
        { "PT_LongWaraxe_01_a", kit::Role::Weapon },
        { "SM_Veh_Car_Taxi_01", kit::Role::Vehicle },
    };
    for (const auto& [name, role] : want) EXPECT_EQ(kit::roleName(kit::guess(name).role), std::string(kit::roleName(role))) << name;
    EXPECT_TRUE(kit::guess("SM_Env_Mystery_01").fallback);
    EXPECT_FALSE(kit::guess("SM_Env_Wall_01").fallback);
}

TEST(Kit, GameTagsComeFromTheWordsAsTheEditorsTagsDo) {
    const kit::Piece bag = kit::guess("SM_Prop_TrashBag_01");
    EXPECT_TRUE(bag.has("garbage"));
    EXPECT_TRUE(bag.has("pickup"));
    EXPECT_TRUE(bag.has("interactable"));
    const kit::Piece chest = kit::guess("SM_Prop_Chest_01");
    EXPECT_TRUE(chest.has("openable"));
    EXPECT_TRUE(chest.has("interactable"));
    EXPECT_TRUE(kit::guess("SM_Prop_Stool_01").has("sittable"));
    EXPECT_TRUE(kit::guess("SM_Prop_TorchStick_01").has("handheld"));
    EXPECT_FALSE(kit::guess("SM_Prop_Torch_Ornate_01").has("handheld"));
    EXPECT_TRUE(kit::guess("SM_Bld_Shop_01_Glass").has("glass-part"));
    EXPECT_TRUE(kit::guess("SM_Prop_Chest_01_Lid").has("part"));
    const kit::Piece lid = kit::guess("SM_Prop_Chest_01_Lid");
    EXPECT_EQ(lid.family, "SM_Prop_Chest");
    EXPECT_EQ(lid.variant, 1);
}

TEST(Kit, BoundsGiveTheFootprintPivotAndSockets) {
    // POLYGON_Dungeon's plain wall and floor tile, as the PC measured them (kit-bounds.tsv).
    kit::Kit k = kit::guessKit("POLYGON_Dungeon", { "SM_Env_Wall_01", "SM_Env_Tiles_01", "SM_Env_Wall_Half_01" },
                               { { "SM_Env_Wall_01", box({ -0.15f, -0.09f, -0.16f }, { 5.09f, 5.15f, 0.27f }) },
                                 { "SM_Env_Tiles_01", box({ 0.0f, 0.0f, 0.0f }, { 5.0f, 0.18f, 5.0f }) },
                                 { "SM_Env_Wall_Half_01", box({ -0.1f, 0.0f, -0.2f }, { 2.6f, 5.0f, 0.2f }) } });
    EXPECT_FLOAT_EQ(k.module, 5.0f); // 5.24 m of wall for a 5 m grid: the pieces overlap at the joints
    EXPECT_FLOAT_EQ(k.height, 5.0f);
    const kit::Piece* wall = k.find("SM_Env_Wall_01");
    ASSERT_NE(wall, nullptr);
    EXPECT_EQ(wall->cells, glm::ivec2(1, 1));
    EXPECT_TRUE(wall->fitsCell);
    EXPECT_EQ(wall->pivot, "start");
    ASSERT_EQ(wall->sockets.size(), 3u);
    EXPECT_EQ(wall->sockets[0].name, "start");
    const kit::Piece* tile = k.find("SM_Env_Tiles_01");
    EXPECT_EQ(tile->pivot, "corner");
    EXPECT_EQ(tile->sockets.size(), 4u);
    EXPECT_FALSE(k.find("SM_Env_Wall_Half_01")->fitsCell); // half a cell: never picked when a want needs whole cells
}

TEST(Kit, AWeaponsGripComesFromItsKindThenItsPivotThenItsShape) {
    // Polytope's sword hangs from its pivot, blade down (bounds y -0.73 .. 0.08).
    kit::Kit k = kit::guessKit("Low Poly Medieval Weapons", { "PT_Sword_01_a" }, { { "PT_Sword_01_a", box({ -0.09f, -0.73f, -0.01f }, { 0.09f, 0.08f, 0.01f }) } });
    const kit::Piece* sword = k.find("PT_Sword_01_a");
    ASSERT_NE(sword, nullptr);
    ASSERT_TRUE(sword->hasGrip);
    EXPECT_EQ(sword->grip.kind, "sword");
    EXPECT_EQ(sword->grip.strike, "edge");
    EXPECT_EQ(sword->grip.axis, 1);
    EXPECT_EQ(sword->grip.handleEnd, 1); // the handle is up, at the pivot
    EXPECT_GT(sword->grip.guard, sword->grip.hiltTo);
    EXPECT_EQ(kit::guess("PT_Pike_01_a").grip.strike, "point");
    EXPECT_EQ(kit::guess("PT_WarHammer_01_a").grip.strike, "face");
    EXPECT_EQ(kit::guess("PT_Longsword_01_a").grip.hands, "both");
    EXPECT_EQ(kit::guess("PT_Shield_01_a").grip.hand, "by_handle");

    // Its shape: a 1 m sword standing on its point (+y up), its 4 cm grip at the top, a 20 cm guard
    // at 20% from the top, a 5 cm blade below.
    std::vector<glm::vec3> pts;
    for (int i = 0; i <= 100; ++i) {
        const float y = static_cast<float>(i) / 100.0f; // 0 the point, 1 the pommel
        float half = 0.025f;                           // the blade
        if (y > 0.80f) half = 0.02f;                   // the grip
        if (y > 0.78f && y < 0.82f) half = 0.10f;      // the guard
        pts.push_back({ -half, y, -0.005f });
        pts.push_back({ half, y, 0.005f });
    }
    const kit::Grip g = kit::gripFromShape(pts, kit::guess("SM_Wep_Straightsword_01").grip);
    EXPECT_TRUE(g.measured);
    EXPECT_EQ(g.axis, 1);
    EXPECT_EQ(g.handleEnd, 1);
    EXPECT_NEAR(g.guard, 0.2f, 0.05f);
    EXPECT_LT(g.hiltTo, g.guard);
    EXPECT_GT(g.strikeFrom, g.guard);
}

TEST(Kit, AFileRoundTripsAndAPersonsFixSurvivesANewGuess) {
    kit::Kit k = kit::guessKit("Test", { "SM_Env_Mystery_01", "SM_Env_Wall_01" }, { { "SM_Env_Wall_01", box({ 0, 0, -0.2f }, { 5, 5, 0.2f }) } });
    kit::Piece* m = k.find("SM_Env_Mystery_01");
    ASSERT_NE(m, nullptr);
    EXPECT_TRUE(m->fallback);
    m->role = kit::Role::Pillar;
    m->by = "hand";
    m->fallback = false;
    m->tags = { "obelisk" };
    kit::Kit back;
    std::string why;
    ASSERT_TRUE(kit::fromJson(kit::toJson(k), back, &why)) << why;
    EXPECT_EQ(kit::toJson(back), kit::toJson(k)); // the same bytes again
    EXPECT_EQ(back.find("SM_Env_Mystery_01")->role, kit::Role::Pillar);
    EXPECT_TRUE(back.find("SM_Env_Wall_01")->bounds.known);
    const kit::Kit again = kit::guessKit("Test", { "SM_Env_Mystery_01", "SM_Env_Wall_01" }, {}, &back);
    EXPECT_EQ(again.find("SM_Env_Mystery_01")->role, kit::Role::Pillar);
    EXPECT_EQ(again.find("SM_Env_Mystery_01")->by, "hand");
    EXPECT_TRUE(again.find("SM_Env_Wall_01")->bounds.known); // kept from the old file

    kit::Kit bad;
    EXPECT_FALSE(kit::fromJson(R"({"format":"kke.kit","version":1,"pack":"X","pieces":[{"name":"A","role":"spaceship"}]})", bad, &why));
    EXPECT_NE(why.find("spaceship"), std::string::npos);
}

TEST(Kit, TheShippedKitsTagEveryPieceAndTheGuessHitsMostNames) {
    shipped();
    for (const char* pack : { "POLYGON_Dungeon", "POLYGON_City_SourceFiles", "Low Poly Medieval Weapons" }) {
        const kit::Kit* k = kit::find(pack);
        ASSERT_NE(k, nullptr) << pack << " (" << kit::lastProblem() << ")";
        const kit::Report r = kit::report(*k);
        EXPECT_GT(r.pieces, 200) << pack;
        EXPECT_EQ(r.measured, r.pieces) << pack; // the PC's listing measured every model
        EXPECT_GE(r.hitRate(), 0.9f) << pack << ": " << r.text();
        for (const kit::Piece& p : k->pieces) EXPECT_NE(kit::roleName(p.role), std::string()) << p.name;
    }
    EXPECT_EQ(kit::find("POLYGON_City"), kit::find("POLYGON_City_SourceFiles")); // by its alias
    EXPECT_EQ(kit::find("unity:Low Poly Medieval Weapons"), kit::find("Low Poly Medieval Weapons"));
    EXPECT_FLOAT_EQ(kit::find("POLYGON_Dungeon")->module, 5.0f);
    EXPECT_FLOAT_EQ(kit::find("POLYGON_City")->module, 5.0f);
}

TEST(Kit, TheGuessAgreesWithAPersonOnTheCheckedSamples) {
    shipped();
    for (const char* pack : { "POLYGON_Dungeon", "POLYGON_City_SourceFiles" }) {
        const kit::Kit* k = kit::find(pack);
        ASSERT_NE(k, nullptr);
        const auto truth = truthOf(pack);
        ASSERT_GE(truth.size(), 50u) << pack;
        std::vector<std::string> misses;
        const float acc = kit::accuracy(*k, truth, &misses);
        std::string all;
        for (const std::string& m : misses) all += "\n  " + m;
        EXPECT_GE(acc, 0.9f) << pack << all;
    }
}

TEST(Kit, EachScenarioFindsWhatItNeeds) {
    shipped();
    EXPECT_TRUE(kit::missing(*kit::find("POLYGON_Dungeon"), "dungeon").empty());
    EXPECT_TRUE(kit::missing(*kit::find("POLYGON_City"), "city").empty());
    EXPECT_TRUE(kit::missing(*kit::find("Low Poly Medieval Weapons"), "weapons").empty());
    EXPECT_FALSE(kit::missing(*kit::find("POLYGON_City"), "dungeon").empty()); // a city has no torches for walls
    EXPECT_EQ(kit::missing(*kit::find("POLYGON_City"), "moon").size(), 1u);
}

TEST(Kit, EveryPolytopeWeaponHasAGripWithItsStrikeSurface) {
    shipped();
    const kit::Kit* k = kit::find("Low Poly Medieval Weapons");
    ASSERT_NE(k, nullptr);
    int weapons = 0;
    for (const kit::Piece& p : k->pieces) {
        if (p.role != kit::Role::Weapon) continue;
        ++weapons;
        ASSERT_TRUE(p.hasGrip) << p.name;
        EXPECT_LT(p.grip.hiltFrom, p.grip.hiltTo) << p.name;
        EXPECT_TRUE(p.grip.strike == "edge" || p.grip.strike == "face" || p.grip.strike == "point" || p.grip.strike == "none") << p.name;
        if (p.grip.kind == "sword" || p.grip.kind == "longsword") {
            EXPECT_EQ(p.grip.handleEnd, 1) << p.name << ": Polytope's blades hang from the hilt";
        }
    }
    EXPECT_GT(weapons, 150);
}

TEST(Kit, TheDungeonIsDressedFromTheTagsAlone) {
    shipped();
    const kit::Kit* k = kit::find("POLYGON_Dungeon");
    ASSERT_NE(k, nullptr);
    const gen::Generator* g = gen::registry().find("dungeon");
    ASSERT_NE(g, nullptr);
    const gen::Result r = gen::run(*g, { { "seed", "42" } });
    ASSERT_TRUE(r.ok) << r.error;
    EXPECT_FLOAT_EQ(r.layout.cell, 5.0f); // the kit's module, not task 170's 4 m
    EXPECT_GT(r.layout.stats.at("kit-picks"), 10.0);
    EXPECT_EQ(r.layout.stats.at("kit-misses"), 0.0);
    std::map<std::string, std::set<std::string>> byRule;
    for (const gen::Placement& p : r.layout.placements) {
        const kit::Piece* piece = k->find(p.asset);
        ASSERT_NE(piece, nullptr) << p.asset << " is not in the kit";
        if (p.rule.rfind("floor", 0) == 0) {
            EXPECT_EQ(piece->role, kit::Role::Floor);
            EXPECT_TRUE(piece->fitsCell);
        }
        if (p.rule.rfind("wall", 0) == 0) {
            EXPECT_EQ(piece->role, kit::Role::Wall);
            EXPECT_TRUE(piece->fitsCell);
        }
        byRule[p.rule.substr(0, p.rule.find(':'))].insert(p.asset);
    }
    EXPECT_EQ(byRule["floor"], (std::set<std::string>{ "SM_Env_Tiles_01" }));
    EXPECT_EQ(byRule["wall"], (std::set<std::string>{ "SM_Env_Wall_01" }));
    // The rule book's gates and keys sit on the 5 m grid too (they were put on a 1 m one).
    for (const gen::Marker& m : r.layout.markers) {
        if (m.kind != "key" && m.kind != "locked-door") continue;
        const float gx = m.pos.x / r.layout.cell + static_cast<float>(r.layout.width) * 0.5f - 0.5f;
        EXPECT_NEAR(gx, std::round(gx), 1e-3f) << m.kind;
    }
    // Without the kit: the built-in names and task 170's 4 m cell.
    const gen::Result plain = gen::run(*g, { { "seed", "42" }, { "kit", "none" } });
    ASSERT_TRUE(plain.ok);
    EXPECT_FLOAT_EQ(plain.layout.cell, 4.0f);
    EXPECT_EQ(plain.layout.stats.count("kit-picks") ? plain.layout.stats.at("kit-picks") : 0.0, 0.0);
}

TEST(Kit, TheCitysStreetPiecesComeFromTheTags) {
    shipped();
    std::string pack;
    EXPECT_EQ(kke_crowd::cityKitPicks(&pack), static_cast<int>(kke_crowd::CityThing::Count));
    EXPECT_EQ(pack, "POLYGON_City_SourceFiles");
    for (int i = 0; i < static_cast<int>(kke_crowd::CityThing::Count); ++i) {
        const auto t = static_cast<kke_crowd::CityThing>(i);
        EXPECT_EQ(kke_crowd::cityPiece(t), kke_crowd::cityBuiltIn(t)) << "the kit's pick for " << kke_crowd::cityWant(t);
    }
}
