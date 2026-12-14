// The editor's Animation panel logic (khy/EditorAnim.h) and the live-object
// list games add their players to (khy/LiveWatch.h).
#include "khy/EditorAnim.h"
#include "khy/Animator.h"
#include "khy/LiveWatch.h"
#include "khy/StateMachine.h"

#include <gtest/gtest.h>
#include <glm/gtc/matrix_transform.hpp>

#include <cmath>
#include <memory>
#include <string>
#include <vector>

namespace {

// One bone, five one-second clips that hold a turn about Y.
khy::ModelData model() {
    khy::ModelData m;
    khy::ModelBone root;
    root.name = "root";
    m.bones.push_back(root);
    auto clip = [](const char* name, float duration) {
        khy::ModelAnimation a;
        a.name = name;
        a.duration = duration;
        a.sampleRate = 30.0f;
        const int n = static_cast<int>(std::lround(duration * 30.0f)) + 1;
        for (int f = 0; f < n; ++f) a.frames.push_back({ glm::mat4(1.0f) });
        return a;
    };
    m.animations.push_back(clip("Idle_Loop", 1.0f));
    m.animations.push_back(clip("Walk_Loop", 1.0f));
    m.animations.push_back(clip("Jog_Fwd_Loop", 1.0f));
    m.animations.push_back(clip("Punch_Jab", 0.5f));
    m.animations.push_back(clip("Walk_Back_Loop", 2.0f));
    return m;
}

const khy::editor::AnimRow* row(const std::vector<khy::editor::AnimRow>& rows, const std::string& label) {
    for (const auto& r : rows)
        if (r.label == label) return &r;
    return nullptr;
}

} // namespace

TEST(EditorAnim, RowsListLayersStatesAndMixerChildrenUnderTheirMixer) {
    const khy::ModelData m = model();
    khy::AnimationSet set(m);
    khy::AnimPlayer p(set);
    khy::AnimState* move = p.linearMixer("move", { { "Idle_Loop", 0.0f }, { "Walk_Loop", 1.4f }, { "Jog_Fwd_Loop", 3.0f } });
    ASSERT_NE(move, nullptr);
    move->setParameter(0.7f); // halfway from idle to walk
    khy::AnimPlay now;
    now.fade = 0.0f;
    p.play(*move, now);
    khy::AnimPlay upper;
    upper.layer = 1;
    upper.fade = 0.0f;
    khy::AnimState* jab = p.play("Punch_Jab", upper);
    ASSERT_NE(jab, nullptr);
    jab->addEvent(0.5f, "hit");
    p.layer(1).setWeight(0.5f);
    p.layer(1).additive = true;
    p.update(0.1f);

    const auto layers = khy::editor::animLayers(p);
    ASSERT_EQ(layers.size(), 2u);
    EXPECT_FLOAT_EQ(layers[1].weight, 0.5f);
    EXPECT_TRUE(layers[1].additive);
    EXPECT_EQ(layers[0].current, move->id());

    const auto rows = khy::editor::animRows(p);
    ASSERT_EQ(rows.size(), 5u); // move, its three children, the jab
    EXPECT_EQ(rows[0].label, "move");
    EXPECT_EQ(rows[0].kind, khy::AnimState::Kind::LinearMixer);
    EXPECT_EQ(rows[0].children, 3);
    EXPECT_TRUE(rows[0].current);
    for (int i = 1; i <= 3; ++i) {
        EXPECT_EQ(rows[size_t(i)].depth, 1);
        EXPECT_EQ(rows[size_t(i)].parent, move->id());
    }
    const auto* idle = row(rows, "Idle_Loop");
    const auto* walk = row(rows, "Walk_Loop");
    const auto* jog = row(rows, "Jog_Fwd_Loop");
    ASSERT_TRUE(idle && walk && jog);
    EXPECT_FLOAT_EQ(walk->threshold, 1.4f);
    EXPECT_NEAR(idle->mix, 0.5f, 0.01f);
    EXPECT_NEAR(walk->mix, 0.5f, 0.01f);
    EXPECT_NEAR(jog->mix, 0.0f, 1e-4f);
    EXPECT_NEAR(walk->shows, 0.5f, 0.01f); // the mixer is fully in, half of it is walk
    const auto* punch = row(rows, "Punch_Jab");
    ASSERT_NE(punch, nullptr);
    EXPECT_EQ(punch->layer, 1);
    EXPECT_EQ(punch->clip, "Punch_Jab");
    EXPECT_NEAR(punch->shows, 0.5f, 1e-4f); // its layer is at half
    ASSERT_EQ(punch->events.size(), 1u);
    EXPECT_FLOAT_EQ(punch->events[0], 0.5f);
    EXPECT_EQ(punch->eventNames[0], "hit");
    EXPECT_NEAR(punch->normalized, 0.2f, 0.01f); // 0.1 s of a 0.5 s clip
    EXPECT_STREQ(khy::editor::animKindName(khy::AnimState::Kind::Mixer2D), "2D mixer");
}

TEST(EditorAnim, AFadeShowsWhereTheWeightIsGoing) {
    const khy::ModelData m = model();
    khy::AnimationSet set(m);
    khy::AnimPlayer p(set);
    p.play("Idle_Loop", 0.0f);
    p.update(0.01f);
    p.play("Walk_Loop", 1.0f);
    p.update(0.25f);
    const auto rows = khy::editor::animRows(p);
    const auto* idle = row(rows, "Idle_Loop");
    const auto* walk = row(rows, "Walk_Loop");
    ASSERT_TRUE(idle && walk);
    EXPECT_TRUE(walk->fading);
    EXPECT_TRUE(walk->current);
    EXPECT_FALSE(idle->current);
    EXPECT_FLOAT_EQ(walk->target, 1.0f);
    EXPECT_FLOAT_EQ(idle->target, 0.0f);
    EXPECT_NEAR(walk->weight, 0.25f, 0.02f);
    EXPECT_NEAR(idle->weight, 0.75f, 0.02f);
}

TEST(EditorAnim, PlayerParametersAndTransitionsCanBeRead) {
    const khy::ModelData m = model();
    khy::AnimationSet set(m);
    khy::AnimPlayer p(set);
    p.setParameter("speed", 2.0f);
    p.setParameter("lean", -0.5f);
    khy::AnimState* move = p.linearMixer("move", { { "Idle_Loop", 0.0f }, { "Walk_Loop", 1.0f } });
    move->bindParameter("speed");
    khy::AnimTransition t;
    t.name = "walk";
    t.clip = "Walk_Loop";
    p.addTransition(t);
    EXPECT_EQ(p.parameters().size(), 2u);
    EXPECT_FLOAT_EQ(p.parameters().at("lean"), -0.5f);
    ASSERT_EQ(p.transitions().size(), 1u);
    EXPECT_EQ(p.transitions()[0].name, "walk");
    const auto ready = khy::editor::animRows(p); // nothing played yet: the mixer and its children wait, on no layer
    ASSERT_EQ(ready.size(), 3u);
    EXPECT_EQ(ready[0].label, "move");
    EXPECT_EQ(ready[0].layer, -1);
    EXPECT_FLOAT_EQ(ready[0].shows, 0.0f);
    EXPECT_EQ(ready[1].depth, 1);
    p.play(*move);
    p.update(0.01f);
    const auto after = khy::editor::animRows(p);
    ASSERT_EQ(after.size(), 3u); // now on layer 0, listed once
    EXPECT_EQ(after[0].layer, 0);
    EXPECT_EQ(after[0].parameter, "speed");
    ASSERT_EQ(move->thresholds().size(), 2u);
    EXPECT_FLOAT_EQ(move->thresholds()[1], 1.0f);
    const uint64_t n = p.updates();
    p.update(0.01f);
    EXPECT_EQ(p.updates(), n + 1);
}

TEST(EditorAnim, MixerAxisAndPlaneFitEveryChildAndTheParameter) {
    const khy::editor::AxisRange axis = khy::editor::mixerAxis({ 0.0f, 1.4f, 3.0f, 6.0f }, 7.0f);
    EXPECT_LT(axis.lo, 0.0f);
    EXPECT_GT(axis.hi, 7.0f);
    EXPECT_NEAR(axis.at(axis.value(0.3f)), 0.3f, 1e-5f);
    const khy::editor::AxisRange one = khy::editor::mixerAxis({ 2.0f }, 2.0f);
    EXPECT_LT(one.lo, 2.0f);
    EXPECT_GT(one.hi, 2.0f);

    const khy::editor::PlaneRange polar = khy::editor::mixerPlane({ { 0, 0 }, { 0, 2 }, { 1.5f, 0 }, { -1.5f, 0 } }, { 0.2f, -0.4f }, true);
    EXPECT_FLOAT_EQ(polar.lo.x, -polar.hi.x); // centred on 0
    EXPECT_FLOAT_EQ(polar.hi.x, polar.hi.y);  // square
    EXPECT_GE(polar.hi.y, 2.0f);
    const glm::vec2 mid = polar.at(glm::vec2(0.0f));
    EXPECT_NEAR(mid.x, 0.5f, 1e-5f);
    EXPECT_NEAR(mid.y, 0.5f, 1e-5f);
    const khy::editor::PlaneRange free = khy::editor::mixerPlane({ { 10, 10 }, { 12, 11 } }, { 11, 10 }, false);
    EXPECT_LE(free.lo.x, 10.0f);
    EXPECT_GE(free.hi.x, 12.0f);
    EXPECT_NEAR(free.hi.x - free.lo.x, free.hi.y - free.lo.y, 1e-4f);
}

TEST(EditorAnim, FindClipsMatchesEveryWordAnyCaseSortedByName) {
    const khy::ModelData m = model();
    khy::AnimationSet set(m);
    const auto walk = khy::editor::findClips(set, "walk loop");
    ASSERT_EQ(walk.size(), 2u);
    EXPECT_EQ(set.clipName(walk[0]), "Walk_Back_Loop");
    EXPECT_EQ(set.clipName(walk[1]), "Walk_Loop");
    EXPECT_EQ(khy::editor::findClips(set, "JAB").size(), 1u);
    EXPECT_EQ(khy::editor::findClips(set, "").size(), 5u);
    EXPECT_TRUE(khy::editor::findClips(set, "swim").empty());
}

TEST(EditorAnim, FindClipsLooksOnlyAtTheNameAfterTheRig) {
    // G839 (Windows dfa439c21): "a" kept Idle_Loop and ClimbUp_1m, whose full names start with the rig's "Armature|".
    // The fixture's five clips (model() above): Idle_Loop, Walk_Loop, Jog_Fwd_Loop, Punch_Jab, Walk_Back_Loop.
    khy::ModelData m = model();
    for (khy::ModelAnimation& a : m.animations) a.name = "Armature|" + a.name;
    khy::AnimationSet set(m);
    const auto a = khy::editor::findClips(set, "a");
    ASSERT_EQ(a.size(), 3u); // Punch_Jab, Walk_Back_Loop, Walk_Loop: the ones with an "a" of their own
    EXPECT_EQ(set.clipName(a[0]), "Armature|Punch_Jab");
    EXPECT_EQ(set.clipName(a[1]), "Armature|Walk_Back_Loop");
    EXPECT_EQ(set.clipName(a[2]), "Armature|Walk_Loop");
    EXPECT_EQ(khy::editor::findClips(set, "o").size(), 4u); // not Punch_Jab
    EXPECT_TRUE(khy::editor::findClips(set, "armature").empty());
    EXPECT_EQ(khy::editor::findClips(set, "walk loop").size(), 2u);
}

TEST(EditorAnim, EventLogKeepsTheNewestAndCountsItsOwnTime) {
    khy::editor::AnimEventLog log(3);
    std::vector<khy::AnimPlayer::Fired> fired = { { 1, "move", "step", false }, { 1, "move", "end", true } };
    log.feed(fired, 0.5);
    log.feed({}, 0.25);
    log.feed({ { 2, "jab", "hit", false }, { 2, "jab", "end", true } }, 0.25);
    ASSERT_EQ(log.entries().size(), 3u);
    EXPECT_EQ(log.entries().front().name, "end"); // the first "step" fell off
    EXPECT_DOUBLE_EQ(log.entries().front().time, 0.5);
    EXPECT_EQ(log.entries().back().key, "jab");
    EXPECT_DOUBLE_EQ(log.entries().back().time, 1.0);
    EXPECT_DOUBLE_EQ(log.now(), 1.0);
}

TEST(LiveWatch, PlayersAndMachinesComeAndGoByScope) {
    const khy::ModelData m = model();
    khy::AnimationSet set(m);
    khy::AnimPlayer a(set), b(set);
    auto def = std::make_shared<khy::fsm::Definition>();
    def->add("Idle");
    std::string error;
    ASSERT_TRUE(def->finalize(error)) << error;
    khy::fsm::StateMachine sm(def);
    const size_t players = khy::watch::players().size();
    const uint64_t gen = khy::watch::generation();
    {
        khy::watch::Scope scope;
        scope.watch("Hero", a, 7);
        scope.watch("Villain", b);
        scope.watch("Hero again", a, 7); // the same player: renamed, not added twice
        scope.watch("Brain", sm);
        ASSERT_EQ(khy::watch::players().size(), players + 2);
        EXPECT_EQ(khy::watch::players()[players].name, "Hero again");
        EXPECT_EQ(khy::watch::players()[players].instance, 7u);
        EXPECT_EQ(khy::watch::players()[players].player, &a);
        ASSERT_FALSE(khy::watch::machines().empty());
        EXPECT_EQ(khy::watch::machines().back().machine, &sm);
        EXPECT_GT(khy::watch::generation(), gen);
    }
    EXPECT_EQ(khy::watch::players().size(), players);
    for (const auto& w : khy::watch::machines()) EXPECT_NE(w.machine, &sm);
}

// A body's motion check (the Animation panel's Check motion switch) goes with its player.
TEST(LiveWatch, AMotionCheckIsFoundByItsPlayerAndGoesWithIt) {
    const khy::ModelData m = model();
    khy::AnimationSet set(m);
    khy::AnimPlayer a(set), b(set);
    bool on = false;
    {
        khy::watch::Scope scope;
        scope.watch("Hero", a);
        scope.watch("Villain", b);
        khy::watch::setMotionCheck(a, { [&] { return on; }, [&](bool v) { on = v; }, [&] { return std::string(on ? "FAIL: 3 frames" : "off"); } });
        ASSERT_NE(khy::watch::motionCheck(a), nullptr);
        EXPECT_EQ(khy::watch::motionCheck(b), nullptr) << "only the body that gives one has the switch";
        khy::watch::motionCheck(a)->set(true);
        EXPECT_TRUE(on);
        EXPECT_EQ(khy::watch::motionCheck(a)->report(), "FAIL: 3 frames");
        khy::watch::setMotionCheck(b, {}); // an empty one is none
        EXPECT_EQ(khy::watch::motionCheck(b), nullptr);
    }
    EXPECT_EQ(khy::watch::motionCheck(a), nullptr) << "taken off with the player";
}

// A game's own khy::Animator (the showcase character) is listed with the model
// it poses, so the editor's inspector can show what it plays (task 158-4).
TEST(LiveWatch, AnAnimatorIsListedWithItsModelAndItsStatesCanBeRead) {
    const khy::ModelData m = model();
    khy::AnimationSet set(m);
    khy::Animator anim(set);
    const int idle = anim.addClipState("Idle", set.find("Idle_Loop"));
    const int walk = anim.addClipState("Walk", set.find("Walk_Loop"), true, 1.5f);
    anim.play(walk, 0.0f);
    anim.setParameter(2.5f);
    anim.update(0.25f);
    const size_t before = khy::watch::animators().size();
    {
        khy::watch::Scope scope;
        scope.watch("Character", anim, 42);
        scope.watch("Character again", anim, 42); // renamed, not added twice
        ASSERT_EQ(khy::watch::animators().size(), before + 1);
        const khy::watch::AnimatorEntry& e = khy::watch::animators().back();
        EXPECT_EQ(e.name, "Character again");
        EXPECT_EQ(e.instance, 42u);
        ASSERT_EQ(e.animator, &anim);
        EXPECT_EQ(e.animator->stateCount(), 2);
        EXPECT_EQ(e.animator->stateName(idle), "Idle");
        EXPECT_EQ(e.animator->current(), walk);
        EXPECT_EQ(e.animator->clips().clipName(e.animator->stateClip(walk)), "Walk_Loop");
        EXPECT_FLOAT_EQ(e.animator->parameter(), 2.5f);
        EXPECT_GT(e.animator->stateTime(), 0.0f);
    }
    EXPECT_EQ(khy::watch::animators().size(), before);
}
