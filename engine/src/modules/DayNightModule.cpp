// DayNightModule (khy/modules/DayNightModule.h).
#include "khy/modules/DayNightModule.h"

#include "khy/Application.h"
#include "khy/GameManifest.h"
#include "khy/Log.h"
#include "khy/Mood.h"
#include "khy/RuntimeFolder.h"
#include "khy/Text.h"

#include <nlohmann/json.hpp>

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <filesystem>

namespace khy {

namespace {

struct Knob {
    const char* key;
    float DayNightModule::Options::*field;
    float least, most;
};
constexpr Knob kKnobs[] = {
    { "hour", &DayNightModule::Options::hour, 0.0f, 24.0f },
    { "dayLength", &DayNightModule::Options::dayLength, 1.0f, 864000.0f },
    { "noon", &DayNightModule::Options::noon, 5.0f, 90.0f },
    { "moon", &DayNightModule::Options::moon, 0.0f, 1.0f },
    { "moonLight", &DayNightModule::Options::moonLight, 0.0f, 3.0f },
    { "moonSky", &DayNightModule::Options::moonSky, 0.0f, 3.0f },
    { "clouds", &DayNightModule::Options::clouds, 0.0f, 1.0f },
    { "cloudShadows", &DayNightModule::Options::cloudShadows, 0.0f, 2.0f },
    { "cloudLight", &DayNightModule::Options::cloudLight, 0.0f, 2.0f },
    { "cloudGlow", &DayNightModule::Options::cloudGlow, 0.0f, 2.0f },
    { "cloudMotion", &DayNightModule::Options::cloudMotion, 0.0f, 2.0f },
    { "keepMood", &DayNightModule::Options::keepMood, 0.0f, 1.0f },
};

} // namespace

bool DayNightModule::parseOptions(const std::string& text, Options& out, std::string* error) {
    const nlohmann::json j = nlohmann::json::parse(text, nullptr, false);
    if (j.is_discarded() || !j.is_object()) {
        if (error) *error = "dayNight must be a JSON object";
        return false;
    }
    Options o = out;
    for (const Knob& k : kKnobs) {
        if (!j.contains(k.key)) continue;
        const nlohmann::json& v = j[k.key];
        const double x = v.is_boolean() ? (v.get<bool>() ? 1.0 : 0.0) : v.is_number() ? v.get<double>() : std::nan("");
        if (!std::isfinite(x) || x < double(k.least) || x > double(k.most)) {
            if (error) *error = std::string("dayNight.") + k.key + " must be a number from " + khy::floatText(double(k.least)) + " to " + khy::floatText(double(k.most));
            return false;
        }
        o.*(k.field) = float(x);
    }
    out = o;
    return true;
}

std::string DayNightModule::optionsJson(const Options& options) {
    nlohmann::ordered_json j = nlohmann::ordered_json::object();
    for (const Knob& k : kKnobs) j[k.key] = std::round(double(options.*(k.field)) * 1000.0) / 1000.0;
    return j.dump();
}

void DayNightModule::configure(const Options& o, DayNight& clock, SkyLife& life, bool keepHour) {
    if (!keepHour) clock.hour = std::clamp(o.hour, 0.0f, 24.0f);
    clock.dayLengthSeconds = std::clamp(o.dayLength, 1.0f, 864000.0f);
    clock.noonElevation = std::clamp(o.noon, 5.0f, 90.0f);
    clock.moonPhase = o.moon;
    clock.moonLight = std::clamp(o.moonLight, 0.0f, 3.0f);
    clock.moonSky = std::clamp(o.moonSky, 0.0f, 3.0f);
    clock.running = true;
    life.cloudVolume = o.clouds;
    life.cloudShadows = o.cloudShadows;
    life.cloudLight = o.cloudLight;
    life.cloudGlow = o.cloudGlow;
    life.cloudMotion = o.cloudMotion;
}

void DayNightModule::init(Application& app) {
    m_app = &app;
    if (!m_haveOptions && !m_game.empty()) {
        std::string folder;
        if (const char* project = std::getenv("KHY_PROJECT_DIR"); project && *project) folder = project;
        else if (const char* base = runtimeBasePath()) folder = (std::filesystem::path(base) / "marketplace" / m_game).string();
        const GameManifest manifest = currentProjectManifest(folder);
        if (manifest.dayNightJson.empty()) return; // no block: no cycle
        std::string why;
        if (!parseOptions(manifest.dayNightJson, m_options, &why)) {
            log::get("DayNight")->warn("game.json: {}", why);
            return;
        }
    } else if (!m_haveOptions) {
        return;
    }
    // KHY_OPTION_HOUR=<h>: a run starts at that hour (a proof or a test), whatever the block says.
    if (const char* hour = std::getenv("KHY_OPTION_HOUR"); hour && *hour) {
        char* end = nullptr;
        const float h = std::strtof(hour, &end);
        if (end != hour && std::isfinite(h)) m_options.hour = h;
    }
    start();
}

void DayNightModule::start() {
    configure(m_options, m_clock, m_app->lighting().life);
    if (m_options.clouds > 0.0f) m_app->prepareVolumetricClouds();
    m_mood = m_app->mood().name; // a new mood later stops the clock
    m_active = true;
    const DayNight::Look look = m_clock.look();
    DayNight::apply(look, m_app->lighting(), true);
    m_lastSky = look.sky;
}

void DayNightModule::setOptions(const Options& options) {
    const bool hourMoved = options.hour != m_options.hour;
    m_options = options;
    if (!m_app) return;
    if (!m_active) {
        start();
        return;
    }
    configure(m_options, m_clock, m_app->lighting().life, !hourMoved);
    if (m_options.clouds > 0.0f) m_app->prepareVolumetricClouds();
}

void DayNightModule::update(const UpdateContext& ctx) {
    if (!m_active || !m_app) return;
    if (m_app->mood().name != m_mood && m_options.keepMood > 0.0f) m_mood = m_app->mood().name; // the game's own moods change; the cycle goes on
    if (m_app->mood().name != m_mood) { // someone chose a mood: that look wins
        m_active = false;
        m_clock.running = false;
        khy::log::get("DayNight")->info("the cycle stopped: the game chose the mood '{}' (set \"keepMood\": 1 in the dayNight block to keep it going)", m_app->mood().name);
        return;
    }
    m_sinceSky += ctx.dt;
    m_clock.advance(ctx.dt);
    const DayNight::Look look = m_clock.look();
    // Against the sky that is on screen, not the last one this cycle wrote: a game's own mood (keepMood) overwrites the sky and
    // the cycle must put its look back (G247: climb_race, voxel_demo, racing stayed in daylight at KHY_OPTION_HOUR=21).
    const bool sky = m_sinceSky >= 0.5f && DayNight::skyChanged(look.sky, m_app->lighting().sky);
    DayNight::apply(look, m_app->lighting(), sky);
    if (sky) {
        m_lastSky = look.sky;
        m_sinceSky = 0.0f;
    }
}

} // namespace khy
