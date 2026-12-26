# khy/ai/Emotion.h

Emotions for animals (docs/AI.md "Emotions and the day"): six feelings that rise and fade over time, read from what the animal senses and needs right now. They are the "core affects" Jaak Panksepp found in every mammal brain (Affective Neuroscience, 1998): SEEKING (curious), FEAR, RAGE (anger), PANIC/GRIEF (lonely), PLAY, and the quiet content of a fed, safe, rested animal. LUST and CARE are left for later (young, mates).

- `enum class Emotion : uint8_t`: The six feelings: content, playful, curious, lonely, fear and anger.
- `const char* emotionName(Emotion e)`: "content", "playful", ...
- `struct Appraisal`: What the animal makes of its moment, each 0..1 (AiWorld fills it each perception tick).
- `struct EmotionState`: How strong each feeling is, 0 to 1.
- `float get(Emotion e) const`: How strong a feeling is.
- `float& at(Emotion e)`: A feeling's level, to change.
- `const char* label(float threshold = 0.3f) const`: The strongest feeling, or "calm" when none is above `threshold`.
- `std::array<float, kEmotions> emotionTargets(const Appraisal& a, const Temperament& t)`: Where each feeling heads now (0..1), from the appraisal and the animal's temperament.
- `void updateEmotions(EmotionState& state, const Appraisal& a, const Temperament& t, float dt)`: Moves every feeling towards its target over `dt` seconds (up fast or slow, down fast or slow, per feeling) and picks the dominant one.
