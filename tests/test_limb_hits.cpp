// Limb hits checked by the host (G811, khy/LimbHits.h, khy/net/LimbHitMsg.h): a client's blow on a moving arm's bone
// pieces, claimed over the wire, judged by the host at the claimed tick from its pose history.
#include "khy/BonePieces.h"
#include "khy/Combat.h"
#include "khy/HitboxHistory.h"
#include "khy/Hitboxes.h"
#include "khy/LimbHits.h"
#include "khy/net/BitStream.h"
#include "khy/net/LimbHitMsg.h"

#include <gtest/gtest.h>

#include <glm/gtc/matrix_transform.hpp>
#include <glm/gtc/quaternion.hpp>

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <vector>

namespace {

// An arm along +y from the shoulder at the origin (as tests/test_bone_pieces.cpp's), its two ends open: the cutter closes them.
void armModel(float length, std::vector<glm::vec3>& points, std::vector<uint32_t>& indices, int around = 24, int rings = 48) {
    for (int j = 0; j <= rings; ++j) {
        const float u = float(j) / float(rings);
        const float cap = std::sqrt(std::max(0.0f, 1.0f - std::pow(std::abs(2.0f * u - 1.0f), 8.0f)));
        const float r = glm::mix(0.055f, 0.03f, u) * std::max(cap, 0.02f);
        for (int i = 0; i < around; ++i) {
            const float a = 6.2831853f * float(i) / float(around);
            points.push_back({ r * std::cos(a), u * length, 0.75f * r * std::sin(a) });
        }
    }
    for (int j = 0; j < rings; ++j)
        for (int i = 0; i < around; ++i) {
            const uint32_t a = uint32_t(j * around + i), b = uint32_t(j * around + (i + 1) % around), c = a + uint32_t(around), d = b + uint32_t(around);
            for (uint32_t x : { a, c, b, b, c, d }) indices.push_back(x);
        }
}

constexpr float kElbow = 0.3f;

// The arm's pose at a (fractional) net tick: the forearm bends and unbends, the whole arm walks along x and turns.
void armPose(float tick, glm::mat4& model, std::vector<glm::mat4>& skin) {
    const float bend = 0.8f + 0.7f * std::sin(tick * 0.11f);
    model = glm::translate(glm::mat4(1.0f), glm::vec3(0.04f * tick, 1.4f, 0.0f)) * glm::mat4_cast(glm::angleAxis(glm::pi<float>() - 0.3f + 0.02f * tick, glm::vec3(1, 0, 0)));
    skin = { glm::mat4(1.0f), glm::translate(glm::mat4(1.0f), glm::vec3(0.0f, kElbow, 0.0f)) * glm::mat4_cast(glm::angleAxis(-bend, glm::vec3(1, 0, 0))) *
                                  glm::translate(glm::mat4(1.0f), glm::vec3(0.0f, -kElbow, 0.0f)) };
}

std::vector<khy::BonePiece> armPieces() {
    std::vector<glm::vec3> points;
    std::vector<uint32_t> indices;
    armModel(0.6f, points, indices);
    std::vector<int> bone(points.size());
    for (size_t i = 0; i < points.size(); ++i) bone[i] = points[i].y > kElbow ? 1 : 0;
    return khy::cutBonePieces(points, indices, bone, { -1, 0 });
}

template <typename T> T overTheWire(T value, size_t* bytes = nullptr) {
    std::vector<uint8_t> packet;
    {
        khy::net::WriteStream w(packet);
        khy::net::serialize(w, value);
    }
    if (bytes) *bytes = packet.size();
    T back{};
    khy::net::ReadStream r(packet.data(), packet.size());
    khy::net::serialize(r, back);
    EXPECT_TRUE(r.ok());
    return back;
}

} // namespace

// The client draws the arm between two snapshots (tick + a fraction) and strikes it; the host poses the same arm from what
// it recorded at whole ticks. They must agree on the piece and on the point within 5 mm (the row's bar, Kontact NET-5).
TEST(LimbHits, HostAndClientAgreeOnThePieceAndThePointWithin5mm) {
    const std::vector<khy::BonePiece> pieces = armPieces();
    ASSERT_EQ(pieces.size(), 2u);
    khy::LimbPoseHistory host(32);
    glm::mat4 model(1.0f);
    std::vector<glm::mat4> skin;
    for (uint32_t tick = 0; tick <= 40; ++tick) {
        armPose(float(tick), model, skin);
        host.record(tick, model, skin);
    }
    uint32_t rng = 0x5eedu;
    const auto random01 = [&rng] {
        rng = rng * 1664525u + 1013904223u;
        return float(rng >> 8) / float(1u << 24);
    };
    int claims = 0, judged = 0, samePiece = 0;
    float worst = 0.0f, worstSeen = 0.0f;
    size_t claimBytes = 0, hitBytes = 0;
    for (int i = 0; i < 400; ++i) {
        const float tick = 12.0f + float(int(random01() * 20.0f)) + float(int(random01() * 16.0f)) / 16.0f; // what the client was drawing
        armPose(tick, model, skin);                                                                          // the client's own animation
        const glm::vec3 middle = glm::vec3(model * glm::vec4(0.0f, kElbow, 0.0f, 1.0f));
        const float a = 6.2831853f * random01(), h = 2.0f * random01() - 1.0f, s = std::sqrt(1.0f - h * h);
        const glm::vec3 from = middle + glm::vec3(s * std::cos(a), h, s * std::sin(a));
        const glm::vec3 to = glm::vec3(model * glm::vec4(0.0f, 0.6f * random01(), 0.0f, 1.0f)) + glm::vec3(random01() - 0.5f, random01() - 0.5f, random01() - 0.5f) * 0.06f;
        const khy::LimbHit hit = khy::findLimbHit(pieces, model, skin, from, to - from, 2.0f);
        if (hit.piece < 0) continue;
        ++claims;
        khy::LimbHitClaim c;
        c.target = 7;
        c.piece = uint8_t(hit.piece);
        c.by = 2;
        c.tick = tick;
        c.rest = hit.rest;
        c.seen = hit.world;
        const khy::LimbHitClaim got = overTheWire(c, &claimBytes);
        EXPECT_FLOAT_EQ(got.tick, tick);
        khy::LimbBlow blow{ from, hit.world + glm::normalize(to - from) * 0.05f, 0.02f }; // the fist's path, as the host has it
        const khy::LimbHitVerdict v = khy::judgeLimbHit(got, pieces, host, {}, &blow);
        EXPECT_TRUE(v.ok) << v.why << " (tick " << tick << ", skin " << v.skinOff * 1000.0f << " mm, seen " << v.seenOff * 1000.0f << " mm)";
        if (!v.ok) continue;
        ++judged;
        khy::net::NetLimbHit out{ got.target, got.piece, got.rest, got.by };
        const khy::net::NetLimbHit everyone = overTheWire(out, &hitBytes);
        samePiece += everyone.piece == hit.piece ? 1 : 0;
        // every machine marks the wound with its own pose at that tick: the host's here
        armPose(tick, model, skin);
        const glm::vec3 marked = khy::limbPointInWorld(pieces[everyone.piece], everyone.rest, model, skin);
        worst = std::max(worst, glm::length(marked - hit.world));
        worstSeen = std::max(worstSeen, v.seenOff);
    }
    std::printf("[ limb hits ] %d claims, %d judged, %d same piece; host pose vs client up to %.2f mm, wound mark up to %.2f mm off; claim %zu bytes, "
                "judged hit %zu bytes\n",
                claims, judged, samePiece, double(worstSeen) * 1000.0, double(worst) * 1000.0, claimBytes, hitBytes);
    EXPECT_GT(claims, 150);
    EXPECT_EQ(judged, claims);
    EXPECT_EQ(samePiece, judged);
    EXPECT_LT(worstSeen, 0.005f) << "the host's pose from whole ticks against the client's drawn one";
    EXPECT_LT(worst, 0.005f);
    EXPECT_LE(claimBytes, 26u);
    EXPECT_LE(hitBytes, 12u);
}

// What the host refuses, each with its own reason.
TEST(LimbHits, TheHostRefusesAPointOffTheSkinATickItNoLongerKeepsAndAPointAwayFromTheBlow) {
    const std::vector<khy::BonePiece> pieces = armPieces();
    ASSERT_EQ(pieces.size(), 2u);
    khy::LimbPoseHistory host(8);
    glm::mat4 model(1.0f);
    std::vector<glm::mat4> skin;
    for (uint32_t tick = 0; tick <= 20; ++tick) {
        armPose(float(tick), model, skin);
        host.record(tick, model, skin);
    }
    EXPECT_FALSE(host.has(12.0f)) << "8 ticks kept: 13..20";
    EXPECT_TRUE(host.has(13.0f));
    EXPECT_TRUE(host.has(19.5f));
    EXPECT_FALSE(host.has(20.5f)) << "not yet recorded";
    armPose(18.0f, model, skin);
    const glm::vec3 middle = glm::vec3(model * glm::vec4(0.0f, 0.15f, 0.0f, 1.0f));
    const khy::LimbHit hit = khy::findLimbHit(pieces, model, skin, middle + glm::vec3(0.0f, 0.0f, 1.0f), glm::vec3(0.0f, 0.0f, -1.0f), 2.0f);
    ASSERT_GE(hit.piece, 0);
    khy::LimbHitClaim c;
    c.piece = uint8_t(hit.piece);
    c.tick = 18.0f;
    c.rest = hit.rest;
    c.seen = hit.world;
    EXPECT_TRUE(khy::judgeLimbHit(c, pieces, host).ok);

    khy::LimbHitClaim off = c; // a point 5 cm out from the arm: a hit in the air
    off.rest += glm::normalize(glm::vec3(hit.rest.x, 0.0f, hit.rest.z)) * 0.05f;
    off.seen = khy::limbPointInWorld(pieces[off.piece], off.rest, model, skin);
    khy::LimbHitVerdict v = khy::judgeLimbHit(off, pieces, host);
    EXPECT_FALSE(v.ok);
    EXPECT_STREQ(v.why, "not on the piece's skin");

    khy::LimbHitClaim old = c;
    old.tick = 10.0f;
    EXPECT_STREQ(khy::judgeLimbHit(old, pieces, host).why, "tick not kept");

    khy::LimbHitClaim none = c;
    none.piece = 9;
    EXPECT_STREQ(khy::judgeLimbHit(none, pieces, host).why, "no such piece");

    khy::LimbHitClaim elsewhere = c; // the client says it saw the point half a metre from where the arm was
    elsewhere.seen += glm::vec3(0.5f, 0.0f, 0.0f);
    v = khy::judgeLimbHit(elsewhere, pieces, host);
    EXPECT_STREQ(v.why, "away from where it was seen");
    EXPECT_NEAR(v.seenOff, 0.5f, 0.001f);

    const khy::LimbBlow wide{ hit.world + glm::vec3(0.0f, 0.4f, 1.0f), hit.world + glm::vec3(0.0f, 0.4f, -1.0f), 0.05f }; // 40 cm above it
    v = khy::judgeLimbHit(c, pieces, host, {}, &wide);
    EXPECT_STREQ(v.why, "away from the blow");
    EXPECT_NEAR(v.blowOff, 0.35f, 0.01f);
    khy::LimbHitRules loose;
    loose.blowSlack = 0.5f;
    EXPECT_TRUE(khy::judgeLimbHit(c, pieces, host, loose, &wide).ok) << "the game's own slack";
}

// ---- G1013: Kontact limbs in combat (Combatant::setSkin)

namespace {

constexpr float kStep = 1.0f / 60.0f;

// a strikes across b's arm; b's hurt boxes are the usual fat capsules round the arm's two bones, its skin the arm's pieces.
struct ArmRing {
    khy::CombatWorld world;
    khy::CombatantId a = 0, b = 0;
    std::vector<khy::BonePiece> pieces = armPieces();
    glm::mat4 model = glm::translate(glm::mat4(1.0f), glm::vec3(0.4f, 1.0f, -1.0f)); // the arm upright at x 0.4, y 1.0 .. 1.6
    std::vector<glm::mat4> skin{ glm::mat4(1.0f), glm::mat4(1.0f) };
    ArmRing() {
        a = world.add(0, khy::CombatStats::fighter());
        b = world.add(1, khy::CombatStats::fighter());
        world.get(a).place({ 0, 0, 0 }, { 0, 0, -1 });
        world.get(b).place({ 0, 0, -1 }, { 0, 0, 1 });
        khy::HurtBox upper, fore;
        upper.shape = { { 0.4f, 1.0f, -1.0f }, { 0.4f, 1.3f, -1.0f }, 0.09f };
        upper.zone = fore.zone = khy::BodyZone::Arm;
        upper.part = 3; upper.bone = 0;
        fore.shape = { { 0.4f, 1.3f, -1.0f }, { 0.4f, 1.6f, -1.0f }, 0.09f };
        fore.part = 4; fore.bone = 1;
        world.get(b).setHurtBoxes({ upper, fore });
        world.get(b).setSkin(&pieces, model, skin);
    }
    // A fist 1 cm round that crosses the arm along x at height y and depth z between two steps.
    std::vector<khy::HitEvent> swing(float y, float z) {
        khy::Combatant& c = world.get(a);
        c.setStrikeVolumes({ { { 0.2f, y, z }, { 0.22f, y, z }, 0.01f } });
        EXPECT_TRUE(c.attack(khy::AttackDesc::light()));
        for (int i = 0; i < 200 && c.state() != khy::Combatant::State::Active; ++i) world.step(kStep);
        EXPECT_EQ(c.state(), khy::Combatant::State::Active);
        c.setStrikeVolumes({ { { 0.58f, y, z }, { 0.6f, y, z }, 0.01f } });
        return world.step(kStep);
    }
};

} // namespace

// A blow through the fat hurt box but beside the thin arm misses on the skin; with the hurt boxes alone it landed in the air.
TEST(LimbHits, ABlowBesideTheArmInsideItsHurtBoxMissesTheSkin) {
    ArmRing r;
    ASSERT_EQ(r.pieces.size(), 2u);
    // 7 cm in front of the arm's middle: inside the 9 cm box, outside the arm (3.7 cm deep there) and the fist's 1 cm
    EXPECT_TRUE(r.swing(1.15f, -1.0f + 0.07f).empty());
    EXPECT_GE(r.world.skinMissedLastStep(), 1u);
    EXPECT_EQ(r.world.skinLandedLastStep(), 0u);

    ArmRing old; // the same blow on the hurt boxes alone
    old.world.setSkinHits(false);
    const std::vector<khy::HitEvent> e = old.swing(1.15f, -1.0f + 0.07f);
    ASSERT_EQ(e.size(), 1u) << "the hurt box took it";
    EXPECT_FALSE(e[0].onSkin);
    EXPECT_EQ(e[0].piece, -1);
}

// A blow through the arm lands on its skin: the upper arm's piece, the point on the skin where the fist met it, and a rest
// point that every machine puts back on the same spot.
TEST(LimbHits, ABlowThroughTheArmLandsOnItsSkin) {
    ArmRing r;
    const std::vector<khy::HitEvent> e = r.swing(1.15f, -1.0f);
    ASSERT_EQ(e.size(), 1u);
    EXPECT_TRUE(e[0].onSkin);
    ASSERT_GE(e[0].piece, 0);
    EXPECT_EQ(r.pieces[size_t(e[0].piece)].bone, 0) << "the upper arm";
    EXPECT_EQ(e[0].part, 3);
    EXPECT_EQ(e[0].zone, khy::BodyZone::Arm);
    // the arm is 4.9 cm wide (half) at that height: the fist meets its skin on the near side, not the box's 9 cm
    EXPECT_NEAR(e[0].point.x, 0.4f - 0.049f, 0.012f);
    EXPECT_GT(e[0].point.x, 0.4f - 0.09f + 0.02f) << "not on the hurt box's surface";
    EXPECT_LT(khy::limbSkinDistance(r.pieces[size_t(e[0].piece)], e[0].rest), 0.001f);
    const glm::vec3 back = khy::limbPointInWorld(r.pieces[size_t(e[0].piece)], e[0].rest, r.model, r.skin);
    EXPECT_LT(glm::length(back - e[0].point), 0.001f);
    EXPECT_EQ(r.world.skinLandedLastStep(), 1u);
    std::printf("[ limb hits ] combat: blow through the arm lands at x %.3f (skin 0.351, hurt box 0.310), piece %d\n", double(e[0].point.x), e[0].piece);
}

// A host that rewinds fighters to where a client saw them (khy/HitboxHistory.h) rewinds their skin too: the blow lands on
// the arm where it was then, and restore() puts the arm back.
TEST(LimbHits, ARewoundFighterIsHitOnItsSkinWhereItWas) {
    ArmRing r;
    khy::HitboxHistory history(8);
    history.record(1, r.world);
    // a tick later the arm (boxes and skin) is 30 cm further along x
    const glm::vec3 moved(0.3f, 0.0f, 0.0f);
    std::vector<khy::HurtBox> boxes = r.world.get(r.b).hurtBoxes();
    for (khy::HurtBox& h : boxes) { h.shape.a += moved; h.shape.b += moved; }
    r.world.get(r.b).setHurtBoxes(boxes);
    const glm::mat4 now = glm::translate(glm::mat4(1.0f), moved) * r.model;
    r.world.get(r.b).setSkin(&r.pieces, now, r.skin);
    history.record(2, r.world);

    ASSERT_TRUE(history.rewind(1.0f, r.world, r.a));
    EXPECT_LT(glm::length(glm::vec3(r.world.get(r.b).skinModel()[3]) - glm::vec3(r.model[3])), 1e-5f) << "the skin went back with the boxes";
    const std::vector<khy::HitEvent> e = r.swing(1.15f, -1.0f);
    ASSERT_EQ(e.size(), 1u);
    EXPECT_TRUE(e[0].onSkin);
    EXPECT_NEAR(e[0].point.x, 0.4f - 0.049f, 0.012f) << "on the arm where it was";
    history.restore(r.world);
    EXPECT_LT(glm::length(glm::vec3(r.world.get(r.b).skinModel()[3]) - glm::vec3(now[3])), 1e-5f) << "and back to now";

    // halfway between the ticks the skin is halfway too
    ASSERT_TRUE(history.rewind(1.5f, r.world, r.a));
    EXPECT_NEAR(r.world.get(r.b).skinModel()[3].x, r.model[3].x + 0.15f, 1e-4f);
    history.restore(r.world);
}
