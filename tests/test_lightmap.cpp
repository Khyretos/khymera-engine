// The lightmap baker for still levels (khy/Lightmap.h, task 87 step 1).
#include "TestEnv.h"
#include "khy/Lightmap.h"
#include "khy/ModelAsset.h"

#include <glm/gtc/matrix_transform.hpp>
#include <gtest/gtest.h>

#include <cmath>
#include <filesystem>
#include <fstream>
#include <algorithm>
#include <cstdio>
#include <optional>
#include <string>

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
            q[k] = meshes[mesh].positions[placed.from[placed.indices[i + k]]];
            uv[k] = placed.uv[placed.indices[i + k]];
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
    ASSERT_TRUE(under && open);
    const float u = brightness(lightAt(image, *under)), o = brightness(lightAt(image, *open));
    std::printf("lightmap: ground under the block %.3f, open ground %.3f (sun %.2f + sky %.2f)\n", u, o,
                brightness(s.lights.sunColor), brightness(s.lights.skyColor));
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
    ASSERT_TRUE(near && behind && far);
    EXPECT_GT(brightness(lightAt(image, *near)), 1.0f);
    EXPECT_GT(brightness(lightAt(image, *near)), brightness(lightAt(image, *far)));
    EXPECT_EQ(brightness(lightAt(image, *behind)), 0.0f) << "the block stands between";
    const auto beyond = uvAt(s.meshes, layout, 0, { -3.1f, 0.0f, -4.9f }); // 5.13 m off
    ASSERT_TRUE(beyond);
    EXPECT_EQ(brightness(lightAt(image, *beyond)), 0.0f) << "past the lamp's range";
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
    std::ifstream in(file, std::ios::binary);
    std::string head(10, '\0');
    in.read(head.data(), 10);
    EXPECT_EQ(head, "#?RADIANCE");
    std::filesystem::remove_all(file.parent_path());
}
