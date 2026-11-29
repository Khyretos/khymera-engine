// The town's building grammar (demos/crowd_demo/src/TownGrammar.h, task 156b, docs/LIVING_TOWN.md
// "Varied buildings and the suburb"). Kees, 2026-11-14: "every building is the same ... buildings a lot
// of times have just a lot different shapes and sizes, and there's also no suburban area". One seed
// gives one town; lots never share a cell; the buildings differ in size, height, colour and windows;
// the suburb's houses stand apart in their gardens; nothing placed stands in anything else.

#include "TownGrammar.h"
#include "khy/Index.h"
#include "khy/Steps.h"
#include "TownKit.h"
#include "TownLayout.h"

#include <gtest/gtest.h>

#include <algorithm>
#include <cmath>
#include <map>
#include <set>
#include <string>
#include <tuple>
#include <vector>

namespace {

using khy_crowd::KitRole;

bool sameTown(const khy_crowd::TownLayout& a, const khy_crowd::TownLayout& b) {
    if (a.kit.size() != b.kit.size() || a.pieces.size() != b.pieces.size() || a.rooms.size() != b.rooms.size()) return false;
    for (size_t k = 0; k < a.kit.size(); ++k) {
        const khy_crowd::KitPiece &p = a.kit[k], &q = b.kit[k];
        if (p.role != q.role || p.pos != q.pos || p.yaw != q.yaw || p.style != q.style || p.variant != q.variant || p.size != q.size) return false;
    }
    for (size_t k = 0; k < a.pieces.size(); ++k)
        if (a.pieces[k].model != b.pieces[k].model || a.pieces[k].pos != b.pieces[k].pos) return false;
    return true;
}

// Every cell (block-local) each lot of a shops block holds, -1 where none.
std::vector<int> cellOwners(const std::vector<khy_crowd::ShopLot>& lots, bool& shared) {
    std::vector<int> own(static_cast<size_t>(khy_crowd::kBlockCells * khy_crowd::kBlockCells), -1);
    shared = false;
    for (size_t l = 0; l < lots.size(); ++l) {
        const khy_crowd::KitUnit& u = lots[l].unit;
        for (int j = u.cell.y; j < u.cell.y + u.size.y; ++j)
            for (int i = u.cell.x; i < u.cell.x + u.size.x; ++i) {
                int& o = own[khy::toIndex(j * khy_crowd::kBlockCells + i)];
                if (o >= 0) shared = true;
                o = static_cast<int>(l);
            }
    }
    return own;
}

} // namespace

TEST(TownGrammar, OneSeedGivesOneTown) {
    khy_crowd::TownOptions o;
    const khy_crowd::TownLayout a = khy_crowd::buildTown(o), b = khy_crowd::buildTown(o);
    EXPECT_TRUE(sameTown(a, b));
    o.seed = 12;
    EXPECT_FALSE(sameTown(a, khy_crowd::buildTown(o))) << "another seed, another town";
}

TEST(TownGrammar, LotsFillTheirSquareAndNeverShareACell) {
    constexpr int lo = khy_crowd::kBuildFirst, hi = khy_crowd::kBuildFirst + khy_crowd::kBuildCells;
    for (uint64_t seed = 1; seed <= 300; ++seed) {
        khy::Rng rng(seed);
        const float density = static_cast<float>(seed % 11) / 10.0f;
        const std::vector<khy_crowd::ShopLot> lots = khy_crowd::shopsBlockLots(rng, density, true, 2);
        bool shared = false;
        const std::vector<int> own = cellOwners(lots, shared);
        EXPECT_FALSE(shared) << "seed " << seed;
        for (const khy_crowd::ShopLot& l : lots) {
            const khy_crowd::KitUnit& u = l.unit;
            // Inside the buildable square, at least 2 x 2 (a shop's room), 2 to 6 storeys, touching its streets.
            EXPECT_GE(u.cell.x, lo);
            EXPECT_GE(u.cell.y, lo);
            EXPECT_LE(u.cell.x + u.size.x, hi);
            EXPECT_LE(u.cell.y + u.size.y, hi);
            EXPECT_GE(std::min(u.size.x, u.size.y), 2);
            EXPECT_LE(std::max(u.size.x, u.size.y), 4);
            EXPECT_GE(u.storeys, 2);
            EXPECT_LE(u.storeys, 6);
            EXPECT_NE(l.streetSides, 0);
            if (l.streetSides & khy_crowd::kSideMinusZ) { EXPECT_EQ(u.cell.y, lo); }
            if (l.streetSides & khy_crowd::kSidePlusZ) { EXPECT_EQ(u.cell.y + u.size.y, hi); }
            if (l.streetSides & khy_crowd::kSideMinusX) { EXPECT_EQ(u.cell.x, lo); }
            if (l.streetSides & khy_crowd::kSidePlusX) { EXPECT_EQ(u.cell.x + u.size.x, hi); }
            // A setback leaves at least 2 cells each way (a flat's room).
            if (u.setbackFrom > 0) {
                const int dz = u.size.y - ((u.setbackSides & khy_crowd::kSideMinusZ) ? 1 : 0) - ((u.setbackSides & khy_crowd::kSidePlusZ) ? 1 : 0);
                const int dx = u.size.x - ((u.setbackSides & khy_crowd::kSideMinusX) ? 1 : 0) - ((u.setbackSides & khy_crowd::kSidePlusX) ? 1 : 0);
                EXPECT_GE(std::min(dx, dz), 2) << "seed " << seed;
            }
        }
        // The whole street front is built: every buildable cell on the square's edge has a lot.
        for (int k = lo; k < hi; ++k)
            for (const glm::ivec2 c : { glm::ivec2(k, lo), glm::ivec2(k, hi - 1), glm::ivec2(lo, k), glm::ivec2(hi - 1, k) })
                EXPECT_GE(own[static_cast<size_t>(c.y * khy_crowd::kBlockCells + c.x)], 0) << "seed " << seed << " cell " << c.x << ", " << c.y;
        // A courtyard stays in the middle.
        EXPECT_LT(own[static_cast<size_t>(6 * khy_crowd::kBlockCells + 6)], 0);
    }
}

TEST(TownGrammar, TheBuildingsDiffer) {
    const khy_crowd::TownLayout t = khy_crowd::buildTown({});
    // Per unit: its ground cells, its storeys, its style; and how many top storeys step back.
    std::map<int, std::set<std::pair<int, int>>> ground;
    std::map<int, int> storeys, style;
    for (const khy_crowd::KitRoom& r : t.rooms) storeys[r.unit] = std::max(storeys[r.unit], r.storey + 1);
    for (const khy_crowd::KitPiece& p : t.kit) {
        if (p.role == KitRole::Floor && p.storey == 0) ground[p.unit].insert({ static_cast<int>(std::lround(p.pos.x * 4)), static_cast<int>(std::lround(p.pos.z * 4)) });
        if (p.role == KitRole::WallWindow || p.role == KitRole::Wall) style[p.unit] = p.style;
    }
    std::set<std::pair<size_t, int>> shapes; // (cells, storeys)
    std::set<int> heights, styles;
    for (const auto& [unit, cells] : ground) {
        shapes.insert({ cells.size(), storeys[unit] });
        heights.insert(storeys[unit]);
        styles.insert(style[unit]);
    }
    EXPECT_GE(shapes.size(), 15u) << "kinds of building (footprint x height)";
    EXPECT_GE(heights.size(), 5u) << "1 to 6 storeys";
    EXPECT_EQ(styles.size(), static_cast<size_t>(khy_crowd::kFacadeStyles));
    // Some top floors step back over a terrace: a storey with fewer floor tiles than the one under it.
    std::map<std::pair<int, int>, int> tiles;
    for (const khy_crowd::KitPiece& p : t.kit)
        if (p.role == KitRole::Floor) ++tiles[{ p.unit, p.storey }];
    int setbacks = 0;
    for (const auto& [key, n] : tiles)
        if (key.second > 0 && n < tiles[{ key.first, key.second - 1 }]) ++setbacks;
    EXPECT_GE(setbacks, 5);
    // The window patterns: wide and plain windows and blank bays all used on the upper floors.
    int wide = 0, blank = 0;
    for (const khy_crowd::KitPiece& p : t.kit) {
        if (p.storey == 0) continue;
        wide += p.role == KitRole::WallWindowWide;
        blank += p.role == KitRole::Wall;
    }
    EXPECT_GT(wide, 200);
    EXPECT_GT(blank, 200);
    // KHY_TOWN_VARIED=0: task 133's ring, every shop 2 x 2 and a block's one height.
    khy_crowd::TownOptions old;
    old.varied = false;
    old.suburb = false;
    const khy_crowd::TownLayout r = khy_crowd::buildTown(old);
    for (const khy_crowd::KitRoom& room : r.rooms)
        if (room.storey == 0 && r.kit.size() > 0) {
            EXPECT_NEAR(room.half.x, 2.5f - khy_crowd::kKitWallHalf, 1e-4f);
            EXPECT_NEAR(room.half.y, 2.5f - khy_crowd::kKitWallHalf, 1e-4f);
        }
}

// Detached: no two houses touch, each has its garden, and the gate in its fence is in front of its door.
TEST(TownGrammar, TheSuburbsHousesStandApartInTheirGardens) {
    for (uint64_t seed = 1; seed <= 200; ++seed) {
        khy::Rng rng(seed);
        const std::vector<khy_crowd::HouseLot> lots = khy_crowd::suburbBlockLots(rng);
        ASSERT_EQ(lots.size(), 4u);
        for (size_t a = 0; a < lots.size(); ++a) {
            const khy_crowd::HouseLot& h = lots[a];
            // Inside its lot, one cell back from the street it faces (the front garden).
            EXPECT_GE(h.cell.x, h.lotCell.x);
            EXPECT_GE(h.cell.y, h.lotCell.y);
            EXPECT_LE(h.cell.x + h.size.x, h.lotCell.x + h.lotSize.x);
            EXPECT_LE(h.cell.y + h.size.y, h.lotCell.y + h.lotSize.y);
            if (h.face.y < 0) { EXPECT_EQ(h.cell.y, h.lotCell.y + 1); }
            if (h.face.y > 0) { EXPECT_EQ(h.cell.y + h.size.y, h.lotCell.y + h.lotSize.y - 1); }
            if (h.face.x < 0) { EXPECT_EQ(h.cell.x, h.lotCell.x + 1); }
            if (h.face.x > 0) { EXPECT_EQ(h.cell.x + h.size.x, h.lotCell.x + h.lotSize.x - 1); }
            for (size_t b = a + 1; b < lots.size(); ++b) {
                const khy_crowd::HouseLot& g = lots[b];
                const int gapX = std::max(g.cell.x - (h.cell.x + h.size.x), h.cell.x - (g.cell.x + g.size.x));
                const int gapZ = std::max(g.cell.y - (h.cell.y + h.size.y), h.cell.y - (g.cell.y + g.size.y));
                EXPECT_GE(std::max(gapX, gapZ), 1) << "seed " << seed << ": houses " << a << " and " << b << " touch";
            }
        }
    }
    const khy_crowd::TownLayout t = khy_crowd::buildTown({});
    int doors = 0;
    for (const khy_crowd::KitPiece& d : t.kit) {
        if (d.role != KitRole::WallDoor) continue;
        const float a = glm::radians(d.yaw);
        const glm::vec3 mid = d.pos + glm::vec3(std::cos(a), 0.0f, -std::sin(a)) * (khy_crowd::kKitModule * 0.5f);
        const glm::vec3 out(std::sin(a), 0.0f, std::cos(a));
        // Walking out of the door to the street: no fence or hedge module across the path.
        for (const khy_crowd::KitPiece& f : t.kit) {
            if (f.role != KitRole::Fence && f.role != KitRole::Hedge) continue;
            const float fa = glm::radians(f.yaw);
            const glm::vec3 fmid = f.pos + glm::vec3(std::cos(fa), 0.0f, -std::sin(fa)) * (khy_crowd::kKitModule * 0.5f);
            for (const float s : khy::stepsBelow<float>(0.5f, 3.0f, 0.25f)) EXPECT_GT(glm::length(glm::vec2(mid.x + out.x * s - fmid.x, mid.z + out.z * s - fmid.z)), 0.6f) << "a fence across a front path";
        }
        ++doors;
    }
    EXPECT_GE(doors, 20);
}

// Nothing placed stands in anything else (Kees: "hate clipping"): the gardens' trees and planters are
// clear of every room, and the fences and hedges never cut through a house or the pavement.
TEST(TownGrammar, NothingStandsInsideAnything) {
    const khy_crowd::TownLayout t = khy_crowd::buildTown({});
    for (const khy_crowd::TownPiece& p : t.pieces) {
        if (p.room >= 0) continue; // furniture is meant to be inside its room
        const bool garden = p.model.find("Tree") != std::string::npos || p.model.find("Gardenbox") != std::string::npos || p.model.find("Mailbox") != std::string::npos;
        if (!garden) continue;
        for (const khy_crowd::KitRoom& r : t.rooms) {
            if (r.storey != 0) continue;
            EXPECT_FALSE(khy_crowd::insideRoom(r, p.pos + glm::vec3(0, 0.5f, 0), -1.0f)) << p.model << " at " << p.pos.x << ", " << p.pos.z;
        }
    }
    for (const khy_crowd::KitPiece& f : t.kit) {
        if (f.role != KitRole::Fence && f.role != KitRole::Hedge) continue;
        const float fa = glm::radians(f.yaw);
        for (float s : { 0.25f, 1.25f, 2.25f }) {
            const glm::vec3 at = f.pos + glm::vec3(std::cos(fa), 0.5f, -std::sin(fa)) * glm::vec3(s, 1.0f, s);
            for (const khy_crowd::KitRoom& r : t.rooms)
                if (r.storey == 0) {
                    EXPECT_FALSE(khy_crowd::insideRoom(r, at, -0.2f)) << khy_crowd::kitRoleName(f.role) << " through a room at " << at.x << ", " << at.z;
                }
        }
    }
    // The walkers' map: no walking line runs through a garden or a house.
    for (uint32_t n = 0; n < static_cast<uint32_t>(t.map.nodes.size()); ++n)
        for (const khy_crowd::KitRoom& r : t.rooms)
            if (r.storey == 0) {
                EXPECT_FALSE(khy_crowd::insideRoom(r, t.map.nodes[n].pos + glm::vec3(0, 0.5f, 0), -0.5f));
            }
}
