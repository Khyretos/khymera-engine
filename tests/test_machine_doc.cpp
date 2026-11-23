// MachineDoc (task 158-36): a state machine as a file the editor edits, checks and saves.
#include "kke/MachineDoc.h"

#include <gtest/gtest.h>

#include <filesystem>

using kke::editor::MachineDoc;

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
    EXPECT_NE(def->find("Attack"), kke::fsm::kNoState);
    EXPECT_EQ(def->state(def->find("Combat")).kind, kke::fsm::Kind::Compound);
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
    const kke::fsm::State& s = def->state(def->find("Idle"));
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
    EXPECT_EQ(def->state(def->find("Body")).kind, kke::fsm::Kind::Parallel);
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
    const std::string path = (std::filesystem::temp_directory_path() / "kke_machine_doc_test.fsm.json").string();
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
