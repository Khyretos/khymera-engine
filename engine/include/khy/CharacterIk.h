#pragma once

#include "khy/AnimRig.h"
#include "khy/BodyShape.h"
#include "khy/GestureSettings.h"
#include "khy/FootLockTrace.h"
#include "khy/LiveInstances.h"
#include "khy/StairGait.h"

#include <glm/glm.hpp>
#include <glm/gtc/quaternion.hpp>

#include <cstdint>
#include <functional>
#include <optional>
#include <string>
#include <utility>
#include <vector>

namespace khy {

// The layers a person gets on top of their animation, in the order the
// big engines (and PointDown's SkeletonModifier3D video) run them:
//   1. the clip is the base: the Animator's pose carries the style and
//      the timing of every move;
//   2. contacts put the hands and feet where the world says they are:
//      feet on the ground under them (FootPlacer: heel, ball and toe, the
//      pelvis drops for a low foot), or planted on a ledge, a wall or the
//      top of a box; hands on an edge or a handle, solved as a human arm
//      (shoulder girdle, joint ranges: khy::solveHumanArm) that keeps out
//      of its own body (khy::BodyShape);
//   3. procedural fine-tuning: the upper body leans into speeding up,
//      slowing down and turning (a little: a run that never leans looks
//      like a mannequin on a rail).
// Weight (task 121), each part with its own switch in Settings:
//   - foot locking: a foot the clip has planted stays nailed where it
//     landed until the clip lifts it; when the body turns or shifts too
//     far over it, it takes a quick small step instead of sliding;
//   - turn order: the head turns first, then the chest, the hips last
//     (turnTo() gives the yaw to draw the body at);
//   - settle: the pelvis dips on landing and when braking hard, on a
//     spring, and comes back up with a little give.
// Contacts are set every frame, in world space; a hand or foot without
// one fades back to the clip (Settings::handBlend, footBlend), so a hand
// reaching for a ledge or a foot leaving a wall never pops.
//
// Pure CPU, unit-tested in tests/test_character_ik.cpp. Used by the
// walkable showcase (games/showcase) for walking, vaulting, climbing and
// hanging; docs/PROCEDURAL_ANIMATION.md has the walkthrough.
class CharacterIk : public LiveInstances<CharacterIk> { // live(): every body, for the editor's Procedural animation page
public:
    // Which hand or foot.
    enum Side : uint8_t { Left = 0, Right = 1 };

    // How the body layers behave: how fast hands and feet blend and more.
    struct Settings {
        float handBlend = 16.0f;     // 1/s: a hand contact fading in or out
        float footBlend = 12.0f;     // 1/s: the same for a planted foot
        float groundBlend = 10.0f;   // 1/s: feet on the ground switching on or off
        float lean = 1.6f;           // degrees of lean per m/s^2 (forward, back, into turns)
        float maxLean = 9.0f;        // degrees, at most
        float leanSmoothing = 7.0f;  // 1/s
        // G879: the template's procedural gestures (reach, pick up, squeeze, balance, slope lean, wall touch, look): kept
        // here so the editor's Procedural animation page and editor_procedural.json have them with the rest; the body
        // hands them to its gestures layer every frame.
        GestureSettings gestures;
        // G409 (CB carry walk: the knee up to 141 mm into a crate held in front): with a piece carried in front, a leg in the
        // air whose knee is in the piece turns back at the hip until it is out, so the knee lifts less and the stride is
        // shorter (the template's PlayerBody, games/template/animation/CarryKnees.h). KHY_CARRY_KNEES=0 turns it off.
        struct CarryKnees {
            // the rule on or off
            bool on = true;
            // m the piece is grown all round for the knee (about a knee's radius)
            float margin = 0.05f;
            // degrees the thigh may turn back at most
            float most = 35.0f;
            // s: half-life of the turn easing out once the knee is clear
            float letGo = 0.08f;
        };
        // See CarryKnees.
        CarryKnees carryKnees;
        float footContactTilt = 70.0f; // degrees a planted foot may turn to lie on what it stands on (a wall: the ball of the foot on it)
        // Toes (task 46): a sole turned up on its ball, at push-off or on a step's edge, puts the toe tip into the ground. The ball joint
        // bends (the toes lift, as a person's do) by as much as keeps the tip out of it, eased in and out. toeBendMax 0 = off.
        float toeBendMax = 60.0f;    // degrees the toes may lift at most
        float toeTip = 0.4f;         // the toe tip lies this share of the ankle-to-ball length past the ball
        float toeBendIn = 40.0f;     // 1/s: bending up as the tip meets the ground
        float toeBendOut = 20.0f;    // 1/s: straightening again
        float toeBendSpeed = 200.0f; // degrees a second at most (a toe joint is quick, a pose pop is not)
        float toeBendReach = 0.10f;  // m: a tip further under the ground than this is a wall or a riser, not a floor to lie on: left alone
        BodyAvoid avoid;             // arms (and what the hands hold) out of the body
        int avoidHeldSide = -1;      // the hand holding avoid.held (Left, Right); -1 = both (task 122c: the other hand holds nothing)
        // How far the arm joints may bend and turn.
        ArmLimits arm;
        FootPlacer::Settings feet;
        // Planted feet stay where they landed (on the ground only).
        struct FootLock {
            bool on = true;
            float plantSpeed = 0.45f;  // m/s: the clip's foot moving slower than this over the ground is planted
            float plantHeight = 0.05f; // m: and no higher than this above its rest height
            float maxStretch = 0.2f;   // m between the locked spot and where the clip has the foot: further lets go
            float edgeFix = 0.03f;     // m: a foot taken hold of with its heel and ball on two treads is moved along the sole to this far on one (0: off)
            float edgeDrop = 0.05f;    // m: the heel and ball grounds this far apart count as two treads
            float edgeReach = 0.16f;   // m: it is moved no further than this
            float lockIn = 30.0f;      // 1/s: taking hold
            // m/s (CB 12 Dec, PC r7: running, 4.4 cm a plant slid while the hold faded in at lockIn, 6.0 sprinting, 1.3 and
            // 1.1 once held): a hold starts at the weight that lets the foot glide no faster than this with the clip's foot
            // over the ground (1 - lockInGlide / that speed), then fades in at lockIn as before. It starts where the foot is
            // drawn, so a higher start weight is no jump. 0 = off (the default: fade in from 0 as before). A game turns it on
            // in its saved procedural settings (CB: scripts/editor_procedural.json, 0.1); KHY_LOCKIN_GLIDE=0 for an A/B.
            float lockInGlide = 0.0f;
            // s: letting go, the foot gliding back to the clip along a
            // minimum-jerk ease (Flash & Hogan 1985): it starts and ends at
            // rest. Before task 122b an exponential fade (10/s) moved most in
            // its first frame, and a foot held while the other took the
            // weight (up to 30 cm behind the clip's) snapped forward 3 m/s.
            float releaseTime = 0.12f;
            // m/s: never faster than this past the clip while letting go (a
            // bigger gap takes longer: the minimum-jerk ease peaks at 1.875
            // times the gap over the time).
            float releaseSpeed = 2.0f; // (and a step: a longer one takes longer than stepTime)
            float stepTime = 0.2f;     // s: the small step a standing foot takes when it has to let go
            float stepHeight = 0.06f;  // m: how high that step lifts
            // G119 (Kees: a fast spin left the legs crossed and trailing): standing, a held foot steps round once the
            // body has turned this many degrees over it since it took hold, one foot at a time, the other down (0 = only
            // the stretch above makes it step: a foot under the body reached it after half a turn).
            float turnStep = 25.0f;
            float turnStepSpeed = 0.5f; // m/s: slower than this the body counts as standing for turnStep
            // G119 round 2 (Kees 2026-11-28: W, A, S, D tapped or the stick spun WHILE walking): moving, a held foot that ends
            // up under the other leg (over the hips' middle) and this much further over than the clip has it steps out to the
            // clip's spot (metres; the body went sideways over it in a sharp turn and the legs crossed). 0 = off.
            float crossRelease = 0.10f;
            // G119 round 3 (the PC tape, W A S D every 0.15 s at a walk and a run): going faster than sideSlackSpeed (m/s), a
            // held foot never stays more than sideSlack (m) to the side of where the clip has it: the hold
            // point slides sideways with the body. A lock is there to stop the foot skating forward and back; sideways, each
            // key change carries the hips 0.24 m across a planted foot, and the hold turned that into splayed then crossed
            // legs (feet 0.07 to 0.42 m apart against the clip's 0.16). The cost: a 180-degree reverse at a run slides a
            // planted foot up to 24 cm sideways (12 before). 0 = off.
            float sideSlack = 0.05f;
            float sideSlackSpeed = 0.8f; // slower (a stop, a turn on the spot) the feet stay put and step as before
            // CB 12 Dec (PC r8: the slack moved holds 7.1/5.9/2.6 cm a plant walking/running/sprinting in a straight line):
            // "sideways" is across the way the body goes, not across the hips. The hips turn back and forth with every
            // step, and across them a held foot 20-40 cm ahead or behind reads as off to the side, so the slack dragged
            // it (partly forward and back too). Off (the default): across the hips, as before.
            bool sideAlongTravel = false;
            // ... and a step while moving keeps at least this far on its own side of the hips (metres; it goes round the other
            // leg, not under it). 0 = a straight line.
            float stepAround = 0.05f;
            // G119 round 4 (destruction_demo 9f0c6592f, W D S A every 0.1 s: legs crossed at frames 198-222, 258, 366, 402 with the
            // verifier quiet): stepAround keeps a step on its own side only as far as the clip's foot is, and a free foot follows the
            // clip anywhere; in a hard switch of direction the blended clip itself puts the foot over the middle. Moving, a foot that
            // is not held (stepping, being let go, or free) never goes nearer the hips' middle than this (metres, on its own side),
            // whatever the clip says. 0 = off (KHY_LEG_SIDE_FLOOR=0 for a before run).
            float sideFloor = 0.03f;
            // Task 122b (Kees: "she drags the other foot"): the foot that
            // carries the body stays put until the weight is on the other one.
            //  - ballPivot: held by the ball of the foot, not the ankle. When
            //    the clip lifts the heel (the push-off), the foot rolls over
            //    its ball; before, the ankle rose past plantHeight, the lock
            //    let go and the standing foot glided after the body while the
            //    other leg was still in the air.
            //  - weightTransfer: a held foot lets go only once the other foot
            //    is down (it has taken the weight), or after transferWait
            //    with both up (a run's flight). It never takes a quick step
            //    while the other foot is in the air either: on one leg the
            //    stretch may grow to maxStretchSingle (the leg straightens).
            bool ballPivot = true;
            float ballPlantHeight = 0.035f; // m: the ball no higher than this above its rest height is down
            bool weightTransfer = true;
            float transferWait = 0.15f;     // s
            float maxStretchSingle = 0.35f; // m
            // Faster than this (m/s) the gait runs: both feet leave the
            // ground between steps, so a foot lets go when the clip lifts it.
            float transferMaxSpeed = 2.4f;
            // Task 122c: a held foot goes down with the clip as well as up
            // (the toes coming down after a heel strike). Off: only up, the
            // look before (the standing sole floated by the toes' height).
            bool followDown = true;
            // Task 122h: a held foot settles onto the ground under the spot it is held on, at this
            // rate (1/s; 0 = off, the height it was taken at). The clip calls a foot down a little
            // before it touches; on a dune the body's rise moves the ground under it too, and the
            // hold kept the sole 2-10 cm over the sand all through the stance, the knee bent by as
            // much (the 122g route: soles 8.9 mm off on average, p95 61 mm; the standing knee 149).
            float groundSettle = 14.0f;
            float holdMaxAir = 0.10f;  // m: the clip's foot is down but the drawn sole is higher than this over the ground under it: no hold yet (0 = always)
            float settleReach = 0.08f; // m: ground higher than this over the held height is not this foot's (a step's riser)
            float settleDrop = 0.16f;  // m: and lower than this under it (an edge, a ray past the beam). Stepping down
                                       // off a 0.4 m bank the clip had the foot down 12 cm over the sand.
        } footLock;
        // Head first, hips last (turnTo).
        struct TurnOrder {
            bool on = true;
            float hipsHalfLife = 0.07f; // s: how far the hips trail a turn (0 = no trail)
            float maxTwist = 55.0f;     // degrees between the hips and the head at most
            // G119: standing, the hips turn no further than this past the feet that are down; the feet step round after them
            // (FootLock::turnStep) and the hips go on. A stick flick may turn the facing at once: the body follows at the pace
            // of its steps, the head leading by up to maxTwist (Kees: "the animation does not need to be sped up"). 0 = off.
            // (40 until G272, 2026-12-08: turning about at the top of the stairs, a foot held 40 degrees behind the hips stood
            // under their other side as the other stepped round, the centre of mass 3 cm off both soles: it fell, the stairs
            // proof n109 at 26.97 s at 60 fps, 45.80 and 60.67 s at 15. At 30 and 25 neither fell.)
            float overFeet = 30.0f;
            float standingSpeed = 300.0f; // degrees/s: the hips turn no faster than this standing (0 = no limit)
            // G119 round 5: the spine's and chest's part of the twist eased on a critically damped spring with this half-life
            // (s, 0 = at once); the neck and head make up the rest, so the head still looks where the character faces. The facing turns at a fixed rate that starts and stops in one frame (W D S A taps): taken at
            // once, the chest's yaw rate jumped with it and a gun held out in front (hand_r 0.4-0.5 m from the spine) jerked
            // 60-120 m/s^2 past the twitch limit every tap (destruction_demo 9f0c6592f). KHY_TWIST_EASE overrides it.
            float twistHalfLife = 0.05f;
            // How the twist is shared up the body (sums to 1: the head looks where the character faces).
            float spine = 0.15f, chest = 0.2f, upperChest = 0.2f, neck = 0.15f, head = 0.3f;
        } turn;
        // The sole on top of what it stands on (setSoleCast). Kees 2026-11-30: half a millimetre of "pressure" into it, so a
        // foot never looks like it floats; at most `soleMaxLift` up (more is the next step's riser: the foot moves, not lifts).
        float solePress = 0.0005f;  // m
        float soleMaxLift = 0.08f;  // m
        float soleDropHalfLife = 0.05f; // s: coming back down when the lift is no longer needed (up is at once)
        float soleMaxPitch = 0.6f;  // rad: the foot turned about its lower half (heel or ball) at most this far
        // G405 r5 (KD base_steps 7686a7b72 f595, walking down: the landing foot turned heel up 33 degrees about its ball in one
        // frame, the ankle up 6.6 cm and forward 9, a 14.4 cm/frame^2 jolt; the heel fit of r4 never applied: the sole's heel
        // is 0.062 m, under heelBack): going down the stair gait a standing foot's turn comes in no faster than this (rad/s; 0 = at
        // once, as before; KHY_STAIR_SOLE_EASE=0 for an A/B run). Off the stairs and easing out: as before.
        float soleStairTurnRate = 5.0f;
        // The pelvis dips on landing and on braking.
        struct Settle {
            bool on = true;
            // A landing absorbs with the knees and hips and looks like the start of a jump, about a quarter squat (gmb.io/jump,
            // Kees 2026-11-30: "the jumping is still bad"). At 0.022 m per m/s and 11 cm at most, the jump proof's standing jumps
            // landed with the hips at 0.97 of standing: stiff legs. Now a hop's 2.4 m/s sinks 12 cm, a fall from 0.5 m 16 cm.
            float perLandingSpeed = 0.05f; // m of dip per m/s falling speed at touch-down
            float perBraking = 0.004f;     // m of dip per m/s^2 of slowing down
            float maxDip = 0.18f;          // m
            float frequency = 2.0f;        // Hz the pelvis springs back at
            float damping = 0.8f;          // 1 = no bounce, lower = a little give
        } settle;
        // Stand tall (task 122c, Kees: "One does not walk with bent knees
        // ... when they start walking they kind of lower themselves"): after
        // the feet are placed and locked, the pelvis goes as high as the
        // standing legs allow, up to `height` (standing on straight legs),
        // never lower than the clip has it. A standing leg straightens to
        // `reach` of its length (0.98: the knee at about 160 degrees; 0.99
        // straightens it 3 degrees more on slopes but the near-straight
        // knee then turns fast for a small change of the hip's height,
        // which the twitch meter counts)
        // and no further, so the pelvis rides on the stance leg like an
        // inverted pendulum: highest over the standing foot, lowest when both
        // feet are down (the bob comes from the legs, not from the clip).
        // A foot the lock holds too far for its leg pulls the pelvis down
        // instead of lifting off the ground (at most `maxDrop`). The swing
        // leg is solved to where it was: it only bends less or more.
        struct StandTall {
            bool on = false;
            float height = 0.0f;    // model-space pelvis height at most (the rest pose's, straight legs; 0 = the clip's own)
            float weight = 1.0f;    // 0..1: how much (a crouch to pick something up sets 0)
            // Share of the leg's length a standing leg may stretch to. 0.97 in 122c (0.98 added twitch
            // frames then); 0.98 since 122h, once a held foot settles onto the ground (FootLock::groundSettle):
            // the dunes' standing knee 149 -> 153 degrees, 6 more twitch frames in 1250.
            float reach = 0.98f;
            float maxRaise = 0.12f; // m above the clip's pelvis at most
            float maxDrop = 0.08f;  // m below where the other layers put it at most
            float riseHalfLife = 0.1f; // s: going up eases
            float dropHalfLife = 0.03f; // s: going down eases far less (the standing leg may stretch a few mm meanwhile)
            float soften = 0.02f;       // m: the legs' limits blend over this (a soft minimum), so the pelvis has no kinks
            float standIn = 10.0f;  // 1/s: a foot counting as standing fades in and out this fast
            float slack = 0.05f;    // m: a foot in the air leaves the pelvis this free
        } tall;
        // Stride warping (task 122c; the idea of Unreal's "stride warping",
        // Paragon's GDC 2016 talk by Laurent Delayen): each foot's place
        // along the way the body goes is scaled about the pelvis by this
        // before anything else, the clip's timing kept. Below 1 the steps
        // are shorter: a jog whose own stride covers 5.9 m/s, played at
        // 3.6, keeps its cadence nearly and takes shorter steps instead of
        // sliding its feet or slowing to a float. 1 = off. `strideAxis`: the
        // model-space way the body walks (unit, flat; zero = the model's forward).
        float strideScale = 1.0f;
        glm::vec3 strideAxis{0.0f};
        // Task 122i: on stairs the legs step tread by tread (khy::StairGait), the hips over them.
        // Its lengths are the rig's (set from the rest pose; `stairs` keeps the rest). on = false:
        // the walk clip's feet on the stairs, as before (KHY_STAIR_GAIT=0).
        StairGait::Settings stairs;
        float stairCrouchHalfLife = 0.07f;  // s: the hips going down so both legs reach their treads
        float stairRiseHalfLife = 0.12f;
        // On stairs the hips go up until the legs are this share of their length from them (nearly
        // straight), at most stairMaxRaise m over the walk clip's.
        float stairStandReach = 0.985f;
        float stairMaxRaise = 0.15f;
        // G404 (stairs proof 15 fps: "pelvis -19 to -21 cm in a frame" at the top tread running up): the hips' stair drop or
        // raise fades out with the stair gait's weight instead of holding to the frame the gait lets go and then
        // vanishing. Off by default (the gate's motion tests); games turn it on in editor_procedural.json
        // ("stairDropFade": true); KHY_STAIR_DROP_FADE=1/0 overrides it for proofs. With it on, the hips' stair move also
        // eases out (stairRiseHalfLife) when the gait stops at once, the body leaving the ground (stairLetGo).
        bool stairDropFade = false;
        float stairPelvisHalfLife = 0.08f; // s: the hips' height smoothed on stairs (no jolt a step)    // s: and back up
        // Balance (bug 218-34, Kees: "never both feet forward of the hips", "no leg extending to the
        // max forward without a reason"). Hard rules on the feet, not a tuning: see
        // engine/src/animation/procedural/Balance.cpp and its README.
        //  - While one foot stands more than `aheadMax` m ahead of the pelvis (along the way the
        //    body goes), the other, swinging foot goes no further ahead than `aheadMax`: the body
        //    has to come over the standing foot first (the centre of mass over its support).
        //  - A foot letting go of its hold goes from the held spot to where the clip has it,
        //    never further ahead than both (the hold's gap added to a clip foot already swinging
        //    forward kicked the leg straight out at hip height on a run start).
        struct Balance {
            bool on = true;
            float aheadMax = 0.10f; // m
            // The cap switches on and off in one frame when the other foot lands or lifts (the swinging foot was pulled back by
            // 20-35 cm at once: a crouch walk's 14 m/s foot pops). > 0: the offset the rules give follows through a critically damped
            // spring of this angular frequency (1/s); 0: at once.
            float smoothOmega = 10.0f;
            float smoothAbove = 0.15f; // m: only an offset change this big in a frame is eased (smaller ones follow the rule at once)
        } balance;
        // Held items (bug 218-34, Kees: "you don't sway the arm that is holding that ... like a
        // gimbal", "shift my weight"): a hand holdSteady() names this frame keeps the clip's
        // hand only on average, in the chest's frame: the walk's swing is filtered out (a heavier
        // item longer), the hand's turn too. The pelvis shifts against the items' mass so the
        // body's centre of mass stays over the feet. See engine/src/animation/procedural/HeldArm.cpp.
        struct Steady {
            bool on = true;
            float halfLife = 0.25f;      // s: a light item's hand follows the clip's average this slowly
            float heavyHalfLife = 0.6f;  // s: and a heavy one's
            float heavyKg = 8.0f;        // kg: heavy from here on (a sledgehammer, a full crate)
            float lightKeep = 0.25f;     // share of the walk's swing a weightless item keeps (0 at heavyKg)
            float bodyKg = 75.0f;        // kg the character weighs, for the weight shift
            float shiftMax = 0.06f;      // m the pelvis moves against the items at most
            float shiftHalfLife = 0.2f;  // s: the shift eases this fast
            float blendIn = 6.0f;        // 1/s: a hand starting or stopping to hold eases this fast
            // Turning fast (Kees 2026-11-29: "his arms flail around for no apparent reason when you turn around" at a sprint):
            // the arms are held steady the same way, weightless, from turnFrom degrees a second, fully at turnFull. The
            // swing between the sprint's and the jog's arms as the turn slows the run, whipped round with the body, settles.
            // OFF by default (turnFull <= turnFrom): at 120/300 the 180-degree reversal of the weight test flipped the right
            // arm 88 degrees in a frame (AnimationWeight.PlantedFeetStayPutOnAWalkStopTurnAndRun), for a small visible gain.
            float turnFrom = 0.0f;
            float turnFull = 0.0f;
        } steady;
        // Measure foot slide (footSlide()): costs one pass over the bones a frame.
        bool measure = false;
    };

    // What foot slide looks like over the steps measured so far (Settings::measure).
    struct SlideStats {
        int steps = 0;            // plants that ended
        double meanCm = 0.0;      // how far a planted foot travelled over the ground, on average per plant
        double worstCm = 0.0;
        double totalCm = 0.0;
    };

    // The ground under a point, world space: `from` is above it, a ray
    // goes down. False = nothing there.
    using GroundQuery = std::function<bool(const glm::vec3& from, glm::vec3& hit, glm::vec3& normal)>;

    CharacterIk() = default;
    // `rig`: the bones the pose is for (and its clips); `skinned`: the
    // same skeleton with its mesh, to fit the body's capsules to (nullptr:
    // they come from the bones' proportions).
    explicit CharacterIk(const ModelData& rig, const ModelData* skinned = nullptr);
    CharacterIk(const ModelData& rig, const ModelData* skinned, const Settings& settings);
    // True when it is set up.
    bool valid() const { return m_feet.valid() || m_arm[0].valid() || m_arm[1].valid(); }

    // This frame's contacts, world space. A hand goes to `point` (its
    // palm), the elbow leaning toward `elbowToward` if given; a foot's
    // sole goes onto `point`, lying along `normal`.
    // `rotation`: the hand's world rotation (palm down on a top, fingers
    // over an edge), within the forearm and wrist ranges; none = the clip's.
    void hand(Side side, const glm::vec3& point, const std::optional<glm::vec3>& elbowToward = std::nullopt,
              const std::optional<glm::quat>& rotation = std::nullopt);
    // The foot's contact this frame: its sole on `point`, lying along `normal` (see above).
    void foot(Side side, const glm::vec3& point, const glm::vec3& normal);
    // This frame, the hand holds something of `itemKg` kg (Settings::Steady): the arm stops
    // swinging with the walk, the hand held steady like a gimbal, the body leaning against the
    // weight. Two-handed: call it for both hands with each hand's share. A hand() contact for the
    // same hand wins (the carry code that puts the hand itself).
    void holdSteady(Side side, float itemKg);
    // This frame, the hand stays out of a box (task 122b: the hand went
    // into the lantern it picked up): `boxToWorld` the box's frame (its
    // centre and axes, world), `halfSize` its half extents. The hand's
    // skin (the wrist, the palm, the finger joints, each with its
    // thickness) may press in by `squeeze` (m), the give of skin pressed
    // on something, no further: the hand is moved out along the box's
    // nearest face and the arm solved again. Set every frame, like the
    // contacts.
    void handKeepOut(Side side, const glm::mat4& boxToWorld, const glm::vec3& halfSize, float squeeze = 0.004f);
    // After something else turned the arms (khy::PoseRateLimiter easing a
    // move): the hands out of the boxes apply() had this frame, again.
    // Returns how deep the skin was in before (m, 0 = clear).
    float guardHands(const ModelData& rig, Pose& pose, const glm::mat4& toWorld);
    // How deep a hand's skin is in a box now (m, 0 = clear; the squeeze counts as inside).
    float handDepth(const ModelData& rig, const Pose& pose, const glm::mat4& toWorld, Side side, const glm::mat4& boxToWorld,
                    const glm::vec3& halfSize) const;
    // This frame's hand contact at full weight at once, not faded in: a
    // hand that would be inside a wall goes out of it this frame (task 121).
    void handNow(Side side) { m_handW[side] = 1.0f; m_handSnap[side] = true; }
    // The arms' elbows take the clip's side where the arm hangs straight (ArmGoal::elbowFromClip): on for a hang or a climb, whose pinned
    // hands pass under the shoulders. Set every frame.
    void setElbowFromClip(bool on) { m_elbowFromClip = on; }
    // Both feet stand, whatever the clip does with them, while on the ground (a jump's wind-up: the jump clip's own crouch
    // lifted a foot 7 cm and the motion verifier saw both feet up on the ground, the jump proof 2026-11-30). Set every frame.
    void setPlantBoth(bool on) { m_plantBoth = on; }
    // A crouch the pelvis settles to (m, negative down) on the same spring as a landing's dip: a jump's load (the quarter
    // squat it springs from, gmb.io/jump). Set every frame; 0 stands.
    void setCrouch(float metres) { m_crouch = std::min(0.0f, metres); }
    // Feet without a contact stand on the ground under them (FootPlacer);
    // off in the air, where they'd reach down for the floor. Default on.
    // It fades (Settings::groundBlend); `now` switches at once, for a clip
    // that places the feet itself (a climb: a fading ground pull drags the
    // rising body down toward the floor it left).
    void feetOnGround(bool on, bool now = false) {
        m_groundWanted = on;
        if (now) m_groundW = on ? 1.0f : 0.0f;
    }

    // Poses on top of the clip. `toWorld`: the character's transform (the
    // feet at its origin); `velocity`: how the character moves (world,
    // m/s), for the lean. Clears this frame's contacts.
    void apply(const ModelData& rig, Pose& pose, const glm::mat4& toWorld, const GroundQuery& ground, const glm::vec3& velocity, float dt);
    // Forget the lean and fade state (after a teleport).
    void reset();

    // Turn order: the yaw the character should face (degrees, the angle
    // of a turn about world +Y, as glm::rotate takes it); returns the yaw
    // to draw the body (its hips) at this frame. The
    // hips trail, and apply() turns the spine, neck and head the rest of
    // the way, the head most. Call once a frame before apply(); without
    // calls (or with TurnOrder::on false) nothing twists.
    // `trail` false: the hips go straight to the yaw (climbing, hanging:
    // the body squares up to the wall at once).
    float turnTo(float facingYawDegrees, float dt, bool trail = true);
    // Touch-down after a fall, `speed` m/s downward: the pelvis dips (Settle).
    void land(float speed);

    // True when a foot is locked.
    bool footLocked(Side side) const { return m_lock[side].state == LockState::Locked; }
    // The clip has this foot down this frame (low and not swinging forward),
    // whatever the lock made of it: what khy::StanceSlideMeter is fed.
    bool clipPlanted(Side side) const { return m_lock[side].planted; }
    // Task 122i-b: whether a foot is standing, as drawn: on stairs the stair gait's (it plants the
    // feet tread by tread, not where the clip has them down), elsewhere the clip's. The meters (foot
    // slide, the gait's knees and soles) count with this: counting the clip's flags measured the
    // stair feet mid-swing as "standing" (the 122i PC run: 14-44 cm of "slide").
    // The quickest body speed the stair gait's legs can follow on the flight under the character (m/s), 0 when not on stairs.
    // (Down: none, faster than the gait follows is a jog: the clip's legs carry it, no speed lost; unless the gait steps it at
    // its own pace, StairGait::Settings::downHold.)
    float stairSpeedLimit() const { return m_stair.weight() > 0.0f && (!m_stair.goingDown() || m_stair.holdingDown()) ? m_stair.speedLimit() : 0.0f; }
    // How far the stair gait has a foot (0..1; 0 off stairs).
    float stairFootWeight(Side side) const { return m_stair.weight() > 0.0f ? m_stairFootW[side] : 0.0f; }
    // The clip's own steps a second, from its foot landings (0 until two have been seen); the stair gait takes it with StairGait::Settings::cadenceFromClip.
    float clipStepRate() const { return m_clipStepRate; }
    // Whether a foot is standing, as drawn (see above): the stair gait's on stairs, else the clip's.
    bool footDown(Side side) const { return m_stair.weight() > 0.0f && m_stairFootW[side] > 0.5f ? m_stair.foot(side).planted : m_lock[side].planted; }
    // Whether a foot is stepping from one held place to the next (not on stairs).
    bool footStepping(Side side) const { return !(m_stair.weight() > 0.0f && m_stairFootW[side] > 0.5f) && m_lock[side].state == LockState::Stepping; }
    // How much the foot lock holds a foot, 0..1.
    float footLockWeight(Side side) const { return m_lock[side].weight; }
    // Task 122i: the floor (world height) under the foot that took hold last, while that foot is
    // still held; false when neither is. The body climbing stairs rises onto it (PlayerBody).
    bool leadFloor(float& worldY) const;
    // Task 122i: the footstep planning saw a stair's riser within the last second.
    bool onStairs() const { return m_feet.onStairs() || m_stair.weight() > 0.0f; }
    // Task 122i: the stair gait. Give it, once a frame before apply(), whether the body walks on
    // the ground (not jumping, climbing, crawling or hanging) and a long ray down into the world:
    // without one it stays off.
    void setStairWalk(bool walking, StairGait::Ground ground) {
        m_stairWalking = walking;
        m_stairGround = std::move(ground);
    }
    // Where the player means to go this frame (world velocity), before apply(): the stair gait plans its steps for it
    // (StairGait::setIntent). Not given, the body's own velocity.
    void setIntent(const glm::vec3& velocity) { m_stair.setIntent(velocity); }
    // Where the drawn body's centre of mass is (world, last frame's): standing, the stair gait settles its feet round it
    // (StairGait::setCentreOfMass).
    void setCentreOfMass(const glm::vec3& com) { m_stair.setCentreOfMass(com); }
    // Kees 2026-11-30 (a heel through a stair's edge): how far up the sole's points (world, as posed) must go to rest on what is
    // under them, from a cast of their convex hull straight down from `above` metres over them (RigidWorld::castConvex); 0
    // when they are on it or over it. Given, every standing foot is lifted onto the first thing its sole touches (less
    // Settings::solePress), after the feet are placed. Not given: as before.
    using SoleCast = std::function<float(const std::vector<glm::vec3>& points, float above)>;
    // Sets (or with an empty one clears) the cast above.
    void setSoleCast(SoleCast cast) { m_soleCast = std::move(cast); }
    // The last frame's lift per foot (m, world), for the traces.
    float soleLift(Side s) const { return m_soleLift[s]; }
    // G405 r5, for the traces: the last frame's turn of each foot about one half of its sole (rad), that half (0 heel, 1 ball),
    // and how far up each half's own cast wanted it (m).
    float solePitch(Side s) const { return m_solePitch[s]; }
    int solePivot(Side s) const { return m_solePivot[s]; } // the half the turn is about: 0 heel, 1 ball
    float soleRise(Side s, int half) const { return m_soleRise[s][half & 1]; } // m one half's cast wanted it up
    // The stair gait.
    const StairGait& stairGait() const { return m_stair; }
    float stairDrop() const { return m_stairDrop; } // m the stair gait lowered the hips this frame
    // G404: the hips' stair move still being eased out after the stair gait stopped at once (a flight off the top tread), m.
    float stairLeft() const { return m_stairLeft; }
    // G404: one frame of that easing: `left` (m) halved every `halfLife` s; 0 once under 0.1 mm.
    static float stairLetGoStep(float left, float dt, float halfLife);
    float twistDegrees() const { return m_twist; }  // head ahead of the hips, degrees
    float settleDip() const { return m_dip; }        // m the pelvis is down now (Settle)
    float feetPelvisOffset() const { return m_feet.pelvisOffset(); } // m the feet layer moved the pelvis (down, for a foot on lower ground)
    float tallRaise() const { return m_tall; }       // m the pelvis was raised (+) or lowered (-) by StandTall this frame
    // How far planted feet slid (cm per step: mean, worst, total), as measured.
    const SlideStats& footSlide() const { return m_slide; }
    // Starts the slide count again (the foot lock trace too).
    void clearFootSlide() {
        m_slide = SlideStats{};
        m_lockTrace.clear();
    }
    // Where planted feet slid, by the part of the foot lock, and the worst plants (G731; measured with the slide,
    // Settings::measure). Its clock is the seconds apply() was given while measuring.
    const FootLockTrace& footLockTrace() const { return m_lockTrace; }

    // How much a hand is used.
    float handWeight(Side side) const { return m_handW[side]; }
    // How much a foot is used.
    float footWeight(Side side) const { return m_footW[side]; }
    float groundWeight() const { return m_groundW; } // feet on the ground, 0..1 (fading)
    glm::vec3 leanDegrees() const { return m_lean; } // model space: the way the chest leans, its length in degrees
    // The body's measured shape (what the arms keep out of).
    const BodyShape& bodyShape() const { return m_body; }
    // The sole of each foot, from the mesh's own faces (Kees 2026-11-30: "the bottom of the feet is just a simple plane"): the
    // vertices skinned to the foot and the bones under it (the ball, the toes) that lie within 1.5 cm of their lowest point at
    // rest. Each is kept in its own bone's space (a toe point bends with the toes); `along` is how far from heel (0) to toe (1)
    // it lies. Not valid without a skinned mesh.
    struct Sole {
        bool valid = false;
        std::vector<glm::vec3> points; // in the space of bones[k]
        std::vector<int> bones;
        std::vector<float> along;
    };
    // Foot s's sole (see above).
    const Sole& sole(Side s) const { return m_sole[s]; }
    // Where sole point k of foot s is now (model space) in a posed skeleton (poseToModel's world matrices).
    glm::vec3 solePoint(Side s, int k, const std::vector<glm::mat4>& model) const;
    // One arm's chain and ranges.
    const HumanArm& arm(Side side) const { return m_arm[side]; }
    // The settings, to change in place.
    Settings& settings() { return m_s; }
    // The settings, to read (a const body can still log them).
    const Settings& settings() const { return m_s; }

    // The settings the editor's Procedural animation page shows and a game saves (G351 EP-6), by key: "feet.maxDrop".
    struct SettingField {
        const char* key;
        float* (*number)(Settings&); // one of the three
        bool* (*flag)(Settings&);
        int* (*whole)(Settings&);
    };
    // Every saved setting, in the page's order.
    static const std::vector<SettingField>& settingFields();
    static const SettingField* settingField(const char* key); // null: no such key
    // Every field of settingFields() as a JSON object (the file <game>/animation/procedural.json).
    static std::string settingsToJson(const Settings& s);
    // Sets the fields the JSON names, keeps the rest; a key it doesn't know or a value of the wrong kind is skipped and
    // said in `why`. False: not a JSON object (`s` untouched).
    static bool settingsFromJson(const std::string& json, Settings& s, std::string* why = nullptr);

private:
    // Leans the chest with the body's smoothed acceleration (forward, back, into turns).
    void leanInto(const ModelData& rig, Pose& pose, const glm::mat4& toWorld, const glm::vec3& velocity, float dt);
    // Moves each foot that has a contact onto it (by the foot's weight), the sole along its surface.
    void plantFeet(const ModelData& rig, Pose& pose, const glm::mat4& toModel);
    // The toes lift to keep their tips out of the ground (Settings::toeBendMax), after the feet are placed.
    void bendToes(const ModelData& rig, Pose& pose, const glm::mat4& toWorld, const GroundQuery& ground, float dt);
    // Moves each hand that has a contact onto it (by the hand's weight), the arm within its ranges and out of the body.
    void placeHands(const ModelData& rig, Pose& pose, const glm::mat4& toModel);
    // Turns the spine, neck and head ahead of the hips into a turn, each its share.
    void twistUp(const ModelData& rig, Pose& pose);
    // The pelvis dips on a landing and springs back.
    void settleDown(const ModelData& rig, Pose& pose, const glm::mat4& toWorld, float dt);
    // Raises the pelvis as far as both legs still reach their ankles (or lowers it until they do), then solves the legs again.
    void standTall(const ModelData& rig, Pose& pose, const glm::mat4& toWorld, float clipPelvisY, float dt);
    void steadyShift(const ModelData& rig, Pose& pose, float dt); // HeldArm.cpp: the pelvis against the held weight
    void steadyArms(const ModelData& rig, Pose& pose, float dt);  // HeldArm.cpp: the holding arms steady
    // Scales the feet's place along the walk about the pelvis (strideScale), each leg solved to it.
    void warpStride(const ModelData& rig, Pose& pose);
    // The legs on the stair gait's feet: hips lowered until both reach, each leg solved, a standing sole flat.
    void stairLegs(const ModelData& rig, Pose& pose, const glm::mat4& toWorld, float dt);
    // G404: after the stair gait stopped at once, its last move of the hips eased out (m_stairLeft).
    void stairLetGo(const ModelData& rig, Pose& pose, float dt);
    // G404: Settings::stairDropFade, or KHY_STAIR_DROP_FADE=1/0 when set.
    bool stairDropFadeOn() const;
    void lockFeet(const ModelData& rig, Pose& pose, const glm::mat4& toWorld, const glm::vec3 clipAnkle[2], const glm::vec3 clipBall[2],
                  const glm::vec3& velocity, const GroundQuery& ground, float dt);
    // Adds how far each planted foot's ball (or ankle) moved to the slide stats.
    void measureSlide(const ModelData& rig, const Pose& pose, const glm::mat4& toWorld, const bool planted[2]);
    // A box (world) a hand's skin is pushed out of, keeping `squeeze` m inside at most.
    struct KeepOut {
        glm::mat4 toWorld{1.0f};
        glm::vec3 half{0.0f};
        float squeeze = 0.004f;
        bool set = false;
    };
    // Deepest hand skin point inside `box` (world): its depth (m, + inside) and the way out (world, unit).
    float deepest(const std::vector<glm::mat4>& model, const glm::mat4& toWorld, Side side, const KeepOut& box, glm::vec3& out) const;
    // Pushes the hand out of `box` in a few passes; returns how deep it was at first (m).
    float keepOut(const ModelData& rig, Pose& pose, const glm::mat4& toWorld, Side side, const KeepOut& box);

    Settings m_s;
    FootPlacer m_feet;
    TwoBoneChain m_leg[2];
    HumanArm m_arm[2];
    BodyShape m_body;
    Sole m_sole[2];
    SoleCast m_soleCast;
    float m_soleLift[2] = { 0.0f, 0.0f };
    float m_solePitch[2] = { 0.0f, 0.0f };
    int m_solePivot[2] = { 0, 0 }; // the half (0 heel, 1 ball) m_solePitch turns each foot about
    float m_soleRise[2][2] = { { 0.0f, 0.0f }, { 0.0f, 0.0f } }; // per foot, per half: what the cast wanted (G405 r5 trace)
    // Keeps each sole flat on what it stands on: pitches the foot about heel or ball to the ground under it.
    void soleOnTop(const ModelData& rig, Pose& pose, const glm::mat4& toWorld, float dt);
    BodyAvoidState m_avoid[2];
    int m_spine[3] = { -1, -1, -1 };
    float m_ankleRest[2] = { 0.08f, 0.08f }; // the ankle above the sole at rest
    glm::vec3 m_forward{0.0f, 0.0f, 1.0f};

    // This frame's contacts, and the last ones (a fading limb holds on to them).
    struct HandContact { glm::vec3 point{0.0f}; std::optional<glm::vec3> elbow; std::optional<glm::quat> rotation; bool set = false; };
    // One foot's contact: where its sole goes and the surface's normal.
    struct FootContact { glm::vec3 point{0.0f}, normal{0.0f, 1.0f, 0.0f}; bool set = false; };
    HandContact m_hand[2], m_lastHand[2];
    KeepOut m_keep[2], m_keepUsed[2];      // this frame's boxes, and the ones apply() used (guardHands)
    // A point of the hand's skin: a bone and the radius around it.
    struct SkinPoint { int bone = -1; float radius = 0.0f; };
    std::vector<SkinPoint> m_handSkin[2];  // the wrist, the knuckles, the finger joints
    int m_ball[2] = { -1, -1 };            // ball_l, ball_r
    float m_ballRest[2] = { 0.03f, 0.03f }; // the ball's height above the floor at rest
    float m_toeBend[2] = { 0.0f, 0.0f };    // degrees the toes are lifted now (bendToes)
    int m_toeTip[2] = { -1, -1 };           // the ball's child bone (ball_leaf_l), the toe tip, or -1: then a point past the ball
    float m_toeTipRest[2] = { 0.01f, 0.01f }; // the tip's height over the sole at rest
    FootContact m_foot[2], m_lastFoot[2];
    float m_handW[2] = { 0.0f, 0.0f }, m_footW[2] = { 0.0f, 0.0f };
    bool m_elbowFromClip = false;
    bool m_plantBoth = false; // setPlantBoth
    float m_crouch = 0.0f;    // setCrouch
    bool m_handSnap[2] = { false, false };
    bool m_groundWanted = true;
    float m_originY = 0.0f;   // the model origin's world height last frame (FootPlacer::setBodyRise)
    bool m_haveOriginY = false;
    float m_groundW = 1.0f;

    // Foot locking, per foot.
    enum class LockState : uint8_t { Free, Locked, Stepping };
    // One foot's lock: where it is held or steps from, its weight and how the step and letting go are going.
    struct Lock {
        LockState state = LockState::Free;
        glm::vec3 at{0.0f};       // world: where it is held (Locked) or steps from (Stepping)
        float clipY = 0.0f;       // the clip's ankle height (model) when it took hold: a heel lifting later lifts the held foot too
        float weight = 0.0f;
        float step = 0.0f;        // 0..1 through a step
        glm::vec3 lastClip{0.0f}; // last frame's clip ankle, world
        bool haveLast = false;
        bool planted = false;     // the clip has it planted this frame
        float glide = 0.0f;       // m/s: the clip's foot over the ground this frame (FootLock::lockInGlide)
        bool byBall = false;      // `at` is the ball of the foot (FootLock::ballPivot), not the ankle
        float wait = 0.0f;        // s the clip has wanted it up while the other foot is in the air
        float out = -1.0f;        // 0..1 through letting go (-1: not letting go)
        float outFrom = 0.0f;     // the weight when it began to let go
        glm::vec3 shift{0.0f};    // world: how far the lock moves the foot from where the clip has it
        glm::vec3 outShift{0.0f}; // `shift` when it began to let go (eases to 0)
        float outTime = 0.0f;     // s the letting go takes
        float stepDur = 0.0f;     // s the step going on takes
        bool stepBack = false;    // the step goes to stepTo (back under the body, the stand rule), not to the clip's foot
        glm::vec3 stepTo{0.0f};
        float settle = 0.0f;      // m (world, up): how far the hold has settled onto the ground under it (groundSettle)
        glm::vec3 balVel{0.0f};   // world: the speed of that offset's easing (Settings::Balance::smoothOmega)
        glm::vec3 balanced{0.0f}; // world: how far Settings::Balance moved the swinging foot last frame (a hold takes it from there)
        float yaw = 0.0f;         // degrees: the hips' yaw (turnTo) when it took hold or last stepped (FootLock::turnStep)
        bool single = false;      // this frame: on one leg's rules (the other foot is not down), set by lockFeet for standTall
        bool reachGo = false;     // G851 r2: standTall found it out of the legs' reach while the clip lifts it: let go next frame
    };
    Lock m_lock[2];
    float m_landFloor[2] = { 0.0f, 0.0f }; // world floor under each foot when it last took hold (leadFloor)
    bool m_landFloorOk[2] = { false, false };
    unsigned m_landOrder[2] = { 0, 0 }, m_landCount = 0;
    // Turn order.
    int m_neck = -1, m_head = -1, m_pelvis = -1;
    bool m_turning = false;
    float m_hipsYaw = 0.0f, m_hipsYawVel = 0.0f, m_twist = 0.0f, m_chestTwist = 0.0f, m_chestTwistVel = 0.0f;
    float m_facingRun = 0.0f, m_facingLast = 0.0f; // degrees: the facing counted on round and round, and last frame's (turnTo)
    float m_feetYaw = 0.0f;  // degrees: the held feet's yaw (their Lock::yaw), standing (TurnOrder::overFeet)
    bool m_feetYawOk = false; // a foot is held and the body stands
    float m_standTime = 0.0f; // s the body has stood (slower than FootLock::turnStepSpeed)
    float m_standLeft = 0.0f; // s the standing turn pace (TurnOrder::standingSpeed) still holds after standing
    bool m_drawnOk = false;   // last frame's drawn ankles and pelvis (world), for the stand rule (both feet ahead)
    glm::vec3 m_drawnAnkle[2] = { glm::vec3(0.0f), glm::vec3(0.0f) };
    glm::vec3 m_drawnPelvis{0.0f};
    // Settle: the pelvis dip on a spring.
    float m_dip = 0.0f, m_dipVel = 0.0f;
    // Stand tall: the raise drawn last frame, how much each foot stands, the legs' lengths.
    float m_tall = 0.0f;
    // Held items (Settings::Steady, HeldArm.cpp), per hand: this frame's weight (-1: not
    // holding), how much it holds, and the hand filtered in the chest's frame (two passes).
    struct SteadyHand {
        float kg = -1.0f;
        float heldKg = 0.0f; // the last weight held (fading out)
        float w = 0.0f;
        bool have = false;
        glm::vec3 pos[2]{};
        glm::quat rot[2]{};
    };
    SteadyHand m_steady[2];
    float m_turnRate = 0.0f;  // degrees a second the body turns (smoothed), for Steady::turnFrom
    float m_lastYaw = 0.0f;
    bool m_yawOk = false;
    glm::vec3 m_steadyShift{0.0f}; // model m: the pelvis's shift against the held weight
    float m_tallSupport = 0.0f; // model m: the supporting foot's floor over the origin (bug 218-34)
    bool m_tallFloorOk = false; // last frame's supporting floor (world y) and origin height, for the rise to follow the origin
    float m_tallFloorY = 0.0f, m_tallOriginY = 0.0f;
    bool m_haveTall = false;
    // Where the character stood at the last apply(): a jump of more than a
    // stride in one frame is a teleport, and what the IK held in the world
    // (locked feet, the lean, the hands' contacts) is let go (task 166b).
    glm::vec3 m_lastRoot{0.0f};
    bool m_haveRoot = false;
    float m_tallDown[2] = { 1.0f, 1.0f };
    float m_legLength[2] = { 0.0f, 0.0f };
    // The stair gait (task 122i).
    StairGait m_stair;
    StairGait::Ground m_stairGround;
    bool m_stairWalking = false;
    bool m_stairOnLast = false; // G404: stairLegs ran last frame
    float m_stairDropShown = 0.0f; // G404 r5: the stair drop the hips were given last frame (model m), for the dip limit under 40 fps
    float m_stairHipsWorld = 0.0f; // G404 r6: the hips' world height last stair frame (the dip limit counts the body's own move)
    bool m_stairHipsSet = false;
    float m_stairOriginWorld = 0.0f; // G851 r3: the body's world height last stair frame (going down, the hips may follow it)
    float m_stairLeft = 0.0f; // G404: m the hips were moved by the stair gait last frame, eased out after it stops (stairLetGo)
    float m_stairDrop = 0.0f, m_stairDropVel = 0.0f; // m the hips are lowered so both legs reach
    float m_stairPelvisY = 0.0f, m_stairPelvisVel = 0.0f;
    bool m_stairPelvisOk = false;
    // The clip's own step rate (landings of its feet, smoothed), for StairGait::Settings::cadenceFromClip.
    float m_clipClock = 0.0f, m_clipLastLand = -1.0f, m_clipStepRate = 0.0f;
    bool m_clipWasPlanted[2] = { false, false };
    float m_stairFootW[2] = {0.0f, 0.0f}; // per foot: the stair gait's share (changes only while that foot is in the air)
    float m_stairPelvisDown = 0.0f; // 0..1: the smoothing eased in going down
    glm::quat m_footRest[2] = { glm::quat(1, 0, 0, 0), glm::quat(1, 0, 0, 0) }; // the feet's rest turn (model space): flat
    // Foot slide measuring.
    SlideStats m_slide;
    glm::vec3 m_slideFrom[2]{}, m_slideLast[2]{};
    double m_slidePath[2] = { 0.0, 0.0 };
    // Where the slide happens (CB 12 Dec, measure only): m per lock phase (taking hold, held, letting go, no hold), since
    // the last report, and the plants in it
    double m_slidePart[4] = { 0.0, 0.0, 0.0, 0.0 };
    int m_slidePartSteps = 0;
    double m_slideSideM = 0.0; // m FootLock::sideSlack moved held spots since the last report
    float m_slideScaleSum = 0.0f;
    int m_slideScaleN = 0;
    bool m_sliding[2] = { false, false };
    FootLockTrace m_lockTrace;   // G731: the slide by lock part, plant by plant
    double m_measureClock = 0.0; // seconds of apply() while measuring: the trace's clock

    // The lean: smoothed velocity and lean (model-space degrees).
    glm::vec3 m_velocity{0.0f};
    bool m_haveVelocity = false;
    glm::vec3 m_lean{0.0f};
    glm::vec3 m_accel{0.0f}; // world, horizontal, from the smoothed velocity
};

} // namespace khy
