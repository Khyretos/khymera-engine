#include "khy/EditorLook.h"

#include "khy/ColorLut.h"
#include "khy/Mood.h"

#include <algorithm>
#include <cmath>
#include <utility>

namespace khy::editor {
namespace {

float encode(float c) { return c <= 0.0031308f ? c * 12.92f : 1.055f * std::pow(c, 1.0f / 2.4f) - 0.055f; }

// engine/shaders/lighting_ubo.glsl fogDepth: the fog's optical depth along a ray.
float fogDepth(const Fog& fog, const glm::vec3& from, const glm::vec3& dir, float distance) {
    if (!fog.enabled || fog.density <= 0.0f) return 0.0f;
    const float b = std::max(fog.heightFalloff, 1e-4f);
    const float h = std::max(from.y - fog.height, -40.0f / b); // keeps exp() finite deep under the fog height
    const float base = fog.density * std::exp(-h * b);
    if (distance < 0.0f) return dir.y > 1e-3f ? base / (b * dir.y) : 1e6f; // upward rays leave the fog
    const float k = distance * dir.y * b;
    return std::abs(k) < 1e-4f ? base * distance : base * (1.0f - std::exp(-k)) / (b * dir.y);
}

} // namespace

glm::vec3 displayColour(const glm::vec3& light, const PostParams& post, const ColorLut* lut) {
    const glm::vec3 shown = glm::clamp(toneMapCpu(light, post), glm::vec3(0.0f), glm::vec3(1.0f));
    glm::vec3 out(encode(shown.r), encode(shown.g), encode(shown.b));
    if (lut && lut->size >= 2) out = glm::clamp(lut->apply(out), glm::vec3(0.0f), glm::vec3(1.0f));
    return out;
}

glm::vec2 domeOffset(float azimuthDegrees, float elevationDegrees) {
    const float r = (90.0f - std::clamp(elevationDegrees, -90.0f, 90.0f)) / 90.0f;
    const float a = glm::radians(azimuthDegrees);
    return { r * std::sin(a), -r * std::cos(a) }; // east right, north up (screen y grows downwards)
}

void domeAngles(const glm::vec2& offset, float& azimuthDegrees, float& elevationDegrees) {
    const float r = std::min(glm::length(offset), 2.0f);
    elevationDegrees = 90.0f - r * 90.0f;
    float a = r > 1e-6f ? glm::degrees(std::atan2(offset.x, -offset.y)) : 0.0f;
    if (a < 0.0f) a += 360.0f;
    azimuthDegrees = a;
}

glm::vec3 domeDirection(const glm::vec2& offset) {
    float az = 0.0f, el = 0.0f;
    domeAngles(offset, az, el);
    return sunDirectionFrom(az, el);
}

std::vector<glm::vec3> skyDomeLight(const Sky& sky, const SkyImage* image, float imageScale, int rings, int segments) {
    rings = std::max(rings, 1);
    segments = std::max(segments, 3);
    std::vector<glm::vec3> out;
    out.reserve(size_t(rings) * size_t(segments));
    const float yaw = glm::radians(sky.yawDegrees);
    const float c = std::cos(yaw), s = -std::sin(yaw);
    for (int r = 0; r < rings; ++r) {
        const float elevation = 90.0f - (float(r) + 0.5f) * 90.0f / float(rings);
        for (int g = 0; g < segments; ++g) {
            const float azimuth = (float(g) + 0.5f) * 360.0f / float(segments);
            const glm::vec3 d = sunDirectionFrom(azimuth, elevation);
            glm::vec3 light;
            if (sky.kind == Sky::Kind::Image && image) {
                // engine/shaders/sky.frag imageSky: turn the lookup by -yaw so the picture turns by +yaw.
                const glm::vec3 turned(c * d.x + s * d.z, d.y, -s * d.x + c * d.z);
                light = image->sample(turned) * imageScale;
            } else {
                light = gradientSkyRadiance(sky, d);
            }
            out.push_back(light);
        }
    }
    return out;
}

float fogDensityAt(const Fog& fog, float y) {
    if (!fog.enabled || fog.density <= 0.0f) return 0.0f;
    const float b = std::max(fog.heightFalloff, 1e-4f);
    return fog.density * std::exp(-std::max(y - fog.height, -40.0f / b) * b);
}

float fogSoftCap(float amount, float cap) {
    if (cap >= 1.0f) return std::clamp(amount, 0.0f, 1.0f);
    const float k = std::min(0.2f, cap);
    if (k <= 0.0f) return 0.0f;
    const float h = std::max(k - std::abs(amount - cap), 0.0f) / k;
    return std::clamp(std::min(amount, cap) - h * h * h * k / 6.0f, 0.0f, cap);
}

float fogAmount(const Fog& fog, const glm::vec3& from, const glm::vec3& dir, float distance) {
    const float depth = fogDepth(fog, from, dir, distance);
    return fogSoftCap(1.0f - std::exp(-depth), std::clamp(fog.maxOpacity, 0.0f, 1.0f));
}

float fogSeeingDistance(const Fog& fog, float y, float share) {
    const float density = fogDensityAt(fog, y);
    if (density <= 0.0f || share >= std::clamp(fog.maxOpacity, 0.0f, 1.0f) || share >= 1.0f) return -1.0f;
    return -std::log(1.0f - std::max(share, 0.0f)) / density;
}

std::vector<DayHour> dayHours(const DayNight& clock, int count) {
    count = std::max(count, 1);
    std::vector<DayHour> out(static_cast<size_t>(count));
    for (int i = 0; i < count; ++i) {
        const float h = 24.0f * float(i) / float(count);
        const DayNight::Look look = clock.lookAt(h);
        DayHour& d = out[size_t(i)];
        d.hour = h;
        d.sunElevation = look.sunElevation;
        d.zenith = look.sky.zenith;
        d.horizon = look.sky.horizon;
        d.keyColour = look.keyColor;
        d.keyIntensity = look.keyIntensity;
        d.moonlit = look.moonlit;
        d.exposure = look.exposure;
    }
    return out;
}

ChannelHistory::ChannelHistory(float every, size_t most) : m_every(std::max(every, 1e-3f)), m_most(std::max<size_t>(most, 2)) {}

void ChannelHistory::setChannels(std::vector<std::string> names) {
    m_names = std::move(names);
    clear();
}

void ChannelHistory::clear() {
    m_samples.clear();
    m_last = -1.0f;
}

void ChannelHistory::add(float time, const std::vector<float>& values) {
    if (!std::isfinite(time) || values.size() != m_names.size()) return;
    if (m_last >= 0.0f && time < m_last) clear();
    if (m_last >= 0.0f && time - m_last < m_every) return;
    m_samples.push_back(values);
    while (m_samples.size() > m_most) m_samples.pop_front();
    m_last = time;
}

WeatherHistory::WeatherHistory(float every, size_t most) : m_every(std::max(every, 1e-3f)), m_most(std::max<size_t>(most, 2)) {}

float WeatherHistory::value(const WeatherState& s, Channel c) {
    switch (c) {
    case Clouds: return s.clouds;
    case Rain: return s.rainFall;
    case Snow: return s.snowFall;
    case Visibility: return s.visibility;
    case Wind: return s.windSpeed;
    case Temperature: return s.temperature;
    case Wetness: return s.wetness;
    case SnowCover: return s.snowCover;
    case Flash: return s.flash;
    case Sunlight: return s.sunlight;
    case Count: break;
    }
    return 0.0f;
}

void WeatherHistory::clear() {
    m_samples.clear();
    m_last = -1.0f;
    m_flash = 0.0f;
}

void WeatherHistory::add(float time, const WeatherState& s) {
    if (!std::isfinite(time)) return;
    if (m_last >= 0.0f && time < m_last) clear();
    m_flash = std::max(m_flash, s.flash);
    auto push = [&] {
        std::array<float, Count> v{};
        for (int c = 0; c < Count; ++c) v[size_t(c)] = value(s, Channel(c));
        v[Flash] = m_flash;
        m_samples.push_back(v);
        while (m_samples.size() > m_most) m_samples.pop_front();
    };
    if (m_last < 0.0f) {
        push();
        m_last = time;
        m_flash = 0.0f;
        return;
    }
    // One sample for each `every` gone by (a long frame leaves its time in the graph), but never more than it holds.
    const float steps = std::floor((time - m_last) / m_every);
    if (steps < 1.0f) return;
    const size_t n = std::min(size_t(steps), m_most);
    for (size_t i = 0; i < n; ++i) push();
    m_last += steps * m_every;
    m_flash = 0.0f;
}

} // namespace khy::editor
