#include "khy/Index.h"
#include "khy/ReflectionMarch.h"
#include "khy/Reflections.h"

#include <gtest/gtest.h>
#include <glm/gtc/matrix_transform.hpp>

#include <cmath>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <string>
#include <limits>
#include <vector>

// ENG-F02: the screen-space march of reflections (the CPU copy of
// engine/shaders/reflect.glsl), on a ray-cast view: the camera 1.5 m over a floor,
// looking along -z at a wall 8 m away (2 m wide, 2.5 m high).

namespace {

struct Scene {
    int w = 320, h = 180;
    glm::mat4 proj;
    std::vector<float> z; // view-space z per pixel, 0 = sky
    Scene() {
        proj = glm::perspective(glm::radians(60.0f), float(w) / float(h), 0.1f, 100.0f);
        proj[1][1] *= -1.0f; // Vulkan's flipped Y, as the engine draws
        const glm::mat4 inv = glm::inverse(proj);
        z.resize(khy::toIndex(w * h));
        for (int y = 0; y < h; ++y)
            for (int x = 0; x < w; ++x) {
                const glm::vec2 ndc = (glm::vec2(float(x), float(y)) + 0.5f) / glm::vec2(float(w), float(h)) * 2.0f - 1.0f;
                glm::vec4 p = inv * glm::vec4(ndc, 1.0f, 1.0f);
                const glm::vec3 d = glm::normalize(glm::vec3(p) / p.w);
                float best = std::numeric_limits<float>::max();
                if (d.y < 0.0f) best = -1.5f / d.y; // the floor
                if (d.z < 0.0f) {                    // the wall
                    const float t = -8.0f / d.z;
                    const glm::vec3 q = d * t;
                    if (std::abs(q.x) < 1.0f && q.y > -1.5f && q.y < 1.0f && t < best) best = t;
                }
                z[khy::toIndex(y * w + x)] = best < std::numeric_limits<float>::max() ? (d * best).z : 0.0f;
            }
    }
    khy::ReflectionMarchView view() const {
        khy::ReflectionMarchView v;
        v.width = w;
        v.height = h;
        v.proj = proj;
        const Scene* s = this;
        v.viewZ = [s](int x, int y) { return s->z[khy::toIndex(y * s->w + x)]; };
        return v;
    }
};

// The floor at point p reflects the view ray from the camera.
glm::vec3 mirrorOf(const glm::vec3& p) { return glm::reflect(glm::normalize(p), glm::vec3(0, 1, 0)); }

} // namespace

TEST(ReflectionMarch, TheFloorInFrontOfTheWallReflectsIt) {
    const Scene s;
    const glm::vec3 p(0.0f, -1.5f, -6.0f);
    const khy::ReflectionMarchResult r = khy::reflectionMarch(s.view(), p + glm::vec3(0, 0.01f, 0), mirrorOf(p), 48, 25.0f, 0.5f);
    ASSERT_TRUE(r.hit);
    EXPECT_FALSE(r.leftScreen);
    EXPECT_NEAR(s.view().viewZ(int(r.pixel.x), int(r.pixel.y)), -8.0f, 0.05f) << "it met the wall";
}

TEST(ReflectionMarch, ARayGoingOffScreenSaysSo) {
    // Close to the camera the reflection climbs over the wall and out of the top of the picture.
    const Scene s;
    const glm::vec3 p(0.0f, -1.5f, -2.0f);
    const khy::ReflectionMarchResult r = khy::reflectionMarch(s.view(), p + glm::vec3(0, 0.01f, 0), mirrorOf(p), 48, 25.0f, 0.5f);
    EXPECT_FALSE(r.hit);
    EXPECT_TRUE(r.leftScreen);
}

TEST(ReflectionMarch, BesideTheWallTheFloorSeesTheSky) {
    // Off to the side the reflected ray passes the wall and fades into the sky on screen.
    const Scene s;
    const glm::vec3 p(4.0f, -1.5f, -12.0f);
    const khy::ReflectionMarchResult r = khy::reflectionMarch(s.view(), p + glm::vec3(0, 0.01f, 0), mirrorOf(p), 48, 25.0f, 0.5f);
    EXPECT_FALSE(r.hit);
}

TEST(ReflectionMarch, ThinnerThanTheWallIsBehindIt) {
    // With no thickness to speak of the wall can't be met from in front of it in a few steps' gap:
    // the march needs its thickness to tell "behind the surface" from "past it".
    const Scene s;
    const glm::vec3 p(0.0f, -1.5f, -6.0f);
    EXPECT_FALSE(khy::reflectionMarch(s.view(), p + glm::vec3(0, 0.01f, 0), mirrorOf(p), 48, 25.0f, 0.0f).hit);
}

TEST(Reflections, NamesAndDefaults) {
    EXPECT_EQ(khy::reflectionsFromName("screen", khy::Reflections::Off), khy::Reflections::Screen);
    EXPECT_EQ(khy::reflectionsFromName("khy", khy::Reflections::Off), khy::Reflections::Khy);
    EXPECT_EQ(khy::reflectionsFromName("classic", khy::Reflections::Off), khy::Reflections::Classic);
    EXPECT_EQ(khy::reflectionsFromName("mirror", khy::Reflections::Screen), khy::Reflections::Screen);
    const khy::ReflectionSettings d;
    EXPECT_LT(d.maxRoughness, 0.5f);
    EXPECT_GT(d.steps, 16);
}

// G114: dungeon_demo gave "OpRayQueryInitializeKHR Ray Tmax is NaN" 10 times on the PC. Every ray query in the
// engine's shaders must check its arguments first (rayArgsOk, engine/shaders/ray_trace.glsl): the word stands in
// the few lines before each rayQueryInitializeEXT, so a new query that skips the check fails here.
TEST(RayQueries, EveryInitializeIsGuarded) {
    const std::filesystem::path dir = std::filesystem::path(KHY_SOURCE_DIR) / "engine" / "shaders";
    int calls = 0;
    for (const auto& e : std::filesystem::directory_iterator(dir)) {
        if (!e.is_regular_file()) continue;
        std::ifstream f(e.path());
        std::stringstream ss;
        ss << f.rdbuf();
        const std::string text = ss.str();
        for (size_t at = text.find("rayQueryInitializeEXT("); at != std::string::npos; at = text.find("rayQueryInitializeEXT(", at + 1)) {
            const size_t from = at > 700 ? at - 700 : 0; // about the 8 lines before the call
            ++calls;
            EXPECT_NE(text.substr(from, at - from).find("rayArgsOk"), std::string::npos)
                << e.path().filename() << ": a rayQueryInitializeEXT without rayArgsOk before it (G114)";
        }
    }
    EXPECT_GE(calls, 3) << "ray_trace.glsl has 2 and ray_selftest.comp 1";
}
