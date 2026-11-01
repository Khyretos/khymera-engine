#include "kke/DataFile.h"
#include "kke/ParticleLibrary.h"

#include <gtest/gtest.h>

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
