// The lightmap baker for still levels (khy/Lightmap.h, task 87 step 1).
#include "TestEnv.h"
#include "khy/Lightmap.h"
#include "khy/LightmapPlaces.h"
#include "khy/SpotLight.h"
#include "khy/Mesh.h"
#include "khy/ModelAsset.h"

#include <glm/gtc/matrix_transform.hpp>
#include <gtest/gtest.h>

#include <stb_image.h>

#include <cmath>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <algorithm>
#include <cstdio>
#include <optional>
#include <string>
#include <vector>

namespace {

// A flat n x n grid of 1 m quads in the XZ plane, centred on the origin, facing up.
khy::LightmapMesh ground(int n) {
    khy::LightmapMesh m;
    const float half = float(n) * 0.5f;
    for (int z = 0; z <= n; ++z)
        for (int x = 0; x <= n; ++x) {
            m.positions.emplace_back(float(x) - half, 0.0f, float(z) - half);
            m.normals.emplace_back(0.0f, 1.0f, 0.0f);
        }
    for (int z = 0; z < n; ++z)
        for (int x = 0; x < n; ++x) {
            const uint32_t a = uint32_t(z * (n + 1) + x), b = a + 1, c = a + uint32_t(n + 1), d = c + 1;
            for (uint32_t i : { a, c, b, b, c, d }) m.indices.push_back(i);
        }
    return m;
}

// A closed box from `lo` to `hi`, faces outward, flat normals (four corners of its own per face).
khy::LightmapMesh box(glm::vec3 lo, glm::vec3 hi) {
    khy::LightmapMesh m;
    auto face = [&](glm::vec3 n, glm::vec3 a, glm::vec3 b, glm::vec3 c, glm::vec3 d) {
        const uint32_t base = uint32_t(m.positions.size());
        for (const glm::vec3& p : { a, b, c, d }) {
            m.positions.push_back(p);
            m.normals.push_back(n);
        }
        // a b c d go round the face; both triangles turn the way that faces `n`.
        const glm::vec3 turn = glm::cross(b - a, c - a);
        if (glm::dot(turn, n) > 0.0f)
            for (uint32_t i : { 0u, 1u, 2u, 0u, 2u, 3u }) m.indices.push_back(base + i);
        else
            for (uint32_t i : { 0u, 2u, 1u, 0u, 3u, 2u }) m.indices.push_back(base + i);
    };
    const glm::vec3 l = lo, h = hi;
    face({ 0, 1, 0 }, { l.x, h.y, l.z }, { h.x, h.y, l.z }, { h.x, h.y, h.z }, { l.x, h.y, h.z });
    face({ 0, -1, 0 }, { l.x, l.y, l.z }, { h.x, l.y, l.z }, { h.x, l.y, h.z }, { l.x, l.y, h.z });
    face({ 1, 0, 0 }, { h.x, l.y, l.z }, { h.x, h.y, l.z }, { h.x, h.y, h.z }, { h.x, l.y, h.z });
    face({ -1, 0, 0 }, { l.x, l.y, l.z }, { l.x, h.y, l.z }, { l.x, h.y, h.z }, { l.x, l.y, h.z });
    face({ 0, 0, 1 }, { l.x, l.y, h.z }, { h.x, l.y, h.z }, { h.x, h.y, h.z }, { l.x, h.y, h.z });
    face({ 0, 0, -1 }, { l.x, l.y, l.z }, { h.x, l.y, l.z }, { h.x, h.y, l.z }, { l.x, h.y, l.z });
    return m;
}

// Where world point `p` (on mesh `mesh`) lands in the atlas, in 0..1, found through the layout's own triangles.
std::optional<glm::vec2> uvAt(const std::vector<khy::LightmapMesh>& meshes, const khy::LightmapLayout& layout, size_t mesh,
                              glm::vec3 p) {
    const auto& placed = layout.meshes[mesh];
    for (size_t i = 0; i + 2 < placed.indices.size(); i += 3) {
        glm::vec3 q[3];
        glm::vec2 uv[3];
        for (int k = 0; k < 3; ++k) {
            q[k] = meshes[mesh].positions[placed.from[placed.indices[i + size_t(k)]]];
            uv[k] = placed.uv[placed.indices[i + size_t(k)]];
        }
        // In the plane of the ground (XZ).
        const glm::vec2 a(q[0].x, q[0].z), b(q[1].x, q[1].z), c(q[2].x, q[2].z), x(p.x, p.z);
        const float d = (b.x - a.x) * (c.y - a.y) - (c.x - a.x) * (b.y - a.y);
        if (std::fabs(d) < 1e-9f) continue;
        const float b1 = ((x.x - a.x) * (c.y - a.y) - (c.x - a.x) * (x.y - a.y)) / d;
        const float b2 = ((b.x - a.x) * (x.y - a.y) - (x.x - a.x) * (b.y - a.y)) / d;
        if (b1 < 0.0f || b2 < 0.0f || b1 + b2 > 1.0f) continue;
        return (1.0f - b1 - b2) * uv[0] + b1 * uv[1] + b2 * uv[2];
    }
    return std::nullopt;
}

glm::vec3 lightAt(const khy::LightmapImage& image, glm::vec2 uv) {
    const uint32_t x = std::min(image.width - 1, uint32_t(uv.x * float(image.width)));
    const uint32_t y = std::min(image.height - 1, uint32_t(uv.y * float(image.height)));
    return image.at(x, y);
}

float brightness(glm::vec3 c) { return 0.2126f * c.r + 0.7152f * c.g + 0.0722f * c.b; }

// The scene of most tests: a 10 m ground with a 2 m block held 0.5 m over its middle, the sun straight overhead.
struct Scene {
    std::vector<khy::LightmapMesh> meshes{ ground(10), box({ -1.0f, 0.5f, -1.0f }, { 1.0f, 2.5f, 1.0f }) };
    khy::LightmapLights lights;
    Scene() { lights.sunDirection = { 0.0f, 1.0f, 0.0f }; }
};

} // namespace

TEST(Lightmap, TheLayoutPutsEveryTriangleInsideOneAtlas) {
    Scene s;
    const khy::LightmapLayout layout = khy::layoutLightmap(s.meshes, { .texelsPerMeter = 8.0f });
    ASSERT_EQ(layout.error, "");
    ASSERT_GT(layout.width, 0u);
    ASSERT_GT(layout.height, 0u);
    ASSERT_EQ(layout.meshes.size(), 2u);
    for (size_t m = 0; m < 2; ++m) {
        const auto& placed = layout.meshes[m];
        EXPECT_EQ(placed.indices.size(), s.meshes[m].indices.size()) << "mesh " << m << " kept its triangles";
        ASSERT_EQ(placed.uv.size(), placed.from.size());
        for (size_t v = 0; v < placed.uv.size(); ++v) {
            EXPECT_LT(placed.from[v], s.meshes[m].positions.size());
            EXPECT_GE(placed.uv[v].x, 0.0f);
            EXPECT_LE(placed.uv[v].x, 1.0f);
            EXPECT_GE(placed.uv[v].y, 0.0f);
            EXPECT_LE(placed.uv[v].y, 1.0f);
        }
    }
    // 100 m^2 of ground + 24 m^2 of block at 8 texels a metre: at least that many texels (padding comes on top).
    EXPECT_GE(double(layout.width) * layout.height, 124.0 * 64.0);
}

TEST(Lightmap, EveryTriangleLightsTexelsOfItsOwn) {
    Scene s;
    const khy::LightmapLayout layout = khy::layoutLightmap(s.meshes, { .texelsPerMeter = 8.0f });
    ASSERT_EQ(layout.error, "");
    khy::LightmapBakeOptions options;
    options.skyRays = 4;
    const khy::LightmapImage image = khy::bakeLightmap(s.meshes, layout, s.lights, options);
    ASSERT_EQ(image.width, layout.width);
    size_t missed = 0, triangles = 0;
    for (size_t m = 0; m < s.meshes.size(); ++m) {
        const auto& placed = layout.meshes[m];
        for (size_t i = 0; i + 2 < placed.indices.size(); i += 3, ++triangles) {
            const glm::vec2 mid = (placed.uv[placed.indices[i]] + placed.uv[placed.indices[i + 1]] + placed.uv[placed.indices[i + 2]]) / 3.0f;
            const uint32_t x = std::min(image.width - 1, uint32_t(mid.x * float(image.width)));
            const uint32_t y = std::min(image.height - 1, uint32_t(mid.y * float(image.height)));
            if (!image.covered[size_t(y) * image.width + x]) ++missed;
        }
    }
    EXPECT_EQ(missed, 0u) << "of " << triangles << " triangles";
}

TEST(Lightmap, GroundUnderABlockIsDarkerThanOpenGround) {
    Scene s;
    const khy::LightmapLayout layout = khy::layoutLightmap(s.meshes, { .texelsPerMeter = 8.0f });
    ASSERT_EQ(layout.error, "");
    const khy::LightmapImage image = khy::bakeLightmap(s.meshes, layout, s.lights);
    const auto under = uvAt(s.meshes, layout, 0, { 0.1f, 0.0f, 0.1f });
    const auto open = uvAt(s.meshes, layout, 0, { 4.1f, 0.0f, 4.1f });
    if (!(under && open)) FAIL() << "nothing there";
    const float u = brightness(lightAt(image, *under)), o = brightness(lightAt(image, *open));
    std::printf("lightmap: ground under the block %.3f, open ground %.3f (sun %.2f + sky %.2f)\n", double(u), double(o),
                double(brightness(s.lights.sunColor)), double(brightness(s.lights.skyColor)));
    // Open ground: the whole sun and nearly the whole sky (the block covers a little of it from 4 m off).
    EXPECT_NEAR(o, brightness(s.lights.sunColor) + brightness(s.lights.skyColor), 0.1f);
    // Under it: no sun, and the block hides most of the sky straight above.
    EXPECT_LT(u, brightness(s.lights.skyColor));
    EXPECT_GT(u, 0.0f) << "sky from the sides still reaches under";
}

TEST(Lightmap, ALampLightsOnlyWithinItsRangeAndNotThroughTheBlock) {
    Scene s;
    s.lights.sunColor = glm::vec3(0.0f);
    s.lights.skyColor = glm::vec3(0.0f);
    s.lights.points.push_back({ .position = { -3.0f, 1.5f, 0.0f }, .color = { 4.0f, 4.0f, 4.0f }, .range = 5.0f });
    const khy::LightmapLayout layout = khy::layoutLightmap(s.meshes, { .texelsPerMeter = 8.0f });
    ASSERT_EQ(layout.error, "");
    const khy::LightmapImage image = khy::bakeLightmap(s.meshes, layout, s.lights);
    const auto near = uvAt(s.meshes, layout, 0, { -3.1f, 0.0f, 0.1f });
    const auto behind = uvAt(s.meshes, layout, 0, { 1.6f, 0.0f, 0.1f }); // 4.6 m off, the block between at lamp height
    const auto far = uvAt(s.meshes, layout, 0, { -3.1f, 0.0f, 4.6f });  // 4.8 m off, open
    if (!(near && behind && far)) FAIL() << "nothing there";
    EXPECT_GT(brightness(lightAt(image, *near)), 1.0f);
    EXPECT_GT(brightness(lightAt(image, *near)), brightness(lightAt(image, *far)));
    EXPECT_EQ(brightness(lightAt(image, *behind)), 0.0f) << "the block stands between";
    const auto beyond = uvAt(s.meshes, layout, 0, { -3.1f, 0.0f, -4.9f }); // 5.13 m off
    if (!beyond) FAIL() << "nothing there";
    EXPECT_EQ(brightness(lightAt(image, *beyond)), 0.0f) << "past the lamp's range";
}

TEST(Lightmap, ASpotLampLightsOnlyInsideItsCone) {
    Scene s;
    s.lights.sunColor = glm::vec3(0.0f);
    s.lights.skyColor = glm::vec3(0.0f);
    // 3 m up, pointing straight down: full light within 20 degrees, none past 30.
    s.lights.points.push_back({ .position = { -3.0f, 3.0f, 0.0f }, .color = { 4.0f, 4.0f, 4.0f }, .range = 8.0f,
                                .cone = khy::spotCone({ 0.0f, -1.0f, 0.0f }, 20.0f, 30.0f) });
    const khy::LightmapLayout layout = khy::layoutLightmap(s.meshes, { .texelsPerMeter = 8.0f });
    ASSERT_EQ(layout.error, "");
    const khy::LightmapImage image = khy::bakeLightmap(s.meshes, layout, s.lights);
    const auto inside = uvAt(s.meshes, layout, 0, { -3.1f, 0.0f, 0.9f });  // about 18 degrees off the axis
    const auto outside = uvAt(s.meshes, layout, 0, { -3.1f, 0.0f, 2.6f }); // about 41 degrees off
    if (!(inside && outside)) FAIL() << "nothing there";
    EXPECT_GT(brightness(lightAt(image, *inside)), 0.5f);
    EXPECT_EQ(brightness(lightAt(image, *outside)), 0.0f) << "past the outer cone";
    // The same lamp all round lights that spot.
    s.lights.points[0].cone = glm::vec4(0.0f, 0.0f, 0.0f, 1.0f);
    const khy::LightmapImage round = khy::bakeLightmap(s.meshes, layout, s.lights);
    EXPECT_GT(brightness(lightAt(round, *outside)), 0.1f);
}

TEST(Lightmap, TheSameSeedBakesTheSamePictureOnAnyNumberOfThreads) {
    Scene s;
    const khy::LightmapLayout layout = khy::layoutLightmap(s.meshes, { .texelsPerMeter = 4.0f });
    ASSERT_EQ(layout.error, "");
    khy::LightmapBakeOptions one;
    one.threads = 1;
    one.skyRays = 16;
    khy::LightmapBakeOptions three = one;
    three.threads = 3;
    const khy::LightmapImage a = khy::bakeLightmap(s.meshes, layout, s.lights, one);
    const khy::LightmapImage b = khy::bakeLightmap(s.meshes, layout, s.lights, three);
    ASSERT_EQ(a.texels.size(), b.texels.size());
    size_t differ = 0;
    for (size_t i = 0; i < a.texels.size(); ++i)
        if (a.texels[i] != b.texels[i]) ++differ;
    EXPECT_EQ(differ, 0u);
    khy::LightmapBakeOptions other = one;
    other.seed = 2;
    const khy::LightmapImage c = khy::bakeLightmap(s.meshes, layout, s.lights, other);
    size_t changed = 0;
    for (size_t i = 0; i < a.texels.size(); ++i)
        if (a.texels[i] != c.texels[i]) ++changed;
    EXPECT_GT(changed, 0u) << "another seed draws other sky rays";
}

TEST(Lightmap, DilationSpreadsLightIntoThePaddingAndLeavesCoveredTexelsAlone) {
    khy::LightmapImage image;
    image.width = 5;
    image.height = 5;
    image.texels.assign(25, glm::vec3(0.0f));
    image.covered.assign(25, 0);
    image.texels[2 * 5 + 2] = glm::vec3(2.0f);
    image.covered[2 * 5 + 2] = 1;
    image.texels[2 * 5 + 3] = glm::vec3(4.0f);
    image.covered[2 * 5 + 3] = 1;
    khy::dilateLightmap(image, 1);
    EXPECT_EQ(image.at(2, 2), glm::vec3(2.0f));
    EXPECT_EQ(image.at(3, 2), glm::vec3(4.0f));
    EXPECT_EQ(image.at(1, 2), glm::vec3(2.0f)) << "one covered neighbour";
    EXPECT_EQ(image.at(2, 1), glm::vec3(3.0f)) << "the mean of two";
    EXPECT_EQ(image.at(0, 2), glm::vec3(0.0f)) << "two out: one pass only";
    khy::dilateLightmap(image, 1);
    EXPECT_EQ(image.at(0, 2), glm::vec3(2.0f)) << "the next pass reaches it";
}

TEST(Lightmap, ABadMeshGivesAnErrorAndNoAtlas) {
    khy::LightmapMesh bad = ground(1);
    bad.indices.back() = 99;
    const khy::LightmapLayout layout = khy::layoutLightmap({ bad });
    EXPECT_NE(layout.error.find("past its positions"), std::string::npos) << layout.error;
    EXPECT_EQ(layout.width, 0u);
    EXPECT_EQ(khy::layoutLightmap({}).error, "no meshes");
    const khy::LightmapImage image = khy::bakeLightmap({ bad }, layout, {});
    EXPECT_EQ(image.width, 0u);
}

TEST(Lightmap, AModelsStillMeshesArePlacedAndItsSkinnedOnesLeftOut) {
    khy::ModelData model;
    khy::ModelMesh still;
    for (glm::vec3 p : { glm::vec3(0, 0, 0), glm::vec3(0, 0, 1), glm::vec3(1, 0, 0) }) {
        khy::ModelVertex v;
        v.position = p;
        v.normal = { 0, 1, 0 };
        still.vertices.push_back(v);
    }
    still.indices = { 0, 1, 2 };
    khy::ModelMesh moving = still;
    moving.skinned = true;
    model.meshes = { still, moving };
    const glm::mat4 place = glm::rotate(glm::translate(glm::mat4(1.0f), { 5, 0, 0 }), glm::radians(90.0f), { 1, 0, 0 });
    const khy::LightmapMesh m = khy::lightmapMesh(model, place);
    ASSERT_EQ(m.positions.size(), 3u);
    ASSERT_EQ(m.indices.size(), 3u);
    EXPECT_NEAR(m.positions[1].x, 5.0f, 1e-5f);
    EXPECT_NEAR(m.positions[1].y, -1.0f, 1e-5f) << "z turned 90 degrees about x";
    EXPECT_NEAR(m.normals[0].z, 1.0f, 1e-5f) << "up turned 90 degrees about x";
}

TEST(Lightmap, TheBakeIsWrittenAsARadianceHdrFile) {
    Scene s;
    const khy::LightmapLayout layout = khy::layoutLightmap(s.meshes, { .texelsPerMeter = 2.0f });
    ASSERT_EQ(layout.error, "");
    khy::LightmapBakeOptions options;
    options.skyRays = 4;
    khy::LightmapImage image = khy::bakeLightmap(s.meshes, layout, s.lights, options);
    khy::dilateLightmap(image, 2);
    const std::filesystem::path file = khy_test::ownTemp("lightmap") / "park.hdr";
    ASSERT_TRUE(khy::writeLightmapHdr(image, file));
    std::string head(10, '\0');
    {
        std::ifstream in(file, std::ios::binary); // closed before the folder goes: Windows removes no open file
        in.read(head.data(), 10);
    }
    EXPECT_EQ(head, "#?RADIANCE");
    std::filesystem::remove_all(file.parent_path());
}

// Step 2: the mask the lit shader draws with (docs/LIGHTMAPS.md "Drawing").

TEST(Lightmap, TheMaskSaysHowMuchOfTheSunAndTheSkyEachSpotSees) {
    Scene s;
    const khy::LightmapLayout layout = khy::layoutLightmap(s.meshes, { .texelsPerMeter = 8.0f });
    ASSERT_EQ(layout.error, "");
    khy::LightmapBakeOptions options;
    options.sunRays = 1; // the plain shadow ray: 0 or 1
    const khy::LightmapImage mask = khy::bakeLightmask(s.meshes, layout, { 0.0f, 1.0f, 0.0f }, options);
    ASSERT_EQ(mask.width, layout.width);
    const auto under = uvAt(s.meshes, layout, 0, { 0.1f, 0.0f, 0.1f });
    const auto open = uvAt(s.meshes, layout, 0, { 4.1f, 0.0f, 4.1f });
    if (!(under && open)) FAIL() << "nothing there";
    const glm::vec3 u = lightAt(mask, *under), o = lightAt(mask, *open);
    std::printf("lightmask: under the block sun %.2f sky %.2f, open ground sun %.2f sky %.2f\n", double(u.r), double(u.g), double(o.r), double(o.g));
    EXPECT_EQ(u.r, 0.0f) << "the block hides the sun";
    EXPECT_EQ(o.r, 1.0f);
    EXPECT_LT(u.g, 0.4f) << "the block hides most of the sky straight above (about 0.2)";
    EXPECT_GT(u.g, 0.05f);
    EXPECT_GT(o.g, 0.85f) << "the block, 4 m off, hides a little of it";
    size_t partial = 0;
    for (size_t i = 0; i < mask.texels.size(); ++i) {
        EXPECT_EQ(mask.texels[i].b, 0.0f);
        if (mask.covered[i] && mask.texels[i].r > 0.0f && mask.texels[i].r < 1.0f) ++partial;
    }
    EXPECT_EQ(partial, 0u) << "one sun ray: lit or not";
}

TEST(Lightmap, MoreSunRaysSoftenTheShadowsEdge) {
    Scene s;
    const khy::LightmapLayout layout = khy::layoutLightmap(s.meshes, { .texelsPerMeter = 8.0f });
    ASSERT_EQ(layout.error, "");
    khy::LightmapBakeOptions options;
    options.sunRays = 16;
    options.sunAngle = 10.0f; // a wide sun: the block's shadow on the ground (0.5 m below it) has a ~9 cm soft rim
    options.skyRays = 1;
    const khy::LightmapImage mask = khy::bakeLightmask(s.meshes, layout, { 0.0f, 1.0f, 0.0f }, options);
    size_t partial = 0;
    for (size_t i = 0; i < mask.texels.size(); ++i)
        if (mask.covered[i] && mask.texels[i].r > 0.0f && mask.texels[i].r < 1.0f) ++partial;
    EXPECT_GT(partial, 0u);
    const auto middle = uvAt(s.meshes, layout, 0, { 0.1f, 0.0f, 0.1f });
    if (!middle) FAIL() << "nothing there";
    EXPECT_EQ(lightAt(mask, *middle).r, 0.0f) << "the middle of the shadow stays dark";
}

TEST(Lightmap, TheMaskPngHoldsTheSharesAsTheyAre) {
    khy::LightmapImage mask;
    mask.width = 2;
    mask.height = 1;
    mask.texels = { glm::vec3(0.5f, 0.25f, 0.0f), glm::vec3(1.0f, 2.0f, -1.0f) };
    mask.covered = { 1, 1 };
    const std::filesystem::path file = khy_test::ownTemp("lightmask") / "mask.png";
    ASSERT_TRUE(khy::writeLightmaskPng(mask, file));
    int w = 0, h = 0, n = 0;
    stbi_uc* px = stbi_load(file.string().c_str(), &w, &h, &n, 4);
    ASSERT_NE(px, nullptr);
    EXPECT_EQ(w, 2);
    EXPECT_EQ(h, 1);
    EXPECT_EQ(px[0], 128) << "0.5 stored linear, not sRGB-encoded (the engine loads it as data)";
    EXPECT_EQ(px[1], 64);
    EXPECT_EQ(px[2], 0);
    EXPECT_EQ(px[4], 255);
    EXPECT_EQ(px[5], 255) << "clamped to 1";
    EXPECT_EQ(px[6], 0) << "clamped to 0";
    stbi_image_free(px);
    std::filesystem::remove_all(file.parent_path());
}

TEST(Lightmap, AModelsPartsComeBackCutAlongTheSeamsWithTheirOwnVertices) {
    // One model, two parts: the ground and the block, so each part's triangles are a range of the lightmap mesh.
    khy::ModelData model;
    for (const khy::LightmapMesh& from : { ground(4), box({ -1.0f, 0.5f, -1.0f }, { 1.0f, 2.5f, 1.0f }) }) {
        khy::ModelMesh part;
        for (size_t v = 0; v < from.positions.size(); ++v) {
            khy::ModelVertex vertex;
            vertex.position = from.positions[v];
            vertex.normal = from.normals[v];
            vertex.uv = glm::vec2(float(v), 0.5f); // each its own, so the copies can be traced back
            part.vertices.push_back(vertex);
        }
        part.indices = from.indices;
        model.meshes.push_back(std::move(part));
    }
    const glm::mat4 place = glm::translate(glm::mat4(1.0f), { 10.0f, 0.0f, 0.0f });
    const khy::LightmapMesh mesh = khy::lightmapMesh(model, place);
    ASSERT_EQ(mesh.partVertexStart.size(), 3u);
    ASSERT_EQ(mesh.partIndexStart.size(), 3u);
    EXPECT_EQ(mesh.partIndexStart[1], model.meshes[0].indices.size());
    const khy::LightmapLayout layout = khy::layoutLightmap({ mesh });
    ASSERT_EQ(layout.error, "");
    const std::vector<khy::LightmappedPart> parts = khy::lightmappedParts(model, mesh, layout.meshes[0]);
    ASSERT_EQ(parts.size(), 2u);
    for (size_t p = 0; p < 2; ++p) {
        const khy::LightmappedPart& part = parts[p];
        const khy::ModelMesh& src = model.meshes[p];
        EXPECT_EQ(part.indices.size(), src.indices.size()) << "part " << p << " keeps its triangles";
        EXPECT_GE(part.vertices.size(), src.vertices.size()) << "seams only add vertices";
        ASSERT_EQ(part.lightmapUv.size(), part.vertices.size());
        for (size_t v = 0; v < part.vertices.size(); ++v) {
            const size_t original = size_t(part.vertices[v].uv.x);
            ASSERT_LT(original, src.vertices.size());
            EXPECT_EQ(part.vertices[v].position, src.vertices[original].position) << "in the model's own space, not placed";
            EXPECT_GE(part.lightmapUv[v].x, 0.0f);
            EXPECT_LE(part.lightmapUv[v].x, 1.0f);
        }
        // Triangle by triangle, the same corners as the model's own.
        for (size_t i = 0; i < part.indices.size(); ++i) {
            ASSERT_LT(part.indices[i], part.vertices.size());
            EXPECT_EQ(part.vertices[part.indices[i]].position, src.vertices[src.indices[i]].position);
        }
    }
    khy::LightmapMesh handMade = mesh;
    handMade.partVertexStart.clear();
    EXPECT_TRUE(khy::lightmappedParts(model, handMade, layout.meshes[0]).empty()) << "no part ranges: nothing to cut";
}

TEST(Lightmap, TheLitShadersReadTheMaskOnlyForALightmappedCopy) {
    // The drawing half has no GPU in the tests: the shader text is checked for the pieces docs/LIGHTMAPS.md describes.
    auto read = [](const char* name) {
        std::ifstream in(std::filesystem::path(KHY_SOURCE_DIR) / "engine" / "shaders" / name);
        return std::string(std::istreambuf_iterator<char>(in), {});
    };
    const std::string pbr = read("pbr_common.glsl"), main = read("model_main.glsl"), vert = read("model.vert");
    ASSERT_FALSE(pbr.empty() || main.empty() || vert.empty());
    EXPECT_NE(pbr.find("float bakedSun = -1.0;"), std::string::npos) << "off unless a copy sets it";
    EXPECT_NE(pbr.find("thisLightShadow = min(thisLightShadow, bakedSun)"), std::string::npos) << "never lighter than baked";
    EXPECT_NE(pbr.find("* bakedSky"), std::string::npos);
    EXPECT_NE(main.find("if (cellSize < 0.0)"), std::string::npos) << "material.z -1 marks a lightmapped copy";
    EXPECT_NE(vert.find("pc.material.z < 0.0 ? inColor"), std::string::npos) << "the uv passes through unscaled";
}

TEST(Lightmap, AMeshOfVerticesComesBackWithItsAtlasPlaceAsUvAndItsOwnColours) {
    // A level built in code (the tennis park): khy::Vertex meshes drawn by khy::DynamicMeshRenderer.
    std::vector<khy::Vertex> vertices;
    std::vector<uint32_t> indices;
    khy::appendBox(vertices, indices, glm::vec3(0.0f, -0.25f, 0.0f), glm::vec3(5.0f, 0.25f, 5.0f), glm::vec3(0.5f, 0.4f, 0.3f));
    khy::appendBox(vertices, indices, glm::vec3(0.0f, 1.5f, 0.0f), glm::vec3(1.0f, 1.0f, 1.0f), glm::vec3(0.9f, 0.1f, 0.1f));
    const khy::LightmapMesh mesh = khy::lightmapMesh(vertices, indices);
    ASSERT_EQ(mesh.positions.size(), vertices.size());
    EXPECT_TRUE(mesh.partVertexStart.empty()) << "no model parts";
    const khy::LightmapLayout layout = khy::layoutLightmap({ mesh }, { .texelsPerMeter = 4.0f });
    ASSERT_EQ(layout.error, "");
    std::vector<khy::Vertex> out;
    std::vector<uint32_t> outIndices;
    khy::lightmappedVertices(vertices, layout.meshes[0], out, outIndices);
    ASSERT_EQ(outIndices.size(), indices.size());
    ASSERT_EQ(out.size(), layout.meshes[0].from.size());
    for (size_t i = 0; i < outIndices.size(); ++i) {
        ASSERT_LT(outIndices[i], out.size());
        const khy::Vertex& a = out[outIndices[i]];
        const khy::Vertex& b = vertices[indices[i]];
        EXPECT_EQ(a.position, b.position);
        EXPECT_EQ(a.color, b.color) << "its own colour, so the lit shader draws the same surface";
        EXPECT_EQ(a.normal, b.normal);
        EXPECT_GE(a.uv.x, 0.0f);
        EXPECT_LE(a.uv.x, 1.0f);
        EXPECT_GE(a.uv.y, 0.0f);
        EXPECT_LE(a.uv.y, 1.0f);
    }
}

// Task 87, the rest after step 3: the editor's bake is kept beside its picture as lightmaps/<name>.lightmap.json, which
// copies (by their ids) in which order, how fine and for which scene, so the game draws them with it again, no script.
TEST(Lightmap, ABakeIsKeptWithItsSceneAndReadBack) {
    khy::LightmapRecord r;
    r.picture = "town.png";
    r.scene = "town1";
    r.texelsPerMeter = 6.0f;
    r.padding = 3;
    r.copies = { "3f2b8c1e-0000-4000-8000-000000000001", "3f2b8c1e-0000-4000-8000-000000000002" };
    EXPECT_EQ(khy::lightmapRecordFile("lightmaps/town.png"), std::filesystem::path("lightmaps/town.lightmap.json"));

    const std::filesystem::path dir = khy_test::tempRoot() / "khy_lightmap_records";
    std::filesystem::remove_all(dir);
    std::filesystem::create_directories(dir);
    std::ofstream(dir / "town.lightmap.json") << khy::lightmapRecordJson(r);
    khy::LightmapRecord world = r;
    world.picture = "fields.png";
    world.scene.clear(); // the game's own world (no scene file)
    std::ofstream(dir / "fields.lightmap.json") << khy::lightmapRecordJson(world);
    std::ofstream(dir / "broken.lightmap.json") << "{ \"picture\": \"x.png\", \"copies\": [\"not an id\"] }";
    std::ofstream(dir / "old.lightmap.json.cleared") << khy::lightmapRecordJson(r); // set aside by Clear lightmap: not read
    std::ofstream(dir / "town.png") << "picture";

    std::vector<std::string> problems;
    const std::vector<khy::LightmapRecord> read = khy::lightmapRecordsIn(dir, &problems);
    ASSERT_EQ(read.size(), 2u);
    EXPECT_EQ(read[0].picture, "fields.png"); // by file name
    EXPECT_EQ(read[0].scene, "");
    EXPECT_EQ(read[1].picture, "town.png");
    EXPECT_EQ(read[1].scene, "town1");
    EXPECT_FLOAT_EQ(read[1].texelsPerMeter, 6.0f);
    EXPECT_EQ(read[1].maxSize, 4096u);
    EXPECT_EQ(read[1].padding, 3u);
    EXPECT_EQ(read[1].copies, r.copies) << "the order is the bake's: the same unwrap needs it";
    ASSERT_EQ(problems.size(), 1u);
    EXPECT_EQ(problems[0].rfind("broken.lightmap.json: ", 0), 0u) << problems[0];

    khy::LightmapRecord out;
    std::string why;
    EXPECT_FALSE(khy::parseLightmapRecord("{\"picture\": \"../x.png\", \"copies\": [\"3f2b8c1e-0000-4000-8000-000000000001\"]}", out, &why));
    EXPECT_FALSE(khy::parseLightmapRecord("{\"picture\": \"x.png\", \"copies\": []}", out, &why)) << "nothing to draw";
    EXPECT_FALSE(khy::parseLightmapRecord("not json", out, &why));
    std::filesystem::remove_all(dir);
}

// Row 87 round 2: the record also keeps what each copy was and where it stood, so a copy that is missing in the game
// can be laid out from it, and the copies that are there land in the atlas exactly where the bake put them.
TEST(Lightmap, AMissingCopyIsLaidOutFromItsPlaceAndTheOthersKeepTheirSpots) {
    khy::LightmapRecord r;
    r.picture = "level.png";
    r.copies = { "3f2b8c1e-0000-4000-8000-000000000001", "3f2b8c1e-0000-4000-8000-000000000002", "3f2b8c1e-0000-4000-8000-000000000003" };
    auto modelOf = [](const khy::LightmapMesh& from) {
        khy::ModelData m;
        khy::ModelMesh part;
        for (size_t v = 0; v < from.positions.size(); ++v) {
            khy::ModelVertex vertex;
            vertex.position = from.positions[v];
            vertex.normal = from.normals[v];
            part.vertices.push_back(vertex);
        }
        part.indices = from.indices;
        m.meshes.push_back(std::move(part));
        return m;
    };
    const khy::ModelData floor = modelOf(ground(4)), crate = modelOf(box({ -0.5f, 0.0f, -0.5f }, { 0.5f, 1.0f, 0.5f }));
    const std::vector<const khy::ModelData*> what = { &floor, &crate, &crate };
    const std::vector<glm::mat4> where = { glm::mat4(1.0f), glm::translate(glm::mat4(1.0f), { 2.0f, 0.0f, 1.0f }),
                                           glm::rotate(glm::translate(glm::mat4(1.0f), { -2.0f, 0.0f, -1.0f }), 0.7f, glm::vec3(0, 1, 0)) };
    std::vector<khy::LightmapCopyPlace> places;
    places.reserve(3);
    for (size_t k = 0; k < 3; ++k) places.push_back({ "level.lua#" + std::to_string(k + 1), k ? "models/crate.obj" : "models/floor.obj", where[k] });
    const std::string text = khy::lightmapRecordJson(r, places);
    khy::LightmapRecord back;
    ASSERT_TRUE(khy::parseLightmapRecord(text, back)) << "a record with places is still a record";
    EXPECT_EQ(back.copies, r.copies);
    const std::vector<khy::LightmapCopyPlace> read = khy::lightmapRecordPlaces(text);
    ASSERT_EQ(read.size(), 3u);
    EXPECT_EQ(read[2].key, "level.lua#3");
    EXPECT_EQ(read[1].model, "models/crate.obj");
    for (int c = 0; c < 4; ++c)
        for (int e = 0; e < 4; ++e) EXPECT_FLOAT_EQ(read[2].place[c][e], where[2][c][e]);
    EXPECT_TRUE(khy::lightmapRecordPlaces(khy::lightmapRecordJson(r)).empty()) << "a record from before has none";
    khy::LightmapRecord two = r;
    two.copies.pop_back();
    EXPECT_TRUE(khy::lightmapRecordPlaces(khy::lightmapRecordJson(two, places)).empty()) << "not one per copy: none";

    // The bake's atlas, and the game's with copy 2 missing (laid out from its place): copies 1 and 3 land the same.
    std::vector<khy::LightmapMesh> baked, game;
    for (size_t k = 0; k < 3; ++k) {
        baked.push_back(khy::lightmapMesh(*what[k], where[k]));
        game.push_back(khy::lightmapMesh(*what[k], k == 1 ? read[k].place : where[k]));
    }
    const khy::LightmapLayout a = khy::layoutLightmap(baked, { .texelsPerMeter = 6.0f }), b = khy::layoutLightmap(game, { .texelsPerMeter = 6.0f });
    ASSERT_TRUE(a.error.empty() && b.error.empty());
    ASSERT_EQ(a.width, b.width);
    for (size_t k : { size_t(0), size_t(2) }) {
        ASSERT_EQ(a.meshes[k].uv.size(), b.meshes[k].uv.size());
        for (size_t v = 0; v < a.meshes[k].uv.size(); ++v) EXPECT_EQ(a.meshes[k].uv[v], b.meshes[k].uv[v]) << "copy " << k << " vertex " << v;
    }
    // Left out instead (the old way could only drop the copy): the others move in the atlas, so the picture can't be reused.
    const khy::LightmapLayout c = khy::layoutLightmap({ baked[0], baked[2] }, { .texelsPerMeter = 6.0f });
    bool moved = c.width != a.width || c.meshes[1].uv.size() != a.meshes[2].uv.size();
    for (size_t v = 0; !moved && v < c.meshes[1].uv.size(); ++v) moved = c.meshes[1].uv[v] != a.meshes[2].uv[v];
    EXPECT_TRUE(moved) << "without it the unwrap differs: why the missing copy is laid out from its place";
}

// Row 87 round 3: the game froze about 40 s on the CB arena while it unwrapped all 519 copies again. The bake keeps its
// layout beside the picture; read back it is the same atlas, a changed model does not fit it, a damaged file is refused.
TEST(Lightmap, TheBakesLayoutIsKeptAndReadBackTheSame) {
    const std::vector<khy::LightmapMesh> meshes = { ground(4), box({ -0.5f, 0.0f, -0.5f }, { 0.5f, 1.0f, 0.5f }) };
    const khy::LightmapLayout layout = khy::layoutLightmap(meshes, { .texelsPerMeter = 6.0f });
    ASSERT_TRUE(layout.error.empty());
    EXPECT_EQ(khy::lightmapLayoutFile("lightmaps/level.png"), std::filesystem::path("lightmaps/level.layout"));
    const std::filesystem::path dir = khy_test::tempRoot() / "khy_lightmap_layout";
    std::filesystem::remove_all(dir);
    std::filesystem::create_directories(dir);
    const std::filesystem::path file = dir / "level.layout";
    ASSERT_TRUE(khy::writeLightmapLayout(file, layout, meshes));
    khy::LightmapLayout back;
    std::vector<khy::LightmapLayoutSize> sizes;
    std::string why;
    ASSERT_TRUE(khy::readLightmapLayout(file, back, sizes, &why)) << why;
    EXPECT_EQ(back.width, layout.width);
    EXPECT_EQ(back.height, layout.height);
    EXPECT_FLOAT_EQ(back.texelsPerMeter, layout.texelsPerMeter);
    ASSERT_EQ(back.meshes.size(), 2u);
    ASSERT_EQ(sizes.size(), 2u);
    for (size_t k = 0; k < 2; ++k) {
        EXPECT_EQ(back.meshes[k].from, layout.meshes[k].from);
        EXPECT_EQ(back.meshes[k].uv, layout.meshes[k].uv);
        EXPECT_EQ(back.meshes[k].indices, layout.meshes[k].indices);
        EXPECT_TRUE(khy::layoutFits(sizes[k], meshes[k]));
    }
    EXPECT_FALSE(khy::layoutFits(sizes[0], meshes[1])) << "another mesh (a changed model) does not fit";
    EXPECT_FALSE(khy::writeLightmapLayout(dir / "x.layout", layout, { meshes[0] })) << "not the meshes it was laid out from";

    // Cut short, and not a layout at all: refused, with why.
    {
        std::ifstream in(file, std::ios::binary);
        std::string bytes((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
        std::ofstream(dir / "short.layout", std::ios::binary) << bytes.substr(0, bytes.size() - 5);
    }
    EXPECT_FALSE(khy::readLightmapLayout(dir / "short.layout", back, sizes, &why));
    EXPECT_EQ(why, "cut short");
    std::ofstream(dir / "text.layout") << "hello there, not a layout";
    EXPECT_FALSE(khy::readLightmapLayout(dir / "text.layout", back, sizes, &why));
    EXPECT_EQ(why, "not a lightmap layout");
    EXPECT_FALSE(khy::readLightmapLayout(dir / "none.layout", back, sizes, &why));
    std::filesystem::remove_all(dir);
}

// Row 87 round 3: CB's road paint, baked, came out black (it hid the ground from the sky, and paint on paint hid each
// other). Flat copies lying on another copy are left out of a bake; a floor and a crate stay in.
TEST(Lightmap, FlatPaintLyingOnSomethingIsLeftOutOfABake) {
    using B = khy::LightmapCopyBox;
    const std::vector<B> boxes = {
        B{ { -10, -0.2f, -10 }, { 10, 0.0f, 10 } },     // 0 the floor (a slab)
        B{ { -1, 0.0f, -2 }, { 1, 0.0f, 2 } },          // 1 a painted patch on it (no thickness)
        B{ { -0.1f, 0.002f, -1 }, { 0.1f, 0.002f, 1 } }, // 2 a dash on the patch
        B{ { 3, 0.0f, 3 }, { 4, 1.0f, 4 } },            // 3 a crate on the floor
        B{ { 3.2f, 1.0f, 3.2f }, { 3.8f, 1.004f, 3.8f } }, // 4 a sticker on the crate's top
        B{ { 30, 0.0f, 30 }, { 32, 0.0f, 32 } },        // 5 paint on nothing baked (terrain): it stays
        B{ { -1, 0.5f, -1 }, { 1, 0.5f, 1 } },          // 6 a flat sheet in the air over the patch: it stays
    };
    EXPECT_EQ(khy::flatDressing(boxes), (std::vector<size_t>{ 1, 2, 4 }));
    EXPECT_TRUE(khy::flatDressing({ boxes[0], boxes[3] }).empty());
}
