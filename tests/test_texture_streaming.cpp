// Texture streaming's choices (ENG-F61, kke/TextureStreaming.h): what the shader's
// feedback asks for, the tail that always stays, and when levels come and go.
#include "kke/Ktx2.h"
#include "kke/TextureStreaming.h"

#include <gtest/gtest.h>

using namespace kke;
using namespace kke::texstream;

TEST(TextureStreaming, FeedbackAsksForTheResolutionUnderAPixel) {
    // One texel of a 1024 texture per pixel: UV moves 1/1024 a pixel.
    EXPECT_EQ(feedbackBit({ 1.0f / 1024.0f, 0.0f }, { 0.0f, 1.0f / 1024.0f }), 1024u);
    // Twice as far away: half the resolution is enough.
    EXPECT_EQ(feedbackBit({ 1.0f / 512.0f, 0.0f }, { 0.0f, 1.0f / 512.0f }), 512u);
    // The steeper direction decides (a floor seen at a grazing angle).
    EXPECT_EQ(feedbackBit({ 1.0f / 2048.0f, 0.0f }, { 0.0f, 1.0f / 256.0f }), 256u);
    // Very close or very far stay in range.
    EXPECT_EQ(feedbackBit({ 0.0f, 0.0f }, { 0.0f, 0.0f }), 32768u);
    EXPECT_EQ(feedbackBit({ 4.0f, 0.0f }, { 0.0f, 4.0f }), 2u);
}

TEST(TextureStreaming, TheLargestRequestWins) {
    EXPECT_EQ(requestedResolution(0), 0u);
    EXPECT_EQ(requestedResolution(256u | 64u | 2u), 256u);
    EXPECT_EQ(requestedResolution(32768u), 32768u);
}

TEST(TextureStreaming, TheTailFitsSixtyFourKilobytes) {
    // A 2048 BC7 texture: 4 MB at the top, 12 levels.
    const uint32_t tail = tailTop(ktx2::kBc7Srgb, 2048, 2048, 12);
    EXPECT_LE(residentBytes(ktx2::kBc7Srgb, 2048, 2048, 12, tail), kTailBytes);
    EXPECT_GT(residentBytes(ktx2::kBc7Srgb, 2048, 2048, 12, tail - 1), kTailBytes);
    EXPECT_EQ(tail, 4u); // 128x128: 16 KB + the smaller ones
    // Small textures are all tail: nothing to stream.
    EXPECT_EQ(tailTop(ktx2::kBc7Srgb, 128, 128, 8), 0u);
    // The whole texture is about 4/3 of its top level.
    EXPECT_EQ(residentBytes(ktx2::kBc7Srgb, 2048, 2048, 12, 0) / 1024, 5461u);
}

TEST(TextureStreaming, StreamingInJumpsStraightToTheWantedLevel) {
    // At the tail (128), the screen wants 1024: one decision goes to level 1 (1024).
    Decision d = decide(2048, 2048, 12, 4, 4, 1024, false, 7);
    EXPECT_EQ(d.top, 1u);
    EXPECT_EQ(d.unloadDelay, 0u); // being wanted resets the wait
    // Wanting more than the texture has gives it all.
    EXPECT_EQ(decide(2048, 2048, 12, 4, 4, 32768, false, 0).top, 0u);
    // Wanting what it already has changes nothing.
    EXPECT_EQ(decide(2048, 2048, 12, 1, 4, 1024, false, 0).top, 1u);
    // A wide texture: its smaller side reaches what was asked.
    EXPECT_EQ(decide(2048, 512, 12, 4, 4, 256, false, 0).top, 1u);
}

TEST(TextureStreaming, StreamingOutWaitsThenDrops) {
    uint32_t top = 0, delay = 0;
    // Nothing on screen: it keeps its levels for 255 decisions, then goes to the tail.
    for (int i = 0; i < 254; ++i) {
        const Decision d = decide(2048, 2048, 12, top, 4, 0, false, delay);
        top = d.top;
        delay = d.unloadDelay;
        ASSERT_EQ(top, 0u) << i;
    }
    Decision d = decide(2048, 2048, 12, top, 4, 0, false, delay);
    EXPECT_EQ(d.top, 4u);
    // Far away (wants 256): it drops to 256, not to the tail.
    EXPECT_EQ(decide(2048, 2048, 12, 0, 4, 256, false, 254).top, 3u);
    // Short of memory: 4 decisions are enough.
    d = decide(2048, 2048, 12, 0, 4, 0, true, 2);
    EXPECT_EQ(d.top, 0u);
    d = decide(2048, 2048, 12, 0, 4, 0, true, d.unloadDelay);
    EXPECT_EQ(d.top, 4u);
    // Never below the tail.
    EXPECT_EQ(decide(2048, 2048, 12, 4, 4, 0, true, 100).top, 4u);
}
