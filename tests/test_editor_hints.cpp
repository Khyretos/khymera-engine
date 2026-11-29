// The editor's guided hints (khy/EditorHints.h).
#include "khy/EditorHints.h"

#include <gtest/gtest.h>

using namespace khy::editor;

TEST(EditorHints, ACharacterWithoutAColliderIsToldSo) {
    ModelFacts f;
    f.character = true;
    auto h = modelHints(f);
    ASSERT_EQ(h.size(), 1u);
    EXPECT_EQ(h[0].id, "collider");
    f.collider = true;
    EXPECT_TRUE(modelHints(f).empty());
    f.collider = false;
    f.canKeep = false; // nothing can be saved for it: no hint whose button would not last
    EXPECT_TRUE(modelHints(f).empty());
}

TEST(EditorHints, AWeaponNeedsAGripAndAForward) {
    EXPECT_TRUE(looksLikeWeapon("SM_Wep_Sword_01"));
    EXPECT_TRUE(looksLikeWeapon("pistol.glb"));
    EXPECT_FALSE(looksLikeWeapon("SM_Prop_Crate_01"));
    ModelFacts f;
    f.weapon = true;
    auto h = modelHints(f);
    ASSERT_EQ(h.size(), 2u);
    EXPECT_EQ(h[0].id, "grip");
    EXPECT_EQ(h[1].id, "forward");
    f.grip = f.forward = true;
    EXPECT_TRUE(modelHints(f).empty());
    ModelFacts crate;
    EXPECT_TRUE(modelHints(crate).empty());
}
