// Bullets on rigid breakables (kke/BulletDamage.h) and the shared magazine
// (kke/Magazine.h): what every game's and demo's guns now use (Kees
// 2026-11-15: improvements for all demos, not one).
#include "kke/BulletDamage.h"
#include "kke/Magazine.h"
#include "kke/Projectiles.h"
#include "kke/RigidWorld.h"
#include "kke/ScriptBreakables.h"
#include "kke/net/ScriptSpawns.h"

#include <gtest/gtest.h>

namespace {

TEST(Magazine, FiresUntilEmptyThenReloadsByItself) {
    kke::Magazine mag(3, 1.0f);
    mag.fill(3);
    EXPECT_EQ(mag.fire(), kke::Magazine::Shot::Fired);
    EXPECT_EQ(mag.fire(), kke::Magazine::Shot::Fired);
    EXPECT_EQ(mag.fire(), kke::Magazine::Shot::Fired);
    EXPECT_EQ(mag.fire(), kke::Magazine::Shot::Empty);
    // Empty with rounds in the bag: the next update starts the reload.
    EXPECT_EQ(mag.update(0.1f, 10), 0);
    EXPECT_TRUE(mag.reloadStarted());
    EXPECT_TRUE(mag.reloading());
    EXPECT_EQ(mag.fire(), kke::Magazine::Shot::Reloading);
    EXPECT_EQ(mag.update(0.5f, 10), 0);
    EXPECT_FALSE(mag.reloadStarted());
    EXPECT_NEAR(mag.reloadProgress(), 0.5f, 1e-4f);
    // Done: three rounds taken from the bag.
    EXPECT_EQ(mag.update(0.6f, 10), 3);
    EXPECT_EQ(mag.loaded, 3);
    EXPECT_FALSE(mag.reloading());
}

TEST(Magazine, ReloadButtonTopsUpOnlyWhatTheBagHas) {
    kke::Magazine mag(30, 1.6f);
    mag.fill(10);
    EXPECT_TRUE(mag.startReload(5));
    EXPECT_FALSE(mag.startReload(5)); // already reloading
    EXPECT_EQ(mag.update(2.0f, 5), 5);
    EXPECT_EQ(mag.loaded, 15);
    // Full, or nothing in the bag: no reload.
    mag.fill(30);
    EXPECT_FALSE(mag.startReload(100));
    mag.fill(0);
    EXPECT_FALSE(mag.startReload(0));
    EXPECT_EQ(mag.update(0.1f, 0), 0);
    EXPECT_FALSE(mag.reloading()); // empty bag: it stays empty, no endless reloading
    EXPECT_EQ(mag.fire(), kke::Magazine::Shot::Empty);
}

TEST(Magazine, EndlessReserveForDemos) {
    kke::Magazine mag(10, 0.5f);
    mag.fill(0);
    mag.update(0.0f, kke::Magazine::kEndless);
    EXPECT_TRUE(mag.reloading());
    EXPECT_EQ(mag.update(1.0f, kke::Magazine::kEndless), 10);
}

TEST(PieceToughness, MaterialsAndUnbreakables) {
    EXPECT_GT(kke::pieceToughness("stone"), kke::pieceToughness("glass"));
    EXPECT_GT(kke::pieceToughness("ice"), 0.0f); // break-the-targets' ice blocks break
    EXPECT_EQ(kke::pieceToughness("iron"), 0.0f);
    EXPECT_EQ(kke::pieceToughness("steel"), 0.0f);
}

struct Range {
    kke::RigidWorld world;
    kke::ScriptBreakables breakables{ world };
    kke::PieceWear wear{ breakables };
    kke::RigidWorld::BodyId ground = kke::RigidWorld::kNoBody;
    Range() {
        kke::RigidWorld::BodyDesc g;
        g.shape = kke::RigidWorld::Shape::Box;
        g.motion = kke::RigidWorld::Motion::Static;
        g.halfExtents = glm::vec3(20.0f, 0.5f, 20.0f);
        g.position = glm::vec3(0.0f, -0.5f, 0.0f);
        ground = world.add(g);
    }
    uint32_t box(uint8_t look, const glm::vec3& size, const glm::vec3& at) {
        kke::script_net::RigidBoxSpawn d;
        d.look = look; // stone 0, glass 1, wood 2, ice 3, iron 4
        d.size = size;
        d.position = at;
        d.armSeconds = 0.0f;
        d.chunk = 0.2f;
        return breakables.make(d, "test");
    }
    void step(int n) {
        for (int i = 0; i < n; ++i) {
            world.step(1.0f / 60.0f);
            breakables.update(1.0f / 60.0f, world.takeContacts());
        }
    }
};

TEST(BulletDamage, RifleRoundsBreakAStoneTarget) {
    Range r;
    const uint32_t id = r.box(0, glm::vec3(0.55f), glm::vec3(0.0f, 0.3f, 0.0f));
    ASSERT_NE(id, 0u);
    r.step(5);
    EXPECT_EQ(r.wear.materialOf(id, 0), "stone"); // from the box's material
    const glm::vec3 from(-5.0f, 0.3f, 0.02f), dir(1.0f, 0.0f, 0.0f);
    size_t broke = 0, cut = 0;
    for (int shot = 0; shot < 20; ++shot) {
        const kke::RigidWorld::RayHit h = r.world.raycastWithDebris(from, dir, 20.0f);
        if (!h.hit || h.body == r.ground) break;
        const kke::BulletHit bh = kke::bulletIntoBreakable(r.breakables, r.wear, h.body, h.point, dir, h.normal, kke::Projectiles::rifle().mass, 850.0f);
        if (!bh.piece) continue;
        broke += bh.broke.size();
        cut += bh.jointsCut;
        r.step(2);
    }
    EXPECT_GT(broke + cut, 0u) << "20 rifle rounds into a stone block broke nothing";
}

TEST(BulletDamage, GlassTargetsAreGlassAndTheGroundIsNotAPiece) {
    Range r;
    const uint32_t id = r.box(1, glm::vec3(0.06f, 0.7f, 0.7f), glm::vec3(0.0f, 0.36f, 0.0f));
    ASSERT_NE(id, 0u);
    r.step(5);
    EXPECT_EQ(r.wear.materialOf(id, 0), "glass");
    const kke::BulletHit none = kke::bulletIntoBreakable(r.breakables, r.wear, r.ground, glm::vec3(3.0f, 0.0f, 3.0f), glm::vec3(0, -1, 0), glm::vec3(0, 1, 0),
                                                         kke::Projectiles::pistol().mass, 380.0f);
    EXPECT_FALSE(none.piece);
    const kke::RigidWorld::RayHit h = r.world.raycastWithDebris(glm::vec3(-3.0f, 0.4f, 0.05f), glm::vec3(1, 0, 0), 10.0f);
    ASSERT_TRUE(h.hit);
    const kke::BulletHit bh = kke::bulletIntoBreakable(r.breakables, r.wear, h.body, h.point, glm::vec3(1, 0, 0), h.normal, kke::Projectiles::pistol().mass, 380.0f);
    EXPECT_TRUE(bh.piece);
    EXPECT_EQ(bh.object, id);
    EXPECT_EQ(bh.material, "glass");
}

// Kees 2026-11-21 (218-2): a bullet went through the shop window and the glass stayed whole.
TEST(BulletDamage, OnePistolRoundBreaksTheGlassWhereItHits) {
    Range r;
    const uint32_t id = r.box(1, glm::vec3(0.01f, 0.7f, 0.7f), glm::vec3(0.0f, 0.36f, 0.0f));
    ASSERT_NE(id, 0u);
    r.step(5);
    const kke::RigidWorld::RayHit h = r.world.raycastWithDebris(glm::vec3(-3.0f, 0.4f, 0.05f), glm::vec3(1, 0, 0), 10.0f);
    ASSERT_TRUE(h.hit);
    const kke::BulletHit bh = kke::bulletIntoBreakable(r.breakables, r.wear, h.body, h.point, glm::vec3(1, 0, 0), h.normal, kke::Projectiles::pistol().mass, 380.0f);
    EXPECT_TRUE(bh.piece);
    EXPECT_EQ(bh.broke.size(), 1u) << "a pistol round through a pane left it whole";
}

} // namespace
