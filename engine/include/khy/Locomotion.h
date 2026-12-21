#pragma once

#include "khy/Mantle.h"
#include "khy/RigidWorld.h"
#include "khy/SettingRefs.h"

#include <glm/glm.hpp>

#include <algorithm>
#include <cstdint>

namespace khy {

// Credit: learned from PointDown's character-controller, "mechanics museum" and parkour videos
// (https://www.youtube.com/@PointDown), made for Godot; the notes and which video each rule comes
// from are in docs/MOVEMENT.md. Idea only: no code was taken, and none of it is Godot's. We
// changed the rules into a layer on RigidWorld's controller (Jolt), with our own sensors.
// The movement layer on top of RigidWorld's character controller: what a
// player's inputs *mean* this frame, given where the character is.
//
// Built on the principles from PointDown's controller and parkour series
// (see docs/MOVEMENT.md for the notes and which video each rule comes from):
//
//  - Input actions are not moves. The game sends abstract actions (move,
//    fast, go up, crouch); each state translates them into a move, and the
//    translation depends on the world around the character: "go up" is a
//    vault in front of a hip-high fence, a climb in front of a ledge, and a
//    jump anywhere else.
//  - Area awareness runs once per frame, after input and before any state
//    logic, and is the only place that asks the world questions (ray casts
//    and shape tests). It is dynamic: level designers mark nothing, any
//    box/mesh with a top is vaultable or climbable. Each state asks with its
//    own sensor (a sprint looks further ahead than a walk).
//  - Floor has three tiers, not two: on the floor, a little above it (still
//    walking: snap down, no fall animation on a kerb), and in the air.
//  - Speed and direction are separate. Turning rotates the direction at a
//    limited rate and slows down in sharp turns instead of flipping the
//    velocity in one frame; a 180 turn keeps the side it started on.
//  - In the air you control a small acceleration, not the velocity, and
//    the body faces where you meant to go, not where a wall deflected you.
//  - Scripted traversal (vault, climb) moves the capsule along a path that
//    was checked for room before it started, turns the body square to the
//    obstacle during a short correction window, and hands the momentum
//    back at the end. Animations are pose providers only: no root motion
//    decides where the capsule goes.
//  - Ledges (*Ledge actions*): catching a high edge in the air without
//    pressing "go up" hangs from it. Hanging, sideways input shimmies
//    along the edge (each step re-checks the wall and the top, so the
//    character stops where the ledge ends or turns the corner with it),
//    "go up" climbs (or, pushing away from the wall, jumps back off it),
//    crouch lets go.
//  - Ledge leaps: hanging, "go up" with sideways input jumps across a
//    gap to the next edge that way (higher or lower); with input into the
//    wall and nothing to climb onto, it leaps up to an edge above. The
//    target is found and checked before the leap; the body follows an arc
//    (PointDown's ledge-leap parabola) and hangs on arrival.
//  - Wall climb: running into a wall too tall to climb straight (its top
//    up to wallClimbMaxHeight) and pressing "go up" runs up it, two steps
//    on the wall, and catches the top: a hang (a Leap whose path rises
//    and slows instead of arcing; wallClimbing() tells the animation).
//  - Hang vault: hanging from a wall too thin to stand on, "go up" pulls
//    up and vaults over it, down to the floor on the far side (a Vault;
//    hangVaulting() tells the animation).
//  - Slide: crouching while running at sprint speed (Settings::slideMinSpeed)
//    slides along the ground: a small push at the start, then friction
//    slows it (slideFriction) until it is down to slideEndSpeed, the
//    crouch is let go, it runs into something or slideMaxTime passes. The
//    capsule goes down to slideHeight while it lasts (back up where there
//    is room) and steering only bends the line a little (slideTurnRate).
//    "Go up" during a slide jumps with the slide's speed (a slide jump).
//    sliding(), slideStarted() and slideProgress() tell the animation; a
//    Ground state, so games that switch on State need nothing new.
//  - ALS mantling (Settings::traversal = TraversalStyle::Als,
//    khy/Mantle.h, docs/LOCOMOTION_ALS.md): climbs onto a top follow the
//    mantle clip's curve (low, high, or a falling catch from the air)
//    instead of the fixed path, and follow a ledge that moves. Vaults,
//    hangs, leaps and wall runs work the same in both styles.
//  - Wall run: jumping fast alongside a wall, holding the run, runs along
//    it for a moment (lighter gravity, a little rise at the start). "Go
//    up" kicks off it (wall jump; the next wall can catch you again),
//    letting go of the stick or crouch drops off, and the run ends where
//    the wall does, keeping the momentum.
//
// Pure logic on RigidWorld (no GPU), unit-tested in tests/test_locomotion.cpp.
class Locomotion {
public:
    // What the body is doing: on the ground, in the air, vaulting, climbing onto a top, hanging from an edge, leaping between edges, or running along a wall.
    enum class State : uint8_t { Ground, Air, Vault, Climb, Hang, Leap, WallRun, Ladder };
    // How a climb onto a top moves the body: the fixed path (Classic, the
    // first one; kept for games that tuned it) or ALS's clip-matched
    // mantle (Als). Every other move is the same in both.
    enum class TraversalStyle : uint8_t { Classic, Als };

    // What the game asks for this frame (from InputMap actions).
    struct Input {
        glm::vec3 move{0.0f};   // world-space wish direction, length 0..1 (y ignored)
        bool fast = false;      // sprint
        bool slow = false;      // walk
        bool crouch = false;    // crouched (the caller resizes the capsule)
        bool goUp = false;      // pressed this frame: jump / vault / climb
        bool upHeld = false;    // the jump button is down (task 241: a hold winds up a standing or a running long jump)
        // Not zero: on the ground the body keeps facing this way while it walks any way (backward pulling a barrow,
        // sideways), instead of turning to where it goes (Kees 2026-12-03, KD: "you cannot walk backwards with it").
        glm::vec3 face{0.0f};
    };

    // Task 241 (Kees 2026-11-26): a jump winds up on the ground first. Balance (the weight over the take-off foot), load the
    // knees, then spring. A tap is a skip jump (for a kerb or a small ledge: onto the back foot, push off, land on both
    // feet with the knees bent); holding while standing squats lower the longer it is held and goes higher; holding while
    // running is a running long jump, out of a gymnast's brace step. Settings::windup turns it on.
    enum class JumpKind : uint8_t { None, Skip, Standing, Long };
    // A wind-up in progress (Locomotion::windup()): what kind, how long it has lasted, how far loaded (0..1), how long
    // it takes in all (the skip's and the brace's length; a standing jump: until let go).
    struct Windup {
        JumpKind kind = JumpKind::None;
        float time = 0.0f, load = 0.0f, length = 0.0f;
        bool active() const { return kind != JumpKind::None; } // winding up now
    };

    // A state's "ray slice": how far ahead it looks and how high a top it
    // can reach (from the feet).
    struct Sensor {
        float reach = 0.7f;
        float maxHeight = 1.9f;
    };

    // How the character moves: speeds, jumping and how fast it turns.
    struct Settings {
        // Ground speeds (m/s), matched to the animations' foot speeds.
        float walkSpeed = 1.6f, runSpeed = 3.6f, sprintSpeed = 6.2f, crouchSpeed = 1.4f;
        float acceleration = 16.0f, deceleration = 20.0f;   // m/s^2
        // Turning (degrees per second). Sharper than turnSlowAngle drops
        // to turnSpeedFactor of the speed while the turn lasts.
        float turnRate = 600.0f, sprintTurnRate = 320.0f;
        float turnSlowAngle = 50.0f, turnSpeedFactor = 0.6f;
        float reverseHysteresis = 12.0f;                     // degrees around 180
        // From standing, a way more than turnOnSpotAngle off the facing turns on the spot first (at turnOnSpotRate degrees a
        // second, the feet stepping round) and walks off once within it (Kees 2026-12-01: turn about by stepping round;
        // walking off backwards the walk's legs crossed). 0 turns it off.
        float turnOnSpotAngle = 60.0f, turnOnSpotRate = 360.0f;
        // Jumping and the air.
        float jumpSpeed = 5.2f;
        float airAcceleration = 5.0f;                        // m/s^2 of steering
        float airSpeedMin = 1.6f;                            // steering cap for slow jumps
        float airTurnRate = 240.0f;
        float coyoteTime = 0.12f, jumpBuffer = 0.15f;
        // No bunny hopping: a jump taken within repeatJumpWindow of
        // landing from the last one goes up at repeatJumpFactor of that
        // one's speed (never below repeatJumpMin of jumpSpeed). Waiting
        // a moment on the ground gives a full jump again.
        float repeatJumpWindow = 0.3f, repeatJumpFactor = 0.82f, repeatJumpMin = 0.6f;
        // A weighty jump (Kees 2026-11-29: "as if it's floating"): past the top of the arc gravity is fallGravity
        // times the world's, and rising with the jump button already let go it is shortHopGravity times (a tap
        // hops lower, a hold goes the full height). The rise with the button held stays at 1, so the full jump's
        // top, and with it every vault and ledge it reaches, is unchanged. 1 and 1: plain gravity, as before.
        // After K. Pittman, "Math for Game Programmers: Building a Better Jump", GDC 2016.
        float fallGravity = 1.0f;
        float shortHopGravity = 1.0f;
        // Rising from a jump with the button held: riseGravity times the world's (1: plain). Above 1 with jumpSpeed raised by
        // sqrt(riseGravity) the jump keeps its height but spends less time in the air (CB game feel 2026-12-06: less floaty).
        float riseGravity = 1.0f;
        // Task 241: the wind-up before a jump (off: it takes off the frame "go up" is pressed, as before task 241).
        // Defaults from a person's jump: a skip's push about 0.15 s, a counter-movement squat at most half a second
        // (a deeper, longer squat adds little height: Bobbert et al., "Why is countermovement jump height greater than
        // squat jump height?", Med Sci Sports Exerc 1996), a long jumper's last stride about a fifth of a second.
        bool windup = false;
        float skipWindup = 0.15f;      // s: a tap: the weight onto the back foot and the push
        float holdAfter = 0.12f;       // s: held this long, the tap becomes a hold jump
        bool tapOnRelease = false;     // a tap takes off the moment it is let go (no skipWindup wait), as most games' jump
        // Moving at least this fast (m/s), "go up" takes off the same frame instead of winding up (a running skip
        // needs no wait, and the wait read as lag); at longJumpMinSpeed or faster that take-off is the long jump.
        // Standing (slower) it still squats first. 0: every jump winds up (task 241 as it was).
        float quickJumpSpeed = 0.0f;
        float squatTime = 0.45f;       // s: a standing hold loads fully in this long (let go to jump; at most squatHold)
        float squatHold = 1.5f;        // s: held past this, it jumps by itself
        float squatBoost = 0.3f;       // a full squat goes up this much faster (share of jumpSpeed): about 1.7x as high
        float standingSlow = 6.0f;     // m/s^2: a standing wind-up stops the feet
        float longJumpMinSpeed = 4.5f; // m/s: a hold this fast on the ground is a running long jump
        // m/s: a hold at least this fast but under longJumpMinSpeed takes off as the moving jump (a skip, the speed kept)
        // instead of the standing squat, which stopped the feet and went 1.6 m up from a run (CB G631, PC 0640e51d8, once
        // only a sprint leapt). 0: every hold under longJumpMinSpeed squats (as before).
        float squatMaxSpeed = 0.0f;
        float braceTime = 0.2f;        // s: the brace step before the long jump
        float longJumpUp = 0.8f;       // the long jump goes up at this share of jumpSpeed (lower and flatter)
        float longJumpForward = 1.2f;  // and on at the run's speed times this (at most sprintSpeed times this)
        // A charged leap (Kees 2026-12-09, CB: "you hold when you're running and holding jump, you're gonna do a leap jump, and
        // depending on how much you hold it, you're gonna jump a little further"): off (the default), a running hold is the
        // brace step above (braceTime, then off by itself); on, it loads while held, up to longChargeTime, and takes off on
        // the let-go (or at squatHold), its forward speed up to longChargeForward and its take-off up to longChargeUp more.
        bool longCharge = false;
        float longChargeTime = 0.6f;    // s held running to the full leap
        float longChargeForward = 0.5f; // share more forward speed at the full charge
        float longChargeUp = 0.25f;     // share more take-off speed up at the full charge
        float groundSnap = 0.25f;                            // the middle floor tier
        // Traversal.
        float radius = 0.3f, height = 1.8f;                  // the capsule
        Sensor walkSensor{ 0.7f, 1.9f }, sprintSensor{ 1.6f, 2.2f }, airSensor{ 0.5f, 2.1f };
        float stepHeight = 0.4f;                             // lower = the controller steps it
        float vaultMaxHeight = 1.3f, vaultMaxDepth = 1.1f, vaultClearance = 0.15f;
        // False: no vault, climb or hang (go up only jumps; no auto vault). CB: hands full with a crate (Kees 15 Dec 23:36:
        // "you have your hands full, so that means you are not able to vault").
        bool traverse = true;
        float vaultMinTime = 0.35f, vaultMaxTime = 0.8f;
        float climbTime = 0.85f;
        float correctionTime = 0.2f;                         // squaring up to the obstacle
        // Ledge hang. A mid-air grab of a top at least hangMinHeight above
        // the feet hangs (unless "go up" is held: then it climbs straight).
        float hangMinHeight = 1.5f;
        float hangReach = 2.05f;      // top above the feet while hanging (arms up)
        float hangEnterTime = 0.15f;  // pulling in to the hang position
        float shimmySpeed = 1.1f;     // m/s along the edge
        float hangTopTolerance = 0.15f; // how much the top may step while shimmying
        float dropPush = 0.8f;        // m/s away from the wall when letting go
        // Ladders (mountLadder): climbing speed along it (people climb at about 0.3-0.6 m/s), how far out from the rungs
        // the feet's capsule stands, and how long stepping off its top onto a roof takes.
        float ladderClimbSpeed = 0.5f;
        float ladderStandOff = 0.32f;
        float ladderStepOffTime = 0.9f;
        float ladderMountTime = 0.3f;
        float regrabDelay = 0.4f;     // after letting go, no grab for this long
        float cornerTime = 0.3f;      // moving around a corner of the ledge
        float jumpBackSpeed = 3.5f;   // m/s away from the wall (up: jumpSpeed * 0.8)
        // Ledge leaps (from a hang, to another edge).
        float leapReach = 2.2f;       // m sideways, from the hands to the next edge
        float leapUp = 1.3f, leapDown = 1.0f; // how much higher / lower that edge may be
        float leapOvershoot = 0.3f;   // the arc's peak above the higher end
        float leapTime = 0.45f;
        // Wall climb (run up a wall to its top, then hang).
        float wallClimbMinSpeed = 2.5f;  // m/s running into the wall
        float wallClimbMaxHeight = 4.3f; // highest top above the feet
        float wallClimbReach = 1.2f;     // wall this far past the capsule
        float wallClimbTime = 0.6f;
        // Hang vault (over a thin wall from a hang).
        float hangVaultTime = 1.0f;
        float hangVaultMaxDrop = 4.0f;   // floor on the far side, below the top
        // Wall run.
        float wallRunMinSpeed = 4.0f; // horizontal m/s to start one
        float wallRunReach = 0.45f;   // wall this far past the capsule's side
        float wallRunTime = 1.1f;     // longest run
        float wallRunGravity = 7.0f;  // m/s^2 on the wall
        float wallRunLift = 2.0f;     // m/s up as it starts
        float wallJumpSpeed = 4.5f;   // m/s away from the wall (up: jumpSpeed * 0.85)
        float wallRunCooldown = 0.35f; // before the same wall catches you again
        // Slide (crouch while sprinting). slideMinSpeed 0 turns it off.
        float slideMinSpeed = 5.0f;   // m/s on the ground to start one
        float slideBoost = 0.6f;      // m/s added as it starts
        float slideFriction = 4.0f;   // m/s^2 it slows by
        float slideEndSpeed = 1.8f;   // m/s: slower than this it ends (crouched)
        float slideMaxTime = 1.4f;    // s, longest slide
        float slideTurnRate = 50.0f;  // degrees per second of steering
        float slideHeight = 0.9f;     // the capsule while sliding (m)
        float slideCooldown = 0.5f;   // s before the next one
        // Auto vault (0 = off). Walking into something no higher than
        // autoVaultHeight above the feet, held up there for autoVaultDelay,
        // vaults over or climbs onto it without "go up" (Chaos Buddies 2026-11-26:
        // the knee-high wall left under a blast hole stopped the player).
        float autoVaultHeight = 0.0f;
        float autoVaultDelay = 0.15f; // s pushing into it first (not on a brush)
        // ALS mantling (TraversalStyle::Als).
        TraversalStyle traversal = TraversalStyle::Classic;
        std::shared_ptr<const MantleSet> mantles; // null = MantleSet::defaults()
        float mantleMaxBaseSpeed = 3.0f;          // m/s: a ledge moving faster isn't mantled (ALS: 0.1)
        // ALS style: the vault follows this clip's path, warped onto the
        // fence (khy/MotionWarp.h: "frontLedge", "backLedge", "backFloor"
        // windows). Null = Locomotion's own arc.
        std::shared_ptr<const WarpTrack> vaultWarp;
    };

    // What area awareness found in one direction.
    struct Obstacle {
        // Nothing, something low to vault over, or a top to climb onto.
        enum class Kind : uint8_t { None, Vault, Climb };
        Kind kind = Kind::None;
        glm::vec3 face{0.0f};    // hit point on the front face
        glm::vec3 normal{0.0f};  // the face's normal (points back at the character, horizontal)
        float height = 0.0f;     // top above the feet
        float depth = 0.0f;      // front to back across the top (large = a platform)
        glm::vec3 target{0.0f};  // feet at the end of the move
        RigidWorld::BodyId base = RigidWorld::kNoBody; // what the feet end up on (a moving ledge carries the mantle)
        const char* why = "";    // why it's None (debug panel, tests)
    };

    // A ladder to climb (mountLadder, Kees 2026-11-29: "a ladder to get up and reach a roof"): `base` the middle of the
    // rails at the ground, `top` the middle of the rails' top, `out` the way out of it to the climber's side
    // (horizontal; the ladder leans away from it). The rungs are rungSpacing apart from firstRung up. stepOffAt: how far
    // under the top (along it) the feet's highest rung is; pushing on from there steps off onto what the ladder leans
    // on (a roof), when there is room; 0 = no stepping off at the top. A ladder stood out 1 m for 4 m of height leans at
    // 75.5 degrees, and its rails reach 0.9 m (3 ft) over the edge it leans on (OSHA 1926.1053(b)(1) and (b)(5)(i)).
    struct Ladder {
        glm::vec3 base{0.0f};
        glm::vec3 top{0.0f, 3.0f, 0.0f};
        glm::vec3 out{0.0f, 0.0f, 1.0f};
        float rungSpacing = 0.28f; // m; OSHA 1910.23(b)(2): 25-36 cm (10-14 in)
        float firstRung = 0.28f;
        float halfWidth = 0.21f;   // m from the middle to a rail
        float stepOffAt = 0.95f;
    };

    Locomotion(RigidWorld& world, RigidWorld::CharacterId id);
    Locomotion(RigidWorld& world, RigidWorld::CharacterId id, const Settings& settings);

    // Call once per frame before RigidWorld::step().
    void update(const Input& input, float dt);
    // Lets go of whatever the hands hold: a hang, a climb or vault over a top,
    // a wall climb or a wall run ends and the character falls, pushed a little
    // off the wall (a game's barbed wire, a hit while climbing). False when it
    // was on the ground or in the air already.
    bool loseGrip();
    // Onto a ladder from where the feet are (they go onto the nearest rung height), facing it; up and down with the
    // stick toward or away from it, "go up" jumps back off, at the bottom pulling back steps off. False when the feet
    // are further than mountReach from its foot line or it is too short to climb.
    bool mountLadder(const Ladder& ladder, float mountReach = 1.2f);
    // On a ladder now (climbing, or stepping off its top).
    bool onLadder() const { return m_state == State::Ladder; }
    // The ladder climbed (valid while onLadder()).
    const Ladder& ladder() const { return m_ladder; }
    // How far up the ladder the feet are, along it (m from its base), and how fast they go (m/s, + = up).
    float ladderHeight() const { return m_ladderS; }
    float ladderSpeed() const { return m_ladderV; } // (see ladderHeight)
    // Stepping off the ladder's top onto what it leans on: 0..1 through it (-1: not stepping off).
    float ladderStepOff() const { return m_ladderExit; }
    // Respawn: cancels any vault/climb and puts the feet there, standing still.
    void teleport(const glm::vec3& feet);
    // A shove (a bounce off a wall, a knock): adds this horizontal velocity (m/s) on top of the walk, fading out over
    // about a quarter second (pushDecay). The body keeps facing where it faced: it is moved, not walked. On the
    // ground and sliding only; a climb, hang or vault ignores it.
    void push(const glm::vec3& velocity);
    // Takes the upward speed away and keeps the rest (G540): a throw up off loose rubble falls back at once, the walk or
    // run carries on at its speed. teleport() to the same spot also stops the rise, but starts the walk from standing.
    void stopRise();
    // The push velocity being applied (push()).
    glm::vec3 pushVelocity() const { return m_push; }
    // Input replay (khy/net/InputReplay.h): a copy of a Locomotion is its
    // whole state; restore() puts a copy of this one back (same world and
    // character; the character's own state is RigidWorld::characterState).
    void restore(const Locomotion& saved);
    // A body another machine moves (online): its Locomotion is not updated here, so what the body is doing comes
    // from the network instead, for the animation to read (state(), stateTime(), groundSpeed() and commandedSpeed()
    // both the shown speed, facing(), the one-frame jumped()/landed() and fallHeight()). Call it every frame in place of update().
    struct Shown {
        State state = State::Ground;
        float stateTime = 0.0f, groundSpeed = 0.0f, fallHeight = 0.0f;
        glm::vec3 facing{0.0f, 0.0f, -1.0f};
        bool jumped = false, landed = false;
    };
    // Takes what the body is doing from `s` (see Shown above).
    void show(const Shown& s);

    // What the character is doing.
    State state() const { return m_state; }
    // How long it has been doing it.
    float stateTime() const { return m_stateTime; }
    // 0..1 through a vault, climb or ledge leap.
    float traversalProgress() const;
    // Measured horizontal speed: drive the blend space with this, so the
    // legs match the ground, including in turns and against walls.
    float groundSpeed() const { return m_measuredSpeed; }
    // The speed the controller asks for (the measured one can jump on
    // stairs: the step-up moves the capsule in bursts).
    float commandedSpeed() const { return m_speed; }
    // Which way the body faces (horizontal unit vector).
    glm::vec3 facing() const { return m_facing; }
    float facingYaw() const;                   // degrees, 0 = -Z (the camera rig's convention)
    void setFacing(const glm::vec3& dir);      // first person: face the camera
    glm::vec3 facingWanted(const Input& in) const; // Input::face when set, else the way it moves
    // One-frame events for animation and sound.
    bool jumped() const { return m_jumped; }
    // Task 241: the wind-up before a jump while it lasts (on the ground; kind None otherwise), and what the last jump was.
    const Windup& windup() const { return m_windup; }
    JumpKind lastJump() const { return m_lastJump; } // the kind of the last jump taken (None before the first)
    // Jumps in a row, each landed and taken again within
    // Settings::repeatJumpWindow (0 = a fresh, full-height jump).
    int repeatJumps() const { return m_repeatJumps; }
    // Touched down this frame (after a jump, a fall or a traversal).
    bool landed() const { return m_landed; }
    // How far it fell on that landing: from the highest point in the air to the feet (m; 0 after a traversal).
    float fallHeight() const { return m_fallHeight; }
    // The obstacle the last traversal (vault, climb, hang) worked on.
    const Obstacle& lastObstacle() const { return m_obstacle; }
    // Hanging: signed shimmy speed along the edge (m/s, + = the
    // character's right), and the top edge the hands hold (world space).
    float shimmySpeed() const { return m_state == State::Hang ? m_shimmy : 0.0f; }
    // The top edge the hands hold while hanging (world).
    glm::vec3 hangEdge() const { return m_hangEdge; }
    // Wall running: which side the wall is on (+1 right, -1 left), else 0.
    float wallRunSide() const { return m_state == State::WallRun ? m_wallSide : 0.0f; }
    // Running up a wall to its top (a Leap from the ground).
    bool wallClimbing() const { return m_state == State::Leap && m_wallClimb; }
    // Over a thin wall from a hang (a Vault): pulling up until
    // hangVaultSplit of the way, then over and down.
    bool hangVaulting() const { return m_state == State::Vault && m_hangVault; }
    static constexpr float hangVaultSplit = 0.45f;
    // ALS mantling: a Climb in TraversalStyle::Als. mantle() has the type,
    // the clip, where in it to pose (clipTime) and its play rate.
    bool mantling() const { return m_state == State::Climb && m_mantle.active(); }
    // The mantle in progress (type, clip, clip time, play rate).
    const MantleMotion& mantle() const { return m_mantle; }
    // A warped vault (Settings::vaultWarp, ALS style): where in the clip
    // the body is now (seconds); pose the clip there.
    bool vaultWarping() const { return m_state == State::Vault && m_vaultWarp.active(); }
    // Where in the vault clip to pose now (seconds).
    float vaultClipTime() const { return m_vaultWarp.startTime() + traversalProgress() * m_vaultWarpLength; }
    // The warp that fits the vault clip to this obstacle.
    const MotionWarp& vaultWarp() const { return m_vaultWarp; }
    // Sliding along the ground (crouched at sprint speed; state() is Ground).
    bool sliding() const { return m_sliding; }
    // A slide began this frame (one-frame event for animation and sound).
    bool slideStarted() const { return m_slideStarted; }
    // This jump was taken out of a slide (one frame, with jumped()).
    bool slideJumped() const { return m_slideJumped; }
    // How long the slide has lasted (s).
    float slideTime() const { return m_sliding ? m_slideTime : 0.0f; }
    // How far through the longest slide it is: 0..1 of Settings::slideMaxTime.
    float slideProgress() const { return m_sliding ? std::clamp(m_slideTime / std::max(1e-3f, m_settings.slideMaxTime), 0.0f, 1.0f) : 0.0f; }
    // A ledge leap (or wall climb) in flight: from where to where (feet).
    glm::vec3 leapFrom() const { return m_start; }
    // Where the feet will be at the end of the leap.
    glm::vec3 leapTo() const { return m_hangFeet; }

    // Area awareness, one direction, with a given sensor (public for tests
    // and debug drawing).
    Obstacle probe(const glm::vec3& direction, const Sensor& sensor) const;

    // The settings, to change.
    // G876: every number and on/off of `s` by its field name with `prefix` in front ("locomotion." for a game's
    // player_tuning.json), so a game tunes its walk from data or Lua (khy/SettingRefs.h). The refs point into `s`.
    static std::vector<SettingRef> settingRefs(Settings& s, const std::string& prefix = "");
    Settings& settings() { return m_settings; }             // the walk's settings, to change
    const Settings& settings() const { return m_settings; } // (read only)

    // y = a x^2 + b x through (0,0) and (xl, yl), peaking `overshoot`
    // above yl (PointDown's ledge-leap parabola). Returns (a, b); the peak
    // lies between the two points.
    static glm::vec2 leapParabola(float xl, float yl, float overshoot);
    // Signed angle from one yaw to another in degrees (-180..180].
    static float angleBetween(float fromYaw, float toYaw);

private:
    // The slide (crouch at sprint speed): true when it handled this frame.
    bool updateSlide(const Input& in, float dt, bool grounded, bool crouchPressed);
    // On the ground: speed, turning, crouch, jump (with coyote time), a wall climb, and stepping into a traversal.
    void updateGround(const Input& in, float dt, bool grounded);
    // In the air: steering, landing, and grabs (a vault, climb, hang or wall run).
    void updateAir(const Input& in, float dt, bool grounded);
    // Moves a vault or climb along its checked path (or the mantle).
    void updateTraversal(float dt);
    // Hanging: pulls in to the edge, then shimmies, turns corners, climbs up, leaps, drops or jumps back.
    void updateHang(const Input& in, float dt);
    // Starts hanging from the edge of `o` (nothing when no hangable edge is there).
    void startHang(const Obstacle& o);
    // A mid-air grab of an edge the probe can't stand on (a thin wall's
    // top, a ledge too high to climb straight): hang from it.
    [[nodiscard]] bool tryHang(const Input& in);
    // Drops from the hang (a little push off the wall, no coyote jump).
    void letGo();
    // Jumps back off the wall from the hang.
    void jumpBack();
    // Ledge leaps: the edge to leap to from the hang, toward `side` (unit,
    // along the wall) or straight up (side = 0). False = none in reach.
    bool findLeap(const glm::vec3& side, glm::vec3& outFeet, glm::vec3& outEdge, glm::vec3& outNormal) const;
    // Leaps to the edge findLeap finds toward `side`, when there is room on the way.
    [[nodiscard]] bool tryLeap(const glm::vec3& side);
    // Moves a leap along its arc to the next edge.
    void updateLeap();
    // Wall climb from the ground; hang vault from a hang.
    [[nodiscard]] bool tryWallClimb(const Input& in);
    // From a hang on a thin wall with a floor beyond: over the top and down. False when it can't.
    [[nodiscard]] bool tryHangVault();
    // Wall run.
    [[nodiscard]] bool tryWallRun(const Input& in);
    // Runs along the wall: a wall jump, or off it when it ends, slows or the player lets go.
    void updateWallRun(const Input& in, float dt);
    // Off the wall into the air at `velocity`.
    void leaveWall(const glm::vec3& velocity, bool jumped);
    // At the end of the edge while shimmying toward `side` (unit, along
    // the wall): the hang spot around the corner, outside (the wall
    // turns away) or inside (a wall ahead). False = a real end.
    bool turnCorner(const glm::vec3& side, glm::vec3& outFeet, glm::vec3& outEdge, glm::vec3& outNormal) const;
    // Where the edge is from a hanging position `feet` (feet placed for it,
    // edge point, wall normal); false = no hangable edge there.
    bool findEdge(const glm::vec3& feet, const glm::vec3& normal, float topY, glm::vec3& outFeet, glm::vec3& outEdge,
                  glm::vec3& outNormal) const;
    // Looks where the player steers and starts a vault, climb or hang when heading into one.
    [[nodiscard]] bool tryTraversal(const Input& in, const Sensor& sensor, bool inAir);
    [[nodiscard]] bool tryAutoVault(const Input& in, float dt); // Settings::autoVaultHeight: a low obstacle walked into, no "go up"
    // Starts a vault or climb over `o` (a climb in the ALS style mantles).
    void startTraversal(State s, const Obstacle& o);
    // Starts the ALS-style mantle onto `o`'s top; false for a ledge moving too fast.
    [[nodiscard]] bool startMantle(const Obstacle& o, bool inAir, bool fromHang);
    // Moves the mantle on toward its target (which rides along with a moving ledge).
    void updateMantle(float dt);
    // Where the mantle ends now: feet and facing, moved with the ledge under it.
    void mantleTarget(glm::vec3& feet, float& yaw) const;
    // Switches to state `s` and restarts the time spent in it.
    void enter(State s);
    // Jumps off the ground, aimed where the player steers at take-off (task 241: as `kind`, loaded `load`).
    void jump(const Input& in, JumpKind kind = JumpKind::Skip, float load = 0.0f);
    // Task 241: the wind-up on the ground; true while it handled this frame (it moves the feet itself).
    bool updateWindup(const Input& in, float dt);
    // The speed the input asks for: crouch, sprint, walk or run.
    float targetSpeed(const Input& in) const;

    RigidWorld& m_world;
    RigidWorld::CharacterId m_id;
    Settings m_settings;
    State m_state = State::Ground;
    float m_stateTime = 0.0f;

    glm::vec3 m_moveDir{0.0f, 0.0f, -1.0f}; // direction of travel (unit, horizontal)
    float m_speed = 0.0f;                   // commanded ground speed
    float m_measuredSpeed = 0.0f;
    float m_climbedFor = 0.0f; // seconds since the feet last went up on the ground (a step, a slope): not a wall
    glm::vec3 m_lastFeet{0.0f};
    double m_lastSimTime = 0.0;
    bool m_haveLastFeet = false;
    float m_lastTurnSign = 1.0f;
    glm::vec3 m_facing{0.0f, 0.0f, -1.0f};
    glm::vec3 m_push{0.0f};      // push(): extra horizontal velocity, fading
    static constexpr float kPushDecay = 9.0f; // per second
    void send(RigidWorld::CharacterInput ci); // setCharacterInput with the push added (on the ground)

    float m_sinceGrounded = 0.0f, m_buffer = 0.0f;
    float m_blockedFor = 0.0f; // s walking into something without moving (auto vault)
    bool m_jumpedFromGround = false;
    float m_airEntrySpeed = 0.0f, m_airPeak = 0.0f;
    bool m_jumped = false, m_landed = false;
    bool m_inJump = false;         // airborne from jump() (not a drop, a wall jump or a ledge)
    bool m_chargedJump = false; // taken off on the let-go after a charge (squat or leap): rises at riseGravity, not shortHop
    bool m_landedFromJump = false; // the last landing ended one (repeat jumps)
    float m_sinceLanded = 0.0f;
    int m_repeatJumps = 0;
    float m_fallHeight = 0.0f;
    Windup m_windup;                      // task 241
    JumpKind m_lastJump = JumpKind::None;

    // Traversal in progress.
    Obstacle m_obstacle;
    glm::vec3 m_start{0.0f}, m_wallPoint{0.0f};
    glm::vec3 m_startFacing{0.0f, 0.0f, -1.0f};
    glm::vec2 m_arc{0.0f};                  // vault parabola (a, b)
    float m_duration = 0.0f, m_exitSpeed = 0.0f;

    // Hanging.
    glm::vec3 m_hangFeet{0.0f}, m_hangEdge{0.0f};
    float m_shimmy = 0.0f, m_regrab = 0.0f;
    float m_holdSign = 0.0f; // shimmy direction kept while the input is held (around corners)
    float m_enterTime = 0.0f; // how long the current pull-in takes

    // Ledge leap in flight (m_start -> m_hangFeet, then hang from m_hangEdge).
    glm::vec3 m_leapNormal{0.0f};
    bool m_wallClimb = false; // this leap runs up a wall from the ground
    // Slide.
    bool m_sliding = false, m_slideStarted = false, m_slideJumped = false;
    bool m_prevCrouch = false;      // crouch last frame (a slide starts on the press)
    float m_slideTime = 0.0f, m_slideCooldownLeft = 0.0f;
    float m_slideStandHeight = 0.0f; // the capsule's height before the slide
    // Ends the slide: the capsule back to its height where there is room, the cooldown starts.
    void endSlide();
    bool m_hangVault = false; // this vault starts from a hang

    // ALS mantle in progress: the target kept relative to the body it
    // stands on (a moving ledge), or in world space without one.
    MantleMotion m_mantle;
    MotionWarp m_vaultWarp;
    float m_vaultWarpLength = 0.0f; // clip seconds the warped vault plays
    RigidWorld::BodyId m_mantleBase = RigidWorld::kNoBody;
    glm::vec3 m_mantleLocal{0.0f}, m_mantleLocalIn{0.0f, 0.0f, -1.0f};

    // Ladder (mountLadder).
    Ladder m_ladder;
    float m_ladderS = 0.0f, m_ladderV = 0.0f;
    float m_ladderExit = -1.0f;       // 0..1 stepping off the top, else -1
    float m_ladderIn = 1.0f;          // 0..1 the pull onto the ladder from where it was mounted
    glm::vec3 m_ladderLand{0.0f};     // where the feet land stepping off the top
    // Climbing the ladder: up and down, off at the bottom, back off with "go up", over onto what it leans on at the top.
    void updateLadder(const Input& in, float dt);
    // Where the feet are at `s` up the ladder (the capsule kept ladderStandOff out from its rungs).
    glm::vec3 ladderFeet(float s) const;
    float ladderLength() const; // base to top along the ladder (m)

    // Wall run.
    glm::vec3 m_wallNormal{0.0f}, m_wallAlong{0.0f}, m_lastWall{0.0f};
    float m_wallSpeed = 0.0f, m_wallVy = 0.0f, m_wallSide = 0.0f, m_wallCooldown = 0.0f;
};

} // namespace khy
