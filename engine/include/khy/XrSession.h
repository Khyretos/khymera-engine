#pragma once

#include <glm/glm.hpp>
#include <glm/gtc/quaternion.hpp>

#include <array>
#include <cstdint>
#include <memory>
#include <string>

// VR headsets through OpenXR (ENG-F20, docs/XR.md): SteamVR, Monado, WiVRn,
// Meta's PC runtime, any runtime with XR_KHR_vulkan_enable. khy::XrSession
// is the OpenXR side (instance, session, swapchains, poses, controllers);
// khy::XrModule (khy/modules/XrModule.h) puts it into the frame: one view
// per eye, the eyes copied into the headset after the frame is drawn.
//
// Nothing happens unless a headset is asked for: KHY_XR=1, or
// xr::request() before the Application is made. Without a runtime or a
// headset the game runs flat, as before, and says why in the log.

namespace khy {

namespace xr {

// Ask for a headset (call before making the Application). KHY_XR=1 asks
// too, KHY_XR=0 refuses whatever the game asked.
void request(bool on = true);
bool wanted(); // KHY_XR if set (0 = no), else what request() asked

// An image's size in pixels.
struct Size {
    uint32_t width = 0, height = 0;
};

// A pose: where something is and which way it faces (OpenXR's axes, the
// engine's too: +Y up, -Z forward, metres).
struct Pose {
    glm::vec3 position{0.0f};
    glm::quat orientation{1.0f, 0.0f, 0.0f, 0.0f};
};

// An eye's field of view: the four angles OpenXR gives, in radians
// (left and down are negative).
struct Fov {
    float left = -0.785398f, right = 0.785398f, up = 0.785398f, down = -0.785398f;
};

// The projection of one eye (asymmetric), in the engine's convention:
// the same as engineProjection() (glm's clip depth, Y flipped for Vulkan).
glm::mat4 eyeProjection(const Fov& fov, float nearPlane, float farPlane);

// Where the player stands in the world: the game's camera position, turned
// to the camera's heading (yaw only, so the horizon stays level whatever
// the camera pitches). Tracking space is placed there: the headset's
// starting point is the camera.
glm::mat4 rigTransform(const glm::vec3& cameraPosition, const glm::vec3& cameraTarget);

// World-from-pose for something tracked (an eye, a hand) on that rig.
Pose worldPose(const glm::mat4& rig, const Pose& tracked);

// The view matrix of an eye at `world` (the inverse of its pose).
glm::mat4 eyeViewMatrix(const Pose& world);

// The narrowest symmetric vertical field of view (degrees) that holds
// `fov`: what the engine's per-view camera uses (shadow cascades).
float coveringFovDegrees(const Fov& fov);

// Where the HUD panel hangs (XrSession::setPanel): level, in front of the
// head, turned to its heading. It stays put while the head looks around,
// and swings back smoothly once the head turned more than `lag` radians
// away or walked more than half a metre, so a menu can be read without it
// chasing every glance.
struct PanelFollow {
    bool placed = false;
    bool moving = false;
    float yaw = 0.0f;       // the panel's heading (0 = -Z)
    glm::vec3 head{0.0f};   // the head position it is placed from
};
// Moves a panel to follow the head with some lag.
void followHead(PanelFollow& follow, const Pose& head, float lag = 0.6f, float rate = 0.15f);
// Where the panel is, a distance in front of the head.
Pose panelPose(const PanelFollow& follow, float distance);

// Hand tracking (XR_EXT_hand_tracking): the 26 joints of a hand, in
// OpenXR's order. Tips are the fingertips; Palm is the palm's centre.
enum class HandJoint : uint8_t {
    Palm, Wrist,
    ThumbMetacarpal, ThumbProximal, ThumbDistal, ThumbTip,
    IndexMetacarpal, IndexProximal, IndexIntermediate, IndexDistal, IndexTip,
    MiddleMetacarpal, MiddleProximal, MiddleIntermediate, MiddleDistal, MiddleTip,
    RingMetacarpal, RingProximal, RingIntermediate, RingDistal, RingTip,
    LittleMetacarpal, LittleProximal, LittleIntermediate, LittleDistal, LittleTip,
};
constexpr int kHandJoints = 26;

// A hand tracked joint by joint: whether it is seen, and each joint's pose and size.
struct TrackedHand {
    bool tracked = false;                 // the runtime sees this hand now
    std::array<Pose, kHandJoints> joints; // in tracking space
    std::array<float, kHandJoints> radius{}; // metres
    float pinch = 0.0f;                   // thumb and index together: 0 apart .. 1 touching (pinchStrength)
    // A joint's pose.
    const Pose& joint(HandJoint j) const { return joints[static_cast<size_t>(j)]; }
};

// How closed a pinch is, from the thumb and index tips: 1 touching (the
// skin gap 1 cm or less), 0 at 4 cm apart and more.
float pinchStrength(const TrackedHand& hand);

} // namespace xr

// A VR session: eyes, hands, controllers and the headset's runtime.
class XrSession {
// One hand's controller: its pose, aim and buttons.
public:
    // One per hand: 0 = left, 1 = right.
    struct Hand {
        bool active = false;   // a controller is on and its pose tracked
        xr::Pose grip;         // the palm, in tracking space
        xr::Pose aim;          // the pointing ray, in tracking space
        float trigger = 0.0f;  // 0..1
        float squeeze = 0.0f;  // 0..1 (the grip button)
        glm::vec2 stick{0.0f}; // thumbstick or trackpad, -1..1
        bool primary = false;  // A / X, or the trackpad click
        bool menu = false;
    };
    // One eye: where it is and how wide it sees.
    struct Eye {
        xr::Pose pose; // in tracking space
        xr::Fov fov;
    };

    // Makes the OpenXR instance and finds a headset, and tells the Vulkan
    // device what the runtime needs (setVulkanDeviceNeeds). Null, with
    // `error`, when there is no runtime or no headset.
    static std::unique_ptr<XrSession> start(const std::string& appName, std::string* error);
    ~XrSession();
    XrSession(const XrSession&) = delete;            // one per headset
    XrSession& operator=(const XrSession&) = delete;

    // What bind() needs from the render backend (its own header defines it: the device and queue the headset draws with).
    struct GpuBinding;
    // Once the device exists: the session, the eye swapchains, the
    // tracking space and the controller actions. `windowFormat` is the
    // window's swapchain format: the eyes get one that copies to it
    // unchanged (sRGB stays sRGB).
    // `gpu` is the render backend's (its own header defines it: the device and queue the headset draws with).
    [[nodiscard]] bool bind(const GpuBinding& gpu, std::string* error);

    // The start of a frame: runtime events, then (while the session runs)
    // xrWaitFrame, xrBeginFrame and this frame's eye and hand poses.
    // Returns true when the frame should be drawn into the headset.
    [[nodiscard]] bool beginFrame();
    bool frameBegun() const;   // beginFrame() began a frame that endFrame() has not ended
    bool shouldRender() const; // a frame is begun and the runtime wants it drawn
    // A copy from the render backend (its own header defines it).
    struct ImageCopy;
    // Copies the frame's picture into this frame's eye images, one rectangle per eye (the render backend's ImageCopy:
    // its command buffer, the image, left as it was, and the two rectangles).
    void copyEyes(const ImageCopy& from);
    // The HUD panel: what is drawn over the frame (menus, HUDs: the
    // Renderer's overlay) shown in the headset on a flat panel
    // `widthMetres` wide, `distanceMetres` in front of the player
    // (xr::followHead). On by default; a game drawing its HUD in the world
    // itself turns it off.
    void setPanel(bool on, float distanceMetres = 1.5f, float widthMetres = 1.2f);
    bool panelOn() const; // setPanel() turned it on
    // Copies the overlay picture (premultiplied alpha, the window's format, left as it was) into this frame's panel image.
    void copyPanel(const ImageCopy& from);
    xr::Pose panelPose() const; // in tracking space
    // After the frame's command buffer was submitted: releases the eye
    // images and ends the frame, with the eyes when they were copied (and
    // the panel over them when it was).
    void endFrame();

    // Both eyes.
    const std::array<Eye, 2>& eyes() const;
    // A hand (0 left, 1 right).
    const Hand& hand(int i) const;
    // Bare hands, when the runtime and headset track them (Quest, Index
    // with its knuckles, Ultraleap, Monado). False when they don't: then
    // trackedHand() never says tracked. Controllers keep working either way.
    bool handTrackingAvailable() const;
    // Passthrough: the real world behind the game (XrModule::setPassthrough
    // also has the Renderer draw for it). Uses the runtime's alpha-blend
    // mode (Quest through WiVRn or ALVR, Pico, Varjo) or, on see-through
    // glasses, additive (black is see-through). False when it has neither:
    // the headset stays opaque.
    bool setPassthrough(bool on);
    bool passthroughAvailable() const; // the runtime can show the real world (alpha blend or additive)
    bool passthrough() const;          // passthrough is on now
    const xr::TrackedHand& trackedHand(int i) const; // 0 = left, 1 = right
    // Buzz a controller (0 left, 1 right) for `seconds` at `amplitude` 0..1.
    void vibrate(int hand, float amplitude, float seconds);

    // The name of the VR runtime.
    std::string runtimeName() const;
    // The name of the headset system.
    std::string systemName() const;
    // The size of an eye's image.
    xr::Size eyeExtent() const;
    // OpenXR's session state (XrSessionState: 1 idle .. 5 focused, 6 stopping).
    int state() const;
    bool running() const; // the session runs (frames are being asked for)
    // The runtime ended the session (the headset's "quit" or it was unplugged).
    bool exitRequested() const;
    uint64_t framesSubmitted() const; // frames ended with eyes in them so far

    // Tests: after the next copy, the mean colour (0..1, linear in what the
    // image holds) of each eye's image as copied, read back once the frame's
    // fence passed (call takeEyeMeans() a few frames later).
    void requestEyeReadback();
    bool takeEyeMeans(std::array<glm::vec3, 2>& means); // false until the readback is in
    // With takeEyeMeans(): the panel's mean (rgb premultiplied, a = how
    // much of it is covered), and whether it was read.
    bool panelMean(glm::vec4& mean) const;
    // With takeEyeMeans(): how much of the eyes is opaque (alpha mean, 0..1).
    float eyeCoverage() const;

private:
    XrSession();                 // start() makes them
    struct Impl;                 // the OpenXR handles (Xr.cpp)
    std::unique_ptr<Impl> m;     // them
};

} // namespace khy
