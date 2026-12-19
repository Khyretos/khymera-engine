#pragma once

#include "khy/Module.h"
#include "khy/XrSession.h"

#include <memory>

namespace khy {

// Puts a VR headset into the frame (ENG-F20, docs/XR.md). The Application
// adds it by itself when a headset was asked for (KHY_XR=1 or
// xr::request()) and found; a game never makes one.
//
// Each frame: xrWaitFrame paces the loop to the headset; the two eyes are
// drawn as two views side by side (the game's camera is where the head
// started, turned to the camera's heading, so a game moves the player by
// moving camera() as usual); the finished image's halves are copied into
// the headset's eye images, and the window shows both eyes. The eyes
// render at the window's size, scaled to the headset's: a bigger window is
// a sharper headset.
class XrModule : public Module {
public:
    explicit XrModule(std::unique_ptr<XrSession> session);
    ~XrModule() override;

    const char* name() const override { return "XR"; }
    const char* glTierLoss() const override { return "the VR headset: OpenXR takes Vulkan images"; } // never added on GL; said if it were
    void init(Application& app) override;
    void frameStart(const UpdateContext& ctx) override;
    void frameEnd() override;
    void shutdown() override;

    // Null when the headset could not be set up (the game runs flat).
    XrSession* session() { return m_session.get(); }
    // True while the headset shows this game.
    bool active() const;
    // A hand's palm (or its pointing ray, aim = true) in the world, on this
    // frame's rig: where to draw a controller or cast a pointer from.
    xr::Pose handInWorld(int hand, bool aim = false) const;
    // The head (between the eyes) in the world.
    xr::Pose headInWorld() const;
    // Passthrough (mixed reality): the room shows wherever the game drew
    // nothing; the sky is left out. False when the headset can't show the
    // room (it stays opaque). KHY_XR_PASSTHROUGH=1 turns it on at start.
    bool setPassthrough(bool on);
    // A tracked bare hand's joint in the world (session()->trackedHand(hand).tracked first).
    xr::Pose handJointInWorld(int hand, xr::HandJoint joint) const;

private:
    Application* m_app = nullptr;
    std::unique_ptr<XrSession> m_session;
    bool m_drawing = false;  // this frame's eyes are being drawn
    glm::mat4 m_rig{1.0f};
    // KHY_XR_CHECK=n (developer builds): after n frames in the headset,
    // read both eyes back, log what they show and quit (tests, docs/XR.md).
    uint64_t m_checkAt = 0;
    bool m_checkAsked = false;
    bool m_flatLogged = false;
};

} // namespace khy
