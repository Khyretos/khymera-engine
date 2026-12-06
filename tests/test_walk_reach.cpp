// khy/WalkReach.h: a person can walk from the way in to every room and to every piece they use (Kees 2026-12-06).
#include "khy/WalkReach.h"

#include <gtest/gtest.h>

#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <string>

using namespace khy::walkreach;

namespace {

Rect R(float x0, float z0, float x1, float z1) { return { { x0, z0 }, { x1, z1 } }; }

// A one-bedroom flat, 8 x 6 m: a hallway along the west side with the front door in its south wall, the bathroom
// and the bedroom on the south side, the living room on the north. Walls 0.1 m thick, doorways 0.8 to 0.9 m.
struct Flat {
    Plan plan;
    Rect hall = R(0.05f, 0.05f, 1.95f, 5.95f), bath = R(2.05f, 0.05f, 4.95f, 2.95f), bed = R(5.05f, 0.05f, 7.95f, 2.95f), living = R(2.05f, 3.05f, 7.95f, 5.95f);
    Flat() {
        plan.bounds = R(-0.5f, -0.8f, 8.3f, 6.3f);
        plan.entrances = { { 1.0f, -0.6f } }; // on the landing, before the front door
        auto wall = [&](const char* id, Rect r) { plan.solids.push_back({ id, r, true }); };
        wall("south-a", R(-0.05f, -0.05f, 0.6f, 0.05f)); // the front door 0.6..1.4
        wall("south-b", R(1.4f, -0.05f, 8.05f, 0.05f));
        wall("north", R(-0.05f, 5.95f, 8.05f, 6.05f));
        wall("west", R(-0.05f, -0.05f, 0.05f, 6.05f));
        wall("east", R(7.95f, -0.05f, 8.05f, 6.05f));
        wall("hall-a", R(1.95f, -0.05f, 2.05f, 1.0f)); // hall to bath 1.0..1.8, hall to living 4.0..4.9
        wall("hall-b", R(1.95f, 1.8f, 2.05f, 4.0f));
        wall("hall-c", R(1.95f, 4.9f, 2.05f, 6.05f));
        wall("bath-bed", R(4.95f, -0.05f, 5.05f, 3.05f));
        wall("mid-a", R(1.95f, 2.95f, 6.0f, 3.05f)); // living to bed 6.0..6.9
        wall("mid-b", R(6.9f, 2.95f, 8.05f, 3.05f));
    }
    void put(const char* id, Rect box) { plan.solids.push_back({ id, box }); }
    std::vector<Target> rooms() const {
        return { roomTarget("hall", hall), roomTarget("bath", bath), roomTarget("bedroom", bed), roomTarget("living", living) };
    }
};

// Writes the check's picture as a PNG-less PPM next to the test run (KHY_WALK_PICTURES names a folder; the proof page
// converts them), so the grid can be looked at.
void savePicture(const char* name, const Result& r, const Plan& plan, const std::vector<Target>& t) {
    const char* dir = std::getenv("KHY_WALK_PICTURES");
    if (!dir || !*dir) return;
    int w = 0, h = 0;
    const std::vector<uint8_t> rgb = picture(r, plan, t, 6, &w, &h);
    std::filesystem::create_directories(dir);
    std::ofstream out(std::filesystem::path(dir) / (std::string(name) + ".ppm"), std::ios::binary);
    out << "P6\n" << w << " " << h << "\n255\n";
    out.write(reinterpret_cast<const char*>(rgb.data()), static_cast<std::streamsize>(rgb.size()));
}

} // namespace

TEST(WalkReach, AnEmptyFlatReachesEveryRoom) {
    Flat f;
    const auto t = f.rooms();
    const Result r = check(f.plan, t);
    for (const TargetResult& tr : r.targets) EXPECT_TRUE(tr.reached) << tr.id << " blocked by " << tr.blockedBy;
    EXPECT_TRUE(r.ok());
    EXPECT_GT(r.reachedShare, 0.95f); // only the landing's corners and nothing else are out of reach
    // The bedroom is through the hall and the living room: further than the bathroom off the hall.
    EXPECT_GT(r.targets[2].walk, r.targets[1].walk);
}

TEST(WalkReach, AFurnishedFlatReachesEveryRoomAndEveryPieceItUses) {
    Flat f;
    f.put("bed", R(6.4f, 0.05f, 7.9f, 2.05f)); // head on the south wall, its west side free
    f.put("nightstand", R(5.95f, 0.05f, 6.4f, 0.5f));
    f.put("wardrobe", R(5.05f, 0.05f, 5.65f, 1.2f)); // against the west wall, facing the bed
    f.put("toilet", R(4.2f, 0.05f, 4.9f, 0.8f));
    f.put("sink", R(2.7f, 0.05f, 3.5f, 0.55f));
    f.put("mirror", R(2.8f, 0.05f, 3.4f, 0.08f)); // on the wall over the sink
    f.put("sofa", R(4.0f, 5.05f, 6.2f, 5.95f));
    f.put("table", R(4.4f, 3.5f, 5.8f, 4.1f));
    f.put("kitchen", R(7.35f, 3.05f, 7.95f, 5.95f)); // a counter along the east wall
    auto t = f.rooms();
    t.push_back(useSpot("bed", "bed", R(6.4f, 0.05f, 7.9f, 2.05f), Side::Long));
    t.push_back(useSpot("wardrobe", "wardrobe", R(5.05f, 0.05f, 5.65f, 1.2f), Side::Front, { 1.0f, 0.0f }));
    t.push_back(useSpot("toilet", "toilet", R(4.2f, 0.05f, 4.9f, 0.8f), Side::Front, { 0.0f, 1.0f }));
    t.push_back(useSpot("sink", "sink", R(2.7f, 0.05f, 3.5f, 0.55f), Side::Front, { 0.0f, 1.0f }));
    t.push_back(useSpot("sofa", "sofa", R(4.0f, 5.05f, 6.2f, 5.95f), Side::Front, { 0.0f, -1.0f }));
    t.push_back(useSpot("table", "table", R(4.4f, 3.5f, 5.8f, 4.1f), Side::Any));
    t.push_back(useSpot("kitchen", "kitchen", R(7.35f, 3.05f, 7.95f, 5.95f), Side::Front, { -1.0f, 0.0f }));
    const Result r = check(f.plan, t);
    savePicture("flat-furnished", r, f.plan, t);
    for (const TargetResult& tr : r.targets) {
        EXPECT_TRUE(tr.reached) << tr.id << " blocked by " << tr.blockedBy;
        if (tr.reached) {
            EXPECT_FALSE(tr.path.empty());
            EXPECT_LT(glm::length(tr.path.front() - glm::vec2(1.0f, -0.6f)), 0.6f); // every walk starts at the door
        }
    }
}

TEST(WalkReach, AWardrobeInTheDoorwayIsNamedAsWhatBlocksTheBedroom) {
    Flat f;
    f.put("bed", R(6.0f, 0.05f, 7.6f, 2.05f));
    f.put("wardrobe", R(5.8f, 2.35f, 7.1f, 2.95f)); // right behind the bedroom door
    auto t = f.rooms();
    t.push_back(useSpot("bed", "bed", R(6.0f, 0.05f, 7.6f, 2.05f), Side::Long));
    const Result r = check(f.plan, t);
    savePicture("flat-wardrobe-in-door", r, f.plan, t);
    EXPECT_EQ(r.unreached, 2); // the bedroom and its bed
    EXPECT_FALSE(r.targets[2].reached);
    EXPECT_EQ(r.targets[2].blockedBy, "wardrobe");
    EXPECT_EQ(r.targets[4].blockedBy, "wardrobe");
    EXPECT_TRUE(r.targets[3].reached); // the living room in front of it is fine
}

TEST(WalkReach, ANightTableTooFarOutBlocksTheBedsOnlyFreeSide) {
    Flat f;
    f.put("bed", R(5.05f, 0.05f, 6.65f, 2.05f)); // against the west wall of the bedroom: one long side free
    f.put("nightstand", R(6.65f, 0.05f, 7.95f, 2.4f)); // a big one filling the strip along that side
    auto t = f.rooms();
    t.push_back(useSpot("bed", "bed", R(5.05f, 0.05f, 6.65f, 2.05f), Side::Long));
    const Result r = check(f.plan, t);
    EXPECT_TRUE(r.targets[2].reached); // the bedroom can be entered
    EXPECT_FALSE(r.targets[4].reached); // but the bed can't be got into
    EXPECT_EQ(r.targets[4].blockedBy, "nightstand");
}

TEST(WalkReach, AGapNarrowerThanTheWalkerIsNoWayThrough) {
    Plan p;
    p.bounds = R(0, 0, 6, 3);
    p.entrances = { { 0.5f, 1.5f } };
    p.solids = { { "wall-a", R(2.95f, 0.0f, 3.05f, 1.25f) }, { "wall-b", R(2.95f, 1.75f, 3.05f, 3.0f) } }; // a 0.5 m gap
    const std::vector<Target> t{ roomTarget("far", R(3.5f, 0.3f, 5.7f, 2.7f)) };
    EXPECT_FALSE(check(p, t).targets[0].reached); // 0.6 m shoulders don't fit
    p.radius = 0.2f;                               // a child does
    EXPECT_TRUE(check(p, t).targets[0].reached);
}

TEST(WalkReach, UseSpotsSitOnTheSideAPieceIsUsedFrom) {
    const Rect bed = R(0, 0, 1.6f, 2.0f);
    const Target lie = useSpot("b", "bed", bed, Side::Long);
    EXPECT_LT(lie.area.min.x, 0.0f); // the long sides are along z: grown across x
    EXPECT_GT(lie.area.max.x, 1.6f);
    EXPECT_FLOAT_EQ(lie.area.min.y, 0.0f);
    const Target sink = useSpot("s", "sink", R(0, 0, 0.8f, 0.5f), Side::Front, { 0.0f, 1.0f }, 0.6f);
    EXPECT_FLOAT_EQ(sink.area.min.y, 0.5f);
    EXPECT_FLOAT_EQ(sink.area.max.y, 1.1f);
    const Target west = useSpot("w", "wardrobe", R(0, 0, 0.6f, 1.2f), Side::Front, { -1.0f, 0.0f }, 0.6f);
    EXPECT_FLOAT_EQ(west.area.max.x, 0.0f);
    EXPECT_FLOAT_EQ(west.area.min.x, -0.6f);
}

// A room of many squares is one target in a group per square: walked into when any of them is, counted once when none is.
TEST(WalkReach, ATargetGroupIsReachedWhenAnyOfItIs) {
    namespace wr = khy::walkreach;
    wr::Plan plan;
    plan.bounds = { { 0.0f, 0.0f }, { 4.0f, 2.0f } };
    plan.entrances = { { 0.5f, 1.0f } };
    plan.solids.push_back({ "wall", { { 1.9f, 0.0f }, { 2.1f, 2.0f } }, true }); // closes the right half off
    std::vector<wr::Target> t{ wr::roomTarget("a1", { { 0.2f, 0.2f }, { 1.6f, 1.8f } }), wr::roomTarget("a2", { { 2.4f, 0.2f }, { 3.8f, 1.8f } }),
                               wr::roomTarget("b1", { { 2.4f, 0.2f }, { 3.0f, 1.8f } }), wr::roomTarget("b2", { { 3.2f, 0.2f }, { 3.8f, 1.8f } }) };
    t[0].group = t[1].group = "room a";
    t[2].group = t[3].group = "room b";
    const wr::Result r = wr::check(plan, t);
    EXPECT_TRUE(r.targets[0].covered);
    EXPECT_FALSE(r.targets[1].reached);
    EXPECT_TRUE(r.targets[1].covered);
    EXPECT_FALSE(r.targets[2].covered);
    EXPECT_FALSE(r.targets[3].covered);
    EXPECT_EQ(r.unreached, 1); // room b, once
}
