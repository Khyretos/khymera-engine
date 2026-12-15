#include "TestEnv.h"
#include "khy/Application.h"
#include "khy/DataFile.h"
#include "khy/Mood.h"
#include "khy/Sky.h"

#include <gtest/gtest.h>

#include "moods_data.h"

#include <algorithm>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <optional>
#include <set>
#include <string>
#include "TestOptional.h"

namespace {

void expectNear(const glm::vec3& a, const glm::vec3& b, float tol) {
    EXPECT_NEAR(a.x, b.x, tol);
    EXPECT_NEAR(a.y, b.y, tol);
    EXPECT_NEAR(a.z, b.z, tol);
}

// A synthetic sky: blue above, grey below, one very bright sun texel.
khy::SkyImage makeSky(uint32_t w, uint32_t h, const glm::vec3& sunDir) {
    std::vector<float> rgb(static_cast<size_t>(w) * h * 3);
    const glm::vec2 sunUv = khy::equirectUv(sunDir);
    const uint32_t full = w / 2;
    const int sx = static_cast<int>(sunUv.x * static_cast<float>(w));
    const int sy = static_cast<int>(sunUv.y * static_cast<float>(full));
    for (uint32_t y = 0; y < h; ++y)
        for (uint32_t x = 0; x < w; ++x) {
            const float v = (static_cast<float>(y) + 0.5f) / static_cast<float>(full);
            glm::vec3 c = v < 0.5f ? glm::vec3(0.2f, 0.4f, 1.0f) : glm::vec3(0.3f);
            if (static_cast<int>(x) == sx && static_cast<int>(y) == sy) c = glm::vec3(5000.0f, 4500.0f, 4000.0f);
            const size_t i = (static_cast<size_t>(y) * w + x) * 3;
            rgb[i] = c.r;
            rgb[i + 1] = c.g;
            rgb[i + 2] = c.b;
        }
    return khy::SkyImage(w, h, std::move(rgb));
}

} // namespace

TEST(Sky, ConstantAmbientIsExactlyTheOldFlatAmbient) {
    const glm::vec3 flat(0.22f, 0.2f, 0.18f);
    const khy::SkySH sh = khy::SkySH::constant(flat);
    for (const glm::vec3& n : { glm::vec3(0, 1, 0), glm::vec3(0, -1, 0), glm::vec3(1, 0, 0), glm::normalize(glm::vec3(1, 1, -1)) })
        expectNear(sh.irradiance(n), flat, 1e-6f);
}

TEST(Sky, HemisphereLightsFacesByWhereTheyLook) {
    const khy::SkySH sh = khy::SkySH::hemisphere(glm::vec3(1.0f, 0.0f, 0.0f), glm::vec3(0.0f, 0.0f, 1.0f));
    const glm::vec3 up = sh.irradiance({ 0, 1, 0 }), down = sh.irradiance({ 0, -1, 0 }), side = sh.irradiance({ 1, 0, 0 });
    EXPECT_GT(up.r, 0.85f);   // mostly the sky above (exact: 1.0; order 2 rings a little)
    EXPECT_LT(up.b, 0.15f);
    EXPECT_GT(down.b, 0.85f);
    EXPECT_NEAR(side.r, 0.5f, 0.05f); // half of each
    EXPECT_NEAR(side.b, 0.5f, 0.05f);
}

TEST(Sky, EquirectMappingRoundTrips) {
    for (const glm::vec3& d : { glm::vec3(0, 0, -1), glm::vec3(1, 0, 0), glm::normalize(glm::vec3(0.3f, 0.8f, 0.5f)), glm::normalize(glm::vec3(-0.7f, -0.2f, 0.1f)) })
        expectNear(khy::equirectDir(khy::equirectUv(d)), d, 1e-5f);
    // Straight ahead (-z) is the middle of the picture, up is the top row.
    EXPECT_NEAR(khy::equirectUv({ 0, 0, -1 }).x, 0.5f, 1e-6f);
    EXPECT_NEAR(khy::equirectUv({ 0, 1, 0 }).y, 0.0f, 1e-6f);
}

TEST(Sky, YawTurnsAboutTheVerticalAndBack) {
    const glm::vec3 d = glm::normalize(glm::vec3(0.3f, 0.5f, -0.8f));
    expectNear(khy::rotateYaw(khy::rotateYaw(d, 70.0f), -70.0f), d, 1e-5f);
    EXPECT_NEAR(khy::rotateYaw(d, 70.0f).y, d.y, 1e-6f);
    EXPECT_NEAR(khy::azimuthOf(khy::rotateYaw(khy::sunDirectionFrom(10.0f, 30.0f), -90.0f)), 100.0f, 1e-3f);
}

TEST(Sky, ImageAnalysisFindsTheSunAndNormalises) {
    const glm::vec3 sunDir = khy::sunDirectionFrom(120.0f, 30.0f);
    const khy::SkyImage img = makeSky(256, 128, sunDir);
    const khy::SkyImage::Analysis& a = img.analysis();
    ASSERT_TRUE(a.hasSun);
    EXPECT_NEAR(a.sunElevationDegrees, 30.0f, 2.0f);
    EXPECT_NEAR(khy::azimuthOf(a.sunDirection), 120.0f, 2.0f);
    // The sun is left out of the averages: the zenith is the plain blue, scaled.
    EXPECT_GT(a.zenith.b, a.zenith.r * 3.0f);
    const float lum = 0.2126f * 0.2f + 0.7152f * 0.4f + 0.0722f * 1.0f;
    EXPECT_NEAR(a.normalise, 0.7f / lum, 0.05f / lum);
}

TEST(Sky, CroppedImageContinuesItsLastRowDown) {
    // 256 wide, 80 tall: the top 80 of a full 128-row sphere.
    const khy::SkyImage img = makeSky(256, 80, khy::sunDirectionFrom(0.0f, 60.0f));
    EXPECT_EQ(img.fullHeight(), 128u);
    expectNear(img.sample({ 0, -1, 0 }), img.sample(khy::equirectDir({ 0.5f, 79.5f / 128.0f })), 1e-5f);
    EXPECT_EQ(img.toHalfRgba(1.0f).size(), 256u * 128u * 4u);
}

TEST(Sky, ResolverFallsBackToTheGradientWhenTheImageIsMissing) {
    khy::Sky sky;
    sky.kind = khy::Sky::Kind::Image;
    sky.image = "no/such/sky.hdr";
    khy::SkyResolver resolver;
    const khy::SkyEnvironment& env = resolver.resolve(sky, khy::Fog{}, glm::vec3(0.2f));
    EXPECT_EQ(env.kind, khy::Sky::Kind::Gradient);
    // Off: the flat ambient, untouched.
    sky.kind = khy::Sky::Kind::None;
    expectNear(resolver.resolve(sky, khy::Fog{}, glm::vec3(0.2f)).ambient.irradiance({ 0, 1, 0 }), glm::vec3(0.2f), 1e-6f);
}

TEST(Sky, GradientAmbientIsBluerAboveThanBelow) {
    khy::Sky sky;
    sky.kind = khy::Sky::Kind::Gradient;
    sky.ambientSaturation = 1.0f;
    khy::SkyResolver resolver;
    const khy::SkyEnvironment& env = resolver.resolve(sky, khy::Fog{}, glm::vec3(0.2f));
    const glm::vec3 up = env.ambient.irradiance({ 0, 1, 0 }), down = env.ambient.irradiance({ 0, -1, 0 });
    EXPECT_GT(up.b / up.r, down.b / down.r);
    EXPECT_GT(up.b, down.b);
}

TEST(ColorGrade, PresetsAndIdentity) {
    khy::ColorGrade g;
    EXPECT_TRUE(g.isIdentity());
    for (const char* name : { "punchy", "golden", "cool", "faded" }) {
        ASSERT_TRUE(khy::ColorGrade::preset(name, g)) << name;
        EXPECT_FALSE(g.isIdentity()) << name;
    }
    ASSERT_TRUE(khy::ColorGrade::preset("none", g));
    EXPECT_TRUE(g.isIdentity());
    EXPECT_FALSE(khy::ColorGrade::preset("sepia", g));
}

TEST(Mood, ParsesAGradientMoodAndAppliesIt) {
    nlohmann::json data;
    ASSERT_TRUE(khy::datafile::parse(R"(
sky:
  zenith: "#3366cc"
  horizon: [0.8, 0.9, 1.0]
sun: { azimuth: 90, elevation: 30, intensity: 2.5, color: "#ffffff" }
fill: { intensity: 0.4 }
fog: { density: 0.01, color: "#808080" }
look: golden
exposure: 1.2
)", khy::datafile::Format::Yaml, data));
    khy::Mood mood;
    std::string error;
    ASSERT_TRUE(khy::parseMood(data, ".", mood, &error)) << error;
    EXPECT_EQ(mood.sky.kind, khy::Sky::Kind::Gradient);
    EXPECT_NEAR(mood.sky.zenith.b, 0.6038f, 1e-3f); // #cc, sRGB to linear
    EXPECT_FALSE(mood.fog.colorFromSky);
    EXPECT_FALSE(mood.grade.isIdentity());

    khy::Lighting lighting;
    mood.applyTo(lighting);
    expectNear(-lighting.lights[0].direction, khy::sunDirectionFrom(90.0f, 30.0f), 1e-5f);
    EXPECT_FLOAT_EQ(lighting.lights[0].intensity, 2.5f);
    EXPECT_TRUE(lighting.lights[1].enabled);
    EXPECT_TRUE(lighting.fog.enabled);
    EXPECT_FLOAT_EQ(lighting.exposure, 1.2f);
    // The sun is in the east (azimuth 90 = +x), so its light travels west.
    EXPECT_LT(lighting.lights[0].direction.x, 0.0f);
}

// G264: a mood's own clouds, over the gradient (and the gradient that stands in for a missing sky picture).
TEST(Mood, CloudsDriftUnlessAWeatherSetsThem) {
    khy::Mood mood;
    std::string error;
    ASSERT_TRUE(khy::parseMood(nlohmann::json{ { "clouds", 0.4 }, { "cloudWind", 5 } }, ".", mood, &error)) << error;
    EXPECT_FLOAT_EQ(mood.clouds, 0.4f);
    EXPECT_FALSE(khy::parseMood(nlohmann::json{ { "clouds", 2 } }, ".", mood, &error)); // 0..1
    ASSERT_TRUE(khy::parseMood(nlohmann::json{ { "clouds", 0.4 }, { "cloudWind", 5 } }, ".", mood, &error)) << error;
    khy::Lighting lighting;
    mood.applyTo(lighting);
    EXPECT_FLOAT_EQ(lighting.weather.clouds, 0.4f);
    // One second: 5 m/s at the ground is 15 m/s up there; the shapes change a little.
    for (int i = 0; i < 60; ++i) EXPECT_TRUE(khy::driftMoodClouds(mood, lighting.weather, 1.0f / 60.0f));
    EXPECT_NEAR(glm::length(lighting.weather.cloudOffset), 15.0f, 0.01f);
    EXPECT_NEAR(lighting.weather.cloudMorph, 0.035f, 1e-4f);
    // A weather script set its own cover: left alone.
    lighting.weather.clouds = 0.8f;
    const glm::vec2 was = lighting.weather.cloudOffset;
    EXPECT_FALSE(khy::driftMoodClouds(mood, lighting.weather, 1.0f));
    EXPECT_EQ(lighting.weather.cloudOffset, was);
    // A mood without clouds touches nothing.
    khy::Mood clear;
    khy::WeatherLook look;
    EXPECT_FALSE(khy::driftMoodClouds(clear, look, 1.0f));
}

TEST(Mood, RejectsMistakesByName) {
    khy::Mood mood;
    std::string error;
    EXPECT_FALSE(khy::parseMood(nlohmann::json{ { "skye", nlohmann::json::object() } }, ".", mood, &error));
    EXPECT_NE(error.find("skye"), std::string::npos);
    EXPECT_FALSE(khy::parseMood(nlohmann::json{ { "sky", { { "zenith", "blue" } } } }, ".", mood, &error));
    EXPECT_NE(error.find("sky.zenith"), std::string::npos);
    EXPECT_FALSE(khy::parseMood(nlohmann::json{ { "look", "sepia" } }, ".", mood, &error));
    EXPECT_NE(error.find("sepia"), std::string::npos);
    EXPECT_FALSE(khy::parseMood(nlohmann::json{ { "fog", { { "maxOpacity", 3 } } } }, ".", mood, &error));
    EXPECT_NE(error.find("fog.maxOpacity"), std::string::npos);
}

TEST(Mood, EveryShippedMoodParsesAndUsesAFetchedSky) {
    const std::set<std::string> skies(std::begin(kShippedSkies), std::end(kShippedSkies));
    ASSERT_GT(std::size(kShippedMoods), 5u);
    for (const ShippedMood& m : kShippedMoods) {
        nlohmann::json data;
        std::string error;
        ASSERT_TRUE(khy::datafile::parse(m.text, khy::datafile::Format::Yaml, data, &error)) << m.file << ": " << error;
        khy::Mood mood;
        ASSERT_TRUE(khy::parseMood(data, "assets/moods", mood, &error)) << m.file << ": " << error;
        EXPECT_FALSE(data.value("title", std::string()).empty()) << m.file << " has no title";
        if (data["sky"].contains("image")) {
            const std::string sky = data["sky"]["image"].get<std::string>();
            EXPECT_TRUE(skies.count(sky)) << m.file << " uses sky '" << sky << "', which build-setup/cmake/skies.cmake doesn't fetch";
        }
    }
}

// ED3: the live editor saves a mood by changing only the edited values in a
// copy of its file; comments, order and every other field stay.
TEST(Mood, SavingChangesOnlyTheEditedValues) {
    namespace fs = std::filesystem;
    const fs::path dir = khy_test::tempRoot() / "khy_mood_save_test";
    fs::remove_all(dir);
    fs::create_directories(dir);
    const fs::path from = dir / "test_mood.yaml";
    std::ofstream(from) << "# a comment that stays\ntitle: Test\nsky:\n  top: \"#203040\"\n  horizon: \"#8090a0\"\nsun:\n  azimuth: 140   # from the south-east\n  intensity: 2.4\nexposure: 0.95\n";
    std::string error;
    std::optional<khy::Mood> m = khy::loadMood(from.string(), &error);
    KHY_ASSERT_HAS_VALUE(m) << error;
    m->exposure = 1.4f;
    m->sunAzimuthDegrees = 200.0f;
    m->fillIntensity = 0.3f; // no fill: section added
    const fs::path to = dir / "game" / "moods" / "test_mood.yaml";
    ASSERT_TRUE(khy::saveMoodChanges(*m, to, &error)) << error;
    std::ifstream in(to);
    const std::string text((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
    in.close(); // Windows can't remove a file that is still open
    EXPECT_NE(text.find("# a comment that stays"), std::string::npos);
    EXPECT_NE(text.find("azimuth: 200   # from the south-east"), std::string::npos);
    EXPECT_NE(text.find("intensity: 2.4"), std::string::npos); // unchanged
    EXPECT_NE(text.find("exposure: 1.4"), std::string::npos);
    EXPECT_NE(text.find("fill:\n  intensity: 0.3"), std::string::npos);
    std::optional<khy::Mood> back = khy::loadMood(to.string(), &error);
    KHY_ASSERT_HAS_VALUE(back) << error;
    EXPECT_FLOAT_EQ(back->exposure, 1.4f);
    EXPECT_FLOAT_EQ(back->sunAzimuthDegrees, 200.0f);
    EXPECT_FLOAT_EQ(back->sunIntensity, 2.4f);
    EXPECT_FLOAT_EQ(back->fillIntensity, 0.3f);
    fs::remove_all(dir);
}

// The inspector's colour and fog edits are saved too: colours as "#rrggbb"
// when they fit (read back within 8-bit sRGB), brighter ones as [r, g, b];
// a colour changed by less than one sRGB step is left as it was.
TEST(Mood, SavingKeepsColoursAndFogShape) {
    namespace fs = std::filesystem;
    const fs::path dir = khy_test::tempRoot() / "khy_mood_colour_test";
    fs::remove_all(dir);
    fs::create_directories(dir);
    const fs::path from = dir / "c.yaml";
    std::ofstream(from) << "title: C\nsun:\n  color: \"#fff4e0\"\n  intensity: 2\nfill:\n  color: \"#9db8ff\"\n  intensity: 0.2\nfog:\n  density: 0.001\n";
    std::string error;
    std::optional<khy::Mood> m = khy::loadMood(from.string(), &error);
    KHY_ASSERT_HAS_VALUE(m) << error;
    ASSERT_TRUE(m->sunColor);
    m->sunColor = glm::vec3(1.0f, 0.5f, 0.25f);
    m->fillColor += glm::vec3(0.0005f); // under one sRGB step: unchanged in the file
    m->fog.heightFalloff = 0.2f;
    m->fog.sunScatter = 1.5f;
    m->fog.skyDistance = 900.0f;
    const fs::path to = dir / "out" / "c.yaml";
    ASSERT_TRUE(khy::saveMoodChanges(*m, to, &error)) << error;
    std::ifstream in(to);
    const std::string text((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
    in.close();
    EXPECT_NE(text.find("color: \"#9db8ff\""), std::string::npos) << text;
    EXPECT_NE(text.find("heightFalloff: 0.2"), std::string::npos) << text;
    std::optional<khy::Mood> back = khy::loadMood(to.string(), &error);
    KHY_ASSERT_HAS_VALUE(back) << error;
    KHY_ASSERT_HAS_VALUE(back->sunColor);
    const glm::vec3 savedSun = *back->sunColor;
    EXPECT_NEAR(savedSun.r, 1.0f, 0.01f);
    EXPECT_NEAR(savedSun.g, 0.5f, 0.01f);
    EXPECT_NEAR(savedSun.b, 0.25f, 0.01f);
    EXPECT_FLOAT_EQ(back->fog.heightFalloff, 0.2f);
    EXPECT_FLOAT_EQ(back->fog.sunScatter, 1.5f);
    EXPECT_FLOAT_EQ(back->fog.skyDistance, 900.0f);
    EXPECT_FLOAT_EQ(back->fog.density, 0.001f);
    // Brighter than white: linear numbers.
    back->sunColor = glm::vec3(2.0f, 1.0f, 0.5f);
    ASSERT_TRUE(khy::saveMoodChanges(*back, to, &error)) << error;
    std::optional<khy::Mood> bright = khy::loadMood(to.string(), &error);
    KHY_ASSERT_HAS_VALUE(bright) << error;
    KHY_ASSERT_HAS_VALUE(bright->sunColor);
    const glm::vec3 brightSun = *bright->sunColor;
    EXPECT_FLOAT_EQ(brightSun.r, 2.0f);
    fs::remove_all(dir);
}

// A living sky (engine/shaders/sky.frag starTwinkle): stars flicker a few times a second, more through
// the thick air near the horizon, and hold steady when twinkle is off.
TEST(Sky, StarsTwinkleMoreNearTheHorizonAndStopWhenOff) {
    auto spread = [](float twinkle, float up) { // mean and standard deviation over ten seconds at 60 frames a second
        double sum = 0.0, sum2 = 0.0;
        const int n = 600;
        for (int i = 0; i < n; ++i) {
            const double b = static_cast<double>(khy::starTwinkle(twinkle, static_cast<float>(i) / 60.0f, 0.37f, up));
            sum += b;
            sum2 += b * b;
        }
        const double mean = sum / n;
        return std::make_pair(mean, std::sqrt(std::max(0.0, sum2 / n - mean * mean)));
    };
    const auto zenith = spread(1.0f, 1.0f), horizon = spread(1.0f, 0.05f);
    EXPECT_NEAR(zenith.first, 1.0, 0.05) << "on average as bright as a steady star";
    EXPECT_GT(zenith.second, 0.05) << "but it flickers";
    EXPECT_GT(horizon.second, zenith.second * 2.5) << "much more low in the sky";
    EXPECT_EQ(spread(0.0f, 0.05f).second, 0.0) << "twinkle 0: steady";
    // Not in step: two stars (two seeds) are not at the same brightness at the same moment.
    int differ = 0;
    for (int i = 0; i < 60; ++i)
        if (std::abs(khy::starTwinkle(1.0f, static_cast<float>(i) / 60.0f, 0.2f, 0.5f) - khy::starTwinkle(1.0f, static_cast<float>(i) / 60.0f, 0.8f, 0.5f)) > 0.02f) ++differ;
    EXPECT_GT(differ, 40);
    // Flickers a few times a second: not a slow pulse, not noise on every frame.
    int crossings = 0;
    float last = khy::starTwinkle(1.0f, 0.0f, 0.37f, 0.5f) - 1.0f;
    for (int i = 1; i <= 600; ++i) {
        const float b = khy::starTwinkle(1.0f, static_cast<float>(i) / 60.0f, 0.37f, 0.5f) - 1.0f;
        if (b * last < 0.0f) ++crossings;
        last = b;
    }
    EXPECT_GT(crossings, 20 * 2) << "more than twice a second over ten seconds";
    EXPECT_LT(crossings, 300) << "smooth from frame to frame";
}

TEST(Sky, AMovingFlatAmbientDoesNotRebuildASkyThatLightsTheScene) {
    khy::SkyResolver resolver;
    resolver.setAsync(false);
    khy::Sky sky;
    sky.kind = khy::Sky::Kind::Gradient;
    sky.lightsScene = true;
    khy::Fog fog;
    resolver.resolve(sky, fog, glm::vec3(0.2f));
    const unsigned first = resolver.rebuilds();
    EXPECT_EQ(first, 1u);
    for (int i = 0; i < 5; ++i) resolver.resolve(sky, fog, glm::vec3(0.2f + 0.01f * float(i + 1)));
    EXPECT_EQ(resolver.rebuilds(), first); // the sky's own light fills the scene: the flat colour is not read
    sky.lightsScene = false;               // now the flat colour IS the ambient: it must be rebuilt, and again when it moves
    resolver.resolve(sky, fog, glm::vec3(0.3f));
    EXPECT_EQ(resolver.rebuilds(), first + 1);
    resolver.resolve(sky, fog, glm::vec3(0.4f));
    EXPECT_EQ(resolver.rebuilds(), first + 2);
    expectNear(resolver.resolve(sky, fog, glm::vec3(0.4f)).ambient.irradiance(glm::vec3(0, 1, 0)), glm::vec3(0.4f), 1e-5f);
}

// G709 (row 158 audit): a missing sky picture said "can't read sky image ... (unknown reason)"; it says not found.
TEST(Sky, AMissingSkyImageSaysNotFoundAndItsPath) {
    const std::string path = (std::filesystem::temp_directory_path() / "khy_no_such_sky_g709.hdr").string();
    std::error_code ec;
    std::filesystem::remove(path, ec);
    std::string error;
    EXPECT_EQ(khy::SkyImage::load(path, &error), nullptr);
    EXPECT_NE(error.find("not found"), std::string::npos) << error;
    EXPECT_NE(error.find(path), std::string::npos) << error;
    EXPECT_EQ(error.find("unknown reason"), std::string::npos) << error;
}
