// Breakables made of what they look like (Kees 2026-11-28: "the box is paper and should be hollow and bend like cardboard,
// those pipes are cement"): the shared materials cardboard, plastic and concrete, the hollow `shell`, and
// breakable.box taking any shared material id, or the one its model's asset name says (khy/PropMaterials.h).
#include "khy/BulletDamage.h"
#include "khy/Dents.h"
#include "khy/MaterialLibrary.h"
#include "khy/PropMaterials.h"
#include "khy/RigidWorld.h"
#include "khy/ScriptBreakables.h"
#include "khy/net/ScriptSpawns.h"
#include "khy/ShellTets.h"
#include "khy/VoxelTets.h"
#include "khy/RigidFracture.h"


#include <cstdio>
#include <gtest/gtest.h>

#include <algorithm>
#include <cmath>
#include <memory>

namespace {

// A closed box mesh, `size`, centred, as BreakableLook corners and as points + indices.
void boxMesh(const glm::vec3& size, std::vector<glm::vec3>& p, std::vector<uint32_t>& idx) {
    const glm::vec3 h = size * 0.5f;
    for (int i = 0; i < 8; ++i) p.push_back(glm::vec3(i & 1 ? h.x : -h.x, i & 2 ? h.y : -h.y, i & 4 ? h.z : -h.z));
    idx = { 0, 2, 1, 1, 2, 3, 4, 5, 6, 5, 7, 6, 0, 1, 4, 1, 5, 4, 2, 6, 3, 3, 6, 7, 0, 4, 2, 2, 4, 6, 1, 3, 5, 3, 7, 5 };
}

} // namespace

TEST(BreakableMaterials, CardboardAndPlasticAreHollowConcreteIsSolid) {
    const khy::MaterialLibrary& lib = khy::MaterialLibrary::shared();
    const khy::MaterialInfo* card = lib.find("cardboard");
    const khy::MaterialInfo* plastic = lib.find("plastic");
    const khy::MaterialInfo* concrete = lib.find("concrete");
    ASSERT_TRUE(card && plastic && concrete);
    EXPECT_GT(card->shell, 0.0f);
    EXPECT_GT(plastic->shell, 0.0f);
    EXPECT_EQ(concrete->shell, 0.0f);
    // Cardboard folds at a touch (a crease from a few joules), plastic only from a hard blow; both dent, concrete doesn't.
    EXPECT_LT(card->crease, 10.0f);
    EXPECT_GT(plastic->crease, card->crease);
    EXPECT_GT(card->dent, 0.0f);
    EXPECT_EQ(concrete->dent, 0.0f);
    EXPECT_LT(card->density, plastic->density);
    EXPECT_LT(plastic->density, concrete->density);
}

TEST(BreakableMaterials, KeepShellLeavesTheWallsAndEmptiesTheMiddle) {
    std::vector<glm::vec3> p;
    std::vector<uint32_t> idx;
    boxMesh(glm::vec3(0.6f), p, idx);
    khy::VoxelTetMesh solid = khy::voxelizeToTets(p, idx, 0.05f, 4000);
    ASSERT_FALSE(solid.mesh.tets.empty());
    khy::TetMeshData shell = solid.mesh;
    const size_t dropped = khy::keepShell(shell, p, idx, 0.05f);
    EXPECT_GT(dropped, 0u);
    EXPECT_LT(shell.tets.size(), solid.mesh.tets.size() * 2 / 3) << "a 0.6 m box with 5 cm walls is mostly air";
    // Nothing near the middle.
    for (const auto& t : shell.tets) {
        const glm::vec3 mid = (shell.vertices[t[0]] + shell.vertices[t[1]] + shell.vertices[t[2]] + shell.vertices[t[3]]) * 0.25f;
        EXPECT_GT(glm::length(mid), 0.15f);
    }
}

TEST(BreakableMaterials, BreakableBoxTakesAnySharedMaterialAndItsPiecesCarryIt) {
    khy::RigidWorld world;
    khy::ScriptBreakables breakables{ world };
    khy::PieceWear wear{ breakables };
    khy::RigidWorld::BodyDesc g;
    g.shape = khy::RigidWorld::Shape::Box;
    g.motion = khy::RigidWorld::Motion::Static;
    g.halfExtents = glm::vec3(20.0f, 0.5f, 20.0f);
    g.position = glm::vec3(0.0f, -0.5f, 0.0f);
    world.add(g);
    auto look = std::make_shared<khy::BreakableLook>();
    std::vector<glm::vec3> p;
    std::vector<uint32_t> idx;
    boxMesh(glm::vec3(0.6f), p, idx);
    for (uint32_t i : idx) {
        khy::Vertex v{};
        v.position = p[i];
        look->corners.push_back(v);
    }
    look->size = glm::vec3(0.6f);
    khy::script_net::RigidBoxSpawn d;
    d.size = glm::vec3(0.6f);
    d.position = glm::vec3(0.0f, 0.31f, 0.0f);
    d.armSeconds = 0.0f;
    d.chunk = 0.15f;
    const uint32_t card = breakables.make(d, "test", false, look, "cardboard");
    d.position.x = 2.0f;
    const uint32_t block = breakables.make(d, "test", false, look, "concrete");
    ASSERT_NE(card, 0u);
    ASSERT_NE(block, 0u);
    for (int i = 0; i < 5; ++i) {
        world.step(1.0f / 60.0f);
        breakables.update(1.0f / 60.0f, world.takeContacts());
    }
    EXPECT_EQ(wear.materialOf(card, 0), "cardboard");
    EXPECT_EQ(wear.materialOf(block, 0), "concrete");
    // The pieces themselves say it too (KD's pick-up prompt reads the fracture's materials): wood was "stone".
    for (const auto& [id, made] : { std::pair{ card, "cardboard" }, std::pair{ block, "concrete" } }) {
        const khy::RigidFracture* f = breakables.rigid().fracture(id);
        ASSERT_TRUE(f && !f->materials.empty());
        EXPECT_EQ(f->materials[0].name, made);
    }
    d.position.x = 4.0f;
    const uint32_t plank = breakables.make(d, "test", false, nullptr, "wood");
    ASSERT_NE(plank, 0u);
    EXPECT_EQ(breakables.rigid().fracture(plank)->materials[0].name, "wood");
    // No material given: the model's asset name says (a Synty cardboard box is cardboard).
    auto named = std::make_shared<khy::BreakableLook>(*look);
    named->asset = "POLYGON_Construction/SM_Prop_CardboardBox_01";
    d.position.x = -2.0f;
    const uint32_t guessed = breakables.make(d, "test", false, named);
    ASSERT_NE(guessed, 0u);
    world.step(1.0f / 60.0f);
    breakables.update(1.0f / 60.0f, world.takeContacts());
    EXPECT_EQ(wear.materialOf(guessed, 0), "cardboard");
}

TEST(BreakableMaterials, ACardboardBoxCavesInWhereItIsHitAndStaysWholeAConcreteOneDoesNot) {
    khy::RigidWorld world;
    khy::ScriptBreakables breakables{ world };
    auto look = std::make_shared<khy::BreakableLook>();
    std::vector<glm::vec3> p;
    std::vector<uint32_t> idx;
    // A box with its faces cut fine, so a dent has corners to move (a game's model has its own).
    const khy::Dents fine = khy::Dents::box(glm::vec3(0.6f), 12);
    for (uint32_t i : fine.indices()) {
        khy::Vertex v{};
        v.position = fine.positions()[i];
        v.normal = fine.normals()[i];
        look->corners.push_back(v);
    }
    look->size = glm::vec3(0.6f);
    khy::script_net::RigidBoxSpawn d;
    d.size = glm::vec3(0.6f);
    d.position = glm::vec3(0.0f, 0.31f, 0.0f);
    d.armSeconds = 0.0f;
    d.chunk = 0.15f;
    const uint32_t card = breakables.make(d, "test", false, look, "cardboard");
    d.position.x = 2.0f;
    const uint32_t block = breakables.make(d, "test", false, look, "concrete");
    // A 2 kg ball at 6 m/s on the side: 36 J, past cardboard's crease (0.4 J): a dent and a fold (a third of the box deep at most).
    EXPECT_TRUE(breakables.dentBreakable(card, glm::vec3(0.0f, 0.31f, 0.3f), glm::vec3(0.0f, 0.0f, -6.0f), 2.0f, 0.1f));
    EXPECT_FALSE(breakables.dentBreakable(block, glm::vec3(2.0f, 0.31f, 0.3f), glm::vec3(0.0f, 0.0f, -6.0f), 2.0f, 0.1f))
        << "concrete doesn't dent";
    EXPECT_EQ(breakables.rigid().bodyCount(card), 1u) << "caved in, still one box";
    std::vector<khy::ScriptBreakables::BucketChange> changed;
    breakables.meshBuckets(changed);
    // The front face's middle, as drawn: pushed in from z = 0.3.
    float front = -1.0f;
    for (const auto& c : changed)
        if (c.verts && (c.key >> 32) == card)
            for (const khy::Vertex& v : *c.verts)
                if (std::abs(v.position.x) < 0.06f && std::abs(v.position.y - 0.31f) < 0.06f && v.position.z > 0.0f) front = std::max(front, v.position.z);
    EXPECT_GT(front, 0.0f);
    EXPECT_LT(front, 0.29f) << "the drawn side is pushed in";
}

TEST(BreakableMaterials, ShellTetsCutAWallIntoFlatPiecesThatHoldTogether) {
    const khy::Dents box = khy::Dents::box(glm::vec3(0.6f), 2); // a low-poly box, as a game's cardboard box is
    std::vector<glm::vec3> p;
    std::vector<uint32_t> idx;
    for (uint32_t i : box.indices()) {
        idx.push_back(uint32_t(p.size()));
        p.push_back(box.positions()[i]);
    }
    const khy::ShellCut cut = khy::shellTets(p, idx, 0.012f, 0.15f, 64, 1);
    ASSERT_FALSE(cut.mesh.tets.empty());
    EXPECT_GE(cut.pieces, 10u);
    EXPECT_LE(cut.pieces, 64u);
    // Every tet lies in the wall: within the thickness of the surface, nothing in the middle.
    for (const auto& t : cut.mesh.tets) {
        const glm::vec3 mid = (cut.mesh.vertices[t[0]] + cut.mesh.vertices[t[1]] + cut.mesh.vertices[t[2]] + cut.mesh.vertices[t[3]]) * 0.25f;
        const glm::vec3 a = glm::abs(mid);
        EXPECT_GT(std::max({ a.x, a.y, a.z }), 0.3f - 0.02f);
    }
    // One body until it breaks: the pieces are bonded through shared faces.
    const khy::RigidFracture f = khy::makeRigidFracture(cut.mesh, cut.chunkOfTet, 400.0f, 0.001f);
    EXPECT_EQ(f.chunks.size(), cut.pieces);
    EXPECT_GE(f.bonds.size(), cut.pieces - 1);
    std::vector<uint32_t> all(f.chunks.size());
    for (uint32_t i = 0; i < all.size(); ++i) all[i] = i;
    EXPECT_EQ(f.islands(all).size(), 1u) << "every piece holds on to its neighbours";
}

// BUILD on Windows, KD 29e (2026-11-29): a 0.8 kg ball did nothing to a whole cardboard box at 1.6 m/s and tore it at
// 2.4 m/s; a box should dent first, then fold, and tear only from a hard blow. A real ball thrown at a real box here.
TEST(BreakableMaterials, ACardboardBoxDentsAndFoldsBeforeItTears) {
    struct Result {
        float pushedIn = 0.0f; // m, the hit side's middle as drawn
        size_t bodies = 0;
    };
    auto throwAt = [](float speed) {
        khy::RigidWorld world;
        khy::RigidWorld::BodyDesc g;
        g.shape = khy::RigidWorld::Shape::Box;
        g.motion = khy::RigidWorld::Motion::Static;
        g.halfExtents = glm::vec3(20.0f, 0.5f, 20.0f);
        g.position = glm::vec3(0.0f, -0.5f, 0.0f);
        world.add(g);
        khy::ScriptBreakables breakables{ world };
        auto look = std::make_shared<khy::BreakableLook>();
        const khy::Dents fine = khy::Dents::box(glm::vec3(0.5f), 12);
        for (uint32_t i : fine.indices()) {
            khy::Vertex v{};
            v.position = fine.positions()[i];
            v.normal = fine.normals()[i];
            look->corners.push_back(v);
        }
        look->size = glm::vec3(0.5f);
        khy::script_net::RigidBoxSpawn d;
        d.size = glm::vec3(0.5f);
        d.position = glm::vec3(0.0f, 0.251f, 0.0f);
        d.armSeconds = 0.0f;
        d.chunk = 0.15f;
        const uint32_t card = breakables.make(d, "test", false, look, "cardboard");
        for (int i = 0; i < 30; ++i) {
            world.step(1.0f / 60.0f);
            breakables.update(1.0f / 60.0f, world.takeContacts());
        }
        khy::RigidWorld::BodyDesc ball;
        ball.shape = khy::RigidWorld::Shape::Sphere;
        ball.radius = 0.1f;
        ball.mass = 0.8f;
        ball.position = glm::vec3(0.0f, 0.25f, 0.45f);
        ball.velocity = glm::vec3(0.0f, 0.0f, -speed);
        world.add(ball);
        for (int i = 0; i < 60; ++i) {
            world.step(1.0f / 60.0f);
            breakables.update(1.0f / 60.0f, world.takeContacts());
        }
        Result r;
        r.bodies = breakables.rigid().bodyCount(card);
        std::vector<khy::ScriptBreakables::BucketChange> changed;
        breakables.meshBuckets(changed);
        const glm::mat4 at = breakables.rigid().chunkTransform(card, 0);
        const glm::mat4 inv = glm::inverse(at);
        // The hit side (z > 0, inside its edges): how far in its deepest point is.
        float front = 1.0f;
        for (const auto& c : changed)
            if (c.verts && (c.key >> 32) == card)
                for (const khy::Vertex& v : *c.verts) {
                    const glm::vec3 l = glm::vec3(inv * glm::vec4(v.position, 1.0f));
                    if (std::abs(l.x) < 0.2f && std::abs(l.y) < 0.2f && l.z > 0.0f) front = std::min(front, l.z);
                }
        r.pushedIn = front < 1.0f ? 0.25f - front : 0.0f;
        return r;
    };
    const Result soft = throwAt(1.6f), mid = throwAt(2.4f), hard = throwAt(9.0f);
    for (float v : { 3.5f, 5.0f, 7.0f }) {
        const Result x = throwAt(v);
        std::printf("[ cardboard ] %.1f m/s: in %.1f cm, %zu bodies\n", double(v), double(x.pushedIn * 100.0f), x.bodies);
    }
    std::printf("[ cardboard ] 0.8 kg ball: 1.6 m/s in %.1f cm (%zu bodies), 2.4 m/s in %.1f cm (%zu), 9 m/s in %.1f cm (%zu)\n",
                double(soft.pushedIn * 100.0f), soft.bodies, double(mid.pushedIn * 100.0f), mid.bodies, double(hard.pushedIn * 100.0f), hard.bodies);
    EXPECT_EQ(soft.bodies, 1u);
    EXPECT_GT(soft.pushedIn, 0.01f) << "a dent you can see";
    EXPECT_EQ(mid.bodies, 1u) << "a ball thrown at a box doesn't tear it";
    EXPECT_GT(mid.pushedIn, soft.pushedIn + 0.005f) << "harder, deeper (a fold)";
    EXPECT_GT(hard.bodies, 1u) << "a hard blow tears it";
}
