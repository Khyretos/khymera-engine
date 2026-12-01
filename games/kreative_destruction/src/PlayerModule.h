#pragma once

#include "khy/CameraRig.h"
#include "khy/ChargedStrike.h"
#include "khy/Equipment.h"
#include "khy/FirstPersonBody.h"
#include "khy/Locomotion.h"
#include "khy/Module.h"
#include "khy/RigidWorld.h"
#include "khy/VehicleRider.h"
#include "khy/modules/ModelModule.h"

#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <unordered_map>
#include <vector>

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
    // KD carrying anything (CarryModule): on a pad the crouch button (B) is a grip then, so it neither crouches nor stands
    // (Kees's carry pad: B = the front grip); the keyboard's C still crouches. A low ceiling still crouches the body.
    void crouchKeyBlocked(bool on) { m_crouchKeyBlocked = on; }
    // KD pushing a cart (CartModule): the body turns at most this many degrees a second, walking, running or sprinting, so
    // a barrow is taken round a wide turn instead of swung round him; 0 gives back the turns as made.
    void limitTurn(float degreesPerSecond);
    // Bodies that are no low ceiling to duck under (the pushed cart and its load, CartModule); empty: none.
    void roomIgnore(std::vector<khy::RigidWorld::BodyId> bodies) { m_roomIgnore = std::move(bodies); }
    int posture() const { return m_posture; } // 0 standing, 1 crouching, 2 crawling
    // A swing on the arms, as player.strike: the first of `clips` that is a clip plays.
    bool strike(const std::vector<std::string>& clips, float rate = 1.0f, bool mirror = false, float hitAt = 0.0f,
                const std::vector<std::string>& mask = {});
    void endStrike();
    khy::ModelModule::InstanceId bodyInstance() const;  // the mannequin (0 without it)
    khy::ModelModule::InstanceId heldInstance() const;  // what the hand carries (0: nothing)
    // G155: a loose piece carried in both arms (CarryModule), the hands on its sides: its middle and axes
    // (world), half size and weight; nullopt when nothing is carried. Every frame while carrying.
    void carryBox(const std::optional<glm::mat4>& box, const glm::vec3& half = glm::vec3(0.0f), float kg = 0.0f);
    // The hands take the carried piece again where it is now (carry.turn turned it).
    void carryRegrip();
    void carryHands(int n);
    khy::RigidWorld::CharacterId character() const { return m_player; } // its capsule (RigidWorld::setCharacterIgnore)
    PlayerBody* body() const { return m_mannequin.get(); } // the animated body (nullptr without the mannequin): its carry grips
    glm::vec3 carryFace(int side) const; // the face of the carried piece a hand holds, out of it (world); 0 when none // 1: the right hand only (at the side), 2: both arms
    // Where a bone of the body is now (world), by the rig's name or its canonical one (hand_r, spine_03).
    std::optional<glm::vec3> bonePosition(const std::string& name) const;
    // G163: this frame's grip slots (in the posed box's frame) and the palms (world); false without a carry posed (PlayerBody).
    bool carryContact(glm::mat4& box, glm::vec3 slotInBox[2], glm::vec3 palm[2], bool* slides = nullptr, glm::vec3* palmOut = nullptr) const;
    void carrySurfaceMiss(int side, const glm::vec3& miss, const glm::vec3& faceOutInBox);
    void carryHulls(std::vector<khy::GripSurface::Hull> boxLocal);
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
    void steer(std::optional<glm::vec3> dir, bool slow = false);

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
    // D-46: an aimed two-handed swing turns the body to its stance and steps it there in the wind-up.
    struct PendingSwing { // D-51: an aimed swing that starts once the body has walked to its stance
        float seconds = 0.0f, hitAt = 0.0f;
        glm::vec3 target{0.0f}, face{0.0f};
        float walkLeft = 0.0f; // s; past it the swing starts where the body is
        bool arrived = false;  // at the stance with both feet down: the body turns to it on the spot, then swings (b59)
    };
    struct SwingStance {
        glm::vec3 facing{0.0f, 0.0f, -1.0f};
        glm::vec3 feet{0.0f};   // where the feet go for the hit
        float stepLeft = 0.0f;  // s left to get there
        std::optional<PendingSwing> pending;
        glm::vec3 target{0.0f}; // the aimed point (first person keeps the crosshair on it)
    };
    bool aimedSwing(float seconds, float hitAt, const glm::vec3& target, glm::vec3 face, bool walk);
    // player.swing's stay / stayTurn (BUILD 29: the sledge stepped and turned on its own between hits): a stance this close
    // (m) and this square (degrees) to how you stand is swung from where you stand; 0 = always step to it.
    float m_swingStay = 0.0f, m_swingStayTurn = 0.0f;
    std::optional<SwingStance> m_stance;
    // player.stand (Kees 2026-11-29, the nail clips): a few steps to where the hands reach a job (a nail), then a turn on
    // the spot to face it, eased like the swing stance's; the script starts the hands once it is "there".
    struct WalkUp {
        glm::vec3 feet{0.0f}, facing{0.0f, 0.0f, -1.0f};
        float walkLeft = 0.0f;
        bool arrived = false, there = false;
    };
    std::optional<WalkUp> m_walkUp;
    // Kees 2026-11-28: the held tool's charged swing (player.charge / player.chargeTick); off without a charge block.
    std::optional<khy::ChargedStrike> m_charge;
    float m_chargeWind = 0.0f;  // the two-handed wind-up this share further back at a full charge
    float m_chargeTwist = 0.0f; // and the shoulders this share further round
    float m_fpTurnBack = 0.0f; // s: first person, the body turning back to the view after an aimed swing
    float m_stanceTurn = 0.0f; // rad/s: the body's turn to an aimed swing's stance, eased in and out (B23)
    std::vector<khy::RigidWorld::BodyId> m_roomIgnore; // roomIgnore
    std::optional<glm::vec2> m_baseTurns;  // turnRate, sprintTurnRate before limitTurn
    std::optional<glm::vec4> m_baseSpeeds; // walk, run, sprint, crouch before player.speedScale (D-50)
    std::string m_gripSource = "none";      // D-51: player.grips()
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
    bool m_captured = false;
    bool m_parked = false; // park(): out of the world until start()
    uint64_t m_warpEditsSeen = 0; // watch::animEditsGeneration() the warp tracks were last taken at
    bool m_jumpQueued = false;
    float m_jumpHoldLeft = 0.0f; // s player.jump{hold} still holds the jump button down
    // Task 122d: how low the body is (0 standing, 1 crouching, 2 crawling), from the ceiling ahead
    // and above (updatePosture), with the crouch button's own toggle; the eased weights the body gets.
    void updatePosture(khy::Locomotion::Input& li, float dt);
    int m_posture = 0;
    bool m_crouchToggle = false;
    bool m_crouchKeyBlocked = false; // crouchKeyBlocked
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
