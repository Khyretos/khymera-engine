#include "khy/Application.h"

#include <gtest/gtest.h>

#include "tonemap_glsl.h"

#include <string>

// The enum's values are what the tone-map pass reads (PostParams.tone.x),
// so they must match the branches in engine/shaders/tonemap.glsl.
TEST(ToneMapper, DefaultsToAgXAtUnitExposure) {
    const khy::Lighting lighting;
    EXPECT_EQ(lighting.toneMapper, khy::ToneMapper::AgX);
    EXPECT_FLOAT_EQ(lighting.exposure, 1.0f);
}

TEST(ToneMapper, ValuesMatchTheShader) {
    EXPECT_EQ(static_cast<int>(khy::ToneMapper::AgX), 0);
    EXPECT_EQ(static_cast<int>(khy::ToneMapper::ACES), 1);
    EXPECT_EQ(static_cast<int>(khy::ToneMapper::Reinhard), 2);

    const std::string src = kTonemapGlsl;
    EXPECT_NE(src.find("if (op == 1) return toneMapAces(c);"), std::string::npos);
    EXPECT_NE(src.find("if (op == 2) return c / (c + vec3(1.0));"), std::string::npos);
    EXPECT_NE(src.find("return toneMapAgX(c);"), std::string::npos);
}

TEST(ToneMapper, ParsesNamesAnyCase) {
    EXPECT_EQ(khy::parseToneMapper("agx"), khy::ToneMapper::AgX);
    EXPECT_EQ(khy::parseToneMapper("ACES"), khy::ToneMapper::ACES);
    EXPECT_EQ(khy::parseToneMapper("Reinhard"), khy::ToneMapper::Reinhard);
    EXPECT_EQ(khy::parseToneMapper("NONE"), khy::ToneMapper::None);
    EXPECT_FALSE(khy::parseToneMapper("filmic").has_value());
    EXPECT_FALSE(khy::parseToneMapper("").has_value());
}
