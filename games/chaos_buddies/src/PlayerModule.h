#pragma once

#include "kke/CameraRig.h"
#include "kke/FirstPersonBody.h"
#include "kke/Locomotion.h"
#include "kke/Module.h"
#include "kke/RigidWorld.h"
#include "kke/VehicleRider.h"
#include "kke/modules/ModelModule.h"

#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <unordered_map>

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
    const kke::Camera& camera() const;
    void teleport(const glm::vec3& at);
    // Chaos Buddies: a crate (`size` m cube, 0 = none) carried in both arms, drawn here, locked to the body.
    // draw = false: only the arms (the game moves the crate's own model to carryCentre()).
    void carry(float size, const glm::vec3& color = glm::vec3(0.78f, 0.3f, 0.22f), bool draw = true);
    float carrying() const { return m_carrySize; }
    glm::vec3 carryCentre() const;
    // Turns the body to `dir` (flat) and puts the camera behind it, level (as player.teleport's facing).
    void face(const glm::vec3& dir);
    // Called after the body has placed the held item this frame (as player.onHeld), for C++
    // (the second player's torch flame, task 179).
    std::function<void(const glm::vec3& top, const glm::vec3& head, float raise)> onHeldCpp;
    // Task 181 (online co-op): a player on another PC, drawn here with this body. `drive` fills
    // the movement each frame instead of the devices (the network's state: go there at that
    // speed, jump); no camera, mouse or Lua table of its own. park() takes it out of the world
    // (a friend left) until start() brings it back.
    std::function<void(kke::Locomotion::Input& in, float dt)> drive;
    void park();
    bool parked() const { return m_parked; }
    kke::Locomotion* locomotion() { return m_loco.get(); }
    const kke::Locomotion* locomotion() const { return m_loco.get(); }
    void setCrouch(bool on) { m_crouchToggle = on; }
    int posture() const { return m_posture; } // 0 standing, 1 crouching, 2 crawling
    // Aiming over the shoulder (player.aim, SPEC 3 #12): the arm comes in and the view narrows while it is on.
    void setAim(bool on) { m_rig.aiming = on; }
    // The body turns to face `dir` (flat) for `seconds`, quickly, not in one frame: a strike at the crosshair.
    void faceFor(const glm::vec3& dir, float seconds) {
        const glm::vec3 flat(dir.x, 0.0f, dir.z);
        if (glm::dot(flat, flat) < 1e-6f || !std::isfinite(flat.x) || !std::isfinite(flat.z)) return;
        m_strikeFace = glm::normalize(flat);
        m_strikeFaceLeft = seconds;
        m_strikeFaceNow = glm::vec3(0.0f);
    }
    // A swing on the arms, as player.strike: the first of `clips` that is a clip plays.
    bool strike(const std::vector<std::string>& clips, float rate = 1.0f, bool mirror = false, float hitAt = 0.0f,
                const std::vector<std::string>& mask = {});
    // A charged strike's wind-up, as player.windup: the first of `clips` that is a clip is held windBack of the way
    // to its hit, the chest turned twistDeg x windBack (PlayerBody::windup). strike() with it is the release.
    bool windup(const std::vector<std::string>& clips, float windBack, float twistDeg = 0.0f, bool mirror = false,
                const std::vector<std::string>& mask = {});
    bool reach(const glm::vec3& at, int hand, float holdSeconds, float weight = -1.0f); // as Lua player.reach
    void endStrike();
    kke::ModelModule::InstanceId bodyInstance() const;  // the mannequin (0 without it)
    kke::ModelModule::InstanceId heldInstance() const;  // what the hand carries (0: nothing)
    // Where the player stands (the feet) and which way the body faces
    // (flat, unit length): for C++ that puts things near the player, the
    // way Lua uses player.position() and player.facing(). After init().
    // Chaos Buddies: carrying slows you (player.speedScale, and p2.speedScale for player 2).
    void setSpeedScale(float s) { m_speedScale = s < 0.1f ? 0.1f : (s > 1.0f ? 1.0f : s); }
    float speedScale() const { return m_speedScale; }
    // Chaos Buddies' barbed wire: what the hands hold ("hang", "climb",
    // "vault", "leap", "wallrun"; nullptr on the ground or in the air) and
    // letting go of it (kke::Locomotion::loseGrip).
    const char* gripState() const;
    bool loseGrip() { return m_loco && m_loco->loseGrip(); }
    // Chaos Buddies' knockout (a full slap, a fast wall stone): while down the
    // player takes no move, jump or crouch input; the game's script lays the
    // body down (ragdoll.*) and keeps the feet under it (teleport).
    // Knocked out or staggered (knockout.lua): no input, and the capsule is placed by the script (it follows the
    // body's ragdoll) without being simulated, so it never shoves its own ragdoll's limbs about while it lies or steps.
    void setDown(bool down);
    void metInTheWay(const glm::vec3& eye, const glm::vec3& head); // what the see-through hides this frame
    bool down() const { return m_down; }
    // CB 1.33, slide slaps: "slide" while sliding (kke::Locomotion::sliding), "slidejump" in
    // the air after jumping out of a slide (until the feet are down again), else nullptr.
    const char* slideState() const;
    // How high (world y) the edge the hands hold is; 0 when gripState() is nullptr.
    float gripEdge() const;
    glm::vec3 position() const;
    glm::vec3 facing() const;
    // Carries `model` up in the right hand (a torch, a lantern; task 133c):
    // held by its handle `grip` of the way up its height (the model stands
    // along +Y), the handle `radius` thick. 0 puts it away. False without
    // the animated body. Lua: player.hold.
    // A turn of the held item about its handle, in its own space (player.holdAdjust); identity = none.
    void holdAdjust(const glm::mat4& itemSpace);
    bool hold(kke::ModelModule::ModelId model, float grip = 0.25f, float radius = 0.02f,
              const std::optional<glm::vec3>& from = std::nullopt, bool low = false, const std::optional<glm::mat4>& fromFrame = std::nullopt);
    // Where the held item's top is, nullopt when nothing is held.
    std::optional<glm::vec3> heldTop() const;
    // Where the middle of its head is (a basket torch's fire burns there, task 133k), nullopt when
    // nothing is held.
    std::optional<glm::vec3> heldHead() const;
    // Walks him along `dir` (world, horizontal, length up to 1) while no
    // one touches the move stick, the camera turning to look the way he
    // goes: a demo's tour, a cutscene's walk (task 133c). nullopt stops.
    void steer(std::optional<glm::vec3> dir, bool slow = false);

    // Task 122: a character model (a Synty SK_Character_*, any humanoid)
    // drawn instead of the mannequin, copying its pose every frame
    // (kke::PoseRetarget). 0 goes back to the mannequin. False without the
    // animated body or when its bones don't match a person's. Lua: player.skin.
    bool skin(kke::ModelModule::ModelId model);

private:
    void registerLua();
    // The model a hand carries for `model`: a copy without its wall plate or bracket when it has
    // them (kke::modelHeldTrim), else `model` itself. Made once per model (task 133k).
    kke::ModelModule::ModelId carriedModel(kke::ModelModule::ModelId model);
    void registerGesturesLua();
    void updateSkin();
    void playSteps(float dt);
    void setCaptured(bool on);

    kke::Application* m_app = nullptr;
    float m_speedScale = 1.0f; // player.speedScale (Chaos Buddies: carrying crates)
    bool m_down = false;       // setDown (Chaos Buddies: knocked out)
    bool m_slideJumpAir = false; // jumped out of a slide, not landed yet (slideState)
    std::optional<glm::vec3> m_baseSpeeds; // walk, run, sprint before the scale
    kke::RigidBodyModule* m_rigid = nullptr;
    kke::InputModule* m_input = nullptr;
    kke::RigidWorld::CharacterId m_player = 0;
    std::unique_ptr<kke::Locomotion> m_loco;
    kke::CameraRig m_rig;
    kke::Camera m_ownCamera; // a player other than player 1 (task 179)
    std::unique_ptr<PlayerBody> m_mannequin;
    std::unique_ptr<kke::DynamicMeshRenderer> m_body; // the block, without the mannequin
    std::unique_ptr<kke::DynamicMeshRenderer> m_crate; // carry(): the crate in the arms
    float m_carrySize = 0.0f;
    bool m_carryDraw = true;
    glm::mat4 carryFrame() const;
    glm::vec3 m_heldTop{0.0f};  // the held model's top, model space (hold())
    glm::vec3 m_heldHead{0.0f}; // the middle of its head, model space (hold())
    // Task 133k: a wall piece's carried part (kke::modelHeldTrim), made once per model: held
    // model -> the model drawn in the hand (itself when nothing was trimmed).
    std::unordered_map<kke::ModelModule::ModelId, kke::ModelModule::ModelId> m_carried;
    // player.onHeld(fn): called after the body has placed the held item this frame, so a flame,
    // light or sound moved there sits on it, not where it was a frame ago (task 133k).
    int m_onHeldRef = 0;
    std::string m_onHeldSource;
    kke::ModelModule::ModelId m_heldModel = 0; // what hold() was last given (0 = nothing)
    std::optional<glm::mat4> m_grabFrame; // the next hold()'s grip from the editor's grab point (task 202b), model space
    kke::ModelModule::ModelId m_loggedTurn = 0; // the last model hold() said it turned up (logged once)
    std::optional<glm::vec3> m_steer; // steer()
    // The aimed two-handed swing's stance (as Kreative Destruction D-46/D-51): the body turns square to the
    // way the face looks, steps (0.2..0.5 m in the wind-up) or walks (up to 3 m, then swings) to where the
    // hands meet the target, and faces that way until the swing ends (PC MVP28: without it the head fell
    // short and the tool ended sideways at the hip).
    struct PendingSwing {
        float seconds = 0.0f, hitAt = 0.0f;
        glm::vec3 target{0.0f}, face{0.0f};
        float walkLeft = 0.0f; // s; past it the swing starts where the body is
    };
    struct SwingStance {
        glm::vec3 facing{0.0f, 0.0f, -1.0f};
        glm::vec3 feet{0.0f};
        float stepLeft = 0.0f;
        std::optional<PendingSwing> pending;
        glm::vec3 target{0.0f};
    };
    bool aimedSwing(float seconds, float hitAt, const glm::vec3& target, glm::vec3 face, bool walk);
    std::optional<SwingStance> m_stance;
    // A strike aimed at the crosshair (TASKS 1.39): the body turns to `m_strikeFace` (flat) at 720 degrees a second
    // for `m_strikeFaceLeft` seconds, over what the walk would turn it to.
    glm::vec3 m_strikeFace{ 0.0f };
    float m_strikeFaceLeft = 0.0f;
    glm::vec3 m_strikeFaceNow{ 0.0f }; // where that turn has got to
    float m_fpTurnBack = 0.0f; // s: first person, the body turning back to the view after an aimed swing
    struct Skin;
    std::unique_ptr<Skin> m_skin;     // skin()
    // Full-body first person (Kees 2026-11-24, kke/FirstPersonBody.h): the eyes of the drawn body,
    // its head folded away, so looking down shows the body. m_fpOn: the copy it is attached to.
    kke::FirstPersonBody m_fp;
    kke::ModelModule::InstanceId m_fpOn = 0;
    void firstPersonEyes(const glm::vec3& drawFeet, float dt);
    kke::VehicleRider m_ride; // player.ride: sitting on a vehicle.spawn vehicle
    void stopRiding();        // gets off, standing beside it (nothing when not riding)
    struct Steps;
    std::unique_ptr<Steps> m_steps;   // footsteps (playSteps)
    std::vector<glm::mat4> m_stepBones;
    bool m_steerSlow = false;
    bool m_steerFast = false; // player.steer(dir, {fast = true}): sprinting
    bool m_captured = false;
    bool m_mouseFreed = false;         // player.freeMouse: a menu has the pointer
    bool m_recaptureAfterMenu = false; // the camera had the mouse before the menu
    bool m_parked = false; // park(): out of the world until start()
    uint64_t m_warpEditsSeen = 0; // watch::animEditsGeneration() the warp tracks were last taken at
    bool m_jumpQueued = false;
    float m_jumpHoldLeft = 0.0f; // s player.jump{hold} still holds the jump button down
    // Task 122d: how low the body is (0 standing, 1 crouching, 2 crawling), from the ceiling ahead
    // and above (updatePosture), with the crouch button's own toggle; the eased weights the body gets.
    void updatePosture(kke::Locomotion::Input& li, float dt);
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
