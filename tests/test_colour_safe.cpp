// R6: colours told apart by brightness, not only hue (kke/ColourSafe.h).
#include "kke/ColourSafe.h"
#include "kke/ScriptTwoD.h"

#include <gtest/gtest.h>

using namespace kke;

TEST(ColourSafe, BlackOnWhiteIsTwentyOneAndTheSameColourIsOne) {
    EXPECT_NEAR(colour::contrast({ 0, 0, 0 }, { 1, 1, 1 }), 21.0f, 0.01f);
    EXPECT_NEAR(colour::contrast({ 0.3f, 0.4f, 0.5f }, { 0.3f, 0.4f, 0.5f }), 1.0f, 1e-5f);
}

TEST(ColourSafe, GreyIsGreyToEveryone) {
    for (colour::Vision v : { colour::Vision::Protanopia, colour::Vision::Deuteranopia, colour::Vision::Tritanopia }) {
        const glm::vec3 g = colour::simulate({ 0.5f, 0.5f, 0.5f }, v);
        EXPECT_NEAR(g.x, 0.5f, 0.02f);
        EXPECT_NEAR(g.y, 0.5f, 0.02f);
        EXPECT_NEAR(g.z, 0.5f, 0.02f);
    }
}

TEST(ColourSafe, RedAndGreenOfTheSameBrightnessCollapseForRedGreenColourBlindness) {
    const glm::vec3 red{ 0.8f, 0.2f, 0.2f }, green{ 0.2f, 0.52f, 0.2f };
    EXPECT_GT(colour::contrast(red, green, colour::Vision::Normal), 1.0f);
    EXPECT_LT(colour::worstContrast(red, green), 1.6f) << "a pair that only differs by hue is flagged";
}

TEST(ColourSafe, TheDungeonsDefaultFloorAndWallAreToldApartByEveryone) {
    const ScriptTwoD::ProjectDungeon d;
    EXPECT_GT(colour::worstContrast(d.floorColour, d.wallColour), 3.0f);
}
