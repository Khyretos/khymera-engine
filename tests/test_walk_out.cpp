// The walk out of a lobby as a timeline (khy/WalkOut.h).
#include "khy/WalkOut.h"

#include <gtest/gtest.h>

#include <map>
#include <string>

using namespace khy;

namespace {

struct Sink : TimelineSink {
    std::map<std::string, glm::vec4> values;
    std::vector<std::string> events;
    void value(const std::string& target, const std::string& property, ValueKind, const glm::vec4& v) override { values[target + "." + property] = v; }
    void event(const TimelineEvent& e) override { events.push_back(e.name + ":" + e.data); }
};

WalkOutSpec twoBuddies() {
    WalkOutSpec s;
    s.actors = { { "p1", glm::vec3(0, 0, 0), 0.0f }, { "p2", glm::vec3(1, 0, 0), 0.0f } };
    s.door = glm::vec3(0, 0, 4);
    s.out = glm::vec3(0, 0, 1);
    s.stretch = "Stretch";
    s.walk = "Walk_Loop";
    s.stretchSeconds = 1.0f;
    s.speed = 2.0f;
    s.stagger = 0.5f;
    s.beyond = 2.0f;
    s.line = "Yeah, let's go!";
    return s;
}

} // namespace

TEST(WalkOut, ActorsStretchThenWalkThroughTheDoorAndOut) {
    const Timeline tl = walkOutTimeline(twoBuddies());
    // p1: stretch 0-1, walk 4 m to the door (2 s) and 2 m out (1 s): ends at 4; p2 starts 0.5 later, 4.12 m to the door
    Sink at0;
    tl.evaluate(0.5f, at0);
    EXPECT_NEAR(at0.values["p1.position"].z, 0.0f, 1e-4f); // still stretching where it sat
    Sink mid;
    tl.evaluate(3.0f, mid);
    EXPECT_NEAR(mid.values["p1.position"].z, 4.0f, 1e-3f); // at the door
    Sink end;
    tl.evaluate(tl.duration(), end);
    EXPECT_NEAR(end.values["p1.position"].z, 6.0f, 1e-3f); // out beyond it
    EXPECT_NEAR(end.values["p2.position"].x, 0.0f, 1e-3f); // p2 came over to the doorway and out
    EXPECT_GT(tl.duration(), 4.0f);
    EXPECT_EQ(tl.clips().size(), 4u); // stretch + walk each
}

TEST(WalkOut, LineLightAndOutEvents) {
    const Timeline tl = walkOutTimeline(twoBuddies());
    ASSERT_EQ(tl.events().size(), 3u);
    EXPECT_EQ(tl.events()[0].name, "line");
    EXPECT_EQ(tl.events()[0].data, "Yeah, let's go!");
    EXPECT_NEAR(tl.events()[0].time, 1.0f, 1e-4f);  // after p1's stretch
    EXPECT_EQ(tl.events()[1].name, "light");
    EXPECT_NEAR(tl.events()[1].time, 2.7f, 1e-3f);  // 0.3 s before p1 reaches the door at 3
    EXPECT_EQ(tl.events()[2].name, "out");
}

TEST(WalkOut, FacesEachLegTheShortWay) {
    WalkOutSpec s = twoBuddies();
    s.actors = { { "p1", glm::vec3(0, 0, 0), 170.0f } };
    s.door = glm::vec3(0, 0, -4); // straight back: -180, reached from 170 by +10, not -350
    s.out = glm::vec3(0, 0, -1);
    const Timeline tl = walkOutTimeline(s);
    Sink end;
    tl.evaluate(tl.duration(), end);
    EXPECT_NEAR(end.values["p1.yaw"].x, 180.0f, 1e-3f);
}

TEST(WalkOut, NoActorsNoTimeline) {
    EXPECT_TRUE(walkOutTimeline(WalkOutSpec{}).tracks().empty());
}

TEST(WalkOut, HeightsTakesTheWayDownALadder) {
    WalkOutSpec s = twoBuddies();
    s.actors.resize(1);
    s.via = { glm::vec3(0, 0, 2) };
    s.door = glm::vec3(0, -4, 4); // the ladder's foot, 4 m down
    const Timeline flat = walkOutTimeline(s);
    Sink endFlat;
    flat.evaluate(flat.duration(), endFlat);
    EXPECT_NEAR(endFlat.values["p1.position"].y, 0.0f, 1e-4f); // off: stays at its own height
    s.heights = true;
    const Timeline down = walkOutTimeline(s);
    Sink endDown;
    down.evaluate(down.duration(), endDown);
    EXPECT_NEAR(endDown.values["p1.position"].y, -4.0f, 1e-4f);
    EXPECT_NEAR(endDown.values["p1.position"].z, 6.0f, 1e-4f); // 2 m out past the foot
}
