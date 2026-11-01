#include "kke/Picking.h"
#include "kke/VulkanDevice.h"
#include "kke/Xr.h"

#include <glm/gtc/constants.hpp>
#include <glm/gtc/matrix_transform.hpp>
#include <gtest/gtest.h>

#include <cmath>
#include <cstdlib>
#include <string>

// VR headsets (ENG-F20, kke/Xr.h). The maths that places the eyes is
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
    const kke::xr::Fov fov{ -half, half, half, -half };
    const glm::mat4 eye = kke::xr::eyeProjection(fov, 0.1f, 100.0f);
    const glm::mat4 engine = kke::engineProjection(60.0f, 1.0f, 0.1f, 100.0f);
    for (int c = 0; c < 4; ++c)
        for (int r = 0; r < 4; ++r) EXPECT_NEAR(eye[c][r], engine[c][r], 1e-5f) << c << "," << r;
}

// The edges of an asymmetric eye land on the edges of the image, with
// Vulkan's y down: up is the top row (-1), the inner edge the image's side.
TEST(Xr, AsymmetricEyeEdgesLandOnTheImageEdges) {
    const kke::xr::Fov fov{ -0.9f, 0.7f, 0.8f, -0.95f }; // a left eye: more to the left
    const glm::mat4 p = kke::xr::eyeProjection(fov, 0.05f, 50.0f);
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
    const glm::mat4 rig = kke::xr::rigTransform(cam, cam + glm::vec3(1.0f, -5.0f, 0.0f)); // looking +X, steeply down
    expectNear(glm::vec3(rig * glm::vec4(0, 0, 0, 1)), cam);
    expectNear(glm::vec3(rig * glm::vec4(0, 0, -1, 0)), { 1, 0, 0 }); // tracking forward = the camera's heading
    expectNear(glm::vec3(rig * glm::vec4(0, 1, 0, 0)), { 0, 1, 0 });  // up stays up
    // Straight down: no heading; facing -Z, as tracking space does.
    const glm::mat4 down = kke::xr::rigTransform(cam, cam - glm::vec3(0, 1, 0));
    expectNear(glm::vec3(down * glm::vec4(0, 0, -1, 0)), { 0, 0, -1 });
}

// An eye's view matrix sees the world from the eye on the rig: a point in
// front of the eye's pose ends up straight ahead in view space.
TEST(Xr, EyeViewLooksFromTheEyeOnTheRig) {
    const glm::mat4 rig = kke::xr::rigTransform({ 0, 0, 5 }, { 0, 0, 0 }); // camera at z=5 looking -Z
    kke::xr::Pose eye;
    eye.position = { -0.032f, 0.0f, 0.0f };                                       // left eye, 64 mm apart
    eye.orientation = glm::angleAxis(glm::radians(90.0f), glm::vec3(0, 1, 0)); // head turned left
    const kke::xr::Pose world = kke::xr::worldPose(rig, eye);
    expectNear(world.position, { -0.032f, 0.0f, 5.0f });
    const glm::mat4 view = kke::xr::eyeViewMatrix(world);
    // Turned left = looking at -X: a point 2 m to the left is 2 m ahead.
    expectNear(glm::vec3(view * glm::vec4(world.position + glm::vec3(-2, 0, 0), 1)), { 0, 0, -2 });
    expectNear(glm::vec3(view * glm::vec4(world.position, 1)), { 0, 0, 0 });
}

TEST(Xr, CoveringFovHoldsTheTallerHalf) {
    EXPECT_NEAR(kke::xr::coveringFovDegrees({ -0.8f, 0.8f, 0.7f, -0.9f }), glm::degrees(1.8f), 1e-4f);
}

// KKE_XR decides over what the game asked for; nothing is wanted by default.
TEST(Xr, WantedFollowsTheGameThenTheEnvironment) {
    const char* old = std::getenv("KKE_XR");
    const std::string saved = old ? old : "";
    setEnv("KKE_XR", "");
    EXPECT_FALSE(kke::xr::wanted());
    kke::xr::request(true);
    EXPECT_TRUE(kke::xr::wanted());
    setEnv("KKE_XR", "0");
    EXPECT_FALSE(kke::xr::wanted());
    kke::xr::request(false);
    setEnv("KKE_XR", "1");
    EXPECT_TRUE(kke::xr::wanted());
    setEnv("KKE_XR", saved);
}

// No runtime: start() says why and leaves the Vulkan device as it was, so
// the game runs flat.
TEST(Xr, NoRuntimeMeansFlatWithAReason) {
    const char* old = std::getenv("XR_RUNTIME_JSON");
    const std::string saved = old ? old : "";
    setEnv("XR_RUNTIME_JSON", "/nonexistent/openxr_runtime.json");
    kke::setVulkanDeviceNeeds({});
    std::string error;
    auto session = kke::XrSession::start("test", &error);
    EXPECT_EQ(session, nullptr);
    EXPECT_FALSE(error.empty());
    EXPECT_TRUE(kke::vulkanDeviceNeeds().instanceExtensions.empty());
    EXPECT_FALSE(static_cast<bool>(kke::vulkanDeviceNeeds().physicalDevice));
    setEnv("XR_RUNTIME_JSON", saved);
}

namespace {
kke::xr::Pose headTurned(float yawRadians, glm::vec3 position = glm::vec3(0.0f, 1.6f, 0.0f)) {
    kke::xr::Pose p;
    p.position = position;
    p.orientation = glm::angleAxis(yawRadians, glm::vec3(0.0f, 1.0f, 0.0f));
    return p;
}
} // namespace

// The HUD panel starts level in front of the head, facing it.
TEST(Xr, PanelStartsInFrontOfTheHead) {
    kke::xr::PanelFollow f;
    kke::xr::followHead(f, headTurned(0.0f));
    const kke::xr::Pose p = kke::xr::panelPose(f, 1.5f);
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
    kke::xr::PanelFollow f;
    kke::xr::followHead(f, headTurned(0.0f));
    for (int i = 0; i < 100; ++i) kke::xr::followHead(f, headTurned(0.4f));
    EXPECT_NEAR(f.yaw, 0.0f, 1e-6f);
    EXPECT_FALSE(f.moving);

    kke::xr::followHead(f, headTurned(1.2f));
    EXPECT_TRUE(f.moving);
    EXPECT_GT(f.yaw, 0.0f);
    EXPECT_LT(f.yaw, 1.2f); // a step, not a jump
    for (int i = 0; i < 100; ++i) kke::xr::followHead(f, headTurned(1.2f));
    EXPECT_NEAR(f.yaw, 1.2f, 0.02f);
    EXPECT_FALSE(f.moving);
}

// Turning past behind goes the short way round, and walking off brings it along.
TEST(Xr, PanelTakesTheShortWayAndComesAlong) {
    kke::xr::PanelFollow f;
    kke::xr::followHead(f, headTurned(3.0f));
    for (int i = 0; i < 100; ++i) kke::xr::followHead(f, headTurned(-3.0f)); // 0.28 rad away through the back
    EXPECT_NEAR(f.yaw, 3.0f, 1e-6f);
    for (int i = 0; i < 100; ++i) kke::xr::followHead(f, headTurned(-2.0f)); // 1.28 rad: follows, via pi
    EXPECT_NEAR(std::remainder(f.yaw - (-2.0f), 2.0f * glm::pi<float>()), 0.0f, 0.02f);

    kke::xr::PanelFollow g;
    kke::xr::followHead(g, headTurned(0.0f));
    for (int i = 0; i < 100; ++i) kke::xr::followHead(g, headTurned(0.0f, glm::vec3(2.0f, 1.6f, 0.0f)));
    const kke::xr::Pose p = kke::xr::panelPose(g, 1.5f);
    EXPECT_NEAR(p.position.x, 2.0f, 0.03f);
    EXPECT_NEAR(p.position.z, -1.5f, 0.03f);
}

// A pinch from the thumb and index tips, skin to skin: touching is 1,
// 4 cm apart is 0, and a hand the runtime lost never pinches.
TEST(Xr, PinchFollowsTheGapBetweenThumbAndIndex) {
    kke::xr::TrackedHand h;
    h.tracked = true;
    const auto thumb = static_cast<size_t>(kke::xr::HandJoint::ThumbTip);
    const auto index = static_cast<size_t>(kke::xr::HandJoint::IndexTip);
    h.radius[thumb] = h.radius[index] = 0.008f;
    auto gap = [&](float metres) {
        h.joints[thumb].position = glm::vec3(0.0f);
        h.joints[index].position = glm::vec3(metres + 0.016f, 0.0f, 0.0f);
        return kke::xr::pinchStrength(h);
    };
    EXPECT_FLOAT_EQ(gap(0.0f), 1.0f);
    EXPECT_FLOAT_EQ(gap(0.01f), 1.0f);
    EXPECT_NEAR(gap(0.025f), 0.5f, 1e-4f);
    EXPECT_FLOAT_EQ(gap(0.04f), 0.0f);
    EXPECT_FLOAT_EQ(gap(0.2f), 0.0f);
    gap(0.0f);
    h.tracked = false;
    EXPECT_FLOAT_EQ(kke::xr::pinchStrength(h), 0.0f);
    EXPECT_EQ(&h.joint(kke::xr::HandJoint::IndexTip), &h.joints[10]); // OpenXR's order
}
