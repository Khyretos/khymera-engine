#pragma once

#include "kke/CameraRig.h"
#include "kke/Locomotion.h"
#include "kke/Module.h"
#include "kke/RigidWorld.h"

#include <algorithm>
#include <cstdint>
#include <memory>

namespace kke {
class DynamicMeshRenderer;
class InputModule;
class RigidBodyModule;
} // namespace kke

namespace starter {

class PlayerBody;

// The player: a character you walk, run, jump, vault and climb with, and
// a third-person camera that follows it. Movement is kke::Locomotion on
// Jolt's character controller (docs/MOVEMENT.md), the camera is
// kke::CameraRig, the controls are InputModule's standard character
// actions (rebindable, controllers included).
//
// It also gives Lua scripts a `player` table (docs/tutorials/), which is
// how you add your own bindings: player.position(), player.teleport(pos),
// player.facing().
//
// The body is the engine's mannequin, animated (PlayerBody), or a
// coloured block when assets/animations/ isn't there.
class PlayerModule : public kke::Module {
public:
    PlayerModule();
    ~PlayerModule() override;
    const char* name() const override { return "Player"; }
    bool drawsOnGlTier() const override { return true; } // DynamicMeshRenderer works on both
    std::vector<kke::ModuleDependency> dependencies() const override;
    void init(kke::Application& app) override;
    void update(const kke::UpdateContext& ctx) override;
    void render(const kke::RenderContext& ctx) override;
    void renderShadow(const kke::ShadowRenderContext& ctx) override;
    void onInput(const kke::InputEvent& event) override;

    glm::vec3 spawn{0.0f, 0.1f, 6.0f};
    // Stand the character at `feet` (a scene whose floor is raised, the slab, task 218-14).
    void teleport(const glm::vec3& feet);
    // Something else has the sticks (the crane's cab): the character stands
    // still and only the camera turns.
    void setControlsTaken(bool taken) { m_controlsTaken = taken; }
    bool controlsTaken() const { return m_controlsTaken; }
    // The mouse turns the camera (after a click on the view; Esc lets go).
    bool mouseCaptured() const { return m_captured; }
    // The left button is still down from the click that grabbed the mouse.
    bool grabClickHeld() const { return m_grabClick; }

    // The animated body (null when it is a block): the demo puts tools in its hands.
    PlayerBody* body() const { return m_mannequin.get(); }
    // The character turns to where the camera looks (aiming, throwing)
    // instead of the way it walks. Set every frame it should.
    void faceCamera(bool on) { m_faceCamera = on; }
    // A view from the side (the jackhammer, task 132b: from behind, the
    // body hides the breaker): the camera swings round to the character's
    // side, looking at `focus`; walking still follows the usual view. Set
    // every frame it should; it blends in and out over ~0.3 s.
    // `distance` scales how far out the camera is (1: the whole breaker;
    // about 0.45: a close look at the hands), `lift` m it looks above the focus.
    void sideView(const glm::vec3& focus, float distance = 1.0f, float lift = 0.35f) {
        m_sideWanted = true;
        m_sideFocus = focus;
        m_sideDistance = distance;
        m_sideLift = lift;
    }
    // Headless runs (KKE_DESTRUCT_AUTOFIRE): walk this way (world space,
    // length up to 1) facing `face`, instead of the sticks. Set every frame.
    void autoWalk(const glm::vec3& move, const glm::vec3& face) {
        m_autoMove = move;
        m_autoFace = face;
        m_autoWalk = true;
    }
    // A gun's kick: the view jumps up `degrees` and mostly comes back.
    void kick(float degrees) {
        m_rig.addLook(0.0f, degrees);
        m_kickBack += 0.8f * degrees;
    }
    // A blast's shake: `strength` m of camera shake, dying away.
    void shake(float strength) { m_shake = std::max(m_shake, strength); }
    glm::vec3 feet() const;
    glm::vec3 facing() const;
    bool moving() const;
    float groundSpeed() const; // m/s over the ground (Locomotion::groundSpeed)
    // The camera's pitch (degrees, up positive).
    float lookPitch() const { return m_rig.pitch; }
    bool firstPerson() const { return m_rig.mode == kke::CameraRig::Mode::FirstPerson; }

private:
    void registerLua();
    void setCaptured(bool on);

    kke::Application* m_app = nullptr;
    kke::RigidBodyModule* m_rigid = nullptr;
    kke::InputModule* m_input = nullptr;
    kke::RigidWorld::CharacterId m_player = 0;
    std::unique_ptr<kke::Locomotion> m_loco;
    kke::CameraRig m_rig;
    std::unique_ptr<PlayerBody> m_mannequin;
    std::unique_ptr<kke::DynamicMeshRenderer> m_body; // the block, without the mannequin
    bool m_captured = false;
    bool m_grabClick = false;
    bool m_jumpQueued = false;
    bool m_controlsTaken = false;
    float m_aimBlend = 0.0f;          // 0 hip, 1 aiming down (L2 / right mouse)
    bool m_faceCamera = false;
    float m_kickBack = 0.0f;          // degrees of recoil still to come back down
    float m_shake = 0.0f;             // m of camera shake
    uint32_t m_shakeSeed = 0x9e3779b9u;
    bool m_sideWanted = false, m_autoWalk = false;
    float m_side = 0.0f;              // 0 behind, 1 the side view
    float m_sideSign = 1.0f;          // which side: the one the camera was nearer
    float m_sideDistance = 1.0f, m_sideLift = 0.35f;
    glm::vec3 m_sideFocus{0.0f}, m_autoMove{0.0f}, m_autoFace{0.0f, 0.0f, -1.0f};
    float m_mouseSensitivity = 0.12f; // degrees per pixel
    float m_stickSpeed = 200.0f;      // degrees per second at full stick
};

} // namespace starter
