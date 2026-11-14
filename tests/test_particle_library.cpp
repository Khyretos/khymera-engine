#include "kke/DataFile.h"
#include "kke/ParticleLibrary.h"

#include <gtest/gtest.h>

#include <algorithm>
#include <cstdio>
#include <string>

TEST(ParticleLibrary, BuiltInEffectsParse) {
    nlohmann::json data;
    std::string error;
    ASSERT_TRUE(kke::datafile::parse(kke::ParticleLibrary::builtInYaml(), kke::datafile::Format::Yaml, data, &error)) << error;
    EXPECT_TRUE(kke::ParticleLibrary::validate(data, &error)) << error;
    EXPECT_GE(data.size(), 24u);
    for (const char* name : { "fire", "campfire", "explosion", "dust", "sparks", "wood_chips", "glass_shatter", "rain", "snow", "confetti" })
        EXPECT_TRUE(data.contains(name)) << name;
    for (auto it = data.begin(); it != data.end(); ++it) EXPECT_FALSE(it.value().value("description", std::string()).empty()) << it.key();
}

TEST(ParticleLibrary, MistakesAreNamed) {
    std::string error;
    nlohmann::json bad = nlohmann::json::parse(R"({ "puff": { "layers": [ { "kind": "plasma", "count": 3 } ] } })");
    EXPECT_FALSE(kke::ParticleLibrary::validate(bad, &error));
    EXPECT_NE(error.find("puff"), std::string::npos);
    EXPECT_NE(error.find("plasma"), std::string::npos);
    bad = nlohmann::json::parse(R"({ "puff": { "layers": [ { "kind": "smoke" } ] } })");
    EXPECT_FALSE(kke::ParticleLibrary::validate(bad, &error));
    EXPECT_NE(error.find("count"), std::string::npos);
    nlohmann::json good = nlohmann::json::parse(R"({ "puff": { "layers": [ { "kind": "flake", "count": 3, "shape": "disc", "speed": 2 } ] } })");
    EXPECT_TRUE(kke::ParticleLibrary::validate(good, &error)) << error;
}

// ENG-F11: trails and ribbons are checked when read.
TEST(ParticleLibrary, TrailsAndRibbonsAreChecked) {
    std::string error;
    nlohmann::json good = nlohmann::json::parse(
        R"({ "comet": { "layers": [ { "kind": "glow", "count": 3, "trail": 0.5, "trailWidth": 0.6 }, { "kind": "smoke", "rate": 20, "ribbon": true } ] } })");
    EXPECT_TRUE(kke::ParticleLibrary::validate(good, &error)) << error;
    nlohmann::json bad = nlohmann::json::parse(R"({ "comet": { "layers": [ { "kind": "glow", "count": 3, "trail": 12 } ] } })");
    EXPECT_FALSE(kke::ParticleLibrary::validate(bad, &error));
    EXPECT_NE(error.find("trail"), std::string::npos);
    bad = nlohmann::json::parse(R"({ "comet": { "layers": [ { "kind": "glow", "count": 3, "trail": 1, "trailWidth": 0 } ] } })");
    EXPECT_FALSE(kke::ParticleLibrary::validate(bad, &error));
    EXPECT_NE(error.find("trailWidth"), std::string::npos);
    bad = nlohmann::json::parse(R"({ "comet": { "layers": [ { "kind": "smoke", "count": 3, "ribbon": true } ] } })");
    EXPECT_FALSE(kke::ParticleLibrary::validate(bad, &error));
    EXPECT_NE(error.find("rate"), std::string::npos);
    bad = nlohmann::json::parse(R"({ "comet": { "layers": [ { "kind": "smoke", "rate": 30, "gpu": true, "ribbon": true } ] } })");
    EXPECT_FALSE(kke::ParticleLibrary::validate(bad, &error));
    EXPECT_NE(error.find("ribbon"), std::string::npos);
}

// Task 133j: a torch carried at a run (5 m/s) left a trail of 3-4 flame puffs behind it, because
// its particles stayed where they were born. With `follow` they ride along with the emitter.
namespace {
// The farthest living particle from the torch after a second of running along x.
float farthestAfterARun(float follow) {
    kke::ParticleSim sim;
    kke::ParticleLibrary lib(sim);
    std::string error;
    char number[32];
    std::snprintf(number, sizeof number, "%g", static_cast<double>(follow)); // "0.9": the YAML reader takes "0.900000" as text
    const std::string yaml = "flame: { description: test, layers: [ { kind: glow, rate: 35, speed: [0.2, 0.5], spread: 15, up: true, "
                             "radius: [0.06, 0.1], life: [0.3, 0.5], drag: 3, rise: 1.5, follow: " + std::string(number) + " } ] }";
    nlohmann::json data;
    EXPECT_TRUE(kke::datafile::parse(yaml, kke::datafile::Format::Yaml, data, &error)) << error;
    EXPECT_TRUE(lib.add(data, &error)) << error;
    EXPECT_FLOAT_EQ(lib.effect("flame")->layers[0].follow, follow);
    kke::ParticleLibrary::Spot spot;
    spot.position = glm::vec3(0.0f, 1.5f, 0.0f);
    const kke::ParticleLibrary::EmitterId id = lib.start("flame", spot);
    EXPECT_NE(id, 0u);
    const float dt = 1.0f / 60.0f;
    for (int f = 0; f < 60; ++f) {
        spot.position.x += 5.0f * dt;
        lib.move(id, spot);
        lib.update(dt);
    }
    float far = 0.0f;
    for (const kke::ParticleSim::Particle& p : sim.particles())
        far = std::max(far, glm::length(glm::vec2(p.position.x - spot.position.x, p.position.z - spot.position.z)));
    EXPECT_GT(sim.count(), 5u);
    return far;
}
} // namespace

TEST(ParticleLibrary, AFollowingFlameStaysOnACarriedTorch) {
    const float trail = farthestAfterARun(0.0f), carried = farthestAfterARun(0.9f), riding = farthestAfterARun(1.0f);
    EXPECT_GT(trail, 1.2f) << "without follow the puffs are left behind (the 133h trail)";
    EXPECT_LT(carried, 0.3f) << "the torch's own setting: a short lean back, no trail";
    EXPECT_LT(riding, 0.1f);
    std::string error;
    nlohmann::json bad = nlohmann::json::parse(R"({ "f": { "layers": [ { "kind": "glow", "rate": 3, "follow": 2 } ] } })");
    EXPECT_FALSE(kke::ParticleLibrary::validate(bad, &error));
    EXPECT_NE(error.find("follow"), std::string::npos);
}

TEST(ParticleLibrary, TheBuiltInTorchFollows) {
    kke::ParticleSim sim;
    kke::ParticleLibrary lib(sim);
    const kke::ParticleLibrary::Effect* torch = lib.effect("torch");
    ASSERT_NE(torch, nullptr);
    ASSERT_FALSE(torch->layers.empty());
    EXPECT_GE(torch->layers[0].follow, 0.8f);
}
