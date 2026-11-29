#include "khy/Picking.h"
#include "VulkanDevice.h"
#include "Xr.h"

#include <glm/gtc/constants.hpp>
#include <glm/gtc/matrix_transform.hpp>
#include <gtest/gtest.h>

#include <cmath>
#include <cstdlib>
#include <string>

// VR headsets (ENG-F20, khy/Xr.h). The maths that places the eyes is
// tested here; a run with a headset (Monado's simulated one, no hardware)
// is in docs/XR.md "Testing without a headset".

namespace {

// setenv/unsetenv are POSIX; Windows has _putenv_s ("" removes it).
void setEnv(const char* name, const std::string& value) {
#if defined(_WIN32)
    _putenv_s(name, value.c_str());
#else
    if (value.empty()) unsetenv(name);
    else setenv(name, value.c_str(), 1);
#endif
}

glm::vec3 project(const glm::mat4& proj, const glm::vec3& p) {
    const glm::vec4 c = proj * glm::vec4(p, 1.0f);
    return glm::vec3(c) / c.w;
}

void expectNear(const glm::vec3& a, const glm::vec3& b, float eps = 1e-4f) {
    EXPECT_NEAR(a.x, b.x, eps);
    EXPECT_NEAR(a.y, b.y, eps);
    EXPECT_NEAR(a.z, b.z, eps);
}

} // namespace

// A symmetric eye is exactly the engine's own projection.
TEST(Xr, SymmetricEyeMatchesEngineProjection) {
    const float half = glm::radians(30.0f);
    const khy::xr::Fov fov{ -half, half, half, -half };
    const glm::mat4 eye = khy::xr::eyeProjection(fov, 0.1f, 100.0f);
    const glm::mat4 engine = khy::engineProjection(60.0f, 1.0f, 0.1f, 100.0f);
    for (int c = 0; c < 4; ++c)
        for (int r = 0; r < 4; ++r) EXPECT_NEAR(eye[c][r], engine[c][r], 1e-5f) << c << "," << r;
}

// The edges of an asymmetric eye land on the edges of the image, with
// Vulkan's y down: up is the top row (-1), the inner edge the image's side.
TEST(Xr, AsymmetricEyeEdgesLandOnTheImageEdges) {
    const khy::xr::Fov fov{ -0.9f, 0.7f, 0.8f, -0.95f }; // a left eye: more to the left
    const glm::mat4 p = khy::xr::eyeProjection(fov, 0.05f, 50.0f);
    const float d = 3.0f;
    expectNear(glm::vec3(project(p, { d * std::tan(fov.left), 0.0f, -d }).x, 0, 0), { -1, 0, 0 });
    expectNear(glm::vec3(project(p, { d * std::tan(fov.right), 0.0f, -d }).x, 0, 0), { 1, 0, 0 });
    expectNear(glm::vec3(0, project(p, { 0.0f, d * std::tan(fov.up), -d }).y, 0), { 0, -1, 0 });
    expectNear(glm::vec3(0, project(p, { 0.0f, d * std::tan(fov.down), -d }).y, 0), { 0, 1, 0 });
}

// The rig stands at the camera, turned to its heading only: a camera
// looking down at something still gives a level horizon in the headset.
TEST(Xr, RigIsTheCameraTurnedToItsHeading) {
    const glm::vec3 cam{ 3.0f, 1.7f, -2.0f };
    const glm::mat4 rig = khy::xr::rigTransform(cam, cam + glm::vec3(1.0f, -5.0f, 0.0f)); // looking +X, steeply down
    expectNear(glm::vec3(rig * glm::vec4(0, 0, 0, 1)), cam);
    expectNear(glm::vec3(rig * glm::vec4(0, 0, -1, 0)), { 1, 0, 0 }); // tracking forward = the camera's heading
    expectNear(glm::vec3(rig * glm::vec4(0, 1, 0, 0)), { 0, 1, 0 });  // up stays up
    // Straight down: no heading; facing -Z, as tracking space does.
    const glm::mat4 down = khy::xr::rigTransform(cam, cam - glm::vec3(0, 1, 0));
    expectNear(glm::vec3(down * glm::vec4(0, 0, -1, 0)), { 0, 0, -1 });
}

// An eye's view matrix sees the world from the eye on the rig: a point in
// front of the eye's pose ends up straight ahead in view space.
TEST(Xr, EyeViewLooksFromTheEyeOnTheRig) {
    const glm::mat4 rig = khy::xr::rigTransform({ 0, 0, 5 }, { 0, 0, 0 }); // camera at z=5 looking -Z
    khy::xr::Pose eye;
    eye.position = { -0.032f, 0.0f, 0.0f };                                       // left eye, 64 mm apart
    eye.orientation = glm::angleAxis(glm::radians(90.0f), glm::vec3(0, 1, 0)); // head turned left
    const khy::xr::Pose world = khy::xr::worldPose(rig, eye);
    expectNear(world.position, { -0.032f, 0.0f, 5.0f });
    const glm::mat4 view = khy::xr::eyeViewMatrix(world);
    // Turned left = looking at -X: a point 2 m to the left is 2 m ahead.
    expectNear(glm::vec3(view * glm::vec4(world.position + glm::vec3(-2, 0, 0), 1)), { 0, 0, -2 });
    expectNear(glm::vec3(view * glm::vec4(world.position, 1)), { 0, 0, 0 });
}

TEST(Xr, CoveringFovHoldsTheTallerHalf) {
    EXPECT_NEAR(khy::xr::coveringFovDegrees({ -0.8f, 0.8f, 0.7f, -0.9f }), glm::degrees(1.8f), 1e-4f);
}

// KHY_XR decides over what the game asked for; nothing is wanted by default.
TEST(Xr, WantedFollowsTheGameThenTheEnvironment) {
    const char* old = std::getenv("KHY_XR");
    const std::string saved = old ? old : "";
    setEnv("KHY_XR", "");
    EXPECT_FALSE(khy::xr::wanted());
    khy::xr::request(true);
    EXPECT_TRUE(khy::xr::wanted());
    setEnv("KHY_XR", "0");
    EXPECT_FALSE(khy::xr::wanted());
    khy::xr::request(false);
    setEnv("KHY_XR", "1");
    EXPECT_TRUE(khy::xr::wanted());
    setEnv("KHY_XR", saved);
}

// No runtime: start() says why and leaves the Vulkan device as it was, so
// the game runs flat.
TEST(Xr, NoRuntimeMeansFlatWithAReason) {
    const char* old = std::getenv("XR_RUNTIME_JSON");
    const std::string saved = old ? old : "";
    setEnv("XR_RUNTIME_JSON", "/nonexistent/openxr_runtime.json");
    khy::setVulkanDeviceNeeds({});
    std::string error;
    auto session = khy::XrSession::start("test", &error);
    EXPECT_EQ(session, nullptr);
    EXPECT_FALSE(error.empty());
    EXPECT_TRUE(khy::vulkanDeviceNeeds().instanceExtensions.empty());
    EXPECT_FALSE(static_cast<bool>(khy::vulkanDeviceNeeds().physicalDevice));
    setEnv("XR_RUNTIME_JSON", saved);
}

namespace {
khy::xr::Pose headTurned(float yawRadians, glm::vec3 position = glm::vec3(0.0f, 1.6f, 0.0f)) {
    khy::xr::Pose p;
    p.position = position;
    p.orientation = glm::angleAxis(yawRadians, glm::vec3(0.0f, 1.0f, 0.0f));
    return p;
}
} // namespace

// The HUD panel starts level in front of the head, facing it.
TEST(Xr, PanelStartsInFrontOfTheHead) {
    khy::xr::PanelFollow f;
    khy::xr::followHead(f, headTurned(0.0f));
    const khy::xr::Pose p = khy::xr::panelPose(f, 1.5f);
    EXPECT_NEAR(p.position.x, 0.0f, 1e-5f);
    EXPECT_NEAR(p.position.y, 1.6f, 1e-5f);
    EXPECT_NEAR(p.position.z, -1.5f, 1e-5f);
    // An OpenXR quad shows its front along its +Z: back at the head.
    const glm::vec3 front = p.orientation * glm::vec3(0.0f, 0.0f, 1.0f);
    EXPECT_NEAR(front.z, 1.0f, 1e-5f);
}

// A glance aside leaves it where it is; turning away brings it round,
// smoothly, until it is in front again.
TEST(Xr, PanelStaysForAGlanceAndFollowsATurn) {
    khy::xr::PanelFollow f;
    khy::xr::followHead(f, headTurned(0.0f));
    for (int i = 0; i < 100; ++i) khy::xr::followHead(f, headTurned(0.4f));
    EXPECT_NEAR(f.yaw, 0.0f, 1e-6f);
    EXPECT_FALSE(f.moving);

    khy::xr::followHead(f, headTurned(1.2f));
    EXPECT_TRUE(f.moving);
    EXPECT_GT(f.yaw, 0.0f);
    EXPECT_LT(f.yaw, 1.2f); // a step, not a jump
    for (int i = 0; i < 100; ++i) khy::xr::followHead(f, headTurned(1.2f));
    EXPECT_NEAR(f.yaw, 1.2f, 0.02f);
    EXPECT_FALSE(f.moving);
}

// Turning past behind goes the short way round, and walking off brings it along.
TEST(Xr, PanelTakesTheShortWayAndComesAlong) {
    khy::xr::PanelFollow f;
    khy::xr::followHead(f, headTurned(3.0f));
    for (int i = 0; i < 100; ++i) khy::xr::followHead(f, headTurned(-3.0f)); // 0.28 rad away through the back
    EXPECT_NEAR(f.yaw, 3.0f, 1e-6f);
    for (int i = 0; i < 100; ++i) khy::xr::followHead(f, headTurned(-2.0f)); // 1.28 rad: follows, via pi
    EXPECT_NEAR(std::remainder(f.yaw - (-2.0f), 2.0f * glm::pi<float>()), 0.0f, 0.02f);

    khy::xr::PanelFollow g;
    khy::xr::followHead(g, headTurned(0.0f));
    for (int i = 0; i < 100; ++i) khy::xr::followHead(g, headTurned(0.0f, glm::vec3(2.0f, 1.6f, 0.0f)));
    const khy::xr::Pose p = khy::xr::panelPose(g, 1.5f);
    EXPECT_NEAR(p.position.x, 2.0f, 0.03f);
    EXPECT_NEAR(p.position.z, -1.5f, 0.03f);
}

// A pinch from the thumb and index tips, skin to skin: touching is 1,
// 4 cm apart is 0, and a hand the runtime lost never pinches.
TEST(Xr, PinchFollowsTheGapBetweenThumbAndIndex) {
    khy::xr::TrackedHand h;
    h.tracked = true;
    const auto thumb = static_cast<size_t>(khy::xr::HandJoint::ThumbTip);
    const auto index = static_cast<size_t>(khy::xr::HandJoint::IndexTip);
    h.radius[thumb] = h.radius[index] = 0.008f;
    auto gap = [&](float metres) {
        h.joints[thumb].position = glm::vec3(0.0f);
        h.joints[index].position = glm::vec3(metres + 0.016f, 0.0f, 0.0f);
        return khy::xr::pinchStrength(h);
    };
    EXPECT_FLOAT_EQ(gap(0.0f), 1.0f);
    EXPECT_FLOAT_EQ(gap(0.01f), 1.0f);
    EXPECT_NEAR(gap(0.025f), 0.5f, 1e-4f);
    EXPECT_FLOAT_EQ(gap(0.04f), 0.0f);
    EXPECT_FLOAT_EQ(gap(0.2f), 0.0f);
    gap(0.0f);
    h.tracked = false;
    EXPECT_FLOAT_EQ(khy::xr::pinchStrength(h), 0.0f);
    EXPECT_EQ(&h.joint(khy::xr::HandJoint::IndexTip), &h.joints[10]); // OpenXR's order
}
