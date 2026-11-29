#include "khy/HitboxHistory.h"

#include <gtest/gtest.h>

namespace {

std::vector<khy::HurtBox> bodyAt(const glm::vec3& feet) {
    khy::HurtBox h;
    h.shape = { feet + glm::vec3(0, 0.4f, 0), feet + glm::vec3(0, 1.5f, 0), 0.3f };
    h.part = 0;
    return { h };
}

TEST(HitboxHistory, RewindsEveryoneToWhereTheyWereAndBack) {
    khy::CombatWorld w;
    const khy::CombatantId a = w.add(0), b = w.add(1);
    khy::HitboxHistory history(8);
    // b runs along +x at 6 m/s, 0.1 m a tick; a stands still.
    for (uint32_t tick = 100; tick <= 110; ++tick) {
        const glm::vec3 feet(0.1f * static_cast<float>(tick - 100), 0, -1);
        w.get(b).place(feet, { 0, 0, 1 });
        w.get(b).setHurtBoxes(bodyAt(feet));
        w.get(a).place({ 0, 0, 0 }, { 0, 0, -1 });
        history.record(tick, w);
    }
    EXPECT_EQ(history.newest(), 110u);
    EXPECT_EQ(history.oldest(), 103u);
    EXPECT_FALSE(history.has(102.0f)); // gone from the ring
    EXPECT_FALSE(history.has(110.5f)); // not yet
    EXPECT_FALSE(history.rewind(90.0f, w));
    EXPECT_FLOAT_EQ(w.get(b).feet().x, 1.0f);

    // What a client drawing tick 105 saw: b at x = 0.5.
    ASSERT_TRUE(history.rewind(105.0f, w, a));
    EXPECT_FLOAT_EQ(w.get(b).feet().x, 0.5f);
    EXPECT_FLOAT_EQ(w.get(b).hurtBoxes()[0].shape.a.x, 0.5f);
    // Between ticks: blended, as an interpolating client draws it.
    ASSERT_TRUE(history.rewind(105.25f, w, a));
    EXPECT_NEAR(w.get(b).hurtBoxes()[0].shape.b.x, 0.525f, 1e-5f);
    EXPECT_NEAR(w.get(b).feet().x, 0.525f, 1e-5f);
    history.restore(w);
    EXPECT_FLOAT_EQ(w.get(b).feet().x, 1.0f);
    EXPECT_FLOAT_EQ(w.get(b).hurtBoxes()[0].shape.a.x, 1.0f);
}

TEST(HitboxHistory, ASwingJudgedWhereTheAttackerSawItsTarget) {
    // a's jab reaches 1 m ahead; b was in front of it at tick 5 but has
    // stepped 1.5 m aside by tick 10, when the host gets the swing.
    khy::CombatWorld w;
    const khy::CombatantId a = w.add(0), b = w.add(1);
    khy::HitboxHistory history;
    for (uint32_t tick = 0; tick <= 10; ++tick) {
        const glm::vec3 feet(tick <= 5 ? 0.0f : 1.5f, 0, -1);
        w.get(b).place(feet, { 0, 0, 1 });
        w.get(b).setHurtBoxes(bodyAt(feet));
        w.get(a).place({ 0, 0, 0 }, { 0, 0, -1 });
        history.record(tick, w);
    }
    auto swing = [&](khy::CombatWorld& world) {
        khy::Combatant& c = world.get(a);
        c.clearStrikeVolumes();
        c.setStrikeVolumes({ { { 0, 1.2f, -0.1f }, { 0, 1.2f, -0.2f }, 0.05f } });
        if (!c.attack(khy::AttackDesc::light())) return false;
        for (int i = 0; i < 200 && c.state() != khy::Combatant::State::Active; ++i) world.step(1.0f / 60.0f);
        c.setStrikeVolumes({ { { 0, 1.2f, -0.7f }, { 0, 1.2f, -0.8f }, 0.05f } });
        const bool hit = !world.step(1.0f / 60.0f).empty();
        for (int i = 0; i < 200 && c.state() != khy::Combatant::State::Idle; ++i) world.step(1.0f / 60.0f);
        return hit;
    };
    // Now: b has gone, the swing misses.
    EXPECT_FALSE(swing(w));
    // Where the client saw it: it lands.
    ASSERT_TRUE(history.rewind(5.0f, w, a));
    EXPECT_FLOAT_EQ(w.get(b).feet().x, 0.0f);
    EXPECT_TRUE(swing(w));
    history.restore(w);
    EXPECT_FLOAT_EQ(w.get(b).feet().x, 1.5f);
}

} // namespace
