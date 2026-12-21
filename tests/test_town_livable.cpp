// Task 156m: livable rooms (demos/crowd_demo/src/TownValidate.h validateWalk, engine khy/WalkReach.h).
// Kees 2026-12-06: "the most important thing is there should be navigation from the entrance of whatever building space
// you make to each and every room that exists ... if you put a bed, I should be able to get to the bed and lie on the bed
// ... this is exactly what you need to do every time you place something". A one-bedroom flat by hand (hallway, bathroom,
// living room, bedroom): empty and furnished every room and every piece used from a side is walked to; a wardrobe in the
// bedroom's doorway is named as what blocks it. Over many towns: no room and no piece of any furnished storey left that
// can't be walked to (the town leaves out a piece that would make one), the essentials before the small things.

#include "../demos/crowd_demo/src/FloorPlan.h"
#include "../demos/crowd_demo/src/TownLayout.h"
#include "../demos/crowd_demo/src/TownRules.h"
#include "../demos/crowd_demo/src/TownValidate.h"
#include "khy/Text.h"

#include <gtest/gtest.h>

#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <string>
#include <vector>

namespace {

using namespace khy_crowd;
namespace wr = khy::walkreach;

// 4 by 2 cells (10 m by 5 m): the hallway (front door in its outside wall), the bathroom off it, the bedroom (two cells)
// off the living room, the living room (the whole back row) off the hallway.
StoreyPlan oneBedroomFlat() {
    StoreyPlan sp;
    sp.rooms = { { RoomKind::Hall, { { 0, 0 } }, 0 },
                 { RoomKind::Bath, { { 1, 0 } }, 0 },
                 { RoomKind::Bedroom, { { 2, 0 }, { 3, 0 } }, 0 },
                 { RoomKind::Living, { { 0, 1 }, { 1, 1 }, { 2, 1 }, { 3, 1 } }, 0 } };
    sp.walls = { { { 0, 0 }, { 1, 0 }, true }, { { 1, 0 }, { 1, 0 }, false }, { { 0, 0 }, { 0, 1 }, true },
                 { { 1, 0 }, { 0, 1 }, false }, { { 2, 0 }, { 0, 1 }, true }, { { 3, 0 }, { 0, 1 }, false } };
    sp.entrance = 0;
    sp.outerDoors = { { { 0, 0 }, { 0, -1 }, true } };
    return sp;
}

// The rooms' furniture as the town places it: the essentials room by room in the rules' order, each kept only when the
// storey's walk check finds nothing new it can't reach.
std::vector<PlanFurniture> furnish(const StoreyPlan& sp, uint32_t look, int* dropped) {
    const InteriorRules& rules = defaultTownRules().interiors;
    std::vector<PlanFurniture> kept;
    size_t now = validateWalk(0, 0, sp, {}, nullptr, false).size();
    for (const RoomKind kind : { RoomKind::Bedroom, RoomKind::Living, RoomKind::Bath, RoomKind::Kitchen, RoomKind::Hall })
        for (size_t r = 0; r < sp.rooms.size(); ++r) {
            if (sp.rooms[r].kind != kind) continue;
            const FurnitureAccept walkable = [&](const std::vector<PlanFurniture>& before, const PlanFurniture& c) {
                std::vector<PlanFurniture> trial = kept;
                trial.insert(trial.end(), before.begin(), before.end());
                trial.push_back(c);
                return validateWalk(0, 0, sp, trial, nullptr, false).size() <= now;
            };
            for (const PlanFurniture& f : furnishPlan(sp, static_cast<int>(r), look, rules, walkable)) {
                kept.push_back(f);
                const size_t walk = validateWalk(0, 0, sp, kept, nullptr, false).size();
                if (walk > now) {
                    kept.pop_back();
                    if (dropped) ++*dropped;
                }
            }
        }
    return kept;
}

void savePicture(const std::string& name, const StoreyPlan& sp, const std::vector<PlanFurniture>& items) {
    const char* dir = std::getenv("KHY_WALK_PICTURES");
    if (!dir || !*dir) return;
    int w = 0, h = 0;
    std::vector<TownProblem> problems;
    const std::vector<uint8_t> rgb = walkPicture(sp, items, 6, &w, &h, &problems);
    std::filesystem::create_directories(dir);
    std::ofstream out(std::filesystem::path(dir) / (name + ".ppm"), std::ios::binary);
    out << "P6\n" << w << " " << h << "\n255\n";
    out.write(reinterpret_cast<const char*>(rgb.data()), static_cast<std::streamsize>(rgb.size()));
    std::ofstream txt(std::filesystem::path(dir) / (name + ".txt"));
    for (const PlanFurniture& f : items) txt << "piece " << f.model << " at " << f.at.x << ", " << f.at.y << " size " << f.size.x << " x " << f.size.y << "\n";
    txt << (problems.empty() ? "walk check: every room and every piece used is reached\n" : "walk check problems:\n");
    for (const TownProblem& p : problems) txt << "  " << describe(p) << "\n";
}

std::string lines(const std::vector<TownProblem>& problems) {
    std::string out;
    for (const TownProblem& p : problems) out += "\n  " + describe(p);
    return out;
}

} // namespace

TEST(TownLivable, TheEmptyFlatIsWalkedFromItsFrontDoorToEveryRoom) {
    const StoreyPlan sp = oneBedroomFlat();
    std::vector<wr::Target> targets;
    const wr::Plan plan = walkPlanOf(sp, {}, &targets);
    EXPECT_EQ(plan.entrances.size(), 1u) << "the front door";
    EXPECT_EQ(targets.size(), 8u) << "one target a room cell";
    const std::vector<TownProblem> problems = validateWalk(0, 0, sp, {});
    EXPECT_TRUE(problems.empty()) << lines(problems);
    savePicture("flat-empty", sp, {});
}

TEST(TownLivable, TheFurnishedFlatReachesEveryRoomAndEveryPieceItUses) {
    const StoreyPlan sp = oneBedroomFlat();
    int dropped = 0, used = 0;
    for (uint32_t look = 0; look < 6; ++look) {
        const std::vector<PlanFurniture> items = furnish(sp, look, &dropped);
        bool bed = false;
        for (const PlanFurniture& f : items) {
            wr::Side side;
            if (usedFrom(f.model, side)) ++used;
            bed = bed || f.model.find("Bed_") != std::string::npos;
        }
        EXPECT_TRUE(bed) << "look " << look << ": the bed is the bedroom's first piece and goes in first";
        const std::vector<TownProblem> problems = validateWalk(0, 0, sp, items);
        EXPECT_TRUE(problems.empty()) << "look " << look << lines(problems);
        savePicture("flat-furnished-" + std::to_string(look), sp, items);
    }
    EXPECT_GT(used, 6 * 4) << "beds, couches, the bath, toilet and sink are checked from the side they are used from";
    std::printf("[ livable ] 6 looks of a one-bedroom flat: %d pieces used from a side, all reached; %d left out by the walk check\n", used, dropped);
}

TEST(TownLivable, AWardrobeInTheBedroomDoorwayIsNamedAsWhatBlocksIt) {
    const StoreyPlan sp = oneBedroomFlat();
    // The bedroom's door is on the edge (2,0)-(2,1), 0.8 to 1.7 m along it from x = 5 m: the wardrobe stands right in it.
    PlanFurniture wardrobe;
    wardrobe.model = "SM_Prop_Wardrobe_01";
    wardrobe.at = { 6.25f, 2.1f };
    wardrobe.facing = { 0.0f, 1.0f };
    wardrobe.size = { 1.2f, 0.6f };
    const std::vector<TownProblem> problems = validateWalk(0, 0, sp, { wardrobe });
    bool room = false;
    for (const TownProblem& p : problems)
        if (p.check == "walk room") {
            room = true;
            EXPECT_NE(p.detail.find("bedroom"), std::string::npos) << p.detail;
            EXPECT_NE(p.detail.find("Wardrobe"), std::string::npos) << p.detail;
        }
    EXPECT_TRUE(room) << lines(problems);
    savePicture("flat-wardrobe-in-door", sp, { wardrobe });
}

TEST(TownLivable, ABedsideTableTooFarOutLeavesTheBedReachedFromItsOtherSide) {
    const StoreyPlan sp = oneBedroomFlat();
    // The bedroom is one cell deep (2.24 m inside the walls): a single bed along its back wall, head on the east wall,
    // its long front side free; a second one along the north (inside) wall, east of the door.
    PlanFurniture bed;
    bed.model = "POLYGON_Town/SM_Prop_Bed_Single_01";
    bed.facing = { -1.0f, 0.0f };
    bed.size = { 0.9f, 2.0f };
    bed.at = { 9.87f - 1.0f, 0.13f + 0.45f };
    EXPECT_TRUE(validateWalk(0, 0, sp, { bed }).empty()) << lines(validateWalk(0, 0, sp, { bed }));
    PlanFurniture table; // a chest of drawers pushed out from the north wall right in front of the bed's free side
    table.model = "SM_Prop_Dresser_01";
    table.facing = { 0.0f, -1.0f };
    table.size = { 1.6f, 1.3f };
    table.at = { 8.9f, 2.37f - 0.65f };
    const std::vector<TownProblem> problems = validateWalk(0, 0, sp, { bed, table });
    bool bedOut = false;
    for (const TownProblem& p : problems)
        if (p.check == "walk use" && p.detail.find("Bed") != std::string::npos) {
            bedOut = true;
            EXPECT_NE(p.detail.find("Dresser"), std::string::npos) << p.detail;
        }
    EXPECT_TRUE(bedOut) << lines(problems);
    savePicture("flat-bed-closed-in", sp, { bed, table });
}

// Every furnished storey of many towns: nothing left that can't be walked to, and the empty storeys none either.
TEST(TownLivable, EveryFurnishedStoreyOfManyTownsCanBeWalked) {
    int storeys = 0, dropped = 0, pieces = 0, bedrooms = 0, bedless = 0;
    for (uint64_t seed = 1; seed <= 8; ++seed) {
        TownOptions o;
        o.seed = seed;
        const TownLayout t = buildTown(o);
        EXPECT_EQ(t.check.walkProblems, 0) << "seed " << seed;
        std::string notes;
        for (size_t i = 0; i < t.check.notes.size() && i < 10; ++i) notes += "\n  " + t.check.notes[i];
        EXPECT_EQ(t.check.walkShellProblems, 0) << "seed " << seed << ": a plan whose rooms can't be walked to empty" << notes;
        bedrooms += t.check.bedrooms;
        bedless += t.check.bedroomsWithoutBed;
        storeys += t.check.walkStoreys;
        dropped += t.check.walkDropped;
        pieces += static_cast<int>(t.pieces.size());
    }
    EXPECT_GT(storeys, 8 * 20);
    EXPECT_EQ(bedless, 0) << "of " << bedrooms << " bedrooms";
    if (std::getenv("KHY_LIVABLE_NOTES")) {
        for (uint64_t seed = 1; seed <= 8; ++seed) {
            TownOptions o;
            o.seed = seed;
            for (const std::string& n : buildTown(o).check.notes) std::printf("  %s\n", n.c_str());
        }
    }
    std::printf("[ livable ] 8 towns: %d storeys walked, %d pieces in all, %d left out by the walk check, %d bedrooms, %d without a bed\n", storeys, pieces, dropped,
                bedrooms, bedless);
}

// The flats' types (FloorPlan.h FlatType): a one-bedroom flat is a hallway (by its door), the living room, a bathroom and a
// bedroom; a student flat and a studio smaller; planned over many seeds, each is walked from its door to every room.
TEST(TownLivable, FlatTypesGiveTheRoomsAFlatOfThatSizeNeeds) {
    std::string name;
    const std::vector<RoomWant> one = flatProgram(defaultFlatTypes(), 5, &name);
    EXPECT_EQ(name, "one_bedroom");
    ASSERT_EQ(one.size(), 4u);
    EXPECT_EQ(one[0].kind, RoomKind::Hall) << "the hallway first: it takes the cell people come in by";
    EXPECT_EQ(one[1].kind, RoomKind::Living);
    EXPECT_EQ(one[2].kind, RoomKind::Bath);
    EXPECT_EQ(one[3].kind, RoomKind::Bedroom);
    EXPECT_EQ(one[3].target, 2) << "a bed fits a bedroom of two cells with its door free and a side to get in by";
    flatProgram(defaultFlatTypes(), 2, &name);
    EXPECT_EQ(name, "studio");
    flatProgram(defaultFlatTypes(), 4, &name);
    EXPECT_EQ(name, "student");
    flatProgram(defaultFlatTypes(), 1, &name);
    EXPECT_EQ(name, "one_room");

    int planned = 0;
    for (const glm::ivec2 size : { glm::ivec2(2, 1), glm::ivec2(3, 1), glm::ivec2(2, 2), glm::ivec2(3, 2), glm::ivec2(4, 2) })
        for (uint64_t seed = 1; seed <= 20; ++seed) {
            StoreyBrief brief;
            for (int j = 0; j < size.y; ++j)
                for (int i = 0; i < size.x; ++i) brief.cells.push_back({ i, j });
            brief.entryCell = { 0, 0 };
            brief.front = { 0, -1 };
            brief.outerDoors = { { { 0, 0 }, { 0, -1 }, true } };
            khy::Rng rng(seed);
            const StoreyPlan sp = planStorey(brief, flatProgram(defaultFlatTypes(), size.x * size.y), rng);
            const std::vector<TownProblem> empty = validateWalk(0, 0, sp, {});
            EXPECT_TRUE(empty.empty()) << size.x << "x" << size.y << " seed " << seed << lines(empty);
            const std::vector<PlanFurniture> items = furnish(sp, static_cast<uint32_t>(seed), nullptr);
            const std::vector<TownProblem> full = validateWalk(0, 0, sp, items);
            EXPECT_TRUE(full.empty()) << size.x << "x" << size.y << " seed " << seed << lines(full);
            if (seed == 1) savePicture("type-" + std::to_string(size.x) + "x" + std::to_string(size.y), sp, items);
            ++planned;
        }
    EXPECT_EQ(planned, 100);
}

// The bed is the bedroom's essential (Kees 2026-12-06: "you start with ... where goes the bed"): every bedroom of every
// flat type gets one, reached from a long side (a row of cells, where a bedroom could only be walked through, is planned
// as a studio by the town: TownGrammar.cpp).
TEST(TownLivable, EveryBedroomGetsABedItCanBeGotInto) {
    int bedrooms = 0, beds = 0;
    for (const glm::ivec2 size : { glm::ivec2(2, 2), glm::ivec2(3, 2), glm::ivec2(4, 2), glm::ivec2(3, 3), glm::ivec2(4, 3) })
        for (uint64_t seed = 1; seed <= 10; ++seed) {
            StoreyBrief brief;
            for (int j = 0; j < size.y; ++j)
                for (int i = 0; i < size.x; ++i) brief.cells.push_back({ i, j });
            brief.entryCell = { 0, 0 };
            brief.front = { 0, -1 };
            brief.outerDoors = { { { 0, 0 }, { 0, -1 }, true } };
            khy::Rng rng(seed);
            const StoreyPlan sp = planStorey(brief, flatProgram(defaultFlatTypes(), size.x * size.y), rng);
            const std::vector<PlanFurniture> items = furnish(sp, static_cast<uint32_t>(seed), nullptr);
            for (size_t r = 0; r < sp.rooms.size(); ++r) {
                if (sp.rooms[r].kind != RoomKind::Bedroom) continue;
                ++bedrooms;
                bool bed = false;
                for (const PlanFurniture& f : items) bed = bed || (f.room == static_cast<int>(r) && f.model.find("Bed_") != std::string::npos);
                beds += bed ? 1 : 0;
                if (!bed) {
                    std::string free;
                    for (const PlanFurniture& f : furnishPlan(sp, static_cast<int>(r), static_cast<uint32_t>(seed), defaultTownRules().interiors))
                        free += " " + f.model + "(" + khy::floatText(double(f.size.x)) + "x" + khy::floatText(double(f.size.y)) + ")";
                    if (seed <= 2) {
                        savePicture("nobed-" + std::to_string(size.x) + "x" + std::to_string(size.y) + "-" + std::to_string(seed), sp, items);
                        savePicture("nobed-free-" + std::to_string(size.x) + "x" + std::to_string(size.y) + "-" + std::to_string(seed), sp,
                                    furnishPlan(sp, static_cast<int>(r), static_cast<uint32_t>(seed), defaultTownRules().interiors));
                    }
                    std::string where;
                    for (const glm::ivec2 c : sp.rooms[r].cells) where += " cell " + std::to_string(c.x) + "," + std::to_string(c.y);
                    for (const PlanWall& w : sp.walls)
                        if (w.door && (sp.roomAt(w.cell) == static_cast<int>(r) || sp.roomAt(w.cell + w.dir) == static_cast<int>(r)))
                            where += " door " + std::to_string(w.cell.x) + "," + std::to_string(w.cell.y) + ">" + std::to_string(w.dir.x) + "," + std::to_string(w.dir.y);
                    ADD_FAILURE() << where << " | " << size.x << "x" << size.y << " seed " << seed << ": bedroom " << r << " of " << sp.rooms[r].cells.size()
                                  << " cells has no bed; without the walk check:" << free;
                }
            }
        }
    EXPECT_EQ(beds, bedrooms);
    std::printf("[ livable ] %d bedrooms, %d with a bed\n", bedrooms, beds);
}

// A bedroom of one cell (2.24 m inside) off a hallway: a single bed fits along the wall away from the doorway, its long
// side free.
TEST(TownLivable, AOneCellBedroomTakesASingleBed) {
    StoreyPlan sp;
    sp.rooms = { { RoomKind::Hall, { { 0, 0 } }, 0 }, { RoomKind::Bedroom, { { 1, 0 } }, 0 } };
    sp.walls = { { { 0, 0 }, { 1, 0 }, true } };
    sp.entrance = 0;
    sp.outerDoors = { { { 0, 0 }, { 0, -1 }, true } };
    int beds = 0;
    for (uint32_t look = 0; look < 8; ++look) {
        const std::vector<PlanFurniture> items = furnish(sp, look, nullptr);
        bool bed = false;
        for (const PlanFurniture& f : items) bed = bed || f.model.find("_Bed_") != std::string::npos;
        beds += bed ? 1 : 0;
        if (!bed) {
            std::string free;
            for (const PlanFurniture& f : furnishPlan(sp, 1, look, defaultTownRules().interiors))
                free += " " + f.model + " at " + khy::floatText(double(f.at.x)) + "," + khy::floatText(double(f.at.y)) + " " + khy::floatText(double(f.size.x)) + "x" + khy::floatText(double(f.size.y));
            ADD_FAILURE() << "look " << look << ": no bed; without the walk check:" << free;
        }
        if (look == 0) savePicture("one-cell-bedroom", sp, items);
    }
    EXPECT_EQ(beds, 8);
}

// The walking rule is the scenario's (Kees 2026-12-06: a zombie world may barricade the front door on purpose; the
// livable town never): "reach" in the rules file, every_spot by default.
TEST(TownLivable, TheWalkingRuleIsTheScenariosAndEverySpotByDefault) {
    EXPECT_EQ(defaultTownRules().interiors.reach, InteriorRules::Reach::EverySpot);
    TownOptions o;
    o.seed = 3;
    o.rules.interiors.reach = InteriorRules::Reach::None;
    const TownLayout off = buildTown(o);
    EXPECT_EQ(off.check.walkDropped, 0) << "no walk check: nothing left out for it";
    EXPECT_EQ(off.check.walkShellProblems, 0);
    o.rules.interiors.reach = InteriorRules::Reach::EverySpot;
    const TownLayout on = buildTown(o);
    EXPECT_EQ(on.check.walkProblems, 0);
}

// The editor's walk grid (Building floor plans, Walk check) asks the town for each storey as it was placed: every storey
// of every plan is kept with the furniture that stayed, and walked again it still reaches every room and every spot.
TEST(TownLivable, TheTownKeepsEveryStoreyForTheEditorsWalkGrid) {
    TownOptions o;
    o.seed = 4;
    const TownLayout t = buildTown(o);
    ASSERT_FALSE(t.walks.empty());
    int furnished = 0, unreached = 0;
    for (const TownStoreyWalk& w : t.walks) {
        EXPECT_FALSE(w.plan.rooms.empty());
        if (w.items.empty()) continue;
        ++furnished;
        std::vector<khy::walkreach::Target> targets;
        const khy::walkreach::Plan plan = walkPlanOf(w.plan, w.items, &targets);
        unreached += khy::walkreach::check(plan, targets).unreached;
    }
    EXPECT_GT(furnished, 20);
    EXPECT_EQ(unreached, 0);
    EXPECT_GE(static_cast<int>(t.walks.size()), t.check.walkStoreys);
}
