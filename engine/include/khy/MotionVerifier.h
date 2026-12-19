#pragma once
// Credit: original (no outside source): the checks are written from Kees's request (2026-11-23, quoted below); the numbers they test
// are the engine's own limits (khy/AnimEdits.h, khy/MotionLimits.h).
// Procedural animation verifier (Kees 2026-11-23: "a verification tool of testing the situation it is
// being programmed for ... whether all the movement is flawless ... what body parts moved beyond their
// limits that caused this, and how can we tweak that against the numbers"). Hardening by testing.
//
// Feed it the body frame by frame (a test, a headless scenario, or the game itself with
// KHY_VERIFY_MOTION=1); it lists every violation with the frame, the body part and the amount, and
// names the settings that drive it, so they can be tuned between the limits:
//   Joint    a joint past a person's range (khy/AnimEdits.h defaultJointLimit, or the project's
//            editor_animation.json limits), a knee bent backwards, a knee or elbow folded past its stop
//   Overlap  an arm (or what a hand holds) inside the body: the body's capsules (khy/BodyShape.h)
//   Grip     a hand off the grip it should hold (the target given each frame)
//   Reach    a hand or foot that didn't get to its IK target: the target is out of reach
//   Socket   a hand on an equipped item that moved along or off the item: a socketed hand never moves on what it holds
//   Balance  the centre of mass off the feet: standing, outside the feet's area; moving, both feet
//            ahead of it (falling back; a hard stop may) or both behind at a walk (falling forward;
//            a start or a run may)
//   Airborne both feet off the ground without a jump or a fall
//   ToeTip   a toe tip sunk into the ground (reported, like Floating: it does not fail a run; see CharacterIk::bendToes)
//   Footing  a sole sunk into the ground (a heel in a step), or a standing foot half off an edge (with a ground query)
//   Fluidity the hips falling behind the body's pace, or both feet standing still while it moves on (stop and decide)
//   Twitch   a joint moving faster or sharper than the clip moves it (khy/MotionLimits.h TwitchMeter)
//   Floating a standing foot held over the ground under it (a soft kind, counted apart from the hard breaks, like Twitch)
// The engine's own scenarios (the kerb, the run start, carrying) run in tests/test_motion_verifier.cpp
// and through runLocomotionScenario below; engine/src/animation/procedural/README.md explains it.

#include "khy/AnimEdits.h"
#include "khy/AnimRig.h"
#include "khy/Animator.h"
#include "khy/BodyShape.h"
#include "khy/CharacterIk.h"
#include "khy/MotionLimits.h"
#include "khy/ModelAsset.h"

#include <glm/glm.hpp>

#include <cstdint>
#include <functional>
#include <string>
#include <vector>

namespace khy {

// Checks a body's pose every frame against a person's limits and reports per body part (task 218-34).
class MotionVerifier {
public:
    // What a violation is about: a joint past its range, an overlap, a grip, a reach, the balance, both feet up, footing, fluidity, a twitch.
    enum class Kind { Joint, Overlap, Grip, Reach, Balance, Airborne, Footing, Fluidity, Twitch, Floating, ToeTip, Socket, Through, Crossed, Count };
    // The kind's name as the report prints it.
    static const char* kindName(Kind k);

    // How far a pose may go before it counts (every number has a default).
    struct Limits {
        float jointSlack = 0.0f;     // degrees past a joint's limit still allowed
        float kneeMin = 30.0f;       // degrees: a knee folded tighter than this (thigh to shin) is past its stop
        float elbowMin = 25.0f;      // degrees: the same for an elbow
        float hyperextend = 5.0f;    // degrees a knee may bend the wrong way (past straight)
        // degrees a thigh may point back behind the trunk's line, pelvis to chest (hip extension: a person's is
        // 20-30, the low back adds some; the run start's push-off measures 40). The thigh's cone limit (155,
        // either way) let a leg held straight back at hip height pass (found by looking at stair frames, 2026-11-24).
        float hipExtend = 42.0f;
        // G119 (Kees 2026-11-28, the PC tape: knees crossing and knocking on fast turns): a knee or an ankle further
        // than this over the hips' middle onto the other leg's side, or the knees past each other, is crossed legs ...
        float crossMargin = 0.02f;   // m (knees)
        float footCross = 0.05f;     // m for the ankles: a run lands its feet near the middle line (a narrow run's base)
        // ... and a bent knee (more than kneeSideBend) pointing more than kneeSideways off the hips' forward, inwards.
        // ... and the knees closer together (side to side) than this share of the hips' width: knocking knees (the
        // walk and run clips keep them about 0.9 apart; the PC tape's knock was the foot IK pulling them in).
        float kneeGap = 0.6f;
        float kneeSideBend = 20.0f;  // degrees of bend before the direction counts
        float kneeSideways = 60.0f;  // degrees
        // G119 round 5: one leg through the other, whichever way the hips face: a shin's centre line nearer the other
        // shin or thigh than this share of the two capsules' radii together (they touch at 1.0; the clips' narrowest
        // run base keeps the shins' lines well over one radius apart). Catches crossings the hips' frame misses when
        // the hips turn faster than the feet (the 9f0c6592f tape: crossed legs on screen, 0 crossed flags) ...
        float legThrough = 0.5f;
        // ... and the ankles past each other (side to side in the hips' frame) by more than crossMargin.
        float overlap = 0.02f;       // m an arm may sink into the trunk's capsules (they are fitted generously)
        float heldOverlap = 0.01f;   // m what a hand holds may sink into the body
        float grip = 0.04f;          // m a hand may be off its grip
        float socket = 0.02f;        // m a socketed hand may move on the item it holds, in the item's own space (Kees 2026-11-26)
        float reach = 0.04f;         // m a hand or foot may be off its IK target
        float standMargin = 0.05f;   // m the centre of mass may be outside the feet's area, standing
        float standSpeed = 0.3f;     // m/s: slower than this counts as standing
        float feetAhead = 0.12f;     // m: both feet further than this ahead of the centre of mass (falling back)
        float feetBehind = 0.20f;    // m: both feet further than this behind it, at a walk's pace and not speeding up (falling forward)
        float feetBehindStairs = 0.37f; // m: the same on a flight of stairs (the trunk leans into the climb: the centre of mass goes ahead of the ankles)
        float stopTime = 0.2f;       // s after moving: the centre of mass may still be ahead of the feet (a stop from a run leans, the legs catch up)
        float startTime = 0.8f;      // s after standing: the feet may still be behind the centre of mass (a start's first step)
        float steadyAccel = 2.0f;    // m/s^2: speeding up or slowing down harder than this is a start or a stop (see feed)
        float runSpeed = 2.2f;       // m/s: from here on a run's flight (both feet up) is fine (the walk-run change is at about 2.0-2.2 m/s; the jog clips fly from 2.4)
        float soleDown = 0.03f;      // m: a sole this close to the ground is down (with a ground query)
        float sink = 0.03f;          // m a sole (heel or ball) may be under the ground under it (with a ground query)
        float tipSink = 0.015f;      // m a toe tip may be under the ground under it (task 46)
        // R11 (Kees 2026-11-26: "nothing passes through walls, everything reacts"): a limb or a held item in the world's
        // solid geometry (with a solid query). Each bone of an arm or a leg, and each held capsule's line, is cut this
        // much short at both ends (a hand on a wall or a foot on the floor touches it, it isn't in it) ...
        float throughTrim = 0.03f;   // m
        float through = 0.02f;       // ... and may then be this far into a solid at most (m)
        float toeTip = 0.4f;         // the toe tip lies this share of the ankle-to-ball length past the ball (FootPlacer's tipLength)
        float fluidSpeed = 1.0f;     // m/s: from here on the body is going somewhere and must keep going (fluidity)
        float speedDip = 0.25f;      // share of the pace the hips may fall behind it (smoothed over 0.1 s)
        float stepLate = 1.6f;       // x the usual time between landings: a step this much later is held back
        float pauseTime = 0.35f;     // s both feet may stand together at pace (a walk's double support is about 0.1-0.2 s)
        float floating = 0.06f;      // m: a standing foot whose lowest sole point is this far over the ground under it ...
        int floatFrames = 6;         // ... for this many frames in a row is floating (with a ground query)
        float edgeDrop = 0.05f;      // m: a standing foot whose heel and ball have ground this far apart under them is half off an edge
        // The twitch reference is the joint's own smoothed path (TwitchMeter::Limits::smoothed); false: the clip's motion.
        TwitchMeter::Limits twitch = [] {
            TwitchMeter::Limits l;
            l.smoothed = true;
            return l;
        }();
    };

    // One thing the body should do this frame, checked against where it went.
    struct Target {
        int side = 1;              // 0 left, 1 right (CharacterIk::Side)
        glm::vec3 point{0.0f};     // world: where the hand bone (the wrist) or the foot bone (the ankle) should be
        float tolerance = -1.0f;   // m; < 0: Limits::grip or Limits::reach
        std::string what;          // "sledge handle", "ledge": in the report
    };
    // A hand socketed to an equipped item (Kees 2026-11-26: "slotted hands should never move from position if
    // they're on an equipped item"): where the item is this frame and where the hand bone (the wrist) sits in the
    // item's own space, which never changes while it is held. The verifier measures the drawn wrist in the item's
    // space; a hand sliding along the handle, or the item gliding through the hands, fails, whatever its targets said.
    struct Socket {
        int side = 1;              // 0 left, 1 right
        glm::mat4 item{1.0f};      // world: the item as drawn this frame
        glm::vec3 local{0.0f};     // item space: the wrist's place on it (fixed)
        float tolerance = -1.0f;   // m; < 0: Limits::socket
        std::string what;          // "sledgehammer": in the report
    };
    using GroundQuery = std::function<bool(const glm::vec3& from, glm::vec3& hit, glm::vec3& normal)>;
    // R11: whether the straight line from `from` to `to` (world) meets solid geometry, and where (0..1 along it). The
    // verifier asks both ways: a line that goes in and out again gives how much of it is inside.
    using SolidQuery = std::function<bool(const glm::vec3& from, const glm::vec3& to, float& fraction)>;

    // This frame's body and what it should do.
    struct Frame {
        const Pose* pose = nullptr;     // the drawn pose (required)
        const Pose* clip = nullptr;     // the clip's pose before the procedural layers (for twitches; optional)
        glm::mat4 toWorld{1.0f};
        float dt = 1.0f / 60.0f;
        glm::vec3 velocity{0.0f};       // the body's, world
        int feetDown = -1;              // which feet stand: bit 0 left, bit 1 right (CharacterIk::footDown); -1: from `ground`
        GroundQuery ground;             // the ground under the feet (needed when feetDown is -1; with it, Footing is checked too)
        bool onStairs = false;          // on a flight of stairs (the climb's lean: Limits::feetBehindStairs)
        bool airOk = false;             // jumping, falling, a ragdoll, a vault: both feet up is fine, no balance check
        std::vector<Target> grips;      // hands that should be on a grip
        std::vector<Socket> sockets;    // hands socketed to an equipped item: they must not move on it
        std::vector<Target> handTargets, footTargets; // IK targets
        std::vector<Capsule> held;      // what the hands hold, world capsules
        int heldBy = -1;                // the hand holding `held` (-1 both): its own hand and forearm may touch it
        SolidQuery solid;               // the world's walls and floors (R11 Through; none: not checked)
        std::string context;            // "run start", "swing 3": in the report
    };

    // One violation of one kind on one body part: how often, the worst, and what to tune.
    struct Violation {
        Kind kind = Kind::Count;
        std::string part;          // bone or body part ("calf_r", "forearm_l in chest", "both feet")
        uint64_t frames = 0;       // frames it happened
        uint64_t firstFrame = 0, worstFrame = 0;
        float worst = 0.0f;        // how far past the limit at worst (degrees or m)
        float limit = 0.0f;        // the limit it went past
        std::string unit;          // "deg", "m"
        std::string context;       // Frame::context at the worst frame
        std::string tune;          // the settings that drive it (CharacterIk::Settings, ArmLimits, the game's numbers)
    };

    // What a run of frames found: the frames checked, the bad ones and the violations, worst first.
    struct Report {
        uint64_t frames = 0;
        uint64_t framesBad = 0;     // frames with any violation
        std::vector<Violation> violations; // worst first
        double speedKept = 1.0;     // fluidity: the hips' mean pace over the body's while it moved (1 = all of it)
        float speedKeptMin = 1.0f;  // the least, over about 0.1 s
        double speedOfAsked = 1.0;  // (set by runLocomotionScenario) the pace the body kept over the pace asked for, a controller's stair cap counted as lost (1 = none lost)
        float stepEvenness = 1.0f;  // 1 - the spread of the times between landings over their mean (1: a steady rhythm)
        uint64_t steps = 0;         // landings timed at pace
        // The hands' and the feet's distance from the contact targets they were given (Frame::handTargets / footTargets), in the frames
        // they were given: [0] hands, [1] feet. How many limb-frames, their mean and their worst distance (m), tolerance or not (task 46b).
        uint64_t contactFrames[2] = { 0, 0 };
        float contactMean[2] = { 0.0f, 0.0f }, contactWorst[2] = { 0.0f, 0.0f };
        float clipStepRate = 0.0f;  // runLocomotionScenario: the clip's own steps a second as CharacterIk saw them
        // True when nothing was found, twitches included. Floating is reported but not a gate yet (open: a held foot hangs over the
        // lower tread on most stairs flights at a jog; see count(Kind::Floating) and the walk-demo test's ratchet).
        bool pass() const {
            for (const Violation& v : violations)
                if (v.kind != Kind::Floating && v.kind != Kind::ToeTip) return false;
            return true;
        }
        uint64_t count(Kind k) const; // frames of that kind, all parts
        std::string text() const;     // for a log or a test's output: one line a violation, PASS/FAIL first
        std::string json() const;     // for the CLI and MCP
    };

    MotionVerifier() = default;
    // `skinned`: the same skeleton with its mesh, for the body's capsules (nullptr: from the bones).
    // `edits`: the project's joint limits (nullptr: defaultJointLimit).
    explicit MotionVerifier(const ModelData& rig, const ModelData* skinned = nullptr, const AnimEdits* edits = nullptr);
    // False when the rig was missing: such a verifier checks nothing.
    bool valid() const { return m_rig != nullptr; }
    // The limits in use, to tune before the first frame.
    Limits& limits() { return m_limits; }
    // The limits in use.
    const Limits& limits() const { return m_limits; }

    // Checks one frame; returns how many kinds of violation it had (0: clean).
    int feed(const Frame& frame);
    // This frame's violations as one line ("calf_r 12 deg past, both feet up"): empty when clean.
    const std::string& lastLine() const { return m_lastLine; }
    Report report() const; // everything fed so far, summed up
    void clear();          // forgets every frame fed (a new run)

    // The deepest a toe tip has been under the ground under it, in m (task 46; 0 with no ground query).
    float tipSinkWorst() const { return m_tipSinkWorst; }

private:
    // Counts one violation of this frame: adds it to lastLine and to that kind and part's tally (frames, worst).
    void add(Kind kind, const std::string& part, float over, float limit, const char* unit, const std::string& context);

    const ModelData* m_rig = nullptr;
    Limits m_limits;
    BodyShape m_body;
    TwitchMeter m_twitch;
    std::vector<glm::quat> m_restRot;
    std::vector<glm::vec3> m_axis;
    std::vector<JointLimit> m_jointLimit;
    std::vector<std::string> m_name; // canonical
    int m_spine = -1; // the trunk's line: pelvis to this (spine_03, else spine_02, spine_01)
    float m_tipSinkWorst = 0.0f;
    int m_leaf[2] = { -1, -1 }; // the ball's child bone (the toe tip), or -1
    int m_pelvis = -1, m_thigh[2] = { -1, -1 }, m_calf[2] = { -1, -1 }, m_foot[2] = { -1, -1 }, m_ball[2] = { -1, -1 };
    int m_upperArm[2] = { -1, -1 }, m_lowerArm[2] = { -1, -1 }, m_hand[2] = { -1, -1 };
    float m_ankleRest[2] = { 0.08f, 0.08f }, m_ballRest[2] = { 0.03f, 0.03f }, m_tipRest[2] = { 0.01f, 0.01f };
    glm::vec3 m_forward{0.0f, 0.0f, 1.0f};
    uint64_t m_frames = 0, m_framesBad = 0;
    std::vector<Violation> m_v;
    std::string m_lastLine;
    uint64_t m_twitchOverBefore = 0;
    glm::vec3 m_lastVel{0.0f};
    glm::vec3 m_lastPelvis{0.0f}, m_pelvisVel{0.0f}, m_bodyVel{0.0f};
    bool m_havePelvis = false, m_pelvisVelOk = false;
    uint64_t m_contactN[2] = { 0, 0 };
    double m_contactSum[2] = { 0.0, 0.0 };
    float m_contactWorst[2] = { 0.0f, 0.0f };
    int m_floatFor[2] = { 0, 0 }; // frames each standing foot has been floating
    float m_bothDownFor = 0.0f, m_keptMin = 1.0f, m_sinceStanding = 10.0f, m_sinceMoving = 10.0f;
    double m_keptSum = 0.0, m_clock = 0.0, m_lastLanding = -1.0, m_gapSum = 0.0, m_gapSq = 0.0;
    float m_gapMean = 0.0f;
    uint64_t m_gaps = 0;
    bool m_wasDown[2] = { true, true };
    uint64_t m_keptFrames = 0;
    bool m_haveVel = false;
};

// A headless scenario on the engine's own layers (khy::CharacterIk as the starter player runs it):
// a clip mix played at a speed profile over a ground profile, with things held, every frame
// verified. The kerb, the run start and the carry tests are scenarios; the CLI runs them by name.
struct LocomotionScenario {
    std::string name = "walk";
    // The ground along the walk (+z from 0): flat, then a step of `stepHeight` at z = `stepAt`
    // (a kerb; negative: down), or `stairs` risers of `stepHeight` every `tread` m from `stepAt`.
    float stepAt = 2.0f, stepHeight = 0.0f, tread = 0.3f;
    int stairs = 0;
    float standStill = 0.0f;  // s standing still first (at stepAt - 0.3), then off at once
    float speed = 1.6f;       // m/s wanted (1.6 walk, 3.6 jog; a crouch walk 1.0)
    bool crouch = false;      // the crouch clips (Crouch_Idle_Loop, Crouch_Fwd_Loop) for the walk
    float accel = 16.0f;      // m/s^2 to get there
    float decel = 12.0f;      // m/s^2 slowing down to a lower wanted speed (speedPlan)
    // From `speed`: the wanted speed changes to .second at .first seconds after the start (a run, a stop, a walk). Empty: `speed` all along.
    std::vector<std::pair<float, float>> speedPlan;
    float seconds = 4.0f;     // s of motion after standing
    float heldKg[2] = { -1.0f, -1.0f }; // CharacterIk::holdSteady per hand (-1: nothing)
};
// Runs it with the UAL clips in `rig` (Idle_Loop, Walk_Loop, Jog_Fwd_Loop); `settings` the
// CharacterIk settings to try (nullptr: the starter player's). False when the rig lacks the clips.
bool runLocomotionScenario(const ModelData& rig, const LocomotionScenario& scenario, MotionVerifier::Report& out,
                           const CharacterIk::Settings* settings = nullptr, const MotionVerifier::Limits* limits = nullptr);

// A scenario of a suite (task 218-36, Kees: "10 scenarios per layer: 5 ok, 3 hard, 2 impossible"). OK: the layer
// must do it flawlessly. Hard: it should, and today may not (reported, not failed). Impossible: nothing a body
// could do; handled gracefully means no glitch (no joint past its limit, no both feet up): stop, climb or step
// over, never a pop. `film` is what the PC films to look at it; `what` says it in plain words.
struct SuiteScenario {
    enum class Tier { Ok, Hard, Impossible }; // (see above)
    LocomotionScenario scenario;
    Tier tier = Tier::Ok;
    std::string what, film;
};
// The suite for a layer: "stairs" (more follow: kerbs, slopes, mantles). Empty for an unknown layer.
std::vector<SuiteScenario> scenarioSuite(const std::string& layer);
// The tier's name: "ok", "hard", "impossible".
const char* tierName(SuiteScenario::Tier t);

} // namespace khy
