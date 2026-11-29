#include "khy/AnimPlayer.h"
#include "khy/Steps.h"

#include <gtest/gtest.h>
#include <cmath>
#include <glm/gtc/matrix_transform.hpp>

namespace {

// Two bones (root, and "arm" under it). Clips turn both about Y: constant
// angles, a 0 -> 90 degree sweep, and one that walks the root forward.
khy::ModelData model() {
    khy::ModelData m;
    khy::ModelBone root;
    root.name = "root";
    m.bones.push_back(root);
    khy::ModelBone arm;
    arm.name = "arm";
    arm.parent = 0;
    m.bones.push_back(arm);
    auto clip = [](const char* name, float duration, auto degreesAt, auto forwardAt) {
        khy::ModelAnimation a;
        a.name = name;
        a.duration = duration;
        a.sampleRate = 30.0f;
        const int n = static_cast<int>(std::lround(duration * 30.0f)) + 1;
        for (int f = 0; f < n; ++f) {
            const float t = static_cast<float>(f) / 30.0f;
            const glm::mat4 r = glm::rotate(glm::mat4(1.0f), glm::radians(degreesAt(t)), glm::vec3(0, 1, 0));
            a.frames.push_back({glm::translate(glm::mat4(1.0f), glm::vec3(0, 0, forwardAt(t))) * r, r});
        }
        return a;
    };
    auto zero = [](float) { return 0.0f; };
    m.animations.push_back(clip("Idle_Loop", 1.0f, [](float) { return 0.0f; }, zero));
    m.animations.push_back(clip("Walk_Loop", 1.0f, [](float) { return 60.0f; }, zero));
    m.animations.push_back(clip("Sweep", 1.0f, [](float t) { return 90.0f * t; }, zero));
    m.animations.push_back(clip("Long_Loop", 2.0f, [](float) { return 30.0f; }, zero));
    m.animations.push_back(clip("Forward", 1.0f, [](float) { return 0.0f; }, [](float t) { return 2.0f * t; }));
    return m;
}

// The turn about Y (every clip here turns only about Y), past 90 degrees too.
float yaw(const khy::BoneTRS& b) { return glm::degrees(2.0f * std::atan2(b.r.y, b.r.w)); }

khy::AnimPlay fade(float seconds, khy::FadeMode mode = khy::FadeMode::FixedSpeed) {
    khy::AnimPlay p;
    p.fade = seconds;
    p.mode = mode;
    return p;
}

void run(khy::AnimPlayer& p, float seconds, float dt = 0.01f) {
    for ([[maybe_unused]] const float t : khy::stepsBelow<float>(0.0f, seconds - 1e-4f, dt)) p.update(dt);
}

} // namespace

TEST(AnimPlayer, PlaysClipsByNameAndReusesTheirStates) {
    const khy::ModelData m = model();
    khy::AnimationSet set(m);
    khy::AnimPlayer p(set);
    khy::AnimState* walk = p.play("Walk", 0.0f);
    ASSERT_NE(walk, nullptr);
    EXPECT_EQ(p.play("Walk", 0.0f), walk);
    EXPECT_EQ(p.play(1, fade(0.0f)), walk);
    EXPECT_EQ(p.stateCount(), 1u);
    EXPECT_EQ(p.play("Nope", 0.0f), nullptr);
    p.update(0.01f);
    EXPECT_NEAR(yaw(p.pose()[0]), 60.0f, 0.5f);
    EXPECT_EQ(p.layer(0).current(), walk);
}

TEST(AnimPlayer, FixedSpeedFadeCrossfadesAndAStateHalfInArrivesInHalfTheTime) {
    const khy::ModelData m = model();
    khy::AnimationSet set(m);
    khy::AnimPlayer p(set);
    khy::AnimState* idle = p.play("Idle", 0.0f);
    p.update(0.01f);
    khy::AnimState* walk = p.play("Walk", 1.0f);
    run(p, 0.5f);
    EXPECT_NEAR(walk->weight(), 0.5f, 0.02f);
    EXPECT_NEAR(idle->weight(), 0.5f, 0.02f);
    EXPECT_NEAR(yaw(p.pose()[0]), 30.0f, 1.5f);
    // Back to idle with the same fade: idle is half in, so half a second.
    p.play("Idle", 1.0f);
    run(p, 0.5f);
    EXPECT_NEAR(idle->weight(), 1.0f, 0.02f);
    EXPECT_NEAR(walk->weight(), 0.0f, 0.02f);
    p.update(0.01f);
    EXPECT_FALSE(walk->isPlaying()); // faded out = stopped, back at the start
    EXPECT_EQ(walk->time(), 0.0f);
}

TEST(AnimPlayer, FixedDurationAlwaysTakesTheWholeFade) {
    const khy::ModelData m = model();
    khy::AnimationSet set(m);
    khy::AnimPlayer p(set);
    khy::AnimState* idle = p.play("Idle", 0.0f);
    p.play("Walk", 1.0f);
    run(p, 0.5f);
    p.play("Idle", fade(1.0f, khy::FadeMode::FixedDuration));
    run(p, 0.5f);
    EXPECT_NEAR(idle->weight(), 0.75f, 0.03f);
    run(p, 0.5f);
    EXPECT_NEAR(idle->weight(), 1.0f, 0.01f);
}

TEST(AnimPlayer, FadeCurvesShapeTheFade) {
    EXPECT_FLOAT_EQ(khy::fadeCurve(khy::FadeCurve::Linear, 0.25f), 0.25f);
    EXPECT_LT(khy::fadeCurve(khy::FadeCurve::Smooth, 0.25f), 0.25f);
    EXPECT_FLOAT_EQ(khy::fadeCurve(khy::FadeCurve::Smooth, 0.5f), 0.5f);
    EXPECT_GT(khy::fadeCurve(khy::FadeCurve::EaseOut, 0.25f), 0.25f);
    khy::AnimFade f;
    f.start(1.0f, 1.0f, khy::FadeCurve::EaseIn);
    f.advance(0.5f);
    EXPECT_NEAR(f.weight, 0.25f, 1e-5f);
}

TEST(AnimPlayer, FromStartRestartsWhileACopyFadesOut) {
    const khy::ModelData m = model();
    khy::AnimationSet set(m);
    khy::AnimPlayer p(set);
    khy::AnimState* sweep = p.play("Sweep", 0.0f);
    run(p, 0.5f);
    EXPECT_NEAR(yaw(p.pose()[0]), 45.0f, 1.5f);
    p.play(*sweep, fade(0.2f, khy::FadeMode::FromStart));
    EXPECT_EQ(p.stateCount(), 2u); // the old run, still showing
    EXPECT_EQ(sweep->time(), 0.0f);
    EXPECT_EQ(sweep->weight(), 0.0f);
    p.update(0.1f);
    // Halfway: the copy (at ~0.6 s = 54 deg) and the restart (0.1 s = 9 deg) mix.
    EXPECT_NEAR(yaw(p.pose()[0]), 0.5f * 54.0f + 0.5f * 9.0f, 2.0f);
    run(p, 0.2f);
    EXPECT_EQ(p.stateCount(), 1u); // the copy faded out and went
    EXPECT_NEAR(sweep->weight(), 1.0f, 1e-5f);
    // A state with almost no weight restarts in place instead.
    p.play("Idle", 0.0f);
    p.play(*sweep, fade(0.2f, khy::FadeMode::FromStart));
    EXPECT_EQ(p.stateCount(), 2u); // idle + sweep: no copy
}

TEST(AnimPlayer, FromStartKeepsAtMostThreeCopies) {
    const khy::ModelData m = model();
    khy::AnimationSet set(m);
    khy::AnimPlayer p(set);
    khy::AnimState* sweep = p.play("Sweep", 0.0f);
    for (int i = 0; i < 8; ++i) {
        run(p, 0.1f);
        p.play(*sweep, fade(0.3f, khy::FadeMode::FromStart));
        EXPECT_LE(p.stateCount(), 4u);
    }
    EXPECT_LE(p.stateCount(), 4u);
}

TEST(AnimPlayer, NormalizedFadesScaleWithTheClipLength) {
    const khy::ModelData m = model();
    khy::AnimationSet set(m);
    khy::AnimPlayer p(set);
    p.play("Idle", 0.0f);
    khy::AnimState* lng = p.play("Long", fade(0.5f, khy::FadeMode::NormalizedDuration)); // half of 2 s
    run(p, 0.5f);
    EXPECT_NEAR(lng->weight(), 0.5f, 0.02f);
    run(p, 0.5f);
    EXPECT_NEAR(lng->weight(), 1.0f, 0.01f);
}

TEST(AnimPlayer, UpperLayerOverridesOnlyTheMaskedBones) {
    const khy::ModelData m = model();
    khy::AnimationSet set(m);
    khy::AnimPlayer p(set);
    p.play("Idle", 0.0f);
    p.layer(1).mask = {0.0f, 1.0f}; // the arm only
    khy::AnimPlay on1 = fade(0.0f);
    on1.layer = 1;
    p.play("Walk", on1);
    p.update(0.01f);
    EXPECT_NEAR(yaw(p.pose()[0]), 0.0f, 0.5f);
    EXPECT_NEAR(yaw(p.pose()[1]), 60.0f, 0.5f);
    // The layer's own weight fades it.
    p.layer(1).fadeTo(0.5f, 0.0f);
    p.update(0.01f);
    EXPECT_NEAR(yaw(p.pose()[1]), 30.0f, 0.5f);
    // Playing on the base layer leaves layer 1 alone.
    p.play("Long", 0.0f);
    p.update(0.01f);
    EXPECT_NEAR(yaw(p.pose()[0]), 30.0f, 0.5f);
    EXPECT_NEAR(yaw(p.pose()[1]), 45.0f, 0.5f);
    p.stop(1, 0.0f);
    p.update(0.01f);
    EXPECT_NEAR(yaw(p.pose()[1]), 30.0f, 0.5f);
}

TEST(AnimPlayer, AdditiveLayerAddsItsChangeFromTheFirstFrame) {
    const khy::ModelData m = model();
    khy::AnimationSet set(m);
    khy::AnimPlayer p(set);
    p.play("Walk", 0.0f);
    p.layer(1).additive = true;
    khy::AnimPlay on1 = fade(0.0f);
    on1.layer = 1;
    on1.loop = false;
    p.play("Sweep", on1);
    run(p, 0.5f);
    EXPECT_NEAR(yaw(p.pose()[0]), 60.0f + 45.0f, 2.0f);
    // A constant clip changes nothing against its own first frame...
    p.play("Long", on1);
    p.update(0.01f);
    EXPECT_NEAR(yaw(p.pose()[0]), 60.0f, 0.5f);
    // ...but adds all of itself against the rest pose.
    p.layer(1).additiveFromRest = true;
    p.update(0.01f);
    EXPECT_NEAR(yaw(p.pose()[0]), 90.0f, 0.5f);
}

TEST(AnimPlayer, LinearMixerFollowsABoundParameterAndCanBeSmoothed) {
    const khy::ModelData m = model();
    khy::AnimationSet set(m);
    khy::AnimPlayer p(set);
    khy::AnimState* move = p.linearMixer("move", {{"Walk", 2.0f}, {"Idle", 0.0f}}); // any order
    ASSERT_NE(move, nullptr);
    EXPECT_EQ(p.linearMixer("bad", {{"Nope", 0.0f}}), nullptr);
    move->bindParameter("speed");
    p.play(*move, fade(0.0f));
    p.setParameter("speed", 1.0f);
    p.update(0.01f);
    EXPECT_NEAR(yaw(p.pose()[0]), 30.0f, 0.5f);
    p.setParameter("speed", 9.0f);
    p.update(0.01f);
    EXPECT_NEAR(yaw(p.pose()[0]), 60.0f, 0.5f);
    EXPECT_NEAR(move->childWeight(1), 1.0f, 1e-5f);
    p.setParameter("speed", 0.0f);
    p.smoothParameter("speed", 2.0f, 10.0f);
    p.update(0.1f);
    EXPECT_GT(p.parameter("speed"), 1.0f);
    EXPECT_LT(p.parameter("speed"), 1.5f);
}

TEST(AnimPlayer, MixersSynchroniseTheirChildrenAndNest) {
    const khy::ModelData m = model();
    khy::AnimationSet set(m);
    khy::AnimPlayer p(set);
    khy::AnimState* mix = p.linearMixer("mix", {{"Walk", 0.0f}, {"Long", 1.0f}});
    mix->setParameter(0.5f);
    p.play(*mix, fade(0.0f));
    run(p, 0.3f);
    // 1 s and 2 s clips at equal weight: a 1.5 s mixer; both at the same phase.
    EXPECT_NEAR(mix->length(), 1.5f, 1e-4f);
    EXPECT_NEAR(mix->child(0)->normalizedTime(), mix->child(1)->normalizedTime(), 1e-5f);
    EXPECT_NEAR(mix->normalizedTime(), 0.3f / 1.5f, 1e-3f);
    // A child that keeps its own time.
    mix->setSynchronize(1, false);
    run(p, 0.3f);
    EXPECT_GT(std::abs(mix->child(0)->normalizedTime() - mix->child(1)->normalizedTime()), 0.01f);

    // A manual mixer holding a mixer.
    khy::AnimState* outer = p.manualMixer("outer", {"Idle"});
    khy::AnimState* inner = p.linearMixer("inner", {{"Walk", 0.0f}, {"Sweep", 1.0f}});
    ASSERT_EQ(p.addChild(*outer, *inner, 1.0f), 1);
    EXPECT_EQ(p.addChild(*inner, *outer, 1.0f), -1); // no loops
    EXPECT_EQ(p.play(*inner, fade(0.0f)), nullptr);  // a child plays inside its mixer
    outer->setChildWeight(0, 0.0f);
    p.play(*outer, fade(0.0f));
    p.update(0.01f);
    EXPECT_NEAR(yaw(p.pose()[0]), 60.0f, 0.5f);
    outer->setChildWeight(0, 1.0f); // half idle (0), half walk (60)
    p.update(0.01f);
    EXPECT_NEAR(yaw(p.pose()[0]), 30.0f, 0.5f);
    p.destroy(*outer);
    EXPECT_EQ(p.find("inner"), nullptr);
}

TEST(AnimPlayer, Mixer2DUsesTheSharedBlendSpaceWeights) {
    const khy::ModelData m = model();
    khy::AnimationSet set(m);
    khy::AnimPlayer p(set);
    khy::AnimState* mv = p.mixer2D("move", {{"Idle", {0, 0}}, {"Walk", {0, 1}}, {"Long", {1, 0}}});
    ASSERT_NE(mv, nullptr);
    mv->bindParameter("x", "y");
    p.play(*mv, fade(0.0f));
    p.setParameter("y", 1.0f);
    p.update(0.01f);
    EXPECT_NEAR(yaw(p.pose()[0]), 60.0f, 0.5f);
    p.setParameter("y", 0.0f);
    p.setParameter("x", 1.0f);
    p.update(0.01f);
    EXPECT_NEAR(yaw(p.pose()[0]), 30.0f, 0.5f);
}

TEST(AnimPlayer, EventsFireOncePerPassAndNotWhileFadingOut) {
    const khy::ModelData m = model();
    khy::AnimationSet set(m);
    khy::AnimPlayer p(set);
    khy::AnimState* walk = p.play("Walk", 0.0f);
    walk->addEvent(0.5f, "step");
    int steps = 0, ends = 0;
    walk->onEvent = [&](khy::AnimState&, const std::string& n) { steps += n == "step"; };
    walk->onEnd = [&](khy::AnimState&) { ++ends; };
    run(p, 2.2f);
    EXPECT_EQ(steps, 2);
    EXPECT_EQ(ends, 2);
    // Fading out: quiet...
    p.play("Idle", 1.0f);
    run(p, 0.5f);
    EXPECT_EQ(steps, 2);
    // ...unless asked.
    p.eventsWhileFadingOut = true;
    p.play("Walk", 0.0f);
    p.play("Idle", 2.0f);
    walk->setNormalizedTime(walk->normalizedTime() - std::fmod(walk->normalizedTime(), 1.0f) + 0.45f);
    p.update(0.1f);
    EXPECT_EQ(steps, 3);
}

TEST(AnimPlayer, EndEventFiresOnceForAOneShotAndCanChainTheNextClip) {
    const khy::ModelData m = model();
    khy::AnimationSet set(m);
    khy::AnimPlayer p(set);
    khy::AnimPlay once = fade(0.0f);
    once.loop = false;
    khy::AnimState* sweep = p.play("Sweep", once);
    sweep->endTime = 0.8f;
    int ends = 0;
    sweep->onEnd = [&](khy::AnimState&) {
        ++ends;
        p.play("Idle", 0.1f);
    };
    run(p, 0.75f);
    EXPECT_EQ(ends, 0);
    EXPECT_FALSE(sweep->isFinished());
    run(p, 0.1f);
    EXPECT_EQ(ends, 1);
    EXPECT_EQ(p.layer(0).current()->key(), "Idle_Loop");
    run(p, 1.0f);
    EXPECT_EQ(ends, 1);
}

TEST(AnimPlayer, SetTimeSkipsEventsAndMoveTimeFiresThem) {
    const khy::ModelData m = model();
    khy::AnimationSet set(m);
    khy::AnimPlayer p(set);
    khy::AnimState* walk = p.play("Walk", 0.0f);
    walk->addEvent(0.5f, "step");
    p.update(0.01f);
    walk->setTime(0.7f);
    p.update(0.01f);
    EXPECT_TRUE(p.events().empty());
    walk->setTime(0.1f);
    walk->moveTime(0.7f);
    p.update(0.01f);
    ASSERT_EQ(p.events().size(), 1u);
    EXPECT_EQ(p.events()[0].name, "step");
    EXPECT_EQ(p.events()[0].key, "Walk_Loop");
}

TEST(AnimPlayer, TransitionsFromJsonWithPerPairFades) {
    const khy::ModelData m = model();
    khy::AnimationSet set(m);
    khy::AnimPlayer p(set);
    const char* json = R"({
        "transitions": [
            {"name": "idle", "clip": "Idle", "fade": 0.5},
            {"name": "walk", "clip": "Walk", "fade": 1.0, "events": [{"at": 0.5, "name": "step"}]},
            {"name": "attack", "clip": "Sweep", "fade": 0.2, "mode": "fromStart", "loop": false, "end": 0.9, "curve": "smooth"}
        ],
        "fades": [
            {"from": "idle", "to": "walk", "fade": 0.0},
            {"from": "*", "to": "attack", "fade": 0.1}
        ]})";
    std::string error;
    ASSERT_TRUE(p.loadTransitions(json, &error)) << error;
    p.playTransition("idle");
    run(p, 1.0f);
    khy::AnimState* walk = p.playTransition("walk"); // the rule: no fade from idle
    p.update(0.01f);
    EXPECT_NEAR(walk->weight(), 1.0f, 1e-5f);
    EXPECT_EQ(walk->eventList().size(), 1u);
    khy::AnimState* attack = p.play("attack"); // play() finds transitions by name too
    ASSERT_NE(attack, nullptr);
    EXPECT_FALSE(attack->loop);
    EXPECT_FLOAT_EQ(attack->endTime, 0.9f);
    run(p, 0.05f);
    EXPECT_NEAR(attack->weight(), 0.5f, 0.1f); // smooth 0.1 s fade, halfway

    EXPECT_FALSE(p.loadTransitions(R"({"transitions": [{"clip": "Idle", "fdae": 1}]})", &error));
    EXPECT_NE(error.find("fdae"), std::string::npos);
    EXPECT_FALSE(p.loadTransitions(R"({"transitions": [{"clip": "Nope"}]})", &error));
    EXPECT_FALSE(p.loadTransitions(R"({"transitions": [{"clip": "Idle", "mode": "fast"}]})", &error));
    EXPECT_FALSE(p.loadTransitions("[1, 2", &error));
}

TEST(AnimPlayer, RootMotionBlendsFromTheBaseLayer) {
    const khy::ModelData m = model();
    khy::AnimationSet set(m);
    set.extractRootMotion(m, 0);
    khy::AnimPlayer p(set);
    p.play("Forward", 0.0f);
    float z = 0.0f;
    for (int i = 0; i < 50; ++i) {
        p.update(0.01f);
        z += p.rootMotion().z;
    }
    EXPECT_NEAR(z, 1.0f, 0.02f); // 2 m/s for half a second
    EXPECT_NEAR(p.pose()[0].t.z, 0.0f, 1e-4f); // in place
    // Half faded to idle: half the travel.
    p.play("Idle", fade(1.0f, khy::FadeMode::FixedDuration));
    run(p, 0.5f);
    p.update(0.01f);
    EXPECT_NEAR(p.rootMotion().z, 0.5f * 0.02f, 0.002f);
}

TEST(AnimPlayer, CustomStatesWrapAnAnimator) {
    const khy::ModelData m = model();
    khy::AnimationSet set(m);
    khy::Animator graph(set);
    graph.play(graph.addClipState("walk", 1), 0.0f);
    khy::AnimPlayer p(set);
    khy::AnimState* c = p.customState("graph", [&](float dt, khy::Pose& out) {
        graph.update(dt);
        out = graph.pose();
    });
    p.play(*c, fade(0.0f));
    p.update(0.01f);
    EXPECT_NEAR(yaw(p.pose()[0]), 60.0f, 0.5f);
}

TEST(AnimPlayer, SameCallsGiveTheSamePoses) {
    const khy::ModelData m = model();
    khy::AnimationSet set(m);
    khy::AnimPlayer a(set), b(set);
    for (khy::AnimPlayer* p : {&a, &b}) {
        p->play("Walk", 0.0f);
        run(*p, 0.37f, 1.0f / 60.0f);
        p->play("Sweep", fade(0.3f, khy::FadeMode::FromStart));
        run(*p, 0.21f, 1.0f / 60.0f);
    }
    for (size_t i = 0; i < a.pose().size(); ++i) {
        EXPECT_EQ(a.pose()[i].r.x, b.pose()[i].r.x);
        EXPECT_EQ(a.pose()[i].r.y, b.pose()[i].r.y);
        EXPECT_EQ(a.pose()[i].r.w, b.pose()[i].r.w);
    }
}

TEST(AnimPlayer, FindsClipsByTheirWholeNameBeforeAPart) {
    khy::ModelData m = model();
    m.animations[0].name = "Armature|Crouch_Idle_Loop";
    m.animations[1].name = "Armature|Idle_Loop";
    khy::AnimationSet set(m);
    khy::AnimPlayer p(set);
    EXPECT_EQ(p.findClip("Armature|Idle_Loop"), 1);
    EXPECT_EQ(p.findClip("Idle_Loop"), 1);         // after the prefix
    EXPECT_EQ(p.findClip("idle_loop"), 1);         // any case
    EXPECT_EQ(p.findClip("Crouch"), 0);            // a part
    EXPECT_EQ(p.findClip("Swim"), -1);
}

// Kees's hand test (round 2): a mixer whose weights change mid-cycle kept
// its time in seconds, so a new length jumped the phase and the feet raced.
TEST(AnimPlayer, MixerPhaseStaysPutWhenTheWeightsChange) {
    const khy::ModelData m = model();
    khy::AnimationSet set(m);
    khy::AnimPlayer p(set);
    khy::AnimState* mix = p.linearMixer("mix", {{"Walk", 0.0f}, {"Long", 1.0f}}); // 1 s and 2 s
    mix->bindParameter("speed");
    p.play(*mix, fade(0.0f));
    run(p, 3.5f);
    EXPECT_NEAR(mix->normalizedTime(), 3.5f, 1e-3f);
    float before = mix->normalizedTime();
    for (int i = 0; i < 100; ++i) {
        p.setParameter("speed", static_cast<float>(i % 10) / 9.0f); // weights swing every frame
        p.update(0.01f);
        const float step = mix->normalizedTime() - before;
        EXPECT_GT(step, 0.0f);
        EXPECT_LE(step, 0.01f / 1.0f + 1e-5f); // never more than the shortest child allows
        EXPECT_NEAR(mix->child(0)->normalizedTime(), mix->normalizedTime(), 1e-4f);
        before = mix->normalizedTime();
    }
    // Time in seconds still reads as the phase times the current length.
    EXPECT_NEAR(mix->time(), mix->normalizedTime() * mix->length(), 1e-4f);
    mix->setNormalizedTime(0.25f);
    EXPECT_FLOAT_EQ(mix->normalizedTime(), 0.25f);
}

// Kees's hand test (round 2): playing a transition by name the second time
// found its state and played that plainly: wrong layer, default fade.
TEST(AnimPlayer, ATransitionPlaysAsATransitionEveryTime) {
    const khy::ModelData m = model();
    khy::AnimationSet set(m);
    khy::AnimPlayer p(set);
    std::string error;
    ASSERT_TRUE(p.loadTransitions(R"({"transitions": [
        {"name": "idle", "clip": "Idle", "fade": 0.4},
        {"name": "talk", "clip": "Walk", "fade": 0.6},
        {"name": "flinch", "clip": "Sweep", "layer": 1, "fade": 0.05, "mode": "fromStart", "loop": false}],
        "fades": [{"from": "idle", "to": "talk", "fade": 0.0}]})", &error)) << error;
    p.layer(1).additive = true;
    p.play("idle", 0.0f);
    run(p, 0.5f);
    for (int round = 0; round < 3; ++round) {
        khy::AnimState* f = p.play("flinch", 0.0f);
        ASSERT_NE(f, nullptr);
        EXPECT_EQ(f->layer()->index(), 1) << round;
        EXPECT_FALSE(f->loop);
        khy::AnimState* talk = p.play("talk", 0.25f); // the rule: no fade from idle
        p.update(0.01f);
        EXPECT_NEAR(talk->weight(), 1.0f, 1e-5f) << round;
        EXPECT_EQ(p.layer(0).current(), talk);
        p.play("idle", 0.0f);
        run(p, 0.3f);
    }
}
