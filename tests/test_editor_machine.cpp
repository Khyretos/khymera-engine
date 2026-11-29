// The editor's State Machine panel logic (khy/EditorMachine.h) and the
// listing and driving of script machines it uses (ScriptStateMachine::machines, send, go).
#include "khy/EditorMachine.h"
#include "khy/ScriptStateMachine.h"
#include "khy/ScriptVM.h"

#include <gtest/gtest.h>
#include "khy/LuaAux.h"
#include <lua.h>
#include <nlohmann/json.hpp>

#include <cmath>
#include <memory>
#include <string>
#include <vector>

using khy::editor::MachineArrow;
using khy::fsm::Definition;
using khy::fsm::StateId;

namespace {

std::shared_ptr<Definition> parse(const char* text) {
    std::string error;
    auto def = Definition::fromJson(nlohmann::json::parse(text), error);
    EXPECT_TRUE(def) << error;
    return def;
}

float width(const std::string& s) { return float(s.size()) * 8.0f; } // 8 units a character
constexpr float kLine = 16.0f;

// The guard of docs/cookbook/recipes/guard_states.lua, as JSON.
const char* kGuard = R"({ "name": "guard", "states": [
    { "name": "Patrol", "history": "shallow", "always": [ { "to": "Chase", "when": "playerNear" } ],
      "states": [ { "name": "Walk", "on": { "arrived": "Wait" } }, { "name": "Wait", "after": 1, "go": "Walk" } ] },
    { "name": "Chase", "anim": "Run", "always": [ { "to": "Search", "when": "playerGone" } ] },
    { "name": "Search", "after": 3, "go": "Patrol", "always": [ { "to": "Chase", "when": "playerNear" } ] },
    { "name": "Stunned", "always": [ { "pop": true, "after": 1.5 } ] } ],
  "transitions": [ { "from": "*", "event": "stun", "push": "Stunned" } ] })";

bool inside(const khy::editor::StateBox& outer, const khy::editor::StateBox& inner) {
    return inner.pos.x >= outer.pos.x && inner.pos.y >= outer.pos.y + outer.header && inner.pos.x + inner.size.x <= outer.pos.x + outer.size.x &&
           inner.pos.y + inner.size.y <= outer.pos.y + outer.size.y;
}

bool overlap(const khy::editor::StateBox& a, const khy::editor::StateBox& b) {
    return a.pos.x < b.pos.x + b.size.x && b.pos.x < a.pos.x + a.size.x && a.pos.y < b.pos.y + b.size.y && b.pos.y < a.pos.y + a.size.y;
}

bool onEdge(const khy::editor::StateBox& b, glm::vec2 p) {
    const float e = 0.01f;
    const bool inX = p.x >= b.pos.x - e && p.x <= b.pos.x + b.size.x + e, inY = p.y >= b.pos.y - e && p.y <= b.pos.y + b.size.y + e;
    const bool edgeX = std::abs(p.x - b.pos.x) < e || std::abs(p.x - b.pos.x - b.size.x) < e;
    const bool edgeY = std::abs(p.y - b.pos.y) < e || std::abs(p.y - b.pos.y - b.size.y) < e;
    return inX && inY && (edgeX || edgeY);
}

} // namespace

TEST(EditorMachine, ChildrenSitInsideTheirParentWithoutOverlapping) {
    auto def = parse(kGuard);
    const auto layout = khy::editor::layoutMachine(*def, width, kLine);
    ASSERT_EQ(layout.boxes.size(), def->stateCount());
    const StateId patrol = def->find("Patrol"), walk = def->find("Walk"), wait = def->find("Wait");
    const StateId chase = def->find("Chase"), search = def->find("Search"), stunned = def->find("Stunned");
    const auto& root = layout.boxes[0];
    EXPECT_EQ(root.pos, glm::vec2(0.0f));
    EXPECT_EQ(root.size, layout.size);
    EXPECT_FLOAT_EQ(root.header, 0.0f);
    EXPECT_GT(layout.boxes[size_t(patrol)].header, 0.0f); // a compound state has a title band
    EXPECT_FLOAT_EQ(layout.boxes[size_t(walk)].header, 0.0f);
    for (StateId s : { patrol, chase, search, stunned }) EXPECT_TRUE(inside(root, layout.boxes[size_t(s)])) << def->state(s).name;
    for (StateId s : { walk, wait }) EXPECT_TRUE(inside(layout.boxes[size_t(patrol)], layout.boxes[size_t(s)])) << def->state(s).name;
    const std::vector<StateId> top = { patrol, chase, search, stunned };
    for (size_t i = 0; i < top.size(); ++i)
        for (size_t j = i + 1; j < top.size(); ++j) EXPECT_FALSE(overlap(layout.boxes[size_t(top[i])], layout.boxes[size_t(top[j])]));
    EXPECT_FALSE(overlap(layout.boxes[size_t(walk)], layout.boxes[size_t(wait)]));
    // A leaf is wide enough for its name and its clip.
    EXPECT_GE(layout.boxes[size_t(chase)].size.x, width("Chase") + kLine);
    EXPECT_GE(layout.boxes[size_t(walk)].size.x, kLine * 6.0f);
    // The deepest box under a point.
    EXPECT_EQ(khy::editor::stateAt(layout, *def, layout.boxes[size_t(wait)].centre()), wait);
    const auto& p = layout.boxes[size_t(patrol)];
    EXPECT_EQ(khy::editor::stateAt(layout, *def, p.pos + glm::vec2(2.0f, 2.0f)), patrol);
    EXPECT_EQ(khy::editor::stateAt(layout, *def, glm::vec2(1.0f, 1.0f)), khy::fsm::kRoot);
    EXPECT_EQ(khy::editor::stateAt(layout, *def, glm::vec2(-5.0f, 1.0f)), khy::fsm::kNoState);
}

TEST(EditorMachine, ParallelRegionsSitSideBySide) {
    auto def = parse(R"({ "states": [ { "name": "Body", "parallel": true, "states": [
        { "name": "Legs", "states": [ { "name": "Stand" }, { "name": "Run" } ] },
        { "name": "Arms", "states": [ { "name": "Rest" }, { "name": "Aim" } ] } ] } ] })");
    const auto layout = khy::editor::layoutMachine(*def, width, kLine);
    const auto& legs = layout.boxes[size_t(def->find("Legs"))];
    const auto& arms = layout.boxes[size_t(def->find("Arms"))];
    EXPECT_FLOAT_EQ(legs.pos.y, arms.pos.y);
    EXPECT_LT(legs.pos.x + legs.size.x, arms.pos.x);
    EXPECT_TRUE(inside(layout.boxes[size_t(def->find("Body"))], legs));
}

TEST(EditorMachine, ManyChildrenWrapIntoAGrid) {
    std::string spec = R"({ "states": [ )";
    for (int i = 0; i < 8; ++i) spec += std::string(i ? "," : "") + "{ \"name\": \"S" + std::to_string(i) + "\" }";
    spec += "] }";
    auto def = parse(spec.c_str());
    const auto layout = khy::editor::layoutMachine(*def, width, kLine);
    // 8 children: 4 columns, 2 rows (wider than tall, like the bottom panel).
    EXPECT_FLOAT_EQ(layout.boxes[size_t(def->find("S0"))].pos.y, layout.boxes[size_t(def->find("S3"))].pos.y);
    EXPECT_GT(layout.boxes[size_t(def->find("S4"))].pos.y, layout.boxes[size_t(def->find("S0"))].pos.y);
    EXPECT_GT(layout.size.x, layout.size.y);
}

TEST(EditorMachine, ArrowsLeaveAndEnterOnTheBoxEdges) {
    auto def = parse(kGuard);
    const auto layout = khy::editor::layoutMachine(*def, width, kLine);
    const auto arrows = khy::editor::machineArrows(*def, layout);
    ASSERT_EQ(arrows.size(), def->transitions().size());
    int lines = 0, anywhere = 0, pops = 0;
    for (const MachineArrow& a : arrows) {
        const khy::fsm::Transition& t = def->transitions()[size_t(a.transition)];
        switch (a.shape) {
        case MachineArrow::Shape::Line:
            ++lines;
            if (!def->isAncestor(t.from, t.to) && !def->isAncestor(t.to, t.from)) {
                EXPECT_TRUE(onEdge(layout.boxes[size_t(t.from)], a.a)) << khy::editor::transitionLabel(*def, t);
                EXPECT_TRUE(onEdge(layout.boxes[size_t(t.to)], a.b)) << khy::editor::transitionLabel(*def, t);
            }
            break;
        case MachineArrow::Shape::Anywhere:
            ++anywhere;
            EXPECT_EQ(t.to, def->find("Stunned"));
            EXPECT_FLOAT_EQ(a.b.y, layout.boxes[size_t(t.to)].pos.y); // into its top
            EXPECT_LT(a.a.y, a.b.y);
            break;
        case MachineArrow::Shape::Pop:
            ++pops;
            EXPECT_EQ(t.from, def->find("Stunned"));
            EXPECT_GT(a.b.x, a.a.x);
            break;
        case MachineArrow::Shape::Self: break;
        }
    }
    // Search -> Patrol would cross Chase (Patrol, Chase, Search sit in a row): it bends around it.
    bool bent = false;
    for (const MachineArrow& a : arrows) {
        const auto& t = def->transitions()[size_t(a.transition)];
        if (t.from == def->find("Search") && t.to == def->find("Patrol")) {
            bent = glm::length(a.bend) > 0.0f;
            const glm::vec2 c = khy::editor::bendControl(a);
            EXPECT_FALSE(layout.boxes[size_t(def->find("Chase"))].contains(0.25f * a.a + 0.5f * c + 0.25f * a.b));
            EXPECT_LT(khy::editor::arrowDistance(a, a.label), 0.5f);
        }
    }
    EXPECT_TRUE(bent);
    EXPECT_EQ(anywhere, 1);
    EXPECT_EQ(pops, 1);
    EXPECT_EQ(lines, int(arrows.size()) - 2);
    // Chase -> Search and Search -> Chase run side by side, not on top of each other.
    const StateId chase = def->find("Chase"), search = def->find("Search");
    const MachineArrow *there = nullptr, *back = nullptr;
    for (const MachineArrow& a : arrows) {
        const auto& t = def->transitions()[size_t(a.transition)];
        if (t.from == chase && t.to == search) there = &a;
        if (t.from == search && t.to == chase) back = &a;
    }
    ASSERT_TRUE(there && back);
    EXPECT_GT(glm::length((there->a + there->b) * 0.5f - (back->a + back->b) * 0.5f), kLine);
    EXPECT_LT(khy::editor::arrowDistance(*there, (there->a + there->b) * 0.5f), 0.01f);
    EXPECT_GT(khy::editor::arrowDistance(*there, (back->a + back->b) * 0.5f), kLine * 0.5f);
}

TEST(EditorMachine, SelfLoopsSitOnTheCornerAndCanBeHit) {
    auto def = parse(R"({ "states": [ { "name": "Combat", "on": { "reset": "Combat" } }, { "name": "Idle" } ] })");
    const auto layout = khy::editor::layoutMachine(*def, width, kLine);
    const auto arrows = khy::editor::machineArrows(*def, layout);
    ASSERT_EQ(arrows.size(), 1u);
    const MachineArrow& a = arrows[0];
    EXPECT_EQ(a.shape, MachineArrow::Shape::Self);
    const auto& box = layout.boxes[size_t(def->find("Combat"))];
    EXPECT_FLOAT_EQ(a.a.y, box.pos.y);
    EXPECT_FLOAT_EQ(a.b.x, box.pos.x + box.size.x);
    glm::vec2 c1, c2;
    khy::editor::selfLoopControls(a, c1, c2);
    const glm::vec2 mid = 0.125f * a.a + 0.375f * c1 + 0.375f * c2 + 0.125f * a.b; // the curve at t = 0.5
    EXPECT_LT(khy::editor::arrowDistance(a, mid), 1.0f);
    EXPECT_GT(khy::editor::arrowDistance(a, box.centre()), kLine);
}

TEST(EditorMachine, LabelsSayWhatATransitionWaitsFor) {
    auto def = parse(R"({ "states": [
        { "name": "Fight", "always": [ { "to": "Flee", "key": "hp", "op": "<", "value": 30 } ],
          "on": { "taunt": [ { "to": "Rage", "when": "angry" }, { "to": "Ignore" } ] } },
        { "name": "Flee", "always": [ { "to": "Fight", "key": "safe" } ] },
        { "name": "Rage", "after": 2, "go": "Fight" }, { "name": "Ignore" } ] })");
    std::vector<std::string> labels;
    std::vector<int> kinds;
    for (const auto& t : def->transitions()) {
        labels.push_back(khy::editor::transitionLabel(*def, t));
        kinds.push_back(khy::editor::transitionKind(t));
    }
    auto has = [&](const std::string& s) {
        for (size_t i = 0; i < labels.size(); ++i)
            if (labels[i] == s) return int(i);
        return -1;
    };
    ASSERT_GE(has("when hp < 30"), 0) << ::testing::PrintToString(labels);
    EXPECT_EQ(kinds[size_t(has("when hp < 30"))], 1);
    ASSERT_GE(has("taunt if angry"), 0) << ::testing::PrintToString(labels);
    EXPECT_EQ(kinds[size_t(has("taunt if angry"))], 0);
    EXPECT_GE(has("taunt"), 0);
    EXPECT_GE(has("when safe"), 0);
    ASSERT_GE(has("after 2 s"), 0) << ::testing::PrintToString(labels);
    EXPECT_EQ(kinds[size_t(has("after 2 s"))], 2);
}

TEST(EditorMachine, TheTransitionTakenIsFoundFromWhatChanged) {
    auto def = parse(kGuard);
    khy::fsm::StateMachine m(def);
    m.start();
    auto active = [&] {
        std::vector<uint8_t> v(def->stateCount());
        for (size_t i = 0; i < v.size(); ++i) v[i] = m.isActive(StateId(i)) ? 1 : 0;
        return v;
    };
    std::vector<uint8_t> before = active();
    m.send("arrived"); // Walk -> Wait
    std::vector<int> taken = khy::editor::transitionsTaken(*def, before, active());
    ASSERT_EQ(taken.size(), 1u);
    const auto& t = def->transitions()[size_t(taken[0])];
    EXPECT_EQ(t.from, def->find("Walk"));
    EXPECT_EQ(t.to, def->find("Wait"));
    before = active();
    m.send("stun"); // from anywhere into Stunned
    taken = khy::editor::transitionsTaken(*def, before, active());
    ASSERT_EQ(taken.size(), 1u);
    EXPECT_EQ(def->transitions()[size_t(taken[0])].from, khy::fsm::kRoot);
    before = active();
    m.update(2.0f); // 1.5 s later it pops back
    taken = khy::editor::transitionsTaken(*def, before, active());
    bool popped = false;
    for (int i : taken) popped = popped || def->transitions()[size_t(i)].op == khy::fsm::Op::Pop;
    EXPECT_TRUE(popped);
    EXPECT_TRUE(khy::editor::transitionsTaken(*def, active(), active()).empty());
}

TEST(EditorMachine, ScriptMachinesAreListedAndCanBeDrivenFromOutsideLua) {
    khy::ScriptVM vm;
    khy::ScriptStateMachine fsm;
    fsm.bind(vm);
    ASSERT_TRUE(vm.runString(R"(
        entered = ""
        fsm.define("door", { states = {
            { name = "Shut", on = { open = "Open" } },
            { name = "Open", on = { close = "Shut" }, enter = function(m, s) entered = entered .. s end } } })
        a = fsm.create("door", { thing = 5 })
        b = fsm.create({ states = { { name = "Only" } } })
    )", "doors.lua"));
    const auto list = fsm.machines();
    ASSERT_EQ(list.size(), 2u);
    EXPECT_EQ(list[0].definition, "door");
    EXPECT_EQ(list[0].source, "doors.lua");
    EXPECT_EQ(list[0].thing, 5);
    ASSERT_NE(list[0].machine, nullptr);
    EXPECT_TRUE(list[0].machine->isIn("Shut"));
    EXPECT_EQ(list[1].definition, "");

    bool taken = false;
    std::string error;
    EXPECT_TRUE(fsm.send(list[0].id, "open", &taken, &error)) << error;
    EXPECT_TRUE(taken);
    EXPECT_TRUE(list[0].machine->isIn("Open"));
    EXPECT_TRUE(fsm.send(list[0].id, "nothing", &taken, &error));
    EXPECT_FALSE(taken);
    EXPECT_TRUE(fsm.go(list[0].id, "Shut", &error)) << error;
    EXPECT_TRUE(list[0].machine->isIn("Shut"));
    EXPECT_TRUE(fsm.go(list[0].id, "Open", &error)) << error;
    vm.pushEnv("doors.lua");
    lua_getfield(vm.state(), -1, "entered");
    const std::string entered = lua_isstring(vm.state(), -1) ? lua_tostring(vm.state(), -1) : "";
    lua_pop(vm.state(), 2);
    EXPECT_EQ(entered, "OpenOpen"); // its Lua enter ran both times, as from a script
    EXPECT_FALSE(fsm.go(list[0].id, "Ajar", &error));
    EXPECT_NE(error.find("Ajar"), std::string::npos);
    EXPECT_FALSE(fsm.send(999, "open", nullptr, &error));
}
