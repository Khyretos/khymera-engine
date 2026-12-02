// RoomFit (khy/RoomFit.h): pieces fitted into rooms by their boxes, never into a wall.
#include "khy/RoomFit.h"

#include <gtest/gtest.h>

using namespace khy::roomfit;

namespace {

Room room(const char* id, glm::vec2 lo, glm::vec2 hi) { return { id, { lo, hi }, {} }; }

Item item(const char* id, glm::vec2 size, glm::vec2 want) {
    Item it;
    it.id = id;
    it.size = size;
    it.want = want;
    return it;
}

Rect footprint(const Placed& p, glm::vec2 size) {
    const glm::vec2 s = p.quarter % 2 ? glm::vec2(size.y, size.x) : size;
    return { p.centre - s * 0.5f, p.centre + s * 0.5f };
}

bool inside(const Rect& in, const Rect& r) { return r.min.x >= in.min.x - 1e-4f && r.min.y >= in.min.y - 1e-4f && r.max.x <= in.max.x + 1e-4f && r.max.y <= in.max.y + 1e-4f; }

} // namespace

// The meteor house's TV cabinet (2.89 x 0.60 m) in a 2.3 m wide, 4.6 m deep room: it goes in turned along the room,
// never through the wall.
TEST(RoomFit, TooWideTurnsAlongTheRoom) {
    const Room living = room("living", { -3.61f, -2.3f }, { -1.27f, 2.3f });
    const Result r = fit({ living }, { item("tv", { 2.894f, 0.6f }, { -2.5f, 2.0f }) });
    ASSERT_EQ(r.placed.size(), 1u);
    EXPECT_EQ(r.placed[0].quarter, 1);
    EXPECT_TRUE(inside(living.floor, footprint(r.placed[0], { 2.894f, 0.6f })));
}

TEST(RoomFit, TooWideAndNoTurnsIsRejectedWithWhy) {
    Item tv = item("tv", { 2.894f, 0.6f }, { -2.5f, 2.0f });
    tv.turns = false;
    const Result r = fit({ room("living", { -3.61f, -2.3f }, { -1.27f, 2.3f }) }, { tv });
    EXPECT_TRUE(r.placed.empty());
    ASSERT_EQ(r.rejected.size(), 1u);
    EXPECT_NE(r.rejected[0].why.find("bigger than room living"), std::string::npos) << r.rejected[0].why;
}

// A piece that only just fits keeps `tight` to both walls, centred.
TEST(RoomFit, JustFitsKeepsTheTightGap) {
    const Room bed = room("bedroom", { 1.504f, -2.3f }, { 3.61f, 2.3f });
    const Result r = fit({ bed }, { item("bed", { 2.091f, 2.609f }, { 2.5f, -0.9f }) });
    ASSERT_EQ(r.placed.size(), 1u);
    EXPECT_EQ(r.placed[0].quarter, 0);
    const Rect f = footprint(r.placed[0], { 2.091f, 2.609f });
    EXPECT_GE(f.min.x - bed.floor.min.x, 0.005f - 1e-4f);
    EXPECT_GE(bed.floor.max.x - f.max.x, 0.005f - 1e-4f);
}

// The second of two pieces wanting the same spot goes to the nearest free one, clearance apart.
TEST(RoomFit, OverlapMovesToTheNearestFreeSpot) {
    const Room r0 = room("r", { 0.0f, 0.0f }, { 4.0f, 4.0f });
    const Result r = fit({ r0 }, { item("a", { 1.0f, 1.0f }, { 2.0f, 2.0f }), item("b", { 1.0f, 1.0f }, { 2.0f, 2.0f }) });
    ASSERT_EQ(r.placed.size(), 2u);
    const Rect a = footprint(r.placed[0], { 1.0f, 1.0f }), b = footprint(r.placed[1], { 1.0f, 1.0f });
    const bool apart = a.max.x + 0.03f <= b.min.x + 1e-4f || b.max.x + 0.03f <= a.min.x + 1e-4f || a.max.y + 0.03f <= b.min.y + 1e-4f ||
                       b.max.y + 0.03f <= a.min.y + 1e-4f;
    EXPECT_TRUE(apart);
    EXPECT_TRUE(inside(r0.floor, b));
}

// A doorway kept clear: nothing is put over it.
TEST(RoomFit, KeepClearStaysFree) {
    Room r0 = room("r", { 0.0f, 0.0f }, { 3.0f, 3.0f });
    r0.keepClear.push_back({ { 2.0f, 2.0f }, { 3.0f, 3.0f } });
    const Result r = fit({ r0 }, { item("chair", { 0.5f, 0.5f }, { 2.6f, 2.6f }) });
    ASSERT_EQ(r.placed.size(), 1u);
    const Rect f = footprint(r.placed[0], { 0.5f, 0.5f });
    EXPECT_TRUE(f.max.x <= 2.0f - 0.03f + 1e-4f || f.max.y <= 2.0f - 0.03f + 1e-4f);
}

// Against a wall: its back `tight` from the nearest wall's face.
TEST(RoomFit, AgainstTheNearestWall) {
    Item wardrobe = item("w", { 1.24f, 0.57f }, { 2.5f, 3.6f });
    wardrobe.againstWall = true;
    const Result r = fit({ room("r", { 0.0f, 0.0f }, { 5.0f, 4.0f }) }, { wardrobe });
    ASSERT_EQ(r.placed.size(), 1u);
    EXPECT_NEAR(r.placed[0].centre.y, 4.0f - 0.005f - 0.285f, 1e-4f);
    EXPECT_NEAR(r.placed[0].centre.x, 2.5f, 1e-4f);
}

// What an item gets depends only on the rooms and the items before it: more items after it change nothing.
TEST(RoomFit, LaterItemsDontMoveEarlierOnes) {
    const Room r0 = room("r", { 0.0f, 0.0f }, { 4.0f, 4.0f });
    const Result one = fit({ r0 }, { item("a", { 1.0f, 1.0f }, { 1.0f, 1.0f }) });
    const Result two = fit({ r0 }, { item("a", { 1.0f, 1.0f }, { 1.0f, 1.0f }), item("b", { 2.0f, 2.0f }, { 1.0f, 1.0f }) });
    ASSERT_FALSE(one.placed.empty());
    ASSERT_FALSE(two.placed.empty());
    EXPECT_EQ(one.placed[0].centre, two.placed[0].centre);
}

// The room is the one holding the wanted spot, or the named one.
TEST(RoomFit, RoomByWantOrByName) {
    const Room a = room("a", { 0.0f, 0.0f }, { 2.0f, 2.0f }), b = room("b", { 2.2f, 0.0f }, { 4.2f, 2.0f });
    Item x = item("x", { 0.5f, 0.5f }, { 3.0f, 1.0f });
    Item y = item("y", { 0.5f, 0.5f }, { 3.0f, 1.0f });
    y.room = "a";
    const Result r = fit({ a, b }, { x, y });
    ASSERT_EQ(r.placed.size(), 2u);
    EXPECT_EQ(r.placed[0].room, "b");
    EXPECT_EQ(r.placed[1].room, "a");
    EXPECT_TRUE(inside(a.floor, footprint(r.placed[1], { 0.5f, 0.5f })));
}

// Wall-facing: a bookshelf (1.15 m wide, 0.38 m deep) wanted by the -x wall turns a quarter, its back to that wall.
TEST(RoomFit, AgainstAWallTurnsItsBackToIt) {
    Item shelf = item("shelf", { 1.15f, 0.38f }, { 0.3f, 2.0f });
    shelf.againstWall = true;
    const Result r = fit({ room("r", { 0.0f, 0.0f }, { 4.0f, 4.0f }) }, { shelf });
    ASSERT_EQ(r.placed.size(), 1u);
    EXPECT_EQ(r.placed[0].quarter, 1);
    EXPECT_NEAR(r.placed[0].centre.x, 0.005f + 0.19f, 1e-4f);
    EXPECT_NEAR(r.placed[0].centre.y, 2.0f, 1e-4f);
}
