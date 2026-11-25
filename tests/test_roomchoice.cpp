// Rooms that choose on first entry (kke/RoomChoice.h, task 216): only finishable choices, from how the
// player plays, the same answer every time, the same seed the same dungeon.
#include "kke/RoomChoice.h"

#include <gtest/gtest.h>
#include <nlohmann/json.hpp>

using namespace kke::dep;

namespace {

// start -> room1 (slot) -> door (locked, needs key) -> boss; the key is in room2 (a second slot).
Graph dungeon() {
    Graph g;
    std::string error;
    const char* text = R"({"name":"Crypt","goal":"boss","nodes":[
        {"id":"start","kind":"start"},
        {"id":"room1","kind":"task","room":"r1","needs":["start"]},
        {"id":"key","kind":"key","needs":["room1"]},
        {"id":"door","kind":"lock","needs":["key"]},
        {"id":"room2","kind":"task","room":"r2","needs":["start"],"optional":true},
        {"id":"boss","kind":"goal","needs":["door"]}]})";
    EXPECT_TRUE(fromJson(nlohmann::json::parse(text), g, &error)) << error;
    return g;
}

Option fight() { return {"guards", NodeKind::Slay, 3, {"fight"}, "", 1.0f, {}}; }
Option puzzle() { return {"torches", NodeKind::Puzzle, 0, {"puzzle"}, "", 1.0f, {}}; }
Option heart() { return {"heart", NodeKind::Item, 0, {"explore"}, "heal", 0.2f, {}}; }

} // namespace

TEST(RoomChoice, ThePlayerWhoFoughtALotGetsAPuzzle) {
    RoomResolver r(dungeon());
    ASSERT_TRUE(r.baselineOk());
    ASSERT_TRUE(r.addSlot("room1", "obstacle", {fight(), puzzle()}));
    PlayerStyle style;
    for (int i = 0; i < 4; ++i) style.finishRoom({"fight"});
    const Choice c = r.enter("r1", style);
    EXPECT_EQ(c.option, "torches");
    EXPECT_TRUE(c.fresh);
    EXPECT_EQ(r.graph().node(r.graph().find("room1")).kind, NodeKind::Puzzle);
}

TEST(RoomChoice, ThePlayerWhoNeverFoughtGetsAFight) {
    RoomResolver r(dungeon());
    r.addSlot("room1", "obstacle", {fight(), puzzle()});
    PlayerStyle style;
    for (int i = 0; i < 4; ++i) style.finishRoom({"puzzle"});
    EXPECT_EQ(r.enter("room1", style).option, "guards");
}

TEST(RoomChoice, AHurtPlayerIsOfferedAHeartInsteadOfAFight) {
    RoomResolver r(dungeon());
    r.addSlot("room2", "reward", {fight(), heart()});
    PlayerStyle style;
    style.setHealth(0.2f);
    EXPECT_EQ(r.enter("room2", style).option, "heart");
}

TEST(RoomChoice, AnOptionThatBreaksTheGameIsRejectedWithItsReason) {
    RoomResolver r(dungeon());
    // A choice that needs the key to enter the room that gives the key: a cycle.
    Option bad{"locked-in", NodeKind::Task, 0, {"puzzle"}, "", 0.0f, {"key"}};
    r.addSlot("room1", "obstacle", {bad, fight()});
    PlayerStyle style;
    const Choice c = r.enter("room1", style);
    EXPECT_EQ(c.option, "guards");
    ASSERT_EQ(c.rejected.size(), 1u);
    EXPECT_EQ(c.rejected[0].first, "locked-in");
    EXPECT_FALSE(c.rejected[0].second.empty());
    EXPECT_TRUE(check(r.graph()).ok);
}

TEST(RoomChoice, WhenNothingFitsTheSlotStaysEmptyAndTheGameFinishable) {
    RoomResolver r(dungeon());
    Option bad{"locked-in", NodeKind::Task, 0, {}, "", 0.0f, {"key"}};
    r.addSlot("room1", "obstacle", {bad});
    const Choice c = r.enter("room1", PlayerStyle());
    EXPECT_EQ(c.option, "empty");
    EXPECT_FALSE(c.changed);
    EXPECT_TRUE(check(r.graph()).ok);
    EXPECT_EQ(r.open(), 0u);
}

TEST(RoomChoice, TheSecondEntryKeepsTheFirstAnswer) {
    RoomResolver r(dungeon());
    r.addSlot("room1", "obstacle", {fight(), puzzle()});
    PlayerStyle style;
    const Choice first = r.enter("room1", style);
    for (int i = 0; i < 5; ++i) style.finishRoom({first.option == "guards" ? "puzzle" : "fight"});
    const Choice second = r.enter("room1", style);
    EXPECT_EQ(second.option, first.option);
    EXPECT_FALSE(second.fresh);
}

TEST(RoomChoice, TheSameSeedAndPlayGiveTheSameChoice) {
    auto pick = [](uint64_t seed) {
        RoomResolver r(dungeon(), seed);
        r.addSlot("room1", "obstacle", {fight(), puzzle()});
        return r.enter("room1", PlayerStyle()).option; // equal scores: the hash decides
    };
    EXPECT_EQ(pick(7), pick(7));
    bool differs = false;
    for (uint64_t s = 1; s < 40; ++s) differs = differs || pick(s) != pick(7);
    EXPECT_TRUE(differs); // the seed does matter
}

TEST(RoomChoice, ARoomWithoutASlotAnswersNothingAndTheLogListsEverySlot) {
    RoomResolver r(dungeon());
    r.addSlot("room1", "obstacle", {fight()});
    r.addSlot("room2", "reward", {heart()});
    EXPECT_TRUE(r.enter("nowhere", PlayerStyle()).slot.empty());
    r.enter("r1", PlayerStyle());
    const auto log = r.toJson();
    ASSERT_EQ(log.size(), 2u);
    EXPECT_FALSE(log[0]["open"].get<bool>());
    EXPECT_TRUE(log[1]["open"].get<bool>());
    EXPECT_EQ(r.open(), 1u);
}

TEST(RoomChoice, ABrokenGraphIsNeverTouched) {
    Graph g = dungeon();
    ASSERT_TRUE(g.addEdge("boss", "room1", EdgeKind::Needs)); // a cycle: room1 needs the boss, the boss needs room1 first
    RoomResolver r(g);
    r.addSlot("room1", "obstacle", {fight()});
    EXPECT_FALSE(r.baselineOk());
    EXPECT_EQ(r.enter("room1", PlayerStyle()).option, "empty");
}
