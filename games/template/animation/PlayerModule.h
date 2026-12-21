#pragma once
#include <array>

#include "khy/CameraRig.h"
#include "khy/ChargedStrike.h"
#include "khy/Equipment.h"
#include "khy/EditorProps.h"
#include "khy/FirstPersonBody.h"
#include "khy/SettingRefs.h"
#include "khy/Interactions.h"
#include "khy/Locomotion.h"
#include "khy/LowGap.h"
#include "khy/Module.h"
#include "khy/RigidWorld.h"
#include "khy/VehicleRider.h"
#include "khy/modules/ModelModule.h"

#include <algorithm>
#include <cstdint>
#include <cstdlib>
#include <filesystem>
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
    // The Inspector's rows when the Player module is picked: tuningProps() (G876 step 3).
    void editorProps(std::vector<khy::editor::Prop>& out) override;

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
    // Draws how the feet find the ground (needs a khy::DebugDrawModule in the app): the points of each standing
    // sole's heel half and ball half, orange where that half found a face, the face it found as a small square with
    // its direction, white where it found nothing. KHY_SOLE_VIEW=1 turns it on from a script.
    bool showSoles = false;
    // Task 181b: this body is solid to the other players' bodies that are too
    // (RigidWorld::CharacterDesc::solidToCharacters): players, friends and enemies bump, never pass through.
    bool solidToCharacters = true;
    // G540 (RigidWorld::CharacterDesc::smoothEdges): the capsule glides over rubble and slab seams instead of
    // catching on their inner edges. KHY_SMOOTH_EDGES=0/1 overrides it for A/B runs.
    bool smoothEdges = false;
    // G540 (PlayerBody::Weight::rubbleGlide): the drawn body glides over rubble at the capsule's smoothed speed.
    // KHY_RUBBLE_GLIDE=0/1 overrides it.
    bool rubbleGlide = false;
    // G540 (RigidWorld::CharacterDesc::passMass/passHeight): loose pieces up to this many kg and passHeight m high are
    // walked through and pushed aside by the feet; bigger ones are stepped onto or over. 0: off. KHY_RUBBLE_PASS=0
    // turns it off, KHY_RUBBLE_PASS=<kg> sets it, for A/B runs.
    float rubblePassMass = 0.0f;
    float rubblePassHeight = 0.16f;
    // How hard the feet kick those pieces (CharacterDesc::passKick): 1 kicked along and aside with a little lift, 0 only
    // pushed aside. KHY_RUBBLE_KICK=<n> overrides it.
    float rubblePassKick = 1.0f;
    // CB (Kees 2026-12-15 21:35: "remove the behavior of automatically going to a crawl position or to a lying position
    // ... never do the automatic squatting or lying because you detect like it's a lower thing"): false = the body never
    // crouches or crawls by itself under something low; one crouch press crouches (the next stands), the crouch button held
    // lieHoldS or pressed twice within lieDoubleTapS lies down (the crawl), a press then stands. It still stays low where
    // standing up has no room. KHY_AUTO_POSTURE=0/1 overrides it.
    bool autoPosture = true;
    float lieHoldS = 0.45f;
    float lieDoubleTapS = 0.3f;
    // G876 (was hard-coded in updatePosture): with autoPosture off the back and neck still bend under a low roof
    // (the duck). KHY_AUTO_DUCK=1 turns it on too.
    bool autoDuck = false;
    // G876: kg a moving body weighs at least to count as a roof over the player (a breakable wall's held pieces do,
    // a ragdoll's limbs and loose stones don't; task 196b, CB b67).
    float roofMinMass = 80.0f;
    // G876: m/s on hands and knees (task 122e: 0.42; adults crawl at about 0.4-0.7). The crouch walk's speed is
    // locomotion.crouchSpeed.
    float crawlSpeed = 0.42f;
    // G120 part 2: m/s flat on the belly, the army crawl (people pull themselves along on the forearms at about 0.2-0.4).
    float proneSpeed = 0.3f;
    // G120 part 2: flat on the belly the camera's pivot comes down to this, m over the feet (under the lowest gap it lies
    // under), eased in and out at proneCameraEase (1/s).
    float pronePivot = 0.4f;
    float proneCameraEase = 2.5f;
    // G876: how fast the drawn crouch and crawl follow the posture, 1/s (8).
    float postureEase = 8.0f;
    // G876: m from the head bone to the top of the head, kept under the roof by the duck (0.2).
    float headTop = 0.2f;
    // G876: the low-gap rays and the room each posture needs (khy::LowGapSettings; player_tuning.json "lowGap").
    khy::LowGapSettings lowGap;
    void start(const glm::vec3& at, float yaw = 0.0f);
    // Gives this player the whole player.* Lua API under the global table `table` (G517: players 2-4 on this screen,
    // LocalPlayersModule; player 1's is `player`, made in init). Call once, after start().
    void bindLua(const std::string& table);
    // The Lua table this player's API is under ("player" for player 1).
    const std::string& luaTable() const { return m_luaTable; }
    bool started() const { return m_loco != nullptr; }
    // Where this player's camera looks: the window's for player 1, its own for the others.
    const khy::Camera& camera() const;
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
    // He walks no further along `dir` (world, flat, unit): the pushed cart stopped at an edge (CartModule); nullopt: free.
    void blockAhead(const std::optional<glm::vec3>& dir) { m_blockAhead = dir; }
    // KD pushing a cart: both palms on world points (left, right) each frame, asked for just before the body is posed
    // (where the grips are then); `where` returns false for a frame with none. nullptr: the hands are the body's own.
    void handsOn(std::function<bool(glm::vec3& left, glm::vec3& right)> where) { m_handsOn = std::move(where); }
    // How the body reaches handsOn's grips when the arms are short of them (G335; player.handsReach): grips below the
    // shoulders, a bow from the waist up to `bow` degrees; grips above them (a barrow tipped over a skip's rim), the
    // whole body leaned from the ankles up to `lean` degrees (PlayerBody::lean). Both eased at `speed` degrees a second;
    // `slack` m kept short of a straight arm.
    struct HandsReach {
        float bow = 35.0f;
        float lean = 35.0f; // the lean that brings the shoulders nearest grips 1.0 m ahead and 1.75 m up is ~30
        float speed = 90.0f;
        float slack = 0.02f;
    };
    HandsReach& handsReach() { return m_handsReach; }
    // How far (m) a cart's grips stood past the arms' reach last frame, after the lean or bow (0 = in reach, or no
    // handsOn). The grips can be where no lean from where the feet stand reaches (KD's barrow at full tip, 1.0 m ahead
    // and 1.75 m up of the feet, ~2.03 m from the ankles against a ~1.45 m shoulder plus a ~0.58 m arm): step him
    // closer while it is over a few cm (player.handsReach().short).
    float handsShort() const { return m_handsShort; }
    int posture() const { return m_posture; } // 0 standing, 1 crouching, 2 crawling, 3 flat on the belly (G120 part 2)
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
    bool reach(const glm::vec3& at, int hand, float holdSeconds, float weight = -1.0f, const std::optional<glm::vec3>& palm = std::nullopt,
               const std::optional<glm::vec3>& fingers = std::nullopt); // as Lua player.reach
    void endStrike();
    khy::ModelModule::InstanceId bodyInstance() const;  // the mannequin (0 without it)
    PlayerBody* body() const { return m_mannequin.get(); } // the mannequin itself (null when it is a block)
    // Seated on a vehicle.spawn vehicle as passenger (drives = false: the seat carries it, nothing steers), as Lua
    // player.ride(id, {drive = false}); a friend's body on another PC sits where they drive (CB online, Online.cpp).
    bool sitIn(int vehicle, std::string* why = nullptr);
    // Into the driver's seat of a placed model with a vehicle rig (interactions.json "vehicle", Animation Studio > Object >
    // Vehicle), driving it, as Lua player.ride(instance): its drive, sticks and arm joints from the controls, the view
    // its cockpit's. False (with `why`) when it has no rig. Row 24 step 2: the destruction demo's excavator from C++.
    bool driveRig(khy::ModelModule::InstanceId thing, std::string* why = nullptr);
    void getOff() { stopRiding(); }                          // off, standing beside it (nothing when not riding)
    bool isRiding() const { return m_ride.riding(); }

    // For games with their own tools and cameras (the destruction demo). Nothing below changes the
    // player until a game sets it.
    // Aiming (the "aim" action) narrows the view and brings the camera closer, as in any shooter.
    bool aimZoom = false;
    // First person hides the body (a game that draws its own view of the tools), instead of showing
    // your own body when you look down.
    bool hideBodyInFirstPerson = false;
    // First person casts the whole body's shadow, head included (ModelModule::setShadowFromUnmodified): the folded
    // head showed as a headless shadow (Kees 2026-12-15). Off: the drawn copy's own shadow, as before.
    bool fullShadowInFirstPerson = true;
    // A game's own tuning, applied once when the walk and the first-person eyes are set up (start()): Chaos Buddies turns
    // wall runs off and vaults knee-high things; Kreative Destruction moves the eyes further forward.
    std::function<void(khy::Locomotion::Settings&)> tuneLocomotion;
    std::function<void(khy::FirstPersonBody::Settings&)> tuneFirstPerson;
    std::string ownAnimations; // a folder of the game's own clips the body looks in first (set before start())
    // G876 (game behaviour without an engine rebuild): the tunables above, the walk (Locomotion::Settings) and the
    // first-person eyes by name: "smoothEdges", "autoPosture", ..., "locomotion.runSpeed", "firstPerson.forward"
    // (khy/SettingRefs.h). The game's data folder may hold player_tuning.json (data/, next to the other game data files),
    // one JSON object of them, read at start() after the game's C++ hooks above, so the file wins, and again whenever
    // the file changes; Lua player.tune{...} sets them while it runs (and wins over the file).
    std::vector<khy::SettingRef> tuningRefs();
    // The same tunables as the editor's rows (sections Player, Walk, First person, Low spaces), each change kept like a
    // player.tune; the Inspector shows them through editorProps().
    std::vector<khy::editor::Prop> tuningProps();
    // <game or open project>/data/player_tuning.json ("" without a ScriptModule).
    std::filesystem::path tuningFile() const;
    // The keys player_tuning.json and player.tune gave so far, as one JSON object ("" when none).
    const std::string& tuning() const { return m_tuning; }
    // Sets the keys of a JSON object now and keeps them (first person picks them up again when it attaches);
    // `skipped` names the keys with no tunable or a value of the wrong kind. False: not a JSON object.
    bool tune(const std::string& json, std::string* skipped = nullptr);
    // The character turns to where the camera looks (aiming, throwing) instead of the way it walks.
    // Set every frame it should.
    void faceCamera(bool on) { m_faceCamera = on; }
    // The body keeps facing `dir` while it walks any way this frame (backward, sideways: the footwork mixer steps it);
    // set every frame it should (Kreative Destruction: pulling the barrow back). A zero vector lets it turn again.
    void faceWay(const glm::vec3& dir, bool backOnly = false) { m_faceWay = dir; m_faceBackOnly = backOnly; }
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
    // G155: a loose piece carried in both arms (CarryModule), the hands on its sides: its middle and axes
    // (world), half size and weight; nullopt when nothing is carried. Every frame while carrying.
    void carryBox(const std::optional<glm::mat4>& box, const glm::vec3& half = glm::vec3(0.0f), float kg = 0.0f);
    // The hands take the carried piece again where it is now (carry.turn turned it).
    void carryRegrip();
    // G240 r8: while it is picked up, its turn (world) as it will be held: the hands take it where they will hold it,
    // on it as it lies (PlayerBody::carryHoldTurn). nullopt the rest of the time.
    void carryHoldTurn(const std::optional<glm::quat>& turn);
    void carryHands(int n);
    khy::RigidWorld::CharacterId character() const { return m_player; } // its capsule (RigidWorld::setCharacterIgnore)
    glm::vec3 carryFace(int side) const; // the face of the carried piece a hand holds, out of it (world); 0 when none // 1: the right hand only (at the side), 2: both arms
    // Where a bone of the body is now (world), by the rig's name or its canonical one (hand_r, spine_03).
    std::optional<glm::vec3> bonePosition(const std::string& name) const;
    // G163: this frame's grip slots (in the posed box's frame) and the palms (world); false without a carry posed (PlayerBody).
    bool carryContact(glm::mat4& box, glm::vec3 slotInBox[2], glm::vec3 palm[2], bool* slides = nullptr, glm::vec3* palmOut = nullptr) const;
    void carrySurfaceMiss(int side, const glm::vec3& miss, const glm::vec3& faceOutInBox);
    void carryHulls(std::vector<khy::GripSurface::Hull> boxLocal);
    // G240 r3: where the carried piece is drawn this frame (world, its box's frame): PlayerBody::carryDrawnBox.
    void carryDrawnBox(const glm::mat4& box);
    // Where the player stands (the feet) and which way the body faces
    // (flat, unit length): for C++ that puts things near the player, the
    // way Lua uses player.position() and player.facing(). After init().
    // Chaos Buddies: carrying slows you (player.speedScale, and p2.speedScale for player 2).
    void setSpeedScale(float s) { m_speedScale = s < 0.1f ? 0.1f : (s > 4.0f ? 4.0f : s); }
    float speedScale() const { return m_speedScale; }
    // Chaos Buddies: no sprint while carrying a crate (G564): the sprint button runs at the run's pace.
    void setSprintAllowed(bool on) { m_sprintAllowed = on; }
    bool sprintAllowed() const { return m_sprintAllowed; }
    // Chaos Buddies' barbed wire: what the hands hold ("hang", "climb",
    // "vault", "leap", "wallrun"; nullptr on the ground or in the air) and
    // letting go of it (khy::Locomotion::loseGrip).
    const char* gripState() const;
    bool loseGrip() { return m_loco && m_loco->loseGrip(); }
    // Chaos Buddies' knockout (a full slap, a fast wall stone): while down the
    // player takes no move, jump or crouch input; the game's script lays the
    // body down (ragdoll.*) and keeps the feet under it (teleport).
    // Knocked out or staggered (knockout.lua): no input, and the capsule is placed by the script (it follows the
    // body's ragdoll) without being simulated, so it never shoves its own ragdoll's limbs about while it lies or steps.
    void setDown(bool down);
    void metInTheWay(const glm::vec3& eye, const glm::vec3& feet); // what the see-through hides this frame
    bool down() const { return m_down; }
    // CB 1.33, slide slaps: "slide" while sliding (khy::Locomotion::sliding), "slidejump" in
    // the air after jumping out of a slide (until the feet are down again), else nullptr.
    const char* slideState() const;
    // The held jump winding up: its load 0..1 and kind ("tap", "squat", "leap"); false when no jump winds up
    // (player.jumpCharge, p2.jumpCharge: each player's charge bar)
    bool jumpCharge(float& load, const char*& kind) const;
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
    std::string m_luaTable = "player";
    bool m_luaBound = false;
    // The model a hand carries for `model`: a copy without its wall plate or bracket when it has
    // them (khy::modelHeldTrim), else `model` itself. Made once per model (task 133k).
    khy::ModelModule::ModelId carriedModel(khy::ModelModule::ModelId model);
    void registerGesturesLua();
    void updateSkin();
    void playSteps(float dt);
    void setCaptured(bool on);

    khy::Application* m_app = nullptr;
    uint32_t m_jumpFeelGen = 0; // the player.jumpFeel change this player applied last
    void applyJumpFeel();
    float m_speedScale = 1.0f, m_appliedScale = 1.0f; // player.speedScale (Chaos Buddies: carrying crates; KD: the speed stat)
    bool m_sprintAllowed = true; // player.speedScale(x, {sprint = false}): sprint held runs at the run's pace
    bool m_bodyHidden = false; // player.setBodyVisible(false): the own body is not drawn
    bool m_down = false;       // setDown (Chaos Buddies: knocked out)
    // Spawn guard (khy/SpawnGuard.h, test runs only): the start spot is checked a few frames in, once the game's scripts
    // have built the ground and the buildings around it; a teleport is checked at once.
    void guardSpawn(const glm::vec3& feet, const glm::vec3& facing);
    glm::vec3 m_startFeet{ 0.0f }, m_startFacing{ 0.0f };
    int m_startCheckIn = -1; // updates until the start spot is checked (-1: nothing to check)
    int m_fallWatch = 0;     // its fall guard watch (khy/SpawnGuard.h; 0: not a test run)
    bool m_scriptMayFall = false; // player.mayFall(true): the script's own allowance (park() allows a fall too, start() puts this back)
    bool m_slideJumpAir = false; // jumped out of a slide, not landed yet (slideState)
    khy::RigidBodyModule* m_rigid = nullptr;
    khy::InputModule* m_input = nullptr;
    khy::RigidWorld::CharacterId m_player = 0;
    std::unique_ptr<khy::Locomotion> m_loco;
    khy::CameraRig m_rig;
    khy::Camera m_ownCamera; // a player other than player 1 (task 179)
    std::unique_ptr<PlayerBody> m_mannequin;
    std::unique_ptr<khy::DynamicMeshRenderer> m_body; // the block, without the mannequin
    std::unique_ptr<khy::DynamicMeshRenderer> m_crate; // carry(): the crate in the arms
    float m_carrySize = 0.0f;
    float m_carryHeight = 1.0f; // player.carryHold: the crate's middle above the feet
    float m_carryGap = 0.14f;   // and its back face in front of the body
    bool m_carryDraw = true;
    // The crate goes with the chest (Kees 2026-12-09: "when you're holding the crate, the arms don't move and just the body
    // moves ... the arms stay fixed, just like a sledgehammer"): the chest's height above the feet, eased over about a
    // second, so the crate rises and drops with each step's bob (and sways with the chest) and the arms keep one pose.
    float m_carryChestRest = -1.0f;
    glm::vec3 carryBodyOffset(const glm::vec3& feet) const; // the chest's lean, sway and bob, for the crate (world)
    glm::mat4 carryFrame() const;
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
    // player.hold's options as the script gave them, and the editor's carry and worn they were taken with (re-read a few
    // times a second: an edit in Animation Studio > Holding shows on the player at once).
    struct HoldOpts {
        khy::ModelModule::ModelId model = 0;
        float grip = 0.25f, radius = 0.02f;
        bool gripGiven = false, grabFirst = false;
        bool low = false;
        float restTilt = 0.0f, kg = 1.5f;
        float scale = 1.0f; // player.hold{scale}: the thing drawn this much bigger, about its grip
        bool left = false, twoHands = false;
        float support = 0.06f;
        bool armSwing = false; // player.hold{armSwing}: the arm keeps the clip's swing, the thing in its hand (CB G581)
    };
    bool holdWith(const HoldOpts& opts);
    void applyWorn(const khy::interact::Entry* entry);
    std::optional<HoldOpts> m_holdOpts;
    khy::interact::Carry m_holdCarry;
    // the held thing's grab point when it was taken (interactions.json): moved in the editor, it is taken again (Kees 9 Dec 21:04)
    std::optional<glm::mat4> m_holdGrab;
    float m_holdGrabGrip = 0.0f, m_holdGrabRadius = 0.0f;
    khy::interact::Worn m_holdWorn;
    khy::interact::Worn m_scriptWorn; // what player.holster last set (every field it has)
    float m_holdRecheck = 0.0f;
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
    float m_turnLimit = 0.0f;                           // limitTurn: degrees a second, 0 none
    std::optional<glm::vec3> m_blockAhead;              // blockAhead
    std::function<bool(glm::vec3&, glm::vec3&)> m_handsOn; // handsOn
    float m_handsBow = 0.0f;                            // degrees bowed to reach handsOn's points
    bool m_handsBowing = false;                         // the bow is ours (eased out after handsOn ends)
    float m_handsLean = 0.0f;                           // degrees leaned from the ankles to reach handsOn's points (G335)
    HandsReach m_handsReach;                            // handsReach
    float m_handsShort = 0.0f;                          // handsShort
    std::optional<glm::vec2> m_baseTurns;  // turnRate, sprintTurnRate before limitTurn
    std::optional<glm::vec4> m_baseSpeeds; // walk, run, sprint, crouch before player.speedScale (D-50)
    std::string m_gripSource = "none";      // D-51: player.grips()
    // A strike aimed at the crosshair (TASKS 1.39): the body turns to `m_strikeFace` (flat) at 720 degrees a second
    // for `m_strikeFaceLeft` seconds, over what the walk would turn it to.
    glm::vec3 m_strikeFace{ 0.0f };
    float m_strikeFaceLeft = 0.0f;
    glm::vec3 m_strikeFaceNow{ 0.0f }; // where that turn has got to
    struct Skin;
    std::unique_ptr<Skin> m_skin;     // skin()
    // Full-body first person (Kees 2026-11-24, khy/FirstPersonBody.h): the eyes of the drawn body,
    // its head folded away, so looking down shows the body. m_fpOn: the copy it is attached to.
    khy::FirstPersonBody m_fp;
    khy::ModelModule::InstanceId m_fpOn = 0;
    void firstPersonEyes(const glm::vec3& drawFeet, float dt);
    khy::VehicleRider m_ride; // player.ride: sitting on a vehicle.spawn vehicle, or in a model with a vehicle rig
    void stopRiding();        // gets off, standing beside it (nothing when not riding)
    // KD gap 3, riding a rigged model: the camera at its cockpit eye (first person) or its chase place (third person,
    // V switches), and its sticks on the vehicle HUD (engine/ui/vehicle_hud.rml) when its rig says "HUD".
    void rideCamera(khy::Camera& cam);
    struct RideHud;
    std::unique_ptr<RideHud> m_rideHud;
    void updateRideHud();
    struct Steps;
    std::unique_ptr<Steps> m_steps;   // footsteps (playSteps)
    std::vector<glm::mat4> m_stepBones;
    bool m_steerSlow = false;
    bool m_steerFast = false; // steer{fast = true}: as the sprint button held
    bool m_captured = false;
    bool m_mouseFreed = false;         // player.freeMouse: a menu has the pointer
    bool m_recaptureAfterMenu = false; // the camera had the mouse before the menu
    bool m_parked = false; // park(): out of the world until start()
    uint64_t m_warpEditsSeen = 0; // watch::animEditsGeneration() the warp tracks were last taken at
    bool m_jumpQueued = false;
    // The tools' switches (faceCamera, setControlsTaken, sideView, autoWalk, kick, shake).
    bool m_noJump = false; // player.noJump: the game has Jump for something else
    bool m_traversalOff = false;              // player.traversal(false): no vaults, climbs or ledge grabs
    std::array<float, 3> m_traversalSaved{};  // the walk, sprint and air sensors' maxHeight before it
    bool m_noVault = false; // player.noVault: no vault, climb or hang (Locomotion::Settings::traverse)
    glm::vec3 m_faceWay{ 0.0f };
    bool m_faceBackOnly = false; // faceWay holds only while the stick points back from it // faceWay: this frame's held facing (zero: none)
    bool m_faceCamera = false, m_controlsTaken = false, m_grabClick = false, m_sideWanted = false, m_autoWalk = false;
    float m_aimBlend = 0.0f, m_kickBack = 0.0f, m_shake = 0.0f;
    float m_side = 0.0f, m_sideSign = 1.0f, m_sideDistance = 1.0f, m_sideLift = 0.35f;
    uint32_t m_shakeSeed = 0x9e3779b9u;
    glm::vec3 m_sideFocus{0.0f}, m_autoMove{0.0f}, m_autoFace{0.0f, 0.0f, -1.0f};
    void sideAndShake(const glm::vec3& drawFeet, float dt);
    float m_jumpHoldLeft = 0.0f; // s player.jump{hold} still holds the jump button down
    // Task 122d: how low the body is (0 standing, 1 crouching, 2 crawling), from the ceiling ahead
    // and above (updatePosture), with the crouch button's own toggle; the eased weights the body gets.
    void drawSoles();
    void updatePosture(khy::Locomotion::Input& li, float dt);
    int m_posture = 0;
    int m_refusedWant = -1;   // a posture change refused for want of room, still wanted (-1: none); KHY_POSTURE_LOG
    int m_refusedFrames = 0;  // frames it has been refused
    bool m_crouchToggle = false;
    bool m_crouchKeyBlocked = false; // crouchKeyBlocked
    bool m_crouchHeld = false; // the crouch binding's toggled state last frame (each change is one press)
    float m_crouchWalk = -1.0f;  // G876: locomotion.crouchSpeed as tuned (the walk's own field carries the crawl's blend)
    float m_crouchWrote = -1.0f; // G876: what updatePosture last put in that field (another value there is a new tuning)
    // autoPosture, or KHY_AUTO_POSTURE=0/1 when set (read once)
    bool autoPostureNow() const {
        static const int env = [] { const char* e = std::getenv("KHY_AUTO_POSTURE"); return e && *e ? (*e == '0' ? 0 : 1) : -1; }();
        return env < 0 ? autoPosture : env == 1;
    }
    std::string m_tuning;     // G876: the file's keys with player.tune's over them, one JSON object
    std::string m_fileTuning; // what data/player_tuning.json says
    std::string m_liveTuning; // what player.tune and the editor's rows set
    bool loadTuningFile();    // data/player_tuning.json into m_fileTuning when it changed; true when it did
    std::filesystem::file_time_type m_tuningFileTime{};
    float m_tuningCheck = 0.0f; // s to the next look at the file
    bool m_lie = false;            // autoPosture off: lying down (the crawl) on the player's own hold / double press
    double m_lastCrouchPress = -10.0; // autoPosture off: when the last crouch press was (a second one soon after lies down)
    double m_postureClock = 0.0;      // autoPosture off: seconds of play, for the double press
    float m_crouchW = 0.0f, m_crawlW = 0.0f, m_ceiling = 99.0f, m_headShare = 3.0f; // m_headShare: the duck, m the head bone may be over the floor (G120)
    float m_proneW = 0.0f; // G120 part 2: 0..1 how far down flat on the belly (eased; the camera comes down with it)
    float m_mouseSensitivity = 0.12f; // degrees per pixel
    // Task 122g: seconds since the player last turned the camera (mouse or
    // stick). A script's walk (steer) only eases the camera round behind the
    // body once the player has let go of it for steerCameraWait seconds, and
    // player.looking() tells a script (the walk demo's autoplay hands its
    // camera back on the first turn).
    float m_sinceLook = 1e6f;
    // player.viewCycle: what the view button (V, right stick click) steps through; empty = first/third toggle.
    // distance <= 0 keeps the arm as it is.
    struct ViewStop { bool first = false; float distance = 0.0f; };
    std::vector<ViewStop> m_viewCycle;
    int m_viewAt = 0;
    float m_steerCameraWait = 1.5f;
    // G493: riding a vehicle, the camera eases behind it (per second, of the angle left) once it goes faster than this
    // (m/s) and the player has left the camera alone for steerCameraWait.
    float m_rideCameraEase = 1.5f, m_rideCameraSpeed = 1.0f;
    glm::vec3 m_rideLastSeat{0.0f};
    // player.ride{camera = {distance, height}}: the chase arm and boom height while riding (0: the walking camera's),
    // eased by m_rideCam; the Used copies keep easing out after getting off.
    float m_rideArm = 0.0f, m_ridePivot = 0.0f, m_rideArmUsed = 0.0f, m_ridePivotUsed = 0.0f, m_rideCam = 0.0f;
    bool m_rideSeatSeen = false;
    float m_stickSpeed = 200.0f;      // degrees per second at full stick
};

} // namespace starter
