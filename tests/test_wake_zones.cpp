// Wake-up zones' bookkeeping (khy/WakeZones.h, row 29c step 1): what a hit wakes, the awake-tet budget, early bakes
// and coarse cages when it is full, and when an awake thing has settled.
#include "khy/WakeZones.h"

#include <gtest/gtest.h>

#include <algorithm>

using namespace khy;

namespace {
const glm::vec3 kEye(0.0f, 1.7f, 10.0f);
} // namespace

TEST(WakeZones, AHitWakesTheThingItIsInAndOnlyThat) {
    WakeZones z;
    const uint32_t beam = z.add({ -2.0f, 0.0f, -0.1f }, { 2.0f, 0.3f, 0.1f }, 1800);
    const uint32_t door = z.add({ 4.0f, 0.0f, 0.0f }, { 5.0f, 1.2f, 0.05f }, 900);
    const WakeZones::Decision miss = z.hit({ 0.0f, 3.0f, 0.0f }, kEye);
    EXPECT_EQ(miss.sleeper, 0u);
    EXPECT_FALSE(miss.woke);
    const WakeZones::Decision d = z.hit({ 4.5f, 0.6f, 0.07f }, kEye); // 2 cm off the door's face: within the margin
    EXPECT_EQ(d.sleeper, door);
    EXPECT_TRUE(d.woke);
    EXPECT_FALSE(d.coarse);
    EXPECT_EQ(z.state(door), WakeZones::State::Awake);
    EXPECT_EQ(z.state(beam), WakeZones::State::Static);
    EXPECT_EQ(z.awakeTets(), 900u);
}

TEST(WakeZones, OverlappingBoxesWakeTheSmallest) {
    WakeZones z;
    z.add({ -3.0f, 0.0f, -3.0f }, { 3.0f, 3.0f, 3.0f }, 5000); // a shed
    const uint32_t shelf = z.add({ -0.5f, 0.5f, -0.2f }, { 0.5f, 1.5f, 0.2f }, 400);
    EXPECT_EQ(z.hit({ 0.0f, 1.0f, 0.0f }, kEye).sleeper, shelf);
}

TEST(WakeZones, SettlesOnceStillForLongEnoughThenItsTetsAreFree) {
    WakeZoneOptions o;
    o.settleSpeed = 0.05f;
    o.settleSeconds = 0.5f;
    o.maxAwakeSeconds = 5.0f;
    WakeZones z(o);
    const uint32_t beam = z.add({ 0.0f, 0.0f, 0.0f }, { 4.0f, 0.3f, 0.2f }, 1800);
    ASSERT_TRUE(z.wake(beam, kEye).woke);
    // Not told how it moves: it cannot settle (a solver that never reports keeps it awake until the cap).
    EXPECT_TRUE(z.update(0.4f).empty());
    z.moving(beam, 2.0f); // ringing
    EXPECT_TRUE(z.update(0.4f).empty());
    z.moving(beam, 0.01f);
    EXPECT_TRUE(z.update(0.3f).empty()); // still for 0.3 s
    const std::vector<WakeZones::Settled> s = z.update(0.3f); // 0.6 s
    ASSERT_EQ(s.size(), 1u);
    EXPECT_EQ(s[0].sleeper, beam);
    EXPECT_TRUE(s[0].bake);
    EXPECT_EQ(z.state(beam), WakeZones::State::Static);
    EXPECT_EQ(z.awakeTets(), 0u);
    EXPECT_EQ(z.stats().settledBakes, 1u);
}

TEST(WakeZones, AThingThatNeverStopsShakingSettlesAtTheCap) {
    WakeZoneOptions o;
    o.maxAwakeSeconds = 2.0f;
    WakeZones z(o);
    const uint32_t door = z.add({ 0.0f, 0.0f, 0.0f }, { 1.0f, 1.2f, 0.05f }, 900);
    z.wake(door, kEye);
    z.moving(door, 1.0f);
    EXPECT_TRUE(z.update(1.9f).empty());
    EXPECT_EQ(z.update(0.2f).size(), 1u);
}

TEST(WakeZones, WithoutBakingSettledThingsRestAndKeepTheirTets) {
    WakeZoneOptions o;
    o.bake = false;
    WakeZones z(o);
    const uint32_t door = z.add({ 0.0f, 0.0f, 0.0f }, { 1.0f, 1.2f, 0.05f }, 900);
    z.wake(door, kEye);
    z.moving(door, 0.0f);
    const std::vector<WakeZones::Settled> s = z.update(1.0f);
    ASSERT_EQ(s.size(), 1u);
    EXPECT_FALSE(s[0].bake);
    EXPECT_EQ(z.state(door), WakeZones::State::Resting);
    EXPECT_EQ(z.awakeTets(), 900u);
    EXPECT_EQ(z.awakeCount(), 0u);
    // Hit again: awake again, nothing new counted.
    const WakeZones::Decision d = z.wake(door, kEye);
    EXPECT_TRUE(d.woke);
    EXPECT_TRUE(d.again);
    EXPECT_EQ(z.awakeTets(), 900u);
    EXPECT_EQ(z.stats().wakes, 1u);
}

TEST(WakeZones, AHitWhileAwakeStartsItsSettleClockOver) {
    WakeZoneOptions o;
    o.maxAwakeSeconds = 2.0f;
    WakeZones z(o);
    const uint32_t wall = z.add({ 0.0f, 0.0f, 0.0f }, { 2.0f, 2.0f, 0.24f }, 3000);
    z.wake(wall, kEye);
    z.moving(wall, 1.0f);
    EXPECT_TRUE(z.update(1.5f).empty());
    EXPECT_TRUE(z.wake(wall, kEye).again);
    z.moving(wall, 1.0f);
    EXPECT_TRUE(z.update(1.5f).empty()); // 3 s since the first wake, 1.5 s since the second
    EXPECT_EQ(z.awakeTets(), 3000u);
}

TEST(WakeZones, AFullBudgetBakesWhatMattersLessToMakeRoom) {
    WakeZoneOptions o;
    o.tetBudget = 5000;
    WakeZones z(o);
    // Two far fences awake (small on screen), then a car door right in front of the camera.
    const uint32_t fenceA = z.add({ 0.0f, 0.0f, -60.0f }, { 2.0f, 1.0f, -59.9f }, 2000);
    const uint32_t fenceB = z.add({ -2.0f, 0.0f, -60.0f }, { 0.0f, 1.0f, -59.9f }, 2000); // as far as fence A: equals
    const uint32_t door = z.add({ 0.0f, 0.5f, 7.0f }, { 1.0f, 1.7f, 7.05f }, 2500);
    ASSERT_TRUE(z.wake(fenceA, kEye).woke);
    ASSERT_TRUE(z.wake(fenceB, kEye).woke);
    EXPECT_EQ(z.awakeTets(), 4000u);
    const WakeZones::Decision d = z.wake(door, kEye);
    EXPECT_TRUE(d.woke);
    EXPECT_FALSE(d.coarse);
    // Only as many as needed (one fence frees enough), and the older of the two equals.
    ASSERT_EQ(d.bakeNow.size(), 1u);
    EXPECT_EQ(d.bakeNow[0], fenceA);
    EXPECT_EQ(z.state(fenceA), WakeZones::State::Static);
    EXPECT_EQ(z.state(fenceB), WakeZones::State::Awake);
    EXPECT_EQ(z.awakeTets(), 4500u);
    EXPECT_EQ(z.stats().forcedBakes, 1u);
}

TEST(WakeZones, AFullBudgetOfMoreImportantThingsGivesTheCoarseCageOrRefuses) {
    WakeZoneOptions o;
    o.tetBudget = 5000;
    WakeZones z(o);
    const uint32_t car = z.add({ -2.0f, 0.0f, 5.0f }, { 2.0f, 1.4f, 7.0f }, 4000, 0, 3.0f); // close, and it matters
    const uint32_t beam = z.add({ 0.0f, 0.0f, -40.0f }, { 4.0f, 0.3f, -39.8f }, 1800, 600);
    const uint32_t wall = z.add({ 6.0f, 0.0f, -40.0f }, { 8.0f, 2.0f, -39.8f }, 3000);
    ASSERT_TRUE(z.wake(car, kEye).woke);
    const WakeZones::Decision b = z.wake(beam, kEye); // 1800 doesn't fit beside 4000, its 600 cage does
    EXPECT_TRUE(b.woke);
    EXPECT_TRUE(b.coarse);
    EXPECT_TRUE(b.bakeNow.empty()); // the car matters more: it never bakes for the beam
    EXPECT_TRUE(z.coarse(beam));
    EXPECT_EQ(z.awakeTets(), 4600u);
    const WakeZones::Decision w = z.wake(wall, kEye); // no coarse cage, no room: the caller's rigid breakables take it
    EXPECT_FALSE(w.woke);
    EXPECT_TRUE(w.refused);
    EXPECT_EQ(z.state(wall), WakeZones::State::Static);
    EXPECT_EQ(z.state(car), WakeZones::State::Awake);
    EXPECT_EQ(z.stats().refused, 1u);
    EXPECT_EQ(z.stats().coarseWakes, 1u);
}

TEST(WakeZones, SomethingBiggerThanTheWholeBudgetIsRefusedWithoutBakingAnything) {
    WakeZoneOptions o;
    o.tetBudget = 1000;
    WakeZones z(o);
    const uint32_t small = z.add({ 0.0f, 0.0f, -50.0f }, { 1.0f, 1.0f, -49.9f }, 500);
    const uint32_t huge = z.add({ -5.0f, 0.0f, 0.0f }, { 5.0f, 5.0f, 1.0f }, 5000);
    z.wake(small, kEye);
    const WakeZones::Decision d = z.wake(huge, kEye);
    EXPECT_TRUE(d.refused);
    EXPECT_TRUE(d.bakeNow.empty());
    EXPECT_EQ(z.state(small), WakeZones::State::Awake);
}

TEST(WakeZones, RemovingOrBakingFreesItsTets) {
    WakeZones z;
    const uint32_t a = z.add({ 0.0f, 0.0f, 0.0f }, { 1.0f, 1.0f, 1.0f }, 700);
    const uint32_t b = z.add({ 2.0f, 0.0f, 0.0f }, { 3.0f, 1.0f, 1.0f }, 300);
    z.wake(a, kEye);
    z.wake(b, kEye);
    EXPECT_EQ(z.awakeTets(), 1000u);
    z.baked(a);
    EXPECT_EQ(z.awakeTets(), 300u);
    z.remove(b);
    EXPECT_EQ(z.awakeTets(), 0u);
    EXPECT_EQ(z.size(), 1u);
    EXPECT_EQ(z.state(b), WakeZones::State::Static);
    // A moved box: hits are found where it is now.
    z.setBox(a, { 10.0f, 0.0f, 0.0f }, { 11.0f, 1.0f, 1.0f });
    EXPECT_EQ(z.hit({ 0.5f, 0.5f, 0.5f }, kEye).sleeper, 0u);
    EXPECT_EQ(z.hit({ 10.5f, 0.5f, 0.5f }, kEye).sleeper, a);
}
