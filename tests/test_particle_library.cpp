#include "khy/DataFile.h"
#include "khy/ParticleLibrary.h"
#include "khy/Text.h"

#include <gtest/gtest.h>

#include <algorithm>
#include <cstdio>
#include <string>

TEST(ParticleLibrary, BuiltInEffectsParse) {
    nlohmann::json data;
    std::string error;
    ASSERT_TRUE(khy::datafile::parse(khy::ParticleLibrary::builtInYaml(), khy::datafile::Format::Yaml, data, &error)) << error;
    EXPECT_TRUE(khy::ParticleLibrary::validate(data, &error)) << error;
    EXPECT_GE(data.size(), 24u);
    for (const char* name : { "fire", "campfire", "explosion", "dust", "sparks", "wood_chips", "glass_shatter", "rain", "snow", "confetti" })
        EXPECT_TRUE(data.contains(name)) << name;
    for (auto it = data.begin(); it != data.end(); ++it) EXPECT_FALSE(it.value().value("description", std::string()).empty()) << it.key();
}

TEST(ParticleLibrary, MistakesAreNamed) {
    std::string error;
    nlohmann::json bad = nlohmann::json::parse(R"({ "puff": { "layers": [ { "kind": "plasma", "count": 3 } ] } })");
    EXPECT_FALSE(khy::ParticleLibrary::validate(bad, &error));
    EXPECT_NE(error.find("puff"), std::string::npos);
    EXPECT_NE(error.find("plasma"), std::string::npos);
    bad = nlohmann::json::parse(R"({ "puff": { "layers": [ { "kind": "smoke" } ] } })");
    EXPECT_FALSE(khy::ParticleLibrary::validate(bad, &error));
    EXPECT_NE(error.find("count"), std::string::npos);
    nlohmann::json good = nlohmann::json::parse(R"({ "puff": { "layers": [ { "kind": "flake", "count": 3, "shape": "disc", "speed": 2 } ] } })");
    EXPECT_TRUE(khy::ParticleLibrary::validate(good, &error)) << error;
}

// ENG-F11: trails and ribbons are checked when read.
TEST(ParticleLibrary, TrailsAndRibbonsAreChecked) {
    std::string error;
    nlohmann::json good = nlohmann::json::parse(
        R"({ "comet": { "layers": [ { "kind": "glow", "count": 3, "trail": 0.5, "trailWidth": 0.6 }, { "kind": "smoke", "rate": 20, "ribbon": true } ] } })");
    EXPECT_TRUE(khy::ParticleLibrary::validate(good, &error)) << error;
    nlohmann::json bad = nlohmann::json::parse(R"({ "comet": { "layers": [ { "kind": "glow", "count": 3, "trail": 12 } ] } })");
    EXPECT_FALSE(khy::ParticleLibrary::validate(bad, &error));
    EXPECT_NE(error.find("trail"), std::string::npos);
    bad = nlohmann::json::parse(R"({ "comet": { "layers": [ { "kind": "glow", "count": 3, "trail": 1, "trailWidth": 0 } ] } })");
    EXPECT_FALSE(khy::ParticleLibrary::validate(bad, &error));
    EXPECT_NE(error.find("trailWidth"), std::string::npos);
    bad = nlohmann::json::parse(R"({ "comet": { "layers": [ { "kind": "smoke", "count": 3, "ribbon": true } ] } })");
    EXPECT_FALSE(khy::ParticleLibrary::validate(bad, &error));
    EXPECT_NE(error.find("rate"), std::string::npos);
    bad = nlohmann::json::parse(R"({ "comet": { "layers": [ { "kind": "smoke", "rate": 30, "gpu": true, "ribbon": true } ] } })");
    EXPECT_FALSE(khy::ParticleLibrary::validate(bad, &error));
    EXPECT_NE(error.find("ribbon"), std::string::npos);
}

// Task 133j: a torch carried at a run (5 m/s) left a trail of 3-4 flame puffs behind it, because
// its particles stayed where they were born. With `follow` they ride along with the emitter.
namespace {
// The farthest living particle from the torch after a second of running along x.
float farthestAfterARun(float follow, float sway = 0.0f, float* leanBack = nullptr) {
    khy::ParticleSim sim;
    khy::ParticleLibrary lib(sim);
    std::string error;
    char number[32];
    std::snprintf(number, sizeof number, "%f", static_cast<double>(follow)); // "0.900000": read as 0.9 since task 160
    const std::string yaml = "flame: { description: test, layers: [ { kind: glow, rate: 35, speed: [0.2, 0.5], spread: 15, up: true, "
                             "radius: [0.06, 0.1], life: [0.3, 0.5], drag: 3, rise: 1.5, follow: " + std::string(number) + ", sway: " + khy::floatText(double(sway)) + " } ] }";
    nlohmann::json data;
    EXPECT_TRUE(khy::datafile::parse(yaml, khy::datafile::Format::Yaml, data, &error)) << error;
    EXPECT_TRUE(lib.add(data, &error)) << error;
    EXPECT_FLOAT_EQ(lib.effect("flame")->layers[0].follow, follow);
    khy::ParticleLibrary::Spot spot;
    spot.position = glm::vec3(0.0f, 1.5f, 0.0f);
    const khy::ParticleLibrary::EmitterId id = lib.start("flame", spot);
    EXPECT_NE(id, 0u);
    const float dt = 1.0f / 60.0f;
    for (int f = 0; f < 60; ++f) {
        spot.position.x += 5.0f * dt;
        lib.move(id, spot);
        lib.update(dt);
    }
    float far = 0.0f;
    for (const khy::ParticleSim::Particle& p : sim.particles())
        far = std::max(far, glm::length(glm::vec2(p.position.x - spot.position.x, p.position.z - spot.position.z)));
    EXPECT_GT(sim.count(), 5u);
    if (leanBack) {
        // Mean distance behind the torch along the way it goes (positive: the flame leans back).
        float sum = 0.0f;
        for (const khy::ParticleSim::Particle& p : sim.particles()) sum += spot.position.x - p.position.x;
        *leanBack = sum / float(sim.count());
    }
    return far;
}
// Bug 218-22 (Kees 2026-11-23): the torch's flame "does not sway side to side, it stays static". `waver` moves the
// whole flame's tip side to side, slowly, standing still. Measured at the tip (the older half of the tongues),
// smoothed over about 0.25 s, so the jitter of a few tongues is not counted as a sway.
float tipSway(const std::string& yaml) {
    khy::ParticleSim sim;
    khy::ParticleLibrary lib(sim);
    std::string error;
    nlohmann::json data;
    EXPECT_TRUE(khy::datafile::parse(yaml, khy::datafile::Format::Yaml, data, &error)) << error;
    EXPECT_TRUE(lib.add(data, &error)) << error;
    khy::ParticleLibrary::Spot spot;
    spot.position = glm::vec3(0.0f, 1.5f, 0.0f);
    EXPECT_NE(lib.start("flame", spot), 0u);
    glm::vec2 lo(1e9f), hi(-1e9f), smooth(0.0f);
    bool have = false;
    for (int f = 0; f < 300; ++f) {
        lib.update(1.0f / 60.0f);
        glm::vec2 mid(0.0f);
        int tip = 0;
        for (const khy::ParticleSim::Particle& p : sim.particles())
            if (p.age > 0.5f * p.life) {
                mid += glm::vec2(p.position.x, p.position.z);
                ++tip;
            }
        if (!tip) continue;
        mid /= static_cast<float>(tip);
        smooth = have ? smooth + (mid - smooth) * 0.07f : mid;
        have = true;
        if (f < 90) continue;
        lo = glm::min(lo, smooth);
        hi = glm::max(hi, smooth);
    }
    return glm::length(hi - lo);
}
} // namespace

TEST(ParticleLibrary, ATorchFlameSwaysSideToSideStandingStill) {
    const std::string layer = "flame: { description: test, layers: [ { kind: glow, flame: 1.8, rate: 16, speed: [0.05, 0.2], spread: 12, "
                              "up: true, jitter: 0.02, follow: 1, sway: 1.2, radius: [0.045, 0.065], growth: -0.04, life: [0.4, 0.65], "
                              "drag: 3, rise: 0.9";
    const float still = tipSway(layer + " } ] }"), waver = tipSway(layer + ", waver: 0.18 } ] }");
    std::fprintf(stderr, "[flame] tip moves side to side %.3f m without waver, %.3f m with waver 0.18\n", static_cast<double>(still),
                 static_cast<double>(waver));
    EXPECT_GT(waver, 0.03f) << "the flame sways";
    EXPECT_GT(waver, still * 2.0f) << "a sway, not the jitter it had";
    EXPECT_LT(waver, 0.12f) << "a sway, not the flame leaving the torch";
    const khy::ParticleLibrary::Effect* torch = nullptr;
    khy::ParticleSim sim;
    khy::ParticleLibrary lib(sim);
    torch = lib.effect("torch");
    ASSERT_NE(torch, nullptr);
    EXPECT_GT(torch->layers[0].waver, 0.0f) << "the built-in torch sways";
    // 203b: the wall torch as big as before task 203 (glows 6-10 cm), not the 4.5-6.5 cm that read small and pale.
    EXPECT_GE(torch->layers[0].radius.max, 0.1f);
    EXPECT_GE(torch->layers[0].radius.min, 0.06f);
    std::string error;
    nlohmann::json bad = nlohmann::json::parse(R"({ "f": { "layers": [ { "kind": "glow", "rate": 3, "waver": 2 } ] } })");
    EXPECT_FALSE(khy::ParticleLibrary::validate(bad, &error));
    EXPECT_NE(error.find("waver"), std::string::npos);
}

TEST(ParticleLibrary, ACarriedFlameLeansBackFromItsWayWithoutLeavingATrail) {
    float straight = 0.0f, leaning = 0.0f;
    const float noTrail = farthestAfterARun(1.0f, 0.0f, &straight);
    const float swayTrail = farthestAfterARun(1.0f, 1.2f, &leaning);
    EXPECT_LT(noTrail, 0.1f);
    EXPECT_LT(swayTrail, 0.4f) << "the lean is a bend, not a trail of puffs";
    EXPECT_GT(leaning, straight + 0.04f) << "the flame bends back from the way it is carried";
}

TEST(ParticleLibrary, AFollowingFlameStaysOnACarriedTorch) {
    const float trail = farthestAfterARun(0.0f), carried = farthestAfterARun(0.9f), riding = farthestAfterARun(1.0f);
    EXPECT_GT(trail, 1.2f) << "without follow the puffs are left behind (the 133h trail)";
    EXPECT_LT(carried, 0.3f) << "the torch's own setting: a short lean back, no trail";
    EXPECT_LT(riding, 0.1f);
    std::string error;
    nlohmann::json bad = nlohmann::json::parse(R"({ "f": { "layers": [ { "kind": "glow", "rate": 3, "follow": 2 } ] } })");
    EXPECT_FALSE(khy::ParticleLibrary::validate(bad, &error));
    EXPECT_NE(error.find("follow"), std::string::npos);
}

// Task 203: the fires are tongues of flame now, not many small round glows ("it looks like dots").
TEST(ParticleLibrary, TheBuiltInFiresAreTonguesOfFlame) {
    khy::ParticleSim sim;
    khy::ParticleLibrary lib(sim);
    for (const char* name : { "fire", "campfire", "torch" }) {
        const khy::ParticleLibrary::Effect* e = lib.effect(name);
        ASSERT_NE(e, nullptr) << name;
        int flames = 0;
        for (const khy::ParticleLibrary::Layer& l : e->layers)
            if (l.kind == khy::ParticleEffects::Kind::Glow) {
                EXPECT_GE(l.flame, 1.0f) << name << ": every glow of a fire is a tongue of flame";
                ++flames;
            }
        EXPECT_GE(flames, 2) << name << ": the rising tongues and the steady base";
    }
    // Played, its particles carry the shape.
    khy::ParticleLibrary::Spot spot;
    ASSERT_NE(lib.start("torch", spot), 0u);
    lib.update(0.5f);
    size_t tongues = 0;
    for (const khy::ParticleSim::Particle& p : sim.particles()) tongues += p.flame >= 1.0f ? 1 : 0;
    EXPECT_GT(tongues, 3u);
    EXPECT_LT(sim.count(), 40u) << "a few large tongues, not dozens of dots";
}

// Windows list E (dungeon_demo AT=hall, 49e3e11e1): the brazier's embers "look like pale rods". They rose
// to 3 m/s (rise 1.2 over drag 0.4) and drew a streak of 0.05 s of travel, 15 cm long and 2 cm wide,
// in a light so bright (5, 1.6, 0.3) that tone mapping bleached it. Measured on the streak as it is
// drawn (ParticleSim::streakOf): specks no longer than three times their width, and orange.
TEST(ParticleLibrary, TheCampfiresEmbersAreOrangeSpecksNotPaleRods) {
    khy::ParticleSim sim;
    khy::ParticleLibrary lib(sim);
    khy::ParticleLibrary::Spot spot;
    ASSERT_NE(lib.start("campfire", spot), 0u);
    const float dt = 1.0f / 60.0f;
    size_t embers = 0;
    float longest = 0.0f; // streak over width, the worst one seen
    for (int f = 0; f < 240; ++f) {
        lib.update(dt);
        for (const khy::ParticleSim::Particle& p : sim.particles()) {
            if (p.kind != khy::ParticleEffects::Kind::Spark) continue;
            ++embers;
            const float length = glm::length(khy::ParticleSim::streakOf(p)) + 2.0f * p.radius;
            longest = std::max(longest, length / (2.0f * p.radius));
            EXPECT_GE(p.color.r, 2.5f * p.color.g) << "an ember is orange, not a pale yellow";
            EXPECT_LE(p.color.r, 2.0f) << "not so bright that tone mapping bleaches it white";
        }
    }
    EXPECT_GT(embers, 0u) << "the campfire still throws embers";
    EXPECT_LE(longest, 3.0f) << "an ember is a speck, not a rod";
}

TEST(ParticleLibrary, FlameIsCheckedAndSavedWithTheEditorsEdits) {
    std::string error;
    auto bad = [&](const char* layer) {
        nlohmann::json j = nlohmann::json::parse(std::string(R"({ "f": { "layers": [ )") + layer + " ] } }");
        error.clear();
        return !khy::ParticleLibrary::validate(j, &error) && error.find("flame") != std::string::npos;
    };
    EXPECT_TRUE(bad(R"({ "kind": "smoke", "rate": 3, "flame": 2 })")) << "only glows are flames";
    EXPECT_TRUE(bad(R"({ "kind": "glow", "rate": 3, "flame": 0.5 })")) << "a tongue is at least as tall as wide";
    EXPECT_TRUE(bad(R"({ "kind": "glow", "rate": 3, "flame": 20 })"));
    EXPECT_TRUE(bad(R"({ "kind": "glow", "rate": 3, "flame": 2, "gpu": true })")) << "the CPU draws the tongues";
    nlohmann::json good = nlohmann::json::parse(R"({ "f": { "layers": [ { "kind": "glow", "rate": 3, "flame": 2.5 } ] } })");
    EXPECT_TRUE(khy::ParticleLibrary::validate(good, &error)) << error;
    khy::ParticleSim sim;
    khy::ParticleLibrary lib(sim);
    khy::ParticleLibrary::Effect* torch = lib.editEffect("torch");
    ASSERT_NE(torch, nullptr);
    nlohmann::json edits = khy::ParticleLibrary::editsOf(*torch);
    edits["layers"][0]["flame"] = 3.0f;
    khy::ParticleLibrary::applyEdits(*torch, edits);
    EXPECT_FLOAT_EQ(torch->layers[0].flame, 3.0f);
    edits["layers"][0]["flame"] = 0.4f; // under 1: back to a round glow
    khy::ParticleLibrary::applyEdits(*torch, edits);
    EXPECT_FLOAT_EQ(torch->layers[0].flame, 0.0f);
}

TEST(ParticleLibrary, TheBuiltInTorchFollows) {
    khy::ParticleSim sim;
    khy::ParticleLibrary lib(sim);
    const khy::ParticleLibrary::Effect* torch = lib.effect("torch");
    ASSERT_NE(torch, nullptr);
    ASSERT_FALSE(torch->layers.empty());
    EXPECT_GE(torch->layers[0].follow, 0.8f);
}

// toJson writes a whole effect the way a file holds it: read back, it is the same effect, for every built-in one.
TEST(ParticleLibrary, EveryEffectWritesBackTheSame) {
    khy::ParticleSim sim(1000);
    khy::ParticleLibrary lib(sim);
    for (const std::string& name : lib.names()) {
        const nlohmann::json once = khy::ParticleLibrary::toJson(*lib.effect(name));
        khy::ParticleSim sim2(1000);
        khy::ParticleLibrary again(sim2);
        std::string error;
        ASSERT_TRUE(again.add(nlohmann::json{ { "copy", once } }, &error)) << name << ": " << error;
        EXPECT_EQ(khy::ParticleLibrary::toJson(*again.effect("copy")), once) << name;
        EXPECT_EQ(again.effect("copy")->layers.size(), lib.effect(name)->layers.size()) << name;
    }
}

// The editor's saved edits can hold whole effects: a new one is added to every library, an existing one replaced, and a
// broken one is skipped.
TEST(ParticleLibrary, SavedWholeEffectsAddAndReplace) {
    khy::ParticleSim sim(1000);
    khy::ParticleLibrary before(sim);
    khy::ParticleLibrary::Effect mine = *before.effect("campfire");
    mine.description = "my own fire";
    mine.layers[0].rate = 77.0f;
    mine.layers[0].sizeOverLife = { 1.0f, 2.0f, 0.5f };
    auto edits = std::make_shared<nlohmann::json>();
    (*edits)["my_fire"]["effect"] = khy::ParticleLibrary::toJson(mine);
    (*edits)["dust"]["effect"] = khy::ParticleLibrary::toJson(mine);
    (*edits)["broken"]["effect"] = nlohmann::json::parse(R"({"layers": []})");
    khy::ParticleLibrary::setEdits(edits);

    for (khy::ParticleLibrary* lib : { &before }) {
        ASSERT_TRUE(lib->has("my_fire"));
        EXPECT_EQ(lib->description("my_fire"), "my own fire");
        EXPECT_FLOAT_EQ(lib->effect("my_fire")->layers[0].rate, 77.0f);
        EXPECT_NE(lib->effect("my_fire")->layers[0].curve, 0); // its curve made in the sim
        EXPECT_EQ(lib->description("dust"), "my own fire");    // replaced
        EXPECT_FALSE(lib->has("broken"));
    }
    khy::ParticleLibrary after(sim);
    EXPECT_TRUE(after.has("my_fire"));
    // A game loading "dust" again still gets the editor's version.
    ASSERT_TRUE(after.add(nlohmann::json::parse(R"({"dust": {"layers": [{"kind": "smoke", "rate": 5}]}})")));
    EXPECT_FLOAT_EQ(after.effect("dust")->layers[0].rate, 77.0f);
    EXPECT_TRUE(after.play("my_fire", {}));
    khy::ParticleLibrary::setEdits(nullptr);
}

// The Effects panel's call: a wrong effect is refused with the loader's words and changes nothing; a right one plays
// everywhere at once and can be dropped again.
TEST(ParticleLibrary, SetEffectChecksFirst) {
    khy::ParticleSim sim(1000);
    khy::ParticleLibrary lib(sim);
    std::string error;
    EXPECT_FALSE(khy::ParticleLibrary::setEffect("bad", nlohmann::json::parse(R"({"layers": [{"kind": "smoke"}]})"), &error));
    EXPECT_NE(error.find("count"), std::string::npos) << error;
    EXPECT_FALSE(lib.has("bad"));
    EXPECT_EQ(khy::ParticleLibrary::edits(), nullptr);
    ASSERT_TRUE(khy::ParticleLibrary::setEffect("puff", nlohmann::json::parse(R"({"layers": [{"kind": "smoke", "count": 9}]})"), &error)) << error;
    EXPECT_TRUE(lib.has("puff"));
    EXPECT_FLOAT_EQ(lib.effect("puff")->layers[0].count, 9.0f);
    khy::ParticleLibrary::dropEdit("puff");
    EXPECT_FALSE(khy::ParticleLibrary::edits()->contains("puff"));
    khy::ParticleLibrary::setEdits(nullptr);
}

// G887: the Synty POLYGON Particle FX pack's categories each have an effect of ours, every one a valid built-in with a
// description, the looping ones startable and the bursts playable; the drip's splash is there for its onDeath.
TEST(ParticleLibrary, EveryCategoryOfTheSyntyPackHasAnEffect) {
    khy::ParticleSim sim;
    khy::ParticleLibrary lib(sim);
    const char* added[] = { "bubbles", "goo_splat", "cartoon_poof", "stunned", "ui_sparkle", "electric", "lightning_strike", "flies",
                            "ground_fog", "ground_slam", "laser_hit", "impact_bullet", "pollen", "loot_beam", "pickup_collect",
                            "poison_cloud", "crystal_shatter", "slash_hit", "steam_vent", "glow_orb", "swirl", "portal",
                            "sparkle_trail", "water_drip", "splash_small", "wind_gust", "nuke", "fire_blue", "bonfire", "smoke_puff" };
    for (const char* name : added) {
        ASSERT_TRUE(lib.has(name)) << name;
        EXPECT_FALSE(lib.description(name).empty()) << name;
        const khy::ParticleLibrary::Spot spot{ glm::vec3(0.0f, 1.0f, 0.0f) };
        if (lib.looping(name)) {
            const auto id = lib.start(name, spot);
            EXPECT_NE(id, 0u) << name;
            lib.update(0.5f, glm::vec3(0.0f));
            lib.stop(id);
        } else {
            EXPECT_TRUE(lib.play(name, spot)) << name;
            lib.update(0.1f, glm::vec3(0.0f));
        }
    }
    EXPECT_TRUE(lib.looping("water_drip"));
    EXPECT_EQ(lib.effect("water_drip")->layers[0].onDeath, "splash_small");
    EXPECT_FALSE(lib.looping("nuke"));
}
