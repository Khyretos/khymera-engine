// Fasteners (khy/Fasteners.h): a plank nailed to a post hangs and swings on its nail, a heavy one shears it, a claw
// hammer pulls it out, glue snaps at once. Kreative Destruction 2026-11-29.
#include "khy/Fasteners.h"
#include "khy/MaterialTuning.h"
#include "khy/RigidBreakables.h"
#include "khy/RigidFracture.h"
#include "khy/RigidWorld.h"

#include <nlohmann/json.hpp>

#include <gtest/gtest.h>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <string>
#include <vector>

namespace {

khy::RigidWorld::Settings single() {
    khy::RigidWorld::Settings s;
    s.threads = 0;
    return s;
}

void ground(khy::RigidWorld& w) {
    khy::RigidWorld::BodyDesc g;
    g.shape = khy::RigidWorld::Shape::Box;
    g.motion = khy::RigidWorld::Motion::Static;
    g.halfExtents = glm::vec3(50.0f, 0.5f, 50.0f);
    g.position = glm::vec3(0.0f, -0.5f, 0.0f);
    w.add(g);
}

// One box of wood as a breakable of one piece; `anchor`: held by the world (a post).
khy::RigidBreakables::ObjectId box(khy::RigidBreakables& br, glm::vec3 at, glm::vec3 size, bool anchor, float density = 600.0f) {
    khy::StructurePart p;
    p.size = size;
    p.anchor = anchor;
    khy::RigidFracture::Material wood;
    wood.name = "wood";
    wood.density = density;
    wood.strength = 1.0e9f; // the fastener is what gives here, not the wood
    khy::StructureOptions so;
    so.cell = 0.01f;
    khy::RigidBreakables::Options o;
    o.density = density;
    o.strength = 1.0e9f;
    o.structural = true; // anchors hold only a structural breakable
    return br.add(khy::makeStructure({ p }, { wood }, so), at, glm::quat(1, 0, 0, 0), o);
}

struct Rig {
    khy::RigidWorld w{ single() };
    khy::RigidBreakables br{ w };
    khy::Fasteners nails{ br };
    khy::RigidBreakables::ObjectId post = 0, plank = 0;
    std::vector<khy::Fasteners::Id> gone;
    explicit Rig(float plankDensity) {
        ground(w);
        post = box(br, glm::vec3(0.0f, 0.75f, 0.0f), glm::vec3(0.1f, 1.5f, 0.1f), true);
        plank = box(br, glm::vec3(0.45f, 1.2f, 0.061f), glm::vec3(1.0f, 0.1f, 0.02f), false, plankDensity);
        nails.onLetGo = [this](khy::Fasteners::Id id, const khy::Fastener&) { gone.push_back(id); };
    }
    khy::Fasteners::Id nail(khy::FastenerKind kind = khy::FastenerKind::Nail) {
        khy::FastenerDesc d;
        d.kind = kind;
        d.position = glm::vec3(0.0f, 1.2f, 0.071f); // the plank's face, over the post
        d.axis = glm::vec3(0.0f, 0.0f, -1.0f);
        return nails.add(d);
    }
    void run(int steps) {
        for (int i = 0; i < steps; ++i) {
            w.step(1.0f / 60.0f);
            br.step(1.0f / 60.0f, w.takeContacts());
            nails.update(1.0f / 60.0f);
        }
    }
    glm::vec3 plankMiddle() const { return glm::vec3(br.chunkTransform(plank, 0) * glm::vec4(br.fracture(plank)->chunks[0].centre, 1.0f)); }
};

} // namespace

TEST(Fasteners, APlankHangsAndSwingsOnOneNail) {
    Rig r(600.0f);
    const auto id = r.nail();
    ASSERT_NE(id, 0u);
    const khy::Fastener* f = r.nails.get(id);
    ASSERT_NE(f, nullptr);
    EXPECT_FALSE(f->intoWorld) << "nailed into the post, not the world";
    EXPECT_EQ(f->into.object, r.post);
    EXPECT_EQ(f->held.object, r.plank);
    r.run(240);
    const glm::vec3 mid = r.plankMiddle();
    std::printf("[ fastener ] one nail: plank middle at %.2f %.2f %.2f, load %.3f, holding %zu\n", double(mid.x), double(mid.y), double(mid.z), double(r.nails.get(id)->load), r.nails.holding());
    EXPECT_TRUE(r.gone.empty()) << "a 1.2 kg plank doesn't shear a nail";
    EXPECT_LT(mid.y, 1.2f - 0.3f) << "it swung down and hangs below the nail";
    EXPECT_GT(mid.y, 0.4f) << "and did not fall to the ground";
    // Nothing damps the swing, so it may still be moving; it stays a plank's half length from its nail.
    EXPECT_NEAR(glm::length(mid - glm::vec3(0.0f, 1.2f, 0.071f)), 0.45f, 0.05f) << "hanging from its nail";
}

TEST(Fasteners, AHeavyPlankShearsTheNailAndFalls) {
    Rig r(60000.0f); // 120 kg: 1200 N across a nail that takes 900
    const auto id = r.nail();
    ASSERT_NE(id, 0u);
    r.run(240);
    ASSERT_EQ(r.gone.size(), 1u);
    EXPECT_EQ(r.gone[0], id);
    EXPECT_LT(r.plankMiddle().y, 0.6f) << "down (it may lean on the post)";
}

TEST(Fasteners, AClawHammerPullsItOutAndTheLetGoIsTold) {
    Rig r(600.0f);
    const auto id = r.nail();
    ASSERT_NE(id, 0u);
    r.run(30);
    const std::vector<khy::Fasteners::Id> near = r.nails.near(glm::vec3(0.0f, 1.2f, 0.1f), 0.2f);
    ASSERT_EQ(near.size(), 1u);
    EXPECT_EQ(near[0], id);
    EXPECT_FALSE(r.nails.pull(id, 0.6f));
    EXPECT_NEAR(r.nails.get(id)->pullOut, 0.6f, 1e-5f);
    EXPECT_TRUE(r.nails.pull(id, 0.6f)) << "out";
    ASSERT_EQ(r.gone.size(), 1u);
    EXPECT_TRUE(r.nails.near(glm::vec3(0.0f, 1.2f, 0.1f), 0.2f).empty());
    r.run(120);
    EXPECT_LT(r.plankMiddle().y, 0.3f) << "the plank fell";
}

TEST(Fasteners, AStrongBoltHoldsWhatShearsANailAndGlueSnapsAtOnce) {
    {
        Rig r(60000.0f);
        ASSERT_NE(r.nail(khy::FastenerKind::Bolt), 0u);
        r.run(240);
        EXPECT_TRUE(r.gone.empty()) << "a bolt holds 120 kg";
        EXPECT_GT(r.plankMiddle().y, 1.0f) << "held fixed, not swinging";
    }
    {
        Rig r(30000.0f); // 60 kg: 600 N, glue takes 1000 across but fixed it carries the plank's turn too
        khy::FastenerDesc d;
        d.kind = khy::FastenerKind::Glue;
        d.position = glm::vec3(0.0f, 1.2f, 0.071f);
        d.axis = glm::vec3(0.0f, 0.0f, -1.0f);
        d.shear = 300.0f;
        ASSERT_NE(r.nails.add(d), 0u);
        r.run(60);
        EXPECT_EQ(r.gone.size(), 1u) << "overloaded glue lets go at once, no creeping";
    }
}

TEST(MaterialTuning, ScalesTheMaterialAndKeepsItsDefaults) {
    const khy::MaterialInfo* wood = khy::MaterialLibrary::shared().find("wood");
    const khy::MaterialInfo* steel = khy::MaterialLibrary::shared().find("steel");
    ASSERT_TRUE(wood && steel);
    khy::MaterialTuning none;
    EXPECT_TRUE(none.isDefault());
    EXPECT_EQ(none.apply(*wood).tension, wood->tension);
    khy::MaterialTuning t;
    t.pierce = 3.0f;
    t.shatter = 0.5f;
    const khy::MaterialInfo tuned = t.apply(*wood);
    EXPECT_FLOAT_EQ(tuned.bulletResistance, wood->bulletResistance * 3.0f);
    EXPECT_FLOAT_EQ(tuned.hitStrength, wood->hitStrength * 0.5f);
    EXPECT_FLOAT_EQ(tuned.tension, wood->tension) << "wood doesn't bend: bend and pierce leave its tension";
    // Bend: a steel plate twice as hard to dent dents less under the same ball.
    khy::MaterialInfo::Impact ball;
    ball.mass = 5.0f;
    ball.speed = 8.0f;
    ball.radius = 0.1f;
    ball.thickness = 0.002f;
    khy::MaterialTuning stiff;
    stiff.bend = 2.0f;
    const float plain = steel->impact(ball).depth, harder = stiff.apply(*steel).impact(ball).depth;
    std::printf("[ tuning ] steel 2 mm dent: %.1f mm, bend x2: %.1f mm\n", double(plain * 1000.0f), double(harder * 1000.0f));
    EXPECT_LT(harder, plain * 0.8f);
    // Hollow and thickness.
    khy::MaterialTuning shell;
    shell.hollow = khy::MaterialTuning::Hollow::Hollow;
    shell.thickness = 0.003f;
    EXPECT_FLOAT_EQ(shell.apply(*wood).shell, 0.003f);
    khy::MaterialTuning solid;
    solid.hollow = khy::MaterialTuning::Hollow::Solid;
    EXPECT_EQ(solid.apply(*khy::MaterialLibrary::shared().find("cardboard")).shell, 0.0f);
    // As data and back; bad data says why.
    khy::MaterialTuning back;
    std::string why;
    ASSERT_TRUE(khy::MaterialTuning::fromJson(t.toJson(), back, &why)) << why;
    EXPECT_EQ(back.pierce, 3.0f);
    EXPECT_EQ(back.shatter, 0.5f);
    EXPECT_FALSE(khy::MaterialTuning::fromJson(nlohmann::json{ { "pirce", 2 } }, back, &why));
    EXPECT_NE(why.find("pirce"), std::string::npos);
}

// KD 2026-11-29: "the last nail out frees the plank". A hut wall's plank (a structure part cut into pieces) comes off
// whole: its bonds to the post break, its own stay, and it falls as one body; the post stays.
TEST(Fasteners, AStructurePartComesOffWholeAndSaysWhichPartItIs) {
    khy::RigidWorld w(single());
    ground(w);
    khy::RigidBreakables br(w);
    std::vector<khy::StructurePart> parts(2);
    parts[0].centre = glm::vec3(0.0f, 0.75f, 0.0f); // the post, held
    parts[0].size = glm::vec3(0.1f, 1.5f, 0.1f);
    parts[0].anchor = true;
    parts[1].centre = glm::vec3(0.55f, 1.2f, 0.0f); // the plank against its side, cut into pieces
    parts[1].size = glm::vec3(1.0f, 0.1f, 0.02f);
    parts[1].chunk = 0.2f;
    khy::RigidFracture::Material wood;
    wood.name = "wood";
    wood.density = 600.0f;
    khy::StructureOptions so;
    so.cell = 0.02f;
    khy::RigidFracture f = khy::makeStructure(parts, { wood }, so);
    ASSERT_EQ(f.partOfChunk.size(), f.chunks.size());
    size_t plankPieces = 0;
    for (uint32_t c = 0; c < f.chunks.size(); ++c) plankPieces += f.partOf(c) == 1 ? 1 : 0;
    ASSERT_GT(plankPieces, 1u) << "the plank is cut";
    khy::RigidBreakables::Options o;
    o.structural = true;
    o.density = 600.0f;
    const auto id = br.add(std::move(f), glm::vec3(0.0f), glm::quat(1, 0, 0, 0), o);
    auto run = [&](int steps) {
        for (int i = 0; i < steps; ++i) {
            w.step(1.0f / 60.0f);
            br.step(1.0f / 60.0f, w.takeContacts());
        }
    };
    run(30);
    ASSERT_EQ(br.bodyCount(id), 1u) << "whole, held by the post";
    const auto whole = br.bodyOf(id, 0);
    EXPECT_EQ(br.partOfBody(id, whole, glm::vec3(0.0f, 0.75f, 0.0f)), 0u) << "the post";
    EXPECT_EQ(br.partOfBody(id, whole, glm::vec3(0.8f, 1.2f, 0.0f)), 1u) << "the plank";
    const std::vector<khy::RigidWorld::BodyId> freed = br.releasePart(id, 1, glm::vec3(0.0f, 0.0f, 1.0f));
    ASSERT_EQ(freed.size(), 1u) << "the plank comes off in one piece";
    EXPECT_GT(w.mass(freed[0]), 0.0f) << "and moves";
    EXPECT_TRUE(br.releasePart(id, 7).empty()) << "no such part";
    run(120);
    // The plank may crack where it lands: every plank piece is down and says plank, the post stands held.
    const khy::RigidFracture& fr = *br.fracture(id);
    for (uint32_t c = 0; c < fr.chunks.size(); ++c) {
        const auto b = br.bodyOf(id, c);
        ASSERT_NE(b, khy::RigidWorld::kNoBody);
        const glm::vec3 at = glm::vec3(br.chunkTransform(id, c) * glm::vec4(fr.chunks[c].centre, 1.0f));
        EXPECT_EQ(br.partOfBody(id, b, at), fr.partOf(c));
        if (fr.partOf(c) == 1) EXPECT_LT(at.y, 0.3f) << "the plank fell";
        else EXPECT_LE(w.mass(b), 0.0f) << "the post stands, held";
    }
}
