// Task 156c: the town's floor plans (demos/crowd_demo/src/FloorPlan.h, docs/LIVING_TOWN.md "Floor plans"),
// over many seeds: every cell in one room, every room reached through a doorway, the rooms a home needs,
// doors only between rooms, and the furniture inside its room, clear of the doorways and of each other.

#include "../demos/crowd_demo/src/FloorPlan.h"
#include "../demos/crowd_demo/src/TownGrammar.h"
#include "../demos/crowd_demo/src/TownLayout.h"

#include <gtest/gtest.h>

#include <algorithm>
#include <map>
#include <string>
#include <vector>

namespace {

using khy_crowd::PlanFurniture;
using khy_crowd::PlanRoom;
using khy_crowd::PlanWall;
using khy_crowd::RoomKind;
using khy_crowd::StoreyPlan;

struct Rect {
    glm::vec2 lo, hi;
};
Rect box(const PlanFurniture& f) {
    const glm::vec2 half = std::fabs(f.facing.y) > 0.5f ? f.size * 0.5f : glm::vec2(f.size.y, f.size.x) * 0.5f;
    return { f.at - half, f.at + half };
}
bool overlap(const Rect& a, const Rect& b) { return a.lo.x < b.hi.x && b.lo.x < a.hi.x && a.lo.y < b.hi.y && b.lo.y < a.hi.y; }
bool isRug(const PlanFurniture& f) { return f.model.find("Rug") != std::string::npos; }

// The checks every storey's plan passes. `cells`: the storey's.
void checkStorey(const StoreyPlan& sp, const std::vector<glm::ivec2>& cells, const std::string& what) {
    // Every cell in exactly one room, and no room with a cell off the storey.
    for (const glm::ivec2 c : cells) {
        int in = 0;
        for (const PlanRoom& r : sp.rooms) in += static_cast<int>(std::count(r.cells.begin(), r.cells.end(), c));
        EXPECT_EQ(in, 1) << what << " cell " << c.x << "," << c.y;
    }
    for (const PlanRoom& r : sp.rooms) {
        EXPECT_FALSE(r.cells.empty()) << what;
        for (const glm::ivec2 c : r.cells) EXPECT_NE(std::find(cells.begin(), cells.end(), c), cells.end()) << what;
    }
    EXPECT_TRUE(khy_crowd::planConnected(sp)) << what;
    // Walls only between two different rooms, one per edge; a room pair gets at most one doorway.
    std::map<std::pair<int, int>, int> doors;
    for (size_t a = 0; a < sp.walls.size(); ++a) {
        const PlanWall& w = sp.walls[a];
        const int ra = sp.roomAt(w.cell), rb = sp.roomAt(w.cell + w.dir);
        EXPECT_GE(ra, 0) << what;
        EXPECT_GE(rb, 0) << what;
        EXPECT_NE(ra, rb) << what;
        if (w.door) ++doors[{ std::min(ra, rb), std::max(ra, rb) }];
        for (size_t b = a + 1; b < sp.walls.size(); ++b) EXPECT_FALSE(sp.walls[b].cell == w.cell && sp.walls[b].dir == w.dir) << what;
    }
    for (const auto& [pair, n] : doors) EXPECT_EQ(n, 1) << what << " rooms " << pair.first << "," << pair.second;
    // No bathroom opens off a kitchen.
    for (const PlanWall& w : sp.walls) {
        if (!w.door) continue;
        const RoomKind a = sp.rooms[static_cast<size_t>(sp.roomAt(w.cell))].kind, b = sp.rooms[static_cast<size_t>(sp.roomAt(w.cell + w.dir))].kind;
        EXPECT_FALSE((a == RoomKind::Bath && b == RoomKind::Kitchen) || (a == RoomKind::Kitchen && b == RoomKind::Bath)) << what;
    }
    // The furniture: in its room, clear of every doorway's way through and of each other (rugs lie under).
    std::vector<Rect> placed;
    for (size_t r = 0; r < sp.rooms.size(); ++r)
        for (const PlanFurniture& f : khy_crowd::furnishPlan(sp, static_cast<int>(r), 7u)) {
            EXPECT_TRUE(khy_crowd::footprintInRoom(sp.rooms[r], f.at, f.facing, f.size, 0.1f)) << what << " " << f.model;
            if (isRug(f)) continue;
            const Rect b = box(f);
            for (const PlanWall& w : sp.walls) {
                if (!w.door) continue;
                // The doorway's middle and half a metre into each side stay free.
                const glm::vec2 mid = (glm::vec2(w.cell) + glm::vec2(0.5f) + glm::vec2(w.dir) * 0.5f) * khy_crowd::kKitModule;
                const glm::vec2 h = glm::vec2(std::fabs(static_cast<float>(w.dir.y)), std::fabs(static_cast<float>(w.dir.x))) * 0.45f +
                                    glm::vec2(std::fabs(static_cast<float>(w.dir.x)), std::fabs(static_cast<float>(w.dir.y))) * 0.5f;
                EXPECT_FALSE(overlap(b, { mid - h, mid + h })) << what << " " << f.model << " in a doorway";
            }
            for (const Rect& o : placed) EXPECT_FALSE(overlap(b, o)) << what << " " << f.model << " overlaps";
            placed.push_back(b);
        }
}

int count(const StoreyPlan& sp, RoomKind k) {
    return static_cast<int>(std::count_if(sp.rooms.begin(), sp.rooms.end(), [k](const PlanRoom& r) { return r.kind == k; }));
}

} // namespace

TEST(FloorPlan, EveryHouseHasItsRoomsAndEveryRoomIsReached) {
    int houses = 0, twoStorey = 0, stairs = 0;
    for (uint64_t seed = 1; seed <= 150; ++seed) {
        khy::Rng rng(seed);
        for (const khy_crowd::HouseLot& h : khy_crowd::suburbBlockLots(rng)) {
            const khy_crowd::KitPlan plan = khy_crowd::housePlan(h, glm::vec3(0.0f));
            khy::Rng planRng(seed * 31u + static_cast<uint64_t>(houses));
            const std::vector<StoreyPlan> plans = khy_crowd::planUnit(plan, 0, nullptr, planRng);
            ASSERT_EQ(static_cast<int>(plans.size()), h.storeys);
            int bedrooms = 0, baths = 0, kitchens = 0, living = 0;
            for (size_t s = 0; s < plans.size(); ++s) {
                checkStorey(plans[s], khy_crowd::kitStoreyCells(plan.units[0], static_cast<int>(s)), "house " + std::to_string(seed) + " storey " + std::to_string(s));
                bedrooms += count(plans[s], RoomKind::Bedroom);
                baths += count(plans[s], RoomKind::Bath);
                kitchens += count(plans[s], RoomKind::Kitchen);
                living += count(plans[s], RoomKind::Living);
                stairs += count(plans[s], RoomKind::Stair);
            }
            // Task 156m: a narrow house of two storeys has its kitchen in the living room (open plan, RoomWant::kitchenCorner).
            int corners = 0;
            for (const StoreyPlan& sp : plans)
                for (const PlanRoom& r : sp.rooms) corners += r.kitchenCorner ? 1 : 0;
            std::string rooms;
            for (const StoreyPlan& sp : plans)
                for (const PlanRoom& r : sp.rooms) rooms += std::string(" ") + khy_crowd::roomKindName(r.kind) + std::to_string(r.cells.size());
            EXPECT_GE(bedrooms, 1) << rooms;
            EXPECT_EQ(baths, 1) << rooms;
            EXPECT_EQ(kitchens + corners, 1) << rooms;
            EXPECT_EQ(living, 1);
            if (h.storeys == 2) {
                ++twoStorey;
                // The stair behind the front door, a storey of it on each floor, opening to the hall and the landing.
                EXPECT_EQ(count(plans[0], RoomKind::Stair), 1);
                EXPECT_EQ(count(plans[1], RoomKind::Stair), 1);
                EXPECT_GE(count(plans[1], RoomKind::Bedroom), 1); // the bedrooms upstairs
            }
            ++houses;
        }
    }
    EXPECT_GT(twoStorey, 100);
    EXPECT_EQ(stairs, 2 * twoStorey);
}

TEST(FloorPlan, EveryFlatHasItsRoomsAndItsStairCore) {
    int flats = 0, cored = 0;
    for (uint64_t seed = 1; seed <= 150; ++seed) {
        khy::Rng rng(seed), cores(seed + 1000u);
        std::vector<khy_crowd::ShopLot> lots = khy_crowd::shopsBlockLots(rng, static_cast<float>(seed % 5) * 0.25f, true, 2);
        khy_crowd::addStairCores(lots, cores);
        khy_crowd::KitPlan plan;
        plan.cells = glm::ivec2(khy_crowd::kBlockCells);
        for (const khy_crowd::ShopLot& l : lots) plan.units.push_back(l.unit);
        for (size_t u = 0; u < lots.size(); ++u) {
            const khy_crowd::ShopLot& l = lots[u];
            const khy_crowd::KitUnit& k = l.unit;
            khy::Rng planRng(seed * 17u + u);
            const std::vector<StoreyPlan> plans = khy_crowd::planUnit(plan, u, &l, planRng);
            const bool core = l.coreLo.x >= 0;
            cored += core ? 1 : 0;
            // Task 156i: every lot of two storeys or more has a core (corners and 2-cell fronts too), its
            // stair at the column's back.
            if (k.storeys >= 2) {
                EXPECT_TRUE(core) << seed << "/" << u;
            }
            if (core) {
                EXPECT_GE(k.stairCell.x, l.coreLo.x);
                EXPECT_LT(k.stairCell.x, l.coreHi.x);
                EXPECT_GE(k.stairCell.y, l.coreLo.y);
                EXPECT_LT(k.stairCell.y, l.coreHi.y);
                EXPECT_NE(k.stairCell, k.entryCell);
            }
            for (int s = 0; s < k.storeys; ++s) {
                const StoreyPlan& sp = plans[static_cast<size_t>(s)];
                if (s == 0 && !core) {
                    EXPECT_TRUE(sp.rooms.empty()); // the shop alone, furnished as before
                    continue;
                }
                const std::string what = "lot " + std::to_string(seed) + "/" + std::to_string(u) + " storey " + std::to_string(s);
                checkStorey(sp, khy_crowd::kitStoreyCells(k, s), what);
                if (s == 0) {
                    EXPECT_EQ(count(sp, RoomKind::Shop), 1) << what;
                    EXPECT_EQ(count(sp, RoomKind::Hall), 1) << what;
                    continue;
                }
                ++flats;
                EXPECT_EQ(count(sp, RoomKind::Living), 1) << what;
                EXPECT_EQ(count(sp, RoomKind::Bath), 1) << what;
                EXPECT_EQ(count(sp, RoomKind::Landing), core ? 1 : 0) << what;
            }
        }
    }
    EXPECT_GT(flats, 1000);
    EXPECT_GT(cored, 150);
}

TEST(FloorPlan, OneSeedOnePlan) {
    const khy_crowd::TownLayout a = khy_crowd::buildTown({}), b = khy_crowd::buildTown({});
    ASSERT_EQ(a.kit.size(), b.kit.size());
    int inner = 0, doors = 0, stairs = 0;
    for (size_t i = 0; i < a.kit.size(); ++i) {
        EXPECT_EQ(a.kit[i].role, b.kit[i].role);
        EXPECT_EQ(a.kit[i].pos, b.kit[i].pos);
        inner += a.kit[i].role == khy_crowd::KitRole::InnerWall ? 1 : 0;
        doors += a.kit[i].role == khy_crowd::KitRole::InnerDoor ? 1 : 0;
        stairs += a.kit[i].role == khy_crowd::KitRole::Stair ? 1 : 0;
    }
    EXPECT_GT(inner, 500);
    EXPECT_GT(doors, 400);
    EXPECT_GT(stairs, 40);
    // KHY_TOWN_PLANS=0: one room a storey, as before, the same buildings.
    khy_crowd::TownOptions off;
    off.plans = false;
    const khy_crowd::TownLayout c = khy_crowd::buildTown(off);
    for (const khy_crowd::KitPiece& p : c.kit) {
        EXPECT_NE(p.role, khy_crowd::KitRole::InnerWall);
        EXPECT_NE(p.role, khy_crowd::KitRole::Stair);
    }
    EXPECT_EQ(c.rooms.size(), a.rooms.size());
    EXPECT_EQ(c.places.size(), a.places.size());
}
