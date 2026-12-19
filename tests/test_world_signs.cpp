// Signs in the world (khy/WorldSigns.h, task 220): where they land on the screen and how they fade.
#include "khy/Application.h"
#include "khy/WorldSigns.h"
#include "khy/modules/GameShellModule.h"

#include <gtest/gtest.h>

using namespace khy;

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

// A game's top band (sign.clearTop, CB 7 Dec: "Red base" over the base badges): a sign fades out as it slides into it.
TEST(WorldSigns, ASignFadesOutInTheGamesTopBand) {
    khy::WorldSigns signs;
    EXPECT_FLOAT_EQ(signs.clearTop(), 0.0f);
    signs.setClearTop(0.9f);
    EXPECT_FLOAT_EQ(signs.clearTop(), 0.5f) << "at most half the screen";
    signs.setClearTop(-1.0f);
    EXPECT_FLOAT_EQ(signs.clearTop(), 0.0f);
    EXPECT_FLOAT_EQ(khy::WorldSigns::bandAlpha(300.0f, 40.0f, 0.0f), 1.0f) << "no band: always shown";
    EXPECT_FLOAT_EQ(khy::WorldSigns::bandAlpha(300.0f, 40.0f, 200.0f), 1.0f) << "wholly under the band";
    EXPECT_FLOAT_EQ(khy::WorldSigns::bandAlpha(220.0f, 40.0f, 200.0f), 0.5f) << "half way in";
    EXPECT_FLOAT_EQ(khy::WorldSigns::bandAlpha(190.0f, 40.0f, 200.0f), 0.0f) << "its bottom in the band: gone";
}

// A game's side bands (sign.clearSides, KD phone n109: the foreman's name tag over the tool slots down the left edge):
// a sign by an edge is pushed in past the band, whole; one too wide for the space between keeps only to the screen.
TEST(WorldSigns, ASignKeepsOutOfTheGamesSideBands) {
    khy::WorldSigns signs;
    EXPECT_FLOAT_EQ(signs.clearLeft(), 0.0f);
    signs.setClearSides(0.9f, -1.0f);
    EXPECT_FLOAT_EQ(signs.clearLeft(), 0.4f) << "at most 40% of the width";
    EXPECT_FLOAT_EQ(signs.clearRight(), 0.0f);
    using W = khy::WorldSigns;
    EXPECT_FLOAT_EQ(W::placeAcross(10.0f, 40.0f, 8.0f, 720.0f, 0.0f, 0.0f), 48.0f) << "no band: just on the screen";
    EXPECT_FLOAT_EQ(W::placeAcross(10.0f, 40.0f, 8.0f, 720.0f, 0.1f, 0.0f), 120.0f) << "past a 72-point left band";
    EXPECT_FLOAT_EQ(W::placeAcross(700.0f, 40.0f, 8.0f, 720.0f, 0.0f, 0.1f), 600.0f) << "past a right band";
    EXPECT_FLOAT_EQ(W::placeAcross(360.0f, 40.0f, 8.0f, 720.0f, 0.1f, 0.1f), 360.0f) << "in the middle: left alone";
    EXPECT_FLOAT_EQ(W::placeAcross(10.0f, 300.0f, 8.0f, 720.0f, 0.2f, 0.2f), 308.0f) << "too wide for the bands: on the screen";
    EXPECT_FLOAT_EQ(W::placeAcross(10.0f, 400.0f, 8.0f, 720.0f, 0.0f, 0.0f), 10.0f) << "wider than the screen: as it is";
    EXPECT_FLOAT_EQ(W::placeAcross(10.0f, 0.0f, 8.0f, 720.0f, 0.1f, 0.0f), 10.0f) << "not laid out yet";
}

// A menu covering the game (KD phone n111: the foreman's name tag stayed over the Pause menu): no sign is placed while
// it is up, and they come back when it closes.
TEST(WorldSigns, NoSignIsPlacedWhileAMenuCoversTheGame) {
    WorldSigns signs;
    Camera cam;
    cam.position = glm::vec3(0.0f, 1.5f, 0.0f);
    cam.target = glm::vec3(0.0f, 1.5f, -1.0f);
    const glm::vec2 view(720.0f, 1600.0f);
    signs.add({ glm::vec3(0.0f, 1.5f, -4.0f), "Foreman", "" });
    ASSERT_EQ(signs.layout(cam, view).size(), 1u);
    signs.setCovered(true);
    EXPECT_TRUE(signs.covered());
    EXPECT_TRUE(signs.layout(cam, view).empty()) << "the pause menu is up: the tag is not drawn over it";
    signs.setCovered(false);
    EXPECT_EQ(signs.layout(cam, view).size(), 1u) << "the menu closed: the tag is back";
    EXPECT_TRUE(GameShellModule::menuCoversGame(true, false));
    EXPECT_FALSE(GameShellModule::menuCoversGame(true, true)) << "the HUD layout editor shows the game: signs stay";
}

// A sign over the player fades by how much of it covers them (CB n109: "Build pad" over the player in the low view).
TEST(WorldSigns, ASignOverTheBodyFadesByHowMuchOfItCoversIt) {
    using khy::WorldSigns;
    const glm::vec2 bodyMin(400.0f, 200.0f), bodyMax(500.0f, 500.0f);
    EXPECT_FLOAT_EQ(WorldSigns::bodyAlpha({ 100.0f, 100.0f }, { 300.0f, 150.0f }, bodyMin, bodyMax), 1.0f);   // apart
    EXPECT_NEAR(WorldSigns::bodyAlpha({ 420.0f, 250.0f }, { 480.0f, 300.0f }, bodyMin, bodyMax), 0.15f, 1e-5f); // all over it
    EXPECT_NEAR(WorldSigns::bodyAlpha({ 350.0f, 250.0f }, { 450.0f, 300.0f }, bodyMin, bodyMax), 1.0f - 0.85f * 0.5f, 1e-5f); // half
    WorldSigns s;
    EXPECT_FALSE(s.hasClearBody());
    s.setClearBody(glm::vec3(1.0f, 0.0f, 2.0f), 1.8f, 0.35f);
    EXPECT_TRUE(s.hasClearBody());
    s.setClearBody(glm::vec3(0.0f), 0.0f, 0.0f);
    EXPECT_FALSE(s.hasClearBody());
}

// G904 (Windows list E on 49e3e11e1, the destruction range): the demo's big signs and its script's row of signs are two
// sets; drawn on pages of their own one set always lay over the other, so the far row covered the near big signs. Laid
// out together, every sign of every set is in one depth order: farthest first, the nearest last (drawn on top).
TEST(WorldSigns, SignsOfTwoSetsShareOneDepthOrder) {
    WorldSigns demo, script;
    Camera cam;
    cam.position = glm::vec3(0.0f, 1.5f, 0.0f);
    cam.target = glm::vec3(0.0f, 1.5f, -1.0f);
    const glm::vec2 view(1280.0f, 720.0f);
    const uint32_t nearBig = demo.add({ glm::vec3(0.0f, 2.5f, -4.0f), "Stone", "2500 kg/m3." });
    const uint32_t farRow = script.add({ glm::vec3(0.5f, 2.0f, -12.0f), "Glass", "Shatters into shards." });
    const uint32_t farther = demo.add({ glm::vec3(-0.5f, 2.0f, -15.0f), "Fracture modes", "" });
    for (const bool scriptFirst : { true, false }) {
        std::vector<std::pair<const WorldSigns*, const Camera*>> sets{ { &demo, &cam }, { &script, &cam } };
        if (scriptFirst) std::swap(sets[0], sets[1]);
        const std::vector<WorldSigns::Owned> all = WorldSigns::layoutTogether(sets, view);
        ASSERT_EQ(all.size(), 3u);
        EXPECT_EQ(all[0].owner, &demo);
        EXPECT_EQ(all[0].placed.id, farther);
        EXPECT_EQ(all[1].owner, &script) << "the script's row sits between the demo's two signs, whichever set is listed first";
        EXPECT_EQ(all[1].placed.id, farRow);
        EXPECT_EQ(all[2].owner, &demo);
        EXPECT_EQ(all[2].placed.id, nearBig) << "the nearest sign is drawn last, on top";
    }
    // At most kMaxShown of all the sets together: the nearest.
    for (int i = 0; i < WorldSigns::kMaxShown; ++i) script.add({ glm::vec3(0.0f, 1.5f, -5.0f - 0.2f * float(i)), "Row", "" });
    const std::vector<WorldSigns::Owned> capped = WorldSigns::layoutTogether({ { &demo, &cam }, { &script, &cam } }, view);
    ASSERT_EQ(capped.size(), size_t(WorldSigns::kMaxShown));
    EXPECT_EQ(capped.back().placed.id, nearBig);
    for (const WorldSigns::Owned& o : capped) EXPECT_FALSE(o.owner == &demo && o.placed.id == farther) << "the farthest sign is left out";
    // A set with no camera yet is left out.
    EXPECT_EQ(WorldSigns::layoutTogether({ { &demo, nullptr }, { &script, &cam } }, view).size(), size_t(WorldSigns::kMaxShown));
}
