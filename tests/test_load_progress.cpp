// The load screen's bar (khy/LoadProgress.h, task 217).
#include "khy/LoadProgress.h"
#include "khy/LoadingTips.h"
#include "LogoIntro.h"

#include <gtest/gtest.h>

#include <fstream>
#include <iterator>
#include <vector>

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
    std::string first, second; // as shown: without a screen tag (a desktop shows every engine tip)
    LoadingTips::showsOn(LoadingTips::engineTips()[0], khy::UiProfile::Desktop, &first);
    LoadingTips::showsOn(LoadingTips::engineTips()[1], khy::UiProfile::Desktop, &second);
    EXPECT_EQ(none.at(0.0f), first);
    EXPECT_EQ(none.at(4.1f), second);
    LoadingTips game{ { "Wisdom is not for sale", "Steel pays more at the skip" }, 2.0f };
    EXPECT_EQ(game.at(0.5f), "Wisdom is not for sale");
    EXPECT_EQ(game.at(2.5f), "Steel pays more at the skip");
    EXPECT_EQ(game.at(4.5f), "Wisdom is not for sale") << "round again";
    EXPECT_EQ(game.at(-3.0f), "Wisdom is not for sale");
}

// G417: a phone gets no keyboard tips. A tag in square brackets names the screens a tip shows on; it is never shown,
// untagged tips show everywhere, and brackets that name no screen are the tip's own words.
TEST(LoadingTips, ATaggedTipShowsOnlyOnItsScreens) {
    std::string text;
    EXPECT_TRUE(LoadingTips::showsOn("[desktop] Tip: F2 opens the editor", khy::UiProfile::Desktop, &text));
    EXPECT_EQ(text, "Tip: F2 opens the editor");
    EXPECT_FALSE(LoadingTips::showsOn("[desktop] Tip: F2 opens the editor", khy::UiProfile::Phone));
    EXPECT_TRUE(LoadingTips::showsOn("[Desktop, CONSOLE] Pads work too", khy::UiProfile::Console, &text));
    EXPECT_EQ(text, "Pads work too");
    EXPECT_FALSE(LoadingTips::showsOn("[desktop, console] Pads work too", khy::UiProfile::Phone));
    EXPECT_TRUE(LoadingTips::showsOn("Steel pays more at the skip", khy::UiProfile::Phone, &text));
    EXPECT_EQ(text, "Steel pays more at the skip");
    EXPECT_TRUE(LoadingTips::showsOn("[sic] the sign says so", khy::UiProfile::Phone, &text));
    EXPECT_EQ(text, "[sic] the sign says so");
}

TEST(LoadingTips, APhoneTakesTurnsWithItsOwnTipsOnly) {
    LoadingTips game{ { "[desktop] Tip: F2 opens the editor", "Wisdom is not for sale", "[phone] Tip: hold the screen to aim" }, 2.0f };
    game.profile = khy::UiProfile::Phone;
    EXPECT_EQ(game.at(0.5f), "Wisdom is not for sale");
    EXPECT_EQ(game.at(2.5f), "Tip: hold the screen to aim");
    EXPECT_EQ(game.at(4.5f), "Wisdom is not for sale") << "round again";
    game.profile = khy::UiProfile::Desktop;
    EXPECT_EQ(game.at(0.5f), "Tip: F2 opens the editor");
    EXPECT_EQ(game.at(2.5f), "Wisdom is not for sale");
}

// The engine's own tips: none about keys on a phone; a game whose tips are all for other screens gets the engine's.
TEST(LoadingTips, TheEnginesTipsOnAPhoneNameNoKeys) {
    LoadingTips phone;
    phone.profile = khy::UiProfile::Phone;
    for (int clockStep = 0; float(clockStep) * 4.0f < 4.0f * static_cast<float>(LoadingTips::engineTips().size()); ++clockStep) {
        const float clock = float(clockStep) * 4.0f;
        const std::string tip = phone.at(clock);
        EXPECT_EQ(tip.find("F2"), std::string::npos) << tip;
        EXPECT_EQ(tip.find("F4"), std::string::npos) << tip;
        EXPECT_EQ(tip.find('['), std::string::npos) << tip;
    }
    LoadingTips desktopOnly{ { "[desktop] Tip: F5 runs the game" }, 4.0f };
    desktopOnly.profile = khy::UiProfile::Phone;
    EXPECT_FALSE(desktopOnly.at(0.0f).empty());
    EXPECT_EQ(desktopOnly.at(0.0f).find("F5"), std::string::npos);
}

// G423: on a wide screen the motto under the logo touched the load screen's step line ("Starting ...", "100%"). The
// logo and the motto go up just enough to leave two and a half step lines between them; a tall phone screen keeps
// the logo where it was.
TEST(LogoIntro, TheMottoKeepsClearOfTheStepLine) {
    constexpr float kStepCap = 0.011f; // LogoIntro.cpp
    // 16:9 and wider: the logo at its full width (0.511 screen heights), about as tall as the art makes it.
    const khy::LogoIntro::Layout wide = khy::LogoIntro::layout(0.511f, 0.50f, 1.0f);
    EXPECT_LT(wide.logoCentre, 0.46f);
    EXPECT_NEAR(wide.stepTop - wide.mottoFoot, 2.5f * kStepCap, 1e-5f);
    // A bigger logo goes up further, still the same gap.
    const khy::LogoIntro::Layout bigger = khy::LogoIntro::layout(0.511f, 0.55f, 1.0f);
    EXPECT_LT(bigger.logoCentre, wide.logoCentre);
    EXPECT_NEAR(bigger.stepTop - bigger.mottoFoot, 2.5f * kStepCap, 1e-5f);
    // A phone held upright (aspect 0.45): four fifths of the width, text at half size; there is room, so no lift.
    const khy::LogoIntro::Layout phone = khy::LogoIntro::layout(0.36f, 0.35f, 0.5f);
    EXPECT_FLOAT_EQ(phone.logoCentre, 0.46f);
    EXPECT_GE(phone.stepTop - phone.mottoFoot, 2.5f * kStepCap * 0.5f);
}

// Code review 22 Dec 2026: a damaged font file made the load screen read before the start of the file.
TEST(LogoIntro, BytesThatAreNoFontAreNotReadAsOne) {
    std::ifstream in(KHY_SOURCE_DIR "/assets/fonts/NotoSans-Regular.ttf", std::ios::binary);
    const std::vector<unsigned char> font(std::istreambuf_iterator<char>(in), {});
    ASSERT_FALSE(font.empty());
    EXPECT_EQ(khy::LogoIntro::fontStart(font), 0);
    EXPECT_LT(khy::LogoIntro::fontStart(std::vector<unsigned char>(64, 7)), 0);
    EXPECT_LT(khy::LogoIntro::fontStart(std::vector<unsigned char>(font.begin(), font.begin() + 4)), 0) << "cut off after its first word";
    EXPECT_LT(khy::LogoIntro::fontStart({}), 0);
}
