#include "khy/BodyMeasure.h"
#include "khy/Steps.h"
#include "khy/Human.h"
#include "khy/HumanBodyTypes.h"
#include "khy/HumanPack.h"

#include <gtest/gtest.h>

#include <cmath>
#include <filesystem>
#include <vector>

// BodyMeasure (docs/CHARACTER_CREATOR_PLAN.md section 4): the tape measure
// on a body, and the fit that keeps a body type's hips and waist inside its
// targets. The first tests run on a made-up body of ellipses whose numbers
// are known; the rest need the human packs and skip without them.

namespace {

constexpr float kPi = 3.14159265f;

// A body of ellipse rings from the soles to the crown, 1.70 m tall: hips
// 38 cm wide at 0.88 m, waist narrowest at 1.05 m, bust at 1.25 m, plus
// arm points out at the shoulders (42 cm across) and one hand by the hip.
struct FakeBody {
    std::vector<glm::vec3> skin;
    std::vector<uint8_t> arm;
    khy::BodyLandmarks lm;
    float hipScale = 1.0f;
};

FakeBody makeBody(float hipScale = 1.0f) {
    FakeBody b;
    b.hipScale = hipScale;
    for (const float y : khy::steps<float>(0.001f, 1.70f, 0.004f)) {
        const float hipBump = 0.07f * hipScale * std::exp(-std::pow((y - 0.88f) / 0.08f, 2.0f));
        const float bustBump = 0.04f * std::exp(-std::pow((y - 1.25f) / 0.08f, 2.0f));
        const float a = 0.12f + hipBump + bustBump, d = 0.6f * a;
        for (int i = 0; i < 64; ++i) {
            const float t = 2.0f * kPi * static_cast<float>(i) / 64.0f;
            b.skin.emplace_back(a * std::cos(t), y, d * std::sin(t));
            b.arm.push_back(0);
        }
    }
    for (float y : { 1.38f, 1.40f, 1.42f })
        for (float x : { -0.21f, 0.21f }) {
            b.skin.emplace_back(x, y, 0.0f);
            b.arm.push_back(1);
        }
    // A hand beside the hip: must not widen the hips.
    for (float x : { -0.30f, 0.30f }) {
        b.skin.emplace_back(x, 0.88f, 0.0f);
        b.arm.push_back(1);
    }
    b.lm = { 0.90f, 1.40f, 1.58f, 0.31f };
    return b;
}

khy::BodyMeasure measure(const FakeBody& b) { return khy::measurePoints(b.skin, b.arm, b.lm); }

} // namespace

TEST(BodyMeasure, ReadsTheTapeOffAKnownBody) {
    const khy::BodyMeasure m = measure(makeBody());
    ASSERT_TRUE(m.valid);
    EXPECT_NEAR(m.height, 1.70f, 0.01f);
    EXPECT_NEAR(m.hipWidth, 0.38f, 0.01f);
    EXPECT_NEAR(m.shoulderWidth, 0.42f, 0.01f);
    EXPECT_NEAR(m.hipToShoulder, 0.38f / 0.42f, 0.03f);
    EXPECT_LT(m.waistCirc, m.hipCirc);
    EXPECT_LT(m.waistCirc, m.bustCirc);
    EXPECT_NEAR(m.waistToHip, 0.12f / 0.19f, 0.03f);
    EXPECT_NEAR(m.legToHeight, 0.90f / 1.70f, 0.01f);
}

TEST(BodyMeasure, ArmsAndHandsAreLeftOutOfTheTorso) {
    FakeBody with = makeBody();
    FakeBody without = makeBody();
    without.skin.resize(without.skin.size() - 2); // drop the two hand points
    without.arm.resize(without.arm.size() - 2);
    EXPECT_FLOAT_EQ(measure(with).hipWidth, measure(without).hipWidth);
    EXPECT_FLOAT_EQ(measure(with).hipCirc, measure(without).hipCirc);
}

TEST(BodyMeasure, WiderHipsRaiseTheRatios) {
    const khy::BodyMeasure narrow = measure(makeBody(0.6f)), wide = measure(makeBody(1.4f));
    ASSERT_TRUE(narrow.valid);
    ASSERT_TRUE(wide.valid);
    EXPECT_GT(wide.hipToShoulder, narrow.hipToShoulder + 0.1f);
    EXPECT_LT(wide.waistToHip, narrow.waistToHip - 0.1f);
}

TEST(BodyMeasure, NoBodyIsNotValid) {
    EXPECT_FALSE(khy::measurePoints({}, {}, {}).valid);
    FakeBody b = makeBody();
    b.arm.pop_back(); // sizes differ
    EXPECT_FALSE(measure(b).valid);
}

TEST(BodyMeasure, DescribeSaysTheNumbers) {
    EXPECT_EQ(khy::describe({}), "no body");
    EXPECT_NE(khy::describe(measure(makeBody())).find("hip:shoulder"), std::string::npos);
}

namespace {

// The packs the creator can use; tests run on each that is present.
std::vector<khy::HumanPack> packs() {
    namespace fs = std::filesystem;
    std::vector<khy::HumanPack> out;
    for (const char* name : { "assets/humans/makehuman.kkhpack", "assets/humans/vitruvian.kkhpack" }) {
        const fs::path path = fs::path(KHY_SOURCE_DIR) / name;
        if (fs::exists(path)) out.push_back(khy::HumanPack::load(path.string()));
    }
    return out;
}

} // namespace

TEST(BodyMeasure, AnAverageWomanIsHumanSized) {
    const auto all = packs();
    if (all.empty()) GTEST_SKIP() << "no human pack";
    for (const khy::HumanPack& pack : all) {
        khy::Human h(pack);
        const khy::BodyMeasure m = khy::measureBody(h);
        ASSERT_TRUE(m.valid);
        EXPECT_GT(m.height, 1.5f);
        EXPECT_LT(m.height, 1.9f);
        EXPECT_GT(m.shoulderWidth, 0.30f);
        EXPECT_LT(m.shoulderWidth, 0.55f);
        EXPECT_GT(m.hipWidth, 0.25f);
        EXPECT_LT(m.hipWidth, 0.45f);
        EXPECT_LT(m.waistCirc, m.hipCirc);
        EXPECT_GT(m.headsTall, 6.0f);
        EXPECT_LT(m.headsTall, 9.5f);
        // Same sliders, same numbers.
        EXPECT_FLOAT_EQ(khy::measureBody(h).hipCirc, m.hipCirc);
    }
}

TEST(BodyMeasure, EveryWomanBodyTypeStaysInsideItsTargets) {
    const auto all = packs();
    if (all.empty()) GTEST_SKIP() << "no human pack";
    for (const khy::HumanPack& pack : all)
        for (const khy::BodyType& type : khy::bodyTypes()) {
            const auto targets = khy::bodyTargets(type.name);
            if (!targets) continue;
            khy::Human h(pack);
            h.set("macrodetails/Gender", 0.0f); // a woman: the default is in between, and men are not fitted
            ASSERT_TRUE(khy::applyBodyType(h, type.name));
            const khy::BodyMeasure m = khy::measureBody(h);
            ASSERT_TRUE(m.valid) << type.name;
            // Targets are provisional until tuned on the measure tool's
            // numbers: a failure prints the measurements to tune on.
            EXPECT_LE(m.hipToShoulder, targets->hipToShoulderMax + 0.01f) << type.name << ": " << khy::describe(m);
            EXPECT_LE(m.waistToHip, targets->waistToHipMax + 0.01f) << type.name << ": " << khy::describe(m);
            EXPECT_LE(m.hipToBust, targets->hipToBustMax + 0.01f) << type.name << ": " << khy::describe(m);
        }
}

TEST(BodyMeasure, FittingLeavesABodyThatIsAlreadyInsideAlone) {
    const auto all = packs();
    if (all.empty()) GTEST_SKIP() << "no human pack";
    khy::Human h(all.front());
    const khy::BodyMeasure m = khy::measureBody(h);
    khy::BodyTargets wide;
    wide.waistToHipMin = 0.0f, wide.waistToHipMax = 10.0f, wide.hipToShoulderMax = 10.0f;
    const khy::BodyFit fit = khy::fitProportions(h, wide);
    EXPECT_TRUE(fit.met);
    EXPECT_EQ(fit.measurements, 1);
    EXPECT_FLOAT_EQ(fit.after.hipCirc, m.hipCirc);
}

TEST(BodyMeasure, WideHipsAreBroughtInToTheLimit) {
    const auto all = packs();
    if (all.empty()) GTEST_SKIP() << "no human pack";
    for (const khy::HumanPack& pack : all) {
        khy::Human h(pack);
        h.set("measure/measure-hips-circ-decr|incr", 1.0f);
        h.set("buttocks/buttocks-volume-decr|incr", 1.0f);
        const khy::BodyMeasure before = khy::measureBody(h);
        khy::BodyTargets t;
        t.hipToShoulderMax = before.hipToShoulder - 0.05f; // a little narrower than now
        const khy::BodyFit fit = khy::fitProportions(h, t);
        EXPECT_TRUE(fit.met) << khy::describe(fit.after);
        EXPECT_LE(fit.after.hipToShoulder, t.hipToShoulderMax + 0.005f);
        EXPECT_LT(h.get("measure/measure-hips-circ-decr|incr"), 1.0f);
        EXPECT_LE(fit.measurements, 30);
    }
}

TEST(BodyMeasure, MenAreNotFittedToAWomansTargets) {
    const auto all = packs();
    if (all.empty()) GTEST_SKIP() << "no human pack";
    khy::Human h(all.front());
    h.set("macrodetails/Gender", 1.0f);
    ASSERT_TRUE(khy::applyBodyType(h, "Curvy"));
    const auto before = h.values();
    khy::fitBodyType(h, "Curvy");
    EXPECT_EQ(h.values(), before);
}
