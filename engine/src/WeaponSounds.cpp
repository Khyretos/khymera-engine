#include "khy/WeaponSounds.h"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <memory>
#include <utility>

namespace khy {

namespace {

float random01(uint32_t& s) {
    s ^= s << 13;
    s ^= s >> 17;
    s ^= s << 5;
    return static_cast<float>(s >> 8) * (1.0f / 16777216.0f);
}

SoundHandle finish(SoundBuffer& b) {
    float peak = 1e-6f;
    for (float s : b.samples) peak = std::max(peak, std::abs(s));
    for (float& s : b.samples) s *= 0.95f / peak;
    return std::make_shared<const SoundBuffer>(std::move(b));
}

size_t at(int i) { return static_cast<size_t>(i); }

} // namespace

SoundHandle synthShot(float body, float thump, float tail, uint32_t seed) {
    SoundBuffer b;
    const int rate = b.sampleRate;
    const int n = static_cast<int>(static_cast<float>(rate) * (0.15f + tail * 4.0f));
    b.samples.resize(at(n));
    float lp = 0.0f, lp2 = 0.0f;
    const float pi2 = 6.2831853f;
    for (int i = 0; i < n; ++i) {
        const float t = static_cast<float>(i) / static_cast<float>(rate);
        const float w = random01(seed) * 2.0f - 1.0f;
        lp += 0.18f * (w - lp);
        lp2 += 0.025f * (w - lp2);
        const float crack = w * std::exp(-t / 0.0035f);
        const float bodyPart = lp * 2.2f * std::exp(-t / body);
        const float boom = std::sin(pi2 * thump * t * (1.0f - t * 0.8f)) * std::exp(-t / 0.07f);
        const float echo = lp2 * 3.0f * std::exp(-t / tail) * std::min(1.0f, t / 0.03f);
        b.samples[at(i)] = crack * 0.9f + bodyPart + boom * 0.7f + echo * 0.35f;
    }
    return finish(b);
}

SoundHandle synthBoom(uint32_t seed) {
    SoundBuffer b;
    const int rate = b.sampleRate;
    const int n = rate * 3;
    b.samples.resize(at(n));
    float lp = 0.0f, lp2 = 0.0f;
    for (int i = 0; i < n; ++i) {
        const float t = static_cast<float>(i) / static_cast<float>(rate);
        const float w = random01(seed) * 2.0f - 1.0f;
        lp += 0.08f * (w - lp);
        lp2 += 0.006f * (w - lp2);
        const float crack = w * std::exp(-t / 0.012f);
        const float roar = lp * 2.0f * std::exp(-t / 0.25f);
        const float rumble = lp2 * 14.0f * std::exp(-t / 0.9f) * std::min(1.0f, t / 0.02f);
        const float thumpPart = std::sin(6.2831853f * 42.0f * t * (1.0f - t * 0.3f)) * std::exp(-t / 0.35f);
        b.samples[at(i)] = crack * 0.8f + roar + rumble + thumpPart * 0.9f;
    }
    return finish(b);
}

SoundHandle synthClicks(std::initializer_list<float> times, uint32_t seed) {
    SoundBuffer b;
    const int rate = b.sampleRate;
    float last = 0.0f;
    for (float t : times) last = std::max(last, t);
    const int n = static_cast<int>(static_cast<float>(rate) * (last + 0.06f));
    b.samples.assign(at(n), 0.0f);
    for (float when : times) {
        const int start = static_cast<int>(when * static_cast<float>(rate));
        for (int i = 0; start + i < n && i < rate / 20; ++i) {
            const float t = static_cast<float>(i) / static_cast<float>(rate);
            const float w = random01(seed) * 2.0f - 1.0f;
            b.samples[at(start + i)] += w * std::exp(-t / 0.0015f) + std::sin(6.2831853f * 2600.0f * t) * 0.5f * std::exp(-t / 0.006f);
        }
    }
    return finish(b);
}

SoundHandle synthHammerBlow(uint32_t seed) {
    SoundBuffer b;
    const int rate = b.sampleRate;
    const int n = rate / 12; // 83 ms: a breaker runs at 10-30 blows a second
    b.samples.resize(at(n));
    float lp = 0.0f, hp = 0.0f, prev = 0.0f;
    const float pi2 = 6.2831853f;
    for (int i = 0; i < n; ++i) {
        const float t = static_cast<float>(i) / static_cast<float>(rate);
        const float w = random01(seed) * 2.0f - 1.0f;
        lp += 0.12f * (w - lp);
        hp = 0.9f * (hp + w - prev); // the air: hiss, high-passed
        prev = w;
        // Steel on steel: two inharmonic partials ring for a few ms.
        const float ring = (std::sin(pi2 * 1730.0f * t) + 0.6f * std::sin(pi2 * 3190.0f * t)) * std::exp(-t / 0.006f);
        const float crunch = lp * 2.5f * std::exp(-t / 0.012f);
        const float knock = std::sin(pi2 * 95.0f * t) * std::exp(-t / 0.015f);
        const float air = hp * 0.25f * std::exp(-t / 0.03f) * std::min(1.0f, t / 0.01f);
        b.samples[at(i)] = ring * 0.5f + crunch + knock * 0.8f + air;
    }
    return finish(b);
}

SoundHandle synthBeep(float hz, float seconds) {
    SoundBuffer b;
    const int rate = b.sampleRate;
    const int n = std::max(1, static_cast<int>(static_cast<float>(rate) * seconds));
    b.samples.resize(at(n));
    for (int i = 0; i < n; ++i) {
        const float t = static_cast<float>(i) / static_cast<float>(rate);
        const float env = std::min({ 1.0f, t / 0.004f, (seconds - t) / 0.01f });
        // A square-ish tone (two odd harmonics): what a small piezo makes.
        const float x = 6.2831853f * hz * t;
        b.samples[at(i)] = (std::sin(x) + std::sin(3.0f * x) / 3.0f + std::sin(5.0f * x) / 5.0f) * std::max(env, 0.0f);
    }
    return finish(b);
}

} // namespace khy
