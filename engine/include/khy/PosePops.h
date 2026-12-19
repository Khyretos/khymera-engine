#pragma once

#include "khy/Animator.h"

#include <cstdint>
#include <string>
#include <vector>

namespace khy {

// Finds pose pops: a bone that turns further in one frame than a body can
// (an arm that flips round, a knee that snaps the other way). Task 121
// starts here: the arm flips Kees sees can come from retargeting, from an
// IK pole that changes side or from a joint limit, and a log of the bone,
// the frame and what was playing says which, instead of a guess.
//
// It compares each bone's local rotation (relative to its parent) with
// the frame before, so a whole body turning is not a pop, only a joint
// that jumps. The limit is a speed: `maxDegreesPerSecond` (default 1500,
// 25 degrees in one frame at 60 fps; the fastest real limb, a pitcher's
// shoulder, peaks around 7000 deg/s for a moment, and normal moves stay
// well under 1000), and a turn of more than `minDegrees` in one frame is
// needed as well, so a slow frame with a long dt doesn't count.
//
// Pure CPU, one quaternion product per bone and frame.
class PosePopDetector {
public:
    // What counts as a pop (see above).
    struct Settings {
        float maxDegreesPerSecond = 1500.0f;
        float minDegrees = 20.0f;
    };
    // One pop: the frame, the bone and the degrees it turned.
    struct Pop {
        uint64_t frame = 0;
        int bone = -1;
        float degrees = 0.0f;   // how far it turned in that frame
        std::string context;    // what the caller said was playing (note())
        bool inClip = false;    // the clip itself turned the bone that fast (feed's `clip`): not made by blending or IK
    };

    PosePopDetector() = default;                                 // the default settings
    explicit PosePopDetector(const Settings& s) : m_s(s) {}       // these settings
    // The settings, to change.
    Settings& settings() { return m_s; }

    // What is playing, said by the caller before feed(); kept with each pop.
    void note(std::string context) { m_context = std::move(context); }
    // This frame's pose (local, as the Animator makes it) after every layer
    // and IK. Returns the number of bones that popped this frame. `clip`:
    // the same frame straight from the animation, before IK and the other
    // layers: a pop it has too is marked inClip (the clip's own key frames,
    // or its retargeting), one it hasn't was made after it.
    int feed(const Pose& pose, float dt, const Pose* clip = nullptr);
    // A jump on purpose (a teleport, a respawn): the next frame isn't compared.
    void skipNext() { m_have = false; }

    const std::vector<Pop>& pops() const { return m_pops; } // all so far (the last 256)
    uint64_t popCount() const { return m_count; } // every pop so far (pops() keeps only the last 256)
    uint64_t addedCount() const { return m_added; } // pops the clip didn't have (with feed's `clip`)
    uint64_t frames() const { return m_frame; }    // frames fed
    double seconds() const { return m_seconds; }   // their dt added up
    // Pops per minute of what was fed (0 before a second has gone by).
    double popsPerMinute() const { return m_seconds >= 1.0 ? double(m_count) * 60.0 / m_seconds : 0.0; }
    void clear(); // forgets every pop and frame (the settings stay)

private:
    Settings m_s;
    Pose m_last;
    bool m_have = false;
    uint64_t m_frame = 0, m_count = 0, m_added = 0;
    Pose m_lastClip;
    double m_seconds = 0.0;
    std::string m_context;
    std::vector<Pop> m_pops;
};

} // namespace khy
