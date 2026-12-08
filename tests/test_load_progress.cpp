// The load screen's bar (khy/LoadProgress.h, task 217).
#include "khy/LoadProgress.h"
#include "khy/LoadingTips.h"

#include <gtest/gtest.h>

using namespace khy;

TEST(LoadProgress, EachStepTakesItsShareOfLastTime) {
    LoadProgress p;
    p.begin({ "Input", "Models", "Town" }, { { "Input", 10.0 }, { "Models", 30.0 }, { "Town", 60.0 } });
    EXPECT_FLOAT_EQ(p.fraction(), 0.0f);
    p.step(1);
    EXPECT_NEAR(p.fraction(), 0.1f, 1e-6f);
    p.step(2);
    p.sub(0.5f, "Building the town");
    EXPECT_NEAR(p.fraction(), 0.7f, 1e-6f);
    EXPECT_EQ(p.label(), "Building the town");
}

TEST(LoadProgress, NeverMeasuredStepsShareEvenly) {
    LoadProgress p;
    p.begin({ "a", "b", "c", "d" });
    p.step(2);
    EXPECT_NEAR(p.fraction(), 0.5f, 1e-6f);
    EXPECT_EQ(p.label(), "c");
}

TEST(LoadProgress, TheBarEasesNeverGoesBackAndCreepsWhileStuck) {
    LoadProgress p;
    p.begin({ "a", "b" });
    p.step(1);
    const float first = p.shown(1.0f / 60.0f);
    EXPECT_GT(first, 0.0f);
    EXPECT_LT(first, 0.5f); // eased, not a jump
    float last = first;
    for (int i = 0; i < 600; ++i) {
        const float s = p.shown(1.0f / 60.0f);
        EXPECT_GE(s, last);
        last = s;
    }
    EXPECT_GT(last, 0.5f); // crept into the stuck step
    EXPECT_LT(last, 1.0f); // but never to its end
    p.sub(0.0f);           // a step that says it is at its start
    EXPECT_GE(p.shown(1.0f / 60.0f), last);
}

TEST(LoadProgress, TimesRoundTripThroughTheFile) {
    const std::map<std::string, double> ms{ { "CrowdDemo", 4200.5 }, { "Big Crowd", 12.0 } };
    const std::string text = LoadProgress::save(ms);
    EXPECT_EQ(LoadProgress::load(text), ms);
    EXPECT_TRUE(LoadProgress::load("not ours\n1 a\n").empty());
    EXPECT_EQ(LoadProgress::load("khy-load-times 1\nbad\n-3 x\n5 ok\n").size(), 1u);
}

TEST(LoadProgress, RemembersWhatEachStepTook) {
    LoadProgress p;
    p.begin({ "a", "b" });
    p.finished(0, 12.0);
    p.finished(1, 30.0);
    p.finished(7, 1.0); // not a step: ignored
    EXPECT_EQ(p.measured().size(), 2u);
    EXPECT_DOUBLE_EQ(p.measured().at("b"), 30.0);
}

// The lines with the bar (khy/LoadingTips.h, Kees 2026-12-06: a percentage, what it is busy with, fun text).
TEST(LoadingTips, TheStepLineSaysWhatAndHowFarInPlainWords) {
    EXPECT_EQ(LoadingTips::stepWords("Models", false), "Loading models");
    EXPECT_EQ(LoadingTips::stepWords("RigidBodies", false), "Waking up the physics");
    EXPECT_EQ(LoadingTips::stepWords("CrowdTown", false), "Starting CrowdTown");
    EXPECT_EQ(LoadingTips::stepWords("Building the town", false), "Building the town") << "a mid-game load's words";
    EXPECT_EQ(LoadingTips::stepWords("Models", true), "Models") << "a module's own words as they are";
    EXPECT_EQ(LoadingTips::percent(0.424f), "42%");
    EXPECT_EQ(LoadingTips::percent(2.0f), "100%") << "clamped";
    EXPECT_EQ(LoadingTips::percent(-1.0f), "0%");
    LoadProgress p;
    p.begin({ "Input", "Town" });
    EXPECT_FALSE(p.saidWords());
    p.step(1);
    p.sub(0.3f, "Building the town");
    EXPECT_TRUE(p.saidWords());
}

TEST(LoadingTips, TipsTakeTurnsTheGamesOwnElseTheEngines) {
    LoadingTips none;
    ASSERT_FALSE(LoadingTips::engineTips().empty());
    EXPECT_EQ(none.at(0.0f), LoadingTips::engineTips()[0]);
    EXPECT_EQ(none.at(4.1f), LoadingTips::engineTips()[1]);
    LoadingTips game{ { "Wisdom is not for sale", "Steel pays more at the skip" }, 2.0f };
    EXPECT_EQ(game.at(0.5f), "Wisdom is not for sale");
    EXPECT_EQ(game.at(2.5f), "Steel pays more at the skip");
    EXPECT_EQ(game.at(4.5f), "Wisdom is not for sale") << "round again";
    EXPECT_EQ(game.at(-3.0f), "Wisdom is not for sale");
}

// On a phone the engine's tips about keys and the editor are left out ("F2 opens the editor" on the Xiaomi, CB n109);
// a game's own tips all show.
TEST(LoadingTips, APhoneGetsNoTipAboutKeysOrTheEditor) {
    LoadingTips phone;
    phone.desktop = false;
    bool keyTipOnDesktop = false;
    LoadingTips pc;
    for (int i = 0; i < 40; ++i) {
        const std::string& t = phone.at(float(i) * phone.seconds);
        EXPECT_FALSE(t.empty());
        EXPECT_EQ(t.find("F2"), std::string::npos) << t;
        EXPECT_EQ(t.find("F4"), std::string::npos) << t;
        EXPECT_EQ(t.find("editor"), std::string::npos) << t;
        keyTipOnDesktop = keyTipOnDesktop || LoadingTips::desktopOnly(pc.at(float(i) * pc.seconds));
    }
    EXPECT_TRUE(keyTipOnDesktop);
    phone.tips = { "Tip: F2 opens the build menu" }; // the game's own: shown as it is
    EXPECT_EQ(phone.at(0.0f), "Tip: F2 opens the build menu");
}
