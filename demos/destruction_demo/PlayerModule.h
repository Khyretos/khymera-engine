#pragma once

#include "kke/CameraRig.h"
#include "kke/Locomotion.h"
#include "kke/Module.h"
#include "kke/RigidWorld.h"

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
    void onEvent(const SDL_Event& event) override;

    glm::vec3 spawn{0.0f, 0.1f, 6.0f};
    // Something else has the sticks (the crane's cab): the character stands
    // still and only the camera turns.
    void setControlsTaken(bool taken) { m_controlsTaken = taken; }
    bool controlsTaken() const { return m_controlsTaken; }
    // The mouse turns the camera (after a click on the view; Esc lets go).
    bool mouseCaptured() const { return m_captured; }
    // The left button is still down from the click that grabbed the mouse.
    bool grabClickHeld() const { return m_grabClick; }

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
    float m_mouseSensitivity = 0.12f; // degrees per pixel
    float m_stickSpeed = 200.0f;      // degrees per second at full stick
};

} // namespace starter
