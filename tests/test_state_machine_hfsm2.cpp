// One machine through both state machines the engine has: khy::fsm (built
// from data, khy/StateMachine.h) and HFSM2 (compile time, third_party/hfsm2).
// They must agree on which states are active after every event. This file
// is also the example of using HFSM2 from engine or game C++.
#include "khy/StateMachine.h"

#include <hfsm2/machine.hpp>

#include <gtest/gtest.h>
#include <nlohmann/json.hpp>

#include <chrono>
#include <cstdio>
#include <memory>
#include <string>
#include <vector>

namespace {

// ---- HFSM2 -----------------------------------------------------------------
//
// root
//  ├ Patrol
//  ├ Combat (resumable)
//  │  ├ Attack
//  │  └ Defend
//  └ Body (orthogonal)
//     ├ Legs: Stand, Run
//     └ Arms: Empty, Aim

struct See {};
struct Block {};
struct Lost {};
struct Resume {};
struct Gear {};
struct Move {};
struct AimUp {};
struct Drop {};

using M = hfsm2::Machine;

#define S(s) struct s
using FSM = M::PeerRoot<S(Patrol),
                        M::Composite<S(Combat), S(Attack), S(Defend)>,
                        M::Orthogonal<S(Body),
                                      M::Composite<S(Legs), S(Stand), S(Run)>,
                                      M::Composite<S(Arms), S(Empty), S(Aim)>>>;
#undef S

struct Patrol : FSM::State {
    void react(const See&, EventControl& c) { c.changeTo<Attack>(); }
    void react(const Resume&, EventControl& c) { c.resume<Combat>(); }
    void react(const Gear&, EventControl& c) { c.changeTo<Body>(); }
    using FSM::State::react;
};
struct Combat : FSM::State {
    void react(const Lost&, EventControl& c) { c.changeTo<Patrol>(); }
    using FSM::State::react;
};
struct Attack : FSM::State {
    void react(const Block&, EventControl& c) { c.changeTo<Defend>(); }
    using FSM::State::react;
};
struct Defend : FSM::State {};
struct Body : FSM::State {
    void react(const Drop&, EventControl& c) { c.changeTo<Patrol>(); }
    using FSM::State::react;
};
struct Legs : FSM::State {};
struct Stand : FSM::State {
    void react(const Move&, EventControl& c) { c.changeTo<Run>(); }
    using FSM::State::react;
};
struct Run : FSM::State {};
struct Arms : FSM::State {};
struct Empty : FSM::State {
    void react(const AimUp&, EventControl& c) { c.changeTo<Aim>(); }
    using FSM::State::react;
};
struct Aim : FSM::State {};

// ---- khy::fsm, the same machine as data --------------------------------------

const char* kSpec = R"({ "states": [
    { "name": "Patrol", "on": { "see": "Combat.Attack", "resume": "Combat", "gear": "Body" } },
    { "name": "Combat", "history": "shallow", "on": { "lost": "Patrol" }, "states": [
        { "name": "Attack", "on": { "block": "Defend" } }, { "name": "Defend" } ] },
    { "name": "Body", "parallel": true, "on": { "drop": "Patrol" }, "states": [
        { "name": "Legs", "states": [ { "name": "Stand", "on": { "move": "Run" } }, { "name": "Run" } ] },
        { "name": "Arms", "states": [ { "name": "Empty", "on": { "aim": "Aim" } }, { "name": "Aim" } ] } ] } ] })";

// Which of the named states each machine has active, as one text.
std::string activeHfsm(const FSM::Instance& m) {
    std::string out;
    auto add = [&out](bool on, const char* name) {
        if (on) out += std::string(out.empty() ? "" : " ") + name;
    };
    add(m.isActive<Patrol>(), "Patrol");
    add(m.isActive<Combat>(), "Combat");
    add(m.isActive<Attack>(), "Attack");
    add(m.isActive<Defend>(), "Defend");
    add(m.isActive<Body>(), "Body");
    add(m.isActive<Legs>(), "Legs");
    add(m.isActive<Stand>(), "Stand");
    add(m.isActive<Run>(), "Run");
    add(m.isActive<Arms>(), "Arms");
    add(m.isActive<Empty>(), "Empty");
    add(m.isActive<Aim>(), "Aim");
    return out;
}

std::string activeKhy(const khy::fsm::StateMachine& m) {
    std::string out;
    for (const char* name : { "Patrol", "Combat", "Attack", "Defend", "Body", "Legs", "Stand", "Run", "Arms", "Empty", "Aim" })
        if (m.isIn(name)) out += std::string(out.empty() ? "" : " ") + name;
    return out;
}

void sendHfsm(FSM::Instance& m, const std::string& e) {
    if (e == "see") m.react(See{});
    else if (e == "block") m.react(Block{});
    else if (e == "lost") m.react(Lost{});
    else if (e == "resume") m.react(Resume{});
    else if (e == "gear") m.react(Gear{});
    else if (e == "move") m.react(Move{});
    else if (e == "aim") m.react(AimUp{});
    else if (e == "drop") m.react(Drop{});
}

} // namespace

TEST(StateMachineHfsm2, BothMachinesAgreeOnEveryStep) {
    std::string error;
    auto def = khy::fsm::Definition::fromJson(nlohmann::json::parse(kSpec), error);
    ASSERT_TRUE(def) << error;
    khy::fsm::StateMachine ours(def);
    ours.start();
    FSM::Instance theirs;

    ASSERT_EQ(activeKhy(ours), activeHfsm(theirs));
    EXPECT_EQ(activeKhy(ours), "Patrol");
    const std::vector<std::pair<std::string, std::string>> steps = {
        { "see", "Combat Attack" },   { "block", "Combat Defend" }, { "lost", "Patrol" },
        { "resume", "Combat Defend" }, // history: back to Defend
        { "lost", "Patrol" },         { "see", "Combat Attack" },   { "block", "Combat Defend" },
        { "see", "Combat Defend" },   // nothing in Combat listens to "see"
        { "lost", "Patrol" },         { "gear", "Body Legs Stand Arms Empty" },
        { "move", "Body Legs Run Arms Empty" }, { "aim", "Body Legs Run Arms Aim" },
        { "drop", "Patrol" },         { "gear", "Body Legs Stand Arms Empty" },
    };
    for (const auto& [event, expected] : steps) {
        ours.send(event);
        sendHfsm(theirs, event);
        EXPECT_EQ(activeHfsm(theirs), expected) << "HFSM2 after " << event;
        EXPECT_EQ(activeKhy(ours), expected) << "khy::fsm after " << event;
    }
}

TEST(StateMachineHfsm2, CostPerEvent) {
    // Not a pass/fail speed test (Debug builds, shared CI machines): it
    // prints both numbers so a Release run can compare them.
    std::string error;
    auto def = khy::fsm::Definition::fromJson(nlohmann::json::parse(kSpec), error);
    ASSERT_TRUE(def) << error;
    khy::fsm::StateMachine ours(def);
    ours.start();
    FSM::Instance theirs;
    const int see = def->findEvent("see"), block = def->findEvent("block"), lost = def->findEvent("lost");
    constexpr int kRounds = 20000;
    using Clock = std::chrono::steady_clock;
    const auto t0 = Clock::now();
    for (int i = 0; i < kRounds; ++i) {
        ours.send(see);
        ours.send(block);
        ours.send(lost);
    }
    const auto t1 = Clock::now();
    for (int i = 0; i < kRounds; ++i) {
        theirs.react(See{});
        theirs.react(Block{});
        theirs.react(Lost{});
    }
    const auto t2 = Clock::now();
    const double ns = 1e9 / (3.0 * kRounds);
    std::printf("[ cost     ] per event: khy::fsm %.0f ns, HFSM2 %.0f ns\n", std::chrono::duration<double>(t1 - t0).count() * ns,
                std::chrono::duration<double>(t2 - t1).count() * ns);
    EXPECT_EQ(activeKhy(ours), "Patrol");
    EXPECT_EQ(activeHfsm(theirs), "Patrol");
}
