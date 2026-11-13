// Wind sway for foliage (ENG-F79, kke/WindSway.h = engine/shaders/wind_sway.glsl).

#include "kke/WindSway.h"

#include <gtest/gtest.h>

#include <cmath>

#include <glm/gtc/matrix_transform.hpp>

using kke::windSwayOffset;

TEST(WindSway, RootsStayTipsMove) {
    const glm::mat4 tree = glm::translate(glm::mat4(1.0f), glm::vec3(3.0f, 0.0f, -2.0f));
    const glm::vec4 wind(1.0f, 0.0f, 5.0f, 2.0f); // towards +x, 5 m/s
    EXPECT_EQ(windSwayOffset(glm::vec3(0.0f), tree, 1.0f, wind), glm::vec3(0.0f)) << "the root";
    const glm::vec3 mid = windSwayOffset(glm::vec3(0.0f, 1.0f, 0.0f), tree, 0.3f, wind);
    const glm::vec3 top = windSwayOffset(glm::vec3(0.0f, 4.0f, 0.0f), tree, 0.3f, wind);
    EXPECT_GT(top.x, mid.x) << "higher bends more";
    EXPECT_GT(mid.x, 0.0f) << "with the wind";
    EXPECT_EQ(top.y, 0.0f);
    EXPECT_EQ(top.z, 0.0f);
    EXPECT_LE(top.x, 0.3f * 4.0f + 0.05f) << "never more than the cap";
}

TEST(WindSway, RigidOrStillAirDoesNothing) {
    const glm::mat4 m(1.0f);
    EXPECT_EQ(windSwayOffset(glm::vec3(0.0f, 1.0f, 0.0f), m, 0.0f, glm::vec4(1, 0, 5, 1)), glm::vec3(0.0f));
    EXPECT_EQ(windSwayOffset(glm::vec3(0.0f, 1.0f, 0.0f), m, 1.0f, glm::vec4(1, 0, 0, 1)), glm::vec3(0.0f));
}

TEST(WindSway, NeighboursDontWaveInLockstep) {
    const glm::vec4 wind(0.0f, 1.0f, 4.0f, 7.0f);
    const glm::vec3 a = windSwayOffset(glm::vec3(0, 0.4f, 0), glm::translate(glm::mat4(1.0f), glm::vec3(0, 0, 0)), 1.0f, wind);
    const glm::vec3 b = windSwayOffset(glm::vec3(0, 0.4f, 0), glm::translate(glm::mat4(1.0f), glm::vec3(2.3f, 0, 1.7f)), 1.0f, wind);
    EXPECT_GT(std::abs(a.z - b.z), 1e-4f);
}
