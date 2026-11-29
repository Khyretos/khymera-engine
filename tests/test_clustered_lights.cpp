#include "khy/ClusteredLights.h"
#include "khy/Steps.h"
#include "GridAt.h"

#include <gtest/gtest.h>
#include <glm/gtc/matrix_transform.hpp>

#include <algorithm>
#include <utility>
#include <vector>

// ENG-F08: many lights, forward, each pixel walking only its cell's lights.

namespace {

struct Cam {
    glm::mat4 view = glm::lookAt(glm::vec3(0, 2, 10), glm::vec3(0, 0, 0), glm::vec3(0, 1, 0));
    glm::mat4 proj;
    glm::vec2 screen{1600.0f, 900.0f};
    Cam() {
        proj = glm::perspective(glm::radians(60.0f), 16.0f / 9.0f, 0.1f, 300.0f);
        proj[1][1] *= -1.0f; // Vulkan's flipped Y
    }
    // The pixel a world point lands on and its view depth.
    std::pair<glm::vec2, float> pixelOf(const glm::vec3& p) const {
        const glm::vec4 c = proj * view * glm::vec4(p, 1.0f);
        return { (glm::vec2(c) / c.w * 0.5f + 0.5f) * screen, c.w };
    }
};

} // namespace

TEST(ClusteredLights, SlicesAreThinNearAndDeepFar) {
    const khy::ClusterGrid g;
    EXPECT_EQ(khy::clusterSlice(g, -0.5f), -1);
    EXPECT_EQ(khy::clusterSlice(g, 0.05f), 0);
    EXPECT_EQ(khy::clusterSlice(g, g.firstSlice * 0.99f), 0);
    EXPECT_EQ(khy::clusterSlice(g, g.firstSlice * 1.01f), 1);
    EXPECT_EQ(khy::clusterSlice(g, 299.0f), static_cast<int>(g.z) - 1);
    EXPECT_EQ(khy::clusterSlice(g, 300.0f), -1);
    EXPECT_FLOAT_EQ(khy::clusterSliceDepth(g, 1.0f), g.firstSlice);
    EXPECT_NEAR(khy::clusterSliceDepth(g, static_cast<float>(g.z)), g.farDistance, 1e-3f);
    EXPECT_LT(khy::clusterSliceDepth(g, 2.0f) - khy::clusterSliceDepth(g, 1.0f),
              khy::clusterSliceDepth(g, static_cast<float>(g.z)) - khy::clusterSliceDepth(g, static_cast<float>(g.z) - 1.0f));
    // Every slice boundary maps back to its own slice.
    for (uint32_t s = 1; s < g.z; ++s) EXPECT_EQ(khy::clusterSlice(g, khy::clusterSliceDepth(g, static_cast<float>(s)) * 1.0001f), static_cast<int>(s)) << s;
}

// Task 133e: starting the slices at 0.1 m spent a third of them on the first metre, so the far ones were
// 40 % deeper than each other. Ending the first one at 5 m keeps them under 20 %.
TEST(ClusteredLights, FarSlicesStayThin) {
    const khy::ClusterGrid g;
    const float last = khy::clusterSliceDepth(g, static_cast<float>(g.z)) / khy::clusterSliceDepth(g, static_cast<float>(g.z) - 1.0f);
    EXPECT_LT(last, 1.2f);
}

TEST(ClusteredLights, GridFromText) {
    const auto g = khy::parseClusterGrid("16x9x24");
    if (!g) FAIL() << "no grid for 16x9x24";
    EXPECT_EQ(g->x, 16u);
    EXPECT_EQ(g->y, 9u);
    EXPECT_EQ(g->z, 24u);
    EXPECT_FLOAT_EQ(g->firstSlice, khy::ClusterGrid{}.firstSlice);
    const auto h = khy::parseClusterGrid("32x18x48@2.5");
    if (!h) FAIL() << "no grid for 32x18x48@2.5";
    EXPECT_EQ(h->z, 48u);
    EXPECT_FLOAT_EQ(h->firstSlice, 2.5f);
    for (const char* bad : { "", "32", "32x18", "32x18x", "0x9x24", "16x9x1", "16x9x24x2", "16x9x24@", "16x9x24@0", "16x9x24@500", "a6x9x24", "16x9x24@3m", "16x9x999" })
        EXPECT_FALSE(khy::parseClusterGrid(bad).has_value()) << bad;
}

// A lamp behind the camera, past the far distance or well off to the side touches no cell; one just
// off the screen's edge whose reach comes into view does.
TEST(ClusteredLights, OnlyLightsThatReachTheViewAreKept) {
    const Cam cam;
    const khy::ClusterGrid g;
    EXPECT_TRUE(khy::clusterLightInView(g, cam.view, cam.proj, glm::vec3(0.0f, 0.0f, 0.0f), 2.0f));
    EXPECT_FALSE(khy::clusterLightInView(g, cam.view, cam.proj, glm::vec3(0.0f, 2.0f, 20.0f), 2.0f));    // behind
    EXPECT_FALSE(khy::clusterLightInView(g, cam.view, cam.proj, glm::vec3(0.0f, 0.0f, -400.0f), 5.0f));  // past 300 m
    EXPECT_FALSE(khy::clusterLightInView(g, cam.view, cam.proj, glm::vec3(60.0f, 0.0f, 0.0f), 3.0f));    // far to the right
    // Right of the view at 10 m: the edge is about 10 * tan(30) * 16 / 9 = 10.3 m off the axis.
    EXPECT_FALSE(khy::clusterLightInView(g, cam.view, cam.proj, glm::vec3(13.0f, 2.0f, 0.0f), 1.0f));
    EXPECT_TRUE(khy::clusterLightInView(g, cam.view, cam.proj, glm::vec3(13.0f, 2.0f, 0.0f), 4.0f));
}

TEST(ClusteredLights, ALightIsListedWhereItShines) {
    // A lamp with a 2 m reach on the ground: the pixel under it lists it; a point 10 m away does not.
    const Cam cam;
    const khy::ClusterGrid g;
    const std::vector<khy::ClusterLight> lights{ { glm::vec3(1.0f, 0.5f, 0.0f), 2.0f } };
    const auto cells = khy::clusterLights(g, lights, cam.view, cam.proj);
    const auto [px, depth] = cam.pixelOf(glm::vec3(1.2f, 0.0f, 0.3f));
    const int c = khy::clusterIndex(g, px, cam.screen, depth);
    ASSERT_GE(c, 0);
    EXPECT_EQ(cells[static_cast<size_t>(c)], std::vector<uint32_t>{ 0 });
    const auto [px2, depth2] = cam.pixelOf(glm::vec3(-9.0f, 0.0f, -6.0f));
    const int c2 = khy::clusterIndex(g, px2, cam.screen, depth2);
    ASSERT_GE(c2, 0);
    EXPECT_TRUE(cells[static_cast<size_t>(c2)].empty());
}

TEST(ClusteredLights, EveryLitPointFindsItsLights) {
    // Many lamps in a grid: every ground point inside a lamp's reach must find that lamp in its cell
    // (a missing light would be a hole in the lighting; extra ones only cost time).
    const Cam cam;
    const khy::ClusterGrid g;
    std::vector<khy::ClusterLight> lights;
    for (int i = -5; i <= 5; ++i)
        for (int j = -5; j <= 5; ++j) lights.push_back({ glm::vec3(static_cast<float>(i) * 2.0f, 0.3f, static_cast<float>(j) * 2.0f), 1.5f });
    const auto cells = khy::clusterLights(g, lights, cam.view, cam.proj);
    int checked = 0;
    for (const float x : khy::steps<float>(-8.0f, 8.0f, 0.37f))
        for (const float z : khy::steps<float>(-8.0f, 8.0f, 0.41f)) {
            const glm::vec3 p(x, 0.0f, z);
            const auto [px, depth] = cam.pixelOf(p);
            if (px.x < 0 || px.y < 0 || px.x >= cam.screen.x || px.y >= cam.screen.y) continue;
            const int c = khy::clusterIndex(g, px, cam.screen, depth);
            if (c < 0) continue;
            const auto& list = cells[static_cast<size_t>(c)];
            for (size_t i = 0; i < lights.size(); ++i)
                if (glm::length(p - lights[i].position) < lights[i].range) {
                    EXPECT_NE(std::find(list.begin(), list.end(), static_cast<uint32_t>(i)), list.end()) << x << " " << z;
                    ++checked;
                }
        }
    EXPECT_GT(checked, 100);
}

TEST(ClusteredLights, ACellListsFarFewerThanAllLights) {
    const Cam cam;
    const khy::ClusterGrid g;
    std::vector<khy::ClusterLight> lights;
    lights.reserve(400);
    for (int i = 0; i < 400; ++i) {
        const glm::vec2 at = khy::test::gridAt(i, 20);
        lights.push_back({ glm::vec3(at.x * 2.0f - 20.0f, 0.3f, at.y * -2.0f + 5.0f), 1.5f });
    }
    const auto cells = khy::clusterLights(g, lights, cam.view, cam.proj);
    size_t most = 0;
    for (const auto& c : cells) most = std::max(most, c.size());
    EXPECT_GT(most, 0u);
    EXPECT_LT(most, 60u);
}
