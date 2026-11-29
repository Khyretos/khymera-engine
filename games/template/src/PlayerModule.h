#pragma once

#include "khy/CameraRig.h"
#include "khy/FirstPersonBody.h"
#include "khy/Locomotion.h"
#include "khy/Module.h"
#include "khy/RigidWorld.h"
#include "khy/VehicleRider.h"
#include "khy/modules/ModelModule.h"

#include <algorithm>
#include <cstdint>
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <unordered_map>

namespace khy {
class DynamicMeshRenderer;
class InputModule;
class RigidBodyModule;
} // namespace khy

namespace starter {

class PlayerBody;

// The player: a character you walk, run, jump, vault and climb with, and
// a third-person camera that follows it. Movement is khy::Locomotion on
// Jolt's character controller (docs/MOVEMENT.md), the camera is
// khy::CameraRig, the controls are InputModule's standard character
// actions (rebindable, controllers included).
//
// It also gives Lua scripts a `player` table (docs/tutorials/), which is
// how you add your own bindings: player.position(), player.teleport(pos),
// player.facing().
//
// The body is the engine's mannequin, animated (PlayerBody), or a
// coloured block when assets/animations/ isn't there.
class PlayerModule : public khy::Module {
public:
    PlayerModule();
    ~PlayerModule() override;
    const char* name() const override { return "Player"; }
    bool drawsOnGlTier() const override { return true; } // DynamicMeshRenderer works on both
    std::vector<khy::ModuleDependency> dependencies() const override;
    void init(khy::Application& app) override;
    void update(const khy::UpdateContext& ctx) override;
    void render(const khy::RenderContext& ctx) override;
    void renderShadow(const khy::ShadowRenderContext& ctx) override;
    void onInput(const khy::InputEvent& event) override;
    void playStarted() override;

    glm::vec3 spawn{0.0f, 0.1f, 6.0f};

    // Task 179 (local co-op): a second player is another PlayerModule (a subclass, so the two are
    // different modules) on its own InputModule player, with its own camera for its half of a
    // split screen (Application::views()). Player 1 (inputPlayer 0) is the usual one: the window's
    // camera, the mouse, the `player` Lua table. Any other: no Lua table (the game gives it its
    // own), the mouse only while the window has it captured.
    int inputPlayer = 0;
    // True: init() makes nothing; start() makes the character and its body later (a player who
    // joins during the game).
    bool deferStart = false;
    // Task 181b: this body is solid to the other players' bodies that are too
    // (RigidWorld::CharacterDesc::solidToCharacters): players, friends and enemies bump, never pass through.
    bool solidToCharacters = true;
    void start(const glm::vec3& at, float yaw = 0.0f);
    bool started() const { return m_loco != nullptr; }
    // Where this player's camera looks: the window's for player 1, its own for the others.
    const khy::Camera& camera() const;
    void teleport(const glm::vec3& at);
    // Called after the body has placed the held item this frame (as player.onHeld), for C++
    // (the second player's torch flame, task 179).
    std::function<void(const glm::vec3& top, const glm::vec3& head, float raise)> onHeldCpp;
    // Task 181 (online co-op): a player on another PC, drawn here with this body. `drive` fills
    // the movement each frame instead of the devices (the network's state: go there at that
    // speed, jump); no camera, mouse or Lua table of its own. park() takes it out of the world
    // (a friend left) until start() brings it back.
    std::function<void(khy::Locomotion::Input& in, float dt)> drive;
    void park();
    bool parked() const { return m_parked; }
    khy::Locomotion* locomotion() { return m_loco.get(); }
    const khy::Locomotion* locomotion() const { return m_loco.get(); }
    void setCrouch(bool on) { m_crouchToggle = on; }
    int posture() const { return m_posture; } // 0 standing, 1 crouching, 2 crawling
    // A swing on the arms, as player.strike: the first of `clips` that is a clip plays.
    bool strike(const std::vector<std::string>& clips, float rate = 1.0f, bool mirror = false, float hitAt = 0.0f,
                const std::vector<std::string>& mask = {});
    void endStrike();
    khy::ModelModule::InstanceId bodyInstance() const;  // the mannequin (0 without it)
    PlayerBody* body() const { return m_mannequin.get(); } // the mannequin itself (null when it is a block)

    // For games with their own tools and cameras (the destruction demo). Nothing below changes the
    // player until a game sets it.
    // Aiming (the "aim" action) narrows the view and brings the camera closer, as in any shooter.
    bool aimZoom = false;
    // First person hides the body (a game that draws its own view of the tools), instead of showing
    // your own body when you look down.
    bool hideBodyInFirstPerson = false;
    // The character turns to where the camera looks (aiming, throwing) instead of the way it walks.
    // Set every frame it should.
    void faceCamera(bool on) { m_faceCamera = on; }
    // Something else has the sticks (a crane's cab): the character stands still, the camera turns.
    void setControlsTaken(bool taken) { m_controlsTaken = taken; }
    bool controlsTaken() const { return m_controlsTaken; }
    // A view from the side, looking at `focus` (a tool the body hides from behind): the camera swings
    // to the character's side. `distance` scales how far out it is, `lift` m it looks above the
    // focus. Set every frame it should; it blends in and out over about 0.3 s.
    void sideView(const glm::vec3& focus, float distance = 1.0f, float lift = 0.35f) {
        m_sideWanted = true;
        m_sideFocus = focus;
        m_sideDistance = distance;
        m_sideLift = lift;
    }
    // Walks this way (world, length up to 1) facing `face`, instead of the sticks, this frame only
    // (headless runs).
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
    // The left button is still down from the click that grabbed the mouse (so it is not a shot).
    bool grabClickHeld() const { return m_grabClick; }
    glm::vec3 feet() const;             // where the feet are drawn (between the physics steps)
    bool moving() const;                // faster than 0.4 m/s over the ground
    float groundSpeed() const;          // m/s over the ground (Locomotion::groundSpeed)
    float lookPitch() const { return m_rig.pitch; } // degrees, up positive
    bool firstPerson() const { return m_rig.mode == khy::CameraRig::Mode::FirstPerson; }
    khy::CameraRig& cameraRig() { return m_rig; }
    khy::ModelModule::InstanceId heldInstance() const;  // what the hand carries (0: nothing)
    // Where the player stands (the feet) and which way the body faces
    // (flat, unit length): for C++ that puts things near the player, the
    // way Lua uses player.position() and player.facing(). After init().
    glm::vec3 position() const;
    glm::vec3 facing() const;
    // Carries `model` up in the right hand (a torch, a lantern; task 133c):
    // held by its handle `grip` of the way up its height (the model stands
    // along +Y), the handle `radius` thick. 0 puts it away. False without
    // the animated body. Lua: player.hold.
    bool hold(khy::ModelModule::ModelId model, float grip = 0.25f, float radius = 0.02f,
              const std::optional<glm::vec3>& from = std::nullopt, bool low = false, const std::optional<glm::mat4>& fromFrame = std::nullopt);
    // Where the held item's top is, nullopt when nothing is held.
    std::optional<glm::vec3> heldTop() const;
    // Where the middle of its head is (a basket torch's fire burns there, task 133k), nullopt when
    // nothing is held.
    std::optional<glm::vec3> heldHead() const;
    // Walks him along `dir` (world, horizontal, length up to 1) while no
    // one touches the move stick, the camera turning to look the way he
    // goes: a demo's tour, a cutscene's walk (task 133c). nullopt stops.
    // slow: as the walk button held; fast: as the sprint button held.
    void steer(std::optional<glm::vec3> dir, bool slow = false, bool fast = false);

    // Task 122: a character model (a Synty SK_Character_*, any humanoid)
    // drawn instead of the mannequin, copying its pose every frame
    // (khy::PoseRetarget). 0 goes back to the mannequin. False without the
    // animated body or when its bones don't match a person's. Lua: player.skin.
    bool skin(khy::ModelModule::ModelId model);

private:
    void registerLua();
    // The model a hand carries for `model`: a copy without its wall plate or bracket when it has
    // them (khy::modelHeldTrim), else `model` itself. Made once per model (task 133k).
    khy::ModelModule::ModelId carriedModel(khy::ModelModule::ModelId model);
    void registerGesturesLua();
    void updateSkin();
    void playSteps(float dt);
    void setCaptured(bool on);

    khy::Application* m_app = nullptr;
    khy::RigidBodyModule* m_rigid = nullptr;
    khy::InputModule* m_input = nullptr;
    khy::RigidWorld::CharacterId m_player = 0;
    std::unique_ptr<khy::Locomotion> m_loco;
    khy::CameraRig m_rig;
    khy::Camera m_ownCamera; // a player other than player 1 (task 179)
    std::unique_ptr<PlayerBody> m_mannequin;
    std::unique_ptr<khy::DynamicMeshRenderer> m_body; // the block, without the mannequin
    glm::vec3 m_heldTop{0.0f};  // the held model's top, model space (hold())
    glm::vec3 m_heldHead{0.0f}; // the middle of its head, model space (hold())
    // Task 133k: a wall piece's carried part (khy::modelHeldTrim), made once per model: held
    // model -> the model drawn in the hand (itself when nothing was trimmed).
    std::unordered_map<khy::ModelModule::ModelId, khy::ModelModule::ModelId> m_carried;
    // player.onHeld(fn): called after the body has placed the held item this frame, so a flame,
    // light or sound moved there sits on it, not where it was a frame ago (task 133k).
    int m_onHeldRef = 0;
    std::string m_onHeldSource;
    khy::ModelModule::ModelId m_heldModel = 0; // what hold() was last given (0 = nothing)
    std::optional<glm::mat4> m_grabFrame; // the next hold()'s grip from the editor's grab point (task 202b), model space
    khy::ModelModule::ModelId m_loggedTurn = 0; // the last model hold() said it turned up (logged once)
    std::optional<glm::vec3> m_steer; // steer()
    struct Skin;
    std::unique_ptr<Skin> m_skin;     // skin()
    // Full-body first person (Kees 2026-11-24, khy/FirstPersonBody.h): the eyes of the drawn body,
    // its head folded away, so looking down shows the body. m_fpOn: the copy it is attached to.
    khy::FirstPersonBody m_fp;
    khy::ModelModule::InstanceId m_fpOn = 0;
    void firstPersonEyes(const glm::vec3& drawFeet, float dt);
    khy::VehicleRider m_ride; // player.ride: sitting on a vehicle.spawn vehicle
    void stopRiding();        // gets off, standing beside it (nothing when not riding)
    struct Steps;
    std::unique_ptr<Steps> m_steps;   // footsteps (playSteps)
    std::vector<glm::mat4> m_stepBones;
    bool m_steerSlow = false;
    bool m_steerFast = false; // steer{fast = true}: as the sprint button held
    bool m_captured = false;
    bool m_parked = false; // park(): out of the world until start()
    uint64_t m_warpEditsSeen = 0; // watch::animEditsGeneration() the warp tracks were last taken at
    bool m_jumpQueued = false;
    // The tools' switches (faceCamera, setControlsTaken, sideView, autoWalk, kick, shake).
    bool m_faceCamera = false, m_controlsTaken = false, m_grabClick = false, m_sideWanted = false, m_autoWalk = false;
    float m_aimBlend = 0.0f, m_kickBack = 0.0f, m_shake = 0.0f;
    float m_side = 0.0f, m_sideSign = 1.0f, m_sideDistance = 1.0f, m_sideLift = 0.35f;
    uint32_t m_shakeSeed = 0x9e3779b9u;
    glm::vec3 m_sideFocus{0.0f}, m_autoMove{0.0f}, m_autoFace{0.0f, 0.0f, -1.0f};
    void sideAndShake(const glm::vec3& drawFeet, float dt);
    float m_jumpHoldLeft = 0.0f; // s player.jump{hold} still holds the jump button down
    // Task 122d: how low the body is (0 standing, 1 crouching, 2 crawling), from the ceiling ahead
    // and above (updatePosture), with the crouch button's own toggle; the eased weights the body gets.
    void updatePosture(khy::Locomotion::Input& li, float dt);
    int m_posture = 0;
    bool m_crouchToggle = false;
    bool m_crouchHeld = false; // the crouch binding's toggled state last frame (each change is one press)
    float m_crouchW = 0.0f, m_crawlW = 0.0f, m_ceiling = 99.0f, m_headShare = 3.0f; // m_headShare: the duck, m the head bone may be over the floor (G120)
    float m_mouseSensitivity = 0.12f; // degrees per pixel
    // Task 122g: seconds since the player last turned the camera (mouse or
    // stick). A script's walk (steer) only eases the camera round behind the
    // body once the player has let go of it for steerCameraWait seconds, and
    // player.looking() tells a script (the walk demo's autoplay hands its
    // camera back on the first turn).
    float m_sinceLook = 1e6f;
    float m_steerCameraWait = 1.5f;
    float m_stickSpeed = 200.0f;      // degrees per second at full stick
};

} // namespace starter
