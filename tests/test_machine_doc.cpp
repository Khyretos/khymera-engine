// MachineDoc (task 158-36): a state machine as a file the editor edits, checks and saves.
#include "TestEnv.h"
#include "khy/MachineDoc.h"

#include <gtest/gtest.h>

#include <filesystem>

using khy::editor::MachineDoc;

namespace {
std::string text(const MachineDoc& d, const char* key) { return d.spec().contains(key) ? d.spec()[key].dump() : std::string(); }
} // namespace

TEST(MachineDoc, ABlankMachineBuilds) {
    MachineDoc d = MachineDoc::blank("guard");
    std::string error;
    auto def = d.build(error);
    ASSERT_TRUE(def) << error;
    EXPECT_EQ(def->stateCount(), 2u); // the root and Idle
    EXPECT_FALSE(d.dirty());
}

TEST(MachineDoc, StatesAndTransitionsAreAddedAndTheMachineStillBuilds) {
    MachineDoc d = MachineDoc::blank("guard");
    EXPECT_EQ(d.addState("", "Patrol"), "");
    EXPECT_EQ(d.addState("", "Combat"), "");
    EXPECT_EQ(d.addState("Combat", "Attack"), "");
    EXPECT_EQ(d.addTransition("Patrol", "seePlayer", "Combat"), "");
    EXPECT_EQ(d.addTransition("Idle", "", "Patrol", 2.0f), "");
    std::string error;
    auto def = d.build(error);
    ASSERT_TRUE(def) << error;
    EXPECT_NE(def->find("Attack"), khy::fsm::kNoState);
    EXPECT_EQ(def->state(def->find("Combat")).kind, khy::fsm::Kind::Compound);
    EXPECT_EQ(d.transitionCount(), 2u);
    EXPECT_TRUE(d.dirty());
}

TEST(MachineDoc, ABadEditIsRefusedWithTheReasonAndChangesNothing) {
    MachineDoc d = MachineDoc::blank("m");
    const uint64_t before = d.revision();
    EXPECT_NE(d.addState("", "Idle"), "");                         // a name is unique
    EXPECT_NE(d.addState("", "a.b"), "");
    EXPECT_NE(d.addState("Nowhere", "X"), "");
    EXPECT_NE(d.addTransition("Idle", "go", "Nowhere"), "");
    EXPECT_NE(d.addTransition("Idle", "", "Idle"), "");           // neither an event nor a time
    EXPECT_NE(d.removeState("Idle"), "");                         // a machine keeps at least one state
    EXPECT_EQ(d.revision(), before);
    EXPECT_FALSE(d.dirty());
}

TEST(MachineDoc, RenamingFollowsEveryReference) {
    MachineDoc d = MachineDoc::blank("m");
    ASSERT_EQ(d.addState("", "B"), "");
    ASSERT_EQ(d.addTransition("Idle", "go", "B"), "");
    ASSERT_EQ(d.addTransition("*", "reset", "Idle"), "");
    ASSERT_EQ(d.setInitial("", "B"), "");
    ASSERT_EQ(d.renameState("B", "Run"), "");
    ASSERT_EQ(d.renameState("Idle", "Rest"), "");
    EXPECT_EQ(d.spec()["initial"], "Run");
    EXPECT_EQ(d.spec()["transitions"][0]["from"], "Rest");
    EXPECT_EQ(d.spec()["transitions"][0]["to"], "Run");
    EXPECT_EQ(d.spec()["transitions"][1]["to"], "Rest");
    EXPECT_NE(d.renameState("Run", "Rest"), ""); // taken
}

TEST(MachineDoc, RemovingAStateTakesItsChildrenAndItsTransitionsWithIt) {
    MachineDoc d = MachineDoc::blank("m");
    ASSERT_EQ(d.addState("", "Combat"), "");
    ASSERT_EQ(d.addState("Combat", "Attack"), "");
    ASSERT_EQ(d.addTransition("Idle", "fight", "Attack"), "");
    ASSERT_EQ(d.addTransition("Idle", "other", "Combat"), "");
    ASSERT_EQ(d.removeState("Combat"), "");
    std::string error;
    ASSERT_TRUE(d.build(error)) << error;
    EXPECT_EQ(d.transitionCount(), 0u);
    EXPECT_EQ(text(d, "initial"), "");
}

TEST(MachineDoc, AnimationAndParallelAreSet) {
    MachineDoc d = MachineDoc::blank("m");
    ASSERT_EQ(d.setAnim("Idle", "Breathe", 0.3f, 1.5f, false), "");
    std::string error;
    auto def = d.build(error);
    ASSERT_TRUE(def) << error;
    const khy::fsm::State& s = def->state(def->find("Idle"));
    EXPECT_EQ(s.anim, "Breathe");
    EXPECT_FLOAT_EQ(s.fade, 0.3f);
    EXPECT_FLOAT_EQ(s.speed, 1.5f);
    EXPECT_FALSE(s.loop);
    ASSERT_EQ(d.setAnim("Idle", ""), "");
    EXPECT_TRUE(def = d.build(error));
    EXPECT_TRUE(def->state(def->find("Idle")).anim.empty());
    ASSERT_EQ(d.addState("", "Body"), "");
    ASSERT_EQ(d.addState("Body", "Arms"), "");
    ASSERT_EQ(d.addState("Body", "Legs"), "");
    ASSERT_EQ(d.setParallel("Body", true), "");
    def = d.build(error);
    ASSERT_TRUE(def) << error;
    EXPECT_EQ(def->state(def->find("Body")).kind, khy::fsm::Kind::Parallel);
}

TEST(MachineDoc, UndoAndRedoWalkTheEdits) {
    MachineDoc d = MachineDoc::blank("m");
    ASSERT_EQ(d.addState("", "A"), "");
    ASSERT_EQ(d.addState("", "B"), "");
    EXPECT_EQ(d.spec()["states"].size(), 3u);
    d.undo();
    EXPECT_EQ(d.spec()["states"].size(), 2u);
    d.undo();
    EXPECT_EQ(d.spec()["states"].size(), 1u);
    EXPECT_FALSE(d.canUndo());
    d.redo();
    d.redo();
    EXPECT_EQ(d.spec()["states"].size(), 3u);
    EXPECT_FALSE(d.canRedo());
    ASSERT_EQ(d.addState("", "C"), ""); // a new edit drops the redo list
    d.undo();
    EXPECT_TRUE(d.canRedo());
}

TEST(MachineDoc, SavesAndLoadsTheSameMachine) {
    MachineDoc d = MachineDoc::blank("guard");
    ASSERT_EQ(d.addState("", "Patrol"), "");
    ASSERT_EQ(d.addTransition("Idle", "go", "Patrol"), "");
    ASSERT_EQ(d.setAnim("Patrol", "Walk"), "");
    const std::string path = (khy_test::tempRoot() / "khy_machine_doc_test.fsm.json").string();
    std::string error;
    ASSERT_TRUE(d.save(path, error)) << error;
    EXPECT_FALSE(d.dirty());
    MachineDoc back;
    ASSERT_TRUE(MachineDoc::load(path, back, error)) << error;
    EXPECT_EQ(back.spec(), d.spec());
    EXPECT_EQ(back.name(), "guard");
    std::filesystem::remove(path);
}

TEST(MachineDoc, ABrokenFileIsReportedNotLoaded) {
    MachineDoc d;
    std::string error;
    EXPECT_FALSE(MachineDoc::parse("{ nope", d, error));
    EXPECT_FALSE(error.empty());
    EXPECT_FALSE(MachineDoc::parse(R"({"states":[{"name":"A","on":{"go":"Missing"}}]})", d, error));
    EXPECT_NE(error.find("Missing"), std::string::npos) << error;
    EXPECT_FALSE(MachineDoc::load("/no/such/file.json", d, error));
}

TEST(MachineDoc, AHandWrittenMachineIsReadInTheFlatForm) {
    MachineDoc d;
    std::string error;
    ASSERT_TRUE(MachineDoc::parse(R"({"name":"g","states":[{"name":"Patrol","on":{"see":"Combat"}},{"name":"Combat"}]})", d, error)) << error;
    ASSERT_EQ(d.transitionCount(), 1u);
    EXPECT_EQ(d.spec()["transitions"][0]["from"], "Patrol");
    EXPECT_EQ(d.spec()["transitions"][0]["to"], "Combat");
    ASSERT_EQ(d.setTransitionEvent(0, "spot"), "");
    ASSERT_EQ(d.removeTransition(0), "");
    EXPECT_EQ(d.transitionCount(), 0u);
}

// Task 158-36b: conditions on arrows, tags, drag-to-link.

TEST(MachineDoc, AnArrowGetsACompareAndTheMachineRunsIt) {
    MachineDoc d = MachineDoc::blank("g");
    ASSERT_EQ(d.addState("", "Hurt"), "");
    ASSERT_EQ(d.addTransition("Idle", "hit", "Hurt"), "");
    khy::editor::ArrowGuard g;
    g.key = "health";
    g.op = "<";
    g.value = "30";
    g.after = 0.5f;
    ASSERT_EQ(d.setTransitionGuard(0, g), "");
    const auto& t = d.spec()["transitions"][0];
    EXPECT_EQ(t["key"], "health");
    EXPECT_EQ(t["op"], "<");
    EXPECT_TRUE(t["value"].is_number()) << t.dump();
    EXPECT_FLOAT_EQ(t["after"].get<float>(), 0.5f);
    const khy::editor::ArrowGuard back = d.transitionGuard(0);
    EXPECT_EQ(back.key, "health");
    EXPECT_EQ(back.op, "<");
    EXPECT_EQ(back.value, "30");
    EXPECT_FLOAT_EQ(back.after, 0.5f);
    std::string error;
    auto def = d.build(error);
    ASSERT_TRUE(def) << error;
    EXPECT_EQ(def->transitions()[0].guard.key, "health");
    EXPECT_TRUE(def->transitions()[0].guard.hasOp);
}

TEST(MachineDoc, ValuesAreTypedAsTheyRead) {
    MachineDoc d = MachineDoc::blank("g");
    ASSERT_EQ(d.addState("", "B"), "");
    ASSERT_EQ(d.addTransition("Idle", "go", "B"), "");
    khy::editor::ArrowGuard g;
    g.key = "mode";
    g.op = "==";
    g.value = "angry";
    ASSERT_EQ(d.setTransitionGuard(0, g), "");
    EXPECT_EQ(d.spec()["transitions"][0]["value"], "angry");
    g.value = "true";
    ASSERT_EQ(d.setTransitionGuard(0, g), "");
    EXPECT_TRUE(d.spec()["transitions"][0]["value"].is_boolean());
    g.op.clear();
    g.value.clear();
    g.expected = false;
    ASSERT_EQ(d.setTransitionGuard(0, g), "");
    EXPECT_EQ(d.spec()["transitions"][0]["expected"], false);
    EXPECT_FALSE(d.spec()["transitions"][0].contains("value"));
    g = {};
    g.when = "lowHealth";
    g.internal = true;
    ASSERT_EQ(d.setTransitionGuard(0, g), "");
    EXPECT_EQ(d.spec()["transitions"][0]["when"], "lowHealth");
    EXPECT_FALSE(d.spec()["transitions"][0].contains("key"));
}

TEST(MachineDoc, ABadConditionIsRefusedAndChangesNothing) {
    MachineDoc d = MachineDoc::blank("g");
    ASSERT_EQ(d.addState("", "B"), "");
    ASSERT_EQ(d.addTransition("Idle", "go", "B"), "");
    const auto before = d.spec();
    khy::editor::ArrowGuard g;
    g.op = "<";
    g.value = "3";
    EXPECT_NE(d.setTransitionGuard(0, g), ""); // no key
    g.key = "hp";
    g.op = "<>";
    EXPECT_NE(d.setTransitionGuard(0, g), ""); // not an op
    g.op = ">";
    g.value.clear();
    EXPECT_NE(d.setTransitionGuard(0, g), ""); // nothing to compare with
    EXPECT_NE(d.setTransitionGuard(5, khy::editor::ArrowGuard{}), "");
    EXPECT_EQ(d.spec(), before);
}

TEST(MachineDoc, AnArrowWithoutAnEventNeedsACondition) {
    MachineDoc d = MachineDoc::blank("g");
    ASSERT_EQ(d.addState("", "B"), "");
    ASSERT_EQ(d.addTransition("Idle", "go", "B"), "");
    EXPECT_NE(d.setTransitionEvent(0, ""), "");
    khy::editor::ArrowGuard g;
    g.key = "ready";
    ASSERT_EQ(d.setTransitionGuard(0, g), "");
    ASSERT_EQ(d.setTransitionEvent(0, ""), "");
    EXPECT_FALSE(d.spec()["transitions"][0].contains("event"));
    EXPECT_NE(d.setTransitionGuard(0, khy::editor::ArrowGuard{}), ""); // would fire every step
    std::string error;
    auto def = d.build(error);
    ASSERT_TRUE(def) << error;
    EXPECT_EQ(def->transitions()[0].event, -1);
}

TEST(MachineDoc, LinkNamesTheEventAfterTheTarget) {
    MachineDoc d = MachineDoc::blank("g");
    ASSERT_EQ(d.addState("", "Patrol"), "");
    size_t at = 99;
    ASSERT_EQ(d.link("Idle", "Patrol", &at), "");
    EXPECT_EQ(at, 0u);
    EXPECT_EQ(d.spec()["transitions"][0]["event"], "patrol");
    ASSERT_EQ(d.link("Idle", "Patrol", &at), "");
    EXPECT_EQ(at, 1u);
    EXPECT_EQ(d.spec()["transitions"][1]["event"], "patrol2");
    ASSERT_EQ(d.link("Patrol", "Idle"), "");
    EXPECT_EQ(d.spec()["transitions"][2]["event"], "idle");
    EXPECT_NE(d.link("Idle", "Idle"), "");
    EXPECT_NE(d.link("Idle", "Nowhere"), "");
    EXPECT_EQ(d.transitionCount(), 3u);
}

TEST(MachineDoc, TagsAreSetRemovedAndUndone) {
    MachineDoc d = MachineDoc::blank("g");
    ASSERT_EQ(d.setTag("Idle", "ui", "menu"), "");
    EXPECT_EQ(d.spec()["states"][0]["tags"]["ui"], "menu");
    std::string error;
    auto def = d.build(error);
    ASSERT_TRUE(def) << error;
    EXPECT_EQ(def->state(def->find("Idle")).tags.at("ui"), "menu");
    ASSERT_EQ(d.setTag("Idle", "ui", ""), "");
    EXPECT_FALSE(d.spec()["states"][0].contains("tags"));
    d.undo();
    EXPECT_EQ(d.spec()["states"][0]["tags"]["ui"], "menu");
    EXPECT_NE(d.setTag("Idle", "", "x"), "");
    EXPECT_NE(d.setTag("Nobody", "ui", "x"), "");
}

// G158: a state's animation layer and behaviour tree are edits like the rest: checked, undoable, saved.
TEST(MachineDoc, LayersAndBehavioursAreEditsLikeTheRest) {
    MachineDoc d = MachineDoc::blank("g");
    ASSERT_EQ(d.addState("", "Aim"), "");
    khy::fsm::AnimLayerSpec arms;
    arms.index = 1;
    arms.mask = { "spine_01" };
    arms.weight = 0.75f;
    ASSERT_EQ(d.setLayer("Aim", arms), "");
    EXPECT_EQ(d.spec()["states"][1]["layer"]["index"], 1);
    EXPECT_EQ(d.layer("Aim").mask, (std::vector<std::string>{ "spine_01" }));
    EXPECT_FLOAT_EQ(d.layer("Aim").weight, 0.75f);
    khy::fsm::AnimLayerSpec plain;
    plain.index = 0;
    ASSERT_EQ(d.setLayer("Idle", plain), "");
    EXPECT_EQ(d.spec()["states"][0]["layer"], 0);
    // a layer has one owner: refused, nothing changed
    khy::fsm::AnimLayerSpec again;
    again.index = 1;
    EXPECT_NE(d.setLayer("Idle", again), "");
    EXPECT_EQ(d.spec()["states"][0]["layer"], 0);
    khy::fsm::AnimLayerSpec heavy = arms;
    heavy.weight = 1.5f;
    EXPECT_NE(d.setLayer("Aim", heavy), "");
    ASSERT_EQ(d.setBehaviour("Idle", "patrol"), "");
    EXPECT_EQ(d.spec()["states"][0]["behaviour"], "patrol");
    d.undo();
    EXPECT_FALSE(d.spec()["states"][0].contains("behaviour"));
    d.redo();
    ASSERT_EQ(d.setBehaviour("Idle", ""), "");
    EXPECT_FALSE(d.spec()["states"][0].contains("behaviour"));
    khy::fsm::AnimLayerSpec none;
    ASSERT_EQ(d.setLayer("Aim", none), "");
    EXPECT_FALSE(d.spec()["states"][1].contains("layer"));
    EXPECT_EQ(d.layer("Aim").index, -1);
}
