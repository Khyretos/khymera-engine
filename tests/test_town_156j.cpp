// Task 156j: the city's leftovers after 156i (demos/crowd_demo). Furniture planned at its model's own
// size (PC batch 22: eight models off their rules, Desk_02 a 1.96 x 1.96 m corner desk against a
// 1.40 x 0.70 rule), the rugs stretched to their spot (Rug_01 left it short at 1.45 x 1.20), and flats
// on the office towers' top storeys (the office row had none: 942 households against 1262).

#include "../demos/crowd_demo/src/TownLayout.h"
#include "../demos/crowd_demo/src/TownRules.h"

#include <gtest/gtest.h>

#include <cstdio>
#include <string>
#include <vector>

namespace {

using namespace khy_crowd;

int households(const TownLayout& l) {
    int n = 0;
    for (const TownPlace& p : l.places) n += p.homes;
    return n;
}

const FurnitureRule* item(const InteriorRules& r, RoomKind kind, const std::string& model) {
    const RoomRule* room = r.ruleFor(kind);
    if (!room) return nullptr;
    for (const FurnitureRule& f : room->items)
        if (f.model == model) return &f;
    return nullptr;
}

} // namespace

// A model whose own size (after its ModelFit's turn and scale) is more than 12 cm off its rule gives
// the rule its size; one within it, one not installed and a stretched rug keep theirs.
TEST(Town156j, FurnitureRulesTakeTheirModelsOwnSize) {
    InteriorRules r = defaultTownRules().interiors;
    const FurnitureRule* desk = item(r, RoomKind::Office, "POLYGON_Office/SM_Prop_Desk_02");
    ASSERT_NE(desk, nullptr);
    const glm::vec2 deskBefore = desk->size;
    std::vector<std::string> notes;
    const int changed = r.fitMeasured(
        [](const std::string& model, glm::vec3& size) {
            if (model == "POLYGON_Office/SM_Prop_Desk_02") size = { 1.96f, 0.75f, 1.96f };
            else if (model == "POLYGON_Office/SM_Prop_Desk_01") size = { 1.45f, 0.75f, 0.72f }; // within 12 cm
            else if (model == "POLYGON_Office/SM_Prop_Cabinets_01") size = { 0.50f, 1.2f, 1.10f }; // its length along z: turned 90
            else if (model == "SM_Prop_Rug_01") size = { 2.13f, 0.02f, 1.76f };
            else return false;
            return true;
        },
        0.12f, &notes);
    desk = item(r, RoomKind::Office, "POLYGON_Office/SM_Prop_Desk_02");
    ASSERT_NE(desk, nullptr);
    EXPECT_NE(desk->size, deskBefore);
    EXPECT_NEAR(desk->size.x, 1.96f, 1e-4f);
    EXPECT_NEAR(desk->size.y, 1.96f, 1e-4f);
    const FurnitureRule* desk1 = item(r, RoomKind::Office, "POLYGON_Office/SM_Prop_Desk_01");
    ASSERT_NE(desk1, nullptr);
    EXPECT_NEAR(desk1->size.x, 1.40f, 1e-4f) << "within the tolerance: the rule stays";
    const FurnitureRule* cabinets = item(r, RoomKind::Office, "POLYGON_Office/SM_Prop_Cabinets_01");
    ASSERT_NE(cabinets, nullptr);
    EXPECT_NEAR(cabinets->size.x, 1.10f, 1e-4f) << "its ModelFit turns it a quarter: its length along the wall";
    EXPECT_NEAR(cabinets->size.y, 0.50f, 1e-4f);
    EXPECT_GE(changed, 1);
    ASSERT_FALSE(notes.empty());
    EXPECT_NE(notes.front().find("1.96 x 1.96"), std::string::npos) << notes.front();

    // The rugs and the bath mat: stretched to their spot when placed, so their rule is left alone.
    for (const char* rug : { "SM_Prop_Rug_01", "SM_Prop_Rug_02", "SM_Prop_BathroomRug_01" }) {
        const ModelFit* f = r.fitFor(rug);
        ASSERT_NE(f, nullptr) << rug;
        EXPECT_TRUE(f->stretch) << rug;
    }
    TownOptions o;
    o.seed = 5;
    const TownLayout town = buildTown(o);
    int rugs = 0;
    for (const TownPiece& p : town.pieces)
        if (p.model == "SM_Prop_Rug_01" || p.model == "SM_Prop_Rug_02") {
            ++rugs;
            EXPECT_NEAR(p.stretchTo.x, 1.8f, 0.05f) << "the rug fills its 1.8 x 1.2 m spot";
            EXPECT_NEAR(p.stretchTo.y, 1.2f, 0.05f);
        }
    EXPECT_GT(rugs, 10);

    // A town planned with the measured desk still passes every check.
    o.rules.interiors = r;
    const TownLayout measured = buildTown(o);
    EXPECT_EQ(measured.check.planProblems, 0);
    EXPECT_EQ(measured.check.circulationProblems, 0);
    int bigDesks = 0;
    for (const TownPiece& p : measured.pieces)
        if (p.model == "POLYGON_Office/SM_Prop_Desk_02") ++bigDesks;
    std::printf("[ 156j ] furniture: %d rules took a measured size; %d corner desks placed at 1.96 x 1.96 m\n", changed, bigDesks);
}

// The office towers of five storeys and up keep flats on their top two (ShopRules::flatsOnTop): the
// town houses people there again, every storey is still reached, and the rules file says so.
TEST(Town156j, OfficeTowersHaveFlatsOnTop) {
    const TownRules& rules = defaultTownRules();
    EXPECT_EQ(rules.offices.flatsOnTop, 2);
    EXPECT_EQ(rules.offices.flatsOnTopFrom, 5);
    EXPECT_EQ(rules.shops.flatsOnTop, 0);
    TownOptions o;
    const TownLayout mixed = buildTown(o);
    o.rules.offices.flatsOnTop = 0;
    const TownLayout officesOnly = buildTown(o);
    EXPECT_EQ(mixed.check.circulationProblems, 0);
    EXPECT_EQ(mixed.check.planProblems, 0);
    const int withFlats = households(mixed), without = households(officesOnly);
    EXPECT_GT(withFlats, without + 60) << "the office row's top storeys are homes";
    int officePlaces = 0;
    for (const TownPlace& p : mixed.places) officePlaces += p.kind == khy::LifePlaceKind::Office && p.desks > 0 ? 1 : 0;
    EXPECT_GT(officePlaces, 4) << "and the floors under them are still offices";
    std::printf("[ 156j ] households: %d with flats on the towers (%d offices only)\n", withFlats, without);
    // Through the JSON and back.
    TownRules back;
    std::string error;
    ASSERT_TRUE(townRulesFromJson(townRulesJson(rules), back, &error)) << error;
    EXPECT_EQ(back.offices.flatsOnTop, 2);
    EXPECT_EQ(back.offices.flatsOnTopFrom, 5);
    ASSERT_TRUE(townRulesFromJson(townRulesJson(rules), back, &error));
    bool stretched = false;
    for (const ModelFit& f : back.interiors.models) stretched = stretched || (f.model == "SM_Prop_Rug_01" && f.stretch);
    EXPECT_TRUE(stretched);
}
