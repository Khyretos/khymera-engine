#pragma once

#include "khy/Animator.h"

#include <glm/glm.hpp>

#include <vector>

namespace khy {

// Inertialization: switch animations at once, and let the old motion die
// out on its own (task 121).
//
// A cross-fade plays the old pose and the new one together for the length
// of the fade and mixes them: two clips to sample, and in the middle the
// arms swim through each other, the body neither in one move nor the
// other. That is a large part of why animation looks weightless.
// Inertialization does the switch in one frame instead, and covers the
// jump with an offset: on the switch it measures how far (and how fast)
// each bone was from the new pose, and adds that difference back on top,
// shrinking it to nothing with a critically damped spring. The body keeps
// the momentum it had, then settles into the new move: snappier and
// heavier at once, and cheaper (one pose to sample, not two).
//
// Learned from (ideas only, no code copied):
//   - David Bollo, "Inertialization: High-Performance Animation
//     Transitions in Gears of War", GDC 2018 (the idea: offsets that decay,
//     the old pose is not sampled any more);
//   - Daniel Holden, "Spring-It-On: The Game Developer's Spring-Roll-Call"
//     (theorangeduck.com, 2021): the critically damped spring and its
//     half-life parameter used here, and the offset form of
//     inertialization (record the offset, decay it, add it).
// Rotations decay as a rotation vector (axis times angle) in each bone's
// parent space, translations as plain vectors; scale is left as the new
// pose has it.
//
// Pure CPU, deterministic, about a hundred floating point operations per
// bone and frame, no allocations after the first frame.
class PoseInertializer {
public:
    // Seconds for an offset to fall to half (Holden's half-life). Short is
    // snappy; long is a slow, heavy settle. 0.08-0.15 suits a person.
    float halfLife = 0.1f;

    // The next apply() starts a new transition: the offset becomes the
    // difference between the last output and that frame's new pose, and
    // its velocity the last output's velocity minus the new pose's.
    // A transition during a transition starts from where the body is.
    void transition() { m_pending = true; }
    // The pose shown last frame, for an inertializer that hasn't followed
    // the poses so far (the first switch of a player): with it the first
    // switch is covered too. Ignored once apply() has run.
    void seed(const Pose& lastShown);

    // `pose`: this frame's pose from the animation (the new state only).
    // On return: that pose plus the decaying offset. `dt` in seconds.
    void apply(Pose& pose, float dt);

    // Forget everything (a teleport, a respawn): the next pose shows as it is.
    void reset();

    // An offset is still showing (any bone further than a hundredth of a
    // degree or a tenth of a millimetre from the pose).
    bool active() const { return m_active; }
    // The largest rotation offset now, in degrees (tools, tests).
    float largestOffsetDegrees() const;

private:
    // One bone's offset still being eased out: rotation and position, with their rates.
    struct Bone {
        glm::vec3 rot{0.0f}, rotVel{0.0f};   // offset, rotation vector (radians) and its rate
        glm::vec3 pos{0.0f}, posVel{0.0f};   // offset, metres and m/s
    };
    std::vector<Bone> m_off;
    Pose m_last;                 // the last output
    std::vector<glm::vec3> m_lastRotVel, m_lastPosVel; // the output's own velocity
    Pose m_lastSource;           // last frame's input (to measure the new pose's velocity)
    bool m_haveLast = false;
    bool m_pending = false;
    bool m_fixVelocity = false;  // the frame after a switch: take out the new pose's own velocity
    bool m_active = false;
};

} // namespace khy
