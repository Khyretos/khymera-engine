// What the editor sees of a running game beyond models and lights (task 158,
// khy/EditorWatch.h, docs/EDITOR.md "Effects, sounds, scripts and events"):
// effect libraries listing themselves with the module that made them, their
// emitters and the ones fading out, live layer edits, the voices playing,
// and the scripts' hooks, timers and events. Plain logic, no window.
#include "khy/AudioMixer.h"
#include "khy/EditorWatch.h"
#include "khy/ParticleLibrary.h"
#include "khy/ParticleSim.h"
#include "khy/ScriptVM.h"
#include "khy/DevTools.h"

#include <gtest/gtest.h>
#include <nlohmann/json.hpp>

#include <algorithm>
#include <memory>
#include <string>
#include <vector>

using namespace khy;

namespace {

size_t librariesOwnedBy(const std::string& owner) {
    const auto list = editor::watch::libraries();
    return size_t(std::count_if(list.begin(), list.end(), [&](const editor::watch::Library& l) { return l.owner == owner; }));
}

} // namespace

TEST(EditorWatch, ALibraryListsItselfWithTheModuleThatMadeIt) {
    if (!khy::dev::kEnabled) GTEST_SKIP() << "a shipping build has no editor lists";
    ParticleSim sim(256);
    const size_t before = editor::watch::libraries().size();
    {
        const editor::watch::OwnerScope owner("Water");
        EXPECT_STREQ(editor::watch::currentOwner(), "Water");
        ParticleLibrary lib(sim);
        EXPECT_EQ(editor::watch::libraries().size(), before + 1);
        EXPECT_EQ(librariesOwnedBy("Water"), 1u);
        const auto list = editor::watch::libraries();
        const auto it = std::find_if(list.begin(), list.end(), [&](const editor::watch::Library& l) { return l.library == &lib; });
        ASSERT_NE(it, list.end());
        EXPECT_EQ(it->sim, &sim);
        EXPECT_EQ(editor::watch::library(it->slot), &lib);
        {
            const editor::watch::OwnerScope inner("Scripts"); // a module call inside another's
            EXPECT_STREQ(editor::watch::currentOwner(), "Scripts");
        }
        EXPECT_STREQ(editor::watch::currentOwner(), "Water");
    }
    // Gone with it, and the owner is back to none.
    EXPECT_EQ(editor::watch::libraries().size(), before);
    EXPECT_EQ(librariesOwnedBy("Water"), 0u);
    EXPECT_STREQ(editor::watch::currentOwner(), "");
}

TEST(EditorWatch, EmittersSayWhatTheyAreAndWhenTheyAreDone) {
    if (!khy::dev::kEnabled) GTEST_SKIP() << "a shipping build has no editor lists";
    ParticleSim sim(4000);
    ParticleLibrary lib(sim);
    ASSERT_TRUE(lib.has("campfire"));
    ASSERT_TRUE(lib.has("explosion"));
    const auto fire = lib.start("campfire", { glm::vec3(1.0f, 0.0f, 2.0f) });
    ASSERT_NE(fire, 0u);
    ASSERT_TRUE(lib.play("explosion", { glm::vec3(5.0f, 0.0f, 0.0f) }));
    ASSERT_EQ(lib.emitters().size(), 2u);
    EXPECT_EQ(lib.emitters()[0].name, "campfire");
    EXPECT_LT(lib.emitters()[0].endsAt, 0.0f); // until stopped
    EXPECT_EQ(lib.emitters()[1].name, "explosion");
    EXPECT_GE(lib.emitters()[1].endsAt, 0.0f); // once

    // The explosion runs its course: off the emitters, onto the fading list,
    // with the time its last particle is gone.
    for (int i = 0; i < 240; ++i) lib.update(1.0f / 60.0f);
    ASSERT_EQ(lib.emitters().size(), 1u);
    ASSERT_FALSE(lib.finished().empty());
    const ParticleLibrary::Finished& boom = lib.finished().back();
    EXPECT_EQ(boom.name, "explosion");
    EXPECT_FALSE(boom.stopped);
    const ParticleLibrary::Effect* fx = lib.effect("explosion");
    ASSERT_NE(fx, nullptr);
    EXPECT_NEAR(boom.doneAt - boom.stoppedAt, ParticleLibrary::longestLife(*fx), 1e-4f);
    EXPECT_NEAR(lib.clock(), 4.0f, 1e-3f);

    // Stopping the fire puts it there too, marked as stopped, where it was.
    lib.stop(fire);
    EXPECT_TRUE(lib.emitters().empty());
    EXPECT_EQ(lib.finished().back().name, "campfire");
    EXPECT_TRUE(lib.finished().back().stopped);
    EXPECT_EQ(lib.finished().back().spot.position, glm::vec3(1.0f, 0.0f, 2.0f));
}

TEST(EditorWatch, TheFadingListKeepsOnlyTheLatest) {
    if (!khy::dev::kEnabled) GTEST_SKIP() << "a shipping build has no editor lists";
    ParticleSim sim(20000);
    ParticleLibrary lib(sim);
    for (size_t i = 0; i < ParticleLibrary::kFinishedKept + 10; ++i) lib.stop(lib.start("campfire", {}));
    EXPECT_EQ(lib.finished().size(), ParticleLibrary::kFinishedKept);
}

TEST(EditorWatch, ALayerChangedLiveIsWhatPlays) {
    ParticleSim sim(20000);
    ParticleLibrary lib(sim);
    ParticleLibrary::Effect* fx = lib.editEffect("campfire");
    ASSERT_NE(fx, nullptr);
    ASSERT_FALSE(fx->layers.empty());
    // No stream at all: a started fire sends out nothing.
    for (ParticleLibrary::Layer& l : fx->layers) {
        l.rate = 0.0f;
        l.count = 0.0f;
    }
    lib.start("campfire", {});
    for (int i = 0; i < 30; ++i) lib.update(1.0f / 60.0f);
    EXPECT_EQ(sim.count(), 0u);
    // A big stream: it does, at once, with no restart.
    fx->layers[0].rate = 600.0f;
    fx->layers[0].gpu = false;
    for (int i = 0; i < 30; ++i) lib.update(1.0f / 60.0f);
    EXPECT_GT(sim.count(), 200u);
    EXPECT_EQ(lib.effect("campfire")->layers[0].rate, 600.0f);
    EXPECT_EQ(lib.editEffect("no such effect"), nullptr);
}

TEST(EditorWatch, AVoiceSaysWhatItPlays) {
    AudioMixer m;
    auto sound = std::make_shared<SoundBuffer>();
    sound->sampleRate = 48000;
    sound->samples.assign(48000, 0.25f);
    sound->name = "sounds/door.wav";
    VoiceDesc d;
    d.sound = sound;
    d.position = glm::vec3(2.0f, 0.0f, -3.0f);
    d.gain = 0.7f;
    d.loop = true;
    d.minDistance = 2.0f;
    d.maxDistance = 40.0f;
    const uint32_t id = m.play(d);
    ASSERT_NE(id, 0u);
    std::vector<float> out(4800 * 2);
    m.mix(out.data(), 4800); // a tenth of a second
    const std::vector<ActiveSound> playing = m.activeSounds();
    ASSERT_EQ(playing.size(), 1u);
    const ActiveSound& a = playing[0];
    EXPECT_EQ(a.id, id);
    ASSERT_TRUE(a.sound);
    EXPECT_EQ(a.sound->name, "sounds/door.wav");
    EXPECT_FLOAT_EQ(a.gain, 0.7f);
    EXPECT_TRUE(a.loop);
    EXPECT_FLOAT_EQ(a.minDistance, 2.0f);
    EXPECT_FLOAT_EQ(a.maxDistance, 40.0f);
    EXPECT_NEAR(a.seconds, 0.1, 0.02);
}

TEST(EditorWatch, ScriptsListTheirHooksTimersAndEvents) {
    ScriptVM vm;
    ASSERT_TRUE(vm.runString(R"(
hook.Add("Think", "spin", function(dt)
  local x = dt
end)
hook.Add("Hit", "sparks", function() end)
timer.Create("waves", 5, 0, function() end)
timer.Simple(2, function() end)
)",
                             "level.lua"));
    ASSERT_TRUE(vm.runString(R"(hook.Add("Think", "hud", function() end))", "hud.lua"));
    vm.callHook("Think", 0.016);
    vm.callHook("Think", 0.016);
    vm.callHook("Menu", true); // nobody listens: it still ran
    const ScriptVM::Listing l = vm.listing();
    ASSERT_EQ(l.hooks.size(), 3u);
    // By event, then script.
    EXPECT_EQ(l.hooks[0].event, "Hit");
    EXPECT_EQ(l.hooks[1].event, "Think");
    EXPECT_EQ(l.hooks[1].source, "hud.lua");
    EXPECT_EQ(l.hooks[2].source, "level.lua");
    EXPECT_EQ(l.hooks[2].name, "spin");
    EXPECT_EQ(l.hooks[2].line, 2); // where its function starts
    EXPECT_EQ(l.hooks[0].line, 5);
    ASSERT_EQ(l.timers.size(), 2u);
    const auto waves = std::find_if(l.timers.begin(), l.timers.end(), [](const ScriptVM::TimerInfo& t) { return t.name == "waves"; });
    ASSERT_NE(waves, l.timers.end());
    EXPECT_EQ(waves->source, "level.lua");
    EXPECT_DOUBLE_EQ(waves->interval, 5.0);
    EXPECT_EQ(waves->reps, 0);
    EXPECT_EQ(waves->line, 6);
    EXPECT_EQ(l.fired.at("Think"), 2u);
    EXPECT_EQ(l.fired.at("Menu"), 1u);
    EXPECT_EQ(l.fired.count("Hit"), 0u);

    // A script's reload takes its hooks and timers away with it.
    vm.unload("level.lua");
    const ScriptVM::Listing after = vm.listing();
    EXPECT_EQ(after.hooks.size(), 1u);
    EXPECT_TRUE(after.timers.empty());
}

TEST(EditorWatch, SavedEffectEditsGoOnEveryLibraryAndStay) {
    ParticleSim sim(4000);
    ParticleLibrary before(sim);
    const ParticleLibrary::Effect* fire = before.effect("campfire");
    ASSERT_NE(fire, nullptr);
    ASSERT_GE(fire->layers.size(), 2u);
    // What the editor saves: one effect, its first layer changed.
    ParticleLibrary::Effect changed = *fire;
    changed.layers[0].rate = 123.0f;
    changed.layers[0].colors[0] = glm::vec3(0.1f, 0.9f, 0.2f);
    changed.layers[0].life = { 2.0f, 3.0f };
    auto edits = std::make_shared<nlohmann::json>();
    (*edits)["campfire"] = ParticleLibrary::editsOf(changed);
    ParticleLibrary::setEdits(edits);

    // On the library that was there, and on one made after.
    EXPECT_FLOAT_EQ(before.effect("campfire")->layers[0].rate, 123.0f);
    ParticleLibrary after(sim);
    const ParticleLibrary::Layer& l = after.effect("campfire")->layers[0];
    EXPECT_FLOAT_EQ(l.rate, 123.0f);
    EXPECT_EQ(l.colors[0], glm::vec3(0.1f, 0.9f, 0.2f));
    EXPECT_FLOAT_EQ(l.life.min, 2.0f);
    EXPECT_FLOAT_EQ(l.life.max, 3.0f);
    // What the editor does not change stays as the effect had it.
    EXPECT_EQ(after.effect("campfire")->layers[1].rate, fire->layers[1].rate);
    EXPECT_EQ(l.colorEnd, fire->layers[0].colorEnd);
    // A game loading the effect again keeps the saved change on it.
    ASSERT_TRUE(after.add(nlohmann::json::parse(R"({"campfire": {"layers": [{"kind": "glow", "rate": 5}]}})")));
    EXPECT_FLOAT_EQ(after.effect("campfire")->layers[0].rate, 123.0f);
    // Bad patches are skipped, not fatal.
    ParticleLibrary::Effect e = changed;
    ParticleLibrary::applyEdits(e, nlohmann::json::parse(R"({"layers": [{"rate": "lots", "life": [1]}, 7]})"));
    EXPECT_FLOAT_EQ(e.layers[0].rate, 123.0f);
    ParticleLibrary::setEdits(nullptr);
}

TEST(EditorWatch, AVoicesVolumeCanBeChangedLive) {
    AudioMixer m;
    auto sound = std::make_shared<SoundBuffer>();
    sound->sampleRate = 48000;
    sound->samples.assign(48000, 0.25f);
    VoiceDesc d;
    d.sound = sound;
    d.gain = 0.5f;
    const uint32_t id = m.play(d);
    m.setGain(id, 1.5f);
    ASSERT_EQ(m.activeSounds().size(), 1u);
    EXPECT_FLOAT_EQ(m.activeSounds()[0].gain, 1.5f);
    m.setGain(id, -1.0f); // never below silent
    EXPECT_FLOAT_EQ(m.activeSounds()[0].gain, 0.0f);
}
