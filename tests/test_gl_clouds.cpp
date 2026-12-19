// G911: the GL tier's clouds. The lighting block the GL tier uploads carries the sky as drawn: its cloudLayer.w is
// the volumetric amount (SkyLife::cloudVolume), which sky.frag's cloudHeapsGl draws as cumulus heaps. The look is
// proved on the PC (GL next to Vulkan); this checks the number gets there.
#include "khy/Application.h" // khy::Lighting
#include "khy/LightingBlock.h"
#include "khy/Sky.h"

#include <gtest/gtest.h>

#include <glm/glm.hpp>

#include <cstring>
#include <vector>

namespace {

// The block's cloudLayer: the one vec4 holding the cloud offset and height set below.
bool cloudLayerOf(const std::vector<uint8_t>& block, glm::vec4& out) {
    for (size_t at = 0; at + sizeof(glm::vec4) <= block.size(); at += sizeof(glm::vec4)) {
        glm::vec4 v;
        std::memcpy(&v, block.data() + at, sizeof v);
        if (v.x == 123.25f && v.y == -456.5f && v.z == 1777.0f) {
            out = v;
            return true;
        }
    }
    return false;
}

} // namespace

TEST(GlClouds, TheBlockCarriesTheVolumetricAmount) {
    khy::Lighting lighting;
    lighting.weather.cloudOffset = glm::vec2(123.25f, -456.5f);
    lighting.weather.cloudHeight = 1777.0f;
    khy::SkyLife life;
    glm::vec4 layer(0.0f);
    ASSERT_TRUE(cloudLayerOf(khy::LightingBlock::compose(lighting, glm::vec3(0.0f), glm::mat4(1.0f), glm::mat4(1.0f), nullptr, 0, life), layer));
    EXPECT_FLOAT_EQ(layer.w, 0.0f) << "the flat layer by default";
    life.cloudVolume = 0.6f;
    ASSERT_TRUE(cloudLayerOf(khy::LightingBlock::compose(lighting, glm::vec3(0.0f), glm::mat4(1.0f), glm::mat4(1.0f), nullptr, 0, life), layer));
    EXPECT_FLOAT_EQ(layer.w, 0.6f);
    life.cloudVolume = 3.0f;
    ASSERT_TRUE(cloudLayerOf(khy::LightingBlock::compose(lighting, glm::vec3(0.0f), glm::mat4(1.0f), glm::mat4(1.0f), nullptr, 0, life), layer));
    EXPECT_FLOAT_EQ(layer.w, 1.0f) << "kept to 0..1";
}

// The player's "3D clouds" multiplies the game's (drawnSkyLife): 0 brings the flat layer back on every tier.
TEST(GlClouds, ThePlayersSettingCanTurnThemOff) {
    khy::SkyLife game;
    game.cloudVolume = 1.0f;
    khy::SkyQuality player;
    player.cloudVolume = 0.0f;
    EXPECT_FLOAT_EQ(khy::drawnSkyLife(game, player).cloudVolume, 0.0f);
    player.cloudVolume = 0.5f;
    EXPECT_GT(khy::drawnSkyLife(game, player).cloudVolume, 0.0f);
}
