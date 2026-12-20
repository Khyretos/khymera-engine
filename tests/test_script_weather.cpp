// weather.* in Lua (khy/ScriptWeather.h, ENG-F81).
#include "khy/Application.h"
#include "khy/LuaAux.h"
#include "khy/ScriptVM.h"
#include "khy/ScriptWeather.h"

#include <gtest/gtest.h>
#include <lua.h>

#include <cmath>
#include <map>

using namespace khy;

namespace {

double globalNumber(ScriptVM& vm, const char* name, const std::string& source = "console") {
    vm.pushEnv(source);
    lua_getfield(vm.state(), -1, name);
    const double v = lua_tonumber(vm.state(), -1);
    lua_pop(vm.state(), 2);
    return v;
}
std::string globalString(ScriptVM& vm, const char* name, const std::string& source = "console") {
    vm.pushEnv(source);
    lua_getfield(vm.state(), -1, name);
    std::string v = lua_isstring(vm.state(), -1) ? lua_tostring(vm.state(), -1) : "";
    lua_pop(vm.state(), 2);
    return v;
}
bool globalBool(ScriptVM& vm, const char* name, const std::string& source = "console") {
    vm.pushEnv(source);
    lua_getfield(vm.state(), -1, name);
    const bool v = lua_toboolean(vm.state(), -1);
    lua_pop(vm.state(), 2);
    return v;
}
std::string lastError(const ScriptVM& vm) { return vm.errors().empty() ? std::string() : vm.errors().back().message; }

struct Fixture {
    ScriptVM vm;
    ScriptWeather weather;
    Lighting lighting;
    glm::vec3 camera{ 10.0f, 2.0f, 5.0f };
    float hour = -1.0f;
    struct Stream {
        std::string effect;
        int count = 0;
        glm::vec3 position{ 0.0f };
        float floor = 0.0f;
        float density = 1.0f;
        int calls = 0;
    };
    std::map<std::string, Stream> streams;
    glm::vec3 wind{ 0.0f };

    Fixture() {
        lighting.lights[0].enabled = true;
        lighting.lights[0].intensity = 2.5f;
        lighting.exposure = 1.0f;
        lighting.ambientColor = glm::vec3(0.2f, 0.3f, 0.4f);
        weather.attach(&lighting);
        weather.precipitation = [this](const std::string& family, const std::string& effect, int count, const glm::vec3& position, float floor, float density) {
            Stream& s = streams[family];
            s.density = density;
            s.effect = effect;
            s.count = count;
            s.position = position;
            s.floor = floor;
            ++s.calls;
        };
        weather.wind = [this](const glm::vec3& w) { wind = w; };
        // a dark storm without lightning, for tests that look at the light (a flash would make them depend on chance)
        WeatherType dark = *weather.weather().type("storm");
        dark.name = "dark_storm";
        dark.lightning = 0.0f;
        weather.weather().defineType(dark);
        weather.bind(vm);
        vm.onUnload = [this](const std::string& source) { weather.release(source); };
    }
    bool run(const std::string& code, const std::string& source = "console") { return vm.runString(code, source); }
    void tick(int n = 1, float dt = 0.1f) {
        for (int i = 0; i < n; ++i) weather.update(dt, vm, camera, hour);
    }
};

} // namespace

TEST(ScriptWeather, StaysQuietUntilAScriptUsesIt) {
    Fixture f;
    const float sun = f.lighting.lights[0].intensity;
    f.tick(50);
    EXPECT_FALSE(f.weather.active());
    EXPECT_EQ(f.lighting.lights[0].intensity, sun) << "a game without weather is not touched";
    EXPECT_TRUE(f.streams.empty());
    EXPECT_EQ(f.wind, glm::vec3(0.0f));
}

TEST(ScriptWeather, TheEditorCanStartAndStopIt) {
    Fixture f;
    const float sun = f.lighting.lights[0].intensity;
    f.weather.start("editor");
    EXPECT_TRUE(f.weather.active());
    EXPECT_EQ(f.weather.owner(), "editor");
    f.weather.weather().setWeather("dark_storm", 0.0f);
    f.tick(5);
    EXPECT_LT(f.lighting.lights[0].intensity, sun) << "the storm darkens the sun";
    // A script's weather.set doesn't take it over.
    ASSERT_TRUE(f.run("weather.set('clear', 0)", "game.lua"));
    EXPECT_EQ(f.weather.owner(), "editor");
    f.weather.release("game.lua");
    EXPECT_TRUE(f.weather.active()) << "only its owner's going stops it";
    f.weather.stop();
    EXPECT_FALSE(f.weather.active());
    EXPECT_EQ(f.weather.owner(), "");
    EXPECT_FLOAT_EQ(f.lighting.lights[0].intensity, sun) << "the light goes back";
    EXPECT_TRUE(f.weather.hourFromClock());
}

TEST(ScriptWeather, RainFallsAroundTheCameraAndDimsTheLight) {
    Fixture f;
    ASSERT_TRUE(f.run("ok, why = weather.set('rain', 0) cur = weather.current()")) << lastError(f.vm);
    EXPECT_TRUE(globalBool(f.vm, "ok"));
    EXPECT_EQ(globalString(f.vm, "cur"), "rain");
    f.tick(5);
    const auto& rain = f.streams["rain"];
    EXPECT_EQ(rain.effect, "rain");
    EXPECT_EQ(rain.count, 2) << "rain 0.6: two emitters";
    EXPECT_EQ(rain.position, f.camera + glm::vec3(0, 10, 0)) << "above the camera";
    EXPECT_NEAR(rain.floor, f.camera.y - 1.8f, 1e-5f) << "the ground is below it";
    EXPECT_EQ(f.streams["snow"].effect, "") << "no snow";
    EXPECT_EQ(f.streams["snow"].count, 0);
    EXPECT_LT(f.lighting.lights[0].intensity, 2.5f * 0.35f) << "the sun is dimmed (rain lets 30% through)";
    EXPECT_LT(f.lighting.ambientColor.g, 0.3f);
    EXPECT_LT(f.lighting.grade.saturation, 1.0f) << "and the colours grey";
    EXPECT_GT(f.lighting.fog.density, 0.0f);
    EXPECT_TRUE(f.lighting.fog.enabled) << "rain brings a little fog";
    EXPECT_GT(glm::length(f.wind), 0.5f) << "the particles get the wind";
    // moves with the camera
    f.camera = glm::vec3(50, 3, -20);
    f.tick();
    EXPECT_EQ(f.streams["rain"].position, f.camera + glm::vec3(0, 10, 0));
}

TEST(ScriptWeather, TheAmountOfRainPicksTheEffectAndTheNumberOfEmitters) {
    Fixture f;
    auto effectFor = [&](const char* weather) {
        f.run(std::string("weather.set('") + weather + "', 0)");
        f.tick(2);
        return std::make_pair(f.streams["rain"].effect, f.streams["rain"].count);
    };
    EXPECT_EQ(effectFor("clear"), (std::pair<std::string, int>{ "", 0 }));
    EXPECT_EQ(effectFor("drizzle"), (std::pair<std::string, int>{ "rain", 1 }));
    EXPECT_EQ(effectFor("rain"), (std::pair<std::string, int>{ "rain", 2 }));
    EXPECT_EQ(effectFor("storm"), (std::pair<std::string, int>{ "downpour", 1 })) << "a cloudburst has its own effect";
    const auto snow = [&](const char* w) {
        f.run(std::string("weather.set('") + w + "', 0)");
        f.tick(2);
        return std::make_pair(f.streams["snow"].effect, f.streams["snow"].count);
    };
    EXPECT_EQ(snow("snow"), (std::pair<std::string, int>{ "snow", 2 }));
    EXPECT_EQ(snow("blizzard"), (std::pair<std::string, int>{ "snow", 3 }));
    EXPECT_EQ(f.streams["rain"].count, 0) << "and it stopped raining";
}

TEST(ScriptWeather, SnowAtTheCameraFallsLowerThanRain) {
    Fixture f;
    ASSERT_TRUE(f.run("weather.set('snow', 0)"));
    f.tick(2);
    EXPECT_EQ(f.streams["snow"].position, f.camera + glm::vec3(0, 7.5f, 0));
}

TEST(ScriptWeather, TheLightingFollowsWhoeverElseSetsIt) {
    Fixture f;
    ASSERT_TRUE(f.run("weather.set('overcast', 0)")) << lastError(f.vm);
    f.tick(3);
    const float dimmed = f.lighting.lights[0].intensity;
    EXPECT_NEAR(dimmed, 2.5f * 0.45f, 0.02f);
    f.tick(20);
    EXPECT_NEAR(f.lighting.lights[0].intensity, dimmed, 1e-4f) << "applied over and over, it does not compound";
    // a mood or the clock sets a brighter sun: that is the new base
    f.lighting.lights[0].intensity = 5.0f;
    f.lighting.exposure = 1.4f;
    f.tick();
    EXPECT_NEAR(f.lighting.lights[0].intensity, 5.0f * 0.45f, 0.02f);
    EXPECT_NEAR(f.lighting.exposure, 1.4f * (0.5f + 0.5f * 0.8f), 0.01f);
    EXPECT_NEAR(f.lighting.ambientColor.g, 0.3f * 0.8f, 1e-4f) << "what the other setter did not touch is not dimmed twice";
    f.tick(10);
    EXPECT_NEAR(f.lighting.lights[0].intensity, 5.0f * 0.45f, 0.02f) << "and again it stays";
    // fog set by a mood adds up with the weather's
    f.lighting.fog.enabled = true;
    f.lighting.fog.density = 0.01f;
    f.tick();
    EXPECT_NEAR(f.lighting.fog.density, 0.01f + 0.02f * 0.05f, 1e-4f);
}

TEST(ScriptWeather, StoppingPutsTheLightingBack) {
    Fixture f;
    ASSERT_TRUE(f.run("weather.set('dark_storm', 0)"));
    f.tick(5);
    EXPECT_LT(f.lighting.lights[0].intensity, 1.0f);
    EXPECT_TRUE(f.lighting.fog.enabled);
    ASSERT_TRUE(f.run("weather.stop()")) << lastError(f.vm);
    EXPECT_FALSE(f.weather.active());
    EXPECT_NEAR(f.lighting.lights[0].intensity, 2.5f, 1e-5f);
    EXPECT_NEAR(f.lighting.exposure, 1.0f, 1e-5f);
    EXPECT_FALSE(f.lighting.fog.enabled);
    EXPECT_NEAR(f.lighting.ambientColor.g, 0.3f, 1e-5f);
    EXPECT_NEAR(f.lighting.grade.saturation, 1.0f, 1e-5f);
    EXPECT_EQ(f.streams["rain"].count, 0) << "the rain stopped";
    EXPECT_EQ(f.wind, glm::vec3(0.0f));
    f.tick(10);
    EXPECT_NEAR(f.lighting.lights[0].intensity, 2.5f, 1e-5f) << "and it stays off";
    // it can start again
    ASSERT_TRUE(f.run("weather.set('rain', 0)"));
    f.tick(3);
    EXPECT_LT(f.lighting.lights[0].intensity, 1.0f);
    // if someone else changed the lighting meanwhile, stopping does not undo their change
    f.lighting.lights[0].intensity = 4.0f;
    ASSERT_TRUE(f.run("weather.stop()"));
    EXPECT_NEAR(f.lighting.lights[0].intensity, 4.0f, 1e-5f);
}

TEST(ScriptWeather, TheSwitchesTurnTheEffectsOffOneByOne) {
    Fixture f;
    ASSERT_TRUE(f.run("weather.set('rain', 0) weather.lighting(false)"));
    f.tick(3);
    EXPECT_NEAR(f.lighting.lights[0].intensity, 2.5f, 1e-5f) << "no lighting";
    EXPECT_EQ(f.streams["rain"].count, 2) << "but the rain falls";
    ASSERT_TRUE(f.run("weather.particles(false)"));
    EXPECT_EQ(f.streams["rain"].count, 0) << "particles off: they stop";
    const int calls = f.streams["rain"].calls;
    f.tick(5);
    EXPECT_EQ(f.streams["rain"].calls, calls) << "and are left alone";
    ASSERT_TRUE(f.run("weather.lighting(true)"));
    f.tick(2);
    EXPECT_LT(f.lighting.lights[0].intensity, 1.0f);
}

TEST(ScriptWeather, HooksAnnounceChangesRainAndLightning) {
    Fixture f;
    ASSERT_TRUE(f.run(R"(
        log = {}
        for _, name in ipairs{ "WeatherChanging", "WeatherChanged", "RainStarted", "RainStopped", "Lightning", "Thunder" } do
            hook.Add(name, "t", function(e)
                local text = name
                if e.to then text = text .. ":" .. e.from .. ">" .. e.to end
                if e.weather then text = text .. ":" .. e.weather end
                if e.distance then text = text .. ":" .. (e.distance > 0 and "far" or "?") end
                log[#log + 1] = text
            end)
        end
        weather.set("storm", 10)
    )")) << lastError(f.vm);
    f.tick(200, 0.1f); // 20 s
    ASSERT_TRUE(f.run("all = table.concat(log, ' ')")) << lastError(f.vm);
    const std::string all = globalString(f.vm, "all");
    EXPECT_NE(all.find("WeatherChanging:clear>storm"), std::string::npos) << all;
    EXPECT_NE(all.find("RainStarted:storm"), std::string::npos) << all;
    EXPECT_NE(all.find("WeatherChanged:storm"), std::string::npos) << all;
    EXPECT_LT(all.find("RainStarted"), all.find("WeatherChanged"));
    f.tick(3000, 0.1f); // five minutes of storm
    ASSERT_TRUE(f.run("all2 = table.concat(log, ' ')"));
    const std::string more = globalString(f.vm, "all2");
    EXPECT_NE(more.find("Lightning:storm:far"), std::string::npos) << "a storm has lightning";
    EXPECT_NE(more.find("Thunder:storm:far"), std::string::npos) << "and thunder, later";
    ASSERT_TRUE(f.run("weather.set('clear', 5) log = {}"));
    f.tick(100, 0.1f);
    ASSERT_TRUE(f.run("all3 = table.concat(log, ' ')"));
    EXPECT_NE(globalString(f.vm, "all3").find("RainStopped"), std::string::npos);
}

TEST(ScriptWeather, TheLightningFlashLightsTheScene) {
    Fixture f;
    ASSERT_TRUE(f.run("weather.set('storm', 0) weather.lighting(true)"));
    float brightest = 0.0f, dimmest = 1e9f;
    for (int i = 0; i < 60000; ++i) { // ten minutes in 10 ms steps
        f.tick(1, 0.01f);
        brightest = std::max(brightest, f.lighting.lights[0].intensity);
        dimmest = std::min(dimmest, f.lighting.lights[0].intensity);
    }
    EXPECT_LT(dimmest, 2.5f * 0.2f) << "a storm is dark";
    EXPECT_GT(brightest, 2.0f) << "and a flash is very bright";
}

TEST(ScriptWeather, TheStateTableTellsWhatTheWorldIsDoing) {
    Fixture f;
    ASSERT_TRUE(f.run("weather.set('snow', 0) weather.time(15) weather.ground(0.3, 0.2)")) << lastError(f.vm);
    f.tick(10);
    ASSERT_TRUE(f.run(R"(
        s = weather.state()
        snowing, raining = s.snowFall, s.rainFall
        temp, wet, cover, cur, changing = s.temperature, s.wetness, s.snowCover, s.weather, s.changing
        wx, wy, wz = s.windVector.x, s.windVector.y, s.windVector.z
        vis, speed = s.visibility, s.windSpeed
    )")) << lastError(f.vm);
    EXPECT_NEAR(globalNumber(f.vm, "snowing"), 0.5, 1e-4);
    EXPECT_EQ(globalNumber(f.vm, "raining"), 0.0);
    EXPECT_NEAR(globalNumber(f.vm, "temp"), -2.0, 0.01) << "15:00: the type's temperature";
    EXPECT_GT(globalNumber(f.vm, "wet"), 0.0);
    EXPECT_GT(globalNumber(f.vm, "cover"), 0.2) << "the snow builds on what was there";
    EXPECT_EQ(globalString(f.vm, "cur"), "snow");
    EXPECT_FALSE(globalBool(f.vm, "changing"));
    EXPECT_EQ(globalNumber(f.vm, "wy"), 0.0);
    EXPECT_NEAR(std::sqrt(globalNumber(f.vm, "wx") * globalNumber(f.vm, "wx") + globalNumber(f.vm, "wz") * globalNumber(f.vm, "wz")), globalNumber(f.vm, "speed"), 1e-3);
    EXPECT_LT(globalNumber(f.vm, "vis"), 1500.0);
}

TEST(ScriptWeather, TheTimeOfDayComesFromTheClockUnlessSetByHand) {
    Fixture f;
    ASSERT_TRUE(f.run("weather.set('clear', 0)"));
    f.hour = 15.0f;
    f.tick(2);
    const float warm = f.weather.weather().state().temperature;
    f.hour = 3.0f;
    f.tick(2);
    EXPECT_LT(f.weather.weather().state().temperature, warm - 5.0f) << "the clock's hour is used";
    ASSERT_TRUE(f.run("weather.time(15)"));
    f.tick(2);
    EXPECT_NEAR(f.weather.weather().state().temperature, warm, 0.01f) << "set by hand: the clock is ignored";
    ASSERT_TRUE(f.run("weather.time(nil)"));
    f.tick(2);
    EXPECT_LT(f.weather.weather().state().temperature, warm - 5.0f) << "back to the clock";
}

TEST(ScriptWeather, RandomWeatherChangesBySelf) {
    Fixture f;
    ASSERT_TRUE(f.run("changes = 0 hook.Add('WeatherChanging', 't', function() changes = changes + 1 end) weather.random(20, 30, 5)")) << lastError(f.vm);
    EXPECT_TRUE(f.weather.active());
    f.tick(6000, 0.1f); // ten minutes
    ASSERT_TRUE(f.run("n = changes"));
    EXPECT_GT(globalNumber(f.vm, "n"), 8.0);
    ASSERT_TRUE(f.run("weather.random(false) changes = 0"));
    f.tick(3000, 0.1f);
    ASSERT_TRUE(f.run("n2 = changes"));
    EXPECT_EQ(globalNumber(f.vm, "n2"), 0.0);
}

TEST(ScriptWeather, TypesCanBeDefinedAndConfigured) {
    Fixture f;
    ASSERT_TRUE(f.run(R"(
        ok1 = weather.define{ name = "sandstorm", fog = 0.8, wind = 20, gust = 0.9, temperature = 38, sunlight = 0.4, saturation = 0.6 }
        ok2 = weather.config{ transitions = { clear = { sandstorm = 1 }, sandstorm = { clear = 1 } } }
        names = table.concat(weather.types(), ",")
        set = weather.set("sandstorm", 0)
    )")) << lastError(f.vm);
    EXPECT_TRUE(globalBool(f.vm, "ok1"));
    EXPECT_TRUE(globalBool(f.vm, "ok2"));
    EXPECT_NE(globalString(f.vm, "names").find("sandstorm"), std::string::npos);
    EXPECT_TRUE(globalBool(f.vm, "set"));
    f.tick(3);
    EXPECT_NEAR(f.weather.weather().state().wind, 20.0f, 1e-4f);
    EXPECT_LT(f.lighting.grade.saturation, 0.7f);
}

TEST(ScriptWeather, MistakesComeBackWithAReason) {
    Fixture f;
    ASSERT_TRUE(f.run(R"(
        a, whyA = weather.set("tornado")
        b, whyB = weather.define{ name = "x", rain = 3 }
        c, whyC = weather.define{ rain = 0.5 }
        d, whyD = weather.config{ types = 5 }
    )")) << lastError(f.vm);
    EXPECT_FALSE(globalBool(f.vm, "a"));
    EXPECT_NE(globalString(f.vm, "whyA").find("no weather called 'tornado'"), std::string::npos);
    EXPECT_FALSE(globalBool(f.vm, "b"));
    EXPECT_NE(globalString(f.vm, "whyB").find("rain is 0 to 1"), std::string::npos) << globalString(f.vm, "whyB");
    EXPECT_FALSE(globalBool(f.vm, "c"));
    EXPECT_NE(globalString(f.vm, "whyC").find("needs a name"), std::string::npos);
    EXPECT_FALSE(globalBool(f.vm, "d"));
    EXPECT_FALSE(f.run("weather.wind(0 / 0)"));
    EXPECT_FALSE(f.run("weather.time(0 / 0)"));
}

TEST(ScriptWeather, TheWeatherGoesWithTheScriptThatStartedIt) {
    Fixture f;
    ASSERT_TRUE(f.run("weather.set('dark_storm', 0)", "level")) << lastError(f.vm);
    f.tick(5);
    EXPECT_TRUE(f.weather.active());
    EXPECT_LT(f.lighting.lights[0].intensity, 1.0f);
    f.vm.unload("another script");
    EXPECT_TRUE(f.weather.active()) << "another script leaving does not stop it";
    f.vm.unload("level");
    EXPECT_FALSE(f.weather.active());
    EXPECT_NEAR(f.lighting.lights[0].intensity, 2.5f, 1e-5f) << "the lighting is back";
    EXPECT_EQ(f.streams["rain"].count, 0);
}

// ---- surfaces and clouds (ENG-F81 part 2: what the lit shader and the sky draw)

TEST(ScriptWeather, TheGroundAndCloudsReachTheLighting) {
    Fixture f;
    f.tick(3);
    EXPECT_EQ(f.lighting.weather.wetness, 0.0f) << "no weather, dry and clear";
    EXPECT_EQ(f.lighting.weather.clouds, 0.0f);
    ASSERT_TRUE(f.run("weather.set('overcast', 0) weather.ground(0.7, 0.4)")) << lastError(f.vm);
    f.tick(1);
    EXPECT_NEAR(f.lighting.weather.wetness, f.weather.weather().state().wetness, 1e-6f);
    EXPECT_NEAR(f.lighting.weather.snowCover, f.weather.weather().state().snowCover, 1e-6f);
    EXPECT_GT(f.lighting.weather.wetness, 0.6f);
    EXPECT_GT(f.lighting.weather.snowCover, 0.3f);
    EXPECT_NEAR(f.lighting.weather.clouds, f.weather.weather().state().clouds, 1e-6f);
    EXPECT_GT(f.lighting.weather.clouds, 0.8f) << "overcast";
    ASSERT_TRUE(f.run("weather.stop()"));
    EXPECT_EQ(f.lighting.weather.wetness, 0.0f) << "stopping clears them";
    EXPECT_EQ(f.lighting.weather.snowCover, 0.0f);
    EXPECT_EQ(f.lighting.weather.clouds, 0.0f);
}

TEST(ScriptWeather, TheCloudsDriftWithTheWind) {
    Fixture f;
    ASSERT_TRUE(f.run("weather.set('partly_cloudy', 0) weather.wind(90)")) << lastError(f.vm); // towards +x
    f.tick(1);
    const glm::vec2 start = f.lighting.weather.cloudOffset;
    f.tick(10, 0.1f); // a second
    const glm::vec2 moved = f.lighting.weather.cloudOffset - start;
    // A cloud at fixed noise coordinates sits at offset-less position minus the offset: the offset going -x moves it +x.
    const float ground = f.weather.weather().state().windSpeed;
    EXPECT_LT(moved.x, -1.5f * ground) << "faster than the ground wind, downwind";
    EXPECT_NEAR(moved.y, 0.0f, std::abs(moved.x) * 0.5f);
}

// ENG-F81: nothing is set in stone. The game scales what is drawn (weather.particles/surfaces/clouds),
// the player's settings scale it again, and 0 turns each off; the weather itself runs on.
TEST(ScriptWeather, GameAndPlayerScaleWhatIsDrawn) {
    Fixture f;
    khy::WeatherQuality quality;
    f.weather.setQuality(&quality);
    ASSERT_TRUE(f.run("weather.set('storm', 0)")) << lastError(f.vm);
    f.tick(600); // a minute of storm: the ground soaks
    EXPECT_EQ(f.streams["rain"].effect, "downpour");
    EXPECT_FLOAT_EQ(f.streams["rain"].density, 1.0f);
    const float wet = f.lighting.weather.wetness, clouds = f.lighting.weather.clouds;
    ASSERT_GT(wet, 0.3f);
    ASSERT_GT(clouds, 0.5f);
    // the game: half the rain, a quarter of the wetness, no clouds
    ASSERT_TRUE(f.run("weather.particles(0.5) weather.surfaces(0.25) weather.clouds(false) p = weather.particles()")) << lastError(f.vm);
    EXPECT_DOUBLE_EQ(globalNumber(f.vm, "p"), 0.5);
    f.tick();
    EXPECT_FLOAT_EQ(f.streams["rain"].density, 0.5f);
    EXPECT_NEAR(f.lighting.weather.wetness, f.weather.weather().state().wetness * 0.25f, 1e-5f);
    EXPECT_FLOAT_EQ(f.lighting.weather.clouds, 0.0f);
    // the player on top: half again, and the ground effects off
    quality.particles = 0.5f;
    quality.surfaces = 0.0f;
    f.tick();
    EXPECT_FLOAT_EQ(f.streams["rain"].density, 0.25f);
    EXPECT_FLOAT_EQ(f.lighting.weather.wetness, 0.0f);
    EXPECT_FLOAT_EQ(f.lighting.weather.snowCover, 0.0f);
    EXPECT_GT(f.weather.weather().state().wetness, 0.3f) << "the weather itself still soaks the ground (games can read it)";
    // rain and snow off: no emitters at all
    quality.particles = 0.0f;
    f.tick();
    EXPECT_EQ(f.streams["rain"].count, 0);
    EXPECT_EQ(f.streams["rain"].effect, "");
    quality = khy::WeatherQuality{};
    f.tick();
    EXPECT_EQ(f.streams["rain"].effect, "downpour") << "and back";
    EXPECT_FALSE(f.run("weather.surfaces(3)")) << "out of range is an error";
}

// A living sky: sky.* sets how alive the sky is drawn; the player's SkyQuality scales it again.
TEST(ScriptWeather, SkyLifeIsAGameNumberEachAndAPlayerSetting) {
    Fixture f;
    ASSERT_TRUE(f.run("t = sky.twinkle() sky.twinkle(0.5) sky.meteors(false) sky.cloudShadows(2) after = sky.twinkle()")) << lastError(f.vm);
    EXPECT_DOUBLE_EQ(globalNumber(f.vm, "t"), 1.0) << "on by default";
    EXPECT_DOUBLE_EQ(globalNumber(f.vm, "after"), 0.5);
    EXPECT_FLOAT_EQ(f.lighting.life.twinkle, 0.5f);
    EXPECT_FLOAT_EQ(f.lighting.life.meteors, 0.0f);
    EXPECT_FLOAT_EQ(f.lighting.life.cloudShadows, 2.0f);
    ASSERT_TRUE(f.run("sky.life{ milkyWay = 0.25, cloudLight = 1.5 } l = sky.life() mw = l.milkyWay cl = l.cloudLight tw = l.twinkle")) << lastError(f.vm);
    EXPECT_DOUBLE_EQ(globalNumber(f.vm, "mw"), 0.25);
    EXPECT_DOUBLE_EQ(globalNumber(f.vm, "cl"), 1.5);
    EXPECT_DOUBLE_EQ(globalNumber(f.vm, "tw"), 0.5) << "what the table leaves out stays";
    EXPECT_FALSE(f.run("sky.twinkle(3)")) << "out of range is an error";
    EXPECT_NE(lastError(f.vm).find("sky.twinkle: a number from 0 to 2"), std::string::npos) << lastError(f.vm);
    EXPECT_FALSE(f.run("sky.life{ twinkle = 0, meteors = -1 }")) << "a bad value in the table";
    EXPECT_NE(lastError(f.vm).find("sky.life: meteors is a number from 0 to 15"), std::string::npos) << lastError(f.vm);
    EXPECT_FALSE(f.run("weather.particles(5)"));
    EXPECT_NE(lastError(f.vm).find("weather.particles: a number from 0 to 2"), std::string::npos) << lastError(f.vm);
    EXPECT_FLOAT_EQ(f.lighting.life.twinkle, 0.5f) << "and then nothing in it is set";
    // The player: twinkle 0 also stops the meteors (a flash across the sky); cloud detail scales motion and light.
    khy::SkyLife game;
    game.cloudShadows = 2.0f;
    const khy::SkyLife d = khy::drawnSkyLife(game, khy::SkyQuality{ 0.0f, 0.5f, 0.25f });
    EXPECT_FLOAT_EQ(d.twinkle, 0.0f);
    EXPECT_FLOAT_EQ(d.meteors, 0.0f);
    EXPECT_FLOAT_EQ(d.starColors, 1.0f) << "colours are not flicker: they stay";
    EXPECT_FLOAT_EQ(d.milkyWay, 1.0f);
    EXPECT_FLOAT_EQ(d.cloudMotion, 0.5f);
    EXPECT_FLOAT_EQ(d.cloudLight, 0.5f);
    EXPECT_FLOAT_EQ(d.cloudShadows, 0.5f);
}

// The sunset glow under the clouds: on by default, a game number (0..2) and a player setting (0..1) that multiply.
TEST(ScriptWeather, SunsetGlowIsAGameNumberAndAPlayerSetting) {
    Fixture f;
    ASSERT_TRUE(f.run("g = sky.cloudGlow() sky.cloudGlow(1.5)")) << lastError(f.vm);
    EXPECT_DOUBLE_EQ(globalNumber(f.vm, "g"), 1.0) << "on by default";
    EXPECT_FLOAT_EQ(f.lighting.life.cloudGlow, 1.5f);
    EXPECT_FALSE(f.run("sky.cloudGlow(2.5)")) << "0..2";
    ASSERT_TRUE(f.run("sky.cloudGlow(false)")) << lastError(f.vm);
    EXPECT_FLOAT_EQ(f.lighting.life.cloudGlow, 0.0f);
    khy::SkyLife game;
    game.cloudGlow = 2.0f;
    khy::SkyQuality player;
    player.cloudGlow = 0.25f;
    EXPECT_FLOAT_EQ(khy::drawnSkyLife(game, player).cloudGlow, 0.5f);
    player.cloudGlow = 0.0f;
    EXPECT_FLOAT_EQ(khy::drawnSkyLife(game, player).cloudGlow, 0.0f) << "the player can turn it off";
}

// Two ways to draw clouds side by side: the flat layer (the default, cheap) and the
// volumetric one. The game picks; the player can step it down or back to flat.
TEST(ScriptWeather, AGameChoosesFlatOrVolumetricCloudsAndThePlayerCanStepDown) {
    Fixture f;
    ASSERT_TRUE(f.run("v = sky.cloudVolume()")) << lastError(f.vm);
    EXPECT_DOUBLE_EQ(globalNumber(f.vm, "v"), 0.0) << "flat unless the game asks";
    ASSERT_TRUE(f.run("sky.cloudVolume(true) on = sky.life().cloudVolume")) << lastError(f.vm);
    EXPECT_DOUBLE_EQ(globalNumber(f.vm, "on"), 1.0);
    EXPECT_FALSE(f.run("sky.cloudVolume(1.5)")) << "0..1";
    khy::SkyLife game = f.lighting.life;
    EXPECT_FLOAT_EQ(khy::drawnSkyLife(game, khy::SkyQuality{}).cloudVolume, 1.0f);
    khy::SkyQuality player;
    player.cloudVolume = 0.5f; // fewer steps
    EXPECT_FLOAT_EQ(khy::drawnSkyLife(game, player).cloudVolume, 0.5f);
    player.cloudVolume = 0.0f; // the flat layer instead
    EXPECT_FLOAT_EQ(khy::drawnSkyLife(game, player).cloudVolume, 0.0f);
    game.cloudVolume = 0.0f;
    EXPECT_FLOAT_EQ(khy::drawnSkyLife(game, khy::SkyQuality{}).cloudVolume, 0.0f) << "a flat-cloud game stays flat";
}

TEST(ScriptWeather, CloudsChangeShapeFasterInWindAndHoldStillWhenAsked) {
    Fixture f;
    khy::SkyQuality player;
    f.weather.setSkyQuality(&player);
    ASSERT_TRUE(f.run("weather.set('clear', 0)")) << lastError(f.vm);
    f.tick(100); // ten seconds
    const float calm = f.lighting.weather.cloudMorph;
    EXPECT_GT(calm, 0.0f) << "even on a calm day the clouds change";
    ASSERT_TRUE(f.run("weather.set('dark_storm', 0)")) << lastError(f.vm);
    f.tick(100);
    const float stormy = f.lighting.weather.cloudMorph - calm;
    EXPECT_GT(stormy, calm * 1.5f) << "a storm's wind rolls them on faster";
    EXPECT_GT(glm::length(f.lighting.weather.wind), 1.0f) << "the sky gets the wind (the clouds stretch along it)";
    player.cloudDetail = 0.0f;
    const float before = f.lighting.weather.cloudMorph;
    f.tick(100);
    EXPECT_FLOAT_EQ(f.lighting.weather.cloudMorph, before) << "the player's cloud detail 0: fixed shapes";
    player.cloudDetail = 1.0f;
    ASSERT_TRUE(f.run("sky.cloudMotion(0)"));
    f.tick(100);
    EXPECT_FLOAT_EQ(f.lighting.weather.cloudMorph, before) << "and the game's";
    ASSERT_TRUE(f.run("sky.cloudMotion(1)"));
    f.tick(10);
    EXPECT_GT(f.lighting.weather.cloudMorph, before);
}

// G398: biomes on a PC showed no clouds: the engine draws its clouds over the gradient sky only, and the moods' sky
// pictures are "Pure Sky" ones with none. sky.cloudsOverPicture(true) draws them over the picture too (sky kind 3).
TEST(ScriptWeather, AGameCanDrawTheCloudsOverTheMoodsSkyPicture) {
    Fixture f;
    ASSERT_TRUE(f.run("was = sky.cloudsOverPicture() sky.cloudsOverPicture(true) now = sky.cloudsOverPicture()")) << lastError(f.vm);
    EXPECT_DOUBLE_EQ(globalNumber(f.vm, "was"), 0.0) << "off by default: every other game's sky stays as it was";
    EXPECT_DOUBLE_EQ(globalNumber(f.vm, "now"), 1.0);
    EXPECT_FALSE(f.run("sky.cloudsOverPicture(2)")) << "0..1";
    ASSERT_TRUE(f.run("sky.life{ cloudsOverPicture = false }")) << lastError(f.vm);
    EXPECT_FLOAT_EQ(f.lighting.life.cloudsOverPicture, 0.0f);

    // What the shaders get: the gradient always has clouds; a picture only when asked, as kind 3.
    EXPECT_TRUE(engineCloudsDrawn(Sky::Kind::Gradient, 0.0f));
    EXPECT_FALSE(engineCloudsDrawn(Sky::Kind::Image, 0.0f));
    EXPECT_TRUE(engineCloudsDrawn(Sky::Kind::Image, 1.0f));
    EXPECT_FALSE(engineCloudsDrawn(Sky::Kind::None, 1.0f)) << "no sky drawn: no clouds";
    EXPECT_FLOAT_EQ(skyKindForShader(Sky::Kind::Gradient, 1.0f), 1.0f);
    EXPECT_FLOAT_EQ(skyKindForShader(Sky::Kind::Image, 0.0f), 2.0f);
    EXPECT_FLOAT_EQ(skyKindForShader(Sky::Kind::Image, 1.0f), 3.0f);
    EXPECT_FLOAT_EQ(skyKindForShader(Sky::Kind::None, 1.0f), 0.0f);

    // The player's sky settings don't take it away (it says where clouds go, not how many).
    SkyLife game;
    game.cloudsOverPicture = 1.0f;
    EXPECT_FLOAT_EQ(drawnSkyLife(game, SkyQuality{ 0.0f, 0.0f, 0.0f, 0.0f, 0.0f }).cloudsOverPicture, 1.0f);
}
