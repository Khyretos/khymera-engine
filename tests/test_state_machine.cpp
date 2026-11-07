// kke::fsm (kke/StateMachine.h): flat, hierarchical, pushdown and
// orthogonal machines from one data-driven runtime.
#include "kke/StateMachine.h"

#include <gtest/gtest.h>
#include <nlohmann/json.hpp>

#include <cstdio>
#include <memory>
#include <string>
#include <vector>

using namespace kke::fsm;
using nlohmann::json;

namespace {

// Records enter / exit as "+Name" / "-Name".
struct Recorder {
    std::vector<std::string> log;
    Hooks hooks;
    Recorder() {
        hooks.onEnter = [this](StateMachine& m, StateId s) { log.push_back("+" + m.definition().state(s).name); };
        hooks.onExit = [this](StateMachine& m, StateId s) { log.push_back("-" + m.definition().state(s).name); };
    }
    std::string take() {
        std::string out;
        for (const std::string& s : log) out += (out.empty() ? "" : " ") + s;
        log.clear();
        return out;
    }
};

std::shared_ptr<Definition> parse(const char* text) {
    std::string error;
    auto def = Definition::fromJson(json::parse(text), error);
    EXPECT_TRUE(def) << error;
    return def;
}

std::string parseError(const char* text) {
    std::string error;
    auto def = Definition::fromJson(json::parse(text), error);
    EXPECT_FALSE(def);
    return error;
}

} // namespace

TEST(StateMachine, FlatMachineInCpp) {
    auto def = std::make_shared<Definition>();
    const StateId idle = def->add("Idle");
    const StateId walk = def->add("Walk");
    const StateId jump = def->add("Jump");
    def->on(idle, "move", walk);
    def->on(walk, "stop", idle);
    def->on(idle, "jump", jump);
    def->on(walk, "jump", jump);
    Guard landed;
    landed.after = 0.5f;
    def->when(jump, landed, idle);
    std::string error;
    ASSERT_TRUE(def->finalize(error)) << error;

    Recorder r;
    StateMachine m(def, &r.hooks);
    m.start();
    EXPECT_EQ(r.take(), "+root +Idle");
    EXPECT_TRUE(m.isActive(idle));
    EXPECT_TRUE(m.send("stop")); // nothing listens in Idle: a known event, taken in and ignored
    EXPECT_EQ(r.take(), "");
    EXPECT_FALSE(m.send("fly"));  // unknown event
    EXPECT_TRUE(m.send("move"));
    EXPECT_EQ(r.take(), "-Idle +Walk");
    EXPECT_TRUE(m.send("jump"));
    EXPECT_EQ(m.activePath(), "Jump");
    m.update(0.3f);
    EXPECT_TRUE(m.isIn("Jump"));
    m.update(0.3f); // 0.6 s in Jump: the timed transition lands
    EXPECT_TRUE(m.isIn("Idle"));
    EXPECT_EQ(r.take(), "-Walk +Jump -Jump +Idle");
}

TEST(StateMachine, SendReturnsTrueForKnownEventsEvenWhenIgnored) {
    // send() says whether the event was taken in, not whether it moved the
    // machine (a guard may still say no): "stop" in Idle is queued and dropped.
    auto def = parse(R"({ "states": [ { "name": "Idle", "on": { "go": "Walk" } }, { "name": "Walk", "on": { "stop": "Idle" } } ] })");
    StateMachine m(def);
    m.start();
    EXPECT_TRUE(m.send("stop"));
    EXPECT_TRUE(m.isIn("Idle"));
    EXPECT_EQ(m.transitionsTaken(), 0u);
}

TEST(StateMachine, ParentTransitionsApplyToChildrenAndChildrenWin) {
    auto def = parse(R"({
        "states": [
          { "name": "Patrol", "on": { "see": "Combat" } },
          { "name": "Combat", "states": [
              { "name": "Attack", "on": { "block": "Defend", "hit": "Stagger" } },
              { "name": "Defend", "on": { "clear": "Attack" } },
              { "name": "Stagger" } ],
            "on": { "hit": "Patrol", "lost": "Patrol" } } ] })");
    Recorder r;
    StateMachine m(def, &r.hooks);
    m.start();
    r.take();
    m.send("see");
    EXPECT_EQ(r.take(), "-Patrol +Combat +Attack"); // parent first on enter
    m.send("block");
    EXPECT_EQ(r.take(), "-Attack +Defend");         // siblings: Combat stays
    m.send("lost");                                  // Combat's transition from inside Defend
    EXPECT_EQ(r.take(), "-Defend -Combat +Patrol"); // child first on exit
    m.send("see");
    r.take();
    m.send("hit"); // Attack answers "hit" itself: Combat's "hit" doesn't fire
    EXPECT_EQ(m.activePath(), "Combat.Stagger");
    m.send("hit"); // Stagger doesn't: Combat does
    EXPECT_EQ(m.activePath(), "Patrol");
}

TEST(StateMachine, SelfTransitionsAreExternalUnlessInternal) {
    auto def = parse(R"({ "states": [
        { "name": "Combat", "states": [ { "name": "Attack" }, { "name": "Defend" } ],
          "on": { "reset": "Combat", "soft": { "to": "Combat", "internal": true }, "guard": { "to": "Defend", "internal": true } } } ] })");
    Recorder r;
    StateMachine m(def, &r.hooks);
    m.start();
    r.take();
    m.send("reset");
    EXPECT_EQ(r.take(), "-Attack -Combat +Combat +Attack");
    m.send("soft");
    EXPECT_EQ(r.take(), "");
    m.send("guard");
    EXPECT_EQ(r.take(), "-Attack +Defend"); // Combat is not left
}

TEST(StateMachine, ParallelRegionsRunSideBySide) {
    // Legs and Arms: 3 + 3 states instead of 9 combinations.
    auto def = parse(R"({ "states": [ { "name": "Body", "parallel": true, "states": [
        { "name": "Legs", "states": [ { "name": "Stand", "on": { "move": "Walk" } }, { "name": "Walk", "on": { "run": "Run", "stop": "Stand" } }, { "name": "Run" } ] },
        { "name": "Arms", "states": [ { "name": "Empty", "on": { "aim": "Aim" } }, { "name": "Aim", "on": { "fire": "Shoot", "stop": "Empty" } }, { "name": "Shoot" } ] } ] },
        { "name": "Dead" } ],
        "transitions": [ { "from": "Body", "event": "die", "to": "Dead" } ] })");
    Recorder r;
    StateMachine m(def, &r.hooks);
    m.start();
    EXPECT_EQ(r.take(), "+root +Body +Legs +Stand +Arms +Empty");
    m.send("move");
    m.send("aim");
    EXPECT_EQ(m.activePath(), "Body.Legs.Walk | Body.Arms.Aim");
    r.take();
    m.send("stop"); // both regions answer the same event
    EXPECT_EQ(m.activePath(), "Body.Legs.Stand | Body.Arms.Empty");
    EXPECT_EQ(r.take(), "-Walk +Stand -Aim +Empty");
    m.send("die");
    EXPECT_EQ(r.take(), "-Empty -Arms -Stand -Legs -Body +Dead"); // regions exit last to first
    EXPECT_EQ(m.activeLeaves().size(), 1u);
}

TEST(StateMachine, OneRegionCanChangeAnother) {
    auto def = parse(R"({ "parallel": true, "states": [
        { "name": "Move", "states": [ { "name": "Walk", "on": { "trip": "Arms.Empty" } } ] },
        { "name": "Arms", "states": [ { "name": "Carry" }, { "name": "Empty" } ] } ] })");
    StateMachine m(def);
    m.start();
    EXPECT_EQ(m.activePath(), "Move.Walk | Arms.Carry");
    m.send("trip"); // only the Arms region is left and entered again
    EXPECT_EQ(m.activePath(), "Move.Walk | Arms.Empty");
    EXPECT_GT(m.timeIn(def->find("Walk")) + 1.0f, 0.0f);
}

TEST(StateMachine, ShallowAndDeepHistory) {
    const char* text = R"({ "states": [
        { "name": "Menu", "on": { "back": "Game" } },
        { "name": "Game", "history": "%s", "on": { "pause": "Menu" }, "states": [
            { "name": "Level1", "on": { "next": "Level2" } },
            { "name": "Level2", "states": [ { "name": "Start", "on": { "boss": "Boss" } }, { "name": "Boss" } ] } ] } ],
        "initial": "Game" })";
    char buf[1024];
    std::snprintf(buf, sizeof buf, text, "shallow");
    auto shallow = parse(buf);
    StateMachine a(shallow);
    a.start();
    a.send("next");
    a.send("boss");
    EXPECT_EQ(a.activePath(), "Game.Level2.Boss");
    a.send("pause");
    a.send("back");
    EXPECT_EQ(a.activePath(), "Game.Level2.Start"); // shallow: Level2 again, but from its initial state

    std::snprintf(buf, sizeof buf, text, "deep");
    auto deep = parse(buf);
    StateMachine b(deep);
    b.start();
    b.send("next");
    b.send("boss");
    b.send("pause");
    b.send("back");
    EXPECT_EQ(b.activePath(), "Game.Level2.Boss"); // deep: the whole branch
}

TEST(StateMachine, PushAndPopResumeWhereItWas) {
    auto def = parse(R"({ "states": [
        { "name": "Play", "states": [ { "name": "Explore", "on": { "fight": "Fight" } }, { "name": "Fight" } ] },
        { "name": "Paused", "on": { "options": { "push": "Options" } } },
        { "name": "Options" } ],
        "transitions": [ { "from": "*", "event": "pause", "push": "Paused" }, { "from": "*", "event": "back", "pop": true } ] })");
    Recorder r;
    StateMachine m(def, &r.hooks);
    m.start();
    m.send("fight");
    m.update(2.0f);
    r.take();
    m.send("pause");
    EXPECT_EQ(m.activePath(), "Paused");
    EXPECT_EQ(m.stackDepth(), 1u);
    m.send("options");
    EXPECT_EQ(m.stackDepth(), 2u);
    m.update(1.0f);
    m.send("back");
    EXPECT_EQ(m.activePath(), "Paused");
    m.send("back");
    EXPECT_EQ(m.activePath(), "Play.Fight");
    EXPECT_FLOAT_EQ(m.timeIn(def->find("Fight")), 2.0f); // the time it had before the pause
    EXPECT_EQ(r.take(), "-Fight -Play +Paused -Paused +Options -Options +Paused -Paused +Play +Fight");
    EXPECT_EQ(m.stackDepth(), 0u);
    const uint64_t before = m.transitionsTaken();
    m.send("back"); // nothing pushed: the pop doesn't fire
    EXPECT_EQ(m.transitionsTaken(), before);
    EXPECT_EQ(m.activePath(), "Play.Fight");
}

TEST(StateMachine, PushStackForgetsTheOldestWhenFull) {
    auto def = parse(R"({ "states": [ { "name": "A", "on": { "p": { "push": "B" } } }, { "name": "B", "on": { "p": { "push": "A" } } } ] })");
    StateMachine m(def);
    m.start();
    for (size_t i = 0; i < StateMachine::kMaxStack + 5; ++i) m.send("p");
    EXPECT_EQ(m.stackDepth(), StateMachine::kMaxStack);
    for (size_t i = 0; i < StateMachine::kMaxStack; ++i) EXPECT_TRUE(m.popState());
    EXPECT_FALSE(m.popState());
}

TEST(StateMachine, GuardsOnTheBlackboardNamedConditionsAndFunctions) {
    auto def = parse(R"({ "states": [
        { "name": "Fight", "always": [ { "to": "Flee", "key": "hp", "op": "<", "value": 30 } ],
          "on": { "taunt": [ { "to": "Rage", "when": "angry" }, { "to": "Ignore" } ] } },
        { "name": "Flee", "always": [ { "to": "Fight", "key": "safe" } ] },
        { "name": "Rage" }, { "name": "Ignore" } ] })");
    bool angry = false;
    Hooks hooks;
    hooks.condition = [&angry](const StateMachine&, const std::string& name) { return name == "angry" && angry; };
    StateMachine m(def, &hooks);
    m.blackboard().set("hp", 100);
    m.start();
    m.update(0.1f);
    EXPECT_TRUE(m.isIn("Fight"));
    m.blackboard().set("hp", 20);
    m.update(0.1f);
    EXPECT_TRUE(m.isIn("Flee"));
    m.blackboard().set("hp", 80);
    m.blackboard().set("safe", true);
    m.update(0.1f);
    EXPECT_TRUE(m.isIn("Fight")); // and it doesn't bounce: hp is fine now
    m.send("taunt");
    EXPECT_TRUE(m.isIn("Ignore")); // first guard said no, the second has none

    StateMachine m2(def, &hooks);
    m2.blackboard().set("hp", 100);
    angry = true;
    m2.start();
    m2.send("taunt");
    EXPECT_TRUE(m2.isIn("Rage"));

    auto cpp = std::make_shared<Definition>();
    const StateId a = cpp->add("A");
    const StateId b = cpp->add("B");
    Guard g;
    g.fn = [](const StateMachine& mm) { return mm.totalTime() > 1.0; };
    cpp->when(a, g, b);
    std::string error;
    ASSERT_TRUE(cpp->finalize(error)) << error;
    StateMachine m3(cpp);
    m3.start();
    m3.update(0.6f);
    EXPECT_TRUE(m3.isActive(a));
    m3.update(0.6f);
    EXPECT_TRUE(m3.isActive(b));
}

TEST(StateMachine, SendsFromHooksWaitUntilTheHookIsDone) {
    auto def = parse(R"({ "states": [ { "name": "A", "on": { "go": "B" } }, { "name": "B", "on": { "go": "C" } }, { "name": "C" } ] })");
    std::vector<std::string> seen;
    Hooks hooks;
    hooks.onEnter = [&seen](StateMachine& m, StateId s) {
        seen.push_back(m.definition().state(s).name + "@" + m.activePath());
        if (m.definition().state(s).name == "B") m.send("go"); // queued: B's enter finishes first
    };
    StateMachine m(def, &hooks);
    m.start();
    m.send("go");
    EXPECT_EQ(m.activePath(), "C");
    ASSERT_EQ(seen.size(), 4u);
    EXPECT_EQ(seen[2], "B@B");
    EXPECT_EQ(seen[3], "C@C");
}

TEST(StateMachine, AutomaticLoopsStopAtTheChainLimit) {
    auto def = parse(R"({ "states": [ { "name": "A", "always": [ { "to": "B", "key": "x" } ] }, { "name": "B", "always": [ { "to": "A", "key": "x" } ] } ] })");
    StateMachine m(def);
    m.blackboard().set("x", true);
    m.start(); // would ping-pong for ever
    EXPECT_EQ(m.chainLimitHits(), 1u);
    EXPECT_EQ(m.transitionsTaken(), uint64_t(StateMachine::kMaxChain));
    m.update(0.016f);
    EXPECT_EQ(m.chainLimitHits(), 2u);
}

TEST(StateMachine, GoAndPushFromAnywhere) {
    auto def = parse(R"({ "states": [
        { "name": "Combat", "states": [ { "name": "Attack" }, { "name": "Defend" } ] }, { "name": "Cutscene" } ] })");
    Recorder r;
    StateMachine m(def, &r.hooks);
    m.start();
    r.take();
    EXPECT_TRUE(m.go(def->find("Defend")));
    EXPECT_EQ(r.take(), "-Attack +Defend"); // Combat is not left
    EXPECT_TRUE(m.pushState(def->find("Cutscene")));
    EXPECT_EQ(m.activePath(), "Cutscene");
    EXPECT_TRUE(m.popState());
    EXPECT_EQ(m.activePath(), "Combat.Defend");
    EXPECT_FALSE(m.go(kRoot));
    EXPECT_FALSE(m.go(999));
}

TEST(StateMachine, JsonErrorsSayWhere) {
    EXPECT_NE(parseError(R"({ "states": [] })").find("at least one state"), std::string::npos);
    EXPECT_NE(parseError(R"({ "states": [ { "name": "A" }, { "name": "A" } ] })").find("used twice"), std::string::npos);
    EXPECT_NE(parseError(R"({ "states": [ { "name": "A", "on": { "x": "Nope" } } ] })").find("no state 'Nope'"), std::string::npos);
    EXPECT_NE(parseError(R"({ "states": [ { "name": "A", "histroy": "deep" } ] })").find("unknown key 'histroy'"), std::string::npos);
    EXPECT_NE(parseError(R"({ "states": [ { "name": "A", "always": [ { "to": "A" } ] } ] })").find("needs a key"), std::string::npos);
    EXPECT_NE(parseError(R"({ "states": [ { "name": "A", "on": { "x": { "to": "A", "push": "A" } } } ] })").find("exactly one"), std::string::npos);
    EXPECT_NE(parseError(R"({ "states": [ { "name": "A", "on": { "x": { "to": "A", "key": "k", "op": "~", "value": 1 } } } ] })").find("op is one of"),
              std::string::npos);
    EXPECT_NE(parseError(R"({ "initial": "B", "states": [ { "name": "A", "states": [ { "name": "B" } ] } ] })").find("not one of its states"),
              std::string::npos);
    EXPECT_NE(parseError(R"({ "states": [ { "name": "P", "parallel": true, "initial": "A", "states": [ { "name": "A" } ] } ] })").find("no initial"),
              std::string::npos);
    EXPECT_NE(parseError(R"({ "states": [ { "name": "A", "after": 1 } ] })").find("both"), std::string::npos);
}

TEST(StateMachine, JsonRoundTrip) {
    auto def = parse(R"({ "name": "guard", "initial": "Patrol", "states": [
        { "name": "Idle", "anim": "Idle_Loop", "tags": { "ui": "calm" } },
        { "name": "Patrol", "anim": "Walk", "fade": 0.3, "on": { "see": "Combat" } },
        { "name": "Combat", "history": "deep", "initial": "Defend", "states": [
            { "name": "Attack", "after": 1.5, "go": "Defend" }, { "name": "Defend" } ],
          "always": [ { "to": "Flee", "key": "hp", "op": "<=", "value": 30 } ] },
        { "name": "Flee", "on": { "safe": { "to": "Patrol", "when": "noEnemy" } } },
        { "name": "Body", "parallel": true, "states": [ { "name": "L" }, { "name": "R" } ] } ],
        "transitions": [ { "from": "*", "event": "pause", "push": "Idle" }, { "from": "Idle", "event": "resume", "pop": true } ] })");
    const json once = def->toJson();
    std::string error;
    auto again = Definition::fromJson(once, error);
    ASSERT_TRUE(again) << error << "\n" << once.dump(2);
    EXPECT_EQ(again->toJson(), once);
    EXPECT_EQ(again->name(), "guard");
    EXPECT_EQ(again->stateCount(), def->stateCount());
    EXPECT_EQ(again->transitions().size(), def->transitions().size());
    EXPECT_EQ(again->state(again->find("Combat")).history, History::Deep);
    EXPECT_EQ(again->state(again->find("Patrol")).anim, "Walk");
    EXPECT_EQ(again->state(again->find("Idle")).tags.at("ui"), "calm");
    EXPECT_EQ(again->find("Combat.Attack"), again->find("Attack"));
}

TEST(StateMachine, SaveAndLoadByStatePath) {
    const char* text = R"({ "states": [
        { "name": "Play", "history": "shallow", "states": [ { "name": "Explore", "on": { "fight": "Fight" } }, { "name": "Fight" } ] },
        { "name": "Paused" } ],
        "transitions": [ { "from": "*", "event": "pause", "push": "Paused" }, { "from": "*", "event": "back", "pop": true } ] })";
    auto def = parse(text);
    StateMachine m(def);
    m.start();
    m.send("fight");
    m.update(3.0f);
    m.blackboard().set("gold", 12);
    m.blackboard().set("spot", glm::vec3(1, 2, 3));
    m.send("pause");
    const json saved = m.save();

    // The machine gained a state since: the save still loads.
    auto edited = parse(R"({ "states": [
        { "name": "Play", "history": "shallow", "states": [ { "name": "Explore", "on": { "fight": "Fight" } }, { "name": "Shop" }, { "name": "Fight" } ] },
        { "name": "Paused" } ],
        "transitions": [ { "from": "*", "event": "pause", "push": "Paused" }, { "from": "*", "event": "back", "pop": true } ] })");
    Recorder r;
    StateMachine loaded(edited, &r.hooks);
    std::string error;
    ASSERT_TRUE(loaded.load(saved, error)) << error;
    EXPECT_EQ(r.take(), ""); // a load runs no hooks
    EXPECT_EQ(loaded.activePath(), "Paused");
    EXPECT_EQ(loaded.stackDepth(), 1u);
    EXPECT_EQ(loaded.blackboard().getNumber("gold"), 12.0);
    EXPECT_EQ(loaded.blackboard().getVec3("spot"), glm::vec3(1, 2, 3));
    loaded.send("back");
    EXPECT_EQ(loaded.activePath(), "Play.Fight");
    EXPECT_FLOAT_EQ(loaded.timeIn(edited->find("Fight")), 3.0f);
    EXPECT_FALSE(loaded.load(json::array(), error));
}

TEST(StateMachine, CaptureAndRestoreForRollback) {
    auto def = parse(R"({ "states": [ { "name": "A", "after": 1, "go": "B" }, { "name": "B", "on": { "x": { "push": "C" } } }, { "name": "C" } ] })");
    StateMachine m(def);
    m.start();
    m.update(0.5f);
    const Snapshot snap = m.capture();
    m.update(0.6f);
    m.send("x");
    EXPECT_EQ(m.activePath(), "C");
    ASSERT_TRUE(m.restore(snap));
    EXPECT_EQ(m.activePath(), "A");
    EXPECT_FLOAT_EQ(m.timeIn(def->find("A")), 0.5f);
    // Same inputs from the same snapshot give the same result.
    m.update(0.6f);
    m.send("x");
    EXPECT_EQ(m.activePath(), "C");
    EXPECT_EQ(m.stackDepth(), 1u);

    auto other = parse(R"({ "states": [ { "name": "Only" } ] })");
    StateMachine o(other);
    EXPECT_FALSE(o.restore(snap)); // another shape
}

TEST(StateMachine, MachineSetKeepsCountsAndHandles) {
    auto def = parse(R"({ "states": [ { "name": "Calm", "on": { "alarm": "Alert" } }, { "name": "Alert", "after": 5, "go": "Calm" } ] })");
    int enters = 0;
    Hooks hooks;
    hooks.onEnter = [&enters](StateMachine&, StateId) { ++enters; };
    MachineSet set(def, hooks);
    std::vector<MachineSet::Handle> guards;
    for (uint64_t i = 1; i <= 100; ++i) guards.push_back(set.add(i));
    EXPECT_FALSE(set.add(5).valid()); // owners are unique
    EXPECT_EQ(set.size(), 100u);
    const StateId calm = def->find("Calm"), alert = def->find("Alert");
    EXPECT_EQ(set.countIn(calm), 100u);
    set.get(guards[3])->send("alarm");
    EXPECT_EQ(set.countIn(alert), 1u);
    set.broadcast("alarm");
    EXPECT_EQ(set.countIn(alert), 100u);
    EXPECT_EQ(set.countIn(calm), 0u);
    set.update(6.0f);
    EXPECT_EQ(set.countIn(calm), 100u);
    EXPECT_GT(enters, 300);

    EXPECT_TRUE(set.remove(guards[0]));
    EXPECT_EQ(set.get(guards[0]), nullptr);
    EXPECT_EQ(set.countIn(calm), 99u);
    const MachineSet::Handle reused = set.add(1000);
    EXPECT_EQ(reused.index, guards[0].index); // slot reused...
    EXPECT_EQ(set.get(guards[0]), nullptr);   // ...the old handle still reads as gone
    EXPECT_EQ(set.get(reused)->owner, 1000u);
    EXPECT_EQ(set.find(1000), reused);
    EXPECT_FALSE(set.find(1).valid());
}

TEST(StateMachine, AnimationHooksPlayEachStatesAnim) {
    auto def = parse(R"({ "states": [
        { "name": "Move", "anim": "Locomotion", "fade": 0.25, "on": { "jump": "Jump" }, "states": [ { "name": "Walk" }, { "name": "Run", "anim": "Run" } ] },
        { "name": "Jump", "anim": "Jump_Start", "fade": 0.1, "loop": false, "on": { "land": "Move.Run" } } ] })");
    std::vector<std::string> played;
    int gameEnters = 0;
    AnimationTarget target;
    target.play = [&played](const State& s) { played.push_back(s.anim + "/" + std::to_string(int(s.fade * 100))); };
    Hooks game;
    game.onEnter = [&gameEnters](StateMachine&, StateId) { ++gameEnters; };
    const Hooks hooks = animationHooks(target, game);
    StateMachine m(def, &hooks);
    m.start();
    m.send("jump");
    m.send("land");
    ASSERT_EQ(played.size(), 4u);
    EXPECT_EQ(played[0], "Locomotion/25"); // Walk has none: Move's keeps playing
    EXPECT_EQ(played[1], "Jump_Start/10");
    EXPECT_EQ(played[2], "Locomotion/25");
    EXPECT_EQ(played[3], "Run/20");
    EXPECT_EQ(gameEnters, 6); // root, Move, Walk, Jump, Move, Run: the game's own hook still runs
}

TEST(StateMachine, DescribeMarksTheActiveStates) {
    auto def = parse(R"({ "states": [ { "name": "A", "history": "shallow", "states": [ { "name": "A1" } ] }, { "name": "B" } ] })");
    StateMachine m(def);
    m.start();
    m.update(0.5f);
    const std::string text = m.describe();
    EXPECT_NE(text.find("* A (shallow history)  0.50 s"), std::string::npos) << text;
    EXPECT_NE(text.find("    * A1"), std::string::npos) << text;
    EXPECT_NE(text.find("    B"), std::string::npos) << text;
}

TEST(StateMachine, StopExitsEverythingAndStartBeginsAgain) {
    auto def = parse(R"({ "states": [ { "name": "A", "on": { "n": "B" } }, { "name": "B" } ] })");
    Recorder r;
    StateMachine m(def, &r.hooks);
    m.start();
    m.send("n");
    r.take();
    m.stop();
    EXPECT_EQ(r.take(), "-B -root");
    EXPECT_FALSE(m.started());
    EXPECT_FALSE(m.send("n"));
    m.start();
    EXPECT_EQ(m.activePath(), "A");
}
