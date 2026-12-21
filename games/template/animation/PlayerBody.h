#pragma once

#include <algorithm>

#include <filesystem>
#include <functional>

#include "khy/AnimPlayer.h"
#include "khy/CharacterIk.h"
#include "khy/Equipment.h"
#include "khy/HoldClimbPose.h"
#include "khy/Interactions.h"
#include "khy/LiveWatch.h"
#include "khy/Locomotion.h"
#include "khy/Mantle.h"
#include "khy/MotionLimits.h"
#include "khy/MotionVerifier.h"
#include "khy/PosePops.h"
#include "khy/ProceduralAnim.h"
#include "khy/RigidWorld.h"
#include "khy/TwoHandBody.h"
#include "khy/TwoHandTool.h"
#include "khy/modules/ModelModule.h"
#include "khy/net/AnimSync.h"

#include "CarryClear.h"
#include "CarryKnees.h"
#include "PlayerCrawl.h"
#include "PlayerGestures.h"
#include "khy/PoseCheck.h"
#include "khy/TwoHandBody.h"
#include "khy/TwoHandTool.h"

#include <cstdint>
#include <memory>
#include <optional>
#include <string>
#include <vector>

namespace starter {

// The two-handed tool's swing, holds and pose check are the engine's (shared with every game, 2026-11-25).
using khy::PoseCheck;
using khy::TwoHandSwing;

// The player's body: Quaternius' CC0 mannequin (assets/animations/
// UAL1_Standard.fbx, it ships with the engine) played by khy::AnimPlayer
// from what khy::Locomotion is doing, with khy::CharacterIk on top: feet
// flat on steps and slopes, a lean into speeding up and turning.
//
// Climbing onto a ledge is ALS-style (khy/Mantle.h, docs/LOCOMOTION_ALS.md):
// with the Universal Animation Library 2 (UAL2.fbx next to UAL1, or the
// pack in the asset folder) its ClimbUp_1m / ClimbUp_2m clips play, and
// the body follows a curve baked from each clip's own pelvis path, so the
// hands land on the edge. SafetyVault plays for vaults, the wall-run loops
// on walls. Without UAL2 the jump clips stand in and the hands go on the
// edge with IK (the look the engine had before); the downloads carry
// ClimbUp_1m of UAL2's free edition, so only the 1 m climb has its clip.
//
// Hanging comes from Mixamo clips when you have them (free to use, not
// FOSS, so never in the repository: assets/animations/mixamo/, the list
// is in docs/LOCOMOTION_ALS.md): braced (feet on the wall) or free (no
// wall under the edge) idle, shimmy, the catch, letting go, hops to the
// next edge and the climb up. A missing side is the other one mirrored.
//
// Your own character: put its file in assets/ and load it here instead;
// a humanoid with the usual bone names takes these clips as they are.
class PlayerBody {
public:
    PlayerBody();
    ~PlayerBody();
    // More clips than the walking, climbing and swinging the body loads for itself, asked for before load(): volume 2's
    // clips whose names hold any of `ual2` ("Melee_", "Hit_Knockback": a fighter's hook, knee, knockback), and with
    // `ual1Full` the whole volume 1 (UAL1.fbx: a kick, dodges, the hits to the head and the stomach) where it is found.
    struct ExtraClips {
        std::vector<std::string> ual2;
        bool ual1Full = false;
    };
    void setExtraClips(ExtraClips extra) { m_extraClips = std::move(extra); }
    // Loads the mannequin. False: it isn't there (draw something else). `speeds`: the walk, run and sprint the controller
    // moves at (the game's own, PlayerModule::tuneLocomotion), where the mixer puts the walk, jog and sprint clips.
    bool load(khy::ModelModule& models, const khy::Locomotion::Settings& speeds = khy::Locomotion::Settings{});
    bool loaded() const { return m_instance != 0; }
    // A look at the feet (PlayerModule::showSoles draws it): the sole casts of the last frame. Each standing foot's
    // sole is cast down in two halves, heel and ball; a half says where its points ended up, whether it found something
    // to stand on, where, and which way that face points.
    struct SoleView {
        std::vector<glm::vec3> points; // world, where the cast left them
        bool found = false;
        glm::vec3 hit{0.0f};                // on the face that stopped it
        glm::vec3 normal{0.0f, 1.0f, 0.0f}; // of that face
        float lift = 0.0f;                  // m the half has to go up from where the animation put it
    };
    const std::vector<SoleView>& soleView() const { return m_soleView; }
    bool keepSoleView = false; // off: nothing is kept (the casts cost the same)
    // The mantles this body's clips were baked into: hand them to
    // Locomotion::Settings::mantles (null until load()).
    // With the editor's moved warp windows and contacts laid over (khy/AnimEdits.h editedWarp, task 46b).
    std::shared_ptr<const khy::MantleSet> mantles() const;
    // The vault clip's path for motion warping (Locomotion::Settings::vaultWarp), null without UAL2; edited as mantles().
    std::shared_ptr<const khy::WarpTrack> vaultWarp() const;
    // Every frame, after Locomotion::update: `feet` where the body is drawn
    // (RigidWorld::characterDrawPosition), `visible` false in first person.
    void update(const khy::Locomotion& loco, khy::RigidWorld& world, khy::RigidWorld::CharacterId id, const glm::vec3& feet, bool visible,
                float dt);

    // Row 82 step 2: another machine's player in step with what its animator shows (khy::net::AnimSync). A remote copy
    // picks its clips from the Locomotion state it is shown, as before, but counted its walk's and jump's time from when
    // that state reached this machine, so its feet drifted from the sender's. syncNames(): the base layer's walk, jump
    // and fall states, the same list on every machine. captureAnim(): ours at the shared clock, for NetPlayerState::anim
    // (a few bytes; empty before load()). showRemoteAnim(): the remote player's bytes with the clock remote players are
    // drawn at (NetModule::remoteDrawTime), every frame before update(); where the base layer plays the same state as
    // the sender's, update() puts it at the sender's place and speed (a small difference is caught up over 0.1 s). Its
    // own choice of state, the arms, vaults, climbs, hangs and the IK stay local. Empty bytes (an older build): off.
    static const std::vector<std::string>& syncNames();
    std::vector<uint8_t> captureAnim(double clock);
    void showRemoteAnim(const std::vector<uint8_t>& bytes, double clock);
    bool remoteAnimOn() const { return m_remoteAnimOn; }

    // Something carried up in the right hand, the way a torch is (task 133c,
    // khy/Equipment.h): `model` held by its handle, `grip` the handle's frame
    // in the model (origin on its axis where the palm's middle goes, +Y
    // toward the end that matters: the flame), `radius` the handle's. The
    // arm brings it up from the side over `raiseSeconds`, holds it out in
    // front of the shoulder while walking, and the fingers close round the
    // handle. model 0 puts it away (lowered, then hidden). The body's
    // ModelModule instance is its own: not a shadow caster for point lights,
    // so the light it carries isn't shaded by it.
    // `from` (world): where the hand has it now (picked up off the ground,
    // task 122): the arm starts there instead of at the side. `low`: carried
    // low at the side with the arm hanging (a lantern), not held up.
    // Chaos Buddies' crate: a cube `half` m each way round `centre` (world), turned with the body's flat `facing`, in both
    // arms (the carry below: hands on its sides, fingers round it). nullopt lets go.
    void carryBox(const std::optional<glm::vec3>& centre, float half, const glm::vec3& facing, float kg = 8.0f) {
        if (!centre) {
            carryBox(std::optional<glm::mat4>{});
            return;
        }
        const glm::vec3 flat(facing.x, 0.0f, facing.z);
        const glm::vec3 f = glm::length(flat) > 1e-4f ? glm::normalize(flat) : glm::vec3(0.0f, 0.0f, 1.0f);
        glm::mat4 box(1.0f);
        box[0] = glm::vec4(f.z, 0.0f, -f.x, 0.0f); // its x: the body's left
        box[2] = glm::vec4(f, 0.0f);
        box[3] = glm::vec4(*centre, 1.0f);
        carryBox(box, glm::vec3(half), kg);
    }
    void hold(khy::ModelModule::ModelId model, const glm::mat4& grip, float radius, float raiseSeconds = 0.45f,
              const std::optional<glm::vec3>& from = std::nullopt, bool low = false, const std::optional<glm::mat4>& fromFrame = std::nullopt,
              const khy::interact::Entry* interaction = nullptr);
    // Task 175b: the hand hold() carries in, 0 left or 1 right (default). A left-handed fighter
    // carries its sword left; changed while holding, the item moves over. Lua: player.hold{hand}.
    // Where the held thing's editor settings ("still", "hold_pose") are read again while it is held, so saving them in
    // the editor shows at once (khy::HoldInHand::follow).
    void followInteraction(std::function<const khy::interact::Entry*()> source);
    void holdHand(int side);
    // Bug 218-34: what the held item weighs, kg (Lua: player.hold{kg}): the body shifts its weight
    // against it (CharacterIk::holdSteady). Default 1.5 kg.
    void setHeldWeight(float kg) { m_heldKg = std::max(0.0f, kg); }
    // The held thing drawn this much bigger or smaller, about its grip (the palm stays on the grab point): a pack whose
    // weapons are oversized against the body (Kees 9 Dec 21:20: the Synty pistol is 0.39 m long, a real one ~0.25 m).
    void setHeldScale(float s) { m_heldScale = std::clamp(s, 0.05f, 20.0f); }
    float heldScale() const { return m_heldScale; }
    // How the held item's handle leans while carried low, degrees from straight up toward forward: 0 upright (a
    // lantern), about 125 forward and down (a tool at the side, the arm hanging). Lua: player.hold{low, restTilt}.
    void setRestTilt(float degrees) { m_restTilt = std::clamp(degrees, 0.0f, 170.0f); }
    // G581 (Kees 10 Dec: "running while holding a C4 is very janky ... just have the regular running animation and the C4 in
    // his hand"): a one-hand thing rides the hand where the walk or run clip swings it, instead of being held up in front
    // of the shoulder (or low at the side) with the arm still. Lua: player.hold{armSwing = true}.
    void setHeldArmSwing(bool on) { m_heldArmSwing = on; }
    // The motion verifier on or off (KHY_VERIFY_MOTION=1 turns it on at the start), and what it
    // found so far (khy::MotionVerifier::Report::text / json). Lua: player.verifyMotion(on),
    // player.motionReport([json]).
    void verifyMotion(bool on);
    // The player was teleported (player.teleport): the next update() forgets all motion state (IK contacts, foot locks, smoothing, the
    // pose history, the verifier's last position) whatever the distance. Before, only a jump over 0.75 m did: a teleport to the same
    // spot, or a short one, carried the last scenario's stance into the next (KD B21).
    void noteTeleport() { m_teleported = true; }
    // A game's own animations folder, looked in first for UAL2.fbx (a game that keeps its paid clips outside git). Set
    // before load(); empty (the default) uses the engine's folders only.
    static void setOwnAnimations(std::filesystem::path dir) { ownAnimationsDir() = std::move(dir); }
    static std::filesystem::path& ownAnimationsDir() {
        static std::filesystem::path dir;
        return dir;
    }
    int motionResets() const { return m_resets; } // how many times update() forgot its motion state (a teleport or a jump over 0.75 m)
    bool verifyingMotion() const { return m_verify != nullptr; }
    std::string motionReport(bool json = false) const;
    int heldHand() const { return m_holdSide; }
    // The held item's ModelModule instance (0 = none): combat.wield reads its blade from it.
    khy::ModelModule::InstanceId heldInstance() const;
    // Task 196: a turn of the held item in its own space (about its handle), laid on after the hand
    // places it: combat's strike-surface aim (the edge leads the swing) and its keep-out (the blade
    // stays out of the body it hits). Identity = as the hand holds it. Lua: player.holdAdjust.
    void setHeldAdjust(const glm::mat4& itemSpace) { m_heldAdjust = itemSpace; }
    // Kees 2026-11-29 (the crowbar wedged in a joint, the hands socketed on it; the claw on a nail): the held tool held
    // still at a world transform, eased in over `seconds`, the hand(s) on its grip(s); nullopt lets it go back to the
    // hold, eased out the same way. One-handed too (poseHeld).
    // One-handed, the body bows forward (and the knees bend) when the hand's grip is over `reach` m from the shoulder,
    // at most `maxBow` degrees (leaning in to a nail low on a wall).
    // `pivot` (world): the point the tool is pinned by (the claw on the nail); one-handed, the tool turns about it as
    // far as the wrist needs (at most 45 degrees), so the hand's turn on the grip is one the wrist reaches.
    // `reverse` (Kees 2026-11-29: "using the back of the hammer you hold it in reverse ... the grip rotates 180 degrees"):
    // one-handed, the hand turns 180 degrees round the handle as the tool goes to the pin, and back as it lets go.
    void pinItem(const std::optional<glm::mat4>& world, float seconds, float reach = 0.5f, float maxBow = 40.0f,
                 const glm::vec3& pivot = glm::vec3(0.0f), bool reverse = false) {
        if (world) m_pinReverse = reverse;
        m_pinReach = reach;
        m_pinMaxBow = maxBow;
        if (world && !m_pinOn && m_pinWeight <= 0.0f) m_pinFix = glm::quat(1.0f, 0.0f, 0.0f, 0.0f);
        if (world) m_pinPivot = pivot;
        if (world) m_itemPin = *world;
        m_pinOn = world.has_value();
        m_pinRate = seconds > 1e-3f ? 1.0f / seconds : 1000.0f;
    }
    bool itemPinned() const { return m_pinOn && m_pinWeight >= 1.0f; }
    // Kreative Destruction D-43: a long tool in both hands (a sledgehammer). After hold():
    // `support` is the lower hand's grip frame in the model (the end of the handle), the
    // held hand's grip is the upper one; `face` (model space, across the handle) the way
    // the head's striking face looks. Carried across the body, swung with swingTwoHands().
    void holdTwoHands(const glm::mat4& support, float radius, const glm::vec3& face, float length = 0.7f, float faceOffset = 0.0f);
    bool twoHands() const;
    // A two-handed swing (TwoHandSwing): `seconds` the whole of it, the head meets the target
    // `hitAt` seconds in. With `target` (body space: x right, y up, z forward from where the feet
    // will be at the hit) the face meets that point looking `face` (D-46); without, a swing at
    // a point in front at chest height. False when nothing is held in two hands.
    bool swingTwoHands(float seconds, float hitAt, const std::optional<glm::vec3>& target = std::nullopt,
                       const glm::vec3& face = glm::vec3(0.0f, 0.0f, 1.0f));
    // Grip -> the middle of the head (m), for aiming a swing; 0 when nothing is held in two hands.
    float twoHandLength() const;
    float twoHandFaceOffset() const; // D-51: the striking face ahead of the handle (m)
    // The contact pose's handle direction for a face (body space): where the hands go relative
    // to the target (TwoHandSwing::aim), so the player can step to the right spot.
    const TwoHandSwing& twoHandSwing() const { return m_twoHand; }
    // D-51: the pose check on the two-handed hold and swing (animation/PoseCheck.h); start() it, read it after.
    PoseCheck& poseCheck() { return m_poseCheck; }
    bool swinging() const { return m_twoHand.active(); }
    // b59 swing film: the body walks up to a two-handed swing's stance, or stands in it (PlayerModule). No stair gait
    // then: walking up to a hut it took the concrete slab's 15 cm lip for a flight, stayed on standing and dropped the
    // hips up to 20 cm (stairDrop) into a squat for the whole swing, the lead foot up on the lip half a metre out.
    void setSwingStance(bool on) { m_swingStance = on; }
    // Both feet down on the ground and neither taking a step (CharacterIk): the walk's last step has landed.
    bool feetSettled() const {
        return m_ik.footDown(khy::CharacterIk::Left) && m_ik.footDown(khy::CharacterIk::Right) && !m_ik.footStepping(khy::CharacterIk::Left) &&
               !m_ik.footStepping(khy::CharacterIk::Right);
    }
    void setCarryGuard(bool on) { carryGuard = on; } // B9: off while an aimed swing walks up
    // Kees 2026-11-25: the two-handed hold follows the pace (standing, walking, running); in first person
    // the shoulder rest (the others fill the view). The next swing's style: side (fire) or overhead (alt fire).
    void setHoldView(bool firstPerson, float walkSpeed, float runSpeed) { m_holdFirstPerson = firstPerson; m_holdWalk = walkSpeed; m_holdRun = runSpeed; }
    void setSwingStyle(TwoHandSwing::Style st);
    float swingTime() const { return m_twoHand.t; } // seconds into the two-handed swing, -1 = none
    // Kees 2026-11-28 (the charged swing, khy/ChargedStrike.h): while `hold`, the two-handed swing or the strike clip
    // stops in its wind-up at `windBack` (0..1) of it, and the two-handed wind-up reaches `extraWind` (share) further
    // back with the shoulders `extraTwist` further round at windBack 1. Let go (hold false) and it plays on into the
    // hit from there, the deeper wind-up kept for this swing (a faster head). The next swing starts from its own numbers.
    void holdWindUp(bool hold, float windBack, float extraWind = 0.0f, float extraTwist = 0.0f);
    bool windUpHeld() const { return m_windHold; }
    // Kees 2026-11-28 (the sledge through the neck): how deep the held tool went into the body (not the arms) while
    // swinging or winding up, since reset: worst mm, frames measured, frames it was in by more than 5 mm.
    struct SwingClearance { float worstMm = 0.0f; int frames = 0, inFrames = 0; float worstAt = 0.0f; float gripWorstMm = 0.0f, topOffMm = 0.0f, lowOffMm = 0.0f; };
    const SwingClearance& swingClearance() const { return m_swingClear; }
    void resetSwingClearance() { m_swingClear = {}; }
    // Kees 2026-11-28 ("I still see clipping"): how deep the hands' skin (each finger's segments, the thumb's, the palm) went
    // into the carried piece's solids as drawn (khy::surfaceDepth), and what the finger wrap cost (microseconds a frame).
    struct CarryClearance { float worstMm = 0.0f, frameMm = 0.0f, armMm = 0.0f; std::string worstPart; int frames = 0, inFrames = 0; float fingerUs = 0.0f, fingerUsMax = 0.0f; int fingerCalls = 0; };
    const CarryClearance& handsInPiece() const { return m_carryClear; }
    void resetHandsInPiece() { m_carryClear = {}; }
    // Kreative Destruction D-44: the held tool goes on the back (true), the hands free to
    // carry; false takes it back into the hands.
    void stow(bool on);

    // On climbing holds (khy/HoldClimbPose.h, the climb race): the game's khy::Climber puts the hands, feet and
    // hips; the body hangs from them (its hang clip, a crouch over the top) instead of following Locomotion, with
    // `yaw` the way it faces (degrees, as Locomotion::facingYaw). Set it every frame before update(); nullopt hands
    // the body back to Locomotion (the arms and legs let go over a few frames).
    void climbHolds(const std::optional<khy::HoldClimbInput>& in, float yaw = 0.0f) {
        m_holdIn = in;
        m_holdYaw = yaw;
    }
    bool climbingHolds() const { return m_holdIn.has_value(); }
    // Balance as drawn, every frame on the ground (Kees 2026-12-01: feet about half a body width apart, never crossed, the body
    // over its feet): sep m the right foot is to the body's right of the left one (below 0: crossed), off m the centre of mass is
    // outside the feet standing still, badFor s either has lasted. A game may let the body fall on it (walk_demo's fall option).
    struct Balance {
        float sep = 0.2f;
        float off = 0.0f;
        float badFor = 0.0f;
        bool crossed = false;
    };
    const Balance& balance() const { return m_balance; }
    const khy::HoldClimbState& holdClimb() const { return m_holdState; }
    const khy::HoldClimbRig& holdClimbRig() const { return m_holdRig; }
    // A climber with this body's reach (its arms, hands and legs), on top of `base`.
    khy::Climber::Settings climberProportions(khy::Climber::Settings base = {}) const;
    // Draws the body with another model of the same skeleton (a tinted or dressed copy of the mannequin, the climb
    // race's outfits). The pose carries on. 0 goes back to the body's own model.
    void setModel(khy::ModelModule::ModelId model);
    // The body to draw (Kees 9 Dec: the female body, picked in the menu): "male" (the mannequin), or "female" (UAL's
    // Mannequin_F.fbx from the Universal Animation Library pack under assets/animations, the same 66 bones). False
    // and why when the file is missing or its bones differ; the pose and the clips stay as they are.
    bool setBody(const std::string& kind, std::string* why = nullptr);
    // The body drawn as another model of the mannequin's bones (Kees 13 Dec: Chaos Buddies' "Human" bodies, Quaternius'
    // Universal Base Characters dressed in the team's colours; the game loads it with models.load). 0 or the
    // mannequin's own model goes back to it. False and why when the model's bones are not the mannequin's, in order.
    bool setBodyModel(khy::ModelModule::ModelId model, std::string* why = nullptr);
    bool stowed() const;
    // Kees 2026-11-28 ("the claw hammer can be slotted to the hip since it's small ... a toolbelt to hang the hammer
    // in to make it move like keys that are hanging"): where stow() puts the tool, and how it swings there.
    struct Holster {
        khy::EquipSlot slot = khy::EquipSlot::Back; // Back, HipLeft or HipRight
        bool swing = true;      // on a hip: it hangs from the belt loop and swings with the body
        float spring = 22.0f;   // 1/s^2: how hard it swings back to hanging straight
        float damping = 2.5f;   // 1/s: how fast the swinging dies down
        float maxDegrees = 40.0f; // it swings no further from hanging straight
        float tiltOut = 10.0f;  // degrees: hanging, its bottom out from the leg (it clears the thigh as the leg swings)
        float loopBelowTop = 0.06f; // m: the belt loop under the tool's top (the head rests on it)
        float out = 0.09f;      // m: the loop out from the hip's skin
    };
    void setHolster(const Holster& h);
    const Holster& holster() const { return m_holster; }
    // While a tool hangs on a hip: that hip's socket in world space, the frame the holster's `out` (+Z) and
    // `loopBelowTop` (+Y, the tool's top above its belt loop) are laid in. The editor's gizmo on the worn spot uses it.
    const std::optional<glm::mat4>& holsterHip() const { return m_holsterHip; }
    // The editor's grip for the held thing (its interactions entry: the grab point's hand as the grip kind,
    // and the grip blocks the fingers stay out of; khy::applyInteractionGrip). Call after hold(); a
    // two-handed tool's lower hand takes the same kind. Nothing changes when the entry says nothing.
    void applyEditorGrip(const khy::interact::Entry& entry);
    // Where the right hand bone goes (world) to hold an item standing at
    // `itemWorld` by the grip hold() would give it (`grip`, `radius`):
    // task 122b, the pick-up takes the handle instead of the middle.
    std::optional<glm::mat4> handToTake(const glm::mat4& grip, float radius, const glm::mat4& itemWorld) const;
    // While picking something up: its body as a box (world frame, half
    // size) for the hand-inside measure (Stats::pickInsideWorstMm).
    void watchPick(const std::optional<glm::mat4>& box, const glm::vec3& half) { m_pickBox = box; m_pickHalf = half; }
    // G155 / Kees 2026-11-28 ("I have a very big problem with clipping"): a loose piece carried in both
    // arms (CarryModule): `box` its middle and axes (world), `half` its half size, `kg` its weight. The
    // hands take its sides (under it when it is wider than the shoulders), the body leaning against
    // it. nullopt: nothing carried, the hands go back to the clip. Set every frame while carrying.
    // G163 (Kees 2026-11-28): the box is kept in the body's frame (it was given in world space as the body stands now), so the
    // next frame's hands go to it wherever the body has moved, and the piece is then put where the hands are (carryContact).
    // The hands choose where they hold the carried piece again (it was turned: carry.turn).
    // 1: the carried piece hangs from the right hand at the side (CarryModule carry.hands), 2: held in both arms.
    void carryHands(int n) { m_carryHands = n == 1 ? 1 : 2; }
    // Kees 2026-12-01 (with photos: a board under the arm, a poster held up in front, a plank overhead): a person carries a
    // piece the way that fits it. Front: in both arms in front (on its sides, or from under on the palms and forearms);
    // Top: flat over the head on the raised palms, the wrists turned back; Under: on edge along the right side, its top
    // under the armpit, the arm down over its outer face and the hand under its bottom edge. The game places the piece
    // (carryPlace says where for all but Front); chooseCarryGrip tries each and keeps the one that clips least.
    // Back (Kees 2026-12-01, photos of a sack and a stone carried so): bent forward, the piece on the upper back, the hands
    // over the shoulders on its top edge.
    enum class CarryGrip : uint8_t { Front, Top, Under, Back };
    static constexpr int kCarryGrips = 4;
    static constexpr float kBackLeanDegrees = 35.0f; // the trunk bent forward under a piece on the back
    static constexpr float kBackpackLeanDegrees = 12.0f; // carryPose1215: hardly bent under a backpack
    static constexpr float kBackpackArmDegrees = 60.0f;  // carryPose1215: the arms this far below level, down and back
    static constexpr float kBackpackGap = 0.06f;         // carryPose1215: m between the back and the piece
    static bool carryPose1215();                          // KHY_CARRY_POSE_1215=0: the poses before (PlayerBody.cpp)
    static float backLeanDegrees();
    static const char* carryGripName(CarryGrip g);
    static std::optional<CarryGrip> carryGripNamed(const std::string& name);
    void carryGrip(CarryGrip g) {
        if (g == m_carryGrip) return;
        m_carryGrip = g;
        carryRegrip();
    }
    CarryGrip carryGrip() const { return m_carryGrip; }
    // Under the arm: which arm holds it, 0 left or 1 right (the default); the piece goes to that side (carryPlace).
    void carryUnderSide(int side) {
        side = side == 0 ? 0 : 1;
        if (side == m_carryUnderSide) return;
        m_carryUnderSide = side;
        carryRegrip();
    }
    int carryUnderSide() const { return m_carryUnderSide; }
    // Where a piece goes in `grip` (Top, Under, Back): its middle (world) for the body standing at `feet` facing
    // `facing` (flat), and the way (world) its longest, middle and thinnest sides lie along. `sortedHalf`: its half sizes
    // longest first. Front is the game's own place (CarryModule's).
    struct CarryPlace {
        bool set = false; // false: the game's own place (Front, unless the piece is cradled on the forearms)
        glm::vec3 middle{0.0f};
        glm::vec3 way[3] = { glm::vec3(1.0f, 0.0f, 0.0f), glm::vec3(0.0f, 0.0f, 1.0f), glm::vec3(0.0f, 1.0f, 0.0f) };
    };
    // Front gives a place only for a flat piece too wide to hold by its sides (Kees 2026-12-01: "align the palms and
    // forearms ... so that the plank rests flush on both and make 4 contact points"): flat on both forearms, level from
    // the elbows forward, its near edge just ahead of the belly.
    CarryPlace carryPlace(CarryGrip grip, const glm::vec3& sortedHalf, const glm::vec3& feet, const glm::vec3& facing) const;
    // Where the elbow sits under a piece cradled on level forearms whose bottom face is `bottomY` up from the feet
    // (cradleElbow): how far ahead of the shoulder, and its height; false when the bottom is out of a level forearm's reach.
    bool cradleElbow(float bottomY, float& ahead, float& height) const;
    // The cradled piece's bottom face, up from the feet: on level forearms from elbows kCradleElbowAhead ahead of the
    // shoulders (the belly's front, so the near edge clears it).
    float cradleBottomY() const;
    static constexpr float kCradleElbowAhead = 0.13f; // m
    static constexpr float kFlatSide = 0.14f; // m: a flat piece wider than this either side of its middle is held from under
    // Each grip tried on the body as it stands (two-bone arms to where poseCarry puts the hands, the chest and the head as
    // capsules): how deep the arms, chest and head would be in the piece, in mm, a reach the arm falls short of counted
    // as depth too. `frontBox`, `frontHalf`: the piece's box (world, its axes) and half sizes on them where the game holds
    // it in front. The least wins; Front on a tie.
    CarryGrip chooseCarryGrip(const glm::vec3& sortedHalf, const glm::mat4& frontBox, const glm::vec3& frontHalf, const glm::vec3& feet, const glm::vec3& facing,
                              float scoresMm[kCarryGrips]) const;
    void carryRegrip() {
        m_carrySlotSet[0] = m_carrySlotSet[1] = false;
        m_carryRegripFrames = kCarryRegripFrames;
        m_carryAcrossK = m_carryUpK = -1;
    }
    void carryBox(const std::optional<glm::mat4>& box, const glm::vec3& half = glm::vec3(0.0f), float kg = 0.0f) {
        m_carryBox = box;
        if (!box) m_carryHoldTurn.reset();
        if (box && m_models && m_instance != 0) m_carryBoxLocal = glm::inverse(m_models->transform(m_instance)) * *box;
        else m_carryBoxLocal.reset();
        if (!box) m_carryDrawnLocal.reset();
        if (!box) m_carryContact = false;
        m_carryHalf = half;
        m_carryKg = kg;
    }
    // G240 r8: while a piece is being picked up it lies turned (on its edge, tilted) and turns to how it will be held
    // first. `turn` (world): the piece's turn as it will be held. The hands' places on it are then chosen on the piece as
    // it will be held (palms under a flat plank) and put where those places are on it as it lies now, so they ride it
    // through the turn. Nothing: chosen on the box as given (the carry itself, before).
    void carryHoldTurn(const std::optional<glm::quat>& turn) { m_carryHoldTurn = turn; }
    // Where a hand goes on the carried box this frame (world), for the box's own placement and the tests.
    // G163: this frame's grip slots, in the carried box's own frame (`box`, world, as the hands were posed to it), and where the
    // palms really are (world), after the arm IK and the fingers. False when no carry was posed this frame.
    // `slides`: the slots are on the piece's under side, the line between them along it, so they may slide along it (a
    // board held from under is held wherever the hands are on it).
    bool carryContact(glm::mat4& box, glm::vec3 slotInBox[2], glm::vec3 palm[2], bool* slides = nullptr, glm::vec3* palmOut = nullptr) const {
        if (!m_carryContact) return false;
        if (slides) *slides = m_carryUnder;
        if (palmOut) for (int i = 0; i < 2; ++i) palmOut[i] = m_carryPalmOut[i];
        box = m_carryPosedBox;
        for (int i = 0; i < 2; ++i) {
            slotInBox[i] = m_carrySlotInBox[i];
            palm[i] = m_carryPalm[i];
        }
        return true;
    }
    // The way out of the carried piece at a hand (world): the face it holds (up under a board held from under).
    glm::vec3 carryFace(int side) const { return m_carryFace[side == 0 ? 0 : 1]; }
    std::optional<glm::vec3> carryHand(int side) const { return m_carryBox ? std::optional<glm::vec3>(m_carryHandAt[side]) : std::nullopt; }
    bool holding() const;
    // Clips only (Kees 2026-12-09, Chaos Buddies: "let's not use procedural animations for this game ... use static
    // animations for jumping, sliding and vaulting and such, and we'll just correct it"): every body in the game takes
    // its jump, fall and slide from authored clips. Off: the slide's made pose (slidePose), the jump's arm swing, trunk
    // hinge and load crouch (khy::jumpBody); a slide plays a slide clip when the set has one (Slide_Loop, Slide, ...),
    // else the crouch clips. The vault (SafetyVault, warped onto the fence) and the arms lowered in the air
    // (khy::lowerArmsInAir: a fixed correction of the jump clip's T-pose arms) stay. Kees 2026-12-09 (AA): the run is the
    // clip too, with no wall touch, squeeze, balance arms, slope or speed lean over it (a script's reach, the slap, stays),
    // and a standing jump's charge blends the idle into Crouch_Idle_Loop by its load (m_jumpCharge). player.clipsOnly(on).
    static void setClipsOnly(bool on) { s_clipsOnly = on; }
    static bool clipsOnly() { return s_clipsOnly; }
    // The held model's world transform (where it is drawn), nullopt when nothing is held.
    std::optional<glm::mat4> heldTransform() const;
    glm::mat4 drawnHeld() const; // heldTransform as drawn (setHeldScale about the grip)
    // 0 = at the side .. 1 = held up.
    float heldRaise() const;

    // Weight (task 121): what makes the body feel heavy, each part on its
    // own switch (all on by default). The environment sets them at start:
    // KHY_ANIM_WEIGHT=0 turns them all off (the "before" look), and
    // KHY_INERTIA, KHY_FOOT_LOCK, KHY_TURN_ORDER, KHY_SETTLE = 0 or 1 one by one.
    struct Weight {
        bool hangFit = true;    // task 122c: the hanging body out of the wall, the arms within reach (KHY_HANG_FIT)
        bool carryClear = true; // task 122c: what the hand carries kept out of the body (KHY_CARRY_CLEAR)
        bool inertia = true;   // clips switch at once and the old motion dies out (khy/Inertialization.h)
        float inertiaHalfLife = 0.1f;
        bool footLock = true;  // planted feet stay put (CharacterIk::Settings::footLock)
        bool turnOrder = true; // head first, hips last
        bool settle = true;    // the pelvis dips on landing and braking
        // Fixes the pose pop detector and the ledge check found (on by
        // default; off = the look before task 121): the walk's speed comes
        // from the controller without the stairs' step-up bursts (they threw
        // the arms and legs into a sprint pose for a frame), feet rise onto
        // a step at a walking pace, a catch's hands stay out of the wall.
        bool fixes = true;
        float speedHalfLife = 0.05f; // s: the walk's speed follows the controller's this smoothly
        // Task 122b (Kees: "a muscle or a person cannot move within a certain
        // speed", "she drags the other foot"), switches KHY_BODY_LIMITS,
        // KHY_STANCE_PUSH, KHY_STRIDE_MATCH = 0 or 1:
        //  - limits: what the layers add to the clip moves at human speeds
        //    and accelerations (khy::PoseRateLimiter), with the hands kept
        //    out of what they touch afterwards;
        //  - stancePush: the body is drawn where the standing foot pushes it
        //    (the clip's foot going back under the hips moves the hips on),
        //    a few cm ahead of or behind the capsule at most, so the hips
        //    follow the push and the standing foot stays where it is;
        //  - strideMatch: the walk, jog and sprint clips play faster or
        //    slower so their own strides (measured, khy::clipStrideSpeed)
        //    cover the ground the controller moves over.
        bool limits = true;
        bool stancePush = true;
        float stancePushMax = 0.08f;      // m the drawn body may be off the capsule
        float stancePushHalfLife = 0.35f; // s it eases back to it
        bool strideMatch = true;
        // Task 122c (Kees: "One does not walk with bent knees", "it feels
        // like the character is floating"), switches KHY_STAND_TALL and
        // KHY_FEET_FLUSH = 0 or 1:
        //  - standTall: the pelvis as high as the standing legs allow, up
        //    to the idle's height (CharacterIk::Settings::StandTall): the
        //    standing knee near straight, no walking lower than standing;
        //  - feetFlush: the feet on the ground, not over it: a held foot
        //    follows the clip down as well as up (the standing foot was held
        //    at its heel strike's height, 7 cm up, all stance), a slope's
        //    plane is the floor under a foot (not its toe's ground), a step
        //    seen ahead counts only while the foot rises, a toe over the
        //    next stair backs off its edge, and a sole the clip has nearly
        //    down lies flush (FootPlacer::Settings, CharacterIk::FootLock).
        bool standTall = true;
        bool feetFlush = true;
        bool strideWarp = true; // the run's steps shortened to the ground it covers (KHY_STRIDE_WARP)
        // Running, the jog and sprint clips play no slower than this share of their own pace; the rest of a stride too long
        // for the ground is taken out of the steps (strideWarp, down to 0.6). Lower: a slower, longer, floatier stride;
        // 1: the clip's own cadence, shorter steps (CB 12 Dec, Kees: "the speed of the motion is different from the speed
        // of the character"). player.strideFeel{runRateMin}, KHY_RUN_RATE_MIN.
        float runRateMin = 0.8f;
        // Natural pace (CB 12 Dec, BUILD round 3: the run rate alone left ~6 cm of slide a plant): the speed picks the blend of
        // the walk, jog and sprint whose own strides cover it (as a blend space laid out by each clip's measured speed), so
        // every clip plays at its own cadence and the steps need no shortening; past the sprint's stride it plays faster.
        // Off (the default): the controller's speeds pick the pose and the rate/warp above cover the ground.
        // player.strideFeel{natural = true}, KHY_STRIDE_NATURAL=1.
        bool naturalPace = false;
        bool stepPlan = true; // task 122g: each step planned onto one stair tread as the foot lifts (KHY_STEP_PLAN)
        bool riserEase = true;   // task 122h: a floor coming up a riser at once is climbed eased (KHY_RISER_EASE)
        bool groundSettle = true; // task 122h: a held foot settles onto the ground under it (KHY_GROUND_SETTLE)
        bool stairGait = true;    // task 122i: on stairs the legs step tread by tread, the hips over them (KHY_STAIR_GAIT)
        bool stairBody = true;    // task 122i: up stairs the body rises after the foot lands, not with the capsule (KHY_STAIR_BODY)
        // G540 (Kees 10 Dec: "a lot of stuttering when the character walks over debris ... smooth that out, just like I asked
        // for the stairs"): on rough ground off the stairs the capsule catches on each loose piece (its speed drops to a third
        // for a frame) and then shoots on to make up for it; the body is drawn gliding at the capsule's smoothed speed
        // instead (a critically damped spring, half-life rubbleGlideHalfLife), never more than rubbleGlideMax off the capsule,
        // and back on it once the ground is even again (KHY_RUBBLE_GLIDE). HARD's WIP, taken over by CB. Off by default (the
        // engine's motion tests keep their numbers); a game turns it on (PlayerModule::rubbleGlide).
        bool rubbleGlide = false;
        float rubbleGlideHalfLife = 0.08f; // s
        float rubbleGlideMax = 0.15f;      // m
        float feetFlushWithin = 0.03f; // m
    };
    void setWeight(const Weight& w);
    // G540: only Weight::rubbleGlide (setWeight would put the IK settings a game loaded back to the Weight's own).
    void setRubbleGlide(bool on) { m_weight.rubbleGlide = on; }
    // The body's IK settings to change (G879: Lua player.gestures writes the gestures' numbers here, the body hands them
    // to its gestures every frame).
    khy::CharacterIk::Settings& ikSettings() { return m_ik.settings(); }
    // Only Weight::stairGait and the IK's stair gait (CB: stairs as a slope), leaving the rest of the IK settings as loaded.
    void setStairGait(bool on) {
        m_weight.stairGait = on;
        m_ik.settings().stairs.on = on;
    }
    // G540: how far the drawn body is off the capsule now (m, x and z; Weight::rubbleGlide).
    glm::vec2 rubbleGlideOffset() const { return m_glideOff; }
    // Task 122i: the stair gait has the legs (stairs here): PlayerModule walks at a stair's pace.
    bool onStairs() const { return m_weight.stairGait && (m_ik.stairGait().active() || (m_ik.stairGait().jogging() && m_ik.stairGait().goingDown())); }
    bool stairsDown() const { return m_ik.stairGait().goingDown(); }
    // The quickest body speed the stair gait's legs can follow on this flight (m/s), 0 off the stairs: a safety net for the controller,
    // not a pace (the walk and the jog go at their own speed up to it, skipping treads).
    float stairSpeedLimit() const { return m_weight.stairGait ? m_ik.stairSpeedLimit() : 0.0f; }
    // Where the player means to go this frame (world velocity: the stick's direction times the pace asked for), before
    // update(): the stair gait plans its steps for it, so the legs lead and the body follows (Kees 2026-11-29).
    void setIntent(const glm::vec3& velocity) { m_ik.setIntent(velocity); }
    // Footwork that faces one way and steps another (a boxer circling, a tennis player shuffling along the baseline,
    // a hero backing off from a goblin): the walk and jog clips for forward, back, left and right blended by the way the
    // body moves against its facing (AnimPlayer::mixer2D). Off by default: the body faces where it goes. False when the
    // rig has no side and back walks (UAL1's Walk_L_Loop, Walk_R_Loop, Walk_Bwd_Loop).
    bool setStrafe(bool on);
    bool strafing() const { return m_strafeOn && m_strafeMove; }
    // A stance on top of the clips (a boxer's guard, a tennis player's ready position): the hips `hipDrop` m lower with
    // the feet where they stand (the knees bend), the chest turned `blade` degrees about up (+: the left shoulder
    // forward), the spine leaning in `lean` degrees and the chin down `chin` degrees, all times `weight` (0..1; the
    // caller eases it: off during a strike, a flinch or a dodge). Applied before the IK, so the hands and feet still go
    // where they are put.
    struct Stance {
        float hipDrop = 0.0f, blade = 0.0f, lean = 0.0f, chin = 0.0f, weight = 0.0f;
    };
    void setStance(const Stance& s) { m_stanceSet = s; }
    // The body's IK (its BodyShape: hitboxes fitted to the mesh).
    const khy::CharacterIk& ik() const { return m_ik; }
    const Weight& weight() const { return m_weight; }
    // m/s the walk (1), jog (2) and sprint (3) clips' own strides cover (khy::clipStrideSpeed; 0: not measured), and the
    // controller speed each is blended in at.
    float strideSpeed(int k) const { return k >= 0 && k < 4 ? m_stride[k] : 0.0f; }
    float strideBlendAt(int k) const { return k >= 0 && k < 4 ? m_strideAt[k] : 0.0f; }
    // Numbers for the weight work (KHY_ANIM_STATS=1 logs them every 10 s
    // and at the end): foot slide per plant, pose pops per minute, and the
    // time the pose layers take. KHY_POSE_POPS=1 also logs each pop.
    struct Stats {
        khy::CharacterIk::SlideStats slide;
        double popsPerMinute = 0.0;
        uint64_t pops = 0, popsAdded = 0; // popsAdded: not in the clip (IK, layers, blending)
        double seconds = 0.0;
        double poseMs = 0.0; // mean, per frame: the animation player, IK and weight layers
        // Hanging from a ledge: how far a hand or forearm went into the
        // ledge's block (its skin, not just the bone), the worst frame.
        uint64_t hangFrames = 0, handInsideFrames = 0;
        double handInsideWorstCm = 0.0;
        std::string handInsideWorstPart; // the bone that went deepest
        // Task 122b. Twitching: what the layers add to the clip, per joint
        // (khy::TwitchMeter), the worst speed and acceleration and the frames
        // past its limits; the joint and what was playing at the worst.
        float twitchSpeed = 0.0f, twitchAccel = 0.0f; // m/s, m/s^2
        uint64_t twitchFrames = 0, twitchOver = 0;
        std::string twitchJoint, twitchWhen;
        // Stance slide (khy::StanceSlideMeter): the standing foot's travel per single-support phase.
        khy::StanceSlideMeter::Result stance;
        // The rate limits: frames they held a bone back, the most a bone lagged.
        uint64_t limitedFrames = 0;
        float limitWorstLagDeg = 0.0f;
        // The hand in what it picks up (its body, not the handle): worst depth, mm.
        float pickInsideWorstMm = 0.0f;
        uint64_t pickFrames = 0;
        float grabGapCm = -1.0f; // how far the hand was from the grip when it took the thing
        // Task 122c, hanging: the trunk or a thigh in the wall under the edge
        // and a shoulder further from its grip than the arm reaches, worst
        // (cm), as drawn and as the clip alone would have it.
        float hangInsideCm = 0.0f, hangOverReachCm = 0.0f;
        float hangInsideClipCm = 0.0f, hangOverReachClipCm = 0.0f;
        int hangCatchFrames = 0; // task 122e: frames from a hang's start until both hands are on the edge, the longest
        // Task 122c, walking (khy::GaitMeter): the pelvis lower than the
        // idle's, the standing knee at mid-stance, the standing soles' gap.
        khy::GaitMeter::Result gait;
        // Task 122c: the carried thing in the body (its capsule against the trunk, legs, head and other arm).
        float carryInsideMm = 0.0f;
        uint64_t carryFrames = 0, carryInsideFrames = 0;
    };
    Stats stats() const;
    // Reach, pick up, squeeze, balance, slope lean, wall touch, look
    // (task 122, PlayerGestures.h). Valid after load().
    Gestures& gestures() { return m_gestures; }
    // Task 175: a swing on the arms' layer (spine up; the legs keep walking): the clip whose name
    // holds `clip`, at `rate`, mirrored (the other side, or a left hand). False without that clip.
    // It hands the arms back by itself when it has played; endStrike() stops it early (a feint, a hit).
    // `mask`: the bones the clip moves, with everything under them (an arm-only slap: {"clavicle_r"}, the head stays
    // where the walk has it). Empty: the whole upper body. False when the body has none of them.
    bool strike(const std::string& clip, float rate = 1.0f, bool mirror = false, float fade = 0.06f, float hitAt = 0.0f,
                const std::vector<std::string>& mask = {});
    void endStrike(float fade = 0.1f);
    // A hard hit bounces the swing back (Kees 2026-12-01: "hitting things that are hard actually give feedback ... a mini
    // bounce"): the two-handed swing, or the one-handed strike, goes back `amount` (0..1) of its wind-up's arc over
    // `seconds`, easing out, then back to the carry or the walk. Call it at the hit; 0 = the head just stops (cardboard).
    void rebound(float amount, float seconds = 0.12f);
    // A charged strike's wind-up (khy/ChargedStrike.h, Kees 2026-11-28): the strike clip held at windBack (0..1) of
    // the way to its wind-up's end (where the hand is furthest back, khy::boneWindUpAt), the chest turned twistDeg x windBack away
    // with the hand going back. Call it every frame the button is held; strike() with the same clip plays on from
    // there (the release). False without that clip.
    bool windup(const std::string& clip, float windBack, float twistDeg = 0.0f, bool mirror = false,
                const std::vector<std::string>& mask = {});
    bool windingUp() const { return m_windClip >= 0; }
    bool striking() const { return m_strike != nullptr; }
    // The human speed limits on the layers (task 122b): unlimited(seconds) for a superpower move.
    khy::PoseRateLimiter& limits() { return m_limiter; }

    // Tools a game puts in the hands itself (the destruction demo's guns, breaker and sledge):
    // nothing below changes the body until a game calls it.
    // What the arms do on top of the walk (the swing's layer, from the spine up): nothing, a gun held
    // low (Pistol_Idle_Loop), a gun up to the eye (Pistol_Aim_* blended by `pitchDegrees`, up), or
    // both hands out on a tool (placed with hand()). A strike() has the arms first.
    enum class Upper : uint8_t { None, GunLow, GunAim, Tool };
    void setUpper(Upper upper, float pitchDegrees = 0.0f);
    // Plays once on the arms, then back to setUpper's: a shot's kick, a throw (UAL2's OverhandThrow,
    // else a cast), a press (Interact).
    enum class Once : uint8_t { Shoot, Throw, Place, Reload };
    void playOnce(Once what);
    // G185 (Goblin Horde's heroes onto this body): a game's own move on the WHOLE body, over the walk and the arms'
    // layer: a sword combo, a block, a roll, a hit, a knockdown, a death. `names`: the clips to try, first found wins
    // (AnimPlayer::findClip). `seconds` > 0: played at the speed that makes it last that long (0: its own length).
    // `loop`: on until stopAction. A one-off fades back to the walk over `fadeOut` s at its end, unless `hold` (a death,
    // a held block): then its last frame stays until stopAction. Feet IK and the body's layers after the clip still run.
    // False (nothing changes) when the body isn't loaded or no clip of those names is in its set.
    bool playAction(const std::vector<std::string>& names, float fade = 0.1f, float seconds = 0.0f, bool loop = false,
                    bool hold = false, float fadeOut = 0.2f);
    void stopAction(float fade = 0.2f);
    bool actionPlaying() const;         // an action is on (a held or looping one until stopAction)
    float actionTime() const;           // 0..1 through the action playing now, -1 for none
    const std::string& actionName() const { return m_actionName; } // the clip playing as the action ("" for none)
    // Called each frame between the clip and the IK with the posed bones (model space) and the model's
    // transform: where to put held things and the hands on them (hand()).
    std::function<void(const std::vector<glm::mat4>& bones, const glm::mat4& toWorld)> beforeIk;
    // Called each frame after the body's layers and IK, before the pose is drawn: where to close the
    // fingers round what the hands hold (khy::wrapFingers).
    std::function<void(const khy::ModelData& rig, khy::Pose& pose, const glm::mat4& toWorld)> afterIk;
    // A hand on a world point this frame (its palm), the elbow toward `elbow`, turned to `rotation`
    // (world). A frame with a hand placed so is not slowed by the pose's speed limits.
    void hand(int side, const glm::vec3& point, const std::optional<glm::vec3>& elbow = std::nullopt,
              const std::optional<glm::quat>& rotation = std::nullopt);
    // The upper body bent forward from the waist, `degrees` spread over the spine (leaning over a tool
    // whose handles are lower or further than the arms reach standing up), round `rightWorld`, the
    // body's right. Set it each frame (0 = upright); the caller moves it at human speed.
    void bend(float degrees, const glm::vec3& rightWorld) {
        m_bend = degrees;
        m_bendRight = rightWorld;
    }
    float bendNow() const { return m_bendDrawn; } // degrees drawn last frame
    // G335: the whole body leaned forward from the ankles, `degrees` round `rightWorld` (khy::leanFromFeet), for
    // grips above and ahead of the shoulders (a barrow tipped over a skip's rim), where a bow would only lower them.
    // Set it each frame (0 = upright); the caller moves it at human speed. Applied after bend, before the feet's IK.
    void lean(float degrees, const glm::vec3& rightWorld) {
        m_reachLean = degrees;
        m_reachLeanRight = rightWorld;
    }
    float leanNow() const { return m_reachLeanDrawn; } // degrees drawn last frame
    // The middle of the two ankles (foot_l/foot_r), world, as drawn last frame: what lean turns about.
    glm::vec3 ankles() const;
    // The pelvis's point the spine bends round, and a shoulder (0 left, 1 right), world, as drawn last
    // frame; the arm's length (shoulder to wrist, m).
    glm::vec3 bendPivot() const;
    glm::vec3 shoulder(int side) const;
    float armLength(int side) const;
    // The upper body leans into speeding up and turning (on by default); off while the hands hold
    // something placed from the clip, so the lean can't pull them off it.
    void setLean(bool on);
    // The bones as drawn (model space) and the model's transform, once any of the above is in use.
    const std::vector<glm::mat4>& bones() const { return m_bones; }
    const glm::mat4& toWorld() const { return m_toWorld; }
    // The mannequin's model (bones and meshes), null before load().
    const khy::ModelData* skinned() const;

    const Gestures& gestures() const { return m_gestures; }
    // Task 122d: how low the body goes this frame, from the space it is in
    // (PlayerModule decides, from the ceiling): crouch 0..1 plays the crouch
    // walk, crawl 0..1 puts it on its hands and knees (PlayerCrawl.h).
    void setPosture(float crouch, float crawl) {
        m_wantCrouch = crouch;
        m_wantCrawl = crawl;
    }
    // G120: how high over the floor the head bone may be, metres (3 or more: no roof): the duck.
    void setHeadRoom(float metres) { m_headRoom = metres; }
    Crawl& crawl() { return m_crawl; }
    const khy::Gaze& gaze() const { return m_gaze; }
    const Crawl& crawl() const { return m_crawl; }
    // The drawn mannequin (0 before load()), for a skin that copies its pose.
    khy::ModelModule::InstanceId instance() const { return m_instance; }
    const khy::ModelData& rig() const { return m_rig; }
    int gripRolls() const { return m_gripRolls; }
    void setGripRolls(int n) { m_gripRolls = std::clamp(n, 1, 360); }
    // Task 121c: how the fingers sit on a held edge while hanging (the
    // drawn pose; KHY_ANIM_STATS=1 logs it): hand frames, frames with a
    // finger more than 5 mm off the top, frames with one more than 3 mm in
    // the block, the fingers' mean and worst gap and the deepest point.
    struct FingerStats {
        uint64_t frames = 0, offFrames = 0, insideFrames = 0;
        float gapMeanMm = 0.0f, worstGapMm = 0.0f, worstInsideMm = 0.0f;
    };
    FingerStats fingerStats() const;

private:
    void arms(); // setUpper's and playOnce's clips on the arms' layer
    void action(); // playAction's end: a one-off that has played out fades back to the walk
    void bendSpine(khy::Pose& pose, const glm::mat4& toWorld);
    // G409: a leg in the air turned back at the hip until its knee is out of the piece carried in front (CarryKnees.h).
    void carryKneesClear(khy::Pose& pose, const glm::vec3& facing, const glm::mat4& toWorld, bool ground, float dt);
    void glideOverRubble(const glm::vec3& capsuleMoved, bool grounded, float dt); // G540, Weight::rubbleGlide
    void poseHeld(const khy::Locomotion& loco, khy::Pose& pose);
    void placeHeld(const khy::Pose& pose);
    void loadHangClips(const std::string& exeDir);
    void alignHangClips();
    void bakeMantles();
    void animate(const khy::Locomotion& loco, khy::RigidWorld& world, float dt);
    bool wallUnderEdge(const khy::Locomotion& loco, khy::RigidWorld& world) const;
    void pose(const khy::Locomotion& loco, khy::RigidWorld& world, khy::RigidWorld::CharacterId id, float dt);
    void updateOnHolds(const glm::vec3& feet, float dt); // climbHolds(): the frame on the rock
    void poseOnHolds(khy::Pose& pose, float dt);          // the arms and legs onto the holds (or letting go)
    // Hands and feet kept out of what the character climbs, hangs from or
    // vaults (sets CharacterIk contacts for this frame; `pose` is the clip's).
    void contactIk(const khy::Locomotion& loco, khy::RigidWorld& world, const khy::Pose& pose);
    void gripEdge(int l, const glm::vec3& p, const std::vector<glm::mat4>& model, const glm::mat4& toWorld, const glm::vec3& out, bool haveFace,
                  bool hanging, const khy::WarpTrack* track, float clipTime, const khy::Locomotion& loco, bool behind, bool onTop, float sink,
                  const khy::RigidWorld::RayHit& face, const std::optional<glm::vec3>& elbow);
    std::optional<glm::quat> handTurn(int l, const std::vector<glm::mat4>& model, const glm::mat4& toWorld, const glm::vec3& fingers,
                                      const glm::vec3& palmToward) const;
    // Task 121c (PlayerFingers.cpp): the edge a hand holds (gripEdge), the
    // fingers put on it after the arm IK, and the stats.
    struct Fingers;
    std::unique_ptr<Fingers> m_fingers;
    void noteEdge(int l, const glm::vec3& corner, const glm::vec3& out, float hold);
    void placeFingers(khy::Pose& pose, bool contact, float dt);
    void measureFingers(const khy::Pose& drawn);
    // Task 122e: the crawl's hands and knees (planted slide, limb speed), for the stats.
    void measureCrawl(const glm::mat4& toWorld);
    // Task 122e: the carried thing's depth in the body as `pose` draws it (m), and the carry guard.
    float toolInBody(const khy::Pose& pose, const glm::mat4& bodyToWorld, const glm::mat4& toolWorld) const;
    float heldInBody(const khy::Pose& pose) const;
    khy::Pose m_preLimit;
    std::vector<int> m_rightArm;
    std::vector<int> m_leftArm; // the same for the left arm (a left-handed hold)
    uint64_t m_carryGuardFrames = 0;
    int m_crawlBone[4] = { -2, -2, -2, -2 };
    glm::vec3 m_crawlLast[4]{}, m_crawlVel[4]{};
    bool m_crawlDown[4] = { false, false, false, false };
    float m_crawlPhase[4] = { 0.0f, 0.0f, 0.0f, 0.0f };
    bool m_crawlHave = false, m_crawlVelHave = false;
    uint64_t m_crawlFrames = 0, m_crawlPhases = 0, m_crawlFramesOver = 0;
    double m_crawlSlideSum = 0.0;
    float m_crawlSlideWorst = 0.0f, m_crawlSpeedWorst = 0.0f, m_crawlAccelWorst = 0.0f;
    void logFingerStats(const char* when) const;
    // Task 121c: as a clip takes the hands (a hang starts), a hand that a
    // layer still holds (a wall touch fading out, in the world) follows the
    // clip's hand from where it was drawn, the gap closing over
    // kHandoffSeconds in the body's own space, so the body squaring up to
    // the wall carries it along (the right arm chased a world target behind the turned body:
    // 7 pops of 28-78 degrees). `lastLocals`: last frame's drawn bones.
    void handoffBegin(bool clipOwns, const std::vector<glm::mat4>& lastLocals);
    // What is left of the handoff this frame (world, from the clip's wrist to where the hand goes).
    glm::vec3 handoffOffset(int l, const std::vector<glm::mat4>& model, const glm::mat4& toWorld);
    static constexpr float kHandoffSeconds = 0.25f;
    static void handsOf(Fingers& f, const khy::ModelData& rig);
    // From the wrist to the middle knuckle for a hand turned `handWorld`
    // (world), and where that knuckle sits on a held lip; nullopt when the
    // fingers' placing is off (KHY_EDGE_FINGERS=0) or there are no fingers.
    std::optional<glm::vec3> knuckleOffset(int l, const glm::quat& handWorld);
    glm::vec3 knuckleOnLip(int l, const glm::vec3& corner, const glm::vec3& in);
    khy::AnimState* clip(const char* name, bool loop);
    // Which foot is further forward (0 left, 1 right) in `pose`, -1 without feet.
    int leadFoot(const khy::Pose& pose) const;

    khy::ModelModule* m_models = nullptr;
    khy::ModelModule::ModelId m_model = 0;
    khy::ModelModule::ModelId m_drawnModel = 0; // setModel(): drawn instead of m_model (0 none)
    khy::ModelModule::ModelId m_femaleModel = 0; // setBody("female"): UAL's Mannequin_F, loaded on first use
    // whether `m` has the mannequin's bones, the same names in the same order (the pose is written bone by bone)
    bool sameBones(const khy::ModelData& m) const;
    // G698 (CB Human bodies on f6489df32 drew as a thin spike): a body with the mannequin's bone names but its own rest (the
    // Blender-written CB_Human_*.fbx: other bone axes and units) takes the pose through this map, bone by bone: the same turn
    // in the world as the mannequin's bone, its own rest lengths. Empty when the drawn body's rest is the mannequin's.
    struct BodyMapBone {
        glm::quat parentInv{ 1.0f, 0.0f, 0.0f, 0.0f }; // the parent's rest difference, undone
        glm::quat self{ 1.0f, 0.0f, 0.0f, 0.0f };      // this bone's: inverse(mannequin rest global) * body rest global
        glm::vec3 restM{ 0.0f }, restH{ 0.0f };         // rest offsets from the parent (mannequin, body)
        float k = 1.0f;                                 // the body's offset length over the mannequin's
        glm::vec3 sRatio{ 1.0f };                       // rest scale, body over mannequin
    };
    std::vector<BodyMapBone> m_bodyMap;
    void mapBodyBones(khy::ModelModule::ModelId model); // setModel(): fills m_bodyMap for the drawn model (0: clears)
    khy::Pose bodyPose(const khy::Pose& pose) const;     // the mannequin's pose for the drawn body
    void writeLocals(const khy::Pose& pose, std::vector<glm::mat4>& locals) const; // through m_bodyMap when it has one
    // climbHolds(): the input this frame, the way it faces, the limbs and the pose's state.
    std::optional<khy::HoldClimbInput> m_holdIn;
    khy::HoldClimbInput m_holdLast;
    float m_holdYaw = 0.0f;
    khy::HoldClimbRig m_holdRig;
    khy::HoldClimbState m_holdState;
    khy::AnimState* m_holdHang = nullptr; // the hang (Hang_Idle, else the idle's upright torso)
    khy::AnimState* m_holdTop = nullptr;  // over the top: a crouch while the legs come up
    khy::ModelModule::InstanceId m_instance = 0;
    float m_airArmsVel = 0.0f; // (its spring's speed)
    float m_airArms = 0.0f; // G108: how far the arms are turned down in the air (0..1, eased)
    float m_sinceJump = 10.0f, m_sinceLand = 10.0f, m_jumpArmSwing = 0.0f, m_jumpTrunk = 0.0f, m_jumpArmVel = 0.0f, m_jumpTrunkVel = 0.0f; // task 241: the jump's body (pose())
    bool m_fromJump = false;
    khy::ModelData m_rig; // UAL1's bones with every clip we use (UAL2's appended by bone name)
    std::unique_ptr<khy::AnimationSet> m_set;
    std::unique_ptr<khy::AnimPlayer> m_player;
    std::unique_ptr<khy::net::AnimSync> m_animSync; // row 82: made on first use, from syncNames()
    khy::net::AnimSyncState m_remoteAnim;           // showRemoteAnim(): the sender's base layer
    double m_remoteAnimClock = 0.0;
    bool m_remoteAnimOn = false;
    khy::net::AnimSync& animSync();
    void syncRemoteAnim(float dt); // update(): the base layer at the sender's place, where it plays the same state
    std::shared_ptr<const khy::MantleSet> m_mantles;
    khy::CharacterIk m_ik;
    std::vector<SoleView> m_soleView;
    Gestures m_gestures; // task 122
    Crawl m_crawl;       // task 122d
    khy::Gaze m_gaze;    // task 122d: the view turns to what an action is for
    bool m_gazeOn = true;
    khy::AnimState* m_crouchMove = nullptr; // Crouch_Idle_Loop .. Crouch_Fwd_Loop (task 122d)
    float m_crouchStride = 0.0f, m_crouchAt = 1.4f; // the crouch walk's own stride speed, and the controller's
    float m_wantCrouch = 0.0f, m_wantCrawl = 0.0f, m_headRoom = 3.0f;
    bool m_swingStance = false; // setSwingStance
    float m_modelYaw = 0.0f; // turns the model to face -Z, like Locomotion's yaw 0
    // States (null = the clip isn't there).
    khy::AnimState *m_move = nullptr, *m_jump = nullptr, *m_fall = nullptr, *m_land = nullptr;
    // CB 1.33: the slide (Locomotion::sliding): leaning back on the left hip, the right leg
    // out straight in front, the left folded under, the left hand trailing near the ground and
    // the right arm forward. Procedural, on the crouch idle; m_slideW eases it in and out.
    float m_slideW = 0.0f;
    inline static bool s_clipsOnly = false; // setClipsOnly
    khy::AnimState* m_slideClip = nullptr;  // the slide's loop from the set (UAL2 Slide_Loop), if it has one
    khy::AnimState* m_slideStart = nullptr; // UAL2 Slide_Start: down into the slide, then the loop (Kees 9 Dec)
    khy::AnimState* m_slideExit = nullptr;  // UAL2 Slide_Exit: back up once the slide ends
    bool m_wasSliding = false;
    khy::AnimState* m_jumpCharge = nullptr; // Idle_Loop .. Crouch_Idle_Loop by the jump's charge (clips only; Kees 2026-12-09)
    void slidePose(khy::Pose& pose, bool sliding, const glm::vec3& facing, float dt);
    // Turns `bone` so the line to `child` points along `dir` (model space), by `w` of the way.
    void aimBone(khy::Pose& pose, int bone, int child, const glm::vec3& dir, float w) const;
    khy::AnimState *m_vaultStandIn = nullptr, *m_climbStandIn = nullptr, *m_vault = nullptr;
    khy::AnimState* m_vaultMirror = nullptr; // the vault on the other lead foot
    khy::AnimState* m_strike = nullptr;      // task 175: the swing playing on the arms' layer
    // Tools in the hands (setUpper, playOnce, hand, bend).
    khy::AnimState *m_gunLow = nullptr, *m_gunAim = nullptr, *m_shoot = nullptr, *m_throw = nullptr, *m_place = nullptr, *m_reload = nullptr;
    khy::AnimState* m_once = nullptr; // playing once on the arms
    // playAction (G185): the whole-body move on its own layer (kActionLayer, PlayerBody.cpp) and how it ends.
    khy::AnimState* m_action = nullptr;
    std::string m_actionName;
    bool m_actionHold = false;
    float m_actionFadeOut = 0.2f;
    Upper m_upper = Upper::None;
    float m_pitch = 0.0f;       // the arms' last aim pitch (degrees)
    float m_armsTarget = -1.0f; // the weight arms() last faded towards (-1: not yet)
    bool m_armsUsed = false;    // a game has asked for the arms: arms() runs them
    bool m_handsPlaced = false; // hand() this frame
    khy::BoneMask m_upperMask;  // from the spine up
    std::vector<glm::mat4> m_bones;
    glm::mat4 m_toWorld{ 1.0f };
    int m_spine[3] = { -1, -1, -1 }, m_toolShoulder[2] = { -1, -1 }, m_toolElbow[2] = { -1, -1 }, m_toolWrist[2] = { -1, -1 };
    float m_bend = 0.0f, m_bendDrawn = 0.0f;
    glm::vec3 m_bendRight{ 1.0f, 0.0f, 0.0f };
    float m_reachLean = 0.0f, m_reachLeanDrawn = 0.0f; // lean (G335)
    glm::vec3 m_reachLeanRight{ 1.0f, 0.0f, 0.0f };
    std::optional<float> m_leanWas; // the IK's lean before setLean(false)
    // The motion verifier (KHY_VERIFY_MOTION=1, or verifyMotion(true)): every frame checked,
    // each problem logged with the body part, the report at the end (khy/MotionVerifier.h).
    std::unique_ptr<khy::MotionVerifier> m_verify;
    bool m_teleported = false;
    int m_resets = 0;
    glm::vec3 m_verifyLastPos{0.0f};
    bool m_verifyHavePos = false;
    double m_verifyLogClock = -1.0, m_verifyClock = 0.0;
    uint64_t m_verifyFrames = 0, m_verifyLines = 0; // frames checked, lines logged
    void verifyFrame(const khy::Locomotion& loco, khy::RigidWorld& world, const khy::Pose& pose, float dt);
    // Task 46b: the hands and feet a move means to have on something (the clip's contacts, a hang), each with where that thing is, found
    // again from the world by rays (not from what contactIk aimed at), for the verifier's reach check.
    void contactTargets(const khy::Locomotion& loco, khy::RigidWorld& world, const khy::Pose& pose, khy::MotionVerifier::Frame& f);
    int m_upperArm[2] = { -1, -1 };                  // upperarm_l/_r (the shoulder), looked up with m_limb
    float m_obstacleTop = 0.0f;                        // y of the top of what a vault goes over (contactIk, gripEdge)
    bool m_obstacleTopOk = false;
    float m_contactSince[4] = { 0, 0, 0, 0 };         // seconds a limb has been wanted on something (its contact window), 0: not wanted
    bool m_contactArrived[4] = { false, false, false, false }; // it has reached it once in this window: the approach is not a miss
    float m_restTilt = 0.0f;                 // setRestTilt
    bool m_heldArmSwing = false;             // setHeldArmSwing
    float m_heldScale = 1.0f;               // setHeldScale
    float m_heldKg = 1.5f;                   // bug 218-34: the held item's weight (setHeldWeight)
    bool m_windHold = false;                 // holdWindUp: the swing waits in its wind-up
    SwingClearance m_swingClear;
    float m_windBack = 0.0f;
    float m_windBaseDegrees = -1.0f;         // this swing's own wind-up before holdWindUp deepened it (-1: not deepened)
    float m_windBaseTwist = 0.0f;
    float m_strikeHitAt = 0.0f;              // the strike's hitAt (s) and clip rate, for holding it in its wind-up
    float m_strikeRate = 1.0f;
    // rebound(): the one-handed strike played back from clip time `from` to `to` over `seconds` (t counts up); the
    // two-handed swing's own recoil settings kept to put back when it ends.
    struct Rebound {
        bool strike = false;
        float from = 0.0f, to = 0.0f, seconds = 0.12f, t = 0.0f;
        bool swingSaved = false, solid = false;
        float recoil = 0.0f, through = 0.0f;
        // Called before the swing's hit (the game times its hit from the press; an aimed swing walks to its stance
        // first): kept up to pendingFor s and applied when the swing reaches its hit.
        float pendingAmount = -1.0f, pendingSeconds = 0.12f, pendingFor = 0.0f;
    } m_rebound;
    int m_windClip = -1;                     // the clip windup() holds (-1: none)
    float m_windHitS = 0.0f;                 // its wind-up's end (khy::boneWindUpAt), s
    float m_twistWant = 0.0f, m_twistNow = 0.0f; // the wind-up's chest turn, radians (+ about up)
    float m_armBackWant = 0.0f, m_armBackNow = 0.0f; // 0..1: the arm drawn back by hand (a clip with no wind-up)
    bool m_windLeft = false;                         // the wind-up is the left hand's
    float m_openWant = 0.0f, m_openNow = 0.0f;      // 0..1: that hand open (a slap), from the wind-up to the swing's end
    float m_reachOutT = -1.0f, m_reachOutHitS = 0.2f; // the swing out after a wind-up: s since the release (-1 none), s to the hit
    void twistPose(khy::Pose& pose, const glm::vec3& facing, float dt);
    int m_holdSide = 1;                      // task 175b: the hand hold() carries in (0 left, 1 right)
    khy::EquipSlot holdSlot() const { return m_holdSide == 0 ? khy::EquipSlot::LeftHand : khy::EquipSlot::RightHand; }
    std::shared_ptr<const khy::WarpTrack> m_vaultWarp;
    int m_limb[4] = { -2, -2, -2, -2 };      // hand_l, hand_r, foot_l, foot_r (-2: not looked up yet)
    int m_elbow[2] = { -1, -1 };             // lowerarm_l, lowerarm_r
    glm::vec3 m_prevHand[2]{};               // last frame's clip wrists (world), for gripEdge
    bool m_prevHandOk[2] = { false, false };
    float m_handSpeed[2] = { 0.0f, 0.0f };   // m/s along the edge
    float m_moveW[2] = { 0.0f, 0.0f };       // 0..1: the hand is moving on to the next hold (gripEdge)
    // A holding hand's target, eased (gripEdge, task 121b).
    static constexpr float kGripFollow = 30.0f; // 1/s
    static constexpr float kGripCatch = 10.0f;  // 1/s, as a hold starts
    static constexpr float kKnuckleIn = 0.008f;   // m the knuckles sit in over a held lip (task 121c)
    static constexpr float kFingerClear = 0.07f;  // m a hand out over the face rises so its fingers clear the lip (task 121c)
    float m_gripAge[2] = { 0.0f, 0.0f };        // s since each hold started
    glm::vec3 m_gripPos[2]{};
    glm::quat m_gripRot[2]{ glm::quat(1, 0, 0, 0), glm::quat(1, 0, 0, 0) };
    bool m_gripHave[2] = { false, false }, m_gripRotHave[2] = { false, false };
    bool m_mantleLatch[2] = { false, false }; // a mantle's hand has touched the top: it stays on it until the arm is stretched (gripEdge)
    float m_dt = 0.0f;
    int m_finger[2][3] = { { -1, -1, -1 }, { -1, -1, -1 } }; // middle_01, index_01, pinky_01 per hand
    int m_fingerTip[2] = { -1, -1 };          // middle_03 per hand
    float m_ankleRest = 0.08f;               // the ankle above the sole, rest pose
    int m_vaultLead = -1;                     // the vault clip's lead foot (0 left, 1 right)
    khy::AnimState* m_vaultNow = nullptr;     // the one playing this vault
    khy::AnimState *m_wallRunL = nullptr, *m_wallRunR = nullptr;
    khy::AnimState* m_mantleState[khy::kMantleTypes] = {}; // by khy::MantleType
    bool m_realMantle[khy::kMantleTypes] = {};              // baked from a clip
    // Hanging (Mixamo), [0] braced, [1] free; null = not there.
    struct HangStates {
        khy::AnimState *idle = nullptr, *shimmyL = nullptr, *shimmyR = nullptr, *grab = nullptr, *drop = nullptr;
        khy::AnimState *hopL = nullptr, *hopR = nullptr, *hopUp = nullptr;
    } m_hang[2];
    bool m_hangClips = false;   // any loaded
    int m_hangKind = 0;         // the current hang: 0 braced, 1 free
    khy::Locomotion::State m_lastState{};
    bool m_dropping = false;    // let go of a ledge: the drop clip, then the fall
    bool m_hopping = false;     // a Leap from a hang (a hop clip), not from the ground
    float m_grabFrom[2] = {};   // seconds into each grab clip where the hands reach the edge
    // The held item and the hands that hold it (hold(), khy/Equipment.h), in PlayerBody.cpp.
    struct Held;
    std::unique_ptr<Held> m_held;
    bool m_holdFirstPerson = false;
    float m_holdWalk = 1.6f, m_holdRun = 4.0f; // m/s (the locomotion's, set by the game)
    float m_holdPace = 0.0f, m_holdPaceVel = 0.0f; // eased 0 standing .. 1 walking .. 2 running, and its rate (1/s)
    bool m_visible = true; // the body is drawn (not first person)
    Weight m_weight;
    bool m_statsOn = false, m_popLog = false;
    khy::PosePopDetector m_pops;
    khy::PoseRateLimiter m_limiter; // task 122b
    khy::TwitchMeter m_twitch;
    khy::StanceSlideMeter m_stance;
    Balance m_balance;
    float m_balanceStill = 0.0f; // s both feet down and the body still
    std::vector<glm::mat4> m_restModel; // the rest pose in model space (the pelvis's turn as drawn)
    // The body's centre of mass (world) from its segments as drawn (Winter's shares), `toWorld` the model's place.
    glm::vec3 bodyCentreOfMass(const std::vector<glm::mat4>& drawn, const glm::mat4& toWorld) const;
    // Measures m_balance from the pose as drawn (model space), the balls and which feet are down; returns the pelvis's forward.
    glm::vec3 measureBalance(const std::vector<glm::mat4>& drawn, const glm::mat4& toWorld, const glm::vec3 (&ball)[2], const bool (&down)[2],
                             const glm::vec3& facing, float speed, float dt, glm::vec3* com);
    khy::GaitMeter m_gait; // task 122c
    glm::vec3 m_push{0.0f};          // the drawn body off the capsule (stancePush), world, flat
    glm::vec3 m_pushLastFoot[2]{};   // last frame's clip balls (model)
    bool m_pushHave = false;
    std::optional<glm::mat4> m_pickBox;
    std::optional<glm::mat4> m_carryBox;   // carryBox(): the piece carried in both arms
    std::optional<glm::quat> m_carryHoldTurn; // carryHoldTurn(): its turn as it will be held, while it is picked up (G240 r8)
    glm::vec3 m_carryHalf{0.0f};
    float m_carryBow = 0.0f;       // degrees the back bows to a carried piece that is still low (the pick-up)
    float m_carryBowFrom = 0.75f;  // m: its middle under this over the feet starts the bow
    float m_carryBowMax = 45.0f;   // degrees with it on the ground
    float m_carryKg = 0.0f;
    glm::vec3 m_carryHandAt[2]{};
    std::optional<glm::mat4> m_carryBoxLocal; // G163: the box in the body's frame (carryBox)
    bool m_carryContact = false;              // carryContact(): set after the fingers each frame a carry is posed
    glm::mat4 m_carryPosedBox{ 1.0f };
    glm::vec3 m_carrySlotInBox[2]{};
    glm::vec3 m_carryPalm[2]{};
    glm::vec3 m_carryPalmOut[2]{};            // the way out of each palm (its skin's normal), world
public:
    // G163: CarryModule's measure of each palm against the piece's drawn faces (m, world): moves the next frame's palm
    // target onto the surface (the piece is a few hull pieces, not its box).
    // `faceOutInBox`: the face the palm is on, its way out, in the carried box's frame: the palm turns flat onto it.
    // The palm is kept carryClearOut() * m_clearOut off the face on purpose (G240), so that much of the miss is no miss.
    void carrySurfaceMiss(int side, const glm::vec3& miss, const glm::vec3& faceOutInBox) {
        m_surfaceFix[side] += (miss + carryClearOut(side) * m_clearOut[side]) * std::min(1.0f, 36.0f * m_dt);
        if (glm::dot(faceOutInBox, faceOutInBox) > 1e-6f) {
            m_faceOut[side] = m_faceOutSet[side] ? glm::normalize(glm::mix(m_faceOut[side], faceOutInBox, std::min(1.0f, 10.0f * m_dt))) : faceOutInBox;
            m_faceOutSet[side] = true;
        }
    }
    // G240: the way out of the carried piece at a hand (world): the drawn face it is on, else the box face it holds.
    glm::vec3 carryClearOut(int side) const;
    // G240: KHY_CARRY_CLEAR=0 (the hands' clearance off, as before G240).
    static bool carryClearOff();
    // G240: how far a hand's target is kept off the face it holds (m).
    float carryClear(int side) const { return m_clearOut[side == 0 ? 0 : 1]; }
    // The carried piece's chunks as convex hulls in its box's frame: what the fingers bend onto (carryFingers).
    void carryHulls(std::vector<khy::GripSurface::Hull> boxLocal) { m_carryHulls = std::move(boxLocal); }
    // G240 r3: where the carried piece is drawn (world; its box's frame, as carryHulls): the hands' surface, their "hand in
    // piece" measure and the clearance go by it. carryBox is where the piece should be, and after the pick-up the piece
    // eases onto it for a while (BUILD be78b53e6: 10-15 cm off, the palms on the drawn face read 50 mm "in" the wanted box).
    void carryDrawnBox(const glm::mat4& box) {
        if (m_models && m_instance != 0) m_carryDrawnLocal = glm::inverse(m_models->transform(m_instance)) * box;
    }
private:
    glm::vec3 m_surfaceFix[2]{};
    float m_clearOut[2]{};   // G240: carryClear()
    khy::Capsule m_palmDrawn[2]{};       // G240 r2: each palm as last drawn (world)
    glm::vec3 m_palmDrawnFor[2]{};       // and the hand target it was drawn for (world)
    bool m_palmDrawnSet[2]{ false, false };
    bool m_clearStarted[2]{ false, false }; // G240 r2: this carry's first frame is past (kCarryClearFirst given)
    float m_handDepth[2]{};  // G240: this frame's deepest palm or first finger bone in the piece (m), from carryFingers
    glm::vec3 m_faceOut[2]{};
    bool m_faceOutSet[2]{ false, false };
    std::vector<khy::GripSurface::Hull> m_carryHulls;
    std::optional<glm::mat4> m_carryDrawnLocal; // G240 r3: carryDrawnBox, in the body's frame (moved with it as carryBox is)
    glm::mat4 carrySurfaceBox() const;           // the drawn box (world) when known, else carryBox
    CarryClearance m_carryClear;
    // Kees 2026-11-29 ("the thumbs are still pointing up, they're not really aligning themselves"): a carrying hand's
    // thumb is brought in beside the index finger, this many degrees off the fingers, before it closes on the piece.
    float m_carryThumbAlong = 25.0f;
    glm::vec3 m_carrySlotEased[2]{};  // each hand's place on the carried piece, in its box, eased
    bool m_carrySlotSet[2] = { false, false };
    int m_carryUpK = -1;     // the carried box's axis taken as its height last frame (sticky, as across)
    int m_carryAcrossK = -1; // the carried box's axis taken as across the body last frame (kept until another is clearly more so)
    float m_carrySupination = 140.0f; // degrees a forearm may turn palm up under a carried piece (khy::ArmLimits::supination)
    float m_carryUnderInward = 1.0f; // under a piece: the fingers point in this much for each 1 forward (1 = 45 degrees in)
    float m_palmLift = 30.0f; // degrees a carrying wrist may bend back to take its open fingers out of the piece (wrist extension is about 70)
    khy::GripSurface carrySurface(bool world = false) const; // the carried piece's solids, model space (or world)
    bool m_carryUnder = false;                // held from under (the slots may slide along the piece)
    glm::vec3 m_palmFix[2]{};                 // G163: where the palm ended against its target, fed back into the next frame's
                                              // wrist target (the wrist's turn is kept within its range, so the palm lands off)
    float m_carryLogClock = 0.0f;
    void poseCarry(const khy::Locomotion& loco);
    void carryFingers(khy::Pose& pose);
    Holster m_holster;
    std::optional<glm::mat4> m_holsterHip; // holsterHip()
    glm::vec3 m_swingTip{0.0f}, m_swingVel{0.0f}; // the holstered tool's swing: its bottom, world
    bool m_swingOn = false;
    void holsterWorn(); // the hip's worn frame for the tool held now
    glm::vec3 m_pickHalf{0.0f};
    float m_pickWorst = 0.0f;
    uint64_t m_pickFrames = 0, m_limitedFrames = 0;
    float m_limitWorst = 0.0f;
    int m_ballBone[2] = { -1, -1 };
    float m_ballRestY[2] = { 0.03f, 0.03f };
    void stancePush(const khy::Locomotion& loco, float dt);
    // Task 122c (Kees: "the rested position of when the player is hanging is
    // completely clipping through the wall and the shoulders are
    // dislocated"): where the hanging body goes (world, off where the hang
    // clip puts it) so its trunk and thighs stay out of the wall under the
    // edge and each shoulder stays within reach of its grip (the elbows bend,
    // the arms are never pulled out of their sockets). `toWorld`: the body as
    // it would be drawn, `clip`: this frame's clip pose.
    // `wallPart`: the share of the shift that only takes the body out of the wall (task 122e).
    // `holdWithin` > 0: the reach is measured only for a hand whose wrist is that close to its grip
    // (one moving along the edge in a shimmy is in the air, not a stretched arm).
    glm::vec3 hangFit(const khy::Locomotion& loco, const glm::mat4& toWorld, const khy::Pose& clip, float* insideCm, float* overReachCm,
                      glm::vec3* wallPart = nullptr, float holdWithin = 0.0f) const;
    // Task 122e (the 122d PC run: the knees 7.2 cm into the wall as the hang
    // starts): after the IK, a hanging knee that goes into the wall under the
    // edge swings out round its hip-to-foot line (the foot stays where it is),
    // as far as it takes and no further; eased back as the room comes back.
    void kneesOffWall(const khy::Locomotion& loco, khy::Pose& pose, const glm::mat4& toWorld, float dt);
    khy::TwoBoneChain m_legChain[2];
    float m_kneeOut[2] = { 0.0f, 0.0f }; // 0..1, how far each knee is swung out (eased down)
    glm::vec3 m_hangWallClip{0.0f};     // task 122e: the clip's own out-of-the-wall shift this frame (not eased while hanging)
    glm::vec3 m_hangWallResidual{0.0f}; // task 122e: the out-of-the-wall part of the feedback, kept apart so the reach never crowds it out
    bool m_hangHolding = false;         // task 122e: both hands have reached the edge since the hang began (the reach is measured from then)
    int m_hangCatchFrames = 0, m_hangCatchWorst = 0; // frames from the hang's start until both hands hold (stats)
    glm::vec3 m_hangShift{0.0f};  // the shift drawn, eased
    glm::vec3 m_hangResidual{0.0f}; // task 122d: what the drawn hanging pose still lacked, fed back
    float m_hangInsideWorst = 0.0f, m_hangReachWorst = 0.0f; // cm, the drawn pose (stats)
    float m_hangInsideBefore = 0.0f, m_hangReachBefore = 0.0f; // cm, the clip's own (stats)
    float m_armLength[2] = { 0.0f, 0.0f }; // shoulder to wrist
    int m_handBone[2] = { -1, -1 };
    std::optional<khy::Capsule> m_heldCapsule; // the carried thing, hand space (task 122c)
    TwoHandSwing m_twoHand;                     // D-43: the two-handed carry and swing
    PoseCheck m_poseCheck;                      // D-51
    glm::vec3 m_shoulderWorld[2]{};             // D-51: the shoulders as drawn last frame (the reach guard)
    float m_armReach[2] = { 0.0f, 0.0f };       // and how far each arm reaches, m
    int m_armBones[2][2] = { { -2, -2 }, { -2, -2 } }; // upper arm, forearm per side (-2: not looked up yet)
    std::optional<khy::MotionVerifier::Limits> m_verifyLimits; // D-51: the verifier's own limits (a swing widens its twitch limits to its plan)
    std::vector<int> m_fingerBones[2]; // D-51: each hand's finger and thumb bones (openFingers)
    bool m_socketed[2] = { false, false };     // R11: each hand has arrived on its grip (the verifier's Socket check from then on)
    bool m_forearmMeasured = false, m_forearmHint = true; // TwoHandFrame::forearmInHand (KHY_OLD_ELBOW_HINT=1 turns it off, for comparing)
    glm::vec3 m_forearmDir[2]{};
    float m_forearmLen[2] = { 0.0f, 0.0f };
    float m_fitTurnDeg = 0.0f;                  // degrees the two-hand fit turned the tool off the top hand's plan this frame (KHY_GRIP_LOG)
    int m_gripRolls = 24;                       // tries round a two-handed handle for each palm's best roll (player.gripRolls)
    float m_gripSlideNow = 0.0f;                // R11: the lower hand's slide along the handle this frame (khy::itemFromHands)
    PoseCheck::Wanted m_wanted;                 // D-51: what poseTwoHands asked for this frame
    bool m_poseCheckFitted = false;
    void checkTwoHandPose(const khy::Pose& pose);
    void openFingers(khy::Pose& pose, int side);
    void poseTwoHands(const khy::Locomotion& loco, khy::Pose& pose, const glm::mat4& toWorld);
    void carryClearOfWalls(const khy::Locomotion& loco, khy::RigidWorld& world, const glm::vec3& feet, float dt);
    bool carryGuard = true; // B9: off while an aimed swing walks up (PlayerModule): the swing starts from the plain carry
    float carryClearance = 0.3f; // m past the head's middle along the handle that must be clear of walls (B9: the head is 0.2 m across, its faces 0.12 m off the axis)
    glm::vec3 m_carryAwayWant{0.0f}, m_carryAwayNow{0.0f}; // B9: the way out of the wall, body axes
    float m_steadyNow = 0.0f;  // 0..1, eased: how much of the walk/run clip's shoulder turn a two-handed hold takes out
    float steadyShare = 0.85f; // of that turn taken out while carrying two-handed (1 = the shoulders stay square)
    glm::mat4 m_heldAdjust{1.0f};               // task 196: setHeldAdjust
    glm::mat4 m_itemPin{1.0f};                  // pinItem: where the tool is held still (world)
    bool m_pinOn = false;
    float m_pinWeight = 0.0f, m_pinRate = 4.0f; // eased in and out
    glm::vec3 m_pinHandTarget{ 0.0f };         // the one hand's target on a pinned tool (KHY_PIN_LOG), its elbow hint and turn
    glm::vec3 m_pinHandElbow{ 0.0f };
    float m_pinReach = 0.5f, m_pinMaxBow = 40.0f; // pinItem: the reach the body bows forward past, at most this far (degrees)
    glm::quat m_pinFix{ 1.0f, 0.0f, 0.0f, 0.0f };   // one-handed: the tool turned about the pivot to where the wrist reaches
    glm::vec3 m_pinPivot{ 0.0f };
    // Letting go (pinItem(nullopt)): the pin kept in the body's frame from then on, so the hand eases back to the hold as
    // the body walks off (Kees 2026-11-29: the hammer flailing after the pull: it was eased toward a place left behind).
    bool m_pinLetGo = false;
    glm::mat4 m_pinLetGoLocal{ 1.0f };
    glm::mat4 pinNow(const glm::mat4& toWorld) {
        if (m_pinOn) {
            m_pinLetGo = false;
            return oneHandPin();
        }
        if (!m_pinLetGo) {
            m_pinLetGoLocal = glm::inverse(toWorld) * oneHandPin();
            m_pinLetGo = true;
        }
        return toWorld * m_pinLetGoLocal;
    }
    bool m_pinReverse = false;   // pinItem's reverse: the grip turned round the handle while pinned
    float m_pinHandErr = 1.0f;   // m the hand bone was off its grip last frame (the tool is drawn at the pin only when on it)
    // The item turned `t` x 180 degrees about its grip's handle axis (the reverse grip, pinItem).
    glm::mat4 reverseGrip(float t) const;
    // The one-handed pin as drawn: m_itemPin turned by m_pinFix about the pivot.
    glm::mat4 oneHandPin() const {
        glm::mat4 m = glm::mat4_cast(m_pinFix) * glm::mat4(glm::mat3(m_itemPin));
        m[3] = glm::vec4(m_pinPivot + m_pinFix * (glm::vec3(m_itemPin[3]) - m_pinPivot), 1.0f);
        return m;
    }
    float m_pinBow = 0.0f, m_pinExcess = 0.0f;      // the bow now; how far past the reach the grip was last frame (m)
    glm::quat m_pinHandTurn{ 1.0f, 0.0f, 0.0f, 0.0f };
    float m_carryInsideWorst = 0.0f;          // mm
    uint64_t m_carryFrames = 0, m_carryInsideFrames = 0;
    float m_carryKneeTurn[2] = { 0.0f, 0.0f }; // G409: degrees each thigh is turned back now
    uint64_t m_carryKneeFrames = 0;            // leg-frames turned
    float m_carryKneeMost = 0.0f;              // degrees, the most
    uint64_t m_carryBoxFrames = 0;             // G409 r2: frames carrying a piece on the ground (stats)
    uint64_t m_carryStandKneeFrames = 0;       // G409 r2: standing leg-frames with the knee in the piece (left alone)
    float m_carryStandKneeMost = 0.0f;         // degrees such a knee would need, the most
    float strideRate(float speed, float* warp = nullptr) const;
    // Weight::naturalPace: the mixer's parameter for `speed` (its blend's stride covers it) and the rate (1 inside the
    // clips' range); false when the measured strides do not rise walk < jog < sprint (then strideRate stands).
    bool naturalPace(float speed, float& param, float& rate) const;
    ExtraClips m_extraClips;
    Stance m_stanceSet;
    void stancePose(khy::Pose& pose);
    khy::AnimState* m_strafeMove = nullptr; // setStrafe: the 2D footwork mixer
    bool m_strafeOn = false;
    glm::vec2 m_strafeVel{ 0.0f };
    glm::vec3 m_capsuleVel{ 0.0f };          // m/s the capsule moved last frame, horizontal          // m/s against the facing (x right, y forward), eased
    float m_strafeStride[4] = { 0, 0, 0, 0 }; // m/s each walk's own stride covers: forward, back, left, right
    float m_strafeJogAt = 0.0f;            // the jog's points on the mixer (0: no side and back jogs)
    float m_strideWarp = 1.0f; // task 122c: the steps' length against the clip's (CharacterIk::Settings::strideScale)
    float m_stride[4] = { 0.0f, 0.0f, 0.0f, 0.0f };   // m/s each clip's stride covers (idle, walk, jog, sprint)
    float m_strideAt[4] = { 0.0f, 1.6f, 3.6f, 6.2f }; // the mixer's speeds for them
    bool m_strideOk = false;
    glm::vec3 m_pushMoved{0.0f};     // the capsule's move this frame
    double m_statsClockAll = 0.0;    // s since load (log context)
    khy::Pose m_drawn; // the last pose drawn (stats only)
    float m_animSpeed = 0.0f, m_animSpeedVel = 0.0f; // the walk's speed (Weight::fixes)
    double m_poseSeconds = 0.0, m_statsClock = 0.0;
    uint64_t m_poseFrames = 0;
    glm::vec3 m_lastFeet{0.0f};
    int m_carryHands = 2; // carryHands()
    // After a regrip the hands follow the grip's slots for this many frames before they keep them: the piece is still
    // turning into the new grip's place, and a slot kept on its first frame stayed where the old grip held it.
    static constexpr int kCarryRegripFrames = 45;
    int m_carryRegripFrames = 0;
    int m_carryUnderSide = 1; // carryUnderSide()
    // The hands a carry poses, [from, to): both, or the one that holds (the right; under the arm carryUnderSide's).
    int carryHandFrom() const { return !carryOneHand() ? 0 : (m_carryGrip == CarryGrip::Under && m_carryUnderSide == 0 ? 0 : 1); }
    int carryHandTo() const { return !carryOneHand() ? 2 : carryHandFrom() + 1; }
    CarryGrip m_carryGrip = CarryGrip::Front; // carryGrip()
    bool carryOneHand() const { return m_carryHands == 1 || m_carryGrip == CarryGrip::Under; }
    // The body's own measures, from its standing pose (carryPlace, chooseCarryGrip), in metres in the world.
    struct BodyMeasures {
        float shoulderY = 1.42f, shoulderHalf = 0.18f, chestHalf = 0.15f, upperArm = 0.28f, forearm = 0.27f, headTop = 1.80f, hipY = 0.95f;
    };
    BodyMeasures bodyMeasures() const;
    // Where poseCarry puts the hand of `side` for `grip` on the piece `box` (world, half `half`): the palm point, the face
    // it holds (out of the piece) and the elbow's pole; false when that hand holds nothing in this grip.
    bool gripHand(CarryGrip grip, int side, const glm::mat4& box, const glm::vec3& half, const glm::vec3& feet, const glm::vec3& fwd,
                  glm::vec3& hand, glm::vec3& face, glm::vec3& pole) const;
    glm::vec3 m_carryFace[2]{}; // poseCarry: the face each hand holds, out of the piece (world)
    glm::quat m_liftPrev[2]{}; // carryFingers: last frame's wrist lift off the piece (local), rate-limited
    bool m_liftSet[2]{ false, false };
    std::vector<glm::quat> m_fingerPrev[2]; // carryFingers: last frame's wrist and finger turns, eased toward each frame's wrap
    float m_carryStill = 0.0f; // 0..1: how far the arms (shoulder to fingertips) keep the standing pose while carrying
    glm::quat m_standChest{0.0f, 0.0f, 0.0f, 0.0f}; // the chest's turn in the stand pose (model space); w 0: not yet
    std::vector<int> m_armChain[2]; // clavicle and every bone under it, left and right
    khy::Pose m_standPose; // the idle's first frame: what a carried piece's arms keep
    float m_idlePelvisY = 0.0f; // the idle clip's pelvis height (model space): the gait meter's reference
    float m_restPelvisY = 0.0f; // the rest pose's (straight legs): the most standTall raises it to
    float m_drawnY = 0.0f; // the body's height as drawn: follows the capsule over steps (update)
    float m_drawnYVel = 0.0f; // m/s of m_drawnY (Weight::stairBody's spring)
    // G540, Weight::rubbleGlide: the drawn body's place off the capsule (x, z), its smoothed speed, and the time since the
    // ground was last rough (a capsule step up or down, a hop off a piece).
    glm::vec2 m_glideOff{ 0.0f };
    glm::vec2 m_glideVel{ 0.0f };
    float m_sinceRough = 10.0f;
    bool m_stairWalkPrev = false; // task 122i: the stair gait walked last frame
    float m_stairAirTime = 0.0f;  // s off the ground (a step off a riser's edge running down)
    bool m_haveDrawnY = false;
    bool m_haveFeet = false;
    void logStats(const char* when) const;
    // How far the hands and forearms are inside the block hung from (m, 0 = clear), for Stats.
    float handsInsideLedge(const khy::Locomotion& loco, const khy::Pose& pose, std::string* part) const;
    struct ArmPoint { int bone = -1, toward = -1; float along = 0.0f, radius = 0.0f; }; // a point between two bones, and the skin's radius there
    std::vector<ArmPoint> m_armPoints;
    uint64_t m_hangFrames = 0, m_insideFrames = 0;
    double m_insideWorst = 0.0;
    std::string m_insidePart;
    khy::watch::Scope m_watch; // last: it lets go of m_player before m_player goes
};

} // namespace starter
