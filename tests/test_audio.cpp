#include "khy/AudioBackend.h"
#include "khy/AudioMixer.h"
#include "khy/Steps.h"
#include "khy/ImpactSynth.h"
#include "khy/Index.h"
#include "khy/modules/AudioModule.h"
#include "khy/modules/SoundVisualizerModule.h"

#include <gtest/gtest.h>
#include <glm/gtc/constants.hpp>

#include <atomic>
#include <chrono>
#include <condition_variable>
#include <mutex>
#include <algorithm>
#include <cmath>
#include <memory>
#include <cstdio>

using namespace khy;

namespace {

SoundHandle sine(float freq, float seconds, int rate = 48000, float amp = 0.5f) {
    auto b = std::make_shared<SoundBuffer>();
    b->sampleRate = rate;
    b->samples.resize(size_t(seconds * static_cast<float>(rate)));
    for (size_t i = 0; i < b->samples.size(); ++i) b->samples[i] = amp * std::sin(glm::two_pi<float>() * freq * float(i) / float(rate));
    return b;
}

struct Energy { double left = 0, right = 0; };
Energy mixEnergy(AudioMixer& m, int frames) {
    std::vector<float> out(size_t(frames) * 2);
    m.mix(out.data(), frames);
    Energy e;
    for (int i = 0; i < frames; ++i) { e.left += static_cast<double>(out[khy::toIndex(2 * i)] * out[khy::toIndex(2 * i)]); e.right += static_cast<double>(out[khy::toIndex(2 * i + 1)] * out[khy::toIndex(2 * i + 1)]); }
    return e;
}

// Time until the envelope stays below `db` (relative to the peak).
float ringTime(const SoundBuffer& b, float db = -40.0f) {
    float peak = 0;
    for (float s : b.samples) peak = std::max(peak, std::fabs(s));
    const float thr = peak * std::pow(10.0f, db / 20.0f);
    size_t last = 0;
    for (size_t i = 0; i < b.samples.size(); ++i) if (std::fabs(b.samples[i]) > thr) last = i;
    return float(last) / float(b.sampleRate);
}

// Spectral centroid (Hz) of the first 50 ms: "how bright". A plain DFT
// at 25 Hz steps; slow, but this is a test.
float brightness(const SoundBuffer& b) {
    const size_t n = std::min(b.samples.size(), size_t(b.sampleRate / 20));
    double num = 0, den = 0;
    for (const float f : khy::stepsBelow<float>(25.0f, 16000.0f, 25.0f)) {
        const double w = glm::two_pi<double>() * static_cast<double>(f) / b.sampleRate;
        double re = 0, im = 0;
        for (size_t i = 0; i < n; ++i) { re += static_cast<double>(b.samples[i]) * std::cos(w * static_cast<double>(i)); im += static_cast<double>(b.samples[i]) * std::sin(w * static_cast<double>(i)); }
        const double mag = std::sqrt(re * re + im * im);
        num += static_cast<double>(f) * mag;
        den += mag;
    }
    return den > 0 ? float(num / den) : 0.0f;
}

float peak(const SoundBuffer& b) {
    float p = 0;
    for (float s : b.samples) p = std::max(p, std::fabs(s));
    return p;
}

} // namespace

TEST(AudioMixer, SoundOnTheRightIsLouderOnTheRight) {
    AudioMixer m;
    Listener l; // at origin looking down -Z
    m.setListener(l);
    VoiceDesc d;
    d.sound = sine(440, 0.5f);
    d.position = glm::vec3(3, 0, 0);
    ASSERT_NE(m.play(d), 0u);
    Energy e = mixEnergy(m, 4800);
    EXPECT_GT(e.right, e.left * 4.0);
}

TEST(AudioMixer, AzimuthAndBehind) {
    Listener l;
    auto ahead = AudioMixer::spatialize(l, glm::vec3(0, 0, -5), 1, 50);
    auto right = AudioMixer::spatialize(l, glm::vec3(5, 0, 0), 1, 50);
    auto back = AudioMixer::spatialize(l, glm::vec3(0, 0, 5), 1, 50);
    EXPECT_NEAR(ahead.azimuth, 0.0f, 1e-4f);
    EXPECT_NEAR(right.azimuth, glm::half_pi<float>(), 1e-4f);
    EXPECT_FALSE(ahead.behind);
    EXPECT_TRUE(back.behind);
}

TEST(AudioMixer, DistanceAttenuatesAndCullsBeyondMax) {
    Listener l;
    auto near = AudioMixer::spatialize(l, glm::vec3(0, 0, -1), 1, 50);
    auto mid = AudioMixer::spatialize(l, glm::vec3(0, 0, -10), 1, 50);
    auto far = AudioMixer::spatialize(l, glm::vec3(0, 0, -60), 1, 50);
    EXPECT_FLOAT_EQ(near.gain, 1.0f);
    EXPECT_NEAR(mid.gain, 0.1f, 1e-4f);
    EXPECT_EQ(far.gain, 0.0f);

    AudioMixer m;
    VoiceDesc d;
    d.sound = sine(440, 0.2f);
    d.position = glm::vec3(0, 0, -100);
    EXPECT_EQ(m.play(d), 0u); // out of range: never takes a voice
    EXPECT_EQ(m.droppedCount(), 1u);
}

TEST(AudioMixer, OcclusionMuffles) {
    // Same 6 kHz tone, clear vs behind a wall (transmission 0.3): much less
    // energy, and more than the gain alone would explain (the low-pass).
    auto run = [](float transmission) {
        AudioMixer m;
        VoiceDesc d;
        d.sound = sine(6000, 0.3f);
        d.position = glm::vec3(0, 0, -1);
        uint32_t id = m.play(d);
        m.setTransmission(id, transmission);
        Energy e = mixEnergy(m, 9600);
        return e.left + e.right;
    };
    const double clear = run(1.0f), walled = run(0.3f);
    EXPECT_LT(walled, clear * 0.3 * 0.3 * 0.5); // gain^2 would be 0.09; the filter takes at least half again
}

// A run with a fixed frame time (KHY_FIXED_DT) mixes on the game clock:
// with a sound card open, the music's bars ran on real time, so a recipe
// drawn faster than real time quit before its "tense" segment began.
// Row 28: each kind of destruction sound has its own volume, picked by the event's name parts; other events keep 1.
TEST(AudioModule, EachKindOfDestructionSoundHasItsOwnVolume) {
    AudioModule a;
    a.settings.impactVolume = 0.5f;
    a.settings.crumbleVolume = 0.25f;
    a.settings.glassVolume = 1.5f;
    a.settings.gunfireVolume = 0.0f;
    a.settings.explosionVolume = 3.0f; // kept within 0..2
    EXPECT_FLOAT_EQ(a.eventVolume("impact.stone"), 0.5f);
    EXPECT_FLOAT_EQ(a.eventVolume("impact"), 0.5f);
    EXPECT_FLOAT_EQ(a.eventVolume("break.stone"), 0.25f);
    EXPECT_FLOAT_EQ(a.eventVolume("break.wood"), 0.25f);
    EXPECT_FLOAT_EQ(a.eventVolume("break.glass"), 1.5f);
    EXPECT_FLOAT_EQ(a.eventVolume("gun.rifle"), 0.0f);
    EXPECT_FLOAT_EQ(a.eventVolume("cb.gun.handgun"), 0.0f);
    EXPECT_FLOAT_EQ(a.eventVolume("explosion"), 2.0f);
    EXPECT_FLOAT_EQ(a.eventVolume("gunpowder.keg"), 1.0f); // a whole part only
    EXPECT_FLOAT_EQ(a.eventVolume("footstep.wood"), 1.0f);
    EXPECT_FLOAT_EQ(a.eventVolume("ui.focus"), 1.0f);
}

// Row 28 round 2 (BUILD 149e44c85: the KHY_OPTION_BREAK_SOUNDS=off film still had sound): "off" silences every destruction
// kind, also with a script's volumes at 1 and its breakSounds back on; "breaks" only the crumbles and shatters.
TEST(AudioModule, BreakSoundsOffSilencesEveryDestructionSound) {
    EXPECT_EQ(AudioModule::breakSoundsOption("off"), 2);
    EXPECT_EQ(AudioModule::breakSoundsOption("0"), 2);
    EXPECT_EQ(AudioModule::breakSoundsOption("breaks"), 1);
    EXPECT_EQ(AudioModule::breakSoundsOption("on"), 0);
    AudioModule a;
    a.forceDestructionOff(2);
    a.settings.breakSounds = true; // as audio.impacts{breakSounds = true} would
    for (const char* e : { "impact.stone", "break.stone", "break.glass", "gun.rifle", "cb.gun.handgun", "explosion" }) EXPECT_FLOAT_EQ(a.eventVolume(e), 0.0f) << e;
    EXPECT_FLOAT_EQ(a.eventVolume("footstep.wood"), 1.0f);
    EXPECT_FLOAT_EQ(a.eventVolume("ui.focus"), 1.0f);
    EXPECT_EQ(a.forcedQuiet(), 6u);
    AudioModule b;
    b.forceDestructionOff(1);
    EXPECT_FALSE(b.settings.breakSounds);
    EXPECT_FLOAT_EQ(b.eventVolume("break.wood"), 0.0f);
    EXPECT_FLOAT_EQ(b.eventVolume("impact.stone"), 1.0f);
    EXPECT_FLOAT_EQ(b.eventVolume("gun.rifle"), 1.0f);
}

// Row 28: a material's break sound from its name, any case; a wood panel is no window, the rest crumbles as stone.
// G953: the editor's Assistant ping in a project with no sound library logged "No sound for 'ui.activate' (no sound
// library): silent" while its generated chime played. The line now says what the caller plays in its place.
TEST(AudioModule, AMissingSoundSaysWhatPlaysInItsPlace) {
    const AudioModule::MissingSound chime = AudioModule::missingSoundLine("ui.activate", true, true);
    EXPECT_EQ(chime.line, "No sound for 'ui.activate' (no sound library): the generated one plays");
    EXPECT_FALSE(chime.warning);
    const AudioModule::MissingSound gun = AudioModule::missingSoundLine("gun.rifle", true, false); // nothing is made for a gun
    EXPECT_EQ(gun.line, "No sound for 'gun.rifle' (no sound library): silent");
    EXPECT_FALSE(gun.warning); // loadLibrary already said there is no library
    const AudioModule::MissingSound gap = AudioModule::missingSoundLine("gun.rifle", false, false);
    EXPECT_EQ(gap.line, "No sound for 'gun.rifle' in the sound library: silent");
    EXPECT_TRUE(gap.warning); // a library that lacks it: a real gap
    const AudioModule::MissingSound step = AudioModule::missingSoundLine("footstep.grass", false, true);
    EXPECT_EQ(step.line, "No sound for 'footstep.grass' in the sound library: the generated one plays");
    EXPECT_FALSE(step.warning);
}

TEST(AudioModule, BreakSoundKindFromTheMaterialsName) {
    EXPECT_EQ(AudioModule::breakKind("safety_glass"), "glass");
    EXPECT_EQ(AudioModule::breakKind("Window frame"), "glass");
    EXPECT_EQ(AudioModule::breakKind("wood_panel"), "wood");
    EXPECT_EQ(AudioModule::breakKind("OSB"), "wood");
    EXPECT_EQ(AudioModule::breakKind("Rebar"), "metal");
    EXPECT_EQ(AudioModule::breakKind("aluminium"), "metal");
    EXPECT_EQ(AudioModule::breakKind("pvc_pipe"), "plastic");
    EXPECT_EQ(AudioModule::breakKind("Brick"), "stone");
    EXPECT_EQ(AudioModule::breakKind("concrete"), "stone");
    EXPECT_EQ(AudioModule::breakKind(""), "stone");
}

// Row 28: a frame's breaks become few sounds: one wall in many bodies is one crumble as heavy as all of it, glass beside
// it is its own sound, a chip is left to its landing knock, the heaviest first, at most maxBreaksPerFrame, and the
// loudness is a log scale from breakQuietKg (0) to breakFullKg (1).
TEST(AudioModule, BreaksOfOneKindCloseTogetherAreOneSoundHeaviestFirst) {
    AudioModule a; // breakMerge 2 m, breakQuietKg 0.3, breakFullKg 300, maxBreaksPerFrame 4
    std::vector<AudioModule::BreakHeard> heard;
    heard.push_back({ glm::vec3(0, 1, 0), "glass", 0, 5.0f });
    heard.push_back({ glm::vec3(0, 0, 0), "brick", 0, 10.0f });
    heard.push_back({ glm::vec3(1, 0, 0), "Brick", 0, 20.0f });       // 1 m from the first brick: the same crumble
    heard.push_back({ glm::vec3(50, 0, 0), "plank", 0, 0.2f });       // a chip
    const std::vector<AudioModule::BreakSound> s = a.planBreakSounds(heard);
    ASSERT_EQ(s.size(), 2u);
    EXPECT_EQ(s[0].event, "break.stone");
    EXPECT_FLOAT_EQ(s[0].mass, 30.0f);
    EXPECT_NEAR(s[0].intensity, 2.0f / 3.0f, 1e-4f); // log(30 / 0.3) / log(300 / 0.3)
    EXPECT_FLOAT_EQ(s[0].at.x, 0.0f);                 // where the first of them was
    EXPECT_EQ(s[1].event, "break.glass");
    EXPECT_FLOAT_EQ(s[1].mass, 5.0f);
    EXPECT_GT(s[1].intensity, 0.0f);
    EXPECT_LT(s[1].intensity, s[0].intensity);

    // Far apart they are sounds of their own, capped at maxBreaksPerFrame, the heaviest kept; past breakFullKg is full.
    heard.clear();
    for (int i = 0; i < 6; ++i) heard.push_back({ glm::vec3(10.0f * float(i), 0, 0), "concrete", 0, 100.0f * float(i + 1) });
    const std::vector<AudioModule::BreakSound> capped = a.planBreakSounds(heard);
    ASSERT_EQ(capped.size(), 4u);
    EXPECT_FLOAT_EQ(capped[0].mass, 600.0f);
    EXPECT_FLOAT_EQ(capped[3].mass, 300.0f);
    EXPECT_FLOAT_EQ(capped[0].intensity, 1.0f);
    EXPECT_NEAR(capped[3].intensity, 1.0f, 1e-4f);

    a.settings.breakMerge = 0.5f; // the two bricks 1 m apart are two sounds now
    heard = { { glm::vec3(0, 0, 0), "brick", 0, 10.0f }, { glm::vec3(1, 0, 0), "brick", 0, 20.0f } };
    EXPECT_EQ(a.planBreakSounds(heard).size(), 2u);
}

TEST(AudioModule, AFixedFrameTimeRunsSilentUnlessAskedForSound) {
    EXPECT_TRUE(AudioModule::wantsDevice(true, nullptr, nullptr));
    EXPECT_TRUE(AudioModule::wantsDevice(true, nullptr, ""));
    EXPECT_FALSE(AudioModule::wantsDevice(true, nullptr, "60"));
    EXPECT_TRUE(AudioModule::wantsDevice(true, "on", "60"));
    EXPECT_TRUE(AudioModule::wantsDevice(true, "1", "60"));
    EXPECT_FALSE(AudioModule::wantsDevice(true, "off", nullptr));
    EXPECT_FALSE(AudioModule::wantsDevice(true, "0", nullptr));
    // 102d: a fixed-step run (even KHY_AUDIO=on) decodes in the asking frame, so a sound starts on the same frame every run.
    EXPECT_TRUE(AudioModule::decodesOnWorker(true, true, nullptr));
    EXPECT_FALSE(AudioModule::decodesOnWorker(true, true, "60"));
    EXPECT_FALSE(AudioModule::decodesOnWorker(true, false, nullptr));
    EXPECT_FALSE(AudioModule::decodesOnWorker(false, true, nullptr));
    EXPECT_FALSE(AudioModule::wantsDevice(false, "on", nullptr)); // a game that never wants a device
    EXPECT_FALSE(AudioModule::wantsDevice(false, nullptr, nullptr));
}

// The settings menu's volumes reach the mixer (they used to be stored
// and never applied).
TEST(AudioModule, PlayerVolumesSetMixerGains) {
    AudioMixer m(48000, 2);
    EngineSettings::Audio v;
    v.master = 50;
    v.music = 20;
    v.effects = 70;
    v.muteWhenUnfocused = true;
    AudioModule::applyVolumes(m, v, true);
    EXPECT_FLOAT_EQ(m.masterGain, 0.5f);
    EXPECT_FLOAT_EQ(m.categoryGain[size_t(SoundCategory::Music)], 0.2f);
    EXPECT_FLOAT_EQ(m.categoryGain[size_t(SoundCategory::Impact)], 0.7f);
    EXPECT_FLOAT_EQ(m.categoryGain[size_t(SoundCategory::Ambient)], 0.7f);
    EXPECT_FLOAT_EQ(m.categoryGain[size_t(SoundCategory::Voice)], 1.0f);
    AudioModule::applyVolumes(m, v, false);
    EXPECT_FLOAT_EQ(m.masterGain, 0.0f);
    v.muteWhenUnfocused = false;
    AudioModule::applyVolumes(m, v, false);
    EXPECT_FLOAT_EQ(m.masterGain, 0.5f);
    v.master = 250; // out of range from a hand-edited file
    AudioModule::applyVolumes(m, v, true);
    EXPECT_FLOAT_EQ(m.masterGain, 1.0f);
}

// G550: the editor silences a paused game (its music went on after Kees left the game); its own previews (Ui) still play.
TEST(AudioModule, ASilencedGameKeepsOnlyTheEditorsPreviews) {
    AudioMixer m(48000, 2);
    EngineSettings::Audio v;
    AudioModule::applyVolumes(m, v, true, true);
    for (SoundCategory c : {SoundCategory::Music, SoundCategory::Ambient, SoundCategory::Impact, SoundCategory::Footstep, SoundCategory::Voice, SoundCategory::Alert})
        EXPECT_FLOAT_EQ(m.categoryGain[size_t(c)], 0.0f) << soundCategoryName(c);
    EXPECT_FLOAT_EQ(m.categoryGain[size_t(SoundCategory::Ui)], 0.8f);
    EXPECT_GT(m.masterGain, 0.0f);
    AudioModule::applyVolumes(m, v, true, false); // playing again: the player's own volumes
    EXPECT_FLOAT_EQ(m.categoryGain[size_t(SoundCategory::Music)], 0.6f);
}

TEST(AudioMixer, VoiceBudgetStealsTheQuietest) {
    AudioMixer m(48000, 2);
    VoiceDesc loud, quiet, medium;
    loud.sound = quiet.sound = medium.sound = sine(300, 1.0f);
    loud.position = glm::vec3(0, 0, -1);
    quiet.position = glm::vec3(0, 0, -30);
    medium.position = glm::vec3(0, 0, -5);
    const uint32_t a = m.play(loud), b = m.play(quiet);
    ASSERT_NE(a, 0u);
    ASSERT_NE(b, 0u);
    const uint32_t c = m.play(medium);
    EXPECT_NE(c, 0u);
    EXPECT_TRUE(m.isPlaying(a));
    EXPECT_FALSE(m.isPlaying(b));
    EXPECT_EQ(m.stolenCount(), 1u);
    // Quieter than everything playing: dropped.
    VoiceDesc tiny = quiet;
    tiny.position = glm::vec3(0, 0, -40);
    EXPECT_EQ(m.play(tiny), 0u);
    EXPECT_EQ(m.voiceCount(), 2u);
}

TEST(AudioMixer, FinishedVoicesAreRemovedLoopsAreNot) {
    AudioMixer m;
    VoiceDesc once, loop;
    once.sound = loop.sound = sine(200, 0.01f); // 480 samples
    once.spatial = loop.spatial = false;
    loop.loop = true;
    const uint32_t a = m.play(once), b = m.play(loop);
    std::vector<float> out(size_t{2048} * 2);
    m.mix(out.data(), 2048);
    EXPECT_FALSE(m.isPlaying(a));
    EXPECT_TRUE(m.isPlaying(b));
}

TEST(AudioMixer, ResamplesOtherRates) {
    // A 22.05 kHz, 0.5 s sound lasts 0.5 s at 48 kHz too.
    AudioMixer m(48000);
    VoiceDesc d;
    d.sound = sine(440, 0.5f, 22050);
    d.spatial = false;
    const uint32_t id = m.play(d);
    std::vector<float> out(size_t{4800} * 2);
    for (int i = 0; i < 4; ++i) m.mix(out.data(), 4800); // 0.4 s
    EXPECT_TRUE(m.isPlaying(id));
    for (int i = 0; i < 2; ++i) m.mix(out.data(), 4800); // 0.6 s
    EXPECT_FALSE(m.isPlaying(id));
}

TEST(AudioMixer, OutputStaysInRangeWithManyVoices) {
    AudioMixer m(48000, 64);
    for (int i = 0; i < 64; ++i) {
        VoiceDesc d;
        d.sound = sine(100.0f + 37.0f * static_cast<float>(i), 0.2f, 48000, 1.0f);
        d.spatial = false;
        m.play(d);
    }
    std::vector<float> out(size_t{4800} * 2);
    m.mix(out.data(), 4800);
    for (float s : out) ASSERT_LE(std::fabs(s), 1.0f);
}

TEST(ImpactSynth, SameSeedSameSoundDifferentSeedDifferent) {
    AudioMaterialTable t;
    ImpactParams p;
    p.seed = 42;
    SoundBuffer a = synthesizeImpact(t.get(AudioMaterialTable::Wood), p);
    SoundBuffer b = synthesizeImpact(t.get(AudioMaterialTable::Wood), p);
    p.seed = 43;
    SoundBuffer c = synthesizeImpact(t.get(AudioMaterialTable::Wood), p);
    ASSERT_EQ(a.samples.size(), b.samples.size());
    EXPECT_EQ(a.samples, b.samples);
    EXPECT_NE(a.samples, c.samples);
}

TEST(ImpactSynth, MaterialsAreDistinguishable) {
    // What a blind player relies on: metal and glass ring, stone and dirt
    // don't; glass is brightest, rubber and dirt are dullest.
    AudioMaterialTable t;
    ImpactParams p;
    auto get = [&](uint32_t id) { return synthesizeImpact(t.get(id), p); };
    SoundBuffer metal = get(AudioMaterialTable::Metal), glass = get(AudioMaterialTable::Glass), wood = get(AudioMaterialTable::Wood),
                stone = get(AudioMaterialTable::Stone), rubber = get(AudioMaterialTable::Rubber), dirt = get(AudioMaterialTable::Dirt);
    EXPECT_GT(ringTime(metal), 0.4f);
    EXPECT_GT(ringTime(glass), 0.2f);
    EXPECT_LT(ringTime(wood), 0.15f);
    EXPECT_LT(ringTime(stone), 0.1f);
    EXPECT_GT(ringTime(metal), 4.0f * ringTime(wood));
    EXPECT_GT(brightness(glass), brightness(metal));
    EXPECT_GT(brightness(metal), brightness(wood));
    EXPECT_GT(brightness(wood), brightness(rubber));
    EXPECT_GT(brightness(stone), brightness(dirt));
}

TEST(ImpactSynth, HarderHitsAreLouderAndBrighter) {
    AudioMaterialTable t;
    ImpactParams soft, hard;
    soft.intensity = 0.1f;
    hard.intensity = 1.0f;
    SoundBuffer s = synthesizeImpact(t.get(AudioMaterialTable::Stone), soft);
    SoundBuffer h = synthesizeImpact(t.get(AudioMaterialTable::Stone), hard);
    EXPECT_GT(peak(h), 2.0f * peak(s));
    EXPECT_GT(brightness(h), brightness(s));
    EXPECT_LE(peak(h), 1.0f);
}

TEST(ImpactSynth, BiggerRingsLower) {
    AudioMaterialTable t;
    ImpactParams small, big;
    small.size = 0.5f;
    big.size = 2.0f;
    EXPECT_GT(brightness(synthesizeImpact(t.get(AudioMaterialTable::Metal), small)),
              brightness(synthesizeImpact(t.get(AudioMaterialTable::Metal), big)));
}

TEST(ImpactSynth, IntensityFromSpeed) {
    EXPECT_EQ(impactIntensity(0.5f), 0.0f);
    EXPECT_GT(impactIntensity(3.0f), 0.0f);
    EXPECT_EQ(impactIntensity(50.0f), 1.0f);
}

TEST(ImpactBank, CachesVariantsAndLevels) {
    AudioMaterialTable t;
    ImpactBank bank(t, 48000, 4, 4);
    SoundHandle a = bank.get(AudioMaterialTable::Wood, 0.5f, 1);
    SoundHandle b = bank.get(AudioMaterialTable::Wood, 0.52f, 5); // same level, same variant (5 % 4 == 1)
    EXPECT_EQ(a.get(), b.get());
    for (uint32_t s = 0; s < 100; ++s) bank.get(AudioMaterialTable::Wood, float(s % 10) / 10.0f, s);
    EXPECT_LE(bank.cachedCount(), 16u); // 4 levels x 4 variants, however many hits
    EXPECT_NE(bank.get(AudioMaterialTable::Metal, 0.5f, 1).get(), a.get());
    t.get(12345); // unknown ids fall back to Default, never throw
}

TEST(SoundVisualizer, RingPoints) {
    const glm::vec2 c(100, 100);
    glm::vec2 up = SoundVisualizerModule::ringPoint(0.0f, c, 50);
    glm::vec2 right = SoundVisualizerModule::ringPoint(glm::half_pi<float>(), c, 50);
    EXPECT_NEAR(up.x, 100, 1e-3);
    EXPECT_NEAR(up.y, 50, 1e-3);   // ahead = top of the screen
    EXPECT_NEAR(right.x, 150, 1e-3);
    EXPECT_NEAR(right.y, 100, 1e-3);
}

TEST(SoundVisualizer, SettingsRoundTrip) {
    const std::string path = ::testing::TempDir() + "khy_access_test.json";
    std::remove(path.c_str());
    {
        SoundVisualizerModule v(path);
        v.settings.opacity = 0.5f;
        v.settings.captions = false;
        v.settings.showCategory[int(SoundCategory::Footstep)] = false;
        v.settings.color[int(SoundCategory::Impact)] = glm::vec3(0.1f, 0.2f, 0.3f);
        ASSERT_TRUE(v.save());
    }
    SoundVisualizerModule w(path);
    ASSERT_TRUE(w.load());
    EXPECT_FLOAT_EQ(w.settings.opacity, 0.5f);
    EXPECT_FALSE(w.settings.captions);
    EXPECT_FALSE(w.settings.showCategory[int(SoundCategory::Footstep)]);
    EXPECT_NEAR(w.settings.color[int(SoundCategory::Impact)].y, 0.2f, 1e-6);
    std::remove(path.c_str());
}

// ---------------------------------------------------------------- fades, pitch, buses, ducking (ENG-F42)

namespace {

// RMS of one mixed block (both ears).
double blockRms(AudioMixer& m, int frames = 480) {
    const Energy e = mixEnergy(m, frames);
    return std::sqrt((e.left + e.right) / (2.0 * frames));
}

VoiceDesc centred(SoundHandle s, SoundCategory c) {
    VoiceDesc d;
    d.sound = std::move(s);
    d.spatial = false;
    d.loop = true;
    d.category = c;
    d.reverbSend = 0.0f;
    return d;
}

} // namespace

TEST(AudioMixer, FadesGlideAndCanEndAVoice) {
    AudioMixer m;
    const uint32_t id = m.play(centred(sine(300, 0.5f), SoundCategory::Music));
    const double full = blockRms(m);
    ASSERT_GT(full, 0.05);
    m.fade(id, 0.5f, 0.1f); // half the gain in 0.1 s (ten 10 ms blocks)
    const double first = blockRms(m);
    EXPECT_LT(first, full);
    EXPECT_GT(first, full * 0.85); // a glide, not a jump
    for (int i = 0; i < 12; ++i) blockRms(m);
    EXPECT_NEAR(blockRms(m) / full, 0.5, 0.02);
    m.fade(id, 0.0f, 0.05f, true);
    for (int i = 0; i < 8; ++i) blockRms(m);
    EXPECT_FALSE(m.isPlaying(id));
    // A fade-in starts silent and arrives.
    VoiceDesc in = centred(sine(300, 0.5f), SoundCategory::Music);
    in.fadeIn = 0.2f;
    const uint32_t b = m.play(in);
    EXPECT_LT(blockRms(m), full * 0.1);
    for (int i = 0; i < 25; ++i) blockRms(m);
    EXPECT_NEAR(blockRms(m) / full, 1.0, 0.02);
    m.fade(b, 0.25f, 0.0f); // 0 s: at once
    blockRms(m);
    EXPECT_NEAR(blockRms(m) / full, 0.25, 0.02);
}

TEST(AudioMixer, PitchChangesSpeed) {
    AudioMixer m(48000);
    VoiceDesc d;
    d.sound = sine(440, 0.5f);
    d.spatial = false;
    d.pitch = 2.0f; // twice as fast: done in 0.25 s
    const uint32_t id = m.play(d);
    std::vector<float> out(size_t{4800} * 2);
    for (int i = 0; i < 2; ++i) m.mix(out.data(), 4800);
    EXPECT_TRUE(m.isPlaying(id));
    m.mix(out.data(), 4800);
    EXPECT_FALSE(m.isPlaying(id)); // 0.3 s in
    d.pitch = 10.0f; // ten times as fast is allowed (up to 16): over in 0.05 s
    const uint32_t fast = m.play(d);
    m.mix(out.data(), 4800);
    EXPECT_FALSE(m.isPlaying(fast)); // 0.1 s in: at the old limit of 4x it would still play until 0.125 s
    d.pitch = 0.001f; // clamped to the slowest, 0.05: ten seconds long
    const uint32_t slow = m.play(d);
    for (int i = 0; i < 5; ++i) m.mix(out.data(), 4800);
    EXPECT_TRUE(m.isPlaying(slow));
}

TEST(AudioMixer, BusesGlideOnTopOfThePlayersVolume) {
    AudioMixer m;
    m.play(centred(sine(300, 0.5f), SoundCategory::Music));
    const double full = blockRms(m);
    m.categoryGain[size_t(SoundCategory::Music)] = 0.5f; // the player's music volume
    m.setBusGain(SoundCategory::Music, 0.5f, 0.2f);      // the game's pause menu
    EXPECT_FLOAT_EQ(m.busTarget(SoundCategory::Music), 0.5f);
    for (int i = 0; i < 25; ++i) blockRms(m);
    EXPECT_NEAR(m.busGain(SoundCategory::Music), 0.5f, 1e-4f);
    EXPECT_NEAR(blockRms(m) / full, 0.25, 0.02); // both multiply
    m.setBusGain(SoundCategory::Music, 1.0f); // at once
    EXPECT_FLOAT_EQ(m.busGain(SoundCategory::Music), 1.0f);
    m.setBusGain(SoundCategory::Ui, -3.0f);
    EXPECT_FLOAT_EQ(m.busTarget(SoundCategory::Ui), 0.0f); // clamped
}

TEST(AudioMixer, VoiceDucksMusicAndItComesBack) {
    AudioMixer m;
    DuckRule r; // voice over music, to 0.35
    m.addDuck(r);
    m.addDuck(r); // the same pair again replaces it
    EXPECT_EQ(m.duckCount(), 1u);
    m.play(centred(sine(200, 0.5f), SoundCategory::Music)); // whole periods per 10 ms block: steady RMS
    const double music = blockRms(m);
    VoiceDesc line = centred(sine(500, 0.6f), SoundCategory::Voice);
    line.loop = false;
    const uint32_t v = m.play(line);
    for (int i = 0; i < 40; ++i) blockRms(m); // 0.4 s in: ducked
    EXPECT_NEAR(m.duckGain(SoundCategory::Music), 0.35f, 0.01f);
    EXPECT_FLOAT_EQ(m.duckGain(SoundCategory::Voice), 1.0f); // the voice itself isn't ducked
    m.stop(v);
    blockRms(m);
    EXPECT_LT(m.duckGain(SoundCategory::Music), 0.5f); // comes back slowly (release 0.6 s) ...
    for (int i = 0; i < 300; ++i) blockRms(m);
    EXPECT_NEAR(m.duckGain(SoundCategory::Music), 1.0f, 1e-3f); // ... all the way
    EXPECT_NEAR(blockRms(m) / music, 1.0, 0.02);
    // A far, quiet voice under the threshold doesn't duck.
    VoiceDesc far = line;
    far.spatial = true;
    far.position = glm::vec3(0, 0, -59.0f);
    far.loop = true;
    far.gain = 0.01f;
    m.play(far);
    for (int i = 0; i < 40; ++i) blockRms(m);
    EXPECT_FLOAT_EQ(m.duckGain(SoundCategory::Music), 1.0f);
    m.clearDucks();
    EXPECT_EQ(m.duckCount(), 0u);
}

// Task 128c: "[Default Ambient]" sat at the bottom of the screen (and over
// the editor's scene view) for as long as the mood's ambience loop played.
TEST(SoundVisualizer, BottomCaptionsLeaveTheMoodBedOutAndNameNoDefault) {
    ActiveSound bed;
    bed.id = 7;
    bed.spatial = false;
    bed.category = SoundCategory::Ambient;
    EXPECT_EQ(SoundVisualizerModule::bottomCaption(bed, "Default", 7), "");          // the mood's own loop
    EXPECT_EQ(SoundVisualizerModule::bottomCaption(bed, "Default", 0), "Ambient");   // another ambience sound
    EXPECT_EQ(SoundVisualizerModule::bottomCaption(bed, "Default", 9), "Ambient");
    ActiveSound ui;
    ui.id = 3;
    ui.spatial = false;
    ui.category = SoundCategory::Ui;
    ui.material = AudioMaterialTable::Metal;
    EXPECT_EQ(SoundVisualizerModule::bottomCaption(ui, "Metal", 7), "Metal UI");
}

// Task 152: a floating "Default Impact" showed beside the target blocks on
// the ring, where 128c had only fixed the captions at the bottom.
TEST(SoundVisualizer, RingCaptionsNameNoDefaultMaterial) {
    using V = SoundVisualizerModule;
    EXPECT_EQ(V::captionMaterial(AudioMaterialTable::Default, "Default"), "");
    EXPECT_EQ(V::captionMaterial(AudioMaterialTable::Stone, "Default"), ""); // a table entry renamed "Default"
    EXPECT_EQ(V::captionMaterial(AudioMaterialTable::Wood, ""), "");
    EXPECT_EQ(V::captionMaterial(AudioMaterialTable::Wood, "Wood"), "Wood");
    EXPECT_EQ(V::ringCaption({}, SoundCategory::Impact, false), "Impact");
    EXPECT_EQ(V::ringCaption({}, SoundCategory::Impact, true), "Impact (muffled)");
    EXPECT_EQ(V::ringCaption({"Wood", "Stone"}, SoundCategory::Impact, false), "Wood + Stone Impact");
    // Every caption the visualizer can make, from every material of the
    // default table and every category: none says "Default".
    const AudioMaterialTable table;
    for (uint32_t m = 0; m < 8; ++m)
        for (int c = 0; c < int(SoundCategory::Count); ++c) {
            ActiveSound s;
            s.material = m;
            s.category = SoundCategory(c);
            const std::string name = V::captionMaterial(m, table.get(m).name);
            std::vector<std::string> materials;
            if (!name.empty()) materials.push_back(name);
            EXPECT_EQ(V::ringCaption(materials, s.category, false).find("Default"), std::string::npos) << m << " " << c;
            EXPECT_EQ(V::bottomCaption(s, table.get(m).name, 0).find("Default"), std::string::npos) << m << " " << c;
        }
}

// Task 162e: a recording still being decoded on a worker (VoiceDesc::loading).
// The voice plays silently until it is ready, then from its first sample; a
// one-shot that would start too late ends unheard, a loop waits.
TEST(AudioMixer, ALoadingSoundIsSilentThenPlaysFromTheStart) {
    AudioMixer m;
    auto loading = std::make_shared<LoadingSound>();
    VoiceDesc d;
    d.loading = loading;
    d.spatial = false;
    d.loop = true;
    const uint32_t id = m.play(d);
    ASSERT_NE(id, 0u);
    for (int i = 0; i < 20; ++i) {
        const Energy e = mixEnergy(m, 480); // 0.2 s of waiting
        EXPECT_EQ(e.left + e.right, 0.0);
    }
    EXPECT_TRUE(m.isPlaying(id));
    loading->publish(sine(440.0f, 0.5f));
    const Energy e = mixEnergy(m, 480);
    EXPECT_GT(e.left + e.right, 1.0);
    EXPECT_NEAR(m.voiceSeconds(id), 0.01, 1e-3); // from the start, not 0.2 s in
}

TEST(AudioMixer, AOneShotThatLoadsTooLateEndsUnheard) {
    AudioMixer m;
    auto slow = std::make_shared<LoadingSound>();
    VoiceDesc d;
    d.loading = slow;
    d.spatial = false;
    d.maxLoadWait = 0.05f;
    const uint32_t late = m.play(d);
    ASSERT_NE(late, 0u);
    for (int i = 0; i < 6; ++i) mixEnergy(m, 480); // 60 ms
    EXPECT_FALSE(m.isPlaying(late));
    slow->publish(sine(440.0f, 0.5f)); // nothing left to play it

    auto fast = std::make_shared<LoadingSound>();
    d.loading = fast;
    const uint32_t soon = m.play(d);
    mixEnergy(m, 480);
    fast->publish(sine(440.0f, 0.2f));
    EXPECT_GT(mixEnergy(m, 480).left, 0.1);
    EXPECT_TRUE(m.isPlaying(soon));

    // One that would not load ends.
    auto bad = std::make_shared<LoadingSound>();
    d.loading = bad;
    d.loop = true;
    const uint32_t broken = m.play(d);
    bad->publish(nullptr);
    mixEnergy(m, 480);
    EXPECT_FALSE(m.isPlaying(broken));
}

// A backend is registered by name; decoding goes to it, and the shipped one stays the default.
TEST(AudioBackend, RegistryByName) {
    auto names = audioBackendNames();
    EXPECT_NE(std::find(names.begin(), names.end(), "miniaudio"), names.end());
    EXPECT_FALSE(defaultAudioBackend().empty());

    int decoded = 0;
    AudioBackend fake;
    fake.decode = [&decoded](const uint8_t*, size_t, int, std::vector<float>& mono, std::string*) {
        ++decoded;
        mono.assign(4, 0.25f);
        return true;
    };
    EXPECT_TRUE(registerAudioBackend("test_fake", fake));
    EXPECT_FALSE(registerAudioBackend("test_fake", fake)); // the name is taken
    auto after = audioBackendNames();
    EXPECT_NE(std::find(after.begin(), after.end(), "test_fake"), after.end());
    EXPECT_NE(defaultAudioBackend(), "test_fake");
    EXPECT_EQ(decoded, 0);
}

// The website's "behind a wooden wall" clip is Ogg Vorbis (4.0 s, stereo, 48 kHz): miniaudio has no Vorbis
// decoder of its own, so the engine could not read it until stb_vorbis was built beside it.
namespace {
std::vector<uint8_t> readFileBytes(const std::string& path) {
    std::vector<uint8_t> bytes;
    if (FILE* f = std::fopen(path.c_str(), "rb")) {
        uint8_t buf[4096];
        size_t n = 0;
        while ((n = std::fread(buf, 1, sizeof buf, f)) > 0) bytes.insert(bytes.end(), buf, buf + n);
        std::fclose(f);
    }
    return bytes;
}
float rmsOf(const std::vector<float>& v) {
    double sum = 0.0;
    for (float x : v) sum += double(x) * double(x);
    return v.empty() ? 0.0f : static_cast<float>(std::sqrt(sum / double(v.size())));
}
} // namespace

TEST(AudioDecode, OggVorbisFileIsReadAtTheMixersRate) {
    const std::vector<uint8_t> file = readFileBytes(std::string(KHY_SOURCE_DIR) + "/docs/website/static/media/behind-wall.ogg");
    ASSERT_GT(file.size(), 1000u);
    std::vector<float> at48, at44;
    std::string why;
    ASSERT_TRUE(khy::decodeAudio(file.data(), file.size(), 48000, at48, &why)) << why;
    ASSERT_TRUE(khy::decodeAudio(file.data(), file.size(), 44100, at44, &why)) << why;
    // 4.0 s, the two channels averaged; ffmpeg (pan=mono|c0=0.5*c0+0.5*c1) reads it as 192000 samples at 48 kHz, level (RMS) 0.01007, peak 0.0545.
    EXPECT_EQ(at48.size(), 192000u);
    EXPECT_NEAR(static_cast<double>(at44.size()), 4.0 * 44100.0, 8.0);
    EXPECT_NEAR(rmsOf(at48), 0.01007f, 0.0003f);
    EXPECT_NEAR(rmsOf(at44), 0.01007f, 0.0006f); // the same sound at the other rate
    float peak = 0.0f;
    for (float x : at48) peak = std::max(peak, std::fabs(x));
    EXPECT_NEAR(peak, 0.0545f, 0.003f);
}

// Kees 2026-11-26: every open sound format plays. tests/data/behind-wall-1s.opus is the first second of the clip above as Ogg
// Opus (ffmpeg -t 1 -c:a libopus -b:a 32k); ffmpeg reads it back, the two channels averaged, as 48000 samples, RMS 0.0096, peak 0.059.
TEST(AudioDecode, OggOpusFileIsReadAtTheMixersRate) {
#if KHY_TEST_OPUS_FILES
    const std::vector<uint8_t> file = readFileBytes(std::string(KHY_SOURCE_DIR) + "/tests/data/behind-wall-1s.opus");
    ASSERT_GT(file.size(), 1000u);
    std::vector<float> at48, at44;
    std::string why;
    ASSERT_TRUE(khy::decodeAudio(file.data(), file.size(), 48000, at48, &why)) << why;
    ASSERT_TRUE(khy::decodeAudio(file.data(), file.size(), 44100, at44, &why)) << why;
    EXPECT_NEAR(static_cast<double>(at48.size()), 48000.0, 960.0); // within one 20 ms Opus frame
    EXPECT_NEAR(static_cast<double>(at44.size()), 44100.0, 900.0);
    EXPECT_NEAR(rmsOf(at48), 0.0096f, 0.0006f);
    float peak = 0.0f;
    for (float x : at48) peak = std::max(peak, std::fabs(x));
    EXPECT_NEAR(peak, 0.059f, 0.004f);
#else
    GTEST_SKIP() << "built without KHY_ENABLE_OPUS_FILES";
#endif
}

#if KHY_TEST_OPUS_FILES
namespace {
// One page of an Ogg file, with the checksum its reader asks for (RFC 3533).
void addOggPage(std::vector<uint8_t>& file, uint32_t stream, uint32_t number, uint64_t position, uint8_t flags, const std::vector<uint8_t>& body) {
    std::vector<uint8_t> page = { 'O', 'g', 'g', 'S', 0, flags };
    const auto put = [&page](uint64_t value, int bytes) {
        for (int i = 0; i < bytes; ++i) page.push_back(static_cast<uint8_t>(value >> (8 * i)));
    };
    put(position, 8);
    put(stream, 4);
    put(number, 4);
    put(0, 4); // the checksum, filled in below
    put(body.size() / 255 + 1, 1);
    page.insert(page.end(), body.size() / 255, uint8_t(255));
    put(body.size() % 255, 1);
    page.insert(page.end(), body.begin(), body.end());
    uint32_t sum = 0;
    for (uint8_t byte : page) {
        sum ^= static_cast<uint32_t>(byte) << 24;
        for (int i = 0; i < 8; ++i) sum = (sum << 1) ^ ((sum & 0x80000000u) ? 0x04c11db7u : 0u);
    }
    for (size_t i = 0; i < 4; ++i) page[22 + i] = static_cast<uint8_t>(sum >> (8 * i));
    file.insert(file.end(), page.begin(), page.end());
}
} // namespace
#endif

// A good .opus file with a second, unknown stream after it whose pages all give the same, impossible time. opusfile 0.12
// stopped the whole program on it; now it is read or refused like any other file.
TEST(AudioDecode, AnOpusFileWithImpossibleTimesDoesNotStopTheProgram) {
#if KHY_TEST_OPUS_FILES
    std::vector<uint8_t> file = readFileBytes(std::string(KHY_SOURCE_DIR) + "/tests/data/behind-wall-1s.opus");
    ASSERT_GT(file.size(), 1000u);
    addOggPage(file, 77, 0, 0, 2, std::vector<uint8_t>(28, uint8_t(1)));
    for (uint32_t i = 1; i <= 60; ++i) addOggPage(file, 77, i, 0x7ffffffffffffc00ull, 0, std::vector<uint8_t>(20000, uint8_t(0)));
    std::vector<float> out;
    std::string why;
    if (khy::decodeAudio(file.data(), file.size(), 48000, out, &why)) EXPECT_NEAR(static_cast<double>(out.size()), 48000.0, 960.0);
    else EXPECT_FALSE(why.empty());
#else
    GTEST_SKIP() << "built without KHY_ENABLE_OPUS_FILES";
#endif
}

TEST(AudioDecode, AnOggThatIsNotVorbisSaysSoInsteadOfCrashing) {
    std::vector<uint8_t> junk = { 'O', 'g', 'g', 'S', 0, 2, 0, 0, 0, 0, 0, 0, 0, 0, 1, 2, 3 };
    std::vector<float> out;
    std::string why;
    EXPECT_FALSE(khy::decodeAudio(junk.data(), junk.size(), 48000, out, &why));
    EXPECT_FALSE(why.empty());
}

// Scribble Dungeon once hung at its start in the sound device's start, ignoring quit and SIGTERM. The device now gets a few
// seconds; past that the game runs silent, and a device that answers late is stopped and never plays into the mixer.
namespace {
struct Gate {
    std::mutex mutex;
    std::condition_variable cv;
    bool open = false;
    bool stopped = false;
};
class SlowOutput final : public AudioOutput {
public:
    explicit SlowOutput(std::shared_ptr<Gate> g) : m_gate(std::move(g)) {}
    bool start(int, Render render, std::string*) override {
        std::unique_lock<std::mutex> lock(m_gate->mutex);
        m_gate->cv.wait(lock, [&] { return m_gate->open; });
        lock.unlock();
        float out[8] = {};
        render(out, 4); // the library asks for sound as soon as it runs
        return true;
    }
    void stop() override {
        std::lock_guard<std::mutex> lock(m_gate->mutex);
        m_gate->stopped = true;
        m_gate->cv.notify_all();
    }
    std::string name() const override { return "slow"; }

private:
    std::shared_ptr<Gate> m_gate;
};
} // namespace

TEST(AudioBackend, ADeviceThatNeverAnswersMeansSilenceNotAHang) {
    auto gate = std::make_shared<Gate>();
    std::atomic<int> mixed{ 0 };
    std::string why;
    const auto t0 = std::chrono::steady_clock::now();
    auto device = startAudioOutput(std::make_unique<SlowOutput>(gate), 48000, [&](float*, int) { ++mixed; }, 0.2, &why);
    const double waited = std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count();
    EXPECT_EQ(device, nullptr);
    EXPECT_NE(why.find("did not answer"), std::string::npos) << why;
    EXPECT_LT(waited, 2.0);
    {
        std::unique_lock<std::mutex> lock(gate->mutex);
        gate->open = true; // the device answers after all
        gate->cv.notify_all();
        EXPECT_TRUE(gate->cv.wait_for(lock, std::chrono::seconds(5), [&] { return gate->stopped; })) << "the late device was not stopped";
    }
    EXPECT_EQ(mixed.load(), 0) << "a device given up on still played into the mixer";
}

TEST(AudioBackend, ADeviceThatAnswersInTimeIsUsed) {
    auto gate = std::make_shared<Gate>();
    gate->open = true;
    std::atomic<int> mixed{ 0 };
    std::string why;
    auto device = startAudioOutput(std::make_unique<SlowOutput>(gate), 48000, [&](float*, int) { ++mixed; }, 5.0, &why);
    ASSERT_NE(device, nullptr) << why;
    EXPECT_EQ(mixed.load(), 1);
    EXPECT_EQ(device->name(), "slow");
    std::string none;
    EXPECT_EQ(startAudioOutput(nullptr, 48000, [](float*, int) {}, 1.0, &none), nullptr);
    EXPECT_FALSE(none.empty());
}
