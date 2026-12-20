#pragma once

#include <glm/glm.hpp>

#include <algorithm>

#include <functional>
#include <vector>

namespace khy {

// ---------------------------------------------------------------------
// Stair gait (task 122i): on stairs the feet are stepped tread by tread,
// not where a flat-ground walk clip happens to put them.
//
// Kees: "the legs will go each on one step ... Depending on the velocity,
// you either step 2 times on the same step, or you step next step over ...
// one leg forward, and it shouldn't stop parallel with your other leg ...
// some kind of point indicating the tip of the foot ... if it hits a wall
// it tries to go over it within the limits of the leg and the knee; if it
// cannot go over it, it will continue with the step."
//
// The walk clip's own steps (0.8 m at a walk, a fixed cadence) land
// anywhere on 0.4 m treads: the 122h trace had feet side by side, steps
// back down, and toes 20 cm inside a riser. Here, after Johansen 2009
// ("Automated Semi-Procedural Animation for Character Locomotion", ch. 5:
// footsteps are planned when the foot lifts, the swing follows a flight
// path to them) and the leg cycles of runevision's LocomotionSystem
// (learnt from, nothing copied; MPL-2.0):
//   - the ground along the walk is cut into treads at every riser;
//   - only one foot is in the air at a time, the one behind; it goes to
//     the tread `n` past the standing foot: 1 at a walk (the legs pass
//     each other), 2 when the pace takes more than a tread a step at
//     `cadence` steps a second (a tread skipped, running), and below
//     stepToSpeed the feet meet on each tread (the lead foot one up, the
//     other beside it);
//   - a landing must be within maxReach of the leg from where the hip will
//     be; a tread out of reach is not taken: one nearer is;
//   - the swing's flight path rises first and travels after, its peak
//     clearing every edge between the two treads by `clearance` (the
//     toe, ball and heel are looked at all along the path), and in flight
//     the toe probe keeps the sole over the ground under it: a foot that
//     would touch a riser is lifted over it, never put into it;
//   - a step is taken when, at the swing's speed, it lands with the body
//     half a step behind it: the swing lasts swingShare of the time the
//     body takes to cover that step.
// World space, no skeleton: CharacterIk turns its feet into the legs (and
// the hips over them). Pure CPU; tests/test_stair_gait.cpp.
class StairGait {
public:
    struct Settings {
        bool on = true;
        float riserMin = 0.05f;   // m: a rise from here is a stair's riser (under it, a slope's bump)
        float riserMax = 0.35f;   // m: higher is a wall, not a step
        // Bug 218-34: a flight is at least this many risers in a row, the treads between them no deeper than
        // maxTread (m). One riser on its own (a kerb, a doorstep) is walked over by the plain foot placement.
        int minRisers = 2;
        float maxTread = 1.0f;
        float clearance = 0.05f;  // m the sole stays over every edge it passes
        float ankleHeight = 0.08f; // m: the ankle over the sole (the rig's; CharacterIk sets it)
        float heelBack = 0.07f;   // m from the ankle back to the heel's end
        float toeFront = 0.18f;   // m from the ankle to the toe tip (the rig's)
        float margin = 0.03f;     // m kept off a tread's edges at both ends of the foot
        float halfWidth = 0.1f;   // m from the walk's middle line to each ankle
        float legLength = 0.85f;  // m, hip to ankle, straight (the rig's)
        float hipHeight = 0.9f;   // m the hips are over the floor when standing (the rig's)
        float maxReach = 0.96f;   // share of legLength a landing may need from the hip
        float stepCrouch = 0.12f; // m the hips may go down for a step (more is a lunge: a nearer tread instead)
        bool cadenceFromClip = false; // CharacterIk: the steps a second are the clip's own (its foot landings), not `cadence`
        float maxCadence = 3.4f;  // the most steps a second a person takes on stairs (speedLimit)
        float maxCadenceSingle = 4.4f; // up a flight one tread a step (maxStepRise), the most steps a second: short quick steps (speedLimit)
        // Up a flight the pace is held to this share of what the top cadence would allow (2026-12-01): since the capsule
        // keeps its speed over each step's edge (RigidWorld constantFloorSpeed) it really runs at the limit, and at the
        // full cadence the feet fell behind (the run up squatted to 0.29 of standing); at 0.85 no squat frame, at 0.72 the
        // run up after a turn squats again (stairs proof, three paces side by side).
        float upPaceShare = 0.85f;
        // ... but a walk is never held back (Kees: no speed lost on stairs): the limit stays at least this, or the top
        // cadence's if that is lower (MotionSuite stairs-8, a steep flight at 1 m/s, kept only 91% at the share alone).
        float upPaceFloor = 1.2f; // m/s
        // The body ahead of its feet (Kees 2026-11-29, the stairs proof: off the foot of the flight at a run the body sped up to
        // the run's 2.8 m/s while both feet were still 0.9 m back on the last treads, the hips 44 cm down to reach them): while the
        // front foot too is more than catchUpLag of the leg's length behind the body, speedLimit() is at most catchUpSpeed.
        float catchUpLag = 0.5f;
        // The body leads the steps (Kees 2026-11-29: "the body shift and weight determine the step, not the legs"): a step is
        // due once the body's capture point (where it would have to stand to stop: speed x sqrt(hip height / g), Pratt et al.
        // 2006) reaches captureMargin m short of the standing foot.
        // Negative: the capture point past the standing foot. At 0.05 m short of it the step came early enough to sit the hips
        // down walking up from standing (8 hard frames in the motion suite, a balance loss on the walk up); at -0.3 the motion
        // tests pass and the stairs proof has 868 squat frames (927 before the rework).
        float captureMargin = -0.3f;
        float catchUpSpeed = 0.8f; // m/s
        float maxCadenceDown = 2.5f; // the most steps a second the gait follows down stairs, a tread a step; faster is a jog (the clip's legs). At 3.4 the feet fell 0.5 m behind the body (walk16 film: the trailing foot flicked to hip height)
        // m/s: down a flight, a body coming in no faster than this is stepped tread by tread and held to the gait's pace (speedLimit:
        // maxCadenceDown a tread a step) instead of jogged on the clip's legs. 0 = every pace past the gait's is a jog (before G405).
        // G405 (KD base_steps trace, 8352c710c): on 0.32 m treads the gait's pace is 0.8 m/s, under every pace a player has (walk 1.6,
        // the controller's stair floor 1.1), so the stairs down were always the clip's legs: the swing foot level over the treads, the
        // trailing one held on the tread above, up to 0.44 m over the body's floor. KHY_STAIR_DOWN_HOLD=<m/s> overrides it (0: before).
        float downHold = 0.0f;
        // m a step may rise at most going up: two treads a step only where two risers are no higher (2026-11-29, Kees on
        // the starter's 25 cm risers: two at a time was a 50 cm lunge, the hips low behind the front foot, "it doesn't look
        // for the balance"). A person runs up 17 cm stairs two at a time (34 cm), steep ones one at a time.
        float maxStepRise = 0.4f;
        float maxTwoTreads = 0.65f; // m: two treads a step up only where the two together are no deeper (else one: no lunges)
        float startAccel = 4.0f;  // m/s^2 the body is taken to speed up at, for where a landing foot reaches from (from rest: 1 m/s in 0.25 s)
        float cadence = 2.6f;     // steps a second up or down stairs: a step covers as many treads as that pace needs (1 or 2)
        float stepToSpeed = 0.35f; // m/s: under it both feet stand on each tread
        float swingShare = 0.8f;  // the swing lasts this share of the body's time over the step
        float minSwing = 0.22f, maxSwing = 0.7f; // s
        float maxFootSpeed = 4.5f; // m/s a foot covers along the walk in its swing, at most
        float flatStep = 0.5f;    // m: a step's length on ground with no riser in it (the floors at the ends)
        float maxFlatStep = 0.6f; // m: and at most this long, however fast the body comes in (longer steps crouch the hips)
        int maxJogRisers = 2;     // up: a jog onto a rise of at most this many risers is run with the clip's legs, a longer flight is stepped
        float jogTopFloor = 0.6f; // m: a tread at least this deep ends a rise (the floor on top of it)
        float lookBehind = 1.2f, lookAhead = 2.4f; // m of ground sampled along the walk
        float sample = 0.02f;     // m between ground samples
        int coarseEvery = 5;      // off the stairs, every this many samples first: flat ground under them is one tread (1: every sample)
        float enterWithin = 2.0f; // m: a riser this far ahead (or under the feet) starts the stair gait
        float blendIn = 8.0f, blendOut = 3.0f; // 1/s
        // The foot behind rolls up onto its ball as the body goes on over it (the push-off): its
        // heel up to this far (m), the ankle kept within pushReach of the leg from the hip.
        float heelLift = 0.08f;
        float pushReach = 0.95f;
        float ballLength = 0.13f; // m from the ankle to the ball along the foot (the rig's)
        float runBody = 1.3f;     // m/s: faster, the body is carried up through each swing (bodyFloor), not after it
        float quickSteps = 1.0f;  // m/s: faster, no pause on both feet between steps (quicker swings over runBody)
    };
    // A ray straight down from `top` (world) for `length` m: the first walkable ground it hits.
    using Ground = std::function<bool(const glm::vec3& top, float length, glm::vec3& hit)>;

    // One foot: where the ankle is and how it moves.
    struct Foot {
        glm::vec3 at{0.0f};     // world: where the ankle is (planted, or in flight)
        bool planted = true;
        float t = 0.0f;         // 0..1 through the swing
        float duration = 0.4f;  // s
        float planSpeed = 0.5f; // m/s: the body's pace the swing time was planned for (a body that speeds up during the swing shortens it)
        glm::vec3 from{0.0f}, to{0.0f};
        float peak = 0.0f;      // world y the flight's ankle clears the edges at
        float floor = 0.0f;     // world y of the floor it stands on (planted) or will land on
        unsigned landed = 0;    // when it last landed (a running count)
        float heel = 0.0f;      // m the heel is up (planted, rolled onto the ball: Settings::heelLift)
        float liftHeel = 0.0f;  // the heel's height as the swing began (the foot unrolls from it)
        bool overSteps = false; // a long swing (over 2+ treads, running): it follows the steps up, not up first
        float landDrop = 0.0f;  // m the foot is still over its tread after landing (set down eased, not in one frame)
        float probeLift = 0.0f; // m the toe probe has the foot lifted over its planned flight now (eased, never a jump)
    };
    // Counts of steps and skipped treads.
    struct Stats {
        int steps = 0;           // swings started
        int skipped = 0;         // steps that skipped a tread
        int stepTo = 0;          // steps onto the standing foot's tread
        int nearer = 0;          // a farther tread was out of reach: a nearer one taken
        int toeLifts = 0;        // frames the toe probe lifted a foot over the ground under it
        float worstToeLift = 0.0f; // m, the most in one frame
    };

    StairGait() = default;
    explicit StairGait(const Settings& s) : m_s(s) {} // with these settings
    // The settings, to change.
    Settings& settings() { return m_s; }
    // The settings.
    const Settings& settings() const { return m_s; }

    // Once a frame on the ground. `body`: the character's feet point
    // (world, the capsule's bottom), `velocity` its velocity, `facing`
    // which way it faces; `ankles`: where the ankles are drawn now (world,
    // left then right): the stair gait starts from them. `grounded` false
    // (a jump, a fall, a climb) hands the feet back at once.
    void update(const glm::vec3& body, const glm::vec3& velocity, const glm::vec3& facing, const glm::vec3 ankles[2], bool grounded,
                const Ground& ground, float dt);
    void reset();
    // Where the player means to go this frame (world velocity: the stick's direction times the pace asked for), before
    // update(). The steps are planned for it (the legs lead, the body follows); zero = from the body's own velocity.
    void setIntent(const glm::vec3& velocity) { m_intent = velocity; }
    // Where the drawn body's centre of mass is (world), when the game knows it (PlayerBody::measureBalance): standing, a body
    // whose centre of mass is not between its feet along the walk steps the foot furthest from it to the other side of it.
    // Not given, the body point (the capsule) stands for it.
    void setCentreOfMass(const glm::vec3& com) { m_com = com; m_hasCom = true; }

    // 0 = the walk clip's feet, 1 = the stair gait's (eased in and out).
    float weight() const { return m_weight; }
    // The quickest body speed (m/s) the legs can follow on these stairs (steps a second x the treads a step x the tread's depth); 0 when
    // not known. A game's controller keeps the body under it: faster than the feet can step, the legs stretch past their range.
    bool lagging() const { return m_lagging; } // the feet more than catchUpLag behind the body (speedLimit is catchUpSpeed at most)
    // The walk's speed limit on the stairs: lower while the feet catch up.
    float speedLimit() const { return m_lagging ? (m_speedLimit > 0.0f ? std::min(m_speedLimit, m_s.catchUpSpeed) : m_s.catchUpSpeed) : m_speedLimit; }
    // Treads a step going up a flight with risers this high: 2 where two risers stay within maxStepRise, else 1.
    int treadsUp(float riser) const { return riser > 0.0f && 2.0f * riser > m_s.maxStepRise + 1e-3f ? 1 : 2; }
    // True while a jog down has the stair gait stand aside (the clip's legs and the foot probes carry it).
    bool jogging() const { return m_jog; }
    // Down a flight stepped by the gait at its own pace (Settings::downHold): the controller holds the body to speedLimit.
    bool holdingDown() const { return m_down && m_active && !m_jog && downHold() > 0.0f; }
    // Settings::downHold, or KHY_STAIR_DOWN_HOLD when set.
    float downHold() const;
    // G172 r2: a let-go after a turn about mid-flight fades fast (false with KHY_STAIR_TURN_LETGO=0: blendOut, as before).
    static bool turnLetGoOn();
    bool active() const { return m_active; }
    // Handing the feet back to the clip (off the stairs, a jump, switched off).
    bool fadingOut() const { return m_fadingOut; }
    // The share of the feet still the gait's (CharacterIk, per foot): fading out never goes under it
    // while the body moves on, so no standing foot is mixed with the clip's moving one.
    void holdWeight(float w) { m_hold = w; }
    // The stairs go down ahead (the next riser along the walk is a drop).
    bool goingDown() const { return m_down; }
    const Foot& foot(int i) const { return m_foot[i & 1]; } // foot 0 or 1 (other numbers wrap)
    // The floor (world y) under the foot that landed last, both planted or not.
    float leadFloor() const;
    // The floor the body is drawn over: up stairs the lead foot's (it rises after the foot lands);
    // down them eased from the standing foot's to the lower landing through the swing.
    float bodyFloor() const;
    // 0..1: how far the foot in the air is through its swing; -1 = both down.
    int swinging() const;
    const Stats& stats() const { return m_stats; }
    // The last step taken: which foot, onto which tread (index in treads()), where along the walk
    // (m from the body), the standing foot's place, the swing's length (s). For traces and tests.
    struct Plan {
        int foot = -1, tread = -1, frontTread = -1, wanted = 0;
        float s = 0.0f, frontS = 0.0f, footS = 0.0f, duration = 0.0f, peak = 0.0f;
        bool forced = false;
    };
    // The last plan for the steps.
    const Plan& lastPlan() const { return m_plan; }

    // The ground along the walk cut into treads (exposed for tests and the trace).
    struct Tread {
        float s0 = 0.0f, s1 = 0.0f; // m along the walk from the origin
        float y = 0.0f;             // world height
    };
    // The treads found.
    const std::vector<Tread>& treads() const { return m_treads; }
    // The last profile saw flat ground from its coarse samples alone (Settings::coarseEvery).
    bool coarseProfile() const { return m_coarse; }

private:
    // The ground along the walk, sampled and cut into treads where it jumps.
    void profile(const glm::vec3& origin, const glm::vec3& dir, const Ground& ground);
    int treadAt(float s) const; // the tread s m along the walk is on (the last past the end; -1 with none)
    // heelShare: how far back toward the heel's end the heel sample is (0.7: 30% in from it; 1: the heel's end)
    float floorUnder(const glm::vec3& ankle, const glm::vec3& dir, const Ground& ground, bool* ok, float heelShare = 0.7f) const;
    // Plans foot i's next step onto a tread and takes it if it lands with the body half a step behind.
    bool planStep(int i, float speed, bool force = false);

    Settings m_s;
    Foot m_foot[2];
    float m_speedLimit = 0.0f;
    bool m_lagging = false; // the feet behind the body by more than catchUpLag (speedLimit)
    float m_flightDepth = 0.3f;        // m: the tread depth of the flight ahead
    bool m_jog = false; // a jog down: the clip's legs carry the flight
    glm::vec3 m_jogDir{ 0.0f, 0.0f, -1.0f }; // which way the walk went when the jog began
    float m_sinceTurn = 1.0f;                 // s since the walk turned about
    // G172 r2: the gait let go mid-flight because the walk turned about into a jog down (the clip's legs): it fades out at the
    // turned-over rate, not blendOut (KHY_STAIR_TURN_LETGO=0 = before).
    bool m_turnLetGo = false;
    float m_weight = 0.0f;
    bool m_active = false;
    bool m_down = false;
    bool m_fadingOut = false;
    float m_hold = 0.0f, m_stillFor = 0.0f;
    glm::vec3 m_dir{0.0f, 0.0f, -1.0f}; // the walk's direction (horizontal unit)
    glm::vec3 m_origin{0.0f};           // where along-the-walk distances are measured from
    float m_speed = 0.0f;               // the pace along the walk the steps are planned for (body or intent), smoothed
    float m_bodySpeed = 0.0f;           // the body's own pace along the walk now (where a landing foot must reach from)
    float m_bodyStillFor = 0.0f;        // s the body has stood (its own pace under 5 cm/s)
    bool m_settleUnder = false; // the settle step in progress goes to m_settleAt (planStep, k = 0 only)
    float m_settleAt = 0.0f;    // m along the walk from the body where it lands
    glm::vec3 m_com{0.0f};
    bool m_hasCom = false;
    glm::vec3 m_intent{0.0f};           // setIntent
    glm::vec3 m_lastFacing{ 0.0f, 0.0f, -1.0f }; // the facing last frame, and how fast it turns (degrees a second, eased):
    float m_turnRate = 0.0f;                     // a turn on the spot facing the stairs does not start the gait
    bool m_haveFacing = false;
    float m_sinceLanding = 1.0f;        // s since a foot last landed
    unsigned m_landings = 0;
    int m_lastStepper = -1;
    std::vector<Tread> m_treads;
    std::vector<float> m_h;
    std::vector<char> m_hOk;
    bool m_coarse = false; // the last profile was the coarse one (flat ground)
    Stats m_stats;
    Plan m_plan;
};

} // namespace khy
