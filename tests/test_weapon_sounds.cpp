// khy/WeaponSounds.h: sounds made in code, the same for the same seed.
#include "khy/WeaponSounds.h"

#include <gtest/gtest.h>

#include <algorithm>
#include <cmath>

namespace {
float peak(const khy::SoundHandle& s) {
    float p = 0.0f;
    for (float v : s->samples) p = std::max(p, std::abs(v));
    return p;
}
} // namespace

TEST(WeaponSounds, EachIsNormalisedAndTheSameForTheSameSeed) {
    for (const khy::SoundHandle& s : { khy::synthShot(0.03f, 110.0f, 0.22f, 7u), khy::synthBoom(9u), khy::synthClicks({ 0.0f, 0.3f }, 3u),
                                       khy::synthHammerBlow(5u), khy::synthBeep(2000.0f, 0.08f) }) {
        ASSERT_TRUE(s);
        EXPECT_GT(s->samples.size(), 100u);
        EXPECT_NEAR(peak(s), 0.95f, 1e-3f);
    }
    EXPECT_EQ(khy::synthHammerBlow(5u)->samples, khy::synthHammerBlow(5u)->samples);
    EXPECT_NE(khy::synthHammerBlow(5u)->samples, khy::synthHammerBlow(6u)->samples);
    // A blow is short: a breaker runs at 10-30 blows a second.
    EXPECT_LT(khy::synthHammerBlow(1u)->seconds(), 0.1f);
    EXPECT_NEAR(khy::synthBeep(1000.0f, 0.25f)->seconds(), 0.25f, 0.01f);
}
