#pragma once

// Emotions for animals (docs/AI.md "Emotions and the day"): six feelings
// that rise and fade over time, read from what the animal senses and needs
// right now. They are the "core affects" Jaak Panksepp found in every mammal
// brain (Affective Neuroscience, 1998): SEEKING (curious), FEAR, RAGE
// (anger), PANIC/GRIEF (lonely), PLAY, and the quiet content of a fed,
// safe, rested animal. LUST and CARE are left for later (young, mates).
//
// Why feelings and not only the needs and fears the AI already has: a
// feeling outlasts what caused it. A deer that was chased stays jumpy for
// half a minute after the wolf is gone, a bear that was hurt stays angry,
// a wolf alone at dusk grows lonely until it howls. So the same animal in
// the same spot acts differently after what happened to it, and that is
// what reads as alive.
//
// Each feeling has a target from the appraisal (0..1) and moves to it at
// its own pace: fear and anger rise in a moment and fade slowly, loneliness
// creeps up and is gone as soon as the pack is back. Pure CPU, no clocks,
// deterministic (tests/test_ai.cpp "Emotions").

#include <array>
#include <cstddef>
#include <cstdint>

namespace kke::ai {

struct Temperament;

// The six feelings: content, playful, curious, lonely, fear and anger.
enum class Emotion : uint8_t { Content, Playful, Curious, Lonely, Fear, Anger, Count };
constexpr size_t kEmotions = static_cast<size_t>(Emotion::Count);
const char* emotionName(Emotion e); // "content", "playful", ...

// What the animal makes of its moment, each 0..1 (AiWorld fills it each perception tick).
struct Appraisal {
    float threat = 0.0f;  // the strongest thing it fears, how close and clear
    float hostile = 0.0f; // the strongest thing it would fight
    float unknown = 0.0f; // something new it is curious about
    float alone = 0.0f;   // drifted from its herd or pack (0 for loners)
    float friends = 0.0f; // its own kind close by
    float needs = 0.0f;   // its strongest need (hunger, thirst, tiredness)
    float awake = 1.0f;   // its time of day (Species::activity)
    float hurt = 0.0f;    // pain (AiWorld::hurt), fading
};

// How strong each feeling is, 0 to 1.
struct EmotionState {
    std::array<float, kEmotions> level{}; // 0..1 each
    Emotion dominant = Emotion::Content;
    // How strong a feeling is.
    float get(Emotion e) const { return level[static_cast<size_t>(e)]; }
    // A feeling's level, to change.
    float& at(Emotion e) { return level[static_cast<size_t>(e)]; }
    // The strongest feeling, or "calm" when none is above `threshold`.
    const char* label(float threshold = 0.3f) const;
};

// Where each feeling heads now (0..1), from the appraisal and the animal's temperament.
std::array<float, kEmotions> emotionTargets(const Appraisal& a, const Temperament& t);
// Moves every feeling towards its target over `dt` seconds (up fast or slow,
// down fast or slow, per feeling) and picks the dominant one.
void updateEmotions(EmotionState& state, const Appraisal& a, const Temperament& t, float dt);

} // namespace kke::ai
