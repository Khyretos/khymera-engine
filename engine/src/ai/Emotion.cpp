// Credit: see khy/ai/Emotion.h.
#include "khy/ai/Emotion.h"

#include "khy/ai/AiWorld.h"

#include <algorithm>
#include <cmath>

namespace khy::ai {

namespace {

// How fast each feeling moves towards its target: per second, up and down
// (a share of the gap, so it eases in). Fear and anger flare and linger,
// loneliness creeps up and lifts at once, play comes and goes.
struct Pace {
    float up, down;
};
constexpr std::array<Pace, kEmotions> kPace{ {
    { 0.08f, 0.30f }, // content: slow to settle in, gone when something happens
    { 0.15f, 0.25f }, // playful
    { 1.20f, 0.15f }, // curious
    { 0.04f, 0.60f }, // lonely
    { 3.00f, 0.04f }, // fear: a moment to rise, about half a minute to fade
    { 2.00f, 0.07f }, // anger
} };

float clamp01(float v) { return std::clamp(v, 0.0f, 1.0f); }

} // namespace

const char* emotionName(Emotion e) {
    switch (e) {
    case Emotion::Content: return "content";
    case Emotion::Playful: return "playful";
    case Emotion::Curious: return "curious";
    case Emotion::Lonely: return "lonely";
    case Emotion::Fear: return "afraid";
    case Emotion::Anger: return "angry";
    case Emotion::Count: break;
    }
    return "calm";
}

const char* EmotionState::label(float threshold) const { return get(dominant) >= threshold ? emotionName(dominant) : "calm"; }

std::array<float, kEmotions> emotionTargets(const Appraisal& a, const Temperament& t) {
    std::array<float, kEmotions> out{};
    const float needs = clamp01(a.needs);
    const float threat = clamp01(a.threat);
    const float lonely = clamp01(a.alone) * t.sociability;
    // Fear: what it fears, less for the bold; pain frightens everyone.
    out[size_t(Emotion::Fear)] = clamp01(threat * (1.0f - t.boldness * 0.6f) + a.hurt * (1.0f - t.aggression));
    // Anger: what it would fight; cornered or hurt, the aggressive turn on it; hunger makes them short-tempered.
    const float hungry = std::max(0.0f, needs - 0.8f) * 3.0f;
    out[size_t(Emotion::Anger)] = clamp01(std::max({ clamp01(a.hostile), threat * t.aggression * 1.4f, a.hurt * t.aggression * 2.0f,
                                                     hungry * t.aggression * 0.5f }));
    out[size_t(Emotion::Lonely)] = lonely;
    out[size_t(Emotion::Curious)] = clamp01(a.unknown * t.curiosity * 1.6f);
    // Play: only when all is well, it's awake, and there's someone to play with.
    const float wellBeing = (1.0f - needs) * (1.0f - needs) * (1.0f - threat);
    out[size_t(Emotion::Playful)] =
        clamp01(wellBeing * clamp01(a.awake) * clamp01(a.friends) * (0.3f + 0.7f * t.sociability) * (0.5f + t.curiosity) * (1.0f - a.hurt));
    out[size_t(Emotion::Content)] = clamp01((1.0f - needs) * (1.0f - threat) * (1.0f - lonely) * (1.0f - a.hurt));
    return out;
}

void updateEmotions(EmotionState& state, const Appraisal& a, const Temperament& t, float dt) {
    if (!(dt > 0.0f)) return;
    const std::array<float, kEmotions> target = emotionTargets(a, t);
    size_t best = 0;
    for (size_t i = 0; i < kEmotions; ++i) {
        float& v = state.level[i];
        const float rate = target[i] > v ? kPace[i].up : kPace[i].down;
        v += (target[i] - v) * (1.0f - std::exp(-rate * dt));
        v = clamp01(v);
        if (v > state.level[best]) best = i;
    }
    state.dominant = static_cast<Emotion>(best);
}

} // namespace khy::ai
