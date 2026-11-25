// Trigger areas (kke/Zones.h): the shapes, enter / stay / leave, a thing too fast to be seen inside, a thing that
// goes away, a zone that moves or goes, the kind filter, and the cost of a thousand zones.
#include "TimingBudget.h"
#include "kke/Zones.h"

#include <cstdio>
#include <gtest/gtest.h>

#include <chrono>
#include <cmath>
#include <vector>

namespace {

kke::ZoneDesc box(glm::vec3 pos, glm::vec3 size) {
    kke::ZoneDesc z;
    z.shape = kke::ZoneDesc::Shape::Box;
    z.position = pos;
    z.size = size;
    return z;
}

std::vector<kke::ZoneSubject> at(glm::vec3 p, const char* kind = "player", uint32_t id = 1) {
    return { kke::ZoneSubject{ kind, id, p } };
}

int count(const std::vector<kke::ZoneEvent>& ev, kke::ZoneEvent::Type t) {
    int n = 0;
    for (const auto& e : ev) n += e.type == t;
    return n;
}

} // namespace

TEST(Zones, TheThreeShapesKnowWhatIsInside) {
    kke::ZoneDesc b = box({ 0, 1, 0 }, { 2, 2, 4 });
    EXPECT_TRUE(kke::zoneContains(b, { 0.9f, 1.9f, 1.9f }));
    EXPECT_FALSE(kke::zoneContains(b, { 1.1f, 1.0f, 0.0f }));
    b.yaw = 1.5707963f; // turned a quarter: the long side now runs along x
    EXPECT_TRUE(kke::zoneContains(b, { 1.9f, 1.0f, 0.0f }));
    EXPECT_FALSE(kke::zoneContains(b, { 0.0f, 1.0f, 1.9f }));
    kke::ZoneDesc s;
    s.shape = kke::ZoneDesc::Shape::Sphere;
    s.position = { 5, 0, 0 };
    s.radius = 2.0f;
    EXPECT_TRUE(kke::zoneContains(s, { 6.9f, 0, 0 }));
    EXPECT_FALSE(kke::zoneContains(s, { 7.1f, 0, 0 }));
    kke::ZoneDesc c;
    c.shape = kke::ZoneDesc::Shape::Capsule;
    c.position = { 0, 1, 0 };
    c.radius = 0.5f;
    c.height = 3.0f; // from y = -0.5 to 2.5
    EXPECT_TRUE(kke::zoneContains(c, { 0.3f, 2.3f, 0 }));
    EXPECT_FALSE(kke::zoneContains(c, { 0.6f, 1.0f, 0 }));
    EXPECT_FALSE(kke::zoneContains(c, { 0, 2.6f, 0 }));
}

TEST(Zones, ASweptStepTouchesWhatItPassesThrough) {
    const kke::ZoneDesc b = box({ 0, 0, 0 }, { 1, 1, 1 });
    EXPECT_TRUE(kke::zoneSweeps(b, { -5, 0, 0 }, { 5, 0, 0 }));
    EXPECT_FALSE(kke::zoneSweeps(b, { -5, 2, 0 }, { 5, 2, 0 }));
    EXPECT_FALSE(kke::zoneSweeps(b, { -5, 0, 0 }, { -2, 0, 0 }));
    kke::ZoneDesc s;
    s.shape = kke::ZoneDesc::Shape::Sphere;
    s.radius = 1.0f;
    EXPECT_TRUE(kke::zoneSweeps(s, { -5, 0.5f, 0 }, { 5, 0.5f, 0 }));
    EXPECT_FALSE(kke::zoneSweeps(s, { -5, 1.5f, 0 }, { 5, 1.5f, 0 }));
    kke::ZoneDesc c;
    c.shape = kke::ZoneDesc::Shape::Capsule;
    c.radius = 0.5f;
    c.height = 4.0f;
    EXPECT_TRUE(kke::zoneSweeps(c, { -5, 1.0f, 0.3f }, { 5, 1.0f, 0.3f }));
    EXPECT_FALSE(kke::zoneSweeps(c, { -5, 3.0f, 0 }, { 5, 3.0f, 0 })); // over the top
}

TEST(Zones, EnterThenStayThenLeave) {
    kke::ZoneSet set;
    const int z = set.add(box({ 0, 0, 0 }, { 2, 2, 2 }));
    EXPECT_NE(z, 0);
    EXPECT_TRUE(set.update(at({ 5, 0, 0 })).empty());
    auto ev = set.update(at({ 0.5f, 0, 0 }));
    ASSERT_EQ(ev.size(), 1u);
    EXPECT_EQ(ev[0].type, kke::ZoneEvent::Type::Enter);
    EXPECT_EQ(ev[0].zone, z);
    EXPECT_EQ(ev[0].kind, "player");
    EXPECT_TRUE(set.isInside(z, "player", 1));
    EXPECT_EQ(set.insideCount(z), 1u);
    ev = set.update(at({ 0.4f, 0, 0 }));
    ASSERT_EQ(ev.size(), 1u);
    EXPECT_EQ(ev[0].type, kke::ZoneEvent::Type::Stay);
    ev = set.update(at({ 3, 0, 0 }));
    ASSERT_EQ(ev.size(), 1u);
    EXPECT_EQ(ev[0].type, kke::ZoneEvent::Type::Leave);
    EXPECT_FALSE(set.isInside(z, "player", 1));
    EXPECT_EQ(set.insideCount(z), 0u);
}

TEST(Zones, AFastMoverThatSkipsOverTheZoneStillEntersAndLeaves) {
    kke::ZoneSet set;
    set.add(box({ 0, 0, 0 }, { 1, 1, 1 }));
    set.update(at({ -50, 0, 0 }, "body", 7));
    const auto ev = set.update(at({ 50, 0, 0 }, "body", 7)); // 100 m in one step
    EXPECT_EQ(count(ev, kke::ZoneEvent::Type::Enter), 1);
    EXPECT_EQ(count(ev, kke::ZoneEvent::Type::Leave), 1);
    EXPECT_EQ(set.insideKeys().size(), 0u);
    // Missing it by a metre is no event.
    set.update(at({ -50, 3, 0 }, "body", 7));
    EXPECT_TRUE(set.update(at({ 50, 3, 0 }, "body", 7)).empty());
}

TEST(Zones, AThingThatGoesAwayLeaves) {
    kke::ZoneSet set;
    const int z = set.add(box({ 0, 0, 0 }, { 2, 2, 2 }));
    set.update(at({ 0, 0, 0 }, "body", 3));
    ASSERT_EQ(set.insideCount(z), 1u);
    ASSERT_EQ(set.insideKeys().size(), 1u);
    const auto ev = set.update({}); // removed from the world
    ASSERT_EQ(ev.size(), 1u);
    EXPECT_EQ(ev[0].type, kke::ZoneEvent::Type::Leave);
    EXPECT_EQ(ev[0].id, 3u);
    EXPECT_EQ(set.insideCount(z), 0u);
}

TEST(Zones, ARemovedZoneForgetsWhatWasInsideAndAMovedOneLetsItOut) {
    kke::ZoneSet set;
    const int a = set.add(box({ 0, 0, 0 }, { 2, 2, 2 }));
    const int b = set.add(box({ 10, 0, 0 }, { 2, 2, 2 }));
    set.update(at({ 0, 0, 0 }));
    EXPECT_TRUE(set.remove(a));
    EXPECT_FALSE(set.remove(a));
    EXPECT_EQ(set.insideCount(a), 0u);
    EXPECT_TRUE(set.update(at({ 0, 0, 0 })).empty()) << "no Leave for a zone that is gone";
    set.update(at({ 10, 0, 0 }));
    ASSERT_TRUE(set.isInside(b, "player", 1));
    kke::ZoneDesc moved = *set.get(b);
    moved.position = { 20, 0, 0 };
    EXPECT_TRUE(set.set(b, moved));
    const auto ev = set.update(at({ 10, 0, 0 }));
    ASSERT_EQ(ev.size(), 1u);
    EXPECT_EQ(ev[0].type, kke::ZoneEvent::Type::Leave);
}

TEST(Zones, TheKindFilterLetsOnlyThoseThrough) {
    kke::ZoneSet set;
    kke::ZoneDesc d = box({ 0, 0, 0 }, { 2, 2, 2 });
    d.who = "player agent";
    const int z = set.add(d);
    EXPECT_TRUE(set.update(at({ 0, 0, 0 }, "body", 1)).empty());
    EXPECT_EQ(set.update(at({ 0, 0, 0 }, "agent", 2)).size(), 1u);
    EXPECT_EQ(set.insideCount(z), 1u);
    EXPECT_EQ(set.find(""), z) << "an unnamed zone is found by the empty name";
    EXPECT_EQ(set.find("nope"), 0);
}

TEST(Zones, ThereIsALimit) {
    kke::ZoneSet set;
    for (int i = 0; i < kke::ZoneSet::kMaxZones; ++i) ASSERT_NE(set.add(box({ float(i), 0, 0 }, { 1, 1, 1 })), 0);
    EXPECT_EQ(set.add(box({ 0, 0, 0 }, { 1, 1, 1 })), 0);
}

// 1,000 zones and 200 moving things: the cost of one update against a frame of 16.7 ms.
TEST(Zones, ThousandZonesCostLittle) {
    kke::ZoneSet set;
    for (int i = 0; i < 1000; ++i) set.add(box({ float(i % 40) * 5.0f, 0.0f, float(i / 40) * 5.0f }, { 2, 2, 2 }));
    std::vector<kke::ZoneSubject> subjects;
    subjects.reserve(200);
    for (int i = 0; i < 200; ++i) subjects.push_back({ "body", uint32_t(i), { float(i) * 1.0f, 0.5f, float(i % 20) * 3.0f } });
    set.update(subjects);
    const auto t0 = std::chrono::steady_clock::now();
    constexpr int kFrames = 60;
    for (int f = 0; f < kFrames; ++f) {
        for (auto& s : subjects) s.position.x += 0.1f;
        set.update(subjects);
    }
    const double ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count() / kFrames;
    std::printf("[ zones ] 1000 zones, 200 things: %.3f ms per update\n", ms);
    EXPECT_LT(ms, kke_test::timingLimitMs(4.0)) << "1.3 ms on a quiet machine; the margin is for a loaded one";
}

TEST(ZoneEdits, SavedAndLoadedAndAppliedByName) {
    kke::ZoneEdits e;
    kke::ZoneDesc a = box({ 1, 2, 3 }, { 4, 5, 6 });
    a.name = "gate";
    a.who = "player";
    e.added.push_back(a);
    kke::ZoneDesc c;
    c.name = "door";
    c.shape = kke::ZoneDesc::Shape::Capsule;
    c.position = { 9, 0, 0 };
    c.radius = 1.5f;
    c.height = 3.0f;
    e.changed["door"] = c;
    kke::ZoneEdits back;
    std::string why;
    ASSERT_TRUE(back.fromJson(e.toJson(), &why)) << why;
    ASSERT_EQ(back.added.size(), 1u);
    EXPECT_EQ(back.added[0].name, "gate");
    EXPECT_EQ(back.added[0].who, "player");
    EXPECT_FLOAT_EQ(back.added[0].size.z, 6.0f);
    kke::ZoneDesc script;
    script.name = "door";
    script.who = "body";
    ASSERT_TRUE(back.apply(script));
    EXPECT_EQ(script.shape, kke::ZoneDesc::Shape::Capsule);
    EXPECT_FLOAT_EQ(script.radius, 1.5f);
    EXPECT_EQ(script.who, "body") << "the script's own filter stays";
    kke::ZoneDesc other;
    other.name = "other";
    EXPECT_FALSE(back.apply(other));
    EXPECT_FALSE(back.fromJson("[1]"));
}
