// Running a Game Process Model diagram: tokens, events, gateways, acts, recover, save/load (khy/ProcessRun.h).
#include "khy/ProcessRun.h"

#include <gtest/gtest.h>

using namespace khy;
using nlohmann::json;

namespace {

Process build(const json& nodes, const json& edges) {
    Process p;
    std::string error;
    EXPECT_TRUE(Process::fromJson({ { "gpmn", 1 }, { "name", "t" }, { "process", { { "nodes", nodes }, { "edges", edges } } } }, p, &error)) << error;
    return p;
}

json E(const std::string& a, const std::string& b) { return { { "from", a }, { "to", b } }; }
json W(const std::string& a, const std::string& b, const std::string& when) { return { { "from", a }, { "to", b }, { "when", when } }; }
json R(const std::string& a, const std::string& b, const std::string& on) { return { { "from", a }, { "to", b }, { "recover", true }, { "on", on } }; }

struct Counting : ProcessHost {
    int steps = 0;
    bool failNext = false;
    bool step(const ProcessNode&, std::string* error) override {
        ++steps;
        if (failNext) {
            *error = "boom";
            return false;
        }
        return true;
    }
};

bool at(const ProcessRun& r, const std::string& id) {
    for (const std::string& t : r.tokens())
        if (t == id) return true;
    return false;
}

} // namespace

TEST(ProcessRun, AStraightGameWaitsOnItsTimerThenWins) {
    const Process p = build({ { { "id", "s" }, { "kind", "start" } }, { { "id", "t" }, { "kind", "timer" }, { "seconds", 2 } }, { { "id", "w" }, { "kind", "win" } } },
                            { E("s", "t"), E("t", "w") });
    ProcessRun run(p);
    ASSERT_TRUE(run.start());
    EXPECT_TRUE(at(run, "t"));
    run.update(1.0);
    EXPECT_TRUE(run.running());
    run.update(1.0);
    EXPECT_EQ(run.outcome(), "win");
    EXPECT_FALSE(run.running());
    EXPECT_TRUE(run.tokens().empty());
}

TEST(ProcessRun, EitherTakesTheWayWhoseFactHolds) {
    const Process p = build({ { { "id", "s" }, { "kind", "start" } }, { { "id", "e" }, { "kind", "either" } }, { { "id", "w" }, { "kind", "win" } }, { { "id", "l" }, { "kind", "lose" } } },
                            { E("s", "e"), W("e", "w", "score >= 10"), E("e", "l") });
    {
        ProcessRun run(p);
        run.facts()["score"] = 12;
        ASSERT_TRUE(run.start());
        EXPECT_EQ(run.outcome(), "win");
    }
    {
        ProcessRun run(p);
        run.facts()["score"] = 3;
        ASSERT_TRUE(run.start());
        EXPECT_EQ(run.outcome(), "lose");
    }
}

TEST(ProcessRun, ParallelSplitJoinWaitsForEveryWay) {
    const Process p = build({ { { "id", "s" }, { "kind", "start" } },  { { "id", "a" }, { "kind", "all" } },
                              { { "id", "m1" }, { "kind", "message" }, { "name", "one" } }, { { "id", "m2" }, { "kind", "message" }, { "name", "two" } },
                              { { "id", "j" }, { "kind", "all" } },    { { "id", "w" }, { "kind", "win" } } },
                            { E("s", "a"), E("a", "m1"), E("a", "m2"), E("m1", "j"), E("m2", "j"), E("j", "w") });
    ProcessRun run(p);
    ASSERT_TRUE(run.start());
    EXPECT_TRUE(at(run, "m1"));
    EXPECT_TRUE(at(run, "m2"));
    run.signal("message", "one");
    EXPECT_TRUE(run.running());
    run.signal("message", "two");
    EXPECT_EQ(run.outcome(), "win");
}

TEST(ProcessRun, FirstLetsTheFastestWayWinAndCancelsTheOthers) {
    const Process p = build({ { { "id", "s" }, { "kind", "start" } }, { { "id", "f" }, { "kind", "first" } }, { { "id", "t" }, { "kind", "timer" }, { "seconds", 5 } },
                              { { "id", "m" }, { "kind", "message" }, { "name", "go" } }, { { "id", "w" }, { "kind", "win" } }, { { "id", "l" }, { "kind", "lose" } } },
                            { E("s", "f"), E("f", "t"), E("f", "m"), E("t", "l"), E("m", "w") });
    ProcessRun run(p);
    ASSERT_TRUE(run.start());
    run.signal("message", "go");
    EXPECT_EQ(run.outcome(), "win"); // the timer lost the race and never fires
}

TEST(ProcessRun, CollectCountsAndDestroyReadsAPercent) {
    const Process p = build({ { { "id", "s" }, { "kind", "start" } },
                              { { "id", "c" }, { "kind", "collect" }, { "item", "coin" }, { "count", 3 } },
                              { { "id", "d" }, { "kind", "destroy" }, { "of", "walls" }, { "percent", 50 } },
                              { { "id", "w" }, { "kind", "win" } } },
                            { E("s", "c"), E("c", "d"), E("d", "w") });
    ProcessRun run(p);
    ASSERT_TRUE(run.start());
    run.signal("collect", "gem", 5); // wrong item
    run.signal("collect", "coin", 2);
    EXPECT_TRUE(at(run, "c"));
    run.signal("collect", "coin", 1);
    EXPECT_TRUE(at(run, "d"));
    run.signal("destroy", "walls", 1, 10);
    EXPECT_TRUE(run.running());
    run.signal("destroy", "walls", 4, 10);
    EXPECT_EQ(run.outcome(), "win");
}

TEST(ProcessRun, AFailureTakesTheRecoverEdgeOrLosesTheGame) {
    const Process p = build({ { { "id", "s" }, { "kind", "start" } },  { { "id", "t" }, { "kind", "timer" }, { "seconds", 99 } },
                              { { "id", "r" }, { "kind", "do" }, { "call", "respawn" } }, { { "id", "w" }, { "kind", "win" } } },
                            { E("s", "t"), E("t", "w"), R("t", "r", "die"), E("r", "t") });
    Counting host;
    ProcessRun run(p, &host);
    ASSERT_TRUE(run.start());
    run.fail("die");
    EXPECT_EQ(host.steps, 1);
    EXPECT_TRUE(run.running());
    EXPECT_TRUE(at(run, "t"));
    run.fail("timeout"); // nothing recovers from this
    EXPECT_EQ(run.outcome(), "lose");
}

TEST(ProcessRun, AStepThatFailsRecoversForError) {
    const Process p = build({ { { "id", "s" }, { "kind", "start" } }, { { "id", "d" }, { "kind", "do" }, { "call", "x" } },
                              { { "id", "w" }, { "kind", "win" } }, { { "id", "l" }, { "kind", "lose" } } },
                            { E("s", "d"), E("d", "w"), R("d", "l", "error") });
    Counting host;
    host.failNext = true;
    ProcessRun run(p, &host);
    ASSERT_TRUE(run.start());
    EXPECT_EQ(run.outcome(), "lose");
}

TEST(ProcessRun, AnActRunsItsOwnDiagramThenCarriesOn) {
    const Process p = build({ { { "id", "s" }, { "kind", "start" } },
                              { { "id", "act" }, { "kind", "act" } },
                              { { "id", "as" }, { "kind", "start" }, { "parent", "act" } },
                              { { "id", "am" }, { "kind", "message" }, { "name", "inner" }, { "parent", "act" } },
                              { { "id", "aw" }, { "kind", "win" }, { "parent", "act" } },
                              { { "id", "w" }, { "kind", "win" } } },
                            { E("s", "act"), E("as", "am"), E("am", "aw"), E("act", "w") });
    ProcessRun run(p);
    ASSERT_TRUE(run.start());
    EXPECT_TRUE(at(run, "am"));
    run.signal("message", "inner");
    EXPECT_EQ(run.outcome(), "win");
}

TEST(ProcessRun, ALoopAsksAgainUntilItsConditionHolds) {
    const Process p = build({ { { "id", "s" }, { "kind", "start" } }, { { "id", "l" }, { "kind", "loop" }, { "until", "n >= 3" } },
                              { { "id", "d" }, { "kind", "do" }, { "call", "bump" } }, { { "id", "w" }, { "kind", "win" } } },
                            { E("s", "l"), W("l", "d", "again"), W("l", "w", "done"), E("d", "l") });
    struct Bump : ProcessHost {
        ProcessRun* run = nullptr;
        bool step(const ProcessNode&, std::string*) override {
            run->facts()["n"] += 1;
            return true;
        }
    } host;
    ProcessRun run(p, &host);
    host.run = &run;
    ASSERT_TRUE(run.start());
    for (int i = 0; i < 10 && run.running(); ++i) run.update(0.016);
    EXPECT_EQ(run.outcome(), "win");
    EXPECT_EQ(run.facts()["n"], 3);
}

TEST(ProcessRun, SavesAndLoadsHalfWayThrough) {
    const Process p = build({ { { "id", "s" }, { "kind", "start" } }, { { "id", "c" }, { "kind", "collect" }, { "item", "coin" }, { "count", 3 } },
                              { { "id", "t" }, { "kind", "timer" }, { "seconds", 4 } }, { { "id", "w" }, { "kind", "win" } } },
                            { E("s", "c"), E("c", "t"), E("t", "w") });
    ProcessRun a(p);
    ASSERT_TRUE(a.start());
    a.signal("collect", "coin", 2);
    a.facts()["score"] = 7;
    const json saved = a.saveState();

    ProcessRun b(p);
    std::string error;
    ASSERT_TRUE(b.loadState(saved, &error)) << error;
    EXPECT_TRUE(at(b, "c"));
    EXPECT_EQ(b.facts()["score"], 7);
    b.signal("collect", "coin", 1);
    EXPECT_TRUE(at(b, "t"));
    b.update(4.0);
    EXPECT_EQ(b.outcome(), "win");

    json bad = saved;
    bad["tokens"][0]["node"] = "nope";
    EXPECT_FALSE(ProcessRun(p).loadState(bad, &error));
    EXPECT_NE(error.find("nope"), std::string::npos);
}

// Task 209h, Break the city: falling off the city (die) goes round the respawn step and back to the Destroy goal. The
// buildings already down stay counted, and the goal is still in its race against the clock.
namespace {
Process breakTheCity() {
    return build({ { { "id", "s" }, { "kind", "start" } }, { { "id", "race" }, { "kind", "first" } },
                   { { "id", "half" }, { "kind", "destroy" }, { "of", "buildings" }, { "percent", 50 } }, { { "id", "clock" }, { "kind", "timer" }, { "seconds", 180 } },
                   { { "id", "respawn" }, { "kind", "do" }, { "call", "respawn" } }, { { "id", "w" }, { "kind", "win" } }, { { "id", "l" }, { "kind", "lose" } } },
                 { E("s", "race"), E("race", "half"), E("race", "clock"), E("half", "w"), E("clock", "l"), R("half", "respawn", "die"), E("respawn", "half") });
}
} // namespace

TEST(ProcessRun, ARecoverPathBackToACountingEventKeepsWhatItCounted) {
    const Process p = breakTheCity();
    Counting host;
    ProcessRun run(p, &host);
    ASSERT_TRUE(run.start());
    run.signal("destroy", "buildings", 3, 10); // 30 %
    run.fail("die");
    EXPECT_EQ(host.steps, 1); // the respawn step ran
    EXPECT_TRUE(at(run, "half"));
    EXPECT_TRUE(at(run, "clock")); // the clock was not reset or lost
    run.signal("destroy", "buildings", 1, 10); // 40 %: not yet
    EXPECT_TRUE(run.running());
    run.signal("destroy", "buildings", 1, 10); // 50 %
    EXPECT_EQ(run.outcome(), "win");
}

TEST(ProcessRun, ARecoveredTokenStaysInItsRace) {
    const Process p = breakTheCity();
    Counting host;
    ProcessRun run(p, &host);
    ASSERT_TRUE(run.start());
    run.fail("die");
    ASSERT_TRUE(at(run, "half"));
    run.update(180.0); // the clock wins the race: the goal brought back by Recover is cancelled with it
    EXPECT_EQ(run.outcome(), "lose");
    EXPECT_TRUE(run.tokens().empty());
}

TEST(ProcessRun, AKeptCountIsSavedWithTheTokens) {
    // A Recover path that waits (here on a timer) before it comes back: a save in between keeps the count.
    const Process p = build({ { { "id", "s" }, { "kind", "start" } }, { { "id", "c" }, { "kind", "collect" }, { "item", "coin" }, { "count", 3 } },
                              { { "id", "wait" }, { "kind", "timer" }, { "seconds", 2 } }, { { "id", "w" }, { "kind", "win" } } },
                            { E("s", "c"), E("c", "w"), R("c", "wait", "die"), E("wait", "c") });
    ProcessRun a(p);
    ASSERT_TRUE(a.start());
    a.signal("collect", "coin", 2);
    a.fail("die");
    ASSERT_TRUE(at(a, "wait"));
    const json saved = a.saveState();
    ProcessRun b(p);
    std::string error;
    ASSERT_TRUE(b.loadState(saved, &error)) << error;
    b.update(2.0);
    ASSERT_TRUE(at(b, "c"));
    b.signal("collect", "coin", 1); // 2 kept + 1
    EXPECT_EQ(b.outcome(), "win");
}

TEST(ProcessRun, ReportsWhatHappenedInOrder) {
    const Process p = build({ { { "id", "s" }, { "kind", "start" } }, { { "id", "w" }, { "kind", "win" } } }, json::array({ E("s", "w") }));
    ProcessRun run(p);
    ASSERT_TRUE(run.start());
    const std::vector<ProcessEvent> events = run.takeEvents();
    ASSERT_FALSE(events.empty());
    EXPECT_EQ(events.front().kind, ProcessEvent::Kind::Entered);
    EXPECT_EQ(events.back().kind, ProcessEvent::Kind::Ended);
    EXPECT_EQ(events.back().text, "win");
    EXPECT_EQ(run.path(), (std::vector<std::string>{ "s", "w" }));
}
