#include "khy/Application.h"
#include "khy/DayNight.h"
#include "khy/ScriptClock.h"
#include "khy/ScriptVM.h"

#include <gtest/gtest.h>

#include <cmath>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

using khy::DayNight;

TEST(DayNight, TheSunRisesEastCrossesSouthAndSetsWest) {
    DayNight d;
    const DayNight::Look dawn = d.lookAt(6.0f), noon = d.lookAt(12.0f), dusk = d.lookAt(18.0f), midnight = d.lookAt(0.0f);
    EXPECT_NEAR(dawn.sunElevation, 0.0f, 1e-3f);
    EXPECT_NEAR(dawn.sunAzimuth, 90.0f, 1e-3f); // east (+x)
    EXPECT_GT(dawn.towardsSun.x, 0.99f);
    EXPECT_NEAR(noon.sunElevation, d.noonElevation, 1e-3f);
    EXPECT_NEAR(noon.sunAzimuth, 180.0f, 1e-3f); // south (+z)
    EXPECT_GT(noon.towardsSun.z, 0.0f);
    EXPECT_NEAR(dusk.sunAzimuth, 270.0f, 1e-3f); // west
    EXPECT_LT(midnight.sunElevation, -30.0f);
    // Hours wrap.
    EXPECT_FLOAT_EQ(d.sunElevationAt(36.0f), d.sunElevationAt(12.0f));
    EXPECT_FLOAT_EQ(d.sunElevationAt(-1.0f), d.sunElevationAt(23.0f));
    // A short winter day: later up, earlier down, lower.
    DayNight winter;
    winter.sunrise = 8.5f;
    winter.sunset = 16.5f;
    winter.noonElevation = 15.0f;
    EXPECT_LT(winter.sunElevationAt(8.0f), 0.0f);
    EXPECT_NEAR(winter.sunElevationAt(12.5f), 15.0f, 1e-3f);
}

TEST(DayNight, TheLightFollowsTheSunThroughDuskToMoonlight) {
    DayNight d;
    const DayNight::Look noon = d.lookAt(12.0f), golden = d.lookAt(17.3f), night = d.lookAt(1.0f);
    // Day: a bright white-ish sun from above, a blue sky.
    EXPECT_FALSE(noon.moonlit);
    EXPECT_GT(noon.keyIntensity, 2.5f);
    EXPECT_LT(noon.keyDirection.y, -0.8f);
    EXPECT_GT(noon.sky.zenith.b, noon.sky.zenith.r * 3.0f);
    // Golden hour: weaker, warm (more red than blue), a warm horizon.
    EXPECT_GT(golden.sunElevation, 0.0f);
    EXPECT_LT(golden.keyIntensity, noon.keyIntensity);
    EXPECT_GT(golden.keyColor.r, golden.keyColor.b * 1.4f);
    EXPECT_GT(golden.sky.horizon.r, golden.sky.horizon.b);
    // Night: blue moonlight from above, a dark sky, more exposure.
    EXPECT_TRUE(night.moonlit);
    EXPECT_GT(night.keyIntensity, 0.3f) << "a full moon lights the scene enough to read it (task 133b)";
    EXPECT_LT(night.keyIntensity, 0.8f) << "and stays far below any daylight";
    EXPECT_GT(night.keyColor.b, night.keyColor.r);
    EXPECT_LT(night.keyDirection.y, -0.4f);
    EXPECT_LT(night.sky.zenith.b, 0.1f) << "a dark sky, a deep moonlit blue";
    EXPECT_GT(night.exposure, 1.5f);
    // No jumps: through the whole day the key light changes smoothly.
    float prev = d.lookAt(0.0f).keyIntensity;
    for (int m = 1; m <= 24 * 60; ++m) {
        const float k = d.lookAt(float(m) / 60.0f).keyIntensity;
        EXPECT_LT(std::abs(k - prev), 0.05f) << "minute " << m;
        prev = k;
    }
}

TEST(DayNight, AdvanceReportsHoursDawnAndDuskInOrderAcrossMidnight) {
    DayNight d;
    d.dayLengthSeconds = 240.0f; // 10 s an hour
    EXPECT_TRUE(d.advance(10.0f).empty()); // not running
    d.running = true;
    d.hour = 5.5f;
    std::vector<DayNight::Crossed> c = d.advance(10.0f); // 5:30 -> 6:30
    ASSERT_EQ(c.size(), 2u);
    EXPECT_EQ(c[0].event, DayNight::Event::Hour);
    EXPECT_EQ(c[0].hour, 6);
    EXPECT_EQ(c[1].event, DayNight::Event::Dawn);
    EXPECT_NEAR(d.hour, 6.5f, 1e-4f);
    d.hour = 23.5f;
    c = d.advance(10.0f); // past midnight
    ASSERT_EQ(c.size(), 1u);
    EXPECT_EQ(c[0].hour, 0);
    EXPECT_NEAR(d.hour, 0.5f, 1e-4f);
    d.hour = 17.0f;
    c = d.advance(15.0f); // 17:00 -> 18:30
    ASSERT_EQ(c.size(), 2u);
    EXPECT_EQ(c[0].hour, 18);
    EXPECT_EQ(c[1].event, DayNight::Event::Dusk);
    // A huge step is a day at most.
    d.hour = 12.0f;
    EXPECT_EQ(d.advance(1e6f).size(), 26u);
    EXPECT_NEAR(d.hour, 12.0f, 1e-3f);
}

TEST(DayNight, ApplyLightsTheSceneAndSkiesChangeOnlyWhenWorthIt) {
    DayNight d;
    khy::Lighting lighting;
    lighting.lights[1].enabled = true; // a mood's fill
    DayNight::apply(d.lookAt(9.0f), lighting, false);
    EXPECT_TRUE(lighting.lights[0].enabled);
    EXPECT_FALSE(lighting.lights[1].enabled);
    EXPECT_EQ(lighting.sky.kind, khy::Sky::Kind::None); // the sky waits
    DayNight::apply(d.lookAt(9.0f), lighting, true);
    EXPECT_EQ(lighting.sky.kind, khy::Sky::Kind::Gradient);
    EXPECT_TRUE(lighting.sky.lightsScene);
    // A game minute at midday changes nothing worth a new sky; an hour at dusk does.
    EXPECT_FALSE(DayNight::skyChanged(d.lookAt(12.0f).sky, d.lookAt(12.0f + 1.0f / 60.0f).sky));
    EXPECT_TRUE(DayNight::skyChanged(d.lookAt(17.5f).sky, d.lookAt(18.5f).sky));
}

namespace {
std::string lastError(const khy::ScriptVM& vm) { return vm.errors().empty() ? std::string() : vm.errors().back().message; }
} // namespace

TEST(ScriptClock, LuaRunsTheClockAndHearsDawnDuskAndHours) {
    khy::ScriptVM vm;
    khy::ScriptClock sc(nullptr);
    sc.bind(vm);
    ASSERT_TRUE(vm.runString(R"(
        events = {}
        hook.Add("Hour", "t", function(e) events[#events + 1] = "h" .. e.hour end)
        hook.Add("Dawn", "t", function(e) events[#events + 1] = "dawn" end)
        hook.Add("Dusk", "t", function(e) events[#events + 1] = "dusk" end)
        assert(not clock.running())
        clock.start{ hour = 5.75, dayLength = 24 }      -- a day in 24 s: an hour a second
        assert(clock.running() and clock.time() == "05:45", clock.time())
        assert(not clock.isDay())
    )", "time.lua")) << lastError(vm);
    EXPECT_TRUE(sc.active());
    for (int i = 0; i < 10; ++i) sc.update(0.05f, vm); // half an hour
    ASSERT_TRUE(vm.runString(R"(
        assert(#events == 2 and events[1] == "h6" and events[2] == "dawn", table.concat(events, ","))
        assert(clock.isDay())
        local dir, elevation = clock.sun()
        assert(dir.x > 0.9 and elevation > 0 and elevation < 10)
        clock.pause()
        assert(not clock.running())
        clock.set(18.25)
        assert(clock.time() == "18:15")
        assert(clock.dayLength(600) == 600)
    )", "time.lua")) << lastError(vm);
    sc.update(1.0f, vm); // paused: no time passes
    EXPECT_NEAR(sc.clock().hour, 18.25f, 1e-4f);
    // Unloading the script that started it lets go of the lighting.
    sc.release("other.lua");
    EXPECT_TRUE(sc.active());
    sc.release("time.lua");
    EXPECT_FALSE(sc.active());
    EXPECT_FALSE(vm.runString("clock.set(0/0)", "time.lua"));
}

TEST(DayNight, StarsAndTheMoonComeOutAtNight) {
    khy::DayNight clock;
    const khy::DayNight::Look noon = clock.lookAt(12.0f), midnight = clock.lookAt(0.0f);
    EXPECT_EQ(noon.night.stars, 0.0f) << "no stars by day";
    EXPECT_EQ(noon.night.moonBrightness, 0.0f);
    EXPECT_FALSE(noon.night.keyIsMoon);
    EXPECT_GT(midnight.night.stars, 0.9f);
    EXPECT_GT(midnight.night.moonBrightness, 0.9f) << "a full moon at midnight";
    EXPECT_TRUE(midnight.night.keyIsMoon) << "and lights[0] is the moon then";
    EXPECT_GT(midnight.night.towardsMoon.y, 0.4f) << "at least 25 degrees up";
    EXPECT_NEAR(glm::length(midnight.night.towardsMoon), 1.0f, 1e-4f);
    // The stars turn with the hour.
    EXPECT_NE(clock.lookAt(22.0f).night.rotation, clock.lookAt(2.0f).night.rotation);
    // A new moon is dimmer than a full one.
    clock.moonPhase = 0.02f;
    EXPECT_LT(clock.lookAt(0.0f).night.moonBrightness, 0.4f);
    // apply() carries it into the lighting.
    khy::Lighting lighting;
    khy::DayNight::apply(midnight, lighting);
    EXPECT_EQ(lighting.night.stars, midnight.night.stars);
}

// Task 133b: the night works together. The moon's light and the moonlit sky follow the phase, the game's
// scales and the clouds; a clear night with a full moon is the brightest, a moonless or cloudy one darker.
TEST(DayNight, MoonlightFollowsThePhaseTheScalesAndTheClouds) {
    // Phase: full the most, a quarter about a third, a new moon a little starlight but never pitch black.
    EXPECT_FLOAT_EQ(DayNight::moonLightAt(0.5f), 1.0f);
    EXPECT_NEAR(DayNight::moonLightAt(0.25f), 0.39f, 0.02f);
    EXPECT_NEAR(DayNight::moonLightAt(0.75f), DayNight::moonLightAt(0.25f), 1e-5f) << "waxing and waning alike";
    EXPECT_GT(DayNight::moonLightAt(0.0f), 0.0f);
    EXPECT_LT(DayNight::moonLightAt(0.0f), 0.1f);
    EXPECT_NEAR(DayNight::moonLightAt(1.5f), 1.0f, 1e-5f) << "phases wrap round";
    float prev = DayNight::moonLightAt(0.0f);
    for (int i = 1; i <= 50; ++i) { // brighter all the way from new to full
        const float now = DayNight::moonLightAt(float(i) / 100.0f);
        EXPECT_GT(now, prev) << i;
        prev = now;
    }

    DayNight d;
    auto key = [&d] { return d.lookAt(0.0f).keyIntensity; };
    auto zenith = [&d] { return d.lookAt(0.0f).sky.zenith.b; };
    const float fullKey = key(), fullSky = zenith();
    d.moonPhase = 0.25f;
    EXPECT_NEAR(key(), fullKey * DayNight::moonLightAt(0.25f), 1e-5f) << "a half moon lights less";
    EXPECT_LT(zenith(), fullSky);
    d.moonPhase = 0.0f;
    const float newKey = key(), newSky = zenith();
    EXPECT_LT(newKey, fullKey * 0.1f);
    EXPECT_GT(fullSky, newSky * 2.0f) << "a full moon's sky is clearly bluer than a moonless one";
    d.moonPhase = 0.5f;

    // The game's scales: 0 takes it away, 2 doubles it.
    d.moonLight = 0.0f;
    EXPECT_EQ(key(), 0.0f);
    d.moonLight = 2.0f;
    EXPECT_NEAR(key(), fullKey * 2.0f, 1e-5f);
    d.moonLight = 1.0f;
    d.moonSky = 0.0f;
    const float bare = zenith(); // the night sky without the moon's glow
    EXPECT_LT(bare, newSky) << "even a new moon's starlight adds a little";
    EXPECT_NEAR(fullSky - bare, 0.072f, 1e-3f) << "a full moon's glow at midnight";
    d.moonSky = 1.0f;

    // Clouds in front of the moon dim the sky's glow (the weather dims lights[0] itself).
    d.cloudCover = 1.0f;
    EXPECT_LT(zenith(), fullSky);
    EXPECT_NEAR(zenith() - bare, (fullSky - bare) * 0.25f, 1e-4f) << "overcast: a quarter of the glow is left";
    EXPECT_FLOAT_EQ(key(), fullKey) << "the key light is the weather's to dim (WeatherType::sunlight), not twice";
    d.cloudCover = 0.0f;

    // By day none of it changes anything: the sun's light and sky are the same at any phase or scale.
    const DayNight::Look noon = d.lookAt(12.0f);
    d.moonPhase = 0.0f;
    d.moonLight = 3.0f;
    d.moonSky = 3.0f;
    EXPECT_EQ(d.lookAt(12.0f).keyIntensity, noon.keyIntensity);
    EXPECT_EQ(d.lookAt(12.0f).sky.zenith, noon.sky.zenith);
}

TEST(DayNight, NightSaturationGradesOnlyWhenAskedAndOnlyAtNight) {
    DayNight d;
    d.sunrise = 6.0f;
    d.sunset = 18.0f;
    EXPECT_FALSE(d.lookAt(0.0f).grades) << "the default (1) leaves the picture's saturation alone";
    d.nightSaturation = 0.4f;
    const DayNight::Look night = d.lookAt(0.0f), noon = d.lookAt(12.0f);
    EXPECT_TRUE(night.grades);
    EXPECT_NEAR(night.saturation, 0.4f, 1e-3f) << "deep night: the game's amount";
    EXPECT_FLOAT_EQ(noon.saturation, 1.0f) << "by day: full colour";
    khy::Lighting l;
    l.grade.saturation = 1.0f;
    DayNight::apply(night, l, false);
    EXPECT_NEAR(l.grade.saturation, 0.4f, 1e-3f);
    DayNight::apply(noon, l, false);
    EXPECT_FLOAT_EQ(l.grade.saturation, 1.0f);
}

TEST(ScriptClock, LuaSetsTheMoonlight) {
    khy::ScriptVM vm;
    khy::ScriptClock sc(nullptr);
    sc.bind(vm);
    ASSERT_TRUE(vm.runString(R"(
        assert(clock.moonLight() == 1 and clock.moonSky() == 1)
        assert(clock.moonLight(1.5) == 1.5)
        assert(clock.moonSky(0.25) == 0.25)
        assert(clock.moonLight(9) == 3, "clamped to 3")
        assert(clock.moonSky(-1) == 0, "and to 0")
    )", "moon.lua")) << lastError(vm);
    EXPECT_FLOAT_EQ(sc.clock().moonLight, 3.0f);
    EXPECT_FLOAT_EQ(sc.clock().moonSky, 0.0f);
}

// G539: clock.mode keeps the day, or the night, fixed: the clock stands still at midday / midnight and start, set and resume leave it.
TEST(ScriptClock, ModeKeepsAlwaysDayOrAlwaysNight) {
    khy::ScriptVM vm;
    khy::ScriptClock sc(nullptr);
    sc.bind(vm);
    ASSERT_TRUE(vm.runString(R"(
        assert(clock.mode() == "cycle")
        clock.start{ hour = 9, dayLength = 24 }
        assert(clock.running())
        assert(clock.mode("day") == "day")
        assert(clock.hour() == 12 and not clock.running() and clock.isDay())
        clock.start{ hour = 3 }      -- a game's own start does not move it
        clock.set(20)
        clock.resume()
        assert(clock.hour() == 12 and not clock.running(), "day stays midday")
        assert(clock.mode("night") == "night")
        assert(clock.hour() == 0 and not clock.isDay())
        clock.resume()
        assert(not clock.running() and clock.hour() == 0)
        assert(clock.mode("cycle") == "cycle" and clock.running(), "time passes again")
        clock.set(7)
        assert(clock.hour() == 7)
        local ok = pcall(clock.mode, "dusk")
        assert(not ok, "an unknown mode is an error")
    )", "mode.lua")) << lastError(vm);
    sc.update(1.0f, vm);
    EXPECT_GT(sc.clock().hour, 7.0f);
    EXPECT_EQ(sc.mode(), khy::ScriptClock::Mode::Cycle);
}

TEST(DayNight, ClockSyncRoundTripsAndClientsFollow) {
    khy::ScriptClock::Sync s;
    s.hour = 21.25f;
    s.dayLength = 600.0f;
    s.moon = 0.3f;
    s.running = true;
    s.active = true;
    khy::ScriptClock::Sync back;
    ASSERT_TRUE(khy::ScriptClock::decode(khy::ScriptClock::encode(s), back));
    EXPECT_FLOAT_EQ(back.hour, 21.25f);
    EXPECT_FLOAT_EQ(back.dayLength, 600.0f);
    EXPECT_FLOAT_EQ(back.moon, 0.3f);
    EXPECT_TRUE(back.running);
    EXPECT_TRUE(back.active);
    EXPECT_FALSE(khy::ScriptClock::decode({ 1, 2, 3 }, back)) << "wrong size";
    std::vector<uint8_t> bad = khy::ScriptClock::encode(s);
    const float nan = std::nanf("");
    std::memcpy(bad.data(), &nan, 4);
    EXPECT_FALSE(khy::ScriptClock::decode(bad, back)) << "not a number";

    khy::ScriptClock client(nullptr);
    client.applySync(s);
    EXPECT_TRUE(client.active());
    EXPECT_FLOAT_EQ(client.clock().hour, 21.25f) << "a join snaps to the host";
    client.clock().hour = 21.27f; // ran on by itself a little
    client.applySync(s);
    EXPECT_FLOAT_EQ(client.clock().hour, 21.27f) << "close enough: left alone, no stutter";
    s.hour = 3.0f;
    client.applySync(s);
    EXPECT_FLOAT_EQ(client.clock().hour, 3.0f) << "the host jumped: so does the client";
    s.active = false;
    client.applySync(s);
    EXPECT_FALSE(client.active());
}

// The look has no jumps: stepping the clock a frame at a time (KD: 900 s a day = 0.0267 h a second, so 1/60 s is 0.00044 h)
// no key light, exposure or sky colour may change by more than a hair, at any hour, with Kreative Destruction's warmth too
// (BUILD 7 Dec: the light jumped in one frame at the sunset hour).
TEST(DayNight, TheLookNeverJumpsBetweenFrames) {
    for (float warmth : { 1.0f, 0.45f }) {
        DayNight c;
        c.warmth = warmth;
        const float step = 0.00044f;
        DayNight::Look prev = c.lookAt(0.0f);
        float worstKey = 0, worstExp = 0, worstSky = 0, worstDir = 0, at = 0;
        for (int hStep = 0; step + float(hStep) * step < 24.0f; ++hStep) {
            const float h = step + float(hStep) * step;
            const DayNight::Look l = c.lookAt(h);
            const float key = std::fabs(l.keyIntensity - prev.keyIntensity);
            const float exp = std::fabs(l.exposure - prev.exposure);
            const float sky = std::max({std::fabs(l.sky.horizon.r - prev.sky.horizon.r), std::fabs(l.sky.zenith.b - prev.sky.zenith.b),
                                        std::fabs(l.sky.sunColor.g - prev.sky.sunColor.g)});
            // The key's direction turns from the sun's to the moon's where both give no light (nothing to see jump).
            const float dir = std::max(l.keyIntensity, prev.keyIntensity) < 0.002f ? 0.0f : std::fabs(glm::dot(l.keyDirection, prev.keyDirection) - 1.0f);
            if (key > worstKey) { worstKey = key; at = h; }
            worstExp = std::max(worstExp, exp);
            worstSky = std::max(worstSky, sky);
            worstDir = std::max(worstDir, dir);
            prev = l;
        }
        std::printf("warmth %.2f: worst key step %.5f at h=%.3f, exposure %.5f, sky %.5f, direction %.6f\n", double(warmth), double(worstKey), double(at), double(worstExp), double(worstSky), double(worstDir));
        EXPECT_LT(worstKey, 0.003f) << "warmth " << warmth << " at " << at;
        EXPECT_LT(worstExp, 0.003f) << "warmth " << warmth;
        EXPECT_LT(worstSky, 0.003f) << "warmth " << warmth;
        EXPECT_LT(worstDir, 1e-4f) << "warmth " << warmth;
    }
}
