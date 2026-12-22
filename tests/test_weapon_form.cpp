// The weapon form (khy/WeaponForm.h; Kees 2026-12-01, the weapon arts study): a style is a file with a guard and
// four attacks; an attack is aimed where the fighter points; both hands stay on the weapon; the edge leads the
// cut; the feet stand apart, never crossed or on one line, and a passing step carries the body one stance on.
#include "TestEnv.h"
#include "khy/WeaponForm.h"

#include "khy/ProceduralAnim.h"
#include "khy/SwordForm.h"

#include <gtest/gtest.h>
#include <glm/gtc/matrix_transform.hpp>
#include <glm/gtc/quaternion.hpp>

#include <algorithm>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <string>
#include <system_error>
#include <vector>

namespace {

// A plain humanoid, facing +Z (its left is +X), every bone unturned at rest.
khy::ModelData human(float size = 1.0f) {
    khy::ModelData m;
    auto add = [&](const std::string& name, int parent, glm::vec3 t) {
        khy::ModelBone b;
        b.name = name;
        b.parent = parent;
        b.localRest = glm::translate(glm::mat4(1.0f), t * size);
        m.bones.push_back(b);
        return static_cast<int>(m.bones.size()) - 1;
    };
    const int root = add("root", -1, { 0, 0, 0 });
    const int pelvis = add("pelvis", root, { 0, 0.95f, 0 });
    const int s1 = add("spine_01", pelvis, { 0, 0.12f, 0 });
    const int s2 = add("spine_02", s1, { 0, 0.14f, 0 });
    const int s3 = add("spine_03", s2, { 0, 0.14f, 0 });
    const int neck = add("neck_01", s3, { 0, 0.14f, 0 });
    add("head", neck, { 0, 0.10f, 0 });
    for (int s = 0; s < 2; ++s) {
        const float x = s == 0 ? 1.0f : -1.0f;
        const std::string e = s == 0 ? "_l" : "_r";
        const int cl = add("clavicle" + e, s3, { 0.04f * x, 0.08f, 0 });
        const int ua = add("upperarm" + e, cl, { 0.15f * x, 0, 0 });
        const int la = add("lowerarm" + e, ua, { 0.28f * x, 0, 0 });
        add("hand" + e, la, { 0.26f * x, 0, 0 });
        const int th = add("thigh" + e, pelvis, { 0.10f * x, -0.05f, 0 });
        const int ca = add("calf" + e, th, { 0, -0.42f, 0 });
        const int ft = add("foot" + e, ca, { 0, -0.40f, 0 });
        add("ball" + e, ft, { 0, -0.06f, 0.13f });
    }
    return m;
}

khy::Pose restOf(const khy::ModelData& m) {
    khy::Pose p(m.bones.size());
    for (size_t b = 0; b < m.bones.size(); ++b) {
        p[b].t = glm::vec3(m.bones[b].localRest[3]);
        p[b].r = glm::quat(1, 0, 0, 0);
        p[b].s = glm::vec3(1.0f);
    }
    return p;
}

bool longsword(khy::WeaponFormData& d) {
    const std::filesystem::path file = std::filesystem::path(KHY_SOURCE_DIR) / "assets/combat/longsword_high_guard.form.json";
    std::string why;
    const bool ok = khy::loadWeaponFormFile(file, d, &why);
    EXPECT_TRUE(ok) << why;
    return ok;
}

const float kDt = 1.0f / 60.0f;

TEST(WeaponForm, TheLongswordFileHasAGuardAndTheFourAttacks) {
    khy::WeaponFormData d;
    ASSERT_TRUE(longsword(d));
    EXPECT_EQ(d.name, "longsword_high_guard");
    EXPECT_EQ(d.hands, 2);
    EXPECT_TRUE(d.check().empty());
    for (const khy::SwingFrom from : { khy::SwingFrom::Thrust, khy::SwingFrom::Top, khy::SwingFrom::Left, khy::SwingFrom::Right })
        EXPECT_TRUE(d.attack(from).given) << khy::toString(from);
    // The high guard: the blade up, the hilt by the shoulder.
    EXPECT_GT(d.guard.tip.y, 0.8f);
    // The overhead starts above the head and ends low; the side cuts cross the body; the thrust goes straight out.
    EXPECT_GT(d.attack(khy::SwingFrom::Top).chamber.hand.y, 0.4f);
    EXPECT_LT(d.attack(khy::SwingFrom::Top).end.hand.y, -0.5f);
    EXPECT_GT(d.attack(khy::SwingFrom::Right).chamber.hand.x, d.attack(khy::SwingFrom::Right).end.hand.x + 0.4f);
    EXPECT_LT(d.attack(khy::SwingFrom::Left).chamber.hand.x, d.attack(khy::SwingFrom::Left).end.hand.x - 0.4f);
    EXPECT_GT(d.attack(khy::SwingFrom::Thrust).strike.tip.z, 0.95f);
    EXPECT_EQ(d.attack(khy::SwingFrom::Thrust).step, khy::FormStep::Lunge);
    EXPECT_EQ(d.attack(khy::SwingFrom::Top).step, khy::FormStep::Pass);
}

TEST(WeaponForm, ABadFileSaysWhy) {
    khy::WeaponFormData d;
    std::string why;
    EXPECT_FALSE(khy::loadWeaponForm("{", d, &why));
    EXPECT_FALSE(khy::loadWeaponForm(R"({"guard": {}})", d, &why));
    EXPECT_NE(why.find("no name"), std::string::npos) << why;
    EXPECT_FALSE(khy::loadWeaponForm(R"({"name": "x", "guard": {"hand": [0, 0, 0.3]}, "attacks": {"top": {"chamber": {}, "strike": {}, "end": {}}}})", d, &why));
    EXPECT_NE(why.find("x:"), std::string::npos) << why; // names the form and what is wrong with it
    EXPECT_FALSE(khy::loadWeaponForm(R"({"name": "x", "guard": {}, "attacks": {"sideways": {}}})", d, &why));
    EXPECT_NE(why.find("sideways"), std::string::npos) << why;
}

TEST(WeaponForm, TheSwordFormAsAStyleIsTheSameKeys) {
    const khy::WeaponFormData d = khy::swordFormData();
    EXPECT_FALSE(d.stance.on) << "the one-handed sword form moves the arm only";
    khy::SwordKey k[3];
    khy::swordCut(khy::SwingFrom::Right, k);
    EXPECT_LT(glm::length(d.attack(khy::SwingFrom::Right).strike.hand - k[1].hand), 1e-5f);
    EXPECT_LT(glm::length(d.guard.hand - khy::swordGuard().hand), 1e-5f);
}

TEST(WeaponForm, AnAttackGoesWhereItIsAimed) {
    khy::WeaponFormData d;
    ASSERT_TRUE(longsword(d));
    auto strikeAt = [&](khy::SwingFrom from, float yaw, float pitch) {
        khy::WeaponForm f(std::make_shared<const khy::WeaponFormData>(d));
        f.start(from, 0.3f, 0.12f, 0.36f, yaw, pitch);
        for (int tStep = 0; float(tStep) * kDt < 0.42f - 1e-4f; ++tStep) f.update(kDt);
        return f.now().key;
    };
    const khy::WeaponFormKey ahead = strikeAt(khy::SwingFrom::Thrust, 0, 0), right = strikeAt(khy::SwingFrom::Thrust, 30, 0),
                             up = strikeAt(khy::SwingFrom::Thrust, 0, 25), left = strikeAt(khy::SwingFrom::Thrust, -30, 0);
    EXPECT_GT(ahead.tip.z, 0.97f);
    EXPECT_NEAR(glm::degrees(std::atan2(right.tip.x, right.tip.z)) - glm::degrees(std::atan2(ahead.tip.x, ahead.tip.z)), 30.0f, 3.0f);
    EXPECT_NEAR(glm::degrees(std::atan2(left.tip.x, left.tip.z)) - glm::degrees(std::atan2(ahead.tip.x, ahead.tip.z)), -30.0f, 3.0f);
    EXPECT_NEAR(glm::degrees(std::asin(up.tip.y)) - glm::degrees(std::asin(ahead.tip.y)), 25.0f, 3.0f);
    EXPECT_GT(right.hand.x, ahead.hand.x + 0.2f) << "the hands go with the point";
    EXPECT_GT(up.hand.y, ahead.hand.y + 0.2f);
    // More than the style allows is capped (the body turns for the rest).
    const khy::WeaponFormKey far = strikeAt(khy::SwingFrom::Thrust, 170, 0);
    const float farYaw = glm::degrees(std::atan2(far.tip.x, far.tip.z));
    EXPECT_GT(farYaw, d.aimYaw - 8.0f);
    EXPECT_LT(farYaw, d.aimYaw + 1.0f);
    // The reach is kept: aiming turns the key about the shoulder.
    EXPECT_NEAR(glm::length(right.hand), glm::length(ahead.hand), 1e-3f);
}

// Every attack on a body: what the checks of the proof film count, here on a plain skeleton.
TEST(WeaponForm, OnABodyBothHandsHoldTheFeetStandApartAndTheEdgeLeads) {
    khy::WeaponFormData d;
    ASSERT_TRUE(longsword(d));
    const khy::ModelData rig = human();
    const khy::WeaponFormRig parts = khy::weaponFormRig(rig);
    ASSERT_TRUE(parts.valid());
    ASSERT_TRUE(parts.hasLegs());
    const khy::Pose rest = restOf(rig);
    const glm::vec3 along(0, 0, 1), edge(0, -1, 0);
    struct Act {
        khy::SwingFrom from;
        float yaw, pitch;
    };
    const Act acts[] = { { khy::SwingFrom::Thrust, 0, 0 }, { khy::SwingFrom::Top, 0, 0 },   { khy::SwingFrom::Right, 0, 0 },    { khy::SwingFrom::Left, 0, 0 },
                         { khy::SwingFrom::Top, 35, 0 },   { khy::SwingFrom::Right, 0, -25 }, { khy::SwingFrom::Left, -30, 20 }, { khy::SwingFrom::Thrust, -30, 25 } };
    for (const bool left : { false, true }) {
        khy::WeaponForm form(std::make_shared<const khy::WeaponFormData>(d));
        const float windup = 0.3f, active = 0.12f, recovery = 0.36f;
        float rootZ = 0.0f, went = 0.0f;
        const float stance = d.stance.depth * 0.5f * (parts.legLength[0] + parts.legLength[1]);
        int passes = 0;
        for (const Act& a : acts) {
            form.start(a.from, windup, active, recovery, a.yaw, a.pitch);
            if (d.attack(a.from).step == khy::FormStep::Pass) ++passes;
            glm::vec3 bladeWas(0.0f);
            bool have = false;
            for (int tStep = 0; float(tStep) * kDt < windup + active + recovery + 0.2f; ++tStep) {
                const float t = float(tStep) * kDt;
                form.update(kDt);
                const float adv = form.takeAdvance() * stance;
                rootZ += adv;
                went += adv;
                std::vector<glm::mat4> bones = khy::poseToModel(rig, rest);
                const khy::WeaponFormResult r = khy::applyWeaponForm(rig, bones, parts, d, form.now(), along, edge, left, 1.0f);
                const int mainSide = left ? 0 : 1, offSide = 1 - mainSide;
                ASSERT_TRUE(r.handUsed[mainSide] && r.handUsed[offSide]);
                // Both hands on the weapon: the first where the key says, the second on the grip below it.
                EXPECT_LT(glm::length(r.hand[mainSide] - r.handWant[mainSide]), 0.01f);
                EXPECT_LT(glm::length(r.hand[offSide] - (r.hand[mainSide] + r.tip * d.offHand)), 0.01f);
                // Balance (the hard rule): the hips over the feet, the feet apart, never crossed, never on one line.
                EXPECT_LT(r.balance, 0.02f);
                EXPECT_FALSE(r.feetCrossed);
                EXPECT_FALSE(r.feetInLine);
                // The edge leads the cut: while a cut's blade moves fast its edge is within 15 degrees of the way it goes.
                const glm::vec3 blade = r.hand[mainSide] + r.tip * 0.6f + glm::vec3(0, 0, rootZ);
                if (have && a.from != khy::SwingFrom::Thrust && t >= windup && t < windup + active + recovery / 3.0f) {
                    glm::vec3 v = (blade - bladeWas) / kDt;
                    v -= r.tip * glm::dot(v, r.tip);
                    if (glm::length(v) > 5.0f) {
                        const float off = glm::degrees(std::acos(std::clamp(glm::dot(glm::normalize(v), r.edge), -1.0f, 1.0f)));
                        EXPECT_LT(off, 15.0f) << khy::toString(a.from) << " at " << t << " s";
                    }
                }
                bladeWas = blade;
                have = true;
            }
            EXPECT_FALSE(form.cutting());
        }
        // A passing step carries the body exactly one stance forward; a lunge comes back.
        EXPECT_NEAR(went, static_cast<float>(passes) * stance, 1e-3f);
        EXPECT_EQ(form.leadLeft(), d.stance.leadLeft == (passes % 2 == 0));
    }
}

// The PC film of v3: the mannequin's bones are in centimetres (drawn at 0.01), and a style's metres were taken as
// model units, so both fists sat together on the spear. A metre is a metre whatever units the model is in.
TEST(WeaponForm, TheHandsAreAsFarApartAsTheStyleSaysWhateverTheModelsUnits) {
    for (const char* name : { "longsword_high_guard", "longsword_plough", "longsword_ox", "spear_middle_guard", "montante_sweep", "halberd_high_guard" }) {
        khy::WeaponFormData d;
        std::string why;
        ASSERT_TRUE(khy::loadWeaponFormFile(std::filesystem::path(KHY_SOURCE_DIR) / "assets/combat" / (std::string(name) + ".form.json"), d, &why)) << why;
        for (const float size : { 1.0f, 100.0f }) {
            const khy::ModelData rig = human(size);
            const khy::WeaponFormRig parts = khy::weaponFormRig(rig);
            khy::WeaponForm form(std::make_shared<const khy::WeaponFormData>(d));
            for (const khy::SwingFrom from : { khy::SwingFrom::Thrust, khy::SwingFrom::Top, khy::SwingFrom::Left, khy::SwingFrom::Right }) {
                form.start(from, 0.3f, 0.12f, 0.36f);
                for (int tStep = 0; float(tStep) * kDt < 1.0f; ++tStep) {
                    const float t = float(tStep) * kDt;
                    form.update(kDt);
                    std::vector<glm::mat4> bones = khy::poseToModel(rig, restOf(rig));
                    const khy::WeaponFormResult r = khy::applyWeaponForm(rig, bones, parts, d, form.now(), glm::vec3(0, 0, 1), glm::vec3(0, -1, 0), false, 1.0f, size);
                    ASSERT_NEAR(r.handsApart, std::abs(d.offHand), 0.02f) << name << " size " << size << " " << khy::toString(from) << " at " << t;
                    ASSERT_LT(r.balance, 0.02f) << name << " size " << size;
                    ASSERT_FALSE(r.feetCrossed);
                }
            }
        }
    }
}

// The other hand off the weapon's line (offHand as [across, edge, along], the editor's X/Y/Z): the hand goes there in the
// blade's axes, and the file reads back the same.
TEST(WeaponForm, TheOtherHandTakesXYZInTheBladesAxes) {
    khy::WeaponFormData d;
    ASSERT_TRUE(longsword(d));
    d.offHandShift = glm::vec2(0.03f, -0.02f);
    khy::WeaponFormData back;
    std::string why;
    ASSERT_TRUE(khy::loadWeaponForm(khy::weaponFormText(d), back, &why)) << why;
    EXPECT_LT(glm::length(back.offHandShift - d.offHandShift), 1e-3f);
    EXPECT_NEAR(back.offHand, d.offHand, 1e-3f);
    const khy::ModelData rig = human();
    const khy::WeaponFormRig parts = khy::weaponFormRig(rig);
    khy::WeaponForm form(std::make_shared<const khy::WeaponFormData>(d));
    form.update(kDt);
    std::vector<glm::mat4> bones = khy::poseToModel(rig, restOf(rig));
    const khy::WeaponFormResult r = khy::applyWeaponForm(rig, bones, parts, d, form.now(), glm::vec3(0, 0, 1), glm::vec3(0, -1, 0), false, 1.0f);
    ASSERT_TRUE(r.handUsed[0] && r.handUsed[1]);
    const glm::vec3 z = glm::normalize(r.tip), y = glm::normalize(r.edge - z * glm::dot(r.edge, z)), x = glm::cross(y, z);
    const glm::vec3 grip = r.hand[0] - r.hand[1]; // the other (left) hand from the main (right) one
    EXPECT_NEAR(glm::dot(grip, x), 0.03f, 0.01f);
    EXPECT_NEAR(glm::dot(grip, y), -0.02f, 0.01f);
    EXPECT_NEAR(glm::dot(grip, z), d.offHand, 0.01f);
}

TEST(WeaponForm, ChangingStyleGoesFromWhereTheBladeIsToTheNewGuard) {
    khy::WeaponFormData high, plough;
    ASSERT_TRUE(longsword(high));
    std::string why;
    ASSERT_TRUE(khy::loadWeaponFormFile(std::filesystem::path(KHY_SOURCE_DIR) / "assets/combat/longsword_plough.form.json", plough, &why)) << why;
    EXPECT_LT(plough.guard.hand.y, high.guard.hand.y - 0.3f) << "the plough holds the hilt by the hip, the high guard by the shoulder";
    khy::WeaponForm form(std::make_shared<const khy::WeaponFormData>(high));
    for (int i = 0; i < 10; ++i) form.update(kDt);
    const khy::WeaponFormKey before = form.now().key;
    form.change(std::make_shared<const khy::WeaponFormData>(plough), 0.3f);
    form.update(kDt);
    EXPECT_LT(glm::length(form.now().key.hand - before.hand), 0.05f) << "no jump: it starts from where the blade was";
    for (int i = 0; i < 30; ++i) form.update(kDt);
    EXPECT_LT(glm::length(form.now().key.hand - plough.guard.hand), 1e-3f);
    EXPECT_EQ(form.data().name, "longsword_plough");
    // The next attack is the new style's.
    form.start(khy::SwingFrom::Right, 0.3f, 0.12f, 0.36f);
    for (int tStep = 0; float(tStep) * kDt < 0.3f - 1e-4f; ++tStep) form.update(kDt);
    EXPECT_LT(form.now().key.tip.y, -0.3f) << "the plough's cut from the right starts with the blade hanging low behind (a rising cut)";
}

TEST(WeaponForm, OneHandTheFreeHandGoesWhereTheStyleKeepsItAndAChainedLungeDoesNotStartTheFootOver) {
    khy::WeaponFormData d;
    std::string why;
    ASSERT_TRUE(khy::loadWeaponFormFile(std::filesystem::path(KHY_SOURCE_DIR) / "assets/combat/sabre_hanging_guard.form.json", d, &why)) << why;
    EXPECT_EQ(d.hands, 1);
    ASSERT_TRUE(d.hasFreeHand);
    const khy::ModelData rig = human();
    const khy::WeaponFormRig parts = khy::weaponFormRig(rig);
    const khy::Pose rest = restOf(rig);
    for (const bool left : { false, true }) {
        khy::WeaponForm form(std::make_shared<const khy::WeaponFormData>(d));
        const int freeSide = left ? 1 : 0; // (hand 0 is the body's left: a right-handed fighter's free one)
        glm::vec3 footWas[2]{};
        bool have = false;
        float lungeOut = 0.0f;
        // A thrust, and a cut chained onto it while the lunging foot is still out.
        const float times[2] = { 0.0f, 0.45f };
        int next = 0;
        for (int tStep = 0; float(tStep) * kDt < 1.6f; ++tStep) {
            const float t = float(tStep) * kDt;
            if (next < 2 && t >= times[next]) {
                form.start(next == 0 ? khy::SwingFrom::Thrust : khy::SwingFrom::Right, 0.26f, 0.12f, 0.34f);
                ++next;
            }
            form.update(kDt);
            std::vector<glm::mat4> bones = khy::poseToModel(rig, rest);
            const khy::WeaponFormResult r = khy::applyWeaponForm(rig, bones, parts, d, form.now(), glm::vec3(0, 0, 1), glm::vec3(0, -1, 0), left, 1.0f);
            EXPECT_FALSE(r.handUsed[freeSide]) << "the free hand is not on the weapon";
            ASSERT_LT(glm::length(r.hand[freeSide] - r.handWant[freeSide]), 0.02f) << "the free hand is where the style keeps it, at " << t;
            EXPECT_LT(r.hand[freeSide].y, r.pelvis.y + 0.25f) << "by the hip";
            EXPECT_LT(r.balance, 0.05f);
            EXPECT_FALSE(r.feetCrossed);
            EXPECT_FALSE(r.feetInLine);
            if (have) {
                for (int f = 0; f < 2; ++f) ASSERT_LT(glm::length(r.foot[f] - footWas[f]), 0.08f) << "no foot jumps between two frames (a swinging foot goes about 3 cm a frame, a foot started over 25), at " << t;
            }
            footWas[0] = r.foot[0];
            footWas[1] = r.foot[1];
            have = true;
            lungeOut = std::max(lungeOut, form.now().stepT);
        }
        EXPECT_GT(lungeOut, 0.95f) << "the lunge went out";
        EXPECT_LT(form.now().stepT, 1e-3f) << "and came home";
    }
}

TEST(WeaponForm, WalkingInTheGuardTheFeetStayOnTheFloorStepOneAtATimeAndNeverCross) {
    const khy::ModelData rig = human();
    const khy::WeaponFormRig parts = khy::weaponFormRig(rig);
    const khy::Pose rest = restOf(rig);
    const float legs = 0.5f * (parts.legLength[0] + parts.legLength[1]);
    for (const char* name : { "longsword_high_guard", "longsword_ox", "sabre_hanging_guard", "spear_middle_guard", "montante_sweep", "halberd_high_guard" }) {
        khy::WeaponFormData d;
        std::string why;
        ASSERT_TRUE(khy::loadWeaponFormFile(std::filesystem::path(KHY_SOURCE_DIR) / "assets/combat" / (std::string(name) + ".form.json"), d, &why)) << why;
        const float depth = d.stance.depth * legs; // m
        for (const bool left : { false, true }) {
            khy::WeaponForm form(std::make_shared<const khy::WeaponFormData>(d));
            // Metres a second ahead and to the body's right, radians a second turning right, for how long.
            struct Leg {
                float ahead, right, turn, seconds;
            };
            const Leg legsOfIt[] = { { 1.2f, 0, 0, 2.0f },  { 0, 0, 0, 1.0f },    { -0.9f, 0, 0, 1.5f }, { 0, 0.9f, 0, 1.5f },   { 0, -0.9f, 0, 1.5f },
                                     { 0.7f, 0.7f, 0, 1.5f }, { 0, 0, 1.5f, 1.5f }, { 0.8f, 0, -1.0f, 1.5f }, { 2.0f, 0, 0, 1.0f }, { 0, 0, 0, 1.2f } };
            glm::vec3 at(0.0f);
            float facing = 0.0f; // radians turned to the right
            glm::vec3 footWas[2]{};
            bool onFloorWas[2] = { false, false }, have = false;
            int steps = 0, bothUp = 0;
            float worstSlide = 0.0f, worstBalance = 0.0f, worstOff = 0.0f;
            int slidFrames = 0;
            for (const Leg& l : legsOfIt) {
                for (int tStep = 0; float(tStep) * kDt < l.seconds; ++tStep) {
                    const float t = float(tStep) * kDt;
                    // The body's frame in the world (the model faces +Z, its left is +X): turned right by `facing`.
                    const glm::vec3 F(-std::sin(facing), 0.0f, std::cos(facing)), R(-std::cos(facing), 0.0f, -std::sin(facing));
                    at += (F * l.ahead + R * l.right) * kDt;
                    facing += l.turn * kDt;
                    // A left-handed fighter's style is the mirror: its "right" is the body's left.
                    form.walk(l.ahead / depth, (left ? -l.right : l.right) / depth, left ? -l.turn : l.turn);
                    form.update(kDt);
                    std::vector<glm::mat4> bones = khy::poseToModel(rig, rest);
                    const khy::WeaponFormResult r = khy::applyWeaponForm(rig, bones, parts, d, form.now(), glm::vec3(0, 0, 1), glm::vec3(0, -1, 0), left, 1.0f);
                    const glm::vec3 F2(-std::sin(facing), 0.0f, std::cos(facing)), R2(-std::cos(facing), 0.0f, -std::sin(facing));
                    int up = 0;
                    for (int f = 0; f < 2; ++f) {
                        // Model space (x the body's left, z ahead) to the world.
                        const glm::vec3 w = at - R2 * r.foot[f].x + glm::vec3(0, r.foot[f].y, 0) + F2 * r.foot[f].z;
                        const bool onFloor = r.footDown[f];
                        if (!onFloor) ++up;
                        if (onFloor) worstOff = std::max(worstOff, r.foot[f].y - parts.ankleHeight);
                        if (have && onFloor && onFloorWas[f]) {
                            const float slid = glm::length(w - footWas[f]);
                            worstSlide = std::max(worstSlide, slid);
                            if (slid > 0.004f) ++slidFrames;
                        }
                        if (have && onFloor && !onFloorWas[f]) ++steps;
                        footWas[f] = w;
                        onFloorWas[f] = onFloor;
                    }
                    if (up == 2) ++bothUp;
                    have = true;
                    worstBalance = std::max(worstBalance, r.balance);
                    ASSERT_FALSE(r.feetCrossed) << name << " the feet crossed, " << l.ahead << " " << l.right << " " << l.turn << " at " << t;
                    ASSERT_FALSE(r.feetInLine) << name << " the feet in one line, " << l.ahead << " " << l.right << " " << l.turn << " at " << t;
                }
            }
            // A foot on the floor stays where it is. (The one exception: the body thrown the other way at once, 0.9 m/s
            // to the right to 0.9 to the left in one frame, draws a foot along for a frame or two.)
            EXPECT_LE(slidFrames, 2) << name << ": frames a foot on the floor went more than 4 mm";
            EXPECT_LT(worstSlide, 0.016f) << name;
            EXPECT_LT(worstOff, 0.004f) << name << ": a foot on the floor is on the floor (the legs reach)";
            EXPECT_LT(worstBalance, 0.05f) << name << ": the hips stay over the feet";
            EXPECT_EQ(bothUp, 0) << name << ": one foot at a time";
            EXPECT_GT(steps, 20) << name;
            // Stood still at the end: back in the stance.
            EXPECT_LT(glm::length(form.now().footShift[0]) + glm::length(form.now().footShift[1]), 0.1f) << name;
        }
    }
}

TEST(WeaponForm, PutAwayTheClipsBodyIsLeftAlone) {
    khy::WeaponFormData d;
    ASSERT_TRUE(longsword(d));
    const khy::ModelData rig = human();
    const khy::WeaponFormRig parts = khy::weaponFormRig(rig);
    khy::WeaponForm form(std::make_shared<const khy::WeaponFormData>(d));
    form.sheathe(0.0f);
    form.update(kDt);
    std::vector<glm::mat4> bones = khy::poseToModel(rig, restOf(rig));
    const std::vector<glm::mat4> before = bones;
    khy::applyWeaponForm(rig, bones, parts, d, form.now(), glm::vec3(0, 0, 1), glm::vec3(0, -1, 0), false, 1.0f);
    for (size_t b = 0; b < bones.size(); ++b) EXPECT_LT(glm::length(glm::vec3(bones[b][3]) - glm::vec3(before[b][3])), 1e-5f);
    // Taken up, it eases into the guard.
    form.draw(0.4f);
    for (int i = 0; i < 12; ++i) form.update(kDt);
    EXPECT_GT(form.now().drawn, 0.0f);
    EXPECT_LT(form.now().drawn, 1.0f);
    for (int i = 0; i < 30; ++i) form.update(kDt);
    EXPECT_FLOAT_EQ(form.now().drawn, 1.0f);
}

// The editor's Weapon Styles view (Kees 2026-12-03): a style carries the hands' own pose and is written back to its file.
TEST(WeaponForm, AStyleWrittenReadsBackTheSameAndKeepsItsStory) {
    const std::filesystem::path folder = std::filesystem::path(KHY_SOURCE_DIR) / "assets/combat";
    int styles = 0;
    for (const khy::WeaponFormData& d : khy::loadWeaponForms(folder)) {
        ++styles;
        khy::WeaponFormData changed = d;
        changed.handPose["index_01_r"] = glm::vec3(10.0f, -20.5f, 30.0f);
        changed.handPose["hand_l"] = glm::vec3(0.0f, 0.0f, 5.0f);
        khy::WeaponFormData back;
        std::string why;
        ASSERT_TRUE(khy::loadWeaponForm(khy::weaponFormText(changed), back, &why)) << d.name << ": " << why;
        const auto same = [&](const khy::WeaponFormKey& a, const khy::WeaponFormKey& b) {
            return glm::length(a.hand - b.hand) < 2e-3f && glm::length(a.tip - b.tip) < 2e-3f && glm::length(a.edge - b.edge) < 2e-3f &&
                   std::abs(a.twist - b.twist) < 1e-3f && std::abs(a.lean - b.lean) < 1e-3f;
        };
        EXPECT_EQ(back.name, d.name);
        EXPECT_EQ(back.title, d.title);
        EXPECT_EQ(back.source, d.source);
        EXPECT_EQ(back.hands, d.hands);
        EXPECT_NEAR(back.offHand, d.offHand, 1e-3f) << d.name;
        EXPECT_EQ(back.hasFreeHand, d.hasFreeHand);
        EXPECT_LT(glm::length(back.freeHand - d.freeHand), 2e-3f);
        EXPECT_EQ(back.stance.leadLeft, d.stance.leadLeft);
        EXPECT_NEAR(back.stance.width, d.stance.width, 1e-3f);
        EXPECT_NEAR(back.stance.depth, d.stance.depth, 1e-3f);
        EXPECT_NEAR(back.hipLead, d.hipLead, 1e-3f);
        EXPECT_TRUE(same(back.guard, d.guard)) << d.name;
        for (size_t i = 0; i < d.attacks.size(); ++i) {
            EXPECT_EQ(back.attacks[i].given, d.attacks[i].given) << d.name;
            if (!d.attacks[i].given) continue;
            EXPECT_EQ(back.attacks[i].step, d.attacks[i].step) << d.name;
            EXPECT_NEAR(back.attacks[i].stepLength, d.attacks[i].stepLength, 1e-3f);
            EXPECT_NEAR(back.attacks[i].aimChamber, d.attacks[i].aimChamber, 1e-3f);
            EXPECT_TRUE(same(back.attacks[i].chamber, d.attacks[i].chamber) && same(back.attacks[i].strike, d.attacks[i].strike) &&
                        same(back.attacks[i].end, d.attacks[i].end))
                << d.name;
        }
        ASSERT_EQ(back.handPose.size(), 2u);
        EXPECT_LT(glm::length(back.handPose["index_01_r"] - glm::vec3(10.0f, -20.5f, 30.0f)), 1e-3f);
    }
    EXPECT_GE(styles, 7);

    // Saved over a file: the comment lines above its first brace stay, the rest is the style as it is now.
    const std::filesystem::path file = khy_test::tempRoot() / "khy_test_saved_style.form.json";
    {
        std::ofstream out(file);
        out << "// The master's own words.\n// A second line.\n{ \"name\": \"old\" }\n";
    }
    khy::WeaponFormData d;
    ASSERT_TRUE(longsword(d));
    d.guard.hand = glm::vec3(0.1f, -0.2f, 0.3f);
    std::string why;
    ASSERT_TRUE(khy::saveWeaponFormFile(file, d, &why)) << why;
    std::ifstream in(file);
    std::string first, second;
    std::getline(in, first);
    std::getline(in, second);
    EXPECT_EQ(first, "// The master's own words.");
    EXPECT_EQ(second, "// A second line.");
    khy::WeaponFormData back;
    ASSERT_TRUE(khy::loadWeaponFormFile(file, back, &why)) << why;
    EXPECT_EQ(back.name, "longsword_high_guard");
    EXPECT_LT(glm::length(back.guard.hand - glm::vec3(0.1f, -0.2f, 0.3f)), 1e-3f);
    // A YAML style is not written as JSON under its YAML name.
    EXPECT_FALSE(khy::saveWeaponFormFile(khy_test::tempRoot() / "khy_test_saved_style.form.yml", d, &why));
    std::error_code ec;
    std::filesystem::remove(file, ec);
}

TEST(WeaponForm, TheHandPoseTurnsTheFingersAndTheOtherWristNeverTheMainHand) {
    khy::WeaponFormData d;
    ASSERT_TRUE(longsword(d));
    khy::ModelData rig = human();
    // A finger of two bones on each hand.
    int finger[2] = { -1, -1 }, tip[2] = { -1, -1 }, hand[2] = { -1, -1 };
    for (int s = 0; s < 2; ++s) {
        const std::string e = s == 0 ? "_l" : "_r";
        const float x = s == 0 ? 1.0f : -1.0f;
        for (size_t b = 0; b < rig.bones.size(); ++b)
            if (rig.bones[b].name == "hand" + e) hand[s] = static_cast<int>(b);
        ASSERT_GE(hand[s], 0);
        khy::ModelBone f;
        f.name = "index_01" + e;
        f.parent = hand[s];
        f.localRest = glm::translate(glm::mat4(1.0f), glm::vec3(0.09f * x, 0, 0));
        rig.bones.push_back(f);
        finger[s] = static_cast<int>(rig.bones.size()) - 1;
        khy::ModelBone t;
        t.name = "index_02" + e;
        t.parent = finger[s];
        t.localRest = glm::translate(glm::mat4(1.0f), glm::vec3(0.04f * x, 0, 0));
        rig.bones.push_back(t);
        tip[s] = static_cast<int>(rig.bones.size()) - 1;
    }
    const khy::WeaponFormRig parts = khy::weaponFormRig(rig);
    ASSERT_TRUE(parts.valid());
    khy::WeaponForm form(std::make_shared<const khy::WeaponFormData>(d));
    form.update(kDt);
    const auto posed = [&](const khy::WeaponFormData& style, bool left) {
        std::vector<glm::mat4> bones = khy::poseToModel(rig, restOf(rig));
        khy::applyWeaponForm(rig, bones, parts, style, form.now(), glm::vec3(0, 0, 1), glm::vec3(0, -1, 0), left, 1.0f);
        return bones;
    };
    const std::vector<glm::mat4> plain = posed(d, false);
    khy::WeaponFormData turned = d;
    turned.handPose["index_01_r"] = glm::vec3(0.0f, 0.0f, 60.0f); // the main hand's finger
    turned.handPose["hand_l"] = glm::vec3(0.0f, 30.0f, 0.0f);     // the other hand's wrist
    turned.handPose["hand_r"] = glm::vec3(0.0f, 90.0f, 0.0f);     // the main hand: the keys turn it, this is left out
    turned.handPose["lowerarm_l"] = glm::vec3(45.0f, 0.0f, 0.0f); // not a hand's bone: left out
    const std::vector<glm::mat4> with = posed(turned, false);
    const auto at = [](const std::vector<glm::mat4>& b, int i) { return glm::vec3(b[static_cast<size_t>(i)][3]); };
    const auto turnOf = [](const glm::mat4& a, const glm::mat4& b) {
        const glm::quat q = glm::quat_cast(glm::mat3(glm::inverse(a) * b));
        return glm::degrees(2.0f * std::acos(std::min(1.0f, std::abs(q.w))));
    };
    // Every bone that is not in a hand stands as before, and so does the main hand (and so the weapon).
    for (size_t b = 0; b < plain.size(); ++b) {
        const int i = static_cast<int>(b);
        if (i == hand[0] || i == finger[0] || i == tip[0] || i == finger[1] || i == tip[1]) continue;
        EXPECT_LT(glm::length(at(with, i) - at(plain, i)), 1e-5f) << rig.bones[b].name;
        EXPECT_LT(turnOf(plain[b], with[b]), 0.1f) << rig.bones[b].name;
    }
    // The finger turned 60 degrees about its own joint: the joint stays, its tip goes round it.
    EXPECT_LT(glm::length(at(with, finger[1]) - at(plain, finger[1])), 1e-5f);
    EXPECT_NEAR(turnOf(plain[static_cast<size_t>(finger[1])], with[static_cast<size_t>(finger[1])]), 60.0f, 0.1f);
    EXPECT_NEAR(glm::length(at(with, tip[1]) - at(with, finger[1])), glm::length(at(plain, tip[1]) - at(plain, finger[1])), 1e-4f);
    EXPECT_GT(glm::length(at(with, tip[1]) - at(plain, tip[1])), 0.02f);
    // The other wrist turned 30 degrees where it is; its finger went with it.
    EXPECT_LT(glm::length(at(with, hand[0]) - at(plain, hand[0])), 1e-5f);
    EXPECT_NEAR(turnOf(plain[static_cast<size_t>(hand[0])], with[static_cast<size_t>(hand[0])]), 30.0f, 0.1f);
    EXPECT_GT(glm::length(at(with, finger[0]) - at(plain, finger[0])), 0.02f);
    // A left-handed fighter keeps the clip's fingers for now: nothing of the hand pose is laid on.
    const std::vector<glm::mat4> leftPlain = posed(d, true), leftWith = posed(turned, true);
    for (size_t b = 0; b < leftPlain.size(); ++b) EXPECT_LT(glm::length(at(leftWith, static_cast<int>(b)) - at(leftPlain, static_cast<int>(b))), 1e-5f);
}

} // namespace

// Weapon arts design B (2026-12-05): a key without its own elbow takes one by the hand's height: down and out at the
// waist, up and out (Kees's ox guard elbow) with the hand above the shoulder.
TEST(WeaponForm, TheUsualElbowRisesWithAHighHand) {
    const glm::vec3 low = khy::formMainElbowFor(glm::vec3(0.0f, -0.5f, 0.4f));
    EXPECT_NEAR(glm::dot(low, glm::normalize(khy::formMainElbow())), 1.0f, 1e-4f);
    const glm::vec3 high = khy::formMainElbowFor(glm::vec3(0.05f, 0.35f, 0.12f));
    EXPECT_GT(high.y, 0.8f);
    EXPECT_GT(high.x, 0.4f);
    const glm::vec3 off = khy::formOffElbowFor(glm::vec3(0.05f, 0.35f, 0.12f));
    EXPECT_FLOAT_EQ(off.x, khy::formOffElbow().x); // the other elbow stays down and in (its forearm would cross the head)
    EXPECT_FLOAT_EQ(off.y, khy::formOffElbow().y);
}
