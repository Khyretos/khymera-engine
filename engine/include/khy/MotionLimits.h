#pragma once

#include "khy/AnimRig.h"
#include "khy/Animator.h"
#include "khy/ModelAsset.h"

#include <glm/glm.hpp>
#include <glm/gtc/quaternion.hpp>

#include <algorithm>
#include <cstdint>
#include <functional>
#include <string>
#include <vector>

namespace khy {

// Human limits on how fast a joint may move (task 122b).
//
// A clip is human motion: someone acted it, or an animator keyed it with
// weight in mind. The procedural layers on top of it (IK, a hand that
// reaches, arms that balance, a chest that turns in a tight hallway) are
// not: a target that jumps, a ray that finds a different wall, two layers
// that trade the same hand make a joint snap further in one frame than a
// muscle can move it. Kees: "a muscle or a person cannot move within a
// certain speed ... you don't twitch your arm 10 times before something
// happens".
//
// PoseRateLimiter limits what the layers ADD to the clip, per joint: the
// turn between the clip's local rotation and the final one (the "offset")
// may change only so fast (an angular speed) and may speed up or slow down
// only so fast (an angular acceleration). The clip's own motion goes
// through untouched (a swing of the arms, a turn of the head the actor
// made), so a fast clip stays fast; a twitch the layers make is spread over
// the frames a body would need. It brakes before it gets there (the speed
// is never more than sqrt(2 a d) for the turn d still to go), so it does
// not overshoot and swing back: a second-order rate limiter, the same idea
// as a servo's speed and acceleration limits or the "maximum velocity and
// acceleration" constraints in motion planning (Kröger & Wahl, "Online
// trajectory generation", IEEE T-RO 2010, the time-optimal case of it).
//
// Human numbers, by part (radians per second, and per second squared):
// a quick deliberate arm move peaks around 400-700 degrees/s (the fastest
// throws reach 7000 for a moment, which is a superpower here); the chest
// turns slower, the fingers faster. The defaults are calm on purpose: what
// the layers add should never be the fastest thing on screen.
//
// A superpower move (a dash, a blink, a hit that throws an arm round) asks
// for unlimited(seconds): the limits go off and come back eased in after.
// While contacts own the hands (hanging, climbing: CharacterIk holds them
// on an edge), setActive(false) relaxes the limits over relaxSeconds so the
// grip is exact; back on the ground they ease in again. Pure CPU, one
// quaternion log/exp per limited bone a frame. tests/test_motion_limits.cpp.
struct JointRate {
    float speed = 6.0f;  // rad/s
    float accel = 60.0f; // rad/s^2
};

// Keeps joints from turning faster than a human can.
class PoseRateLimiter {
public:
    // The limits for each part of the body.
    struct Settings {
        bool on = true;
        JointRate spine{3.5f, 30.0f};    // spine_01..05 (the chest turns slowly)
        JointRate neck{5.0f, 45.0f};     // neck, head
        JointRate shoulder{4.0f, 40.0f}; // clavicles
        JointRate arm{7.0f, 70.0f};      // upper arms, forearms (7 rad/s = 400 degrees/s)
        JointRate hand{9.0f, 110.0f};    // wrists
        JointRate finger{14.0f, 220.0f};
        JointRate leg{8.0f, 90.0f};      // thighs, calves, feet, toes (only with `legs`)
        // The legs are the foot contacts' (FootPlacer, foot locking): limited
        // here a planted foot would lag off its spot. Off by default; the
        // feet have their own limits in CharacterIk (FootPlacer::Settings::swingRiseSpeed).
        bool legs = false;
        float relaxSeconds = 0.25f; // limits easing off (setActive(false), unlimited) and back on
    };
    // What happened last frame, for a HUD or a log line.
    struct Stats {
        int limited = 0;           // bones the limits held back this frame
        float worstLagDeg = 0.0f;  // the most a bone was behind where the layers wanted it (degrees)
        int worstBone = -1;
    };

    // Not set up (valid() is false) until made from a rig.
    PoseRateLimiter() = default;
    // Limits for every bone of `rig`, with the default settings.
    explicit PoseRateLimiter(const ModelData& rig);
    // The same with your own settings.
    PoseRateLimiter(const ModelData& rig, const Settings& settings);
    // True when it is set up.
    bool valid() const { return !m_rate.empty(); }

    // `clip`: this frame's pose straight from the animation (before the
    // layers); `pose`: after every layer and IK, changed in place.
    void apply(const Pose& clip, Pose& pose, float dt);
    // After apply(), something moved the pose on purpose (a hand pushed out
    // of an object, CharacterIk::guardHands): this is where the bones are
    // now, so the next frame starts from them.
    void track(const Pose& clip, const Pose& pose);
    // A superpower: no limits for `seconds` (then they ease back in).
    void unlimited(float seconds) { m_free = std::max(m_free, seconds); }
    // False: the limits ease off (contacts own the hands); true: back on.
    void setActive(bool active) { m_active = active; }
    // Forget the motion so far (a teleport, the script reloading).
    void reset() { m_have = false; }

    // The counts.
    const Stats& stats() const { return m_stats; }
    // The settings, to change.
    Settings& settings() { return m_s; }
    // The settings.
    const Settings& settings() const { return m_s; }
    // The limit used for a bone (by its canonical name), for tests and tools.
    static JointRate rateFor(const std::string& canonical, const Settings& s, bool* limited = nullptr);

private:
    // Gives each bone of `rig` its limit, by its canonical name.
    void build(const ModelData& rig);

    Settings m_s;
    std::vector<JointRate> m_rate;  // per bone
    std::vector<uint8_t> m_limited; // per bone: 0 = left alone
    std::vector<glm::quat> m_offset; // the offset drawn last frame (clip^-1 * final)
    std::vector<glm::vec3> m_vel;    // its angular velocity (rad/s, in the offset's frame)
    bool m_have = false;
    bool m_active = true;
    float m_free = 0.0f;   // s left of unlimited()
    float m_scale = 1.0f;  // 1 = the limits, larger = eased off
    Stats m_stats;
};

// Measures twitching (task 122b): how fast what the layers add to the clip
// moves, per joint (walking along is not motion, and neither is the clip's
// own swing of the arms). For each watched joint
// the drawn joint's speed (m/s) and acceleration (m/s^2) past the clip's
// own: how much faster and sharper it moves than the clip moves it. A
// foot the lock holds while the clip's foot strikes the ground moves less
// sharply than the clip, not more. A twitch is a spike in both. The report gives each joint's worst and 99th percentile and
// the frames over the limits; the limits default to "never more than 5 cm
// in one frame at 60 fps, never faster than an arm can change direction".
class TwitchMeter {
public:
    // When a joint counts as twitching.
    struct Limits {
        float speed = 2.5f;  // m/s (4 cm a frame at 60 fps)
        float accel = 60.0f; // m/s^2
        // The reference (2026-11-25, Kees via the coordinator: "measure the twitch on the final bone positions relative to a
        // smoothed version of themselves"): false = the joint's motion against the clip's own (a joint may move as the
        // clip does, no faster, no sharper); true = against the joint's OWN motion smoothed over 2 x `window` + 1 frames: a
        // pop is what a joint does that its own smooth path does not (the clip is not needed, IK moves count for what they
        // are: smooth or not). It judges the frame `window` frames back, and reports it when fed.
        bool smoothed = false;
        int window = 3;      // frames each side of the frame judged (3 at 60 fps: 0.1 s)
        bool minusClip = true; // smoothed: the same deviation of the clip's joint is taken off (a foot strike is a kink in the clip itself), what is left is what the layers added
    };
    // One joint's twitch numbers: its worst and typical speed and acceleration.
    struct Joint {
        std::string name;   // canonical bone name
        float worstSpeed = 0.0f, worstAccel = 0.0f; // m/s, m/s^2
        float p99Speed = 0.0f, p99Accel = 0.0f;
        uint64_t overSpeed = 0, overAccel = 0;     // frames past the limits
        uint64_t worstFrame = 0;                    // the frame of worstAccel
        std::string worstContext;                   // what was playing then (note())
    };

    TwitchMeter() = default;
    // Watches hands, forearms, upper arms, head, chest, pelvis, calves and feet
    // (whichever the rig has, by canonical name).
    explicit TwitchMeter(const ModelData& rig);
    TwitchMeter(const ModelData& rig, const std::vector<std::string>& canonicalJoints);
    // True when it is set up.
    bool valid() const { return !m_bones.empty(); }
    // The limits, to change.
    Limits& limits() { return m_limits; }

    // Starts a new group of numbers under a label.
    void note(std::string context) { m_context = std::move(context); }
    // This frame: `clip` the animation's pose, `pose` the final one, both
    // drawn at `toWorld` (the body's place this frame). Measured in the
    // world: a foot standing on the ground while the body turns over it
    // does not move, though it moves fast in the body's own frame; the
    // clip's joints go through the same toWorld, so the body's own walk
    // and turn are the clip's motion too and do not count.
    void feed(const ModelData& rig, const Pose& clip, const Pose& pose, float dt, const glm::mat4& toWorld = glm::mat4(1.0f));
    // (Limits::smoothed: `clip` is not used.)
    void skipNext() { m_have = 0; }  // a teleport: no speed across it
    // Forgets every number measured so far; the watched joints stay.
    void clear();

    // Every watched joint, worst first (by acceleration over its limit).
    std::vector<Joint> report() const;
    // Frames fed so far.
    uint64_t frames() const { return m_frames; }
    // Frames where any joint went past a limit.
    uint64_t framesOver() const { return m_framesOver; }
    // The joints past a limit in the last frame fed ("hand_r 3.1 m/s 140 m/s^2, ..."), empty when none: for a log.
    const std::string& lastOver() const { return m_lastOver; }
    float worstSpeed() const; // over all joints, m/s
    float worstAccel() const; // m/s^2

private:
    // One watched joint: its recent positions and every speed and acceleration measured.
    struct Track {
        int bone = -1;
        glm::vec3 last{0.0f}, last2{0.0f};         // the drawn joint, world
        glm::vec3 lastClip{0.0f}, last2Clip{0.0f}; // the clip's
        std::vector<glm::vec3> hist;                // smoothed mode: the last 2 x window + 1 drawn positions
        glm::vec3 dev1{0.0f}, dev2{0.0f};           // smoothed mode: the last two deviations from the smoothed path
        std::vector<glm::vec3> histClip;            // smoothed mode with minusClip: the clip's positions
        glm::vec3 cdev1{0.0f}, cdev2{0.0f};
        int devHave = 0;
        std::vector<float> speeds, accels; // a histogram would do; a tour is a few thousand frames
        Joint j;
    };
    std::vector<int> m_bones;
    std::vector<Track> m_tracks;
    Limits m_limits;
    int m_have = 0; // frames of history (0..2)
    float m_lastDt = 0.0f;
    uint64_t m_frames = 0, m_framesOver = 0;
    std::string m_context;
    std::string m_lastOver;
};

// Stance-foot slide (task 122b, Kees: "she drags the other foot"): while
// one foot carries the body and the other swings (single support), the
// one standing must not move over the ground. Fed each frame with both
// feet's world positions as drawn and whether the CLIP has each one down
// (not what the foot lock decided: the measure must not trust the fix it
// checks). Reports per single-support phase how far the standing foot went.
class StanceSlideMeter {
public:
    // The standing foot's travel over the single-support phases measured.
    struct Result {
        int phases = 0;          // single-support phases that ended
        double meanCm = 0.0;     // standing foot's travel per phase, on average
        double worstCm = 0.0;
        double p95Cm = 0.0;
        double meanSpeedCmS = 0.0; // its speed while it stands, averaged over the phases
    };
    // footWorld: the ankle (or sole) of each foot, drawn; down: the clip has it planted.
    void feed(const glm::vec3 footWorld[2], const bool down[2], float dt);
    // A teleport: the phase going on is not counted.
    void skipNext() { m_phase = -1; }
    // The numbers so far.
    Result result() const;
    // Starts over.
    void clear() { *this = StanceSlideMeter{}; }

private:
    int m_phase = -1;          // the standing foot of the phase going on, -1 none
    glm::vec3 m_from{0.0f}, m_last{0.0f};
    double m_path = 0.0, m_time = 0.0;
    std::vector<double> m_cm, m_speed;
};

// The walk's shape (task 122c, Kees: "One does not walk with bent knees
// ... when they start walking they kind of lower themselves", "it feels like
// the character is floating"). Fed each frame with the drawn pose and which
// feet the clip has down; measures, while walking:
//  - how much lower the pelvis is over the standing sole than the idle's
//    pelvis over the floor (cm, + = lower);
//  - the standing knee's angle at mid-stance (the standing ankle within
//    5 cm of under the pelvis, along the way it walks): 180 = straight;
//  - the gap between a standing sole and the ground under it (mm, + =
//    floating, - = in it). The sole is the lowest of the ankle and the ball
//    less their rest heights (the mesh's sole at rest).
class GaitMeter {
public:
    // The walk's numbers so far.
    struct Result {
        uint64_t frames = 0;           // walking frames measured
        double pelvisLowCm = 0.0;      // mean, + = lower than the idle
        double pelvisLowWorstCm = 0.0;
        int midStances = 0;            // frames at mid-stance
        double stanceKneeDeg = 0.0;    // mean knee angle there
        double stanceKneeMinDeg = 0.0; // the most bent
        uint64_t soleFrames = 0;       // standing-foot frames
        double soleGapMm = 0.0;        // mean
        double soleGapP95Mm = 0.0;     // 95 % of standing frames float less than this
        double soleInsideWorstMm = 0.0; // the deepest a sole went in (positive)
    };
    // Ground under a world point (a ray down from `from`): the hit. False = none.
    using Ground = std::function<bool(const glm::vec3& from, glm::vec3& hit)>;
    GaitMeter() = default;
    // `idlePelvisY`: the idle's pelvis height over the floor (model space).
    GaitMeter(const ModelData& rig, float idlePelvisY);
    // True when it is set up.
    bool valid() const { return m_pelvis >= 0; }
    // `forward`: the way it walks (world, flat); `walking` false skips the frame.
    void feed(const ModelData& rig, const Pose& pose, const glm::mat4& toWorld, const bool planted[2], const glm::vec3& forward, bool walking,
              const Ground& ground);
    // The numbers so far.
    Result result() const;
    // Forgets every number measured so far; the rig's bones stay.
    void clear();
    // The last fed frame's standing soles (task 122h, to find where the gap comes from): foot
    // 0 left / 1 right, the gap (mm, + = floating), the ground hit and the knee angle (degrees).
    struct Sample { int foot = 0; float gapMm = 0.0f; glm::vec3 at{0.0f}; float kneeDeg = 0.0f; };
    // The standing soles of the last frame fed.
    const std::vector<Sample>& lastFrame() const { return m_last; }

private:
    std::vector<Sample> m_last;
    int m_pelvis = -1, m_hip[2] = { -1, -1 }, m_knee[2] = { -1, -1 }, m_ankle[2] = { -1, -1 }, m_ball[2] = { -1, -1 };
    float m_ankleRest[2] = { 0.0f, 0.0f }, m_ballRest[2] = { 0.0f, 0.0f };
    float m_idle = 0.0f;
    uint64_t m_frames = 0;
    double m_lowSum = 0.0, m_lowWorst = 0.0, m_kneeSum = 0.0, m_kneeMin = 180.0, m_insideWorst = 0.0;
    int m_mid = 0;
    std::vector<float> m_gaps;
};

// How fast a walk cycle's standing foot goes back under the body (m/s): the
// speed over the ground this clip walks at when its feet do not slide
// (task 122b). In-place loops carry the body nowhere, so a mixer that plays
// one at a speed it was not made for slides the feet: a Walk_Loop with a
// 1.3 m/s stride blended at 1.6 m/s drags each standing foot 30 cm/s after
// the body. Samples `clip` at 120 Hz; for each foot (ball, else ankle) the
// frames it is within 2 cm of its lowest count as standing, and the median
// of their speeds back is the answer. 0 when the clip does not walk (an
// idle, a jump: no foot moves back steadily).
float clipStrideSpeed(const ModelData& rig, const AnimationSet& set, int clip);

// A retargeted character's hands and feet where the source's are (task
// 122b). PoseRetarget copies each joint's turn: on a body with other
// proportions (a Synty character's shorter legs and longer arms on the
// engine's mannequin) the same turns put the feet and hands somewhere
// else, so a foot the mannequin holds still on the sand slides on the
// character, and a hand on a lantern's handle goes into the lantern. After
// PoseRetarget::apply, each limb of the target (thigh-calf-foot,
// upperarm-lowerarm-hand) is solved so its end lands where the source's
// end is (in the target's space through the retarget's placement), the end
// keeping the turn the retarget gave it, the knee and elbow bending the
// way they already do. A limb that cannot reach straightens toward it.
class RetargetPins {
public:
    // Which ends are pinned and how far.
    struct Settings {
        bool feet = true, hands = true;
        float weight = 1.0f; // 0 = the plain retarget, 1 = ends exactly on the source's
    };
    RetargetPins() = default;
    // `placement`: PoseRetarget::placement() (the target drawn at source * placement).
    RetargetPins(const ModelData& source, const ModelData& target, const glm::mat4& placement);
    // True when it is set up.
    bool valid() const { return m_count > 0; }
    // After retarget.apply(sourceLocals, targetLocals): the target's limbs to the source's ends.
    void apply(const ModelData& source, const std::vector<glm::mat4>& sourceLocals, const ModelData& target, std::vector<glm::mat4>& targetLocals) const;
    // Its settings, to read or change.
    Settings& settings() { return m_s; }
    // The largest distance a pinned end was from the source's before (m, target space), last apply().
    float lastGap() const { return m_lastGap; }

private:
    // One limb: the source's and the target's chain, and whether it is a leg.
    struct Limb {
        TwoBoneChain source, target;
        bool foot = false;
    };
    Settings m_s;
    Limb m_limb[4];
    int m_count = 0;
    glm::mat4 m_toTarget{1.0f}; // source model space -> target model space
    mutable float m_lastGap = 0.0f;
};

} // namespace khy
