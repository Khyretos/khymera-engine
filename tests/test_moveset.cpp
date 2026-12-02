// Movesets (task 175): weapons, combo tables, builds, directions, feints, parries (khy/Moveset.h).
#include "khy/Moveset.h"
#include "khy/Steps.h"
#include "khy/ScriptCombat.h"
#include "khy/ScriptVM.h"

#include <gtest/gtest.h>
#include <lua.h>

#include <filesystem>

namespace {

using khy::Build;
using khy::Combatant;
using khy::CombatantId;
using khy::CombatStats;
using khy::CombatWorld;
using khy::ComboRunner;
using khy::GuardSide;
using khy::HitOutcome;
using khy::MoveInput;
using khy::SwingFrom;
using khy::Weapon;

constexpr float kDt = 1.0f / 60.0f;

std::filesystem::path combatDir() { return std::filesystem::path(KHY_SOURCE_DIR) / "assets" / "combat"; }

Weapon weapon(const std::string& name) {
    Weapon w;
    std::string why;
    EXPECT_TRUE(khy::loadWeaponFile(combatDir() / (name + ".combo.json"), w, &why)) << why;
    return w;
}

// Two fighters a metre apart, face to face; `a` swings with a runner.
struct Bout {
    CombatWorld world;
    CombatantId a, b;
    explicit Bout(CombatStats sb = CombatStats::fighter()) {
        a = world.add(0, CombatStats::fighter());
        b = world.add(1, sb);
        world.get(a).place({ 0, 0, 0 }, { 0, 0, -1 });
        world.get(b).place({ 0, 0, -1 }, { 0, 0, 1 });
    }
    std::vector<khy::HitEvent> run(ComboRunner* r, float seconds, std::vector<std::string>* started = nullptr) {
        std::vector<khy::HitEvent> all;
        for ([[maybe_unused]] const float t : khy::stepsBelow<float>(0.0f, seconds, kDt)) {
            if (r) {
                r->update(world.get(a), kDt);
                if (started && r->started()) started->push_back(r->started()->move->id);
            }
            const auto& e = world.step(kDt);
            all.insert(all.end(), e.begin(), e.end());
        }
        return all;
    }
};

TEST(Moveset, EveryShippedWeaponLoadsAndItsTableHolds) {
    std::vector<std::string> errors;
    const std::vector<Weapon> all = khy::loadWeapons(combatDir(), &errors);
    for (const std::string& e : errors) ADD_FAILURE() << e;
    ASSERT_EQ(all.size(), 10u); // sword_shield, greatsword, longsword, montante, spear, halberd, sabre, hammer, dual_blades, bow
    for (const Weapon& w : all) {
        EXPECT_TRUE(w.check().empty()) << w.name;
        for (const auto& m : w.moves) {
            EXPECT_FALSE(m.clipNames().empty()) << w.name << " " << m.id;
            EXPECT_GT(m.attack.momentum, 0.0f) << w.name << " " << m.id;
            // Weight is intention, not slowness: no wind-up past half a second.
            EXPECT_LE(m.attack.windup, 0.5f + (m.shotSpeed > 0.0f ? 0.5f : 0.0f)) << w.name << " " << m.id;
        }
    }
}

TEST(Moveset, BadTablesSayWhatIsWrong) {
    Weapon w;
    std::string why;
    EXPECT_FALSE(khy::loadWeapon(R"({"name":"x","moves":[{"id":"L1","input":"light","opener":true,"next":["L9"]}]})", w, &why));
    EXPECT_NE(why.find("L9"), std::string::npos) << why;
    EXPECT_FALSE(khy::loadWeapon(R"({"name":"x","moves":[{"id":"L1","input":"punch"}]})", w, &why));
    EXPECT_NE(why.find("light or heavy"), std::string::npos) << why;
    EXPECT_FALSE(khy::loadWeapon(R"({"name":"x","moves":[{"id":"L1","input":"light","opener":true}]})", w, &why));
    EXPECT_NE(why.find("heavy"), std::string::npos) << why; // no heavy opener
}

TEST(Moveset, LightChainsThreeTimesHeavyTwice) {
    const Weapon sword = weapon("sword_shield");
    {
        Bout bout;
        ComboRunner r(sword);
        std::vector<std::string> started;
        // Mash light: each press waits in the buffer for the chain window.
        for (int i = 0; i < 3; ++i) {
            r.press(MoveInput::Light);
            bout.run(&r, 0.25f, &started);
        }
        bout.run(&r, 1.5f, &started);
        EXPECT_EQ(started, (std::vector<std::string>{ "L1", "L2", "L3" }));
        EXPECT_EQ(r.step(), 0); // the combo ended once he stood still
    }
    {
        Bout bout;
        ComboRunner r(sword);
        std::vector<std::string> started;
        for (int i = 0; i < 2; ++i) {
            r.press(MoveInput::Heavy);
            bout.run(&r, 0.4f, &started);
        }
        bout.run(&r, 1.2f, &started);
        EXPECT_EQ(started, (std::vector<std::string>{ "H1", "H2" }));
    }
}

TEST(Moveset, LightsAndHeaviesMix) {
    const Weapon sword = weapon("sword_shield");
    Bout bout;
    ComboRunner r(sword);
    std::vector<std::string> started;
    r.press(MoveInput::Light);
    bout.run(&r, 0.25f, &started);
    r.press(MoveInput::Light);
    bout.run(&r, 0.25f, &started);
    r.press(MoveInput::Heavy); // L1 L2 H = the finisher
    bout.run(&r, 1.5f, &started);
    EXPECT_EQ(started, (std::vector<std::string>{ "L1", "L2", "H2_from_L" }));
}

TEST(Moveset, ChainingIsQuickerThanWaiting) {
    // The chain window opens before the recovery ends: L1 -> L2 chained
    // starts sooner than L1, recover, L1 again.
    const Weapon sword = weapon("sword_shield");
    const auto secondStart = [&](bool chain) {
        Bout bout;
        ComboRunner r(sword);
        r.press(MoveInput::Light);
        float t = 0.0f;
        int starts = 0;
        for (const float step : khy::stepsBelow<float>(0.0f, 3.0f, kDt)) {
            if (starts >= 2) break;
            t = step;
            Combatant& c = bout.world.get(bout.a);
            if (starts == 1 && (chain ? c.canAttack() : c.state() == Combatant::State::Idle)) r.press(MoveInput::Light);
            r.update(c, kDt);
            if (r.started()) ++starts;
            bout.world.step(kDt);
        }
        return t;
    };
    EXPECT_LT(secondStart(true) + 0.05f, secondStart(false));
}

TEST(Moveset, AFeintTakesBackTheWindupNotTheSwing) {
    const Weapon sword = weapon("sword_shield");
    Bout bout;
    ComboRunner r(sword);
    r.press(MoveInput::Heavy);
    bout.run(&r, 2 * kDt);
    Combatant& a = bout.world.get(bout.a);
    ASSERT_EQ(a.state(), Combatant::State::Windup);
    const float before = a.stamina();
    EXPECT_TRUE(r.feint(a));
    EXPECT_EQ(a.state(), Combatant::State::Idle);
    EXPECT_LT(a.stamina(), before);
    EXPECT_TRUE(bout.run(&r, 1.0f).empty()); // nothing landed
    // Committed: once the active part starts, no feint.
    r.press(MoveInput::Light);
    for (int i = 0; i < 60 && a.state() != Combatant::State::Active; ++i) bout.run(&r, kDt);
    ASSERT_EQ(a.state(), Combatant::State::Active);
    EXPECT_FALSE(r.feint(a));
}

TEST(Moveset, DirectionsAndHandedness) {
    // Two hands on the hilt: a side the clip isn't authored from plays it mirrored.
    const Weapon great = weapon("greatsword");
    Bout bout;
    ComboRunner r(great);
    r.press(MoveInput::Light, SwingFrom::Left);
    bout.run(&r, kDt);
    ASSERT_TRUE(r.started());
    EXPECT_EQ(r.started()->from, SwingFrom::Left);
    EXPECT_TRUE(r.started()->mirror); // L1 is authored from the right
    EXPECT_EQ(bout.world.get(bout.a).currentAttack().from, SwingFrom::Left);

    // One hand (task 175b): mirroring would swing the empty hand, so the clip keeps its own side.
    const Weapon sword = weapon("sword_shield");
    Bout one;
    ComboRunner o(sword);
    o.press(MoveInput::Light, SwingFrom::Left);
    one.run(&o, kDt);
    ASSERT_TRUE(o.started());
    EXPECT_EQ(o.started()->from, SwingFrom::Right);
    EXPECT_FALSE(o.started()->mirror);

    Bout lefty;
    ComboRunner l(sword, Build::medium(), khy::Hand::Left);
    l.press(MoveInput::Light); // no side asked: his own side, the mirrored one
    lefty.run(&l, kDt);
    ASSERT_TRUE(l.started());
    EXPECT_EQ(l.started()->from, SwingFrom::Left);
    EXPECT_TRUE(l.started()->mirror);
}

TEST(Moveset, ADirectionalGuardHoldsOnlyItsSide) {
    CombatStats guarded = CombatStats::fighter();
    guarded.directionalGuard = true;
    const Weapon sword = weapon("sword_shield");
    for (const bool rightSide : { true, false }) {
        Bout bout(guarded);
        Combatant& b = bout.world.get(bout.b);
        // A swing from the attacker's right arrives on b's left.
        b.setGuard(rightSide ? GuardSide::Left : GuardSide::Right);
        b.setBlocking(true);
        bout.run(nullptr, 0.5f); // past the parry window
        ComboRunner r(sword);
        r.press(MoveInput::Light, SwingFrom::Right);
        const auto hits = bout.run(&r, 0.6f);
        ASSERT_FALSE(hits.empty());
        if (rightSide) {
            EXPECT_EQ(hits[0].outcome, HitOutcome::Blocked);
        } else {
            EXPECT_EQ(hits[0].outcome, HitOutcome::Hit);
            EXPECT_TRUE(hits[0].wrongGuard);
        }
    }
}

TEST(Moveset, AParryThrowsTheSwingBack) {
    const Weapon sword = weapon("sword_shield");
    Bout bout;
    ComboRunner r(sword);
    r.press(MoveInput::Heavy);
    Combatant& b = bout.world.get(bout.b);
    b.stats().parryReturn = 1.5f;
    std::vector<khy::HitEvent> hits;
    for (int i = 0; i < 90 && hits.empty(); ++i) {
        // Raise the block just before the blow lands.
        if (bout.world.get(bout.a).state() == Combatant::State::Windup && bout.world.get(bout.a).windupLeft() < 0.08f) b.setBlocking(true);
        hits = bout.run(&r, kDt);
    }
    ASSERT_EQ(hits.size(), 1u);
    EXPECT_EQ(hits[0].outcome, HitOutcome::Parried);
    const float momentum = bout.world.get(bout.a).currentAttack().momentum;
    EXPECT_NEAR(glm::length(hits[0].returned), 1.5f * momentum, 1e-3f);
    EXPECT_GT(hits[0].returned.z, 0.0f); // toward the attacker (+z)
    EXPECT_EQ(bout.world.get(bout.a).state(), Combatant::State::Stunned);
}

TEST(Moveset, ALightBuildIsFasterAndHitsSofter) {
    const Weapon sword = weapon("sword_shield");
    const khy::ComboMove& l1 = *sword.find("L1");
    const khy::AttackDesc light = khy::moveAttack(l1, Build::light(), SwingFrom::Right);
    const khy::AttackDesc medium = khy::moveAttack(l1, Build::medium(), SwingFrom::Right);
    const khy::AttackDesc heavy = khy::moveAttack(l1, Build::heavy(), SwingFrom::Right);
    EXPECT_LT(light.windup, medium.windup);
    EXPECT_LT(medium.windup, heavy.windup);
    EXPECT_LT(light.damage, medium.damage);
    EXPECT_LT(medium.damage, heavy.damage);
    EXPECT_FLOAT_EQ(medium.windup, l1.attack.windup);
    // A heavy body is pushed less by the same blow.
    for (const bool heavyTarget : { false, true }) {
        CombatStats s = heavyTarget ? Build::heavy().apply(CombatStats::fighter()) : Build::light().apply(CombatStats::fighter());
        Bout bout(s);
        ComboRunner r(sword);
        r.press(MoveInput::Light);
        const auto hits = bout.run(&r, 0.6f);
        ASSERT_FALSE(hits.empty());
        static float lightPush = 0.0f;
        if (!heavyTarget) lightPush = glm::length(hits[0].push);
        else EXPECT_LT(glm::length(hits[0].push), lightPush);
    }
}

TEST(Moveset, ABowLetsItsArrowGoAtTheEndOfTheDraw) {
    const Weapon bow = weapon("bow");
    Bout bout;
    bout.world.get(bout.b).place({ 0, 0, -20 }, { 0, 0, 1 }); // far away
    ComboRunner r(bow);
    r.press(MoveInput::Heavy);
    float shotAt = -1.0f, speed = 0.0f;
    for (const float t : khy::stepsBelow<float>(0.0f, 2.0f, kDt)) {
        if (shotAt >= 0.0f) break;
        r.update(bout.world.get(bout.a), kDt);
        bout.world.step(kDt);
        if (r.shot() > 0.0f) {
            shotAt = t;
            speed = r.shot();
        }
    }
    EXPECT_NEAR(shotAt, 0.9f, 0.05f); // the full draw
    EXPECT_FLOAT_EQ(speed, 70.0f);
}

TEST(Moveset, TiredFightersCantChainForever) {
    const Weapon hammer = weapon("hammer");
    Bout bout;
    ComboRunner r(hammer);
    int starts = 0;
    for (int i = 0; i < 12; ++i) {
        r.press(MoveInput::Heavy);
        for ([[maybe_unused]] const float t : khy::stepsBelow<float>(0.0f, 0.3f, kDt)) {
            r.update(bout.world.get(bout.a), kDt);
            if (r.started()) ++starts;
            bout.world.step(kDt);
        }
    }
    EXPECT_LT(starts, 8); // 30 stamina a swing from 100
}

// combat.* from Lua: a light x3 chain lands, a wrong guard lets it through, mistakes say why.
struct LuaFight {
    khy::ScriptVM vm;
    khy::ScriptCombat combat;
    LuaFight() {
        combat.setFolders({ combatDir() });
        combat.bind(vm, nullptr);
        vm.onUnload = [this](const std::string& source) { combat.release(source); };
    }
    bool run(const std::string& code) { return vm.runString(code, "console"); }
    std::string str(const char* name) {
        vm.pushEnv("console");
        lua_getfield(vm.state(), -1, name);
        std::string v = lua_isstring(vm.state(), -1) ? lua_tostring(vm.state(), -1) : "";
        lua_pop(vm.state(), 2);
        return v;
    }
    std::string error() const { return vm.errors().empty() ? std::string() : vm.errors().back().message; }
};

TEST(ScriptCombat, AFightFromLua) {
    LuaFight f;
    ASSERT_TRUE(f.run(R"(
      local names = {}
      for _, w in ipairs(combat.weapons()) do names[#names + 1] = w.name end
      weapons = table.concat(names, ",")
      local a = combat.add({ team = 0, weapon = "sword_shield", build = "light", pos = Vec(0, 0, 0), facing = Vec(0, 0, -1) })
      local b = combat.add({ team = 1, weapon = "hammer", build = "heavy", pos = Vec(0, 0, -1), facing = Vec(0, 0, 1) })
      combat.block(b, true, "right")   -- the guard up on its right ...
      local moves, outcomes = {}, {}
      for i = 1, 120 do
        if i == 1 or i == 15 or i == 30 then combat.press(a, "light", "right") end -- ... the swings land on its left
        for _, e in ipairs(combat.step(1 / 60)) do outcomes[#outcomes + 1] = e.outcome .. (e.wrongGuard and "!" or "") end
        local s = combat.started(a)
        if s then moves[#moves + 1] = s.move .. ":" .. s.from .. (s.mirror and "m" or "") end
      end
      chain = table.concat(moves, ",")
      landed = table.concat(outcomes, ",")
      local info = combat.info(b)
      hurt = tostring(info.health < info.maxHealth)
      build = combat.info(a).build
    )")) << f.error();
    EXPECT_EQ(f.str("weapons"), "bow,dual_blades,greatsword,halberd,hammer,longsword,montante,sabre,spear,sword_shield");
    // One hand (task 175b): each swing keeps its clip's own side; mirroring it onto "right" swung the
    // empty hand.
    EXPECT_EQ(f.str("chain"), "L1:right,L2:left,L3:top");
    EXPECT_NE(f.str("landed").find("hit!"), std::string::npos) << f.str("landed");
    EXPECT_EQ(f.str("hurt"), "true");
    EXPECT_EQ(f.str("build"), "light");
    EXPECT_EQ(f.combat.fighters(), 2u);
}

TEST(ScriptCombat, MistakesSayWhatIsAllowed) {
    LuaFight f;
    EXPECT_FALSE(f.run(R"(combat.add({ weapon = "spoon" }))"));
    EXPECT_NE(f.error().find("spoon"), std::string::npos) << f.error();
    EXPECT_FALSE(f.run(R"(local a = combat.add({}) combat.press(a, "kick"))"));
    EXPECT_NE(f.error().find("light or heavy"), std::string::npos) << f.error();
    EXPECT_FALSE(f.run(R"(local a = combat.add({}) combat.press(a, "light", "under"))"));
    EXPECT_NE(f.error().find("left, right, top"), std::string::npos) << f.error();
    EXPECT_FALSE(f.run(R"(combat.info(99))"));
    EXPECT_NE(f.error().find("not a fighter"), std::string::npos) << f.error();
    EXPECT_FALSE(f.run(R"(combat.add({ build = { mass = 5 } }))"));
    EXPECT_NE(f.error().find("20-400"), std::string::npos) << f.error();
}

} // namespace
