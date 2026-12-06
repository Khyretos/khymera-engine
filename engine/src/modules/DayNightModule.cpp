// DayNightModule (khy/modules/DayNightModule.h).
#include "khy/modules/DayNightModule.h"

#include "khy/Application.h"
#include "khy/Mood.h"

#include <algorithm>

namespace khy {

DayNightModule::DayNightModule() : m_options(Options()) {}

void DayNightModule::init(Application& app) {
    m_app = &app;
    m_clock.hour = std::clamp(m_options.hour, 0.0f, 24.0f);
    m_clock.dayLengthSeconds = std::clamp(m_options.dayLength, 1.0f, 864000.0f);
    m_clock.noonElevation = std::clamp(m_options.noon, 5.0f, 90.0f);
    m_clock.moonPhase = m_options.moon;
    m_clock.moonLight = std::clamp(m_options.moonLight, 0.0f, 3.0f);
    m_clock.moonSky = std::clamp(m_options.moonSky, 0.0f, 3.0f);
    m_clock.running = true;
    m_app->lighting().life = m_options.life;
    if (m_options.life.cloudVolume > 0.0f) m_app->prepareVolumetricClouds();
    m_mood = m_app->mood().name; // a new mood later stops the clock
    m_active = true;
    const DayNight::Look look = m_clock.look();
    DayNight::apply(look, m_app->lighting(), true);
    m_lastSky = look.sky;
}

void DayNightModule::update(const UpdateContext& ctx) {
    if (!m_active || !m_app) return;
    if (m_app->mood().name != m_mood) { // someone chose a mood: that look wins
        m_active = false;
        m_clock.running = false;
        return;
    }
    m_sinceSky += ctx.dt;
    m_clock.advance(ctx.dt);
    const DayNight::Look look = m_clock.look();
    const bool sky = m_sinceSky >= 0.5f && DayNight::skyChanged(look.sky, m_lastSky);
    DayNight::apply(look, m_app->lighting(), sky);
    if (sky) {
        m_lastSky = look.sky;
        m_sinceSky = 0.0f;
    }
}

} // namespace khy
