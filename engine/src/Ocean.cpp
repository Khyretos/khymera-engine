// Credit: see khy/Ocean.h.
#include "khy/Ocean.h"

#include <algorithm>
#include <cmath>

namespace khy {

namespace {
constexpr float kG = 9.81f;
constexpr float kTwoPi = 6.2831853f;

struct WaveTerms { float k, omega, q; };
WaveTerms terms(const GerstnerWave& w, size_t count, float speed) {
    float k = kTwoPi / std::max(0.01f, w.wavelength);
    float omega = std::sqrt(kG * k) * std::max(speed, 0.0f); // deep-water dispersion, times OceanWaves::speed
    // Q per wave so the summed steepness never loops the surface over itself.
    float q = w.amplitude > 0.0f ? w.steepness / (k * w.amplitude * static_cast<float>(count)) : 0.0f;
    return { k, omega, q };
}
} // namespace

OceanWaves::OceanWaves() { setWind(6.0f, 0.3f); }

void OceanWaves::setWind(float wind, float dir, float choppiness) {
    m_waves.clear();
    // Dominant wavelength grows with the square of wind speed (fully
    // developed sea); amplitude ~ wavelength / 30, then a spread of
    // shorter, smaller waves around it.
    const float lambda0 = std::max(2.0f, 0.5f * wind * wind);
    const float spread[kMaxWaves] = { 0.0f, 0.55f, -0.45f, 0.9f };
    const float lengthScale[kMaxWaves] = { 1.0f, 0.61f, 0.37f, 0.19f };
    for (int i = 0; i < kMaxWaves; ++i) {
        GerstnerWave w;
        float a = dir + spread[i] * 0.7f;
        w.direction = glm::vec2(std::cos(a), std::sin(a));
        w.wavelength = lambda0 * lengthScale[i];
        w.amplitude = w.wavelength / 30.0f * (i == 0 ? 1.0f : 0.8f);
        w.steepness = choppiness;
        w.phase = static_cast<float>(i) * 1.7f;
        m_waves.push_back(w);
    }
}

glm::vec3 OceanWaves::displacement(const glm::vec2& xz, float t) const {
    glm::vec3 d(0.0f, seaLevel, 0.0f);
    for (const GerstnerWave& w : m_waves) {
        WaveTerms tw = terms(w, m_waves.size(), speed);
        float theta = tw.k * glm::dot(w.direction, xz) - tw.omega * t + w.phase;
        float c = std::cos(theta), s = std::sin(theta);
        d.x += tw.q * w.amplitude * w.direction.x * c;
        d.z += tw.q * w.amplitude * w.direction.y * c;
        d.y += w.amplitude * s;
    }
    return d;
}

float OceanWaves::height(const glm::vec2& xz, float t) const {
    // Find the undisturbed point p whose displaced position lands on xz.
    glm::vec2 p = xz;
    for (int i = 0; i < 4; ++i) {
        glm::vec3 d = displacement(p, t);
        p -= (glm::vec2(p.x + d.x, p.y + d.z) - xz);
    }
    return displacement(p, t).y;
}

float OceanWaves::heightAndSlope(const glm::vec2& xz, float t, glm::vec2& slope) const {
    glm::vec2 p = xz;
    for (int i = 0; i < 4; ++i) {
        glm::vec3 d = displacement(p, t);
        p -= (glm::vec2(p.x + d.x, p.y + d.z) - xz);
    }
    // At the undisturbed point p: the surface is P(p) = (p.x + dx, y, p.z + dz). The world slope is the
    // height's derivative over p, carried through the inverse of the sideways map's Jacobian J.
    float y = seaLevel, jxx = 1.0f, jxz = 0.0f, jzz = 1.0f, yx = 0.0f, yz = 0.0f;
    for (const GerstnerWave& w : m_waves) {
        WaveTerms tw = terms(w, m_waves.size(), speed);
        const float theta = tw.k * glm::dot(w.direction, p) - tw.omega * t + w.phase;
        const float c = std::cos(theta), s = std::sin(theta);
        const float qaks = tw.q * w.amplitude * tw.k * s;
        jxx -= qaks * w.direction.x * w.direction.x;
        jxz -= qaks * w.direction.x * w.direction.y;
        jzz -= qaks * w.direction.y * w.direction.y;
        yx += w.amplitude * tw.k * w.direction.x * c;
        yz += w.amplitude * tw.k * w.direction.y * c;
        y += w.amplitude * s;
    }
    // J is symmetric: J^-T grad = J^-1 grad.
    const float det = jxx * jzz - jxz * jxz;
    if (std::abs(det) > 1e-6f) slope = glm::vec2(jzz * yx - jxz * yz, jxx * yz - jxz * yx) / det;
    else slope = glm::vec2(yx, yz);
    return y;
}

glm::vec3 OceanWaves::normal(const glm::vec2& xz, float t) const {
    const float e = 0.1f;
    float hx = height(xz + glm::vec2(e, 0.0f), t) - height(xz - glm::vec2(e, 0.0f), t);
    float hz = height(xz + glm::vec2(0.0f, e), t) - height(xz - glm::vec2(0.0f, e), t);
    return glm::normalize(glm::vec3(-hx, 2.0f * e, -hz));
}

glm::vec3 OceanWaves::velocity(const glm::vec2& xz, float t) const {
    const float dt = 0.02f;
    glm::vec3 a = displacement(xz, t), b = displacement(xz, t + dt);
    return (b - a) / dt;
}

void OceanWaves::toGpu(std::vector<glm::vec4>& out) const {
    out.assign(7, glm::vec4(0.0f));
    for (int i = 0; i < kMaxWaves && i < static_cast<int>(m_waves.size()); ++i) {
        const GerstnerWave& w = m_waves[static_cast<size_t>(i)];
        WaveTerms tw = terms(w, m_waves.size(), speed);
        out[static_cast<size_t>(i)] = glm::vec4(w.direction, tw.k, w.amplitude);
        out[4][i] = tw.q;
        out[5][i] = tw.omega;
        out[6][i] = w.phase;
    }
}

} // namespace khy
