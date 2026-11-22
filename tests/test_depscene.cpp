#include "kke/DepScene.h"

#include <gtest/gtest.h>
#include <nlohmann/json.hpp>

using namespace kke;
using namespace kke::dep;

namespace {

Wire wire(const char* from, const char* output, const char* to, const char* input) {
    Wire w;
    w.from = from;
    w.output = output;
    w.to = to;
    w.input = input;
    return w;
}

// A key opens a door, the door's room has a button, the button ends the level.
SceneFacts goodLevel() {
    SceneFacts f;
    f.name = "Good";
    f.things = { { "red key", { "key" }, "hall" }, { "iron door", { "lock" }, "hall" }, { "switch", { "button" }, "vault" },
                 { "crate", { "pickup" }, "hall" }, { "bench", {}, "hall" } };
    f.wires.wires = { wire("red key", "onPickup", "iron door", "unlock"), wire("iron door", "onOpen", "switch", "enable"),
                      wire("switch", "onPress", "game", "win") };
    return f;
}

} // namespace

TEST(DepScene, ReadsAFinishableLevel) {
    const Extracted x = fromScene(goodLevel());
    const Graph& g = x.graph;
    EXPECT_GE(g.find("red key"), 0);
    EXPECT_EQ(g.node(g.find("iron door")).kind, NodeKind::Lock);
    EXPECT_EQ(g.node(g.find("red key")).kind, NodeKind::Key);
    EXPECT_EQ(g.node(g.find("goal")).kind, NodeKind::Goal);
    EXPECT_LT(g.find("bench"), 0); // nothing mentions it
    EXPECT_FALSE(x.notes.empty());
    const Report r = check(g);
    EXPECT_TRUE(r.ok) << r.text(g);
    EXPECT_EQ(g.node(g.find("iron door")).room, "hall");
}

TEST(DepScene, AKeyIntoALockIsAnUnlockLink) {
    const Graph g = fromScene(goodLevel()).graph;
    bool found = false;
    for (const Edge& e : g.edges())
        if (g.node(e.from).id == "red key" && g.node(e.to).id == "iron door") found = e.kind == EdgeKind::Unlocks;
    EXPECT_TRUE(found);
}

TEST(DepScene, ALockNothingOpensIsAProblem) {
    SceneFacts f;
    f.things = { { "door", { "lock" }, "" }, { "exit", { "goal" }, "" } };
    f.wires.wires = { wire("door", "onOpen", "exit", "enable") };
    const Graph g = fromScene(f).graph;
    const Report r = check(g);
    bool said = false;
    for (const Problem& p : r.problems) said = said || p.code == "lock-no-key";
    EXPECT_TRUE(said) << r.text(g);
}

TEST(DepScene, NeedsAndUnlocksTagsMakeLinks) {
    SceneFacts f;
    f.things = { { "gem", { "item" }, "" }, { "altar", { "puzzle", "needs:gem" }, "" }, { "gate", { "lock", "needs:altar" }, "" },
                 { "exit", { "goal", "needs:gate" }, "" } };
    const Extracted x = fromScene(f);
    const Report r = check(x.graph);
    EXPECT_TRUE(r.ok) << r.text(x.graph);
    EXPECT_GE(x.graph.find("gem"), 0);
}

TEST(DepScene, ACircleOfWiresIsACycle) {
    SceneFacts f;
    f.things = { { "a", { "puzzle" }, "" }, { "b", { "puzzle" }, "" }, { "exit", { "goal", "needs:b" }, "" } };
    f.wires.wires = { wire("a", "done", "b", "enable"), wire("b", "done", "a", "enable") };
    const Graph g = fromScene(f).graph;
    const Report r = check(g);
    EXPECT_FALSE(r.ok);
    bool cycle = false;
    for (const Problem& p : r.problems) cycle = cycle || p.code == "cycle";
    EXPECT_TRUE(cycle);
}

TEST(DepScene, NoGoalIsSaidInPlainWords) {
    SceneFacts f;
    f.things = { { "chest", { "pickup" }, "" } };
    const Extracted x = fromScene(f);
    bool said = false;
    for (const std::string& n : x.notes) said = said || n.find("No goal") != std::string::npos;
    EXPECT_TRUE(said);
}

TEST(DepScene, TokensFollowTheProgress) {
    const Graph g = fromScene(goodLevel()).graph;
    std::set<std::string> done;
    std::vector<Token> t = tokenView(g, done);
    EXPECT_EQ(t[static_cast<size_t>(g.find("red key"))], Token::Available);
    EXPECT_EQ(t[static_cast<size_t>(g.find("iron door"))], Token::Blocked);
    const std::vector<int> missing = missingNeeds(g, done, g.find("iron door"));
    ASSERT_EQ(missing.size(), 1u);
    EXPECT_EQ(g.node(missing[0]).id, "red key");

    done.insert("red key");
    t = tokenView(g, done);
    EXPECT_EQ(t[static_cast<size_t>(g.find("red key"))], Token::Done);
    EXPECT_EQ(t[static_cast<size_t>(g.find("iron door"))], Token::Available);
    EXPECT_EQ(t[static_cast<size_t>(g.find("goal"))], Token::Blocked);
}

TEST(DepScene, ReplayAcceptsAGoodOrderAndNamesTheBadStep) {
    const Graph g = fromScene(goodLevel()).graph;
    PlayOrder ok;
    ok.steps = { "red key", "iron door", "switch", "goal" };
    EXPECT_EQ(replay(g, ok), "");

    PlayOrder bad;
    bad.steps = { "iron door", "red key" };
    const std::string why = replay(g, bad);
    EXPECT_NE(why.find("step 1"), std::string::npos);
    EXPECT_NE(why.find("red key"), std::string::npos);

    PlayOrder shortOrder;
    shortOrder.steps = { "red key", "iron door" };
    EXPECT_NE(replay(g, shortOrder).find("goal"), std::string::npos);

    PlayOrder unknown;
    unknown.steps = { "dragon" };
    EXPECT_NE(replay(g, unknown).find("not a node"), std::string::npos);
}

TEST(DepScene, APlayOrderSurvivesJson) {
    PlayOrder a;
    a.name = "speed run";
    a.steps = { "red key", "iron door" };
    PlayOrder b;
    std::string error;
    ASSERT_TRUE(b.fromJson(a.toJson(), &error)) << error;
    EXPECT_EQ(b.name, "speed run");
    EXPECT_EQ(b.steps, a.steps);
    EXPECT_FALSE(b.fromJson(nlohmann::json::parse("{\"steps\": [1]}"), &error));
}
