// The load screen's bar (kke/LoadProgress.h, task 217).
#include "kke/LoadProgress.h"

#include <gtest/gtest.h>

using namespace kke;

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
    EXPECT_EQ(LoadProgress::load("kke-load-times 1\nbad\n-3 x\n5 ok\n").size(), 1u);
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
