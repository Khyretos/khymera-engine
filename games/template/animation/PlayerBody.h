#pragma once

#include <algorithm>

#include "khy/AnimPlayer.h"
#include "khy/CharacterIk.h"
#include "khy/Equipment.h"
#include "khy/LiveWatch.h"
#include "khy/Locomotion.h"
#include "khy/Mantle.h"
#include "khy/MotionLimits.h"
#include "khy/MotionVerifier.h"
#include "khy/PosePops.h"
#include "khy/ProceduralAnim.h"
#include "khy/RigidWorld.h"
#include "khy/modules/ModelModule.h"

#include "PlayerCrawl.h"
#include "PlayerGestures.h"

#include <cstdint>
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <vector>

namespace starter {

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
    // Loads the mannequin. False: it isn't there (draw something else).
    bool load(khy::ModelModule& models);
    bool loaded() const { return m_instance != 0; }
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
    void hold(khy::ModelModule::ModelId model, const glm::mat4& grip, float radius, float raiseSeconds = 0.45f,
              const std::optional<glm::vec3>& from = std::nullopt, bool low = false, const std::optional<glm::mat4>& fromFrame = std::nullopt);
    // Task 175b: the hand hold() carries in, 0 left or 1 right (default). A left-handed fighter
    // carries its sword left; changed while holding, the item moves over. Lua: player.hold{hand}.
    void holdHand(int side);
    // Bug 218-34: what the held item weighs, kg (Lua: player.hold{kg}): the body shifts its weight
    // against it (CharacterIk::holdSteady). Default 1.5 kg.
    void setHeldWeight(float kg) { m_heldKg = std::max(0.0f, kg); }
    // How the held item's handle leans while carried low, degrees from straight up toward forward: 0 upright (a
    // lantern), about 125 forward and down (a tool at the side, the arm hanging). Lua: player.hold{low, restTilt}.
    void setRestTilt(float degrees) { m_restTilt = std::clamp(degrees, 0.0f, 170.0f); }
    // The motion verifier on or off (KHY_VERIFY_MOTION=1 turns it on at the start), and what it
    // found so far (khy::MotionVerifier::Report::text / json). Lua: player.verifyMotion(on),
    // player.motionReport([json]).
    void verifyMotion(bool on);
    // The player was teleported (player.teleport): the next update() forgets all motion state (IK contacts, foot locks, smoothing, the
    // pose history, the verifier's last position) whatever the distance. Before, only a jump over 0.75 m did: a teleport to the same
    // spot, or a short one, carried the last scenario's stance into the next (KD B21).
    void noteTeleport() { m_teleported = true; }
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
    // Where the right hand bone goes (world) to hold an item standing at
    // `itemWorld` by the grip hold() would give it (`grip`, `radius`):
    // task 122b, the pick-up takes the handle instead of the middle.
    std::optional<glm::mat4> handToTake(const glm::mat4& grip, float radius, const glm::mat4& itemWorld) const;
    // While picking something up: its body as a box (world frame, half
    // size) for the hand-inside measure (Stats::pickInsideWorstMm).
    void watchPick(const std::optional<glm::mat4>& box, const glm::vec3& half) { m_pickBox = box; m_pickHalf = half; }
    bool holding() const;
    // The held model's world transform (where it is drawn), nullopt when nothing is held.
    std::optional<glm::mat4> heldTransform() const;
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
        bool stepPlan = true; // task 122g: each step planned onto one stair tread as the foot lifts (KHY_STEP_PLAN)
        bool riserEase = true;   // task 122h: a floor coming up a riser at once is climbed eased (KHY_RISER_EASE)
        bool groundSettle = true; // task 122h: a held foot settles onto the ground under it (KHY_GROUND_SETTLE)
        bool stairGait = true;    // task 122i: on stairs the legs step tread by tread, the hips over them (KHY_STAIR_GAIT)
        bool stairBody = true;    // task 122i: up stairs the body rises after the foot lands, not with the capsule (KHY_STAIR_BODY)
        float feetFlushWithin = 0.03f; // m
    };
    void setWeight(const Weight& w);
    // Task 122i: the stair gait has the legs (stairs here): PlayerModule walks at a stair's pace.
    bool onStairs() const { return m_weight.stairGait && (m_ik.stairGait().active() || (m_ik.stairGait().jogging() && m_ik.stairGait().goingDown())); }
    bool stairsDown() const { return m_ik.stairGait().goingDown(); }
    // The quickest body speed the stair gait's legs can follow on this flight (m/s), 0 off the stairs: a safety net for the controller,
    // not a pace (the walk and the jog go at their own speed up to it, skipping treads).
    float stairSpeedLimit() const { return m_weight.stairGait ? m_ik.stairSpeedLimit() : 0.0f; }
    // Where the player means to go this frame (world velocity: the stick's direction times the pace asked for), before
    // update(): the stair gait plans its steps for it, so the legs lead and the body follows (Kees 2026-11-29).
    void setIntent(const glm::vec3& velocity) { m_ik.setIntent(velocity); }
    const Weight& weight() const { return m_weight; }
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
    enum class Once : uint8_t { Shoot, Throw, Place };
    void playOnce(Once what);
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
    void bendSpine(khy::Pose& pose, const glm::mat4& toWorld);
    void poseHeld(const khy::Locomotion& loco, khy::Pose& pose);
    void placeHeld(const khy::Pose& pose);
    void loadHangClips(const std::string& exeDir);
    void alignHangClips();
    void bakeMantles();
    void animate(const khy::Locomotion& loco, khy::RigidWorld& world, float dt);
    bool wallUnderEdge(const khy::Locomotion& loco, khy::RigidWorld& world) const;
    void pose(const khy::Locomotion& loco, khy::RigidWorld& world, khy::RigidWorld::CharacterId id, float dt);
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
    float heldInBody(const khy::Pose& pose) const;
    khy::Pose m_preLimit;
    std::vector<int> m_rightArm;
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
    khy::ModelModule::InstanceId m_instance = 0;
    float m_airArmsVel = 0.0f; // (its spring's speed)
    float m_airArms = 0.0f; // G108: how far the arms are turned down in the air (0..1, eased)
    float m_sinceJump = 10.0f, m_sinceLand = 10.0f, m_jumpArmSwing = 0.0f, m_jumpTrunk = 0.0f, m_jumpArmVel = 0.0f, m_jumpTrunkVel = 0.0f; // task 241: the jump's body (pose())
    bool m_fromJump = false;
    khy::ModelData m_rig; // UAL1's bones with every clip we use (UAL2's appended by bone name)
    std::unique_ptr<khy::AnimationSet> m_set;
    std::unique_ptr<khy::AnimPlayer> m_player;
    std::shared_ptr<const khy::MantleSet> m_mantles;
    khy::CharacterIk m_ik;
    Gestures m_gestures; // task 122
    Crawl m_crawl;       // task 122d
    khy::Gaze m_gaze;    // task 122d: the view turns to what an action is for
    bool m_gazeOn = true;
    khy::AnimState* m_crouchMove = nullptr; // Crouch_Idle_Loop .. Crouch_Fwd_Loop (task 122d)
    float m_crouchStride = 0.0f, m_crouchAt = 1.4f; // the crouch walk's own stride speed, and the controller's
    float m_wantCrouch = 0.0f, m_wantCrawl = 0.0f, m_headRoom = 3.0f;
    float m_modelYaw = 0.0f; // turns the model to face -Z, like Locomotion's yaw 0
    // States (null = the clip isn't there).
    khy::AnimState *m_move = nullptr, *m_jump = nullptr, *m_fall = nullptr, *m_land = nullptr;
    khy::AnimState *m_vaultStandIn = nullptr, *m_climbStandIn = nullptr, *m_vault = nullptr;
    khy::AnimState* m_vaultMirror = nullptr; // the vault on the other lead foot
    khy::AnimState* m_strike = nullptr;      // task 175: the swing playing on the arms' layer
    // Tools in the hands (setUpper, playOnce, hand, bend).
    khy::AnimState *m_gunLow = nullptr, *m_gunAim = nullptr, *m_shoot = nullptr, *m_throw = nullptr, *m_place = nullptr;
    khy::AnimState* m_once = nullptr; // playing once on the arms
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
    float m_heldKg = 1.5f;                   // bug 218-34: the held item's weight (setHeldWeight)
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
    bool m_visible = true; // the body is drawn (not first person)
    Weight m_weight;
    bool m_statsOn = false, m_popLog = false;
    khy::PosePopDetector m_pops;
    khy::PoseRateLimiter m_limiter; // task 122b
    khy::TwitchMeter m_twitch;
    khy::StanceSlideMeter m_stance;
    khy::GaitMeter m_gait; // task 122c
    glm::vec3 m_push{0.0f};          // the drawn body off the capsule (stancePush), world, flat
    glm::vec3 m_pushLastFoot[2]{};   // last frame's clip balls (model)
    bool m_pushHave = false;
    std::optional<glm::mat4> m_pickBox;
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
    glm::mat4 m_heldAdjust{1.0f};               // task 196: setHeldAdjust
    float m_carryInsideWorst = 0.0f;          // mm
    uint64_t m_carryFrames = 0, m_carryInsideFrames = 0;
    float strideRate(float speed, float* warp = nullptr) const;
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
    float m_idlePelvisY = 0.0f; // the idle clip's pelvis height (model space): the gait meter's reference
    float m_restPelvisY = 0.0f; // the rest pose's (straight legs): the most standTall raises it to
    float m_drawnY = 0.0f; // the body's height as drawn: follows the capsule over steps (update)
    float m_drawnYVel = 0.0f; // m/s of m_drawnY (Weight::stairBody's spring)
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
