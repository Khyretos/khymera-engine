#pragma once

#include "khy/Animator.h"
#include "khy/CharacterIk.h"
#include "khy/ModelAsset.h"
#include "khy/ProceduralAnim.h"

#include <glm/glm.hpp>

#include <algorithm>
#include <cmath>
#include <functional>
#include <optional>

namespace starter {

// The player's procedural actions (task 122): the things a body does on
// top of its walk that no clip can know about, because they depend on
// what is around it.
//
//   - reach: a hand goes out to a point (a bell, a branch, a wall) and
//     comes back; the chest turns a little toward it and the head looks;
//   - pick up: the knees bend and the back leans until the hand reaches
//     the thing on the ground, it is taken (PlayerBody::hold carries it
//     on), and the body stands up again;
//   - squeeze: between two walls closer than the shoulders want, the
//     upper body turns sideways and the arms tuck in;
//   - balance: on a wall top or a beam with a drop on both sides, the
//     arms go out and sway, the steps get careful;
//   - slope: the upper body leans into a hill going up, a little back
//     going down;
//   - wall touch: walking close by a wall, the near hand brushes it;
//   - look: the head turns to what the hand goes for (or a point the game
//     names).
//
// Each one has a switch and its numbers in Settings, so a game can turn
// any off or make it stronger (Lua: player.gestures{...}). It poses after
// the clip and before khy::CharacterIk (which it hands its hand targets
// to), so feet stay on the ground: a lowered pelvis bends the knees.
// Pure CPU, no physics of its own: the world is seen through a ray
// function. Unit-tested in tests/test_player_gestures.cpp.
class Gestures {
public:
    struct Settings {
        bool reach = true, pickUp = true, squeeze = true, balance = true, slope = true, wallTouch = true, look = true;
        float reachSeconds = 0.4f;      // out to the point (the same back)
        float pickBendSeconds = 0.7f;   // down to the thing on the ground
        float pickRiseSeconds = 0.6f;   // back up with it
        float pickBack = 38.0f;         // degrees the back bends forward at the bottom
        float squeezeStart = 1.05f;     // m between the walls where the shoulders start to turn
        float squeezeFull = 0.7f;       // m where they are turned all the way
        float squeezeTurn = 62.0f;      // degrees the upper body turns, all the way
        float balanceArms = 1.0f;       // 0 none .. 1 arms straight out at the sides
        float balanceSway = 1.0f;       // how much they sway (0 still)
        float balanceDrop = 0.45f;      // m down beside the feet that counts as a drop
        float balanceSide = 0.45f;      // m out from the feet where it looks for one
        float slopeLean = 0.5f;         // degrees of lean per degree of slope (up; half of it back, down)
        float slopeMaxLean = 12.0f;     // degrees, at most
        float wallTouchReach = 0.62f;   // m from the shoulder to a wall a hand brushes
        float lookWeight = 0.85f;       // how far the head turns to what it looks at (0..1)
        // How much of a reach holds while a swing clip plays on the arms (PlayerBody::strike): 0 the clip (and its
        // editor fixes, editor_animation.json) wins, 1 the reach wins. A reach with its own weight ignores it.
        float reachOverStrike = 0.35f;
        // G516 (KD's trailer drawbar, BUILD 1bad4bd02: both hands 0.15-0.25 m short of a bar at hip height ahead): a reach
        // lower and further than the arms get from the shoulders bends the back toward it, up to this many degrees, and
        // past what the back gives, the knees a little (up to 0.2 m). 0: the body stays upright and the arms only reach.
        float reachBend = 35.0f;
        bool headLayer = true;          // turn the head here (LookAt); off when the body's khy::Gaze does it from focus() (task 122d)
        // Task 122b: a hand sent somewhere stops at what is in the way
        // (a ray from the shoulder), and its skin stays out of that surface
        // (CharacterIk::handKeepOut). True lets hands through (a ghost).
        bool handsThroughThings = false;
        float grabReach = 0.025f;       // m: the hand this close to its grip takes the thing
        float grabWait = 0.6f;          // s at the bottom at most, waiting for the hand
    };
    // What the body is doing now, for a HUD, a test or a log line.
    struct State {
        float squeeze = 0.0f;   // 0..1
        float balance = 0.0f;   // 0..1
        float slope = 0.0f;     // degrees, + uphill ahead
        float lean = 0.0f;      // degrees the slope layer leans (+ forward)
        float wallTouch[2] = { 0.0f, 0.0f }; // per hand, 0..1
        float reach = 0.0f;     // 0..1 (the reaching hand out)
        float crouch = 0.0f;    // 0..1 (picking up)
        float reachBow = 0.0f;  // degrees the back bends for a reach the arms can't make upright (G516)
        float reachDrop = 0.0f; // m the pelvis dips for that reach, after the bend (G516; the body's stand-tall IK keeps it)
        float reachMiss = 0.0f; // m the drawn hand of a low reach was off its point last frame (G516 r6; 0: none)
        bool picking = false;   // a pick-up is on
        bool locked = false;    // the feet should stay put (picking up)
        // A hand is on what it touches (the bottom of a pick-up, a box to
        // stay out of): touch guides it there, not the speed limits (the
        // limiter's straight path would go through the thing and the guard
        // would push it back every frame, task 122b).
        bool handOnContact = false;
    };
    struct Ray {
        bool hit = false;
        glm::vec3 point{0.0f}, normal{0.0f, 1.0f, 0.0f};
        float distance = 0.0f;
    };
    using RayQuery = std::function<Ray(const glm::vec3& from, const glm::vec3& dir, float length)>;
    // Called once when the hand reaches the thing being picked up (where
    // the hand is, world space): the game takes it out of the world and
    // into the hand (PlayerBody::hold).
    using OnGrab = std::function<void(const glm::vec3& hand)>;
    // How the hand takes a thing (task 122b): where the hand bone goes and
    // how it is turned to hold it (world; from the thing's own grip,
    // khy::Equipment::handFor), and the thing's body as a box the hand must
    // stay out of (only the handle is held: before, the hand went to the
    // middle of the lantern and into it).
    struct Grab {
        glm::vec3 hand{0.0f};
        std::optional<glm::quat> rotation;   // world
        std::optional<glm::mat4> box;        // the body's frame (centre and axes, world)
        glm::vec3 boxHalf{0.0f};
        float squeeze = 0.004f;              // m the skin may press into it
    };

    Gestures() = default;
    explicit Gestures(const khy::ModelData& rig);
    bool valid() const { return m_pelvis >= 0 && m_handBone[0] >= 0 && m_handBone[1] >= 0; }

    // A hand to `point` (world) for `holdSeconds`, then back. hand: 0
    // left, 1 right, -1 the one on that side. False when off or the rig has no arms.
    // weight 0..1: how much of the reach shows over the clip (an IK weight); below 0: settings().reachOverStrike while
    // a swing plays, else all of it.
    // `palm` (world, optional): the way the palm faces at the point (into a wall: minus its normal), the hand turned flat to
    // it (CB's slap: the palm flat on the wall); `fingers` the way the fingers point along it (default: on along the arm).
    bool reach(const glm::vec3& point, int hand = -1, float holdSeconds = 0.6f, float weight = -1.0f,
               const std::optional<glm::vec3>& palm = std::nullopt, const std::optional<glm::vec3>& fingers = std::nullopt);
    // The body with the last reach of that hand (0 left, 1 right; call it right after reach()): twistDeg turns the chest
    // about up (+ to the left; NAN: the reach's own turn toward the point, up to 30 degrees), leanDeg leans it back (+) or
    // forward (-), both shown by the reach's weight; easeSeconds is how long it takes to get there from nothing (below 0:
    // Settings::reachSeconds). CB's slap (Kees 15 Dec 22:17): the chest far back for the wind-up, round into the hit.
    void shapeReach(int hand, float twistDeg, float leanDeg, float easeSeconds);
    // How much a swing clip shows on the arms now (0..1; the body sets it every frame before apply).
    void setStriking(float w) { m_strikeW = std::clamp(w, 0.0f, 1.0f); }
    // The game placed both hands this frame (PlayerBody::hand: a barrow's grips): no gesture takes one (the body sets it
    // every frame before apply).
    void setHandsPlaced(bool on) { m_handsPlaced = on; }
    // Bend down to `point` (world, on or near the ground) with the right
    // hand; `onGrab` runs when the hand is there. False when off, busy picking, or out of reach later (it gives up).
    bool pickUp(const glm::vec3& point, OnGrab onGrab);
    // The same with the hand's grip and the thing's body known (task 122b).
    // The bend waits at the bottom until the drawn hand is on the grip
    // (reportHand), at most grabWait seconds.
    bool pickUp(const glm::vec3& point, const Grab& grab, OnGrab onGrab);
    // After the pose is final (IK, limits): where hand `hand` is drawn (world).
    void reportHand(int hand, const glm::vec3& drawn) { m_drawnHand[hand & 1] = drawn; m_haveDrawnHand[hand & 1] = true; }
    // Where hand `hand` (0 left, 1 right) was drawn last frame (world), nullopt before the first frame.
    std::optional<glm::vec3> drawnHand(int hand) const {
        return m_haveDrawnHand[hand & 1] ? std::optional<glm::vec3>(m_drawnHand[hand & 1]) : std::nullopt;
    }
    // How far the right hand was from its grip when it took the thing (m), -1 before any.
    float grabGap() const { return m_grabGap; }
    // The head looks at `point` (world) until look(nullopt).
    void look(const std::optional<glm::vec3>& point) { m_lookAt = point; }
    // What the body means to look at this frame (world): the thing it
    // picks up, the point it reaches for, else what look() set. The
    // intention's look (task 122d): PlayerBody's khy::Gaze turns the eyes to it.
    const std::optional<glm::vec3>& focus() const { return m_focus; }
    // Stop everything at once (a teleport, the script reloading).
    void reset();

    // Every frame: after the clip's pose, before CharacterIk::apply.
    // `toWorld` the body's transform (feet at its origin), `facing` the
    // way it faces (flat), `speed` over the ground (m/s), `onGround` it
    // stands (not climbing, hanging or in the air), `heldRight` the right
    // hand carries something (the reach and touch use the left then).
    void apply(const khy::ModelData& rig, khy::Pose& pose, const glm::mat4& toWorld, const glm::vec3& facing, float speed, bool onGround,
               bool heldRight, khy::CharacterIk& ik, const RayQuery& ray, float dt);

    const State& state() const { return m_state; }
    Settings& settings() { return m_s; }
    const Settings& settings() const { return m_s; }

private:
    void sense(const glm::vec3& feet, const glm::vec3& fwd, const glm::vec3& right, bool onGround, const RayQuery& ray, float dt);
    void turnSpine(const khy::ModelData& rig, khy::Pose& pose, const glm::quat& modelDelta) const;

    Settings m_s;
    int m_pelvis = -1, m_spine[3] = { -1, -1, -1 }, m_handBone[2] = { -1, -1 }, m_shoulder[2] = { -1, -1 };
    float m_shoulderHeight = 1.4f, m_armLength = 0.6f;
    khy::LookAt m_head;
    State m_state;
    std::optional<glm::vec3> m_lookAt;
    std::optional<glm::vec3> m_focus;
    float m_time = 0.0f;

    // The reaches: one per hand (G516: a drawbar or a pole held in both hands is two reaches a frame; with one slot the
    // second call took the first one's place and only one hand ever held). Where, which hand, how far through (seconds).
    struct Reach {
        glm::vec3 point{0.0f};
        int hand = 1;         // -1 until apply() picks the side it is on
        float hold = 0.0f, t = 0.0f;
        float weight = -1.0f; // below 0: the default (reachOverStrike under a swing)
        float twist = NAN, lean = 0.0f, ease = -1.0f; // shapeReach(): the chest's turn and lean, s to get there
        std::optional<glm::vec3> palm, fingers; // reach(): the hand turned flat to `palm`
        bool on = false;
        bool picked = false;  // asked for no hand: apply() picked it (a later such reach goes on in the same slot)
    } m_reach[2];
    // G516: the bend and knee dip a low, far reach has now, grown from the shortfall the last frame measured
    // (shoulders to points, past the arm) until the hands get there; eased back once the reach ends.
    float m_reachBowNow = 0.0f, m_reachDropNow = 0.0f; // degrees, m
    float m_reachShort = -1.0f;                         // m past the arm's reach last frame (below 0: in reach)
    // The hands' palm and fingers in the hand bone's space (khy::makeHandRig, as Equipment measures them): reach's palm turn.
    glm::vec3 m_palmLocal[2]{ glm::vec3(0.0f, 0.0f, 1.0f), glm::vec3(0.0f, 0.0f, 1.0f) };
    glm::vec3 m_fingersLocal[2]{ glm::vec3(0.0f, 1.0f, 0.0f), glm::vec3(0.0f, 1.0f, 0.0f) };
    bool m_palmKnown[2] = { false, false };
    float m_strikeW = 0.0f;
    bool m_handsPlaced = false;
    // The pick-up: down (bend), grab, up (rise).
    struct Pick {
        glm::vec3 point{0.0f};
        OnGrab onGrab;
        float t = 0.0f, waited = 0.0f;
        bool on = false, grabbed = false;
        std::optional<Grab> grab;
    } m_pick;
    glm::vec3 m_drawnHand[2]{};
    bool m_haveDrawnHand[2] = { false, false };
    float m_grabGap = -1.0f;
    // Smoothed layer weights (0..1) and the slope lean.
    float m_squeezeW = 0.0f, m_balanceW = 0.0f, m_touchW[2] = { 0.0f, 0.0f }, m_lean = 0.0f;
    glm::vec3 m_touchPoint[2]{};  // where each hand brushes the wall (world)
    glm::vec3 m_touchNormal[2]{};
    float m_slope = 0.0f;
};

} // namespace starter
