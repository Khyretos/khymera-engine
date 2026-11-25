#include "kke/BigCrowd.h"
#include "kke/Steps.h"
#include "kke/Index.h"
#include "kke/TaskPool.h"

#include <algorithm>
#include <gtest/gtest.h>

#include <cmath>
#include <filesystem>
#include <iostream>

namespace {

namespace fs = std::filesystem;

const kke::ModelData& ual() {
    static const kke::ModelData m = kke::loadModel((fs::path(KKE_SOURCE_DIR) / "assets/animations/UAL1_Standard.fbx").string());
    return m;
}

const kke::CrowdBodyBake& mannequin() {
    static const kke::CrowdBodyBake b = [] {
        kke::CrowdBakeOptions o;
        o.cardSize = 24; // quicker
        return kke::bakeCrowdBody(ual(), ual(), o);
    }();
    return b;
}

// A town of 3 x 3 blocks: a pavement ring round each block, crossings between them.
kke::CrowdWalkMap blocks() {
    kke::CrowdWalkMap map;
    const int n = 4; // corners per side
    std::vector<uint32_t> id(kke::toIndex(n * n));
    for (int z = 0; z < n; ++z)
        for (int x = 0; x < n; ++x) id[kke::toIndex(z * n + x)] = map.addNode(glm::vec3(static_cast<float>(x) * 20.0f, 0.0f, static_cast<float>(z) * 20.0f), 3.0f);
    for (int z = 0; z < n; ++z)
        for (int x = 0; x < n; ++x) {
            if (x + 1 < n) map.link(id[kke::toIndex(z * n + x)], id[kke::toIndex(z * n + x + 1)], (z == 1 && x == 1) ? 0 : -1);
            if (z + 1 < n) map.link(id[kke::toIndex(z * n + x)], id[kke::toIndex((z + 1) * n + x)], (z == 1 && x == 2) ? 1 : -1);
        }
    return map;
}

} // namespace

TEST(BigCrowd, PacksUvsAndLooks) {
    uint8_t px[4];
    for (const glm::vec2 uv : { glm::vec2(0.0f), glm::vec2(0.25f, 0.75f), glm::vec2(0.9999f, 0.5f), glm::vec2(1.25f, -0.25f) }) {
        kke::crowdPackUv(uv, px);
        const glm::vec2 back = kke::crowdUnpackUv(px);
        const glm::vec2 want = uv - glm::floor(uv);
        EXPECT_NEAR(back.x, want.x, 1.0f / 65535.0f);
        EXPECT_NEAR(back.y, want.y, 1.0f / 65535.0f);
    }
    const uint32_t look = kke::crowdPackLook(7, 11, kke::CrowdAction::Walk, kke::CrowdAction::Idle, 0.5f);
    EXPECT_EQ(look & 255u, 7u);
    EXPECT_EQ((look >> 8) & 255u, 11u);
    EXPECT_EQ((look >> 16) & 15u, static_cast<uint32_t>(kke::CrowdAction::Walk));
    EXPECT_EQ((look >> 20) & 15u, static_cast<uint32_t>(kke::CrowdAction::Idle));
    EXPECT_NEAR(static_cast<float>(look >> 24) / 255.0f, 0.5f, 1.0f / 255.0f);
}

TEST(BigCrowd, BakesTheMannequin) {
    const kke::CrowdBodyBake& b = mannequin();
    ASSERT_GT(b.bones, 0u);
    // Its clips: standing and walking at least, each a run of palette frames.
    const kke::CrowdClipBake& idle = b.clips[0];
    const kke::CrowdClipBake& walk = b.clips[static_cast<size_t>(kke::CrowdAction::Walk)];
    ASSERT_GT(idle.frames, 0u);
    ASSERT_GT(walk.frames, 1u);
    size_t frames = 0;
    for (const kke::CrowdClipBake& c : b.clips) frames += c.frames;
    EXPECT_EQ(b.palette.size(), frames * b.bones * 3);
    // A person's height, standing on y = 0, walking at a walking pace.
    EXPECT_GT(b.height, 1.4f);
    EXPECT_LT(b.height, 2.2f);
    EXPECT_GT(walk.speed, 0.6f);
    EXPECT_LT(walk.speed, 2.5f);
    // Fewer triangles each level.
    EXPECT_GT(b.levels[0].count, b.levels[1].count);
    EXPECT_GT(b.levels[1].count, b.levels[2].count);
    EXPECT_EQ(b.levels[0].count % 3, 0u);
    // Every pose stays inside the culling sphere, the feet on the ground.
    float lowest = 1e9f;
    for (const float t : kke::stepsBelow<float>(0.0f, walk.duration, 0.1f)) {
        const glm::vec4* f = kke::crowdPaletteFrame(b, kke::CrowdAction::Walk, t);
        ASSERT_NE(f, nullptr);
        for (size_t i = 0; i < b.vertices.size(); i += 7) {
            const glm::vec3 p = kke::crowdSkinPosition(b, f, b.vertices[i]);
            ASSERT_TRUE(std::isfinite(p.x) && std::isfinite(p.y) && std::isfinite(p.z));
            EXPECT_LE(glm::length(p - glm::vec3(0.0f, b.height * 0.5f, 0.0f)), b.radius + 1e-3f);
            lowest = std::min(lowest, p.y);
        }
    }
    EXPECT_NEAR(lowest, 0.0f, 0.12f);
    // The walk is in place: the body's middle doesn't travel over the loop.
    auto middle = [&](float t) {
        const glm::vec4* f = kke::crowdPaletteFrame(b, kke::CrowdAction::Walk, t);
        glm::vec3 s(0.0f);
        for (const kke::CrowdVertex& v : b.vertices) s += kke::crowdSkinPosition(b, f, v);
        return s / static_cast<float>(b.vertices.size());
    };
    const glm::vec3 a = middle(0.0f), c = middle(walk.duration * 0.5f);
    EXPECT_LT(glm::length(glm::vec2(a.x - c.x, a.z - c.z)), 0.15f);
}

TEST(BigCrowd, CardsShowTheBodyFromEverySide) {
    const kke::CrowdBodyBake& b = mannequin();
    ASSERT_GT(b.cardPoses, 1);
    ASSERT_EQ(b.cardNormal.size(), static_cast<size_t>(b.cardWidth()) * static_cast<size_t>(b.cardHeight()) * 4);
    ASSERT_EQ(b.cardUv.size(), b.cardNormal.size());
    // Each view of each pose covers part of its square, never all of it.
    const int S = b.cardSize, V = b.cardViews;
    for (int p = 0; p < b.cardPoses; ++p)
        for (int vj = 0; vj < V; ++vj)
            for (int vi = 0; vi < V; ++vi) {
                int covered = 0;
                for (int y = 0; y < S; ++y)
                    for (int x = 0; x < S; ++x) {
                        const size_t o = (static_cast<size_t>(vj * S + y) * static_cast<size_t>(b.cardWidth()) + static_cast<size_t>((p * V + vi) * S + x)) * 4;
                        covered += b.cardNormal[o + 3] >= 128;
                    }
                EXPECT_GT(covered, S * S / 40) << "pose " << p << " view " << vi << "," << vj;
                EXPECT_LT(covered, S * S * 3 / 4) << "pose " << p << " view " << vi << "," << vj;
            }
    // Walks use the walk poses, standing uses the first.
    EXPECT_EQ(b.clips[0].cardPose, 0u);
    EXPECT_EQ(b.clips[static_cast<size_t>(kke::CrowdAction::Walk)].cardPose, 1u);
    EXPECT_GT(b.clips[static_cast<size_t>(kke::CrowdAction::Walk)].cardPoses, 1u);
}

TEST(BigCrowd, LiesStillInBed) {
    // UAL1 has no sleep loop: the end of its fall (Death01) held still, laid out straight on the spot.
    const kke::CrowdBodyBake& b = mannequin();
    const kke::CrowdClipBake& sleep = b.clips[static_cast<size_t>(kke::CrowdAction::Sleep)];
    ASSERT_EQ(sleep.frames, 1u);
    const glm::vec4* idle = kke::crowdPaletteFrame(b, kke::CrowdAction::Idle, 0.0f);
    const glm::vec4* lying = kke::crowdPaletteFrame(b, kke::CrowdAction::Sleep, 0.0f);
    ASSERT_NE(lying, nullptr);
    glm::vec3 lo(1e9f), hi(-1e9f), headSum(0.0f);
    int head = 0;
    for (const kke::CrowdVertex& v : b.vertices) {
        const glm::vec3 p = kke::crowdSkinPosition(b, lying, v);
        lo = glm::min(lo, p);
        hi = glm::max(hi, p);
        if (kke::crowdSkinPosition(b, idle, v).y > b.height * 0.9f) { // the head, standing
            headSum += p;
            ++head;
        }
    }
    EXPECT_NEAR(lo.y, 0.0f, 0.05f);        // on the mattress
    EXPECT_LT(hi.y - lo.y, 0.75f);         // lying, not standing
    EXPECT_GT(hi.z - lo.z, b.height * 0.7f); // along z
    EXPECT_LT(std::fabs((lo.x + hi.x) * 0.5f), 0.45f);
    EXPECT_LT(std::fabs((lo.z + hi.z) * 0.5f), 0.45f); // its middle on the spot
    ASSERT_GT(head, 0);
    EXPECT_LT(headSum.z / static_cast<float>(head), -0.3f); // head to -Z (the headboard)
}

TEST(BigCrowd, InsideSpotsTakeTheirPeopleIn) {
    kke::CrowdTown town;
    town.setMap(blocks());
    kke::CrowdSpot bed;
    bed.pos = glm::vec3(10.0f, 1.8f, 2.0f);
    bed.yaw = 1.2f;
    bed.action = kke::CrowdAction::Sleep;
    bed.staffOnly = true;
    bed.inside = true;
    town.setSpots({ bed });
    town.setGround([](float, float, float& y) {
        y = 0.0f;
        return true;
    });
    town.settings().stopChance = 1.0f;
    town.populate(40, { 1 }, 4);
    ASSERT_TRUE(town.claimSpot(0, 0));
    EXPECT_FALSE(town.claimSpot(1, 0)); // one bed, one sleeper
    for (int t = 0; t < 300; ++t) town.step(1.0f / 30.0f);
    const kke::CrowdTown::Walker& w = town.walkers()[0];
    EXPECT_EQ(w.state, kke::CrowdTown::AtSpot);
    EXPECT_NEAR(glm::length(w.pos - bed.pos), 0.0f, 1e-3f); // there at once, and the ground doesn't pull it down
    EXPECT_NEAR(w.yaw, 1.2f, 1e-3f);
    EXPECT_EQ(w.action, kke::CrowdAction::Sleep);
    for (size_t i = 1; i < town.size(); ++i) EXPECT_NE(town.walkers()[i].spot, 0); // passers-by never lie down in it
    town.moveSpot(0, glm::vec3(11.0f, 2.0f, 2.0f));
    EXPECT_NEAR(glm::length(town.walkers()[0].pos - glm::vec3(11.0f, 2.0f, 2.0f)), 0.0f, 1e-3f);
    town.show(0, 0); // out of the door
    EXPECT_LT(town.walkers()[0].spot, 0);
    EXPECT_TRUE(town.claimSpot(1, 0));
}

TEST(BigCrowd, TownWalkersStayOnTheirWaysAndRepeat) {
    auto run = [](kke::TaskPool* pool, int ticks) {
        kke::CrowdTown town;
        town.setMap(blocks());
        std::vector<kke::CrowdSpot> spots;
        kke::CrowdSpot bench;
        bench.pos = glm::vec3(10.0f, 0.0f, 2.0f);
        bench.action = kke::CrowdAction::Sit;
        bench.capacity = 3;
        bench.spread = 1.0f;
        spots.push_back(bench);
        town.setSpots(spots);
        town.settings().stopChance = 0.5f;
        town.populate(300, { 3, 2 }, 42);
        for (int t = 0; t < ticks; ++t) town.step(1.0f / 30.0f, pool);
        return town;
    };
    kke::CrowdTown a = run(nullptr, 600);
    ASSERT_EQ(a.size(), 300u);
    int waiting = 0, walking = 0;
    for (const kke::CrowdTown::Walker& w : a.walkers()) {
        ASSERT_TRUE(std::isfinite(w.pos.x) && std::isfinite(w.pos.z));
        // On the map (pavements of a 60 m square), give or take being pushed off a little.
        EXPECT_GT(w.pos.x, -6.0f);
        EXPECT_LT(w.pos.x, 66.0f);
        EXPECT_GT(w.pos.z, -6.0f);
        EXPECT_LT(w.pos.z, 66.0f);
        EXPECT_LT(w.body, 2u);
        EXPECT_LT(w.layer, w.body == 0 ? 3u : 2u);
        waiting += w.state == kke::CrowdTown::Waiting;
        walking += w.state == kke::CrowdTown::Walking;
    }
    EXPECT_GT(walking, 100);
    // The same seed and ticks give the same town, on one thread or many.
    kke::TaskPool pool(4);
    kke::CrowdTown b = run(&pool, 600);
    EXPECT_EQ(a.stateHash(), b.stateHash());
    kke::CrowdTown c = run(nullptr, 599);
    EXPECT_NE(a.stateHash(), c.stateHash());
    // The GPU's copy: one record per walker, between the last two ticks.
    std::vector<kke::CrowdAgentGpu> out;
    a.write(out, 0.5f);
    ASSERT_EQ(out.size(), a.size());
    const kke::CrowdTown::Walker& w0 = a.walkers()[0];
    EXPECT_NEAR(out[0].posYaw.x, (w0.pos.x + w0.prevPos.x) * 0.5f, 1e-4f);
    (void)waiting;
}

TEST(BigCrowd, PeopleKeepTheirDistance) {
    // Forty people sent through one point from both sides: with avoidance they never stand in each other.
    kke::CrowdWalkMap map;
    const uint32_t a = map.addNode(glm::vec3(0, 0, 0), 4.0f), b = map.addNode(glm::vec3(30, 0, 0), 4.0f);
    map.link(a, b);
    kke::CrowdTown town;
    town.setMap(map);
    town.populate(40, { 1 }, 3);
    float closest = 1e9f;
    for (int t = 0; t < 900; ++t) {
        town.step(1.0f / 30.0f);
        if (t < 300) continue;
        const auto& ws = town.walkers();
        for (size_t i = 0; i < ws.size(); ++i)
            for (size_t j = i + 1; j < ws.size(); ++j)
                closest = std::min(closest, glm::length(glm::vec2(ws[i].pos.x - ws[j].pos.x, ws[i].pos.z - ws[j].pos.z)));
    }
    EXPECT_GT(closest, 0.15f);
}

TEST(BigCrowd, ABodyInFlatColoursGetsAPalettePicture) {
    kke::ModelData body = ual();
    ASSERT_FALSE(body.materials.empty());
    for (kke::ModelMaterial& m : body.materials) m.albedoTexture.clear();
    body.materials.front().baseColor = glm::vec3(1.0f, 0.0f, 0.0f);
    kke::CrowdBakeOptions o;
    o.cardSize = 8;
    const kke::CrowdBodyBake b = kke::bakeCrowdBody(body, ual(), o);
    ASSERT_EQ(b.albedo.rfind("palette:ff0000", 0), 0u) << b.albedo;
    std::vector<uint8_t> rgba;
    uint32_t w = 0, h = 0;
    ASSERT_TRUE(kke::crowdPalette(b.albedo, rgba, w, h));
    ASSERT_EQ(rgba.size(), size_t(w) * h * 4);
    EXPECT_EQ(w, h * body.materials.size()); // a square cell a material
    EXPECT_EQ(rgba[0], 255);
    EXPECT_EQ(rgba[1], 0);
    // Every vertex looks at the middle of its own material's column.
    size_t at = 0;
    for (const kke::ModelMesh& mesh : body.meshes) {
        if (!mesh.skinned) continue;
        const float u = (static_cast<float>(mesh.material) + 0.5f) / static_cast<float>(body.materials.size());
        for (size_t i = 0; i < mesh.vertices.size(); ++i, ++at) ASSERT_FLOAT_EQ(b.vertices[at].uv.x, u);
    }
    EXPECT_EQ(at, b.vertices.size());
    EXPECT_FALSE(kke::crowdPalette("textures/person.png", rgba, w, h));
    EXPECT_FALSE(kke::crowdPalette("palette:12", rgba, w, h));
}

// With the packs folder: Quaternius' CC0 farm animals bake as the sent crowd demo draws them.
TEST(BigCrowd, BakesAFarmAnimalIfInstalled) {
    const fs::path cow = fs::path(KKE_SOURCE_DIR) / "assets/synty/Farm Animals Animated  by Quaternius/FBX/Cow.fbx";
    if (!fs::exists(cow)) GTEST_SKIP() << "Quaternius' farm animals not installed";
    const kke::ModelData body = kke::loadModel(cow.string());
    kke::CrowdBakeOptions o;
    o.cardSize = 8;
    o.height = 1.5f;
    o.clipNames[static_cast<size_t>(kke::CrowdAction::Walk)] = { "WalkSlow" };
    const kke::CrowdBodyBake b = kke::bakeCrowdBody(body, body, o);
    EXPECT_EQ(b.albedo.rfind("palette:", 0), 0u) << b.albedo;
    EXPECT_NEAR(b.height, 1.5f, 0.1f);
    EXPECT_GT(b.clips[0].frames, 0u);
    EXPECT_GT(b.clips[static_cast<size_t>(kke::CrowdAction::Walk)].frames, 1u);
}

// With the pack: a POLYGON City person takes the library's clips.
TEST(BigCrowd, BakesACityCharacterIfInstalled) {
    const fs::path chr = fs::path(KKE_SOURCE_DIR) / "assets/synty/POLYGON_City_Characters/FBX/Characters/SK_Character_Jock.fbx";
    if (!fs::exists(chr)) GTEST_SKIP() << "POLYGON City Characters not installed";
    kke::ModelLoadOptions noAnims;
    noAnims.loadAnimations = false;
    const kke::ModelData body = kke::loadModel(chr.string(), noAnims);
    const kke::CrowdBodyBake b = kke::bakeCrowdBody(body, ual());
    std::cout << "jock: " << b.bones << " bones, " << b.vertices.size() << " vertices, triangles " << b.triangleCount(0) << " / " << b.triangleCount(1)
              << " / " << b.triangleCount(2) << ", height " << b.height << " m, radius " << b.radius << ", card " << b.cardWidth() << "x"
              << b.cardHeight() << ", palette " << b.palette.size() * 16 / 1024 << " KiB\n";
    for (int a = 0; a < kke::kCrowdActions; ++a) {
        const kke::CrowdClipBake& c = b.clips[static_cast<size_t>(a)];
        std::cout << "  " << kke::crowdActionName(static_cast<kke::CrowdAction>(a)) << ": '" << c.name << "' " << c.frames << " frames, " << c.duration
                  << " s, " << c.speed << " m/s\n";
    }
    EXPECT_GT(b.height, 1.3f);
    EXPECT_LT(b.height, 2.2f);
    EXPECT_GT(b.clips[static_cast<size_t>(kke::CrowdAction::Walk)].frames, 1u);
    EXPECT_GT(b.levels[0].count, b.levels[2].count);
}
