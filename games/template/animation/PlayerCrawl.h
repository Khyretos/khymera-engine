#pragma once

// Task 122d: the starter player crawls on its hands and knees where a
// space is too low to crouch through (PlayerCrawl.cpp).
//
// No crawl clip comes with the engine (UAL1 has a crouch walk, no crawl),
// so the crawl is made from the crouch clip each frame:
//
//   - the trunk tips forward until it lies about level, the hips over the
//     knees and the shoulders over the hands;
//   - the four limbs walk in the order quadrupeds and crawling people use
//     (the lateral sequence: left hand, right knee, right hand, left knee),
//     three of them on the ground at any time; a limb on the ground stays
//     where it was put while the body moves over it (the gait runs on the
//     distance covered, so nothing slides);
//   - the feet lie in line with the shins, their tops on the floor;
//   - the head comes up to look where it goes;
//   - it is fitted to the space: the body's capsules (khy::BodyShape) are
//     tested against the ceiling and the walls with rays, and the body goes
//     lower (down to minHipHeight) and away from a wall until they clear.
//   - G120 part 2: flat on the belly (setFlat, the army crawl): the hips on
//     the floor, the shoulders up on the elbows, the forearms pulling ahead
//     and the opposite knee drawn up and out beside the body at the same
//     time (left forearm with right knee), the legs lying back.
//
// Pure CPU, no physics of its own: the world is seen through a ray
// function, as Gestures does. Unit-tested in tests/test_player_crawl.cpp.

#include "khy/AnimRig.h"
#include "khy/Animator.h"
#include "khy/BodyShape.h"
#include "khy/ModelAsset.h"

#include <glm/glm.hpp>

#include <algorithm>
#include <functional>
#include <vector>

namespace starter {

class Crawl {
public:
    struct Settings {
        bool on = true;
        float stride = 0.42f;        // m the body moves per full cycle of the four limbs
        float stance = 0.76f;        // share of the cycle a limb is on the ground (over 0.75: three always down)
        float handLift = 0.07f;      // m a hand lifts as it swings forward
        float kneeLift = 0.05f;      // m a knee lifts
        float hipBack = 0.24f;       // m the hips sit behind the feet's point (the capsule's middle)
        float shoulderAhead = 0.30f; // m the shoulders sit ahead of it
        float handAhead = 0.04f;     // m the hands land ahead of the shoulders
        // The shoulders' height over the floor, a share of the arm's length (task 122e: at 0.88 a hand
        // landing ahead was past the arm's reach and the elbow snapped straight, 25 degrees a frame,
        // every step: at 0.8 the elbows stay a little bent the whole cycle).
        float shoulderReach = 0.8f;
        // The still frame the crawl is made over is taken afresh until the crawl weight reaches this
        // (task 122e: by then the crouch under it has blended in; 0 takes the very first frame).
        float baseUntil = 0.5f;
        float kneeRadius = 0.05f;    // m from the knee joint to the floor
        float handRadius = 0.035f;   // m from the wrist to the floor (the palm under it)
        float headUp = 0.75f;        // 0..1: how far the head comes up to look ahead
        float minHipHeight = 0.30f;  // m: the lowest the fit may put the hips (a belly crawl)
        float margin = 0.02f;        // m kept between the body and the ceiling or a wall
        // 1/s: the crawl fades in and out at this steady rate, eased at both ends (1.2 s). Task
        // 122e: before, a fade of half a second that started at full speed: the hands went down to
        // the floor at 4.4 m/s and a knee came up at 6.3. A person takes a second or so.
        float blendRate = 0.85f;
        // G120 part 2: flat on the belly (setFlat). All in metres over the floor unless said.
        float flatRate = 0.7f;           // 1/s: down onto the belly and back up onto the knees, eased (about 1.4 s)
        float flatHipHeight = 0.13f;     // the hip joints (the pelvis on the floor)
        float flatShoulderHeight = 0.2f; // the shoulders (up on the elbows)
        float flatReach = 0.72f;         // share of the arm's length from the shoulder to the hand on the floor
        float flatKneeOut = 0.6f;        // radians: how far out to the side a knee is drawn up at its most
        float flatStride = 0.3f;         // m the body moves per full cycle lying flat
    };
    struct Ray {
        bool hit = false;
        glm::vec3 point{0.0f}, normal{0.0f, 1.0f, 0.0f};
        float distance = 0.0f;
    };
    using RayQuery = std::function<Ray(const glm::vec3& from, const glm::vec3& dir, float length)>;
    struct State {
        float weight = 0.0f;     // 0..1 how much the crawl owns the body
        float phase = 0.0f;      // 0..1 through the gait cycle
        float lowered = 0.0f;    // m the fit took off the hips for a low ceiling
        float shifted = 0.0f;    // m the fit moved the body away from a wall (signed, + right)
        float clearance = 0.0f;  // m between the body and the nearest ceiling or wall after the fit (< 0 inside)
        int down = 4;            // limbs on the ground
        float flat = 0.0f;       // 0..1 how far down flat on the belly (G120 part 2)
        bool limbDown[4] = { true, true, true, true }; // left hand, right hand, left knee, right knee
    };

    Crawl() = default;
    explicit Crawl(const khy::ModelData& rig);
    bool valid() const { return m_ok; }

    // Every frame, after the clip and the other layers (the last word on
    // the body while it crawls). `want` 1 crawls, 0 stands (eased by
    // blendRate). `toWorld` the body's transform (feet at its origin),
    // `facing` the way it goes (flat), `speed` over the ground (m/s).
    // `body` the character's capsules (CharacterIk::bodyShape) for the fit;
    // an invalid one skips it.
    void apply(const khy::ModelData& rig, khy::Pose& pose, const glm::mat4& toWorld, const glm::vec3& facing, float speed, float want,
               const khy::BodyShape& body, const RayQuery& ray, float dt);
    // Back to standing at once (a teleport).
    void reset();
    // G120 part 2: 1 lies flat on the belly while it crawls, 0 back on hands and knees (eased by flatRate). It only
    // shows while the crawl does (apply's `want`).
    void setFlat(float want) { m_flatWant = std::clamp(want, 0.0f, 1.0f); }

    const State& state() const { return m_state; }
    Settings& settings() { return m_s; }
    const Settings& settings() const { return m_s; }

    // How far the posed body is from a ceiling and walls (min over its
    // capsules, m; < 0 = inside): the fit's measure, for tests and the log.
    float clearance(const khy::ModelData& rig, const khy::Pose& pose, const glm::mat4& toWorld, const khy::BodyShape& body,
                    const RayQuery& ray, float* ceilingOver = nullptr, float* wallOver = nullptr, glm::vec3* wallPush = nullptr) const;

private:
    void posture(const khy::ModelData& rig, khy::Pose& pose, const glm::mat4& toWorld, const glm::vec3& fwd, float groundY, float drop,
                 const glm::vec3& shift, bool moving) const;

    Settings m_s;
    State m_state;
    bool m_ok = false;
    int m_pelvis = -1, m_chest = -1, m_neck = -1, m_head = -1;
    int m_ball[2] = { -1, -1 };
    int m_middle[2] = { -1, -1 }, m_index[2] = { -1, -1 }, m_pinky[2] = { -1, -1 }, m_thumb[2] = { -1, -1 }, m_thumbTip[2] = { -1, -1 };
    std::vector<int> m_fingers[2];        // index, middle, ring, pinky (01..03): laid flat on the floor
    std::vector<glm::quat> m_fingerRest[2];
    khy::TwoBoneChain m_arm[2], m_leg[2];
    float m_shoulderHalf = 0.17f, m_hipHalf = 0.09f;
    float m_thigh = 0.45f, m_shin = 0.45f, m_upperArm = 0.28f, m_forearm = 0.26f;
    float m_lowered = 0.0f;      // the fit's drop, eased
    float m_groundY = 0.0f;      // this frame's floor under the body (clearance: a roof is above it)
    glm::vec3 m_shift{0.0f};     // the fit's side shift, eased (world)
    float m_lift = 0.0f;         // swing lift, faded out when it stops
    float m_flatWant = 0.0f;     // G120 part 2: setFlat's
    float m_flatNow = 0.0f;      // this frame's eased flat share, for posture()
    khy::Pose m_base;            // task 122e: the clip's still frame the crawl is made over (taken as it begins)
    bool m_haveBase = false;
    bool m_baseHeld = false; // half in once: the still frame is kept until the crawl has faded out (task 122h)
    std::vector<glm::quat> m_rel; // task 122e: last frame's turn from the clip to the crawl, per bone (the blend's side)
    bool m_haveRel = false;
};

} // namespace starter
