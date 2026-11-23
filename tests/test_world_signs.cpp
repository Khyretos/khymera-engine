// Signs in the world (kke/WorldSigns.h, task 220): where they land on the screen and how they fade.
#include "kke/Application.h"
#include "kke/WorldSigns.h"

#include <gtest/gtest.h>

using namespace kke;

TEST(WorldSigns, SignsLandWhereTheyHangAndFadeWithDistance) {
    WorldSigns signs;
    Camera cam;
    cam.position = glm::vec3(0.0f, 1.5f, 0.0f);
    cam.target = glm::vec3(0.0f, 1.5f, -1.0f);
    const glm::vec2 view(1600.0f, 900.0f);
    const uint32_t ahead = signs.add({ glm::vec3(0.0f, 1.5f, -4.0f), "Brick", "1900 kg/m3." });
    const uint32_t far = signs.add({ glm::vec3(0.0f, 1.5f, -15.0f), "Steel", "", 18.0f });
    const uint32_t behind = signs.add({ glm::vec3(0.0f, 1.5f, 4.0f), "Behind", "" });
    const uint32_t gone = signs.add({ glm::vec3(0.0f, 1.5f, -30.0f), "Too far", "", 18.0f });
    EXPECT_NE(ahead, 0u);
    EXPECT_EQ(signs.count(), 4u);

    const auto placed = signs.layout(cam, view);
    ASSERT_EQ(placed.size(), 2u) << "behind the camera and out of reach are left out";
    EXPECT_EQ(placed[0].id, far) << "the nearest draws last, on top";
    EXPECT_EQ(placed[1].id, ahead);
    EXPECT_NEAR(placed[1].anchor.x, 800.0f, 0.5f); // straight ahead: the middle of the screen
    EXPECT_NEAR(placed[1].anchor.y, 450.0f, 0.5f);
    EXPECT_FLOAT_EQ(placed[1].alpha, 1.0f);
    EXPECT_FLOAT_EQ(placed[1].scale, 1.0f);
    EXPECT_LT(placed[0].alpha, 1.0f) << "past 70% of its reach it fades";
    EXPECT_GT(placed[0].alpha, 0.0f);
    EXPECT_FLOAT_EQ(placed[0].scale, 0.6f);

    // A sign higher up lands higher on the screen (smaller y: window points go down).
    signs.move(ahead, glm::vec3(0.0f, 2.5f, -4.0f));
    for (const auto& p : signs.layout(cam, view))
        if (p.id == ahead) {
            EXPECT_LT(p.anchor.y, 450.0f);
        }

    EXPECT_TRUE(signs.setText(ahead, "Wood", "splinters"));
    EXPECT_EQ(signs.find(ahead)->title, "Wood");
    EXPECT_TRUE(signs.remove(behind));
    EXPECT_FALSE(signs.remove(behind));
    EXPECT_FALSE(signs.setText(999, "x", "y"));
    EXPECT_EQ(signs.find(gone)->title, "Too far");
    signs.clear();
    EXPECT_TRUE(signs.layout(cam, view).empty());
}
