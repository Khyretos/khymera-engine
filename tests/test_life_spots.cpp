// Seats, beds and counters carry their own spots for the town's people (khy/LifeSpots.h, row 31 step 2).
#include "khy/LifeSpots.h"

#include <glm/gtc/matrix_transform.hpp>
#include <gtest/gtest.h>

using khy::LifeSpot;
using khy::LifeThing;
namespace interact = khy::interact;

namespace {

interact::Shape shape(const char* name, interact::ShapeKind kind, glm::vec3 position, glm::vec3 half) {
    interact::Shape s;
    s.name = name;
    s.kind = kind;
    s.position = position;
    s.halfSize = half;
    return s;
}

interact::Table furniture() {
    interact::Table t;
    interact::Entry chair;
    chair.tags = { "sittable" };
    chair.shapes.push_back(shape("seat", interact::ShapeKind::Sit, { 0.0f, 0.45f, 0.12f }, { 0.2f, 0.0f, 0.2f }));
    chair.shapes.push_back(shape("grip", interact::ShapeKind::Grab, { 0.0f, 0.9f, -0.2f }, { 0.02f, 0.06f, 0.02f })); // not a place to be
    t.put("Pack/Chair", chair);
    interact::Entry bed;
    bed.tags = { "bed", "sittable" };
    bed.shapes.push_back(shape("mattress", interact::ShapeKind::Sit, { 0.0f, 0.5f, 0.1f }, { 0.45f, 0.1f, 0.9f }));
    t.put("Pack/Bed", bed);
    interact::Entry counter;
    counter.tags = { "counter" };
    counter.shapes.push_back(shape("staff", interact::ShapeKind::Use, { 0.0f, 0.0f, -0.75f }, { 1.0f, 0.9f, 0.3f }));
    t.put("Pack/Counter", counter);
    interact::Entry desk = counter; // a reception desk: the receptionist behind, visitors at the front
    desk.shapes.push_back(shape("till", interact::ShapeKind::Use, { 0.0f, 0.0f, 0.85f }, { 0.4f, 0.9f, 0.4f }));
    t.put("Pack/Desk", desk);
    interact::Entry shelf;
    shelf.tags = { "browse" };
    shelf.shapes.push_back(shape("front", interact::ShapeKind::Use, { 0.0f, 0.0f, 0.6f }, { 0.6f, 0.9f, 0.4f }));
    t.put("Pack/Shelf", shelf);
    interact::Entry door;
    door.tags = { "openable" };
    door.shapes.push_back(shape("front", interact::ShapeKind::Use, { 0.0f, 0.0f, 0.5f }, { 0.5f, 1.0f, 0.3f }));
    t.put("Pack/Door", door);
    return t;
}

LifeThing thing(const char* asset, const glm::mat4& at, float floor = 0.0f, const char* copy = "") {
    LifeThing t;
    t.asset = asset;
    t.copyKey = copy;
    t.transform = at;
    t.floor = floor;
    return t;
}

} // namespace

TEST(LifeSpots, ASeatIsOnTheFloorUnderItFacingTheWayTheChairFaces) {
    const interact::Table t = furniture();
    // Turned 90 degrees: the chair's front (+z) faces +x; its lowest point 2 cm under its origin.
    const glm::mat4 at = glm::rotate(glm::translate(glm::mat4(1.0f), glm::vec3(10.0f, 2.0f, 5.0f)), glm::radians(90.0f), glm::vec3(0, 1, 0));
    const std::vector<LifeSpot> spots = khy::lifeSpots(t, { thing("Pack/Chair", at, -0.02f) });
    ASSERT_EQ(spots.size(), 1u); // the grip gives none
    const LifeSpot& s = spots[0];
    EXPECT_EQ(s.use, LifeSpot::Use::Seat);
    EXPECT_EQ(s.thing, 0u);
    EXPECT_NEAR(s.spot.pos.x, 10.12f, 1e-4f);
    EXPECT_NEAR(s.spot.pos.y, 1.98f, 1e-4f);
    EXPECT_NEAR(s.spot.pos.z, 5.0f, 1e-4f);
    EXPECT_NEAR(s.spot.yaw, glm::radians(90.0f), 1e-4f);
    EXPECT_EQ(s.spot.action, khy::CrowdAction::Sit);
    EXPECT_TRUE(s.spot.inside);
    EXPECT_TRUE(s.spot.staffOnly);
}

TEST(LifeSpots, ABedIsSleptOnAtItsTopAndAnOwnTagMakesAChairOne) {
    const interact::Table base = furniture();
    const std::vector<LifeSpot> spots = khy::lifeSpots(base, { thing("Pack/Bed", glm::mat4(1.0f)) });
    ASSERT_EQ(spots.size(), 1u);
    EXPECT_EQ(spots[0].use, LifeSpot::Use::Bed);
    EXPECT_EQ(spots[0].spot.action, khy::CrowdAction::Sleep);
    EXPECT_NEAR(spots[0].spot.pos.y, 0.6f, 1e-4f); // 0.5 + its half height 0.1
    EXPECT_NEAR(spots[0].spot.pos.z, 0.1f, 1e-4f);
    EXPECT_NEAR(spots[0].spot.yaw, 0.0f, 1e-4f);

    // One copy of the chair tagged "bed" on its own: its seat (a plane) is slept on, at the plane.
    interact::Table t = furniture();
    t.put("copy:c1", interact::ownTagsEntry({ "bed" }));
    const std::vector<LifeSpot> own = khy::lifeSpots(t, { thing("Pack/Chair", glm::mat4(1.0f), 0.0f, "c1"), thing("Pack/Chair", glm::mat4(1.0f)) });
    ASSERT_EQ(own.size(), 2u);
    EXPECT_EQ(own[0].use, LifeSpot::Use::Bed);
    EXPECT_NEAR(own[0].spot.pos.y, 0.45f, 1e-4f);
    EXPECT_EQ(own[1].use, LifeSpot::Use::Seat); // the other copy is still a chair
    EXPECT_EQ(own[1].thing, 1u);
}

TEST(LifeSpots, ACounterTakesAsManyStaffAsFitAndAShelfTwoBrowsers) {
    const interact::Table t = furniture();
    const glm::mat4 at = glm::translate(glm::mat4(1.0f), glm::vec3(0.0f, 0.0f, 20.0f));
    const std::vector<LifeSpot> spots = khy::lifeSpots(t, { thing("Pack/Counter", at), thing("Pack/Counter", glm::scale(at, glm::vec3(1.5f))),
                                                            thing("Pack/Shelf", glm::mat4(1.0f)), thing("Pack/Door", glm::mat4(1.0f)) });
    ASSERT_EQ(spots.size(), 3u); // the door's use zone is no place to stand about
    EXPECT_EQ(spots[0].use, LifeSpot::Use::Post);
    EXPECT_NEAR(spots[0].spot.pos.z, 19.25f, 1e-4f);
    EXPECT_EQ(spots[0].spot.capacity, 2); // 2 m across: two 0.85 m apart
    EXPECT_NEAR(spots[0].spot.row, khy::kLifeStaffApart, 1e-6f);
    EXPECT_EQ(spots[1].spot.capacity, 3); // 1.5 times as wide: 3 m
    EXPECT_NEAR(spots[1].spot.pos.z, 18.875f, 1e-4f);
    EXPECT_EQ(spots[2].use, LifeSpot::Use::Browse);
    EXPECT_NEAR(spots[2].spot.spread, 0.4f, 1e-6f);
    EXPECT_EQ(spots[2].spot.capacity, 2);
    EXPECT_EQ(spots[2].spot.action, khy::CrowdAction::Idle);

    // A counter's second Use shape is the customers' (the till), not a second post.
    const std::vector<LifeSpot> desk = khy::lifeSpots(t, { thing("Pack/Desk", glm::mat4(1.0f)) });
    ASSERT_EQ(desk.size(), 2u);
    EXPECT_EQ(desk[0].use, LifeSpot::Use::Post);
    EXPECT_EQ(desk[1].use, LifeSpot::Use::Browse);
    EXPECT_NEAR(desk[1].spot.pos.z, 0.85f, 1e-4f);
    EXPECT_EQ(desk[1].spot.capacity, 2);
}

TEST(LifeSpots, ATurnedRoomHoldsWhatIsInsideIt) {
    khy::LifeRoom r;
    r.centre = { 10.0f, 1.0f, 10.0f };
    r.half = { 2.0f, 1.5f, 3.0f };
    r.yaw = glm::radians(90.0f); // its long side (z) runs along the world's x
    const std::vector<khy::LifeRoom> rooms = { r };
    EXPECT_EQ(khy::lifeRoomOf(rooms, { 12.5f, 1.0f, 10.0f }), 0);
    EXPECT_EQ(khy::lifeRoomOf(rooms, { 10.0f, 1.0f, 12.5f }), -1);
    EXPECT_EQ(khy::lifeRoomOf(rooms, { 12.5f, 3.0f, 10.0f }), -1); // over the ceiling
}

TEST(LifeSpots, EachPlaceGetsTheSpotsInItsRoom) {
    std::vector<khy::LifePlace> places(2);
    places[0].seats = { 1 }; // kept
    khy::LifeRoom home, shop;
    home.centre = { 0.0f, 1.0f, 0.0f };
    home.half = { 3.0f, 2.0f, 3.0f };
    shop.centre = { 0.0f, 1.0f, 20.0f };
    shop.half = { 3.0f, 2.0f, 3.0f };
    auto spot = [](LifeSpot::Use use, glm::vec3 at) {
        LifeSpot s;
        s.use = use;
        s.spot.pos = at;
        return s;
    };
    const std::vector<LifeSpot> spots = {
        spot(LifeSpot::Use::Bed, { 0.0f, 0.6f, 0.1f }),     spot(LifeSpot::Use::Seat, { 1.0f, 0.0f, 1.0f }),
        spot(LifeSpot::Use::Post, { 0.0f, 0.0f, 19.25f }),  spot(LifeSpot::Use::Post, { 1.0f, 0.0f, 19.0f }), // a second post: one a place
        spot(LifeSpot::Use::Browse, { 0.0f, 0.0f, 21.0f }), spot(LifeSpot::Use::Seat, { 50.0f, 0.0f, 50.0f }), // in no room
        spot(LifeSpot::Use::Seat, { 0.0f, 0.0f, 0.0f }),                                                      // not in the town
    };
    EXPECT_EQ(khy::giveLifeSpots(places, { home, shop }, spots, { 4, 5, 6, 7, 8, 9, -1 }), 4);
    EXPECT_EQ(places[0].beds, std::vector<int>({ 4 }));
    EXPECT_EQ(places[0].seats, std::vector<int>({ 1, 5 }));
    EXPECT_EQ(places[0].post, -1);
    EXPECT_TRUE(places[0].interior);
    EXPECT_EQ(places[1].post, 6);
    EXPECT_EQ(places[1].seats, std::vector<int>({ 8 }));
    EXPECT_TRUE(places[1].beds.empty());
    EXPECT_TRUE(places[1].interior);
}
