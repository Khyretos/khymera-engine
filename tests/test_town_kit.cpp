// The crowd demo's buildings from the modular kit (demos/crowd_demo/src/TownKit.h,
// docs/LIVING_TOWN.md "Buildings", task 133): every room has a floor, a
// ceiling, walls and windows, every interior stands inside its building, and
// the town has its lights for the night.

#include "Interiors.h"
#include "khy/Steps.h"
#include "TownKit.h"
#include "TownLayout.h"
#include "TownLife.h"

#include "khy/Application.h"
#include "khy/BigCrowd.h"
#include "khy/ClusteredLights.h"
#include "khy/DayNight.h"

#include <gtest/gtest.h>
#include <glm/gtc/matrix_transform.hpp>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <map>
#include <set>
#include <string>
#include <tuple>

namespace {

using khy_crowd::KitRole;

int count(const khy_crowd::KitBuilt& b, KitRole role) {
    int n = 0;
    for (const khy_crowd::KitPiece& p : b.pieces) n += p.role == role ? 1 : 0;
    return n;
}

bool isWall(KitRole r) { return r <= KitRole::ShopGlassDoor; }

// A wall piece's middle, at its foot, and the way its outside faces.
glm::vec3 wallMid(const khy_crowd::KitPiece& p) {
    const float a = glm::radians(p.yaw);
    return p.pos + glm::vec3(std::cos(a), 0.0f, -std::sin(a)) * (khy_crowd::kKitModule * 0.5f);
}
glm::vec3 wallOut(const khy_crowd::KitPiece& p) {
    const float a = glm::radians(p.yaw);
    return { std::sin(a), 0.0f, std::cos(a) };
}

khy_crowd::KitPlan cottagePlan(float yaw) {
    khy_crowd::KitPlan plan;
    plan.yaw = yaw;
    plan.origin = glm::vec3(10.0f, 2.0f, -4.0f);
    plan.cells = glm::ivec2(3, 2);
    plan.frontOnly = glm::ivec2(0, 1);
    khy_crowd::KitUnit u;
    u.size = plan.cells;
    u.use = khy_crowd::KitUse::Cottage;
    u.doorCell = 1;
    plan.units.push_back(u);
    return plan;
}

} // namespace

TEST(TownKit, ACottageIsWholeFloorCeilingWallsWindowsDoorRoof) {
    for (float yaw : { 0.0f, 37.0f, -120.0f }) {
        const khy_crowd::KitPlan plan = cottagePlan(yaw);
        const khy_crowd::KitBuilt b = khy_crowd::buildKit(plan);
        EXPECT_EQ(count(b, KitRole::Floor), 6);
        EXPECT_EQ(count(b, KitRole::Ceiling), 6);
        EXPECT_EQ(count(b, KitRole::Roof), 6);
        EXPECT_EQ(count(b, KitRole::RoofEdge), 10); // round the 7.5 x 5 m roof
        EXPECT_EQ(count(b, KitRole::Pillar), 4);
        EXPECT_EQ(count(b, KitRole::WallDoor), 1);
        int walls = 0;
        for (const khy_crowd::KitPiece& p : b.pieces) walls += isWall(p.role) ? 1 : 0;
        EXPECT_EQ(walls, 10);
        EXPECT_GE(count(b, KitRole::WallWindow), 4);
        ASSERT_EQ(b.rooms.size(), 1u);
        const khy_crowd::KitRoom& r = b.rooms[0];
        EXPECT_NEAR(r.half.x, 3.75f - khy_crowd::kKitWallHalf, 1e-4f);
        EXPECT_NEAR(r.half.y, 2.5f - khy_crowd::kKitWallHalf, 1e-4f);
        // The room's front is the door's side, and the door is in the middle of it.
        for (const khy_crowd::KitPiece& p : b.pieces) {
            if (p.role != KitRole::WallDoor) continue;
            const glm::vec3 local = wallMid(p) - r.mid;
            const float a = glm::radians(khy_crowd::roomYaw(r));
            const glm::vec2 front(std::sin(a), std::cos(a)), across(std::cos(a), -std::sin(a));
            EXPECT_NEAR(glm::dot(glm::vec2(local.x, local.z), front), 2.5f, 1e-3f) << yaw;
            EXPECT_NEAR(glm::dot(glm::vec2(local.x, local.z), across), 0.0f, 1e-3f) << yaw;
        }
        // Every wall stands on the footprint's edge with its outside facing away from the middle.
        for (const khy_crowd::KitPiece& p : b.pieces) {
            if (!isWall(p.role)) continue;
            const glm::vec3 d = wallMid(p) - r.mid;
            EXPECT_GT(glm::dot(glm::vec2(d.x, d.z), glm::vec2(wallOut(p).x, wallOut(p).z)), 2.4f) << khy_crowd::kitRoleName(p.role);
        }
    }
}

TEST(TownKit, TheCottagesFurnitureAndPeopleAreInside) {
    const khy_crowd::KitPlan plan = cottagePlan(55.0f);
    const khy_crowd::KitBuilt b = khy_crowd::buildKit(plan);
    const khy_crowd::KitRoom& r = b.rooms.at(0);
    const khy_crowd::Interior inside = khy_crowd::cottageInterior();
    const float yaw = khy_crowd::roomYaw(r);
    for (const khy_crowd::RoomPiece& p : inside.pieces)
        EXPECT_TRUE(khy_crowd::insideRoom(r, khy_crowd::roomToWorld(r.mid, yaw, p.at, p.lift), 0.3f)) << p.model;
    for (const khy_crowd::RoomSpot& s : inside.spots) EXPECT_TRUE(khy_crowd::insideRoom(r, khy_crowd::roomCrowdSpot(s, r.mid, yaw).pos, 0.15f));
    // The doorway (x -1.25..1.25 at the front) is kept clear: nothing within a metre of it.
    for (const khy_crowd::RoomPiece& p : inside.pieces) EXPECT_FALSE(std::fabs(p.at.x) < 1.25f && p.at.y > r.half.y - 1.0f) << p.model;
}

TEST(TownKit, ShopAndFlatInteriorsFitTheirRooms) {
    khy_crowd::KitRoom r;
    r.half = glm::vec2(2.5f - khy_crowd::kKitWallHalf);
    for (khy::LifePlaceKind k : { khy::LifePlaceKind::Cafe, khy::LifePlaceKind::Bakery, khy::LifePlaceKind::Shop, khy::LifePlaceKind::CornerShop }) {
        const khy_crowd::Interior inside = khy_crowd::shopInterior(k);
        EXPECT_FALSE(inside.pieces.empty()) << khy::lifePlaceKindName(k);
        int posts = 0;
        for (const khy_crowd::RoomSpot& s : inside.spots) {
            EXPECT_TRUE(khy_crowd::insideRoom(r, khy_crowd::roomPoint(r, s.at, s.height), 0.1f + s.spread)) << khy::lifePlaceKindName(k);
            posts += s.use == khy_crowd::RoomSpot::Use::Post ? 1 : 0;
        }
        EXPECT_EQ(posts, 1) << khy::lifePlaceKindName(k); // staff behind the counter
        for (const khy_crowd::RoomPiece& p : inside.pieces) EXPECT_TRUE(khy_crowd::insideRoom(r, khy_crowd::roomPoint(r, p.at, p.lift), 0.3f)) << p.model;
    }
    for (uint32_t look = 0; look < 8; ++look)
        for (const khy_crowd::RoomPiece& p : khy_crowd::flatInterior(look).pieces)
            EXPECT_TRUE(khy_crowd::insideRoom(r, khy_crowd::roomPoint(r, p.at, p.lift), 0.3f)) << p.model;
}

// Kees, 2026-11-13: "The interiors are literally outside ... the shop counters, you see the characters
// outside with a counter." Every piece of furniture and every spot of a furnished place must be inside
// its room, and every room inside its building.
TEST(LivingTown, EveryInteriorStandsInsideItsBuilding) {
    const khy_crowd::TownLayout t = khy_crowd::buildTown({});
    ASSERT_FALSE(t.rooms.empty());
    int furniture = 0;
    for (const khy_crowd::TownPiece& p : t.pieces) {
        if (p.room < 0) continue;
        ++furniture;
        // Its middle at least half its own depth in (a 0.30 m pot plant stands nearer the corner than a
        // bed: task 156g gave the small things their real sizes), and 0.2 m for one with no planned size.
        const float margin = p.planSize.x > 0.0f ? std::min(0.2f, 0.5f * std::min(p.planSize.x, p.planSize.y)) : 0.2f;
        EXPECT_TRUE(khy_crowd::insideRoom(t.rooms[static_cast<size_t>(p.room)], p.pos, margin)) << p.model << " at " << p.pos.x << ", " << p.pos.z;
    }
    EXPECT_GT(furniture, 1000);
    int shops = 0, inside = 0;
    for (const khy_crowd::TownPlace& place : t.places) {
        if (place.room < 0) continue;
        ++shops;
        const khy_crowd::KitRoom& r = t.rooms[static_cast<size_t>(place.room)];
        EXPECT_EQ(r.storey, 0);
        std::vector<int> spots = place.seats;
        if (place.post >= 0) spots.push_back(place.post);
        for (int s : spots) {
            const khy::CrowdSpot& sp = t.spots[static_cast<size_t>(s)];
            EXPECT_TRUE(sp.inside);
            EXPECT_TRUE(khy_crowd::insideRoom(r, sp.pos, 0.1f + sp.spread)) << khy::lifePlaceKindName(place.kind);
            ++inside;
        }
        // Someone serves behind its counter (task 156i: an office's lobby has none).
        if (place.kind != khy::LifePlaceKind::Office) {
            EXPECT_GE(place.post, 0) << khy::lifePlaceKindName(place.kind);
        }
        // Its door on the pavement, right in front of its shop door (task 156i: the shop's room may be the
        // lot's far columns, beside its stair core and lift).
        EXPECT_LT(glm::length(place.door - r.mid), 9.0f);
    }
    EXPECT_GT(shops, 85); // task 156b: fewer, larger shops (lots 2 to 4 cells wide) and a suburb of houses
    EXPECT_GT(inside, 230); // task 156i: the shops beside a stair core and lift are narrower, without the shelves' spots
    // No two rooms of one storey overlap (each building's walls are its own).
    for (size_t a = 0; a < t.rooms.size(); ++a)
        for (size_t b = a + 1; b < t.rooms.size(); ++b) {
            const khy_crowd::KitRoom &ra = t.rooms[a], &rb = t.rooms[b];
            if (ra.storey != rb.storey) continue;
            EXPECT_FALSE(khy_crowd::insideRoom(ra, rb.mid, 0.0f)) << a << " " << b;
        }
}

// Row 11 (d62f5ef25 "walls off sees into the shops"): with the walls off (the demo's "Walls off (see inside)",
// KHY_CROWD_WALLS=0) nothing still shown stands over a furnished shop's floor higher than its ground floor:
// no wall, ceiling, roof, upper storey or another building's piece fills the view into it from above.
// The shop's own ground-floor furniture, floor and inside walls stay.
TEST(LivingTown, WallsOffLeavesNoBuildingBehindAFurnishedShop) {
    const khy_crowd::TownLayout t = khy_crowd::buildTown({});
    std::vector<int> furniture(t.rooms.size(), 0);
    for (const khy_crowd::TownPiece& p : t.pieces)
        if (p.room >= 0) ++furniture[static_cast<size_t>(p.room)];
    // Over the room's floor (along x and z, 0.3 m in from its walls' inner faces), at any height.
    auto over = [](const khy_crowd::KitRoom& r, glm::vec3 p) {
        p.y = r.mid.y + 1.0f;
        return khy_crowd::insideRoom(r, p, 0.3f);
    };
    const float groundTop = khy_crowd::kKitStorey * 0.5f; // a piece standing above this is not the ground floor's
    int shops = 0, hiddenOver = 0, shownOver = 0;
    for (const khy_crowd::TownPlace& place : t.places) {
        if (place.room < 0 || furniture[static_cast<size_t>(place.room)] == 0) continue;
        const khy_crowd::KitRoom& r = t.rooms[static_cast<size_t>(place.room)];
        ++shops;
        for (const khy_crowd::KitPiece& k : t.kit) {
            if (!over(r, k.pos)) continue;
            if (khy_crowd::kitHidesWithWallsOff(k)) {
                ++hiddenOver;
                continue;
            }
            ++shownOver;
            EXPECT_LT(k.pos.y - r.mid.y, groundTop) << "kit role " << static_cast<int>(k.role) << " storey " << k.storey << " over shop "
                                                    << khy::lifePlaceKindName(place.kind) << " at " << r.mid.x << ", " << r.mid.z;
            EXPECT_EQ(k.storey, 0);
        }
        for (const khy_crowd::TownPiece& p : t.pieces) {
            if (!over(r, p.pos) || khy_crowd::hidesWithWallsOff(t, p)) continue;
            // The pavement the shop stands on, under its floor.
            const bool ground = p.pos.y < r.mid.y && (p.model.find("Sidewalk") != std::string::npos || p.model.find("Road") != std::string::npos);
            if (ground) continue;
            ++shownOver;
            // Only the shop's own things: no other room's furniture, no street or block piece inside it.
            EXPECT_EQ(p.room, place.room) << p.model << " over shop " << khy::lifePlaceKindName(place.kind) << " at " << r.mid.x << ", " << r.mid.z;
            EXPECT_LT(p.pos.y - r.mid.y, groundTop) << p.model;
        }
    }
    EXPECT_GT(shops, 85);
    // The view was blocked before: the flats, ceilings and roofs over the shops are what goes.
    EXPECT_GT(hiddenOver, shops * 4);
    EXPECT_GT(shownOver, shops * 2); // and the shops' floors, inside walls and furniture stay
}

TEST(LivingTown, EveryRoomHasFloorCeilingAndWindows) {
    const khy_crowd::TownLayout t = khy_crowd::buildTown({});
    // Per unit and storey: floors, ceilings, the street glass and windows.
    std::map<std::pair<int, int>, std::map<KitRole, int>> n;
    std::map<int, std::map<KitRole, int>> perUnit;
    for (const khy_crowd::KitPiece& p : t.kit) {
        ++n[{ p.unit, p.storey }][p.role];
        ++perUnit[p.unit][p.role];
    }
    std::map<int, int> top; // a unit's top storey
    std::map<int, bool> office;
    for (const khy_crowd::KitPiece& p : t.kit) {
        top[p.unit] = std::max(top[p.unit], p.storey);
        if (p.kit == static_cast<uint8_t>(khy_crowd::FacadeKit::Office)) office[p.unit] = true;
    }
    int groundCells = 0, gables = 0, houses = 0;
    for (const khy_crowd::KitRoom& r : t.rooms) {
        auto& c = n[{ r.unit, r.storey }];
        // A floor and a ceiling tile on every cell of the room (task 156b: rooms of 2 x 2 to 3 x 4 cells;
        // task 156i: a shop's room beside its flats' core and lift may be one column of 2 cells).
        const int cells = static_cast<int>(std::lround(2.0f * (r.half.x + khy_crowd::kKitWallHalf) / khy_crowd::kKitModule)) *
                          static_cast<int>(std::lround(2.0f * (r.half.y + khy_crowd::kKitWallHalf) / khy_crowd::kKitModule));
        EXPECT_GE(cells, 2);
        // Task 156i: a lift's shaft has a floor only at its foot and a ceiling only at its top.
        const bool lift = perUnit[r.unit][KitRole::ElevatorCar] > 0;
        const int noFloor = lift && r.storey > 0 ? 1 : 0, noCeiling = lift && r.storey < top[r.unit] ? 1 : 0;
        // Task 156c: a stair's cell has no floor over a flight (the storey under it has a Stair piece) and
        // no ceiling under one (this storey has); every other cell has both. A shop's room leaves out its
        // flats' stair core (the core's cells are the storey's too).
        const int below = r.storey > 0 ? n[{ r.unit, r.storey - 1 }][KitRole::Stair] : 0, here = c[KitRole::Stair];
        EXPECT_LE(here + below, 2);
        EXPECT_EQ(c[KitRole::Floor] + below + noFloor, c[KitRole::Ceiling] + here + noCeiling);
        EXPECT_GE(c[KitRole::Floor] + below + noFloor, cells);
        const bool house = perUnit[r.unit][KitRole::GableRoof] > 0;
        if (r.storey == 0) {
            if (house) {
                EXPECT_EQ(c[KitRole::WallDoor], 1);
                ++houses;
            } else {
                EXPECT_EQ(c[KitRole::ShopGlassDoor], 1);
                // Task 156i: a 2-cell front with a core is its shop's glass door and the flats' door.
                EXPECT_GE(c[KitRole::ShopGlass] + c[KitRole::WallDoor], 1) << r.unit;
                EXPECT_LE(c[KitRole::WallDoor], 1) << r.unit; // the flats' own door, by their stair
                // An office has no flats' door: its lobby is all its ground floor, in by the glass door.
                EXPECT_EQ(c[KitRole::WallDoor], office[r.unit] ? 0 : c[KitRole::Stair]) << r.unit;
                groundCells += c[KitRole::Floor];
            }
        } else {
            // Street and courtyard (task 156i: on a 2-cell lot its stair, now on every lot of 2+ storeys,
            // takes one of the courtyard's two windows).
            EXPECT_GE(c[KitRole::WallWindow] + c[KitRole::WallWindowWide], here > 0 || below > 0 ? 1 : 2) << r.unit;
        }
    }
    // A flat roof over every ground cell of the shops (at its top, or on a setback's terrace), one
    // pitched roof a house; no two walls in one place (they would flicker).
    std::set<std::tuple<long, long, long>> walls;
    int roofs = 0;
    for (const khy_crowd::KitPiece& p : t.kit) {
        roofs += p.role == KitRole::Roof ? 1 : 0;
        gables += p.role == KitRole::GableRoof ? 1 : 0;
        if (!isWall(p.role)) continue;
        const glm::vec3 m = wallMid(p);
        EXPECT_TRUE(walls.insert({ std::lround(m.x * 10.0f), std::lround(m.y * 10.0f), std::lround(m.z * 10.0f) }).second) << m.x << ", " << m.y << ", " << m.z;
    }
    EXPECT_EQ(roofs, groundCells);
    EXPECT_EQ(gables, houses);
    EXPECT_GE(houses, 20);
}

TEST(LivingTown, LightsForTheNight) {
    const khy_crowd::TownLayout t = khy_crowd::buildTown({});
    int street = 0, shop = 0, flat = 0;
    std::set<int> shopRooms;
    for (const khy_crowd::TownLamp& l : t.lamps) {
        switch (l.kind) {
        case khy_crowd::TownLamp::Kind::Street:
            ++street;
            ASSERT_GE(l.piece, 0);
            EXPECT_EQ(t.pieces[static_cast<size_t>(l.piece)].model, "SM_Prop_LightPole_Base_01");
            break;
        case khy_crowd::TownLamp::Kind::Shop:
            ++shop;
            shopRooms.insert(l.room);
            EXPECT_TRUE(khy_crowd::insideRoom(t.rooms[static_cast<size_t>(l.room)], l.pos));
            break;
        case khy_crowd::TownLamp::Kind::Flat:
            ++flat;
            EXPECT_TRUE(khy_crowd::insideRoom(t.rooms[static_cast<size_t>(l.room)], l.pos));
            EXPECT_GE(l.on, 16.0f);
            break;
        }
    }
    EXPECT_EQ(street, 5 * 5 * 8); // two on each side of every block
    EXPECT_EQ(shop, static_cast<int>(shopRooms.size())); // one light a shop
    for (const khy_crowd::TownPlace& p : t.places)
        if (p.room >= 0) {
            EXPECT_TRUE(shopRooms.count(p.room)) << "a shop with no light";
        }
    EXPECT_GT(flat, 100);
    // Room in the engine's many lights for these, the cottages' and a game's own.
    EXPECT_LE(static_cast<int>(t.lamps.size()) + 16, static_cast<int>(khy::Lighting::kMaxManyLights));
}

// Task 133d: at night the scene's key light is the moon, which rides at 25 degrees and up. Read as a
// sun, it said "day" all night, and the 200 street lamps (and the flats' evening lights) stayed off.
TEST(LivingTown, StreetLampsComeOnUnderTheMoon) {
    khy::DayNight clock;
    auto darkAt = [&](float hour, bool* oldRule = nullptr) {
        khy::Lighting lighting;
        khy::DayNight::apply(clock.lookAt(hour), lighting);
        const khy::Light& key = lighting.lights[0];
        if (oldRule) *oldRule = -key.direction.y < 0.17f;
        return khy_crowd::townIsDark(key, lighting.night.keyIsMoon);
    };
    bool oldRule = true;
    EXPECT_TRUE(darkAt(22.5f, &oldRule));
    EXPECT_FALSE(oldRule) << "the old rule (the key light's height) is wrong at 22:30, as on soucouyant";
    EXPECT_TRUE(darkAt(2.0f));
    EXPECT_TRUE(darkAt(18.6f)); // dusk: the sun under ten degrees
    EXPECT_FALSE(darkAt(12.0f));
    EXPECT_FALSE(darkAt(9.0f));
    // Under clouds the weather dims the moon to almost nothing: still the moon, still dark.
    khy::Lighting overcast;
    khy::DayNight::apply(clock.lookAt(22.5f), overcast);
    overcast.lights[0].intensity *= 0.18f;
    EXPECT_TRUE(khy_crowd::townIsDark(overcast.lights[0], overcast.night.keyIsMoon));
}

// Task 133d: a shop is fully lit while open (its staff in), keeps its window display lit in the evening
// once closed, and is dark in the small hours; the late cafes and corner shops are open at 22:30.
TEST(LivingTown, ShopLightsFollowTheOpeningHours) {
    khy::LifePlace shop;
    shop.opens = 9 * 60;
    shop.closes = 18 * 60;
    EXPECT_FLOAT_EQ(khy_crowd::shopLight(shop, 12.0f), 1.0f);
    EXPECT_FLOAT_EQ(khy_crowd::shopLight(shop, 18.4f), 1.0f); // closing up, the staff still in
    EXPECT_FLOAT_EQ(khy_crowd::shopLight(shop, 22.5f), khy_crowd::kShopWindowLight);
    EXPECT_FLOAT_EQ(khy_crowd::shopLight(shop, 2.0f), 0.0f);
    EXPECT_FLOAT_EQ(khy_crowd::shopLight(shop, 7.0f), 0.0f);
    EXPECT_FALSE(khy_crowd::placeOpen(shop, 22.5f));
    khy::LifePlace cafe;
    cafe.opens = 7 * 60;
    cafe.closes = 23 * 60;
    EXPECT_TRUE(khy_crowd::placeOpen(cafe, 22.5f));
    EXPECT_FLOAT_EQ(khy_crowd::shopLight(cafe, 22.5f), 1.0f);
    EXPECT_FLOAT_EQ(khy_crowd::shopLight(cafe, 23.6f), 0.0f); // closes after the windows go dark: straight off
    khy::LifePlace always; // no hours
    EXPECT_FLOAT_EQ(khy_crowd::shopLight(always, 3.0f), 1.0f);
    // The town has late shops for the night: cafes and corner shops, furnished, with staff till 23:00.
    const khy_crowd::TownLayout t = khy_crowd::buildTown({});
    int lateFurnished = 0;
    for (const khy_crowd::TownPlace& p : t.places)
        if (p.room >= 0 && p.post >= 0 && (p.kind == khy::LifePlaceKind::Cafe || p.kind == khy::LifePlaceKind::CornerShop)) ++lateFurnished;
    EXPECT_GE(lateFurnished, 2);
}

namespace {
// Where each of the town's lights stands (a street lamp's bulb turned by its pole's yaw) and how far it reaches.
std::vector<khy::ClusterLight> townLights(const khy_crowd::TownLayout& t, bool fade) {
    std::vector<khy::ClusterLight> lights;
    for (const khy_crowd::TownLamp& l : t.lamps) {
        if (l.kind == khy_crowd::TownLamp::Kind::Street) {
            const khy_crowd::TownPiece& p = t.pieces[static_cast<size_t>(l.piece)];
            const float a = glm::radians(p.yaw);
            const glm::vec3 b = l.pos; // in the pole's frame, turned by its yaw
            lights.push_back({ p.pos + glm::vec3(std::cos(a) * b.x + std::sin(a) * b.z, b.y, -std::sin(a) * b.x + std::cos(a) * b.z),
                               khy_crowd::lampLook(l.kind, fade).range });
        } else {
            lights.push_back({ l.pos, khy_crowd::lampLook(l.kind, fade).range });
        }
    }
    return lights;
}
} // namespace

// Task 133e: the night's 782 lights cost 2.65 ms of GPU on soucouyant, most of it in lamps a pixel's
// cell listed but that never reached it (seen from above, a pixel walked about 24 lights to be lit by
// one). With the first slice ending near the eye, finer cells and the tiles' side planes, a ground pixel
// walks a few, and still finds every lamp that reaches it (a missing one would be a hole in a pool).
// Task 133f: the street lamps reach 12 m now (they fade with distance), and the default cells are
// 24 x 14 x 32 from 4 m (soucouyant: within 0.1 ms of the best grid it tried); the old 9 m pools on the
// task 133e cells are checked too, so the two can be compared (the numbers printed).
TEST(LivingTown, NightCellsListFewLampsAndMissNone) {
    const khy_crowd::TownLayout t = khy_crowd::buildTown({});
    struct Setup {
        const char* name;
        bool fade;
        khy::ClusterGrid grid;
        std::array<float, 3> mostListed; // per ground pixel, on average: street, fly, plaza camera
    };
    khy::ClusterGrid old133e;
    old133e.x = 32; old133e.y = 18; old133e.z = 32; old133e.firstSlice = 5.0f;
    const std::vector<Setup> setups{
        { "default (133f)", true, khy::ClusterGrid{}, { 4.0f, 10.0f, 3.5f } },
        { "133e (9 m pools, 32x18x32@5)", false, old133e, { 3.0f, 7.0f, 2.0f } },
    };
    const glm::vec3 d = glm::normalize(t.streetPath[1] - t.streetPath[0]);
    const float r = t.extent * 0.42f;
    const std::array<std::pair<glm::vec3, glm::vec3>, 3> views{ {
        { t.streetPath[0] + d * 3.0f, t.streetPath[0] + d * 13.0f + glm::vec3(0.0f, -0.4f, 0.0f) }, // the street camera
        { glm::vec3(r * 0.7f, 52.0f, r * 0.7f), t.plaza + glm::vec3(0.0f, 2.0f, 0.0f) },           // the fly camera, high
        { t.plaza + glm::vec3(17.0f, 7.0f, 0.0f), t.plaza + glm::vec3(0.0f, 0.5f, 0.0f) },          // the plaza camera
    } };
    for (const Setup& s : setups) {
        const std::vector<khy::ClusterLight> lights = townLights(t, s.fade);
        const khy::ClusterGrid& g = s.grid;
        for (size_t vi = 0; vi < views.size(); ++vi) {
            const glm::vec3 eye = views[vi].first;
            const glm::mat4 view = glm::lookAt(eye, views[vi].second, glm::vec3(0.0f, 1.0f, 0.0f));
            glm::mat4 proj = glm::perspective(glm::radians(45.0f), 16.0f / 9.0f, 0.1f, 600.0f);
            proj[1][1] *= -1.0f;
            const auto cells = khy::clusterLights(g, lights, view, proj);
            for (const auto& c : cells) EXPECT_LT(c.size(), g.maxPerCluster);
            const glm::mat4 inv = glm::inverse(proj * view);
            const glm::vec2 screen(256.0f, 144.0f);
            double listed = 0.0;
            int pixels = 0, missed = 0;
            for (int j = 0; j < 144; ++j)
                for (int i = 0; i < 256; ++i) {
                    const glm::vec2 px(static_cast<float>(i) + 0.5f, static_cast<float>(j) + 0.5f);
                    const glm::vec2 ndc = px / screen * 2.0f - 1.0f;
                    const glm::vec4 a = inv * glm::vec4(ndc, 0.0f, 1.0f), b = inv * glm::vec4(ndc, 1.0f, 1.0f);
                    const glm::vec3 o = glm::vec3(a) / a.w, dir = glm::normalize(glm::vec3(b) / b.w - o);
                    if (dir.y > -1e-4f) continue;
                    const glm::vec3 ground = o - dir * (o.y / dir.y);
                    const int c = khy::clusterIndex(g, px, screen, -(view * glm::vec4(ground, 1.0f)).z);
                    if (c < 0) continue;
                    const std::vector<uint32_t>& list = cells[static_cast<size_t>(c)];
                    listed += static_cast<double>(list.size());
                    ++pixels;
                    for (size_t k = 0; k < lights.size(); ++k)
                        if (glm::length(ground - lights[k].position) < lights[k].range &&
                            std::find(list.begin(), list.end(), static_cast<uint32_t>(k)) == list.end())
                            ++missed;
                }
            ASSERT_GT(pixels, 1000);
            const double perPixel = listed / pixels;
            std::printf("[ cells    ] %s, camera %zu: %.2f lights listed per ground pixel\n", s.name, vi, perPixel);
            EXPECT_EQ(missed, 0) << s.name << " eye " << eye.x << " " << eye.y << " " << eye.z;
            EXPECT_LT(perPixel, static_cast<double>(s.mostListed[vi])) << s.name << " eye " << eye.x << " " << eye.y << " " << eye.z;
        }
    }
}

// Task 133f: broad dark diagonal bands lay across the shop fronts at night. They were the gaps between
// the street lamps' pools: a lamp lit its whole 9 m reach almost evenly and stopped, the lamps stand 15 m
// apart and 4.5 m out from the shop fronts, so between two of them the wall got no light at all. Fading
// with the square of the distance out to 12 m, the light under one lamp grades into the next: along the
// shop front, at every height up to the first floor's windows, the darkest point keeps a good share of
// the brightest, and no step is sharp.
TEST(LivingTown, StreetLampsLeaveNoDarkGapsOnTheShopFronts) {
    const khy_crowd::TownLayout t = khy_crowd::buildTown({});
    struct Pole {
        glm::vec3 foot, bulb, out; // out: from the shop front towards the road
    };
    std::vector<Pole> poles;
    for (const khy_crowd::TownLamp& l : t.lamps) {
        if (l.kind != khy_crowd::TownLamp::Kind::Street) continue;
        const khy_crowd::TownPiece& p = t.pieces[static_cast<size_t>(l.piece)];
        const float a = glm::radians(p.yaw);
        const glm::vec3 b = l.pos;
        const float o = glm::radians(p.yaw - 90.0f); // TownLayout turns a pole 90 degrees past facing the road
        poles.push_back({ p.pos, p.pos + glm::vec3(std::cos(a) * b.x + std::sin(a) * b.z, b.y, -std::sin(a) * b.x + std::cos(a) * b.z),
                          glm::vec3(std::sin(o), 0.0f, std::cos(o)) });
    }
    ASSERT_GE(poles.size(), 8u);
    for (const bool fade : { false, true }) {
        const khy_crowd::LampLook look = khy_crowd::lampLook(khy_crowd::TownLamp::Kind::Street, fade);
        std::vector<khy::Light> lamps;
        for (const Pole& p : poles) {
            khy::Light l;
            l.enabled = true;
            l.isDirectional = false;
            l.position = p.bulb;
            l.range = look.range;
            l.inverseSquare = look.inverseSquare;
            lamps.push_back(l);
        }
        // The first pole and the next along its kerb (15 m on): the shop front between them, 4.55 m in
        // from the poles (5 m from the kerb).
        const Pole& p0 = poles[0];
        const Pole* p1 = nullptr;
        for (const Pole& q : poles) {
            const float apart = glm::length(q.foot - p0.foot);
            if (glm::dot(q.out, p0.out) > 0.99f && apart > 13.0f && apart < 17.0f) p1 = &q;
        }
        ASSERT_NE(p1, nullptr);
        const glm::vec3 along = glm::normalize(p1->foot - p0.foot);
        const glm::vec3 wall0 = p0.foot - p0.out * 4.55f;
        float worst = 1.0f, sharpest = 0.0f;
        for (float h : { 1.0f, 3.0f, 5.0f, 7.0f }) {
            std::vector<float> row;
            for (const float s : khy::steps<float>(0.0f, glm::length(p1->foot - p0.foot), 0.25f)) {
                const glm::vec3 w = wall0 + along * s + glm::vec3(0.0f, h, 0.0f);
                float e = 0.0f;
                for (const khy::Light& l : lamps) {
                    const glm::vec3 toL = l.position - w;
                    const float nl = glm::dot(p0.out, toL) / std::max(glm::length(toL), 1e-4f);
                    if (nl > 0.0f) e += l.intensity * l.falloffAt(w) * nl;
                }
                row.push_back(e);
            }
            const float hi = *std::max_element(row.begin(), row.end());
            const float lo = *std::min_element(row.begin(), row.end());
            ASSERT_GT(hi, 0.0f);
            worst = std::min(worst, lo / hi);
            for (size_t i = 1; i < row.size(); ++i) sharpest = std::max(sharpest, std::abs(row[i] - row[i - 1]) / hi);
        }
        std::printf("[ shop front ] %s: the darkest point keeps %.0f%% of the brightest; the sharpest step %.1f%% per 25 cm\n",
                    fade ? "fading lamps (133f)" : "9 m pools (133e)", double(worst * 100.0f), double(sharpest * 100.0f));
        if (fade) {
            EXPECT_GT(worst, 0.12f);
            EXPECT_LT(sharpest, 0.06f);
        } else {
            EXPECT_LT(worst, 0.02f); // the gap the bands came from
        }
    }
}

// Task 133i: Kees saw two shop clerks standing inside each other. Indoors nobody's avoidance moves the
// people (they are put at their places, khy::CrowdTown::claimSpot), so the places alone keep them apart:
// every two places of the town's rooms (behind the counters, at the shelves, the till, the tables, the
// couches and the beds) are at least kMinApart apart, and each stands in its room. The staff behind a
// counter stand side by side (khy::CrowdSpot::row); in the old 0.25 m spread two stood 0.32 m apart.
TEST(LivingTown, NobodyIndoorsStandsInsideAnother) {
    constexpr float kMinApart = 0.5f; // between two people's middles: a body is about 0.45 m across the shoulders
    const khy_crowd::TownLayout t = khy_crowd::buildTown({});
    struct Place {
        glm::vec3 at;
        int spot;
    };
    std::vector<Place> places;
    for (size_t s = 0; s < t.spots.size(); ++s) {
        const khy::CrowdSpot& sp = t.spots[s];
        if (!sp.inside) continue;
        const int n = std::max(1, sp.capacity);
        for (int k = 0; k < n; ++k) places.push_back({ khy::CrowdTown::seatPoint(sp, k, n), static_cast<int>(s) });
    }
    // Task 156b: fewer, larger shops; task 156i: the office district's lobbies have no counter, and a
    // shop beside a lift is too narrow for shelves.
    ASSERT_GT(places.size(), 340u);
    // Each in its room (the rooms the places' shops have).
    int checked = 0;
    for (const khy_crowd::TownPlace& place : t.places) {
        if (place.room < 0) continue;
        std::vector<int> spots = place.seats;
        if (place.post >= 0) spots.push_back(place.post);
        for (int s : spots) {
            const khy::CrowdSpot& sp = t.spots[static_cast<size_t>(s)];
            for (int k = 0; k < std::max(1, sp.capacity); ++k) {
                EXPECT_TRUE(khy_crowd::insideRoom(t.rooms[static_cast<size_t>(place.room)], khy::CrowdTown::seatPoint(sp, k, std::max(1, sp.capacity)), 0.2f))
                    << khy::lifePlaceKindName(place.kind);
                ++checked;
            }
        }
    }
    EXPECT_GT(checked, 340);
    // No two closer than kMinApart (sorted by x, then a window: the town has thousands).
    std::sort(places.begin(), places.end(), [](const Place& a, const Place& b) { return a.at.x < b.at.x; });
    float closest = 1e9f;
    int tooClose = 0;
    for (size_t a = 0; a < places.size(); ++a)
        for (size_t b = a + 1; b < places.size() && places[b].at.x - places[a].at.x < kMinApart; ++b) {
            const glm::vec3 d = places[b].at - places[a].at;
            if (std::fabs(d.y) > 1.0f) continue; // another floor
            const float apart = std::sqrt(d.x * d.x + d.z * d.z);
            closest = std::min(closest, apart);
            if (apart < kMinApart) {
                ++tooClose;
                if (tooClose < 5) ADD_FAILURE() << "two places " << apart << " m apart, spots " << places[a].spot << " and " << places[b].spot;
            }
        }
    std::printf("[ indoors ] %zu places, the closest two %.2f m apart\n", places.size(), double(closest));
    EXPECT_EQ(tooClose, 0);
    // The two behind a counter: side by side across the way they face, the counter's width between them.
    khy::CrowdSpot post;
    post.pos = glm::vec3(1.0f, 0.0f, 2.0f);
    post.yaw = glm::radians(90.0f); // facing +x: side by side along z
    post.row = 0.85f;
    const glm::vec3 a = khy::CrowdTown::seatPoint(post, 0, 2), b = khy::CrowdTown::seatPoint(post, 1, 2);
    EXPECT_NEAR(glm::length(a - b), 0.85f, 1e-4f);
    EXPECT_NEAR(a.x, 1.0f, 1e-4f);
    EXPECT_NEAR(0.5f * (a.z + b.z), 2.0f, 1e-4f);
}

namespace {
// The light at `at` from a room light as the shaders take it: its fade, and its room's box when it has one.
float roomLight(const khy::Light& l, const glm::vec3& at) { return l.falloffAt(at); }

khy::Light roomLamp(const khy_crowd::TownLayout& t, const khy_crowd::TownLamp& tl, bool clip) {
    khy::Light l;
    l.isDirectional = false;
    l.enabled = true;
    l.position = tl.pos;
    const khy_crowd::LampLook look = khy_crowd::lampLook(tl.kind, true);
    l.range = look.range;
    l.inverseSquare = look.inverseSquare;
    if (clip) {
        const bool shop = tl.kind == khy_crowd::TownLamp::Kind::Shop;
        const khy_crowd::RoomLightBox b = khy_crowd::roomLightBox(t.rooms[static_cast<size_t>(tl.room)], shop ? khy_crowd::kShopSpill : 0.0f,
                                                                  shop ? khy_crowd::kShopSpillDown : 0.0f);
        l.clipCentre = b.centre;
        l.clipHalf = b.half;
        l.clipYaw = b.yaw;
    }
    return l;
}
} // namespace

// Task 133i: "some shop lighting is not correct". A shop's light (7 m reach in a 4.7 m room) and a flat's
// (5.5 m) have no shadows, so they shone through the walls: an open shop lit the closed one next door at
// 60% of its own light, and the flats over it. Kept to its room's box, a light lights its own room (all
// of it: the floor's corners, the walls, the ceiling), its window's pool on the pavement for a shop, and
// nothing in the rooms beside, over or under it.
TEST(LivingTown, RoomLightsStayInTheirRooms) {
    const khy_crowd::TownLayout t = khy_crowd::buildTown({});
    int lamps = 0, neighbours = 0;
    float leakBefore = 0.0f, leakAbove = 0.0f, leakAfter = 0.0f;
    for (const khy_crowd::TownLamp& tl : t.lamps) {
        if (tl.kind == khy_crowd::TownLamp::Kind::Street || tl.room < 0) continue;
        ++lamps;
        const khy_crowd::KitRoom& own = t.rooms[static_cast<size_t>(tl.room)];
        const khy::Light old = roomLamp(t, tl, false), now = roomLamp(t, tl, true);
        ASSERT_TRUE(now.clipped());
        // Its own room, corner to corner, floor to ceiling, and the walls' inner faces.
        for (float x : { -1.0f, 0.0f, 1.0f })
            for (float z : { -1.0f, 0.0f, 1.0f })
                for (float y : { 0.0f, 1.5f, 2.94f }) {
                    const glm::vec3 p = khy_crowd::roomPoint(own, { x * (own.half.x + 0.01f), z * (own.half.y + 0.01f) }, y);
                    EXPECT_TRUE(now.insideClip(p)) << x << " " << y << " " << z;
                }
        // A shop's window lights the pavement out front; a flat's light stays in.
        const glm::vec3 pavement = khy_crowd::roomPoint(own, { 0.0f, own.half.y + 2.0f }, -0.02f);
        EXPECT_EQ(now.insideClip(pavement), tl.kind == khy_crowd::TownLamp::Kind::Shop);
        EXPECT_FALSE(now.insideClip(khy_crowd::roomPoint(own, { 0.0f, -own.half.y - 0.3f }, 1.0f))); // behind the back wall
        // Every other room near it gets none of it (its middle, a metre up, and the floor by the shared wall).
        for (size_t r = 0; r < t.rooms.size(); ++r) {
            if (static_cast<int>(r) == tl.room) continue;
            const khy_crowd::KitRoom& other = t.rooms[r];
            if (glm::length(other.mid - own.mid) > 7.0f) continue;
            ++neighbours;
            // Before: the share of its own room's middle it gave the neighbour's middle (a metre up: walls,
            // furniture and people face it there), beside it and over or under it.
            const float ownMiddle = std::max(roomLight(old, khy_crowd::roomPoint(own, { 0.0f, 0.0f }, 1.0f)), 1e-6f);
            const float share = roomLight(old, khy_crowd::roomPoint(other, { 0.0f, 0.0f }, 1.0f)) / ownMiddle;
            if (other.storey == own.storey) leakBefore = std::max(leakBefore, share);
            else leakAbove = std::max(leakAbove, share);
            for (const glm::vec3& p : { khy_crowd::roomPoint(other, { 0.0f, 0.0f }, 1.0f), khy_crowd::roomPoint(other, { 0.0f, 0.0f }, 0.05f) })
                leakAfter = std::max(leakAfter, roomLight(now, p));
        }
        // The reach the cells list it by: no farther than its box's far corner, never past its range.
        EXPECT_LE(now.clippedReach(), now.range + 1e-4f);
        EXPECT_GT(now.clippedReach(), 3.0f);
    }
    std::printf("[ room lights ] %d lights, %d rooms near them: before, the most one lit the room beside's middle %.0f%% as bright as its own, "
                "the room over or under %.0f%%; now %.0f%%\n",
                lamps, neighbours, static_cast<double>(leakBefore) * 100.0, static_cast<double>(leakAbove) * 100.0, static_cast<double>(leakAfter) * 100.0);
    EXPECT_GT(lamps, 350); // task 156b: fewer, larger shops and flats
    EXPECT_GT(neighbours, 1000);
    EXPECT_GT(leakBefore, 0.3f); // the bug: a third and more through the wall
    EXPECT_EQ(leakAfter, 0.0f);
}

// Kees 2026-11-14 23:36 (task 156b's town): every outside wall must show its outside (the piece's +z
// face, where its windows' sills and the awnings are) to the street, never its inside face: half a
// metre out of the wall's middle is in no room of its storey, half a metre in is in its own unit's room.
// Walls between two units (both sides in a room) are plain and face either way.
TEST(LivingTown, EveryOutsideWallFacesOut) {
    for (const bool varied : { true, false }) {
        khy_crowd::TownOptions o;
        o.varied = varied;
        o.suburb = varied;
        o.plans = false; // a stair core's hall is no room of its own (the facing doesn't depend on the plans)
        const khy_crowd::TownLayout t = khy_crowd::buildTown(o);
        int outside = 0;
        for (const khy_crowd::KitPiece& p : t.kit) {
            if (!isWall(p.role)) continue;
            const glm::vec3 m = wallMid(p) + glm::vec3(0.0f, 1.5f, 0.0f), n = wallOut(p);
            bool outIn = false, inOwn = false;
            for (const khy_crowd::KitRoom& r : t.rooms) {
                if (r.storey != p.storey) continue;
                if (khy_crowd::insideRoom(r, m + n * 0.5f)) outIn = true;
                if (r.unit == p.unit && khy_crowd::insideRoom(r, m - n * 0.5f)) inOwn = true;
            }
            if (outIn && inOwn) continue; // between two units
            ++outside;
            EXPECT_FALSE(outIn) << khy_crowd::kitRoleName(p.role) << " unit " << p.unit << " storey " << p.storey << " faces into a room";
            EXPECT_TRUE(inOwn) << khy_crowd::kitRoleName(p.role) << " unit " << p.unit << " storey " << p.storey << " has its back to the street";
        }
        EXPECT_GT(outside, 2500);
    }
}
