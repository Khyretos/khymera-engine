// The editor's Lighting panel sums (khy/EditorLook.h) and the mood file it
// saves (khy/Mood.h saveMoodChanges: the sky, fog colour, look and LUT),
// and the mood row's title in the Inspector and the status bar.
#include "TestEnv.h"
#include "khy/ColorLut.h"
#include "khy/Index.h"
#include "khy/EditorLook.h"
#include "khy/Mood.h"
#include "khy/modules/EditorModule.h"

#include <gtest/gtest.h>

#include "TestOptional.h"
#include "moods_data.h"

#include <algorithm>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <optional>
#include <string>
#include <vector>

namespace {

namespace fs = std::filesystem;

struct TempDir {
    fs::path path;
    explicit TempDir(const char* name) : path(khy_test::tempRoot() / name) {
        fs::remove_all(path);
        fs::create_directories(path);
    }
    ~TempDir() { fs::remove_all(path); }
};

// A shipped mood (assets/moods/<name>.yaml), loaded the way the game
// loads it (by its file, so the name is the file's).
std::optional<khy::Mood> shippedMood(const fs::path& dir, const std::string& name) {
    for (const ShippedMood& m : kShippedMoods)
        if (m.file == name + ".yaml") {
            const fs::path to = dir / m.file;
            std::ofstream(to, std::ios::binary) << m.text;
            std::string error;
            std::optional<khy::Mood> mood = khy::loadMood(to.string(), &error);
            EXPECT_TRUE(mood) << error;
            return mood;
        }
    ADD_FAILURE() << "no shipped mood " << name;
    return std::nullopt;
}

std::string readAll(const fs::path& p) {
    std::ifstream in(p, std::ios::binary);
    return { std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>() };
}

} // namespace

TEST(EditorLook, DomePutsTheSunWhereItStands) {
    // North up, east right, straight up in the middle, the horizon on the circle.
    const glm::vec2 north = khy::editor::domeOffset(0.0f, 0.0f);
    EXPECT_NEAR(north.x, 0.0f, 1e-5f);
    EXPECT_NEAR(north.y, -1.0f, 1e-5f);
    const glm::vec2 east = khy::editor::domeOffset(90.0f, 0.0f);
    EXPECT_NEAR(east.x, 1.0f, 1e-5f);
    EXPECT_NEAR(east.y, 0.0f, 1e-5f);
    EXPECT_NEAR(glm::length(khy::editor::domeOffset(215.0f, 90.0f)), 0.0f, 1e-5f);
    EXPECT_NEAR(glm::length(khy::editor::domeOffset(215.0f, 45.0f)), 0.5f, 1e-5f);
    EXPECT_NEAR(glm::length(khy::editor::domeOffset(215.0f, -9.0f)), 1.1f, 1e-5f); // a sun just down: past the rim
    // And back, for dragging.
    for (float az : { 10.0f, 140.0f, 215.0f, 350.0f })
        for (float el : { -8.0f, 5.0f, 35.0f, 80.0f }) {
            float a = 0.0f, e = 0.0f;
            khy::editor::domeAngles(khy::editor::domeOffset(az, el), a, e);
            EXPECT_NEAR(a, az, 1e-3f);
            EXPECT_NEAR(e, el, 1e-3f);
            const glm::vec3 d = khy::editor::domeDirection(khy::editor::domeOffset(az, el));
            const glm::vec3 want = khy::sunDirectionFrom(az, el);
            EXPECT_NEAR(glm::dot(d, want), 1.0f, 1e-5f);
        }
}

TEST(EditorLook, DomeLightFollowsTheSky) {
    khy::Sky sky;
    sky.kind = khy::Sky::Kind::Gradient;
    sky.zenith = { 0.1f, 0.2f, 0.8f };
    sky.horizon = { 0.9f, 0.6f, 0.3f };
    const int rings = 8, segments = 12;
    const std::vector<glm::vec3> light = khy::editor::skyDomeLight(sky, nullptr, 1.0f, rings, segments);
    ASSERT_EQ(light.size(), size_t(rings * segments));
    // Bluer near the top, warmer at the rim; the same all round.
    EXPECT_GT(light[0].b, light[size_t((rings - 1) * segments)].b);
    EXPECT_LT(light[0].r, light[size_t((rings - 1) * segments)].r);
    EXPECT_NEAR(light[3].r, light[7].r, 1e-6f);
    // An image sky: read from the picture, turned by the yaw.
    // A 4 x 2 equirect image: one bright column, which faces north (u = 0.5) unturned.
    std::vector<float> rgb(4 * 2 * 3, 0.0f);
    for (int y = 0; y < 2; ++y)
        for (int c = 0; c < 3; ++c) rgb[khy::toIndex((y * 4 + 2) * 3 + c)] = 1.0f;
    const khy::SkyImage image(4, 2, rgb);
    sky.kind = khy::Sky::Kind::Image;
    auto northLight = [&](float yaw) {
        sky.yawDegrees = yaw;
        const std::vector<glm::vec3> l = khy::editor::skyDomeLight(sky, &image, 2.0f, 4, 16);
        float north = 0.0f;
        for (int g : { 0, 15 }) north += l[khy::toIndex(3 * 16 + g)].r; // the ring nearest the horizon, either side of north
        return north;
    };
    EXPECT_GT(northLight(0.0f), northLight(180.0f) + 0.5f);
}

TEST(EditorLook, ScreenColourIsTheGamesCurveAndLook) {
    const khy::ColorGrade none;
    const khy::PostParams plain = khy::makePostParams(khy::ToneMapper::None, 1.0f, none);
    const glm::vec3 grey = khy::editor::displayColour(glm::vec3(0.214f), plain); // linear 0.214 is sRGB about 0.5
    EXPECT_NEAR(grey.r, 0.5f, 0.01f);
    // Exposure brightens, a look changes it; never past 0..1.
    const khy::PostParams agx = khy::makePostParams(khy::ToneMapper::AgX, 1.0f, none);
    const khy::PostParams brighter = khy::makePostParams(khy::ToneMapper::AgX, 2.0f, none);
    EXPECT_GT(khy::editor::displayColour(glm::vec3(0.2f), brighter).g, khy::editor::displayColour(glm::vec3(0.2f), agx).g);
    khy::ColorGrade golden;
    ASSERT_TRUE(khy::ColorGrade::preset("golden", golden));
    const glm::vec3 warm = khy::editor::displayColour(glm::vec3(0.3f), khy::makePostParams(khy::ToneMapper::AgX, 1.0f, golden));
    EXPECT_GT(warm.r, warm.b);
    const glm::vec3 hot = khy::editor::displayColour(glm::vec3(1000.0f), agx);
    EXPECT_LE(hot.r, 1.0f);
    // A LUT goes on last: an inverting table.
    khy::ColorLut lut = khy::ColorLut::identity(2);
    for (glm::vec3& v : lut.table) v = glm::vec3(1.0f) - v;
    EXPECT_NEAR(khy::editor::displayColour(glm::vec3(0.214f), plain, &lut).r, 0.5f, 0.01f);
    EXPECT_NEAR(khy::editor::displayColour(glm::vec3(0.0f), plain, &lut).r, 1.0f, 1e-4f);
}

TEST(EditorLook, FogThinsUpwardsAndHidesTheFar) {
    khy::Fog fog;
    fog.enabled = true;
    fog.density = 0.01f;
    fog.heightFalloff = 0.1f;
    fog.height = 0.0f;
    fog.maxOpacity = 0.9f;
    EXPECT_NEAR(khy::editor::fogDensityAt(fog, 0.0f), 0.01f, 1e-7f);
    EXPECT_NEAR(khy::editor::fogDensityAt(fog, 10.0f), 0.01f * std::exp(-1.0f), 1e-7f);
    const glm::vec3 eye(0.0f, 2.0f, 0.0f), level(0.0f, 0.0f, -1.0f);
    const float near = khy::editor::fogAmount(fog, eye, level, 10.0f), far = khy::editor::fogAmount(fog, eye, level, 400.0f);
    EXPECT_GT(near, 0.0f);
    EXPECT_GT(far, near);
    EXPECT_LE(far, 0.9f + 1e-6f); // the cap keeps far hills
    // Level: 1 - exp(-density * distance).
    const float d = khy::editor::fogDensityAt(fog, 2.0f);
    EXPECT_NEAR(near, 1.0f - std::exp(-d * 10.0f), 1e-5f);
    // Looking up sees less of it than looking level; the sky through it is finite looking up.
    const glm::vec3 up = glm::normalize(glm::vec3(0.0f, 1.0f, -1.0f));
    EXPECT_LT(khy::editor::fogAmount(fog, eye, up, 100.0f), khy::editor::fogAmount(fog, eye, level, 100.0f));
    EXPECT_LT(khy::editor::fogAmount(fog, eye, up, -1.0f), 0.9f);
    // How far one sees: where it hides 95%; past the cap, never.
    fog.maxOpacity = 1.0f;
    const float see = khy::editor::fogSeeingDistance(fog, 2.0f);
    EXPECT_NEAR(khy::editor::fogAmount(fog, eye, level, see), 0.95f, 1e-3f);
    fog.maxOpacity = 0.8f;
    EXPECT_LT(khy::editor::fogSeeingDistance(fog, 2.0f), 0.0f);
    fog.enabled = false;
    EXPECT_EQ(khy::editor::fogAmount(fog, eye, level, 400.0f), 0.0f);
}

TEST(EditorLook, DayHoursFollowTheClock) {
    khy::DayNight clock;
    const std::vector<khy::editor::DayHour> day = khy::editor::dayHours(clock, 48);
    ASSERT_EQ(day.size(), 48u);
    EXPECT_FLOAT_EQ(day[24].hour, 12.0f);
    EXPECT_GT(day[24].sunElevation, 50.0f); // noon
    EXPECT_LT(day[0].sunElevation, 0.0f);   // midnight
    EXPECT_TRUE(day[0].moonlit);
    EXPECT_FALSE(day[24].moonlit);
    EXPECT_GT(day[24].keyIntensity, day[0].keyIntensity);
}

// The Lighting panel saves the sky, the fog's colour, the look and the LUT
// too, still changing only what changed.
TEST(EditorLook, MoodSavesSkyFogColourLookAndLut) {
    TempDir dir("khy_editor_look_mood");
    fs::create_directories(dir.path / "luts");
    {
        std::ofstream lut(dir.path / "luts" / "warm.cube");
        lut << "LUT_3D_SIZE 2\n";
        for (int b = 0; b < 2; ++b)
            for (int g = 0; g < 2; ++g)
                for (int r = 0; r < 2; ++r) lut << r << ' ' << g << ' ' << b << '\n';
    }
    fs::create_directories(dir.path / "moods");
    const fs::path from = dir.path / "moods" / "test.yaml";
    std::ofstream(from) << "# stays\ntitle: Test\nsky:\n  zenith: \"#203040\"\n  horizon: \"#8090a0\"   # the haze\nlook: golden\nexposure: 1\n";
    std::string error;
    std::optional<khy::Mood> m = khy::loadMood(from.string(), &error);
    KHY_ASSERT_HAS_VALUE(m) << error;
    EXPECT_EQ(khy::gradePresetName(m->grade), "golden");
    // Change the sky's colours and shape, give it fog with a colour of its own, a hand look and a LUT.
    m->title = "Test: edited";
    m->sky.zenith = glm::vec3(0.05f, 0.1f, 0.5f);
    m->sky.horizonFalloff = 3.5f;
    m->sky.ambientStrength = 0.4f;
    m->sky.lightsScene = false;
    m->fog.enabled = true;
    m->fog.density = 0.002f;
    m->fog.colorFromSky = false;
    m->fog.color = glm::vec3(1.0f, 0.0f, 0.0f);
    m->grade.slope = glm::vec3(1.1f, 1.0f, 0.9f);
    m->grade.saturation = 1.2f;
    m->lutName = "warm";
    m->lut = khy::findMoodLut("warm", from.parent_path(), &error);
    ASSERT_TRUE(m->lut) << error;
    const fs::path to = dir.path / "game" / "moods" / "test.yaml";
    ASSERT_TRUE(khy::saveMoodChanges(*m, to, &error)) << error;
    const std::string text = readAll(to);
    EXPECT_NE(text.find("# stays"), std::string::npos) << text;
    EXPECT_NE(text.find("horizon: \"#8090a0\"   # the haze"), std::string::npos) << text; // untouched
    EXPECT_NE(text.find("title: \"Test: edited\""), std::string::npos) << text;
    EXPECT_NE(text.find("horizonFalloff: 3.5"), std::string::npos) << text;
    EXPECT_NE(text.find("lightsScene: false"), std::string::npos) << text;
    EXPECT_EQ(text.find("look: golden"), std::string::npos) << text;
    // It reads back the same. The copy finds its LUT from its own folder, so the game has the table too.
    fs::create_directories(dir.path / "game" / "luts");
    fs::copy_file(dir.path / "luts" / "warm.cube", dir.path / "game" / "luts" / "warm.cube");
    std::optional<khy::Mood> back = khy::loadMood(to.string(), &error);
    KHY_ASSERT_HAS_VALUE(back) << error << "\n" << text;
    EXPECT_EQ(back->title, "Test: edited");
    EXPECT_NEAR(back->sky.zenith.b, 0.5f, 0.01f);
    EXPECT_FLOAT_EQ(back->sky.horizonFalloff, 3.5f);
    EXPECT_FLOAT_EQ(back->sky.ambientStrength, 0.4f);
    EXPECT_FALSE(back->sky.lightsScene);
    EXPECT_TRUE(back->fog.enabled);
    EXPECT_FALSE(back->fog.colorFromSky);
    EXPECT_NEAR(back->fog.color.r, 1.0f, 0.01f);
    EXPECT_FLOAT_EQ(back->grade.slope.r, 1.1f);
    EXPECT_FLOAT_EQ(back->grade.saturation, 1.2f);
    EXPECT_EQ(back->lutName, "warm");
    ASSERT_TRUE(back->lut);
    // Back to a preset: its name again, one line. The LUT off: gone. Fog off: density 0.
    ASSERT_TRUE(khy::ColorGrade::preset("cool", back->grade));
    back->lutName.clear();
    back->lut.reset();
    back->fog.enabled = false;
    ASSERT_TRUE(khy::saveMoodChanges(*back, to, &error)) << error;
    const std::string again = readAll(to);
    EXPECT_NE(again.find("look: cool\n"), std::string::npos) << again;
    EXPECT_EQ(again.find("slope:"), std::string::npos) << again;
    EXPECT_EQ(again.find("lut:"), std::string::npos) << again;
    std::optional<khy::Mood> last = khy::loadMood(to.string(), &error);
    KHY_ASSERT_HAS_VALUE(last) << error;
    EXPECT_FALSE(last->fog.enabled);
    EXPECT_EQ(khy::gradePresetName(last->grade), "cool");
    EXPECT_TRUE(last->lutName.empty());
}

TEST(EditorLook, MoodSkyImageAndListsByName) {
    TempDir dir("khy_editor_look_sky");
    fs::create_directories(dir.path / "skies");
    fs::create_directories(dir.path / "moods");
    std::ofstream(dir.path / "skies" / "dawn.hdr") << "not read here";
    std::ofstream(dir.path / "skies" / "notes.txt") << "not a sky";
    const fs::path moods = dir.path / "moods";
    const std::vector<std::string> skies = khy::listSkyImages(moods);
    EXPECT_NE(std::find(skies.begin(), skies.end(), "dawn"), skies.end());
    EXPECT_EQ(std::find(skies.begin(), skies.end(), "notes"), skies.end());
    const std::string path = khy::findSkyImage("dawn", moods);
    EXPECT_NE(path.find("skies/dawn.hdr"), std::string::npos);
    EXPECT_EQ(khy::skyImageName(path, moods), "dawn");
    // Gradient to image: the name goes in; and back: the image goes out.
    const fs::path from = moods / "m.yaml";
    std::ofstream(from) << "sky:\n  zenith: \"#203040\"\n  horizonFalloff: 2\n";
    std::string error;
    std::optional<khy::Mood> m = khy::loadMood(from.string(), &error);
    KHY_ASSERT_HAS_VALUE(m) << error;
    m->sky.kind = khy::Sky::Kind::Image;
    m->sky.image = path;
    ASSERT_TRUE(khy::saveMoodChanges(*m, from, &error)) << error;
    EXPECT_NE(readAll(from).find("image: dawn"), std::string::npos) << readAll(from);
    std::optional<khy::Mood> back = khy::loadMood(from.string(), &error);
    KHY_ASSERT_HAS_VALUE(back) << error;
    EXPECT_EQ(back->sky.kind, khy::Sky::Kind::Image);
    back->sky.kind = khy::Sky::Kind::Gradient;
    ASSERT_TRUE(khy::saveMoodChanges(*back, from, &error)) << error;
    EXPECT_EQ(readAll(from).find("image:"), std::string::npos) << readAll(from);
}

TEST(EditorLook, ChannelHistoryKeepsTheLastSamplesPerChannel) {
    khy::editor::ChannelHistory h(0.5f, 4);
    h.setChannels({ "hunger", "fear" });
    ASSERT_EQ(h.channels(), 2u);
    EXPECT_EQ(h.name(1), "fear");
    h.add(0.0f, { 0.1f, 0.0f });
    h.add(0.2f, { 0.9f, 0.9f }); // too soon: no sample
    EXPECT_EQ(h.size(), 1u);
    for (int i = 1; i <= 6; ++i) h.add(0.5f * float(i), { 0.1f * float(i), 0.5f });
    EXPECT_EQ(h.size(), 4u) << "only the last four";
    EXPECT_FLOAT_EQ(h.latest(0), 0.6f);
    EXPECT_FLOAT_EQ(h.at(0, 0), 0.3f);
    EXPECT_FLOAT_EQ(h.span(), 2.0f);
    h.add(0.0f, { 1.0f, 1.0f }); // the clock went back: start again
    EXPECT_EQ(h.size(), 1u);
    h.clear();
    EXPECT_EQ(h.size(), 0u);
}

TEST(EditorLook, WeatherHistoryKeepsTheLastMinutesAndEveryFlash) {
    khy::editor::WeatherHistory h(0.2f, 10);
    khy::WeatherState s;
    s.clouds = 0.5f;
    h.add(0.0f, s);
    ASSERT_EQ(h.size(), 1u) << "the first call takes a sample";
    EXPECT_FLOAT_EQ(h.latest(khy::editor::WeatherHistory::Clouds), 0.5f);
    // A flash between two samples is kept in the next one.
    s.flash = 0.9f;
    h.add(0.05f, s);
    s.flash = 0.0f;
    h.add(0.1f, s);
    EXPECT_EQ(h.size(), 1u);
    h.add(0.21f, s);
    ASSERT_EQ(h.size(), 2u);
    EXPECT_FLOAT_EQ(h.latest(khy::editor::WeatherHistory::Flash), 0.9f);
    h.add(0.41f, s);
    EXPECT_FLOAT_EQ(h.latest(khy::editor::WeatherHistory::Flash), 0.0f) << "and only there";
    // A long frame leaves its time in the graph; it never holds more than `most`.
    s.rainFall = 0.7f;
    h.add(1.01f, s);
    EXPECT_EQ(h.size(), 6u);
    EXPECT_FLOAT_EQ(h.at(khy::editor::WeatherHistory::Rain, 5), 0.7f);
    EXPECT_FLOAT_EQ(h.at(khy::editor::WeatherHistory::Rain, 0), 0.0f);
    h.add(100.0f, s);
    EXPECT_EQ(h.size(), 10u);
    EXPECT_FLOAT_EQ(h.span(), 2.0f);
    // Time going back (another weather) starts again.
    h.add(3.0f, s);
    EXPECT_EQ(h.size(), 1u);
    // What each channel reads.
    khy::WeatherState v;
    v.rainFall = 0.1f;
    v.snowFall = 0.2f;
    v.visibility = 300.0f;
    v.windSpeed = 7.0f;
    v.temperature = -3.0f;
    v.sunlight = 0.4f;
    EXPECT_FLOAT_EQ(khy::editor::WeatherHistory::value(v, khy::editor::WeatherHistory::Rain), 0.1f);
    EXPECT_FLOAT_EQ(khy::editor::WeatherHistory::value(v, khy::editor::WeatherHistory::Snow), 0.2f);
    EXPECT_FLOAT_EQ(khy::editor::WeatherHistory::value(v, khy::editor::WeatherHistory::Visibility), 300.0f);
    EXPECT_FLOAT_EQ(khy::editor::WeatherHistory::value(v, khy::editor::WeatherHistory::Wind), 7.0f);
    EXPECT_FLOAT_EQ(khy::editor::WeatherHistory::value(v, khy::editor::WeatherHistory::Temperature), -3.0f);
    EXPECT_FLOAT_EQ(khy::editor::WeatherHistory::value(v, khy::editor::WeatherHistory::Sunlight), 0.4f);
}

// Task 128: the Inspector title and the status bar said "Mood: clear_day"
// while golden_hour was loaded. The row was picked (and its label kept)
// under the first mood; the title now follows the mood that is loaded.
TEST(EditorLook, MoodRowTitleFollowsTheLoadedMood) {
    using Item = khy::EditorModule::Item;
    TempDir dir("khy_test_mood_title");
    const std::optional<khy::Mood> clear = shippedMood(dir.path, "clear_day");
    const std::optional<khy::Mood> golden = shippedMood(dir.path, "golden_hour");
    if (!clear || !golden) FAIL() << "clear_day and golden_hour must ship";
    EXPECT_EQ(golden->name, "golden_hour");

    // Loaded straight away: the row says so.
    const Item row{ Item::Kind::Look, 0, khy::EditorModule::rowTitle({ Item::Kind::Look, 0, {} }, *golden) };
    EXPECT_EQ(row.label, "Mood: golden_hour");

    // Picked under clear_day, then the game (or KHY_MOOD, or a Lighting card) switches.
    const Item picked{ Item::Kind::Look, 0, khy::EditorModule::rowTitle({ Item::Kind::Look, 0, {} }, *clear) };
    EXPECT_EQ(picked.label, "Mood: clear_day");
    EXPECT_EQ(khy::EditorModule::rowTitle(picked, *golden), "Mood: golden_hour");
    EXPECT_EQ(khy::EditorModule::rowTitle(picked, *clear), "Mood: clear_day"); // and back

    // No mood at all, and rows that aren't the mood keep their own label.
    EXPECT_EQ(khy::EditorModule::rowTitle(picked, khy::Mood{}), "Mood: (none)");
    const Item sun{ Item::Kind::Light, 0, "Sun" };
    EXPECT_EQ(khy::EditorModule::rowTitle(sun, *golden), "Sun");
}

// Task 128b: with KHY_MOOD=night and KHY_EDITOR_LOOK=dusk the editor kept
// night. The rule (docs/MOODS.md): KHY_MOOD stands in for the game's moods,
// a tool's pick (the editor) always goes through.
TEST(EditorLook, KhyMoodHoldsTheGameButNotTheEditor) {
    using khy::MoodAsker;
    // Nothing set: both get what they ask for.
    EXPECT_EQ(khy::moodToLoad("golden_hour", MoodAsker::Game, ""), "golden_hour");
    EXPECT_EQ(khy::moodToLoad("dusk", MoodAsker::Tool, ""), "dusk");
    // KHY_MOOD set: the game's ask keeps the loaded mood...
    EXPECT_EQ(khy::moodToLoad("golden_hour", MoodAsker::Game, "night"), "");
    // ...and the editor (KHY_EDITOR_LOOK, the Lighting panel, undo) switches.
    EXPECT_EQ(khy::moodToLoad("dusk", MoodAsker::Tool, "night"), "dusk");
    // KHY_MOOD itself is applied at start as a tool's pick.
    EXPECT_EQ(khy::moodToLoad("night", MoodAsker::Tool, "night"), "night");
}

// G387: the fog's cap was a hard min(), so the fog's growth with the view's elevation stopped dead where it reached the cap: a hard line
// across the sky. The soft cap leaves the fog alone up to half the cap, never reaches the cap and has no corner anywhere.
TEST(EditorLook, FogSoftCapHasNoCornerAtTheCap) {
    using khy::editor::fogSoftCap;
    EXPECT_FLOAT_EQ(fogSoftCap(0.3f, 0.8f), 0.3f);          // up to half the cap: untouched
    EXPECT_LT(fogSoftCap(5.0f, 0.8f), 0.8f);                // never quite the cap ...
    EXPECT_GT(fogSoftCap(5.0f, 0.8f), 0.79f);               // ... but close to it
    EXPECT_FLOAT_EQ(fogSoftCap(0.97f, 1.0f), 0.97f);        // no cap: untouched
    float worstSlopeStep = 0.0f, previousSlope = 1.0f, last = 0.0f, hardWorst = 0.0f, hardPrev = 1.0f, hardLast = 0.0f;
    for (int i = 1; i <= 3000; ++i) { // amounts up to 3: the sky towards the horizon grows far past the cap
        const float a = static_cast<float>(i) / 1000.0f;
        const float soft = fogSoftCap(a, 0.8f), hard = std::min(a, 0.8f);
        EXPECT_LE(soft, 0.8f);
        EXPECT_GE(soft, last - 1e-6f) << "never gets thinner as the fog thickens";
        const float slope = (soft - last) * 1000.0f, hardSlope = (hard - hardLast) * 1000.0f;
        if (i > 1) {
            worstSlopeStep = std::max(worstSlopeStep, std::abs(slope - previousSlope));
            hardWorst = std::max(hardWorst, std::abs(hardSlope - hardPrev));
        }
        previousSlope = slope, last = soft, hardPrev = hardSlope, hardLast = hard;
    }
    EXPECT_GT(hardWorst, 0.9f) << "the old min() jumps from slope 1 to 0 in one step";
    EXPECT_LT(worstSlopeStep, 0.05f) << "the soft cap eases from slope 1 to 0";
}
