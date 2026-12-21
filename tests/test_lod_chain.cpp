#include "khy/LodChain.h"
#include "khy/Index.h"

#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <random>
#include <vector>

// The shader's own lines (engine/shaders/lod_keep.glsl is plain GLSL that is also C++ over glm).
namespace shader {
using vec2 = glm::vec2;
#include "../engine/shaders/lod_keep.glsl"
}

using khy::LodSettings;
using khy::ModelMesh;
using khy::LodLimits;
using khy::lodLimits;
using khy::lodLevelsPossible;
using khy::selectLodExact;

namespace {

// A flat n x n grid of quads (2 n n triangles) with a bump, so it has something to lose.
ModelMesh grid(int n) {
    ModelMesh m;
    for (int y = 0; y <= n; ++y)
        for (int x = 0; x <= n; ++x) {
            khy::ModelVertex v;
            const float fx = static_cast<float>(x) / static_cast<float>(n), fy = static_cast<float>(y) / static_cast<float>(n);
            v.position = { fx, 0.15f * std::sin(fx * 6.0f) * std::cos(fy * 5.0f), fy };
            v.normal = { 0, 1, 0 };
            v.uv = { fx, fy };
            m.vertices.push_back(v);
        }
    for (int y = 0; y < n; ++y)
        for (int x = 0; x < n; ++x) {
            const uint32_t a = static_cast<uint32_t>(y * (n + 1) + x), b = a + 1, c = a + static_cast<uint32_t>(n + 1), d = c + 1;
            m.indices.insert(m.indices.end(), { a, c, b, b, c, d });
        }
    return m;
}

// The exact form (GPU culling's, khy/LodChain.h) picks what selectLod picks, apart from sizes within float
// rounding of a line, through every case: far, near, inside the object, no field of view, hysteresis.
TEST(LodChain, ExactSelectionAgreesWithSelectLod) {
    const std::vector<float> switches{ 0.12f, 0.05f, 0.02f };
    std::mt19937 rng(11);
    std::uniform_real_distribution<float> pos(-300.0f, 300.0f), rad(0.05f, 4.0f), bias(0.25f, 3.0f);
    int compared = 0, levelsSeen = 0;
    for (float tanHalf : { 0.577f, 0.3f, 0.0f }) {
        for (int i = 0; i < 20000; ++i) {
            const glm::vec3 centre(pos(rng), pos(rng) * 0.1f, pos(rng)), eye(pos(rng) * 0.1f, 2.0f, pos(rng) * 0.1f);
            const float r = (i % 50 == 0) ? 400.0f : rad(rng); // some with the camera inside
            const float b = bias(rng);
            const khy::LodLimits limits = khy::lodLimits(switches, tanHalf, b);
            const float size = khy::lodScreenHeight(r, glm::length(centre - eye), tanHalf) * b;
            bool nearLine = false;
            for (float s : switches)
                for (float f : { 0.85f, 1.15f }) nearLine = nearLine || std::fabs(size - s * f) <= 1e-4f * s;
            if (nearLine) continue;
            for (int current = 0; current <= 3; ++current) {
                const int want = khy::selectLod(switches, size / b, current, b);
                EXPECT_EQ(khy::selectLodExact(limits, centre, r, eye, current, 8), want) << "size " << size << " from " << current;
                levelsSeen |= 1 << want;
                ++compared;
            }
        }
    }
    EXPECT_GT(compared, 200000);
    EXPECT_EQ(levelsSeen, 0xF) << "every level should come up";
    // A model's own count caps it.
    const khy::LodLimits limits = khy::lodLimits(switches, 0.577f, 1.0f);
    EXPECT_EQ(khy::selectLodExact(limits, glm::vec3(0.0f, 0.0f, -1000.0f), 0.1f, glm::vec3(0.0f), 0, 1), 1);
}

} // namespace

TEST(LodChain, BuildsCoarserLevelsOverTheSameVertices) {
    const ModelMesh m = grid(40); // 3200 triangles
    const auto chain = khy::buildLodChain(m);
    ASSERT_GE(chain.size(), 2u) << "a 3200 triangle part gets levels";
    size_t before = m.indices.size();
    for (const auto& level : chain) {
        EXPECT_EQ(level.indices.size() % 3, 0u);
        EXPECT_LT(level.indices.size(), before) << "each level is cheaper than the one before";
        EXPECT_LE(static_cast<float>(level.indices.size()), static_cast<float>(before) * 0.76f);
        for (uint32_t i : level.indices) ASSERT_LT(i, m.vertices.size()) << "the same vertices: no new ones";
        before = level.indices.size();
    }
    EXPECT_LT(chain.front().ratio, 0.8f);
    EXPECT_LT(chain.back().ratio, chain.front().ratio);
}

TEST(LodChain, SwitchSizesFallAndFollowTheError) {
    const auto chain = khy::buildLodChain(grid(40));
    ASSERT_GE(chain.size(), 2u);
    for (size_t i = 0; i < chain.size(); ++i) {
        EXPECT_GT(chain[i].switchBelow, 0.0f);
        EXPECT_LE(chain[i].switchBelow, 1.0f);
        if (i) {
            EXPECT_LT(chain[i].switchBelow, chain[i - 1].switchBelow) << "a coarser level takes over at a smaller size";
        }
    }
    // 0.5% error, 1 px tolerance on a 1080 px screen: right at 1 / (0.005 * 1080) = 18.5% of the view's height.
    EXPECT_NEAR(chain.front().switchBelow, 1.0f / (0.005f * 1080.0f), 1e-3f);
}

TEST(LodChain, SmallPartsAndIdentityMeshesGetNone) {
    EXPECT_TRUE(khy::buildLodChain(grid(8)).empty()) << "128 triangles: not worth it";
    LodSettings s;
    s.minTriangles = 10;
    s.ratios = { 0.9f };
    s.errors = { 0.0001f };
    EXPECT_TRUE(khy::buildLodChain(grid(20), s).empty()) << "a level that is not 25% cheaper is dropped";
}

TEST(LodChain, ScreenHeightFallsWithDistance) {
    const float t = std::tan(0.5f * 60.0f * 3.14159265f / 180.0f);
    const float near = khy::lodScreenHeight(1.0f, 5.0f, t), far = khy::lodScreenHeight(1.0f, 50.0f, t);
    EXPECT_NEAR(near / far, 10.0f, 1e-4f);
    EXPECT_NEAR(near, 1.0f / (5.0f * t), 1e-5f);
    EXPECT_GT(khy::lodScreenHeight(1.0f, 0.5f, t), 1.0f) << "inside it: bigger than the view";
}

TEST(LodChain, SelectionPicksTheLevelForTheSizeAndKeepsItNearTheLine) {
    const std::vector<float> sw = { 0.20f, 0.10f, 0.04f };
    EXPECT_EQ(khy::selectLod(sw, 0.5f, 0, 1.0f, 0.0f), 0);
    EXPECT_EQ(khy::selectLod(sw, 0.15f, 0, 1.0f, 0.0f), 1);
    EXPECT_EQ(khy::selectLod(sw, 0.07f, 0, 1.0f, 0.0f), 2);
    EXPECT_EQ(khy::selectLod(sw, 0.02f, 0, 1.0f, 0.0f), 3);
    EXPECT_EQ(khy::selectLod(sw, 0.02f, 3, 1.0f, 0.0f), 3);
    EXPECT_EQ(khy::selectLod(sw, 0.5f, 3, 1.0f, 0.0f), 0) << "and back up in one step";
    // Hysteresis 15%: on the 0.20 line, it stays where it is.
    EXPECT_EQ(khy::selectLod(sw, 0.19f, 0, 1.0f, 0.15f), 0) << "not far enough below the line to go coarser";
    EXPECT_EQ(khy::selectLod(sw, 0.16f, 0, 1.0f, 0.15f), 1);
    EXPECT_EQ(khy::selectLod(sw, 0.21f, 1, 1.0f, 0.15f), 1) << "not far enough above it to go finer";
    EXPECT_EQ(khy::selectLod(sw, 0.24f, 1, 1.0f, 0.15f), 0);
    // A bias of 2 sees every object twice as big: detail stays longer.
    EXPECT_EQ(khy::selectLod(sw, 0.15f, 0, 2.0f, 0.0f), 0);
    EXPECT_EQ(khy::selectLod(sw, 0.15f, 0, 0.5f, 0.0f), 2);
    EXPECT_EQ(khy::selectLod({}, 0.001f, 0), 0) << "no levels, no change";
    EXPECT_EQ(khy::selectLod(sw, 0.001f, 99), 3) << "a stale level is clamped";
}

// The point of the error budget: a level's surface stays within its allowed deviation of the original. The grid is a
// height field, so the deviation is easy to measure: at every original vertex, the height of the level's triangle
// above it against the original height.
TEST(LodChain, EveryLevelStaysWithinItsErrorOfTheOriginalSurface) {
    const ModelMesh m = grid(40);
    LodSettings settings;
    const auto chain = khy::buildLodChain(m, settings);
    ASSERT_GE(chain.size(), 2u);
    glm::vec3 lo(1e9f), hi(-1e9f);
    for (const auto& v : m.vertices) {
        lo = glm::min(lo, v.position);
        hi = glm::max(hi, v.position);
    }
    const float extent = glm::length(hi - lo);
    for (const auto& level : chain) {
        float worst = 0.0f;
        for (const auto& v : m.vertices) {
            const glm::vec2 p(v.position.x, v.position.z);
            float height = 1e9f;
            for (size_t t = 0; t + 2 < level.indices.size() && height > 1e8f; t += 3) {
                const glm::vec3 a = m.vertices[level.indices[t]].position, b = m.vertices[level.indices[t + 1]].position, c = m.vertices[level.indices[t + 2]].position;
                // barycentric in the xz plane
                const glm::vec2 v0(b.x - a.x, b.z - a.z), v1(c.x - a.x, c.z - a.z), v2(p.x - a.x, p.y - a.z);
                const float d = v0.x * v1.y - v1.x * v0.y;
                if (std::fabs(d) < 1e-12f) continue;
                const float u = (v2.x * v1.y - v1.x * v2.y) / d, w = (v0.x * v2.y - v2.x * v0.y) / d;
                if (u >= -1e-4f && w >= -1e-4f && u + w <= 1.0001f) height = a.y + u * (b.y - a.y) + w * (c.y - a.y);
            }
            if (height < 1e8f) worst = std::max(worst, std::fabs(height - v.position.y));
        }
        // meshoptimizer's error is relative to the mesh's extent; allow a little over for the sampling.
        EXPECT_LE(worst, level.error * extent * 1.5f) << "level at " << level.ratio * 100 << "% triangles";
    }
}

// Cross-fades: at every moment of a fade every pixel of the 4x4 pattern is drawn by exactly one of the two levels,
// and the incoming level's share grows from none to all.
TEST(LodChain, ACrossFadeDrawsEveryPixelExactlyOnce) {
    for (int step = 0; step <= 40; ++step) {
        const float t = static_cast<float>(step) / 40.0f;
        const glm::vec2 in = khy::lodFadeKeep(t, true), out = khy::lodFadeKeep(t, false);
        int inPixels = 0;
        for (int y = 0; y < 4; ++y)
            for (int x = 0; x < 4; ++x) {
                const float d = khy::lodDitherThreshold(x, y);
                const bool a = in.x <= d && d < in.y, b = out.x <= d && d < out.y;
                EXPECT_NE(a, b) << "t " << t << " pixel " << x << "," << y;
                inPixels += a;
            }
        EXPECT_NEAR(static_cast<float>(inPixels) / 16.0f, t, 1.0f / 16.0f + 1e-6f) << t;
    }
    EXPECT_EQ(khy::lodFadeKeep(1.0f, true), khy::lodKeepAll());
}

TEST(LodChain, TheDitherPatternUsesEveryThresholdOnceAndRepeats) {
    std::vector<float> seen;
    for (int y = 0; y < 4; ++y)
        for (int x = 0; x < 4; ++x) {
            seen.push_back(khy::lodDitherThreshold(x, y));
            EXPECT_EQ(khy::lodDitherThreshold(x + 4, y + 8), seen.back());
        }
    std::sort(seen.begin(), seen.end());
    for (size_t i = 0; i < seen.size(); ++i) EXPECT_FLOAT_EQ(seen[i], (static_cast<float>(i) + 0.5f) / 16.0f);
}

TEST(LodChain, AFadeRunsForItsTimeAndAZeroTimeFadeIsDoneAtOnce) {
    float t = 0.0f;
    int frames = 0;
    while (t < 1.0f && frames < 1000) {
        t = khy::advanceLodFade(t, 1.0f / 60.0f, 0.25f);
        ++frames;
    }
    EXPECT_NEAR(frames, 15, 1); // 0.25 s at 60 frames a second
    EXPECT_FLOAT_EQ(khy::advanceLodFade(0.0f, 0.016f, 0.0f), 1.0f);
    EXPECT_FLOAT_EQ(khy::advanceLodFade(0.5f, -1.0f, 0.25f), 0.5f); // time does not run backwards
}

// lodLevelsPossible never leaves out a level selectLodExact picks for a copy in the box, from any last level:
// GPU culling skips the draws of the levels outside it.
TEST(LodChain, PossibleLevelsHoldEveryPickedLevel) {
    const std::vector<float> switches{ 0.5f, 0.25f, 0.12f, 0.05f };
    std::mt19937 rng(7);
    std::uniform_real_distribution<float> unit(0.0f, 1.0f);
    int narrowed = 0;
    for (int trial = 0; trial < 400; ++trial) {
        const float tanHalf = 0.3f + unit(rng);
        const LodLimits limits = lodLimits(switches, tanHalf, 0.5f + 2.0f * unit(rng));
        const glm::vec3 eye(unit(rng) * 50.0f, 2.0f + unit(rng) * 30.0f, unit(rng) * 50.0f);
        const glm::vec3 lo(unit(rng) * 400.0f - 200.0f, 0.0f, unit(rng) * 400.0f - 200.0f);
        const glm::vec3 hi = lo + glm::vec3(unit(rng) * 60.0f, unit(rng) * 10.0f, unit(rng) * 60.0f);
        const float rMin = 0.2f + unit(rng) * 3.0f, rMax = rMin + unit(rng) * 4.0f;
        const int top = 1 + static_cast<int>(unit(rng) * 4.0f) % 4;
        const uint32_t mask = lodLevelsPossible(limits, lo, hi, rMin, rMax, eye, top);
        if (mask != (2u << top) - 1u) ++narrowed;
        for (int copy = 0; copy < 60; ++copy) {
            const glm::vec3 centre = lo + (hi - lo) * glm::vec3(unit(rng), unit(rng), unit(rng));
            const float r = rMin + (rMax - rMin) * unit(rng);
            for (int last = 0; last <= top; ++last) {
                const int level = selectLodExact(limits, centre, r, eye, last, top);
                EXPECT_TRUE((mask >> level) & 1u) << "trial " << trial << " level " << level << " mask " << mask;
            }
        }
    }
    EXPECT_GT(narrowed, 200); // and it does narrow: most boxes rule some levels out
}

TEST(LodChain, PossibleLevelsOfANearAndAFarCopy) {
    const LodLimits limits = lodLimits({ 0.5f, 0.25f, 0.12f }, 0.577f);
    const glm::vec3 eye(0.0f);
    // One copy, 1 m across, 2 m away: only the full level; 500 m away: only the last.
    EXPECT_EQ(lodLevelsPossible(limits, glm::vec3(0, 0, 2), glm::vec3(0, 0, 2), 1.0f, 1.0f, eye, 3), 1u);
    EXPECT_EQ(lodLevelsPossible(limits, glm::vec3(0, 0, 500), glm::vec3(0, 0, 500), 1.0f, 1.0f, eye, 3), 8u);
    // The eye inside a copy: every level (the fixed sizes).
    EXPECT_EQ(lodLevelsPossible(limits, glm::vec3(0, 0, 0.5f), glm::vec3(0, 0, 0.5f), 1.0f, 1.0f, eye, 3), 15u);
}

namespace {

// grid(n) as flat-shaded low-poly art stores it (Synty): every triangle its own three corners with the face's normal
// and a palette UV of its own, so every edge is a hard edge.
ModelMesh faceted(int n) {
    const ModelMesh smooth = grid(n);
    ModelMesh m;
    for (size_t t = 0; t + 2 < smooth.indices.size(); t += 3) {
        const glm::vec3 a = smooth.vertices[smooth.indices[t]].position, b = smooth.vertices[smooth.indices[t + 1]].position,
                        c = smooth.vertices[smooth.indices[t + 2]].position;
        const glm::vec3 normal = glm::normalize(glm::cross(b - a, c - a));
        const glm::vec2 palette{ static_cast<float>((t / 3) % 7) / 8.0f + 0.06f, 0.5f };
        for (const glm::vec3& p : { a, b, c }) {
            khy::ModelVertex v;
            v.position = p;
            v.normal = normal;
            v.uv = palette;
            m.indices.push_back(static_cast<uint32_t>(m.vertices.size()));
            m.vertices.push_back(v);
        }
    }
    return m;
}

} // namespace

// Task 194 (Synty's "triangle look"): a level must never hand a triangle the normals or palette UVs of another face.
// The shape-only collapse did: every corner at a position became the first corner there, whatever face it belonged to.
TEST(LodChain, FlatShadedPartKeepsEveryFacesOwnNormalsAndUvs) {
    const ModelMesh m = faceted(30); // 1800 triangles, every one its own island
    const auto chain = khy::buildLodChain(m);
    for (const khy::LodLevel& level : chain) {
        ASSERT_EQ(level.indices.size() % 3, 0u);
        for (size_t t = 0; t < level.indices.size(); t += 3) {
            const khy::ModelVertex& a = m.vertices[level.indices[t]];
            const khy::ModelVertex& b = m.vertices[level.indices[t + 1]];
            const khy::ModelVertex& c = m.vertices[level.indices[t + 2]];
            const glm::vec3 cross = glm::cross(b.position - a.position, c.position - a.position);
            if (glm::length(cross) < 1e-9f) continue;
            const glm::vec3 face = glm::normalize(cross);
            for (const khy::ModelVertex* v : { &a, &b, &c }) {
                EXPECT_GT(glm::dot(face, v->normal), 0.999f) << "level " << level.ratio << ": a corner with another face's normal";
                EXPECT_EQ(v->uv, a.uv) << "level " << level.ratio << ": a corner with another face's colour";
            }
        }
    }
}

// The same grid stored unwelded but smooth (one corner per triangle, identical attributes at a position, as FBX files
// do): corners that match in everything are one vertex, so it still gets its levels.
TEST(LodChain, UnweldedSmoothPartStillSimplifies) {
    const ModelMesh smooth = grid(40);
    ModelMesh m;
    for (uint32_t i : smooth.indices) {
        m.indices.push_back(static_cast<uint32_t>(m.vertices.size()));
        m.vertices.push_back(smooth.vertices[i]);
    }
    const auto chain = khy::buildLodChain(m);
    ASSERT_FALSE(chain.empty());
    EXPECT_LT(chain.front().ratio, 0.75f);
}

namespace {

// grid(n) faceted as above, but painted in four palette bands across x (as a Synty piece: big areas of one colour),
// so neighbouring faces of one colour share a UV and only the band borders are colour borders.
ModelMesh facetedBands(int n) {
    ModelMesh m = faceted(n);
    for (size_t t = 0; t + 2 < m.vertices.size(); t += 3) {
        const float cx = (m.vertices[t].position.x + m.vertices[t + 1].position.x + m.vertices[t + 2].position.x) / 3.0f;
        const glm::vec2 palette{ (std::floor(cx * 4.0f) + 0.5f) / 8.0f, 0.5f };
        for (size_t k = 0; k < 3; ++k) m.vertices[t + k].uv = palette;
    }
    return m;
}

} // namespace

// Task 194b: flat-shaded art with areas of one colour gets real levels again (the crowd town's 51k copies drew
// their full meshes after 194), and every triangle left is lit as itself and painted in one colour.
TEST(LodChain, FacetedPartWithColourAreasGetsLevelsLitAsThemselves) {
    const ModelMesh m = facetedBands(30); // 1800 triangles
    const LodSettings settings;
    const auto chain = khy::buildLodChain(m, settings);
    ASSERT_FALSE(chain.empty());
    EXPECT_LT(chain.back().ratio, 0.5f);
    for (const khy::LodLevel& level : chain) {
        ASSERT_EQ(level.indices.size() % 3, 0u);
        // The level's own limits: finer levels (seen bigger) are held to fewer degrees off and a smaller share.
        float degrees = settings.facetedDegrees.back(), share = settings.maxBadShare.back();
        for (size_t i = 0; i < settings.errors.size() && i < settings.facetedDegrees.size() && i < settings.maxBadShare.size(); ++i)
            if (std::fabs(settings.errors[i] - level.error) < 1e-6f) {
                degrees = settings.facetedDegrees[i];
                share = settings.maxBadShare[i];
            }
        double area = 0.0, badArea = 0.0;
        for (size_t t = 0; t < level.indices.size(); t += 3) {
            const khy::ModelVertex& a = m.vertices[level.indices[t]];
            const khy::ModelVertex& b = m.vertices[level.indices[t + 1]];
            const khy::ModelVertex& c = m.vertices[level.indices[t + 2]];
            EXPECT_EQ(b.uv, a.uv) << "level " << level.ratio << ": a triangle across a colour border";
            EXPECT_EQ(c.uv, a.uv) << "level " << level.ratio << ": a triangle across a colour border";
            const glm::vec3 cross = glm::cross(b.position - a.position, c.position - a.position);
            const float len = glm::length(cross);
            ASSERT_GT(len, 0.0f);
            const glm::vec3 face = cross / len;
            float worst = 1.0f;
            for (const khy::ModelVertex* v : { &a, &b, &c }) {
                worst = std::min(worst, glm::dot(face, v->normal));
                EXPECT_GT(glm::dot(face, v->normal), 0.0f) << "a corner facing away from its triangle";
            }
            area += double(len);
            if (worst < std::cos(glm::radians(degrees))) badArea += double(len);
        }
        EXPECT_LE(badArea, static_cast<double>(share) * area) << "level " << level.ratio << ": too much of it lit off its own faces";
    }
}

// The same with the faceted simplification off: 194's levels (flat-shaded parts keep their full mesh).
TEST(LodChain, FacetedLevelsCanBeSwitchedOff) {
    LodSettings settings;
    settings.faceted = false;
    EXPECT_TRUE(khy::buildLodChain(facetedBands(30), settings).empty());
}

// Task 194b: the detail distance in a busy scene. Copies at full detail grow with distance squared, so the bias
// shrinks with sqrt(limit / copies), never below min(bias, 1); 0 = off.
TEST(LodChain, BusySceneShrinksTheDetailDistanceToOneAtMost) {
    EXPECT_FLOAT_EQ(khy::busySceneLodBias(2.0f, 3000, 10000), 2.0f);   // a dungeon: as set
    EXPECT_FLOAT_EQ(khy::busySceneLodBias(2.0f, 10000, 10000), 2.0f);
    EXPECT_FLOAT_EQ(khy::busySceneLodBias(2.0f, 20000, 10000), 2.0f * std::sqrt(0.5f));
    EXPECT_FLOAT_EQ(khy::busySceneLodBias(2.0f, 51000, 10000), 1.0f);  // the crowd town: the pre-194 default
    EXPECT_FLOAT_EQ(khy::busySceneLodBias(0.5f, 51000, 10000), 0.5f);  // never raises a low setting
    EXPECT_FLOAT_EQ(khy::busySceneLodBias(3.0f, 51000, 0), 3.0f);      // off
    EXPECT_FLOAT_EQ(khy::busySceneLodBias(4.0f, 40000, 10000), 2.0f);
}

namespace {

// A rough rock auto-smoothed at `degrees` (as Synty exports most props and rocks): each corner's normal averages the
// faces round its point that lie within `degrees` of its own face, so it has hard edges at the sharp folds only.
// Painted in four bands by height.
ModelMesh autoSmoothedRock(int seg, float degrees) {
    std::vector<glm::vec3> p;
    std::vector<std::array<uint32_t, 3>> faces;
    const int w = 2 * seg + 1;
    std::vector<uint32_t> id;
    for (int i = 0; i <= seg; ++i)
        for (int j = 0; j <= 2 * seg; ++j) {
            const float th = 3.14159265f * static_cast<float>(i) / static_cast<float>(seg), ph = 3.14159265f * static_cast<float>(j) / static_cast<float>(seg);
            const float r = 1.0f + 0.12f * std::sin(7.0f * th + 2.0f * ph) * std::cos(5.0f * ph) + 0.05f * std::sin(19.0f * th) * std::sin(13.0f * ph);
            const glm::vec3 q{ r * std::sin(th) * std::cos(ph), r * std::cos(th), r * std::sin(th) * std::sin(ph) };
            // One point per position (the poles and the seam meet themselves).
            uint32_t same = static_cast<uint32_t>(p.size());
            for (uint32_t k = 0; k < p.size(); ++k)
                if (glm::length(p[k] - q) < 1e-4f) {
                    same = k;
                    break;
                }
            if (same == p.size()) p.push_back(q);
            id.push_back(same);
        }
    std::vector<glm::vec3> fn;
    for (int i = 0; i < seg; ++i)
        for (int j = 0; j < 2 * seg; ++j) {
            const uint32_t a = id[khy::toIndex(i * w + j)], b = id[khy::toIndex(i * w + j + 1)], c = id[khy::toIndex((i + 1) * w + j)],
                           d = id[khy::toIndex((i + 1) * w + j + 1)];
            for (const std::array<uint32_t, 3>& f : { std::array<uint32_t, 3>{ a, b, c }, std::array<uint32_t, 3>{ b, d, c } }) {
                const glm::vec3 cr = glm::cross(p[f[1]] - p[f[0]], p[f[2]] - p[f[0]]);
                if (glm::length(cr) < 1e-9f) continue;
                faces.push_back(f);
                fn.push_back(glm::normalize(cr));
            }
        }
    std::vector<std::vector<size_t>> round(p.size());
    for (size_t f = 0; f < faces.size(); ++f)
        for (uint32_t v : faces[f]) round[v].push_back(f);
    const float limit = std::cos(glm::radians(degrees));
    ModelMesh m;
    for (size_t f = 0; f < faces.size(); ++f) {
        const float y = (p[faces[f][0]].y + p[faces[f][1]].y + p[faces[f][2]].y) / 3.0f;
        const glm::vec2 palette{ (std::floor((y + 1.0f) * 2.0f) + 0.5f) / 8.0f, 0.5f };
        for (uint32_t v : faces[f]) {
            glm::vec3 n(0.0f);
            for (size_t g : round[v])
                if (glm::dot(fn[g], fn[f]) >= limit) n += fn[g];
            khy::ModelVertex mv;
            mv.position = p[v];
            mv.normal = glm::normalize(n);
            mv.uv = palette;
            m.indices.push_back(static_cast<uint32_t>(m.vertices.size()));
            m.vertices.push_back(mv);
        }
    }
    return m;
}

} // namespace

// Task 194b round 2: auto-smoothed art (hard edges at the folds only, most Synty props) got no levels from 194b's
// first round, whose "lit off its faces" measure took the smoothing itself for an error. Now it gets real levels,
// and no triangle crosses a colour border.
TEST(LodChain, AutoSmoothedPartGetsLevels) {
    const ModelMesh m = autoSmoothedRock(30, 30.0f); // 3600 triangles
    const auto chain = khy::buildLodChain(m);
    ASSERT_GE(chain.size(), 2u);
    EXPECT_LT(chain.back().ratio, 0.5f);
    for (const khy::LodLevel& level : chain)
        for (size_t t = 0; t < level.indices.size(); t += 3) {
            EXPECT_EQ(m.vertices[level.indices[t + 1]].uv, m.vertices[level.indices[t]].uv);
            EXPECT_EQ(m.vertices[level.indices[t + 2]].uv, m.vertices[level.indices[t]].uv);
        }
}

// Kees 2026-11-26: the camera's see-through never cuts a character or what one holds. Their draws carry the
// mark in keep.y (+4); the LOD keep range under it is unchanged.
TEST(LodChain, NoCutoutMarkKeepsTheRange) {
    const glm::vec2 all = khy::lodKeepAll();
    const glm::vec2 marked = khy::lodKeepNoCutout(all);
    EXPECT_GT(marked.y, 3.0f) << "model_main.glsl reads over 3 as: never cut";
    EXPECT_FLOAT_EQ(marked.x, all.x);
    EXPECT_FLOAT_EQ(marked.y - 4.0f, all.y);
    const glm::vec2 fade = khy::lodFadeKeep(0.4f, true);
    EXPECT_LE(fade.y, 2.0f) << "a real keep range stays under the mark";
    EXPECT_FLOAT_EQ(khy::lodKeepNoCutout(fade).y - 4.0f, fade.y);
}

// CB n115 PC (BUILD): crates, boxes, a pallet and a shelf rack put on the Walls layer (models.spawn{layers}) were not
// drawn at all. With the camera fade on (CB), model_main.glsl never cuts, and it took the mark's 4 off every copy:
// a copy on a see-through layer carries no mark, so its keep range went to (0, -2) and every pixel failed the LOD test.
TEST(LodChain, ACopyOnASeeThroughLayerKeepsItsRangeWithTheCameraFadeOn) {
    const glm::vec2 all = khy::lodKeepAll();
    const glm::vec2 onLayer = shader::lodKeepMarkOff(all); // the camera fade on: nothing is cut
    EXPECT_FLOAT_EQ(onLayer.x, all.x);
    EXPECT_FLOAT_EQ(onLayer.y, all.y) << "a crate on the Walls layer, solid, is drawn";
    const glm::vec2 fade = khy::lodFadeKeep(0.4f, true);
    EXPECT_FLOAT_EQ(shader::lodKeepMarkOff(fade).y, fade.y) << "and cross-fades its levels as before";
    // a marked copy (not on a see-through layer) loses only its mark, cut or not
    EXPECT_FLOAT_EQ(shader::lodKeepMarkOff(khy::lodKeepNoCutout(all)).y, all.y);
    const glm::vec2 faded(0.0f, 8.4f); // a faded copy: model_main.glsl reads 8 + opacity itself
    EXPECT_FLOAT_EQ(shader::lodKeepMarkOff(faded).y, faded.y);
}
