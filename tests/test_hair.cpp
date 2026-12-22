#include "khy/Cloth.h"
#include "khy/Hair.h"
#include "khy/HairCards.h"
#include "khy/HairRenderer.h"
#include "khy/HairStrands.h"
#include "khy/ShadowMap.h"
#include "khy/RigidWorld.h"

#include <glm/gtc/matrix_transform.hpp>
#include <gtest/gtest.h>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <memory>
#include <vector>

namespace {

struct Head {
    khy::RigidWorld world;
    khy::RigidWorld::BodyId body{};
    khy::RigidWorld::HairId hair = 0;
    khy::HairDesc desc;
    glm::vec3 neck{0.0f, 1.5f, 0.0f}, centre{0.0f, 1.62f, 0.0f};
    static constexpr float kRadius = 0.1f;

    explicit Head(const char* style, int guides) : world([] {
        khy::RigidWorld::Settings s;
        s.threads = 0;
        return s;
    }()) {
        khy::RigidWorld::BodyDesc b;
        b.shape = khy::RigidWorld::Shape::Sphere;
        b.motion = khy::RigidWorld::Motion::Kinematic;
        b.clothOnly = true;
        b.radius = kRadius;
        b.position = centre;
        body = world.add(b);
        desc.style = khy::hairStyle(style);
        khy::hairScalp(desc, centre, kRadius, guides);
        hair = world.addHair(desc);
    }
    // Turns and nods about the neck; returns the head's matrix.
    glm::mat4 move(float t, float dt) {
        const glm::quat q = glm::angleAxis(0.9f * std::sin(t * 2.5f), glm::vec3(0, 1, 0)) * glm::angleAxis(0.3f * std::sin(t * 1.7f), glm::vec3(1, 0, 0));
        const glm::mat4 m = glm::translate(glm::mat4(1.0f), neck) * glm::mat4_cast(q) * glm::translate(glm::mat4(1.0f), -neck);
        world.moveKinematic(body, glm::vec3(m * glm::vec4(centre, 1.0f)), q, dt);
        world.setHairJoint(hair, m);
        return m;
    }
};

} // namespace

TEST(Hair, ScalpPutsRootsOnTheHeadAwayFromTheFace) {
    khy::HairDesc d;
    khy::hairScalp(d, glm::vec3(0.0f, 1.6f, 0.0f), 0.1f, 200);
    ASSERT_EQ(d.roots.size(), 200u);
    for (size_t i = 0; i < d.roots.size(); ++i) {
        EXPECT_NEAR(glm::length(d.roots[i] - glm::vec3(0.0f, 1.6f, 0.0f)), 0.1f, 1e-4f);
        const glm::vec3 dir = d.directions[i];
        const float fromUp = std::acos(std::clamp(dir.y, -1.0f, 1.0f));
        EXPECT_FALSE(dir.z > 0.25f && fromUp > 1.0f) << "root " << i << " is on the face";
    }
}

TEST(Hair, StaysOutOfATurningHeadAndDoesNotStretch) {
    Head h("long", 160);
    const int per = khy::hairStrandVertices(h.desc.style);
    const std::vector<glm::vec3> rest = khy::hairRestPose(h.desc);
    std::vector<glm::vec3> p;
    float t = 0.0f;
    int worstInside = 0;
    float worstStretch = 0.0f;
    for (int f = 0; f < 300; ++f) {
        t += 1.0f / 60.0f;
        const glm::mat4 m = h.move(t, 1.0f / 60.0f);
        h.world.setWind(glm::vec3(3.0f, 0.0f, 0.0f));
        h.world.step(1.0f / 60.0f);
        ASSERT_TRUE(h.world.hairPositions(h.hair, p));
        ASSERT_EQ(p.size(), rest.size());
        const glm::vec3 c = glm::vec3(m * glm::vec4(h.centre, 1.0f));
        int inside = 0;
        for (const glm::vec3& v : p) {
            ASSERT_TRUE(std::isfinite(v.x + v.y + v.z));
            if (glm::length(v - c) < Head::kRadius - 0.002f) ++inside;
        }
        worstInside = std::max(worstInside, inside);
        for (size_t g = 0; g < rest.size() / size_t(per); ++g) {
            float now = 0.0f, was = 0.0f;
            for (int k = 1; k + 1 < per; ++k) {
                now += glm::length(p[g * size_t(per) + size_t(k + 1)] - p[g * size_t(per) + size_t(k)]);
                was += glm::length(rest[g * size_t(per) + size_t(k + 1)] - rest[g * size_t(per) + size_t(k)]);
            }
            worstStretch = std::max(worstStretch, now / was);
        }
    }
    EXPECT_EQ(worstInside, 0) << "guide vertices inside the head";
    EXPECT_LT(worstStretch, 1.12f);
    const khy::HairStats st = h.world.hairStats(h.hair);
    EXPECT_EQ(st.guides, 160u);
    EXPECT_EQ(st.vertices, uint32_t(160 * per));
}

TEST(Hair, WindBlowsItDownwind) {
    auto meanTipX = [](float wind) {
        Head h("long", 64);
        const int per = khy::hairStrandVertices(h.desc.style);
        for (int f = 0; f < 180; ++f) {
            h.world.setWind(glm::vec3(wind, 0.0f, 0.0f));
            h.world.step(1.0f / 60.0f);
        }
        std::vector<glm::vec3> p;
        h.world.hairPositions(h.hair, p);
        float x = 0.0f;
        for (size_t i = size_t(per) - 1; i < p.size(); i += size_t(per)) x += p[i].x;
        const size_t strands = p.size() / size_t(per);
        return x / static_cast<float>(strands);
    };
    EXPECT_GT(meanTipX(6.0f), meanTipX(0.0f) + 0.03f);
}

TEST(Hair, StrandsFollowTheirGuides) {
    Head h("wavy", 60);
    h.desc.style.hairsPerGuide = 8;
    h.desc.style.hairsPerCm2 = 0.0f; // per guide, not per cm2 of scalp
    khy::HairStrands strands;
    strands.build(h.desc);
    EXPECT_EQ(strands.hairs(), 60u * 8u);
    for (int f = 0; f < 60; ++f) h.world.step(1.0f / 60.0f);
    std::vector<glm::vec3> p;
    h.world.hairPositions(h.hair, p);
    std::vector<khy::Vertex> v;
    std::vector<uint32_t> idx;
    strands.ribbons(p, glm::mat4(1.0f), glm::vec3(0.0f, 1.6f, 2.0f), 0.001f, v, idx);
    ASSERT_EQ(v.size(), strands.hairs() * size_t(strands.pointsPerHair()) * 2u);
    ASSERT_EQ(idx.size(), strands.hairs() * size_t(strands.pointsPerHair() - 1) * 6u);
    // Every drawn point is near its head of hair (no stray vertices).
    for (const khy::Vertex& x : v) {
        ASSERT_TRUE(std::isfinite(x.position.x + x.position.y + x.position.z));
        EXPECT_LT(glm::length(x.position - h.centre), 0.1f + h.desc.style.length * 1.2f);
    }
}

// G820: on the GL tier the ribbons are drawn by the lit mesh shader, which wants a surface normal facing the camera and
// reads uv as glow; the roots are darker as hair.frag makes them.
TEST(Hair, GlTierRibbonsFaceTheCameraWithNoGlow) {
    Head h("wavy", 60);
    h.desc.style.hairsPerGuide = 4;
    h.desc.style.hairsPerCm2 = 0.0f;
    khy::HairStrands strands;
    strands.build(h.desc);
    for (int f = 0; f < 30; ++f) h.world.step(1.0f / 60.0f);
    std::vector<glm::vec3> p;
    h.world.hairPositions(h.hair, p);
    std::vector<khy::Vertex> v;
    std::vector<uint32_t> idx;
    const glm::vec3 camera(0.0f, 1.6f, 2.0f);
    strands.ribbons(p, glm::mat4(1.0f), camera, 0.001f, v, idx);
    ASSERT_FALSE(v.empty());
    const std::vector<khy::Vertex> before = v;
    khy::HairRenderer::glRibbonLook(v, camera);
    ASSERT_EQ(v.size(), before.size());
    for (size_t i = 0; i < v.size(); ++i) {
        ASSERT_NEAR(glm::length(v[i].normal), 1.0f, 1e-3f);
        EXPECT_GT(glm::dot(v[i].normal, camera - v[i].position), 0.0f); // the side the camera sees
        EXPECT_EQ(v[i].uv, glm::vec2(0.0f));                            // no glow
        EXPECT_EQ(v[i].position, before[i].position);
        // Darker at the root (s 0: 0.45 of the light), as at the tip (s 1: unchanged).
        const float s = before[i].uv.y;
        if (s <= 0.0f) {
            EXPECT_LT(v[i].color.r, before[i].color.r + 1e-6f);
        }
        if (s >= 1.0f) {
            EXPECT_NEAR(v[i].color.r, before[i].color.r, 1e-5f);
        }
    }
}

TEST(Hair, RemovingHairLeavesNoBodies) {
    Head h("short", 200); // more than one part
    EXPECT_EQ(h.world.hairCount(), 1u);
    EXPECT_EQ(h.world.clothCount(), 0u);
    const size_t bodies = h.world.bodyCount();
    h.world.removeHair(h.hair);
    EXPECT_EQ(h.world.hairCount(), 0u);
    EXPECT_EQ(h.world.bodyCount(), bodies);
    std::vector<glm::vec3> p;
    EXPECT_FALSE(h.world.hairPositions(h.hair, p));
}

namespace {

// Every guide's length now over its length at rest (follicle to tip): the most.
float mostStretched(const std::vector<glm::vec3>& p, const std::vector<glm::vec3>& rest, int per) {
    float worst = 0.0f;
    for (size_t g = 0; g < rest.size() / size_t(per); ++g) {
        float now = 0.0f, was = 0.0f;
        for (int k = 1; k + 1 < per; ++k) {
            now += glm::length(p[g * size_t(per) + size_t(k + 1)] - p[g * size_t(per) + size_t(k)]);
            was += glm::length(rest[g * size_t(per) + size_t(k + 1)] - rest[g * size_t(per) + size_t(k)]);
        }
        worst = std::max(worst, now / was);
    }
    return worst;
}

} // namespace

TEST(Hair, TypesGoFromStraightToTightCoils) {
    // Andre Walker's chart: 1 straight, 2 wavy, 3 and 4
    // coiled (drawn), tighter and shrinking more from 3A to 4C.
    for (const char* n : { "1a", "1b" }) EXPECT_EQ(khy::hairStyle(n).curl + khy::hairStyle(n).coil, 0.0f) << n;
    for (const char* n : { "2a", "2b", "2c" }) {
        // Waves drawn in one plane round straight guides (held in the guides
        // they never came to rest).
        EXPECT_GT(khy::hairStyle(n).coil, 0.0f) << n;
        EXPECT_EQ(khy::hairStyle(n).curl, 0.0f) << n;
        EXPECT_FALSE(khy::hairStyle(n).helix) << n;
    }
    const char* coiled[] = { "3a", "3b", "3c", "4a", "4b", "4c" };
    for (int i = 0; i < 6; ++i) {
        const khy::HairStyle s = khy::hairStyle(coiled[i]);
        EXPECT_EQ(s.name, coiled[i]);
        EXPECT_GT(s.coil, 0.0f);
        if (i == 0) continue;
        const khy::HairStyle was = khy::hairStyle(coiled[i - 1]);
        EXPECT_LE(s.coilRadius, was.coilRadius) << coiled[i];
        EXPECT_GE(s.coil, was.coil) << coiled[i];
        EXPECT_GE(s.shrinkage, was.shrinkage) << coiled[i];
    }
    EXPECT_NEAR(khy::hairStyle("4c").shrinkage, 0.75f, 1e-6f);
    EXPECT_GT(khy::hairStyle("4b").zigzag, 0.9f); // Z-shaped bends
}

TEST(Hair, EveryTypeAndHairstyleStaysOnATurningHead) {
    std::vector<std::string> names = khy::hairStyleNames();
    for (const std::string& n : khy::hairstyleNames()) names.push_back(n);
    for (const std::string& name : names) {
        khy::RigidWorld::Settings set;
        set.threads = 0;
        khy::RigidWorld world(set);
        const glm::vec3 neck(0.0f, 1.5f, 0.0f), centre(0.0f, 1.62f, 0.0f);
        khy::RigidWorld::BodyDesc b;
        b.shape = khy::RigidWorld::Shape::Sphere;
        b.motion = khy::RigidWorld::Motion::Kinematic;
        b.clothOnly = true;
        b.radius = 0.1f;
        b.position = centre;
        const auto body = world.add(b);
        khy::HairDesc d;
        ASSERT_TRUE(khy::hairstyleOnHead(d, name, centre, 0.1f, 120)) << name;
        const auto hair = world.addHair(d);
        const std::vector<glm::vec3> rest = khy::hairRestPose(d);
        // The rest pose is clear of the head.
        for (const glm::vec3& v : rest) EXPECT_GE(glm::length(v - centre), 0.1f - 1e-4f) << name;
        khy::HairStrands strands;
        d.style.hairsPerGuide = 4;
        d.style.hairsPerCm2 = 0.0f;
        strands.build(d);
        std::vector<glm::vec3> p;
        std::vector<khy::Vertex> v;
        std::vector<uint32_t> idx;
        int inside = 0;
        float drawnInside = 0.0f, far = 0.0f;
        for (int f = 0; f < 150; ++f) {
            const float t = float(f) / 60.0f;
            const glm::quat q = glm::angleAxis(0.9f * std::sin(t * 2.5f), glm::vec3(0, 1, 0)) * glm::angleAxis(0.3f * std::sin(t * 1.7f), glm::vec3(1, 0, 0));
            const glm::mat4 m = glm::translate(glm::mat4(1.0f), neck) * glm::mat4_cast(q) * glm::translate(glm::mat4(1.0f), -neck);
            world.moveKinematic(body, glm::vec3(m * glm::vec4(centre, 1.0f)), q, 1.0f / 60.0f);
            world.setHairJoint(hair, m);
            world.step(1.0f / 60.0f);
            ASSERT_TRUE(world.hairPositions(hair, p));
            const glm::vec3 c = glm::vec3(m * glm::vec4(centre, 1.0f));
            for (const glm::vec3& x : p) {
                ASSERT_TRUE(std::isfinite(x.x + x.y + x.z)) << name;
                if (glm::length(x - c) < 0.1f - 0.002f) ++inside;
            }
            if (f % 50 == 49) {
                strands.ribbons(p, m, c + glm::vec3(0.0f, 0.0f, 2.0f), 0.001f, v, idx);
                for (const khy::Vertex& x : v) {
                    ASSERT_TRUE(std::isfinite(x.position.x + x.position.y + x.position.z)) << name;
                    drawnInside = std::max(drawnInside, 0.1f - glm::length(x.position - c));
                    far = std::max(far, glm::length(x.position - c));
                }
            }
        }
        EXPECT_EQ(inside, 0) << name << ": guide vertices inside the head";
        EXPECT_LT(drawnInside, 0.001f) << name << ": drawn hairs inside the head";
        EXPECT_LT(far, 0.1f + d.style.length * 1.3f + 0.03f) << name << ": stray drawn hairs";
    }
}

TEST(Hair, CoilsSpringBackAndUnwindWhenPulled) {
    // A quick drop of the head pulls 3B ringlets out; they spring back.
    auto run = [](const char* style, float& most, float& after) {
        Head h(style, 80);
        const int per = khy::hairStrandVertices(h.desc.style);
        const std::vector<glm::vec3> rest = khy::hairRestPose(h.desc);
        std::vector<glm::vec3> p;
        most = 0.0f;
        for (int f = 0; f < 240; ++f) {
            const float t = float(f) / 60.0f;
            // Up, then yanked down fast, then still.
            const float y = t < 0.5f ? 0.0f : (t < 0.6f ? 0.3f * (t - 0.5f) / 0.1f : (t < 0.7f ? 0.3f - 0.6f * (t - 0.6f) / 0.1f : -0.3f));
            const glm::vec3 next = h.centre + glm::vec3(0.0f, y, 0.0f);
            h.world.moveKinematic(h.body, next, glm::quat(1, 0, 0, 0), 1.0f / 60.0f);
            h.world.setHairJoint(h.hair, glm::translate(glm::mat4(1.0f), next - h.centre));
            h.world.step(1.0f / 60.0f);
            h.world.hairPositions(h.hair, p);
            // Moved with the head, so compare lengths only.
            most = std::max(most, mostStretched(p, rest, per));
        }
        after = mostStretched(p, rest, per);
    };
    float coilMost, coilAfter, longMost, longAfter;
    run("3b", coilMost, coilAfter);
    run("long", longMost, longAfter);
    EXPECT_GT(coilMost, longMost + 0.12f); // the coils were pulled out, far more than straight hair
    EXPECT_LT(coilAfter, 1.1f);            // and sprang back
    EXPECT_LT(longMost, 1.2f);

    // Drawn, a coil unwinds as its guide is pulled: at full stretch it is
    // straight when nothing holds it (coilHold 0) ...
    khy::HairStyle s = khy::hairStyle("4c");
    s.coilHold = 0.0f;
    khy::HairStrands::Hair hair;
    hair.coilTurns = 10.0f;
    const glm::vec3 t(0, -1, 0);
    const float atRest = glm::length(khy::HairStrands::coilOffset(s, hair, 0.5f, t, glm::vec4(1, 0, 0, 1.0f)));
    const float half = glm::length(khy::HairStrands::coilOffset(s, hair, 0.5f, t, glm::vec4(1, 0, 0, 2.0f)));
    const float straight = glm::length(khy::HairStrands::coilOffset(s, hair, 0.5f, t, glm::vec4(1, 0, 0, 1.0f / (1.0f - s.shrinkage))));
    EXPECT_GT(atRest, 0.3f * s.coilRadius);
    EXPECT_LT(half, atRest * 1.01f + 1e-6f);
    EXPECT_LT(straight, 1e-5f);
    // ... and keeps the style's share of it otherwise, so a strand the
    // solver stretches for a moment doesn't draw as a spike (an afro).
    s.coilHold = khy::hairStyle("4c").coilHold;
    ASSERT_GT(s.coilHold, 0.0f);
    const float held = glm::length(khy::HairStrands::coilOffset(s, hair, 0.5f, t, glm::vec4(1, 0, 0, 1.0f / (1.0f - s.shrinkage))));
    EXPECT_NEAR(held, s.coilHold * atRest, 0.02f * atRest);
}

TEST(Hair, TiedHairGathersToItsTies) {
    khy::HairDesc d;
    const glm::vec3 c(0.0f, 1.6f, 0.0f);
    ASSERT_TRUE(khy::hairstyleOnHead(d, "puff", c, 0.1f, 200));
    ASSERT_EQ(d.ties.size(), 1u);
    const int per = khy::hairStrandVertices(d.style);
    std::vector<glm::vec3> rest = khy::hairRestPose(d);
    // Every tip is out beyond the tie, above the head: a ball on top.
    for (size_t g = 0; g < d.roots.size(); ++g) {
        const glm::vec3 tip = rest[g * size_t(per) + size_t(per - 1)];
        EXPECT_GT(tip.y, c.y + 0.05f) << "strand " << g;
    }
    ASSERT_TRUE(khy::hairstyleOnHead(d, "bantu knots", c, 0.1f, 200));
    EXPECT_EQ(d.ties.size(), 7u);
    rest = khy::hairRestPose(d);
    for (size_t g = 0; g < d.roots.size(); ++g) {
        const glm::vec3 tip = rest[g * size_t(per) + size_t(per - 1)];
        float nearest = 1e9f; // in knot sizes
        for (const khy::HairDesc::Tie& t : d.ties) nearest = std::min(nearest, glm::distance(tip, t.at) / t.size);
        EXPECT_LT(nearest, 1.5f) << "strand " << g << " ends away from every knot";
    }
}

// Braids, twists and locs: every drawn hair stays inside its braid's width,
// the strands really cross (a three-strand braid's hairs go from one side to
// the other), the shader's tangent matches the offset's change, and
// cornrows stay on the scalp as the head turns.
TEST(Hair, BraidsStayPlaitedAndCornrowsOnTheScalp) {
    for (int strands = 1; strands <= 3; ++strands) {
        const float width = 0.004f, turns = 10.0f;
        float sideMin = 1.0f, sideMax = -1.0f;
        for (int k = 0; k < 40; ++k) {
            const glm::vec2 rope(float(k % 8) / 7.0f, float(k) * 2.4f);
            const float phase = glm::two_pi<float>() * float(k % strands) / float(strands);
            for (int i = 0; i <= 200; ++i) {
                const float s = float(i) / 200.0f;
                glm::vec3 change;
                const glm::vec3 o = khy::HairStrands::plaitOffset(strands, width, turns, phase, rope, s, &change);
                EXPECT_LE(glm::length(o), width * 1.001f) << strands;
                if (rope.x == 0.0f) {
                    sideMin = std::min(sideMin, o.x);
                    sideMax = std::max(sideMax, o.x);
                }
                if (s > 0.01f && s < 0.9f) { // (the taper at the tip isn't in the change)
                    const float h = 1e-3f;
                    const glm::vec3 next = khy::HairStrands::plaitOffset(strands, width, turns, phase, rope, s + h);
                    const glm::vec3 last = khy::HairStrands::plaitOffset(strands, width, turns, phase, rope, s - h);
                    EXPECT_NEAR(glm::length((next - last) / (2.0f * h) - change), 0.0f, 0.02f * glm::length(change) + 1e-4f) << strands;
                }
            }
        }
        if (strands > 1) {
            EXPECT_GT(sideMax - sideMin, 0.9f * width) << strands << ": strands don't cross";
        }
    }

    khy::RigidWorld::Settings set;
    set.threads = 0;
    khy::RigidWorld world(set);
    const glm::vec3 neck(0.0f, 1.5f, 0.0f), centre(0.0f, 1.62f, 0.0f);
    khy::RigidWorld::BodyDesc b;
    b.shape = khy::RigidWorld::Shape::Sphere;
    b.motion = khy::RigidWorld::Motion::Kinematic;
    b.clothOnly = true;
    b.radius = 0.1f;
    b.position = centre;
    const auto body = world.add(b);
    khy::HairDesc d;
    ASSERT_TRUE(khy::hairstyleOnHead(d, "cornrows", centre, 0.1f, 160));
    EXPECT_GE(d.roots.size(), 6u);
    const auto hair = world.addHair(d);
    const size_t per = size_t(khy::hairStrandVertices(d.style));
    // The part of each row along the scalp (to the nape, then the tail
    // hangs: where it leaves the scalp may lift).
    const float lying = 0.1f + 3.0f * d.style.thickness;
    const std::vector<glm::vec3> rest = khy::hairRestPose(d);
    std::vector<bool> onScalp;
    for (size_t i = 0; i < rest.size(); ++i) {
        const size_t later = std::min(i + 3, (i / per + 1) * per - 1);
        onScalp.push_back(glm::length(rest[i] - centre) < lying && glm::length(rest[later] - centre) < lying);
    }
    size_t rowPoints = 0;
    for (size_t i = 0; i < onScalp.size(); ++i) rowPoints += onScalp[i] && i % per >= 2 ? 1 : 0;
    EXPECT_GT(rowPoints, onScalp.size() / 2) << "cornrows mostly lie on the scalp";
    std::vector<glm::vec3> p;
    float lifted = 0.0f;
    for (int f = 0; f < 180; ++f) {
        const float t = float(f) / 60.0f;
        const glm::quat q = glm::angleAxis(0.9f * std::sin(t * 2.5f), glm::vec3(0, 1, 0)) * glm::angleAxis(0.3f * std::sin(t * 1.7f), glm::vec3(1, 0, 0));
        const glm::mat4 m = glm::translate(glm::mat4(1.0f), neck) * glm::mat4_cast(q) * glm::translate(glm::mat4(1.0f), -neck);
        world.moveKinematic(body, glm::vec3(m * glm::vec4(centre, 1.0f)), q, 1.0f / 60.0f);
        world.setHairJoint(hair, m);
        world.step(1.0f / 60.0f);
        ASSERT_TRUE(world.hairPositions(hair, p));
        const glm::vec3 c = glm::vec3(m * glm::vec4(centre, 1.0f));
        for (size_t i = 0; i < p.size() && i < onScalp.size(); ++i)
            if (onScalp[i]) lifted = std::max(lifted, glm::length(p[i] - c) - 0.1f);
    }
    EXPECT_LT(lifted, 0.012f) << "cornrows came off the scalp";
}

// setHairMotion: solid hair turns with the head exactly as styled and
// costs nothing to simulate; in between it stays closer to its style than
// natural hair; back to natural, it swings again.
TEST(Hair, MotionGoesFromNaturalToSolid) {
    // Cost is counted in solver iterations, not milliseconds: a shared CI
    // machine made the timing comparison fail now and then.
    auto run = [](float motion, float& drift, uint32_t& iterations) {
        khy::RigidWorld::Settings set;
        set.threads = 0;
        khy::RigidWorld world(set);
        const glm::vec3 neck(0.0f, 1.5f, 0.0f), centre(0.0f, 1.62f, 0.0f);
        khy::RigidWorld::BodyDesc b;
        b.shape = khy::RigidWorld::Shape::Sphere;
        b.motion = khy::RigidWorld::Motion::Kinematic;
        b.clothOnly = true;
        b.radius = 0.1f;
        b.position = centre;
        const auto body = world.add(b);
        khy::HairDesc d;
        d.style = khy::hairStyle("long");
        khy::hairScalp(d, centre, 0.1f, 200);
        const auto hair = world.addHair(d);
        world.setHairMotion(hair, motion);
        EXPECT_FLOAT_EQ(world.hairMotion(hair), motion);
        const std::vector<glm::vec3> rest = khy::hairRestPose(d);
        std::vector<glm::vec3> p;
        drift = 0.0f;
        iterations = world.hairStats(hair).iterations;
        for (int f = 0; f < 120; ++f) {
            const float t = float(f) / 60.0f;
            const glm::quat q = glm::angleAxis(0.9f * std::sin(t * 2.5f), glm::vec3(0, 1, 0));
            const glm::mat4 m = glm::translate(glm::mat4(1.0f), neck) * glm::mat4_cast(q) * glm::translate(glm::mat4(1.0f), -neck);
            world.moveKinematic(body, glm::vec3(m * glm::vec4(centre, 1.0f)), q, 1.0f / 60.0f);
            world.setHairJoint(hair, m);
            world.step(1.0f / 60.0f);
            ASSERT_TRUE(world.hairPositions(hair, p));
            ASSERT_EQ(p.size(), rest.size());
            for (size_t i = 0; i < p.size(); ++i) drift = std::max(drift, glm::distance(p[i], glm::vec3(m * glm::vec4(rest[i], 1.0f))));
        }
    };
    float solid, half, natural;
    uint32_t solidIt, halfIt, naturalIt;
    run(0.0f, solid, solidIt);
    run(0.4f, half, halfIt);
    run(1.0f, natural, naturalIt);
    EXPECT_LT(solid, 1e-4f) << "solid hair is where the style has it";
    EXPECT_LT(half, natural * 0.8f) << "less motion: closer to the style";
    EXPECT_GT(natural, 0.05f) << "natural hair swings";
    EXPECT_EQ(solidIt, 0u) << "solid hair is not solved at all";
    EXPECT_GT(naturalIt, 0u);
    EXPECT_LT(halfIt, naturalIt) << "less motion: fewer solver iterations";
}

// Solid hair is out of the world: wind (or anything else that wakes the
// cloth) must leave it be. Jolt stepped it woken there without it being
// in the broad phase, and crashed (the demo's Hair scene, set to solid).
TEST(Hair, SolidHairInWindIsLeftAlone) {
    khy::RigidWorld::Settings set;
    set.threads = 2;
    khy::RigidWorld world(set);
    const glm::vec3 centre(0.0f, 1.62f, 0.0f);
    khy::HairDesc d;
    d.style = khy::hairStyle("long");
    khy::hairScalp(d, centre, 0.1f, 200);
    const auto hair = world.addHair(d);
    world.setHairMotion(hair, 0.0f);
    for (int f = 0; f < 60; ++f) {
        world.setWind(glm::vec3(std::sin(float(f)), 0.0f, 3.0f)); // a new wind every step
        world.setHairJoint(hair, glm::mat4(1.0f));
        world.step(1.0f / 60.0f);
    }
    world.setHairMotion(hair, 1.0f);
    for (int f = 0; f < 30; ++f) world.step(1.0f / 60.0f);
    std::vector<glm::vec3> p;
    ASSERT_TRUE(world.hairPositions(hair, p));
    for (const glm::vec3& v : p) ASSERT_TRUE(std::isfinite(v.x + v.y + v.z));
}

// Long hair falling onto a sheet held up by its corners (a cape's back, a
// hood): kept out of Full cloth (HairDesc::onCloth), the strands lie on it;
// without, they fall through it.
TEST(Hair, LiesOnClothInsteadOfThroughIt) {
    auto segmentsThroughSheet = [](bool onCloth) {
        khy::RigidWorld::Settings s;
        s.threads = 0;
        khy::RigidWorld w(s);
        // The head starts high, its hair hanging clear of the sheet, and
        // comes down in a second to 27 cm over it: the hair falls on it.
        const glm::vec3 centre(0.0f, 2.4f, 0.0f), end(0.0f, 1.62f, 0.0f);
        khy::RigidWorld::BodyDesc b;
        b.shape = khy::RigidWorld::Shape::Sphere;
        b.motion = khy::RigidWorld::Motion::Kinematic;
        b.clothOnly = true;
        b.radius = 0.1f;
        b.position = centre;
        const auto head = w.add(b);
        khy::ClothDesc sheet;
        sheet.mesh = khy::clothGrid(glm::vec3(0.0f, 1.25f, 0.0f), 1.0f, 1.0f, 24, 24, glm::vec3(1, 0, 0), glm::vec3(0, 0, 1));
        sheet.fabric = khy::clothFabric("canvas");
        for (int c : { 0, 23 })
            for (int r : { 0, 23 }) sheet.pinned.push_back(khy::clothGridIndex(sheet.mesh, c, r));
        const auto cloth = w.addCloth(sheet);
        khy::HairDesc d;
        d.style = khy::hairStyle("long");
        d.onCloth = onCloth;
        khy::hairScalp(d, centre, 0.1f, 120);
        const auto hair = w.addHair(d);
        for (int i = 0; i < 240; ++i) {
            const float k = std::min(1.0f, float(i) / 60.0f);
            const glm::vec3 at = glm::mix(centre, end, k);
            w.moveKinematic(head, at, glm::quat(1, 0, 0, 0), 1.0f / 60.0f);
            w.setHairJoint(hair, glm::translate(glm::mat4(1.0f), at - centre));
            w.step(1.0f / 60.0f);
        }
        std::vector<glm::vec3> hp, cp;
        w.hairPositions(hair, hp);
        w.clothPositions(cloth, cp);
        // Strand segments through the sheet's triangles (hair starts all above it).
        auto crossesTriangle = [](const glm::vec3& p, const glm::vec3& q, const glm::vec3& t0, const glm::vec3& t1, const glm::vec3& t2) {
            const glm::vec3 dir = q - p, e1 = t1 - t0, e2 = t2 - t0, h = glm::cross(dir, e2);
            const float det = glm::dot(e1, h);
            if (std::fabs(det) < 1e-12f) return false;
            const glm::vec3 sa = p - t0;
            const float u = glm::dot(sa, h) / det;
            if (u < 0.0f || u > 1.0f) return false;
            const glm::vec3 qv = glm::cross(sa, e1);
            const float v = glm::dot(dir, qv) / det;
            if (v < 0.0f || u + v > 1.0f) return false;
            const float t = glm::dot(e2, qv) / det;
            return t > 0.0f && t < 1.0f;
        };
        const int per = khy::hairStrandVertices(d.style);
        int under = 0;
        for (size_t i = 0; i + 1 < hp.size(); ++i) {
            if (int((i + 1) % size_t(per)) == 0 || int(i % size_t(per)) < 1) continue; // (not from one strand to the next, nor the root's segment)
            for (size_t t = 0; t + 2 < sheet.mesh.indices.size(); t += 3)
                if (crossesTriangle(hp[i], hp[i + 1], cp[sheet.mesh.indices[t]], cp[sheet.mesh.indices[t + 1]], cp[sheet.mesh.indices[t + 2]])) ++under;
        }
        return under;
    };
    const int kept = segmentsThroughSheet(true), free = segmentsThroughSheet(false);
    std::printf("strand segments through the sheet: %d kept out of cloth, %d not\n", kept, free);
    EXPECT_GT(free, 20) << "the test should make hair go through the sheet when nothing stops it";
    EXPECT_LT(kept * 10, free);
}

// HairStyle::volume: guides that crowd together are pushed apart, so a
// head of long hair keeps more body (its strands' tips spread wider).
// cohesion: neighbouring guides move together. Both off by default.
TEST(Hair, VolumeKeepsStrandsApart) {
    auto spread = [](float volume, float cohesion) {
        Head h("long", 160);
        h.world.removeHair(h.hair);
        h.desc.style.volume = volume;
        h.desc.style.cohesion = cohesion;
        h.hair = h.world.addHair(h.desc);
        float t = 0.0f;
        for (int i = 0; i < 180; ++i, t += 1.0f / 60.0f) {
            h.move(t, 1.0f / 60.0f);
            h.world.step(1.0f / 60.0f);
        }
        std::vector<glm::vec3> p;
        h.world.hairPositions(h.hair, p);
        const int per = khy::hairStrandVertices(h.desc.style);
        // Mean distance of each tip from the tips' centre, across (x, z).
        glm::vec3 c(0.0f);
        int n = 0;
        for (size_t i = size_t(per - 1); i < p.size(); i += size_t(per), ++n) c += p[i];
        c /= float(n);
        float d = 0.0f;
        for (size_t i = size_t(per - 1); i < p.size(); i += size_t(per)) d += glm::length(glm::vec2(p[i].x - c.x, p[i].z - c.z));
        for (const glm::vec3& v : p) EXPECT_TRUE(std::isfinite(v.x) && std::isfinite(v.y) && std::isfinite(v.z));
        return d / float(n);
    };
    const float none = spread(0.0f, 0.0f), full = spread(1.0f, 0.0f), both = spread(1.0f, 1.0f);
    std::printf("tips' spread: %.3f m plain, %.3f m with volume, %.3f m with volume and cohesion\n", static_cast<double>(none), static_cast<double>(full), static_cast<double>(both));
    EXPECT_GT(full, none * 1.05f) << "volume should spread the hair";
    EXPECT_GT(both, none);
}

TEST(Hair, DrawnHairsFillTheScalpWhateverTheGuides) {
    // Per cm2 of scalp: about as many drawn hairs with few guides as with
    // many (types 1 and 2 looked bald at 32 a guide on 160 guides).
    auto count = [](int guides) {
        khy::HairDesc d;
        d.style = khy::hairStyle("1a");
        khy::hairScalp(d, glm::vec3(0.0f), 0.1f, guides);
        khy::HairStrands strands;
        strands.build(d);
        return float(strands.hairs());
    };
    const float few = count(120), many = count(400);
    EXPECT_GT(few, 15000.0f);
    EXPECT_NEAR(few / many, 1.0f, 0.2f);
}

TEST(Hair, DrawnHairsBlendBetweenNeighbouringGuides) {
    // Skinned to up to three guides: hairs between clumps follow several,
    // weights in 0..1, and each hair still grows where its disc put it.
    khy::HairDesc d;
    d.style = khy::hairStyle("2a");
    khy::hairScalp(d, glm::vec3(0.0f), 0.1f, 160);
    khy::HairStrands strands;
    strands.build(d);
    size_t blended = 0, three = 0;
    for (const khy::HairStrands::Hair& h : strands.list()) {
        EXPECT_GE(h.blend, 0.0f);
        EXPECT_GE(h.blend2, 0.0f);
        EXPECT_LE(h.blend + h.blend2, 1.0f + 1e-5f);
        if (h.blend > 0.05f) ++blended;
        if (h.blend2 > 0.05f) ++three;
        EXPECT_LT(glm::length(h.offset), 0.05f);
    }
    EXPECT_GT(blended, strands.hairs() / 5);
    EXPECT_GT(three, 0u);
    // One guide only: the old way.
    d.style.guidesPerHair = 1;
    strands.build(d);
    for (const khy::HairStrands::Hair& h : strands.list()) EXPECT_EQ(h.blend + h.blend2, 0.0f);
}

TEST(Hair, LiftKeepsDrawnHairOffTheScalpPastTheRoot) {
    const glm::vec4 sphere(0.0f, 0.0f, 0.0f, 0.1f);
    const glm::vec3 onScalp(0.0f, 0.1f, 0.0f);
    // The root stays on the scalp; a little way along, the hair is lifted.
    EXPECT_NEAR(glm::length(khy::HairStrands::keepOffHead(onScalp, sphere, 0.01f, 0.4f, 0.0f)), 0.1f, 1e-5f);
    EXPECT_NEAR(glm::length(khy::HairStrands::keepOffHead(onScalp, sphere, 0.01f, 0.4f, 0.5f)), 0.11f, 1e-5f);
    // Already further out: left alone.
    EXPECT_EQ(khy::HairStrands::keepOffHead(glm::vec3(0.0f, 0.3f, 0.0f), sphere, 0.01f, 0.4f, 0.5f), glm::vec3(0.0f, 0.3f, 0.0f));
    // Volume lifts it further.
    khy::HairDesc d;
    d.style = khy::hairStyle("1a");
    khy::hairScalp(d, glm::vec3(0.0f), 0.1f, 60);
    khy::HairStrands strands;
    strands.build(d);
    const float plain = strands.drawnLift();
    strands.setVolume(1.0f);
    EXPECT_GT(strands.drawnLift(), plain + 0.02f);
    EXPECT_LT(strands.drawnClump(), 0.0f); // and the tips fan out
}

TEST(Hair, LongHairIsHeldOffTheFace) {
    khy::HairDesc d;
    const glm::vec3 centre(0.0f), front(0.0f, 0.0f, 1.0f);
    ASSERT_TRUE(khy::hairstyleOnHead(d, "1a", centre, 0.1f, 160));
    ASSERT_EQ(d.holds.size(), d.roots.size());
    float frontHold = 0.0f, backHold = 1.0f;
    for (size_t i = 0; i < d.roots.size(); ++i) {
        const float facing = glm::dot(glm::normalize(d.roots[i] - centre), front);
        if (facing > 0.6f) frontHold = std::max(frontHold, d.holds[i]);
        if (facing < -0.3f) backHold = std::min(backHold, d.holds[i]);
    }
    EXPECT_GT(frontHold, 0.6f);
    EXPECT_NEAR(backHold, d.style.hold, 1e-6f);
    // Curls that stand out from the head (3C) aren't held there: held, a
    // front lock stood out sideways over the head (Kees, 2026-11-08).
    ASSERT_TRUE(khy::hairstyleOnHead(d, "3c", centre, 0.1f, 160));
    EXPECT_TRUE(d.holds.empty());
    // Short hair can't reach the face: no holds.
    ASSERT_TRUE(khy::hairstyleOnHead(d, "short", centre, 0.1f, 160));
    EXPECT_TRUE(d.holds.empty());
}

TEST(Hair, DrawnHairsDontHangOverTheFace) {
    // Drawn hairs blend between neighbouring guides; where the guides part
    // either side of the face, a blend would hang between them as a curtain
    // over it (seen in the look check). Each goes with its own guide there.
    Head h("1a", 160);
    h.world.removeHair(h.hair);
    h.desc = khy::HairDesc{};
    ASSERT_TRUE(khy::hairstyleOnHead(h.desc, "1a", h.centre, Head::kRadius, 160));
    h.hair = h.world.addHair(h.desc);
    for (int f = 0; f < 120; ++f) h.world.step(1.0f / 60.0f);
    std::vector<glm::vec3> p;
    h.world.hairPositions(h.hair, p);
    khy::HairStrands strands;
    strands.build(h.desc);
    std::vector<khy::Vertex> v;
    std::vector<uint32_t> idx;
    strands.ribbons(p, glm::mat4(1.0f), h.centre + glm::vec3(0.0f, 0.0f, 2.0f), 0.001f, v, idx);
    size_t face = 0;
    for (const khy::Vertex& x : v) {
        const glm::vec3 d = x.position - h.centre;
        if (d.z > 0.06f && d.y < 0.03f && d.y > -0.08f && std::fabs(d.x) < 0.04f) ++face;
    }
    EXPECT_LT(double(face), 0.002 * double(v.size())) << face << " of " << v.size() << " ribbon vertices over the face";
}


TEST(Hair, EveryStyleComesToRestOnAStillHead) {
    // Kees: "one type of hair never settles": waves and curls held in the
    // guides by distances kept flipping (2C 0.13 m/s, curly 0.43 m/s after
    // 15 s on a still head). Every preset and hairstyle must come to rest.
    std::vector<std::string> names = khy::hairStyleNames();
    for (const std::string& n : khy::hairstyleNames()) names.push_back(n);
    for (const std::string& name : names) {
        Head h("1a", 120);
        h.world.removeHair(h.hair);
        h.desc = khy::HairDesc{};
        ASSERT_TRUE(khy::hairstyleOnHead(h.desc, name, h.centre, Head::kRadius, 120));
        h.hair = h.world.addHair(h.desc);
        std::vector<glm::vec3> p, prev;
        double speed = 0.0;
        for (int f = 0; f < 900; ++f) {
            h.world.step(1.0f / 60.0f);
            if (f < 840) continue;
            h.world.hairPositions(h.hair, p);
            if (!prev.empty())
                for (size_t i = 0; i < p.size(); ++i) speed += double(glm::distance(p[i], prev[i])) * 60.0;
            prev = p;
        }
        EXPECT_LT(speed / double(59 * p.size()), 0.005) << name << ": mean speed (m/s) in its 15th second";
    }
}

// Not run by default: how much one update costs with hair on 1, 4 and 16 heads (PF12). The PC perf sheet runs
//   khy_tests --gtest_also_run_disabled_tests --gtest_filter=Hair.DISABLED_PrintsTheTimeOfAnUpdate
TEST(Hair, DISABLED_PrintsTheTimeOfAnUpdate) {
    for (const char* style : { "long", "curly" }) {
        for (int heads : { 1, 4, 16 }) {
            std::vector<std::unique_ptr<Head>> all;
            // One world per head would not show what sharing a world costs: put them all in one.
            Head first(style, 160);
            std::vector<khy::RigidWorld::BodyId> bodies;
            std::vector<khy::RigidWorld::HairId> hairs{ first.hair };
            for (int i = 1; i < heads; ++i) {
                khy::RigidWorld::BodyDesc b;
                b.shape = khy::RigidWorld::Shape::Sphere;
                b.motion = khy::RigidWorld::Motion::Kinematic;
                b.clothOnly = true;
                b.radius = Head::kRadius;
                b.position = first.centre + glm::vec3(0.5f * float(i), 0.0f, 0.0f);
                bodies.push_back(first.world.add(b));
                khy::HairDesc d = first.desc;
                for (glm::vec3& r : d.roots) r += glm::vec3(0.5f * float(i), 0.0f, 0.0f);
                hairs.push_back(first.world.addHair(d));
            }
            // A step's cost is Jolt's soft-body solve (the strands themselves, with the rigid bodies) plus the cloth pass
            // (lastClothMs: air, protection, hair volume and cohesion); lastClothParts().solve is the first, lastClothMs() the second.
            double total = 0.0, worst = 0.0, passMs = 0.0, solveMs = 0.0;
            int frames = 0;
            for (int i = 0; i < 360; ++i) {
                first.move(float(i) / 60.0f, 1.0f / 60.0f);
                first.world.step(1.0f / 60.0f);
                if (i < 60) continue; // settle
                const double solve = first.world.lastClothParts().solve, pass = first.world.lastClothMs();
                total += solve + pass;
                worst = std::max(worst, solve + pass);
                solveMs += solve;
                passMs += pass;
                ++frames;
            }
            std::printf("Hair update: style %s, %d head(s) x 160 guides: %.3f ms average, %.3f worst; Jolt's solve of the strands %.3f, the cloth pass %.3f\n", style, heads,
                        total / frames, worst, solveMs / frames, passMs / frames);
        }
    }
}

TEST(HairLod, MotionFallsWithDistanceAndIsOneWhenOff) {
    khy::HairLod lod;
    EXPECT_FLOAT_EQ(khy::hairLodMotion(lod, 100.0f), 1.0f) << "off: as it always was";
    lod.enabled = true;
    lod.nearDistance = 4.0f;
    lod.farDistance = 24.0f;
    lod.farMotion = 0.4f;
    EXPECT_FLOAT_EQ(khy::hairLodMotion(lod, 0.0f), 1.0f);
    EXPECT_FLOAT_EQ(khy::hairLodMotion(lod, 4.0f), 1.0f);
    EXPECT_NEAR(khy::hairLodMotion(lod, 14.0f), 0.7f, 1e-5f);
    EXPECT_FLOAT_EQ(khy::hairLodMotion(lod, 24.0f), 0.4f);
    EXPECT_FLOAT_EQ(khy::hairLodMotion(lod, 500.0f), 0.4f);
    lod.solidDistance = 60.0f;
    EXPECT_FLOAT_EQ(khy::hairLodMotion(lod, 59.0f), 0.4f);
    EXPECT_FLOAT_EQ(khy::hairLodMotion(lod, 60.0f), 0.0f) << "past solidDistance the hair is not simulated";
}

TEST(HairLod, AFarHeadGetsLessMotionAndTheGamesOwnSettingIsTheMost) {
    Head h("long", 160);
    khy::HairLod lod;
    lod.enabled = true;
    lod.nearDistance = 3.0f;
    lod.farDistance = 13.0f;
    lod.farMotion = 0.4f;
    h.world.setHairLod(lod);
    h.world.setHairViewer(h.centre + glm::vec3(0.0f, 0.0f, 2.0f));
    h.move(0.0f, 1.0f / 60.0f);
    EXPECT_FLOAT_EQ(h.world.hairMotion(h.hair), 1.0f) << "close: natural";
    h.world.setHairViewer(h.centre + glm::vec3(0.0f, 0.0f, 30.0f));
    h.move(0.1f, 1.0f / 60.0f);
    EXPECT_NEAR(h.world.hairMotion(h.hair), 0.4f, 1e-5f) << "far: the far motion";
    h.world.setHairMotion(h.hair, 0.5f);
    EXPECT_NEAR(h.world.hairMotion(h.hair), 0.2f, 1e-5f) << "the game's 0.5 is the most; the distance takes from it";
    h.world.setHairViewer(h.centre + glm::vec3(0.0f, 0.0f, 2.0f));
    h.move(0.2f, 1.0f / 60.0f);
    EXPECT_NEAR(h.world.hairMotion(h.hair), 0.5f, 1e-5f) << "back close: what the game asked for";
    lod.enabled = false;
    h.world.setHairLod(lod);
    h.world.setHairViewer(h.centre + glm::vec3(0.0f, 0.0f, 30.0f));
    h.move(0.3f, 1.0f / 60.0f);
    EXPECT_NEAR(h.world.hairMotion(h.hair), 0.5f, 1e-5f) << "off: distance does nothing";
}

// A hair built in world space far from the origin (bindPose identity, the head matrix only turns it about its neck, as the
// cloth demo's row does): its distance is measured from where the hair is, not from the matrix's origin.
TEST(HairLod, AHeadBuiltInWorldSpaceIsMeasuredWhereItIs) {
    khy::RigidWorld::Settings s;
    s.threads = 0;
    khy::RigidWorld world(s);
    khy::HairDesc d;
    d.style = khy::hairStyle("long");
    const glm::vec3 centre(20.0f, 1.62f, 0.0f), neck(20.0f, 1.5f, 0.0f);
    khy::hairScalp(d, centre, 0.1f, 64);
    const auto hair = world.addHair(d);
    khy::HairLod lod;
    lod.enabled = true;
    lod.nearDistance = 3.0f;
    lod.farDistance = 13.0f;
    lod.farMotion = 0.4f;
    world.setHairLod(lod);
    const glm::mat4 turn = glm::translate(glm::mat4(1.0f), neck) * glm::mat4_cast(glm::angleAxis(0.3f, glm::vec3(0, 1, 0))) *
                           glm::translate(glm::mat4(1.0f), -neck);
    world.setHairViewer(centre + glm::vec3(0.0f, 0.0f, 2.0f));
    world.setHairJoint(hair, turn);
    EXPECT_FLOAT_EQ(world.hairMotion(hair), 1.0f) << "the viewer stands next to the hair";
    world.setHairViewer(glm::vec3(0.0f, 1.6f, 0.0f));
    world.setHairJoint(hair, turn);
    EXPECT_NEAR(world.hairMotion(hair), 0.4f, 1e-5f) << "the viewer at the origin, 20 m away";
}

// Not run by default: 16 heads standing in a row, 3 m apart, the viewer at the first one, with and without the hair LOD (PF12b).
//   khy_tests --gtest_also_run_disabled_tests --gtest_filter=HairLod.DISABLED_PrintsWhatTheLodSaves
TEST(HairLod, DISABLED_PrintsWhatTheLodSaves) {
    for (int mode = 0; mode < 3; ++mode) {
        Head first("long", 160);
        std::vector<khy::RigidWorld::HairId> hairs{ first.hair };
        std::vector<glm::vec3> offsets{ glm::vec3(0.0f) };
        for (int i = 1; i < 16; ++i) {
            const glm::vec3 offset(3.0f * float(i), 0.0f, 0.0f);
            khy::RigidWorld::BodyDesc b;
            b.shape = khy::RigidWorld::Shape::Sphere;
            b.motion = khy::RigidWorld::Motion::Kinematic;
            b.clothOnly = true;
            b.radius = Head::kRadius;
            b.position = first.centre + offset;
            first.world.add(b);
            khy::HairDesc d = first.desc;
            for (glm::vec3& r : d.roots) r += offset;
            hairs.push_back(first.world.addHair(d));
            offsets.push_back(offset);
        }
        khy::HairLod lod;
        lod.enabled = mode > 0;
        lod.nearDistance = 4.0f;
        lod.farDistance = 30.0f;
        lod.farMotion = 0.35f;
        lod.solidDistance = mode == 2 ? 36.0f : 0.0f;
        first.world.setHairLod(lod);
        first.world.setHairViewer(first.centre);
        double total = 0.0, worst = 0.0;
        int frames = 0;
        for (int i = 0; i < 360; ++i) {
            const glm::mat4 m = first.move(float(i) / 60.0f, 1.0f / 60.0f);
            for (size_t k = 1; k < hairs.size(); ++k) first.world.setHairJoint(hairs[k], glm::translate(glm::mat4(1.0f), offsets[k]) * m);
            first.world.step(1.0f / 60.0f);
            if (i < 60) continue;
            const double ms = first.world.lastClothParts().solve + first.world.lastClothMs();
            total += ms;
            worst = std::max(worst, ms);
            ++frames;
        }
        std::printf("Hair LOD, 16 long-haired heads 3 m apart: %s: %.3f ms a step average, %.3f worst\n",
                    mode == 0 ? "off" : mode == 1 ? "on (near 4 m, far 30 m, far motion 0.35)" : "on, solid past 36 m", total / frames, worst);
    }
}

// PF6: hair is drawn into a sun cascade only where it covers enough texels; far cascades skip it.
TEST(HairShadow, FarCascadesSkipSmallHair) {
    const glm::vec3 sun = glm::normalize(glm::vec3(0.3f, -1.0f, 0.2f));
    const glm::vec3 head(0.0f, 1.7f, 0.0f);
    const float hair = 0.25f; // a head of hair's radius with its strands
    // Cascades 8 m, 30 m, 100 m and 400 m across, 1024-texel tiles.
    EXPECT_TRUE(khy::HairRenderer::shadowWorthDrawing(khy::ShadowMap::computeLightViewProj(sun, head, 4.0f), 1024, head, hair));
    EXPECT_TRUE(khy::HairRenderer::shadowWorthDrawing(khy::ShadowMap::computeLightViewProj(sun, head, 15.0f), 1024, head, hair));
    EXPECT_FALSE(khy::HairRenderer::shadowWorthDrawing(khy::ShadowMap::computeLightViewProj(sun, head, 50.0f), 1024, head, hair));
    EXPECT_FALSE(khy::HairRenderer::shadowWorthDrawing(khy::ShadowMap::computeLightViewProj(sun, head, 200.0f), 1024, head, hair));
    // Off the cascade entirely: not drawn, however near.
    EXPECT_FALSE(khy::HairRenderer::shadowWorthDrawing(khy::ShadowMap::computeLightViewProj(sun, head + glm::vec3(50.0f, 0.0f, 0.0f), 4.0f), 1024, head, hair));
}

namespace {
// cloth_hair's long heads as the PC draws them (7565 hairs of 97 points, 4 mm ribbons).
khy::HairRenderer::ShadowLodInput clothHairHead(float texelsPerMetre) {
    khy::HairRenderer::ShadowLodInput in;
    in.texelsPerMetre = texelsPerMetre;
    in.ribbonWidth = 0.004f * 0.7f;
    in.strandLength = 0.3f;
    in.points = 97;
    in.hairs = 7565;
    in.boundRadius = 0.49f;
    return in;
}
uint64_t segmentsDrawn(const khy::HairRenderer::ShadowLodInput& in, const khy::HairRenderer::ShadowLod& lod) {
    const uint64_t segments = (uint64_t(in.points - 1) + lod.pointStep - 1) / lod.pointStep;
    return std::max<uint64_t>(1, in.hairs / lod.strandStep) * segments;
}
} // namespace

// PF6 hair shadow LOD: Full draws everything; the other levels never draw more in a wider cascade.
TEST(HairShadow, FullDrawsEverythingAndWiderCascadesDrawLess) {
    for (float tpm : { 400.0f, 270.0f, 118.0f, 50.0f, 10.0f }) {
        const auto full = khy::HairRenderer::shadowLod(clothHairHead(tpm), 0);
        EXPECT_EQ(full.strandStep, 1u);
        EXPECT_EQ(full.pointStep, 1u);
        EXPECT_EQ(full.widthScale, 1.0f);
    }
    for (int detail : { 1, 2 }) {
        uint64_t last = ~0ull;
        for (float tpm : { 400.0f, 270.0f, 118.0f, 50.0f, 20.0f, 10.0f }) {
            const auto in = clothHairHead(tpm);
            const auto lod = khy::HairRenderer::shadowLod(in, detail);
            const uint64_t n = segmentsDrawn(in, lod);
            std::printf("detail %d, %.0f texels/m: every %u-th strand, every %u-th point, x%.1f wide: %llu segments\n", detail, double(tpm), lod.strandStep,
                        lod.pointStep, double(lod.widthScale), static_cast<unsigned long long>(n));
            EXPECT_LE(n, last) << "a wider cascade never draws more";
            EXPECT_LE(lod.strandStep, 64u);
            EXPECT_LE(lod.pointStep, 8u);
            last = n;
        }
    }
}

// Ribbons thinner than a texel: k of them become one k times wider, never past a texel, so the shade is kept.
TEST(HairShadow, ThinRibbonsKeepTheirCoverage) {
    auto in = clothHairHead(118.0f);
    in.hairs = 200; // sparse: no density thinning, only coverage
    for (float tpm : { 500.0f, 270.0f, 118.0f, 50.0f, 20.0f }) {
        in.texelsPerMetre = tpm;
        const auto lod = khy::HairRenderer::shadowLod(in, 1);
        const float wide = in.ribbonWidth * tpm;
        EXPECT_EQ(float(lod.strandStep), lod.widthScale) << tpm; // drawn width x strands = the same coverage
        if (lod.widthScale > 1.0f) {
            EXPECT_LE(lod.widthScale * wide, 1.0f + 1e-4f) << tpm; // widened up to a texel, no further
        }
        if (wide < 0.5f) {
            EXPECT_GT(lod.widthScale * wide, 0.5f) << tpm;
        }
        if (wide >= 1.0f) {
            EXPECT_EQ(lod.strandStep, 1u) << tpm;
        }
    }
}

// Dense hair thins out in a depth-only map: past 4 layers (Balanced) or 2 (Fast) more strands add nothing.
TEST(HairShadow, DenseHairThinsOutAndFastThinsMore) {
    const auto in = clothHairHead(270.0f); // the nearest cascade: ribbons a texel wide
    const auto balanced = khy::HairRenderer::shadowLod(in, 1);
    const auto fast = khy::HairRenderer::shadowLod(in, 2);
    EXPECT_EQ(balanced.widthScale, 1.0f);
    EXPECT_GE(balanced.strandStep, 2u);
    EXPECT_GT(fast.strandStep * fast.pointStep, balanced.strandStep * balanced.pointStep);
    // What stays still covers every texel inside the hair that many times over.
    const float density = float(in.hairs / balanced.strandStep) * in.strandLength * in.ribbonWidth * balanced.widthScale /
                          (3.14159265f * in.boundRadius * in.boundRadius);
    EXPECT_GE(density, khy::HairRenderer::kShadowDensity[1]);
}

// Segments shorter than a texel join; a joined plait casts its whole width; at least two segments stay.
TEST(HairShadow, ShortSegmentsJoinAndCoilsKeepTheirWidth) {
    auto in = clothHairHead(50.0f); // 2 cm texels, 3 mm segments
    in.hairs = 50;
    const auto straight = khy::HairRenderer::shadowLod(in, 1);
    EXPECT_GE(straight.pointStep, 4u);
    in.coilRadius = 0.004f;
    const auto coiled = khy::HairRenderer::shadowLod(in, 1);
    EXPECT_EQ(coiled.pointStep, straight.pointStep);
    EXPECT_GE(coiled.widthScale * in.ribbonWidth, 2.0f * in.coilRadius - 1e-6f);
    in.points = 3; // two segments: never joined into one
    in.texelsPerMetre = 1.0f;
    EXPECT_EQ(khy::HairRenderer::shadowLod(in, 2).pointStep, 1u);
}

// A joined coil (turns known) casts what its helix covered: the ribbon over the hair's own length, laid along the
// shorter chord, so wider by length / chord, at most the coil's width (the whole width was a solid band: Fast 7%
// darker than Full on the coiled heads at n106).
TEST(HairShadow, AJoinedCoilCastsWhatItsHelixCovered) {
    auto in = clothHairHead(118.0f); // the middle cascade: 3 mm segments, 8.5 mm texels, ribbons drawn 2 x wider
    in.hairs = 50;
    in.coilRadius = 0.004f;
    // The helix sampled as the drawn points are: one point every segment along the hair.
    const auto helixChord = [&](float turnsPerMetre, uint32_t step) {
        const float turn = 1.0f / turnsPerMetre, around = 2.0f * 3.14159265f * in.coilRadius;
        const float pitch = std::sqrt(std::max(turn * turn - around * around, 0.0f));
        const auto at = [&](float arc) {
            const float a = 2.0f * 3.14159265f * arc / turn;
            return glm::vec3(in.coilRadius * std::cos(a), in.coilRadius * std::sin(a), pitch * arc / turn);
        };
        const float seg = in.strandLength / float(in.points - 1);
        return glm::length(at(seg * float(step)) - at(0.0f));
    };
    for (float turns : { 20.0f, 40.0f, 70.0f, 130.0f }) {
        in.coilTurns = turns;
        for (int detail : { 1, 2 }) {
            const auto lod = khy::HairRenderer::shadowLod(in, detail);
            ASSERT_GT(lod.pointStep, 1u) << turns;
            const float arc = in.strandLength / float(in.points - 1) * float(lod.pointStep);
            const float chord = helixChord(turns, lod.pointStep);
            const float whole = 2.0f * in.coilRadius / in.ribbonWidth;
            auto straight = in;
            straight.coilRadius = 0.0f;
            const float cover = khy::HairRenderer::shadowLod(straight, detail).widthScale; // k ribbons as one k times wider
            // Never wider than the coil, never thinner than the hair it stands for.
            EXPECT_LE(lod.widthScale, whole + 1e-4f) << turns << " " << detail;
            EXPECT_NEAR(lod.widthScale, std::max(cover, std::min(cover * arc / chord, whole)), 1e-3f * whole) << turns << " " << detail;
            if (turns == 20.0f) { EXPECT_LT(lod.widthScale, 0.9f * whole) << detail; } // a loose coil: well under its whole width
        }
    }
    // A plait (turns not known) still casts its whole width.
    in.coilTurns = 0.0f;
    EXPECT_NEAR(khy::HairRenderer::shadowLod(in, 2).widthScale, 2.0f * in.coilRadius / in.ribbonWidth, 1e-4f);
}

// cloth_hair's three cascades (270, 118 and 50 texels/m on the cloud run at 1080p): Balanced draws under a third of
// the segments Full does (Full: 18 M triangles a frame into the shadows for the six heads).
TEST(HairShadow, ClothHairCascadesDrawUnderAThird) {
    uint64_t full = 0, balanced = 0;
    for (float tpm : { 270.0f, 118.0f, 50.0f }) {
        const auto in = clothHairHead(tpm);
        full += segmentsDrawn(in, khy::HairRenderer::shadowLod(in, 0));
        balanced += segmentsDrawn(in, khy::HairRenderer::shadowLod(in, 1));
    }
    std::printf("cloth_hair head, 3 cascades: %llu of %llu segments (%.0f%%)\n", static_cast<unsigned long long>(balanced),
                static_cast<unsigned long long>(full), 100.0 * double(balanced) / double(full));
    EXPECT_LT(balanced * 3, full);
}

// G895: as the hair gets small on screen the cards come in under the strands, then the strands thin out, then the cards
// close into the shell: one level is always all there, and no step between two sizes a pixel apart jumps.
TEST(HairCards, StrandsThenCardsThenShellWithNoGap) {
    const khy::HairDrawLod lod; // cards below 120 px, shell below 24, cross-fade 0.3
    const khy::HairLodMix near = khy::hairLodMix(lod, 500.0f);
    EXPECT_FLOAT_EQ(near.strands, 1.0f);
    EXPECT_FLOAT_EQ(near.cards, 0.0f);
    EXPECT_FLOAT_EQ(near.shell, 0.0f);
    const khy::HairLodMix cards = khy::hairLodMix(lod, 80.0f); // under 120 x (1 - 0.3) = 84 px: cards only
    EXPECT_FLOAT_EQ(cards.strands, 0.0f);
    EXPECT_FLOAT_EQ(cards.cards, 1.0f);
    EXPECT_FLOAT_EQ(cards.shell, 0.0f);
    EXPECT_FLOAT_EQ(khy::hairLodMix(lod, 16.0f).shell, 1.0f); // under 24 x 0.7 = 16.8 px: the whole shell
    // The steepest a level may move between two sizes half a pixel apart: smooth01's steepest slope (1.5 at the middle
    // of its ramp) over the narrowest band. The shell's band is the narrowest (24 x 0.3 = 7.2 px), so the shell
    // moves up to 1.5 x 0.5 / 7.2 = 0.104 a step there, as a smooth fade should; a pop would move a whole 1. The
    // strands and the cards each fade over half of the first band (18 px) and never in the same size as the shell.
    const float step = 0.5f;
    const float shellBand = lod.shellBelow * lod.fade, halfCardBand = 0.5f * lod.cardsBelow * lod.fade;
    const float steepest = 1.5f * step / std::min(shellBand, halfCardBand) + 1e-4f;
    EXPECT_LT(steepest, 0.11f); // still a gentle fade, never a jump
    khy::HairLodMix last = khy::hairLodMix(lod, 300.0f);
    for (int pxStep = 0; 300.0f - step - float(pxStep) * step >= 1.0f; ++pxStep) {
        const float px = 300.0f - step - float(pxStep) * step;
        const khy::HairLodMix m = khy::hairLodMix(lod, px);
        EXPECT_FLOAT_EQ(std::max(m.strands, m.cards), 1.0f) << px; // never a size with neither
        EXPECT_LE(m.strands, last.strands + 1e-6f) << px;
        EXPECT_GE(m.cards, last.cards - 1e-6f) << px;
        EXPECT_GE(m.shell, last.shell - 1e-6f) << px;
        EXPECT_LT(std::fabs(m.strands - last.strands) + std::fabs(m.cards - last.cards) + std::fabs(m.shell - last.shell), steepest) << px;
        last = m;
    }
    khy::HairDrawLod off = lod;
    off.enabled = false;
    EXPECT_FLOAT_EQ(khy::hairLodMix(off, 5.0f).strands, 1.0f);
    EXPECT_FLOAT_EQ(khy::hairLodMix(off, 5.0f).cards, 0.0f);
}

// G895: the bake lays each variant's guide's hairs into its card: hair along the middle (where the guide is), roots at
// the top rows and tips at the bottom, the flow's alpha exactly where there is coverage, and every mip level stored.
TEST(HairCards, BakeLaysTheGroomIntoEachCard) {
    Head h("long", 64);
    khy::HairStrands strands;
    strands.build(h.desc);
    const std::vector<glm::vec3> rest = khy::hairRestPose(h.desc);
    const float spacing = khy::hairGuideSpacing(rest, strands.strandVertices());
    ASSERT_GT(spacing, 0.002f);
    ASSERT_LT(spacing, 0.1f);
    const khy::HairCardBake bake;
    const khy::HairCardTextures t = khy::bakeHairCards(strands, rest, h.desc.bindPose, bake, 2.0f * spacing);
    ASSERT_EQ(t.width, bake.width);
    ASSERT_EQ(t.height, bake.height);
    ASSERT_EQ(t.variants, bake.variants);
    ASSERT_GE(t.levels, 2);
    EXPECT_FLOAT_EQ(t.cardWidth, 2.0f * spacing);
    size_t bytes = 0;
    for (int l = 0; l < t.levels; ++l) bytes += size_t(std::max((t.width * t.variants) >> l, 1)) * size_t(std::max(t.height >> l, 1)) * 4;
    ASSERT_EQ(t.surface.size(), bytes);
    ASSERT_EQ(t.flow.size(), bytes);
    EXPECT_GT(t.covered, 0u);
    const int atlas = t.width * t.variants;
    for (int v = 0; v < t.variants; ++v) {
        double middle = 0.0, edges = 0.0, rootAlong = 0.0, tipAlong = 0.0;
        int roots = 0, tips = 0;
        size_t covered = 0;
        for (int y = 0; y < t.height; ++y)
            for (int x = 0; x < t.width; ++x) {
                const size_t i = (size_t(y) * size_t(atlas) + size_t(v * t.width + x)) * 4;
                const uint8_t cover = t.surface[i];
                EXPECT_EQ(t.flow[i + 3], cover > 0 ? 255 : 0) << v << " " << x << " " << y;
                if (cover == 0) continue;
                ++covered;
                if (std::abs(2 * x + 1 - t.width) <= 4) middle += cover;
                if (x < 2 || x >= t.width - 2) edges += cover;
                if (y < t.height / 4) {
                    rootAlong += t.surface[i + 3];
                    ++roots;
                }
                if (y >= 3 * t.height / 4) {
                    tipAlong += t.surface[i + 3];
                    ++tips;
                }
            }
        EXPECT_GT(covered, 0u) << v;
        EXPECT_GT(middle, edges) << v; // the middle 4 columns against the outer 4
        if (roots > 0 && tips > 0) {
            EXPECT_LT(rootAlong / roots, tipAlong / tips) << v;
        }
    }
    // The guides the variants come from: spread over the head, all in range.
    for (size_t v = 0; v < 4; ++v) {
        EXPECT_LT(khy::hairCardGuide(v, 4, strands.guides()), strands.guides());
        if (v > 0) {
            EXPECT_GT(khy::hairCardGuide(v, 4, strands.guides()), khy::hairCardGuide(v - 1, 4, strands.guides()));
        }
    }
}
