#include "kke/modules/XrModule.h"

#include "kke/Application.h"
#include "kke/DevTools.h"
#include "kke/Log.h"
#include "kke/Viewports.h"
#include "VulkanDevice.h"
#include "Xr.h"
#include "VulkanRenderer.h"
#include "VulkanViews.h"


#include <cmath>
#include <cstdlib>
#include <string>

namespace kke {

namespace {
// Left eye on the left half of the image, right eye on the right.
constexpr ViewRect kEyeRects[2] = { { 0.0f, 0.0f, 0.5f, 1.0f }, { 0.5f, 0.0f, 0.5f, 1.0f } };
} // namespace

XrModule::XrModule(std::unique_ptr<XrSession> session) : m_session(std::move(session)) {}
XrModule::~XrModule() = default;

void XrModule::init(Application& app) {
    m_app = &app;
    if (!m_session) return;
    // The headset binds to the Vulkan device itself (OpenXR's Vulkan binding): XR sits on the render backend.
    VulkanRenderer& renderer = app.vulkanRenderer();
    VulkanDevice& device = renderer.device();
    std::string error;
    if (!m_session->bind(device.instance(), device.physicalDevice(), device.device(), device.queueFamilies().graphicsFamily(), 0,
                         renderer.overlayTarget().colorFormat, &error)) {
        log::get("XR")->warn("no headset: {}; the game runs flat", error);
        m_session.reset();
        return;
    }
    // The headset paces the frames (xrWaitFrame); the window waiting for
    // its own refresh as well would halve the rate.
    renderer.setVSync(false);
    // Both eyes side by side, each at the headset's own size: the scene
    // is drawn at that size, not the window's (Renderer::setHeadsetOutput).
    const VkExtent2D eye = m_session->eyeExtent();
    renderer.setHeadsetOutput({ 2 * eye.width, eye.height });
    renderer.setFrameTap([this](VkCommandBuffer cmd, const VulkanRenderer::TapImages& images) {
        if (!m_drawing) return;
        const VkRect2D rects[2] = { viewPixels(kEyeRects[0], images.extent), viewPixels(kEyeRects[1], images.extent) };
        m_session->copyEyes(cmd, images.image, images.extent, rects);
        // Menus and HUDs: on a panel in front of the player, in both eyes.
        if (images.overlay) m_session->copyPanel(cmd, images.overlay, images.overlayExtent);
    });
    app.setEyeViews([this](const Camera& player, Application::EyeView* eyes, uint32_t maxEyes) -> uint32_t {
        if (!m_drawing || maxEyes < 2) return 0;
        m_rig = xr::rigTransform(player.position, player.target);
        for (size_t i = 0; i < 2; ++i) {
            const XrSession::Eye& e = m_session->eyes()[i];
            const xr::Pose world = xr::worldPose(m_rig, e.pose);
            Application::EyeView& out = eyes[i];
            out.view = xr::eyeViewMatrix(world);
            out.proj = xr::eyeProjection(e.fov, player.nearPlane, player.farPlane);
            out.rect = kEyeRects[i];
            out.camera = player;
            out.camera.position = world.position;
            out.camera.target = world.position + world.orientation * glm::vec3(0.0f, 0.0f, -1.0f);
            out.camera.up = world.orientation * glm::vec3(0.0f, 1.0f, 0.0f);
            out.camera.fovDegrees = xr::coveringFovDegrees(e.fov);
        }
        return 2;
    });
    // A player's choice, like KKE_XR. "force" (developer builds): draw for
    // it even when the headset can't, to check the image (KKE_XR_CHECK).
    if (const char* pt = std::getenv("KKE_XR_PASSTHROUGH"); pt && *pt && pt[0] != '0') {
        if (!setPassthrough(true)) log::get("XR")->warn("passthrough asked for, but this headset can't show the room");
        if (const char* force = dev::env("KKE_XR_PASSTHROUGH"); force && std::string(force) == "force") renderer.setSeeThrough(true);
    }
    if (const char* check = dev::env("KKE_XR_CHECK"); check && *check) m_checkAt = std::strtoull(check, nullptr, 10);
    log::get("XR")->info("headset ready: {} on {}", m_session->systemName(), m_session->runtimeName());
}

void XrModule::frameStart(const UpdateContext& /*ctx*/) {
    if (!m_session) return;
    m_drawing = m_session->beginFrame();
    if (m_session->exitRequested() && !m_flatLogged) {
        log::get("XR")->info("the headset ended the session; the game goes on in the window");
        m_flatLogged = true;
    }
}

void XrModule::frameEnd() {
    if (!m_session) return;
    m_session->endFrame();
    m_drawing = false;
    if (m_checkAt == 0) return;
    if (!m_checkAsked && m_session->framesSubmitted() >= m_checkAt) {
        m_session->requestEyeReadback();
        m_checkAsked = true;
        return;
    }
    std::array<glm::vec3, 2> means{};
    if (m_checkAsked && m_session->takeEyeMeans(means)) {
        const XrSession::Eye& l = m_session->eyes()[0];
        const XrSession::Eye& r = m_session->eyes()[1];
        log::get("XR")->info("XR check: {} frames in the headset, state {}, eyes {}x{}, left eye mean ({:.3f} {:.3f} {:.3f}), "
                             "right eye mean ({:.3f} {:.3f} {:.3f}), eyes {:.3f} m apart",
                             m_session->framesSubmitted(), m_session->state(), m_session->eyeExtent().width, m_session->eyeExtent().height,
                             means[0].r, means[0].g, means[0].b, means[1].r, means[1].g, means[1].b,
                             glm::length(l.pose.position - r.pose.position));
        log::get("XR")->info("XR check: passthrough {}, eyes {:.0f}% opaque", m_session->passthrough() ? "on" : "off",
                             m_session->eyeCoverage() * 100.0f);
        if (glm::vec4 panel; m_session->panelMean(panel)) {
            const xr::Pose p = m_session->panelPose();
            const glm::vec3 look = l.pose.orientation * glm::vec3(0.0f, 0.0f, -1.0f);
            const glm::vec3 facing = p.orientation * glm::vec3(0.0f, 0.0f, -1.0f);
            log::get("XR")->info("XR check: HUD panel {:.0f}% covered, mean ({:.3f} {:.3f} {:.3f}), {:.2f} m from the head, "
                                 "heading {:.0f} deg (the head's {:.0f} deg)",
                                 panel.a * 100.0f, panel.r, panel.g, panel.b, glm::length(p.position - (l.pose.position + r.pose.position) * 0.5f),
                                 glm::degrees(std::atan2(-facing.x, -facing.z)), glm::degrees(std::atan2(-look.x, -look.z)));
        } else {
            log::get("XR")->info("XR check: no HUD panel in the headset");
        }
        for (int h = 0; h < 2; ++h) {
            const XrSession::Hand& hand = m_session->hand(h);
            const xr::Pose w = handInWorld(h);
            log::get("XR")->info("XR check: {} hand {}, in the world at ({:.2f} {:.2f} {:.2f}), trigger {:.2f}", h == 0 ? "left" : "right",
                                 hand.active ? "tracked" : "not tracked", w.position.x, w.position.y, w.position.z, hand.trigger);
        }
        if (!m_session->handTrackingAvailable()) log::get("XR")->info("XR check: no bare hand tracking");
        for (int h = 0; h < 2 && m_session->handTrackingAvailable(); ++h) {
            const xr::TrackedHand& t = m_session->trackedHand(h);
            const xr::Pose tip = handJointInWorld(h, xr::HandJoint::IndexTip);
            log::get("XR")->info("XR check: {} bare hand {}, index tip in the world at ({:.2f} {:.2f} {:.2f}), pinch {:.2f}",
                                 h == 0 ? "left" : "right", t.tracked ? "tracked" : "not tracked", tip.position.x, tip.position.y,
                                 tip.position.z, t.pinch);
        }
        m_app->window().requestClose();
        m_checkAt = 0;
    }
}

void XrModule::shutdown() {
    if (!m_app) return;
    m_app->setEyeViews({});
    m_app->vulkanRenderer().setFrameTap({});
    m_app->vulkanRenderer().setHeadsetOutput({}); // back to the window's size
    m_app->renderer().setSeeThrough(false);
    m_session.reset(); // the swapchains go before the device (the Application waited for the GPU)
}

bool XrModule::active() const { return m_session && m_session->running(); }

xr::Pose XrModule::handInWorld(int hand, bool aim) const {
    if (!m_session) return {};
    const XrSession::Hand& h = m_session->hand(hand);
    return xr::worldPose(m_rig, aim ? h.aim : h.grip);
}

xr::Pose XrModule::handJointInWorld(int hand, xr::HandJoint joint) const {
    if (!m_session) return {};
    return xr::worldPose(m_rig, m_session->trackedHand(hand).joint(joint));
}

bool XrModule::setPassthrough(bool on) {
    if (!m_session || !m_app) return !on;
    const bool ok = m_session->setPassthrough(on);
    m_app->renderer().setSeeThrough(m_session->passthrough());
    return ok;
}

xr::Pose XrModule::headInWorld() const {
    if (!m_session) return {};
    const auto& e = m_session->eyes();
    xr::Pose head;
    head.position = (e[0].pose.position + e[1].pose.position) * 0.5f;
    head.orientation = e[0].pose.orientation;
    return xr::worldPose(m_rig, head);
}

} // namespace kke
