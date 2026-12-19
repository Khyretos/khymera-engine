#pragma once
// Credit: idea only (a product feature, no code taken): Unreal Engine's Motion Warping and its Game Animation Sample (Epic Games).
// The bend curves' slopes (MotionWarp.cpp monotoneSlopes): Fritsch and Carlson 1980, "Monotone Piecewise Cubic Interpolation",
// with the harmonic-mean slopes of Fritsch and Butland 1984; learned from, written anew.

#include <glm/glm.hpp>

#include <cstdint>
#include <memory>
#include <string>
#include <vector>

namespace khy {

class AnimationSet;
struct ModelData;

// Motion warping (docs/LOCOMOTION_ALS.md): the body follows the clip's own
// path, bent so it passes through targets in the world. One vault clip
// then fits fences of any height and depth and any run-up distance, and
// the hands still land on the edge because the clip's timing is kept.
//
// The idea is Unreal's Motion Warping as its Game Animation Sample uses
// it (windows in the clip that end on named targets); the code is ours.
// The path is worked out per axis in the move's frame (right, up,
// forward): the clip's own movement (the up axis scaled by `heightScale`,
// so a clip made for a 1.1 m fence clears a 0.6 m or a 1.3 m one with the
// same shape) plus a correction that is 0 at the start and, at the end of
// each window, exactly what takes the body to that window's target. The
// correction changes only inside windows and is a smooth monotone curve
// (no overshoot, no stop at a target unless the clip stops there).
//
// Pure math, deterministic, no GPU: tests/test_motion_warp.cpp.

// Which axes a target pins (the others keep the clip's movement).
enum WarpAxis : uint8_t { WarpRight = 1, WarpUp = 2, WarpForward = 4, WarpAll = 7 };

// One window. `target` names what it ends on: the vault uses
// "frontLedge" (hands land on the near edge), "backLedge" (the body is
// past the far edge), "backFloor" (feet land).
struct WarpWindow {
    std::string target;
    float start = 0.0f, end = 0.0f; // clip seconds
};

// A hand or foot holding on to something through part of a clip (the
// edge, the floor it left, the top it lands on). `offset`: where it is
// from the body (the clip's frame) when the contact starts.
enum WarpLimb : uint8_t { WarpHandL, WarpHandR, WarpFootL, WarpFootR };
// One such hold: which limb (WarpLimb), when, and where from the body.
struct WarpContact {
    uint8_t limb = WarpHandL;
    float start = 0.0f, end = 0.0f; // clip seconds
    glm::vec3 offset{0.0f};
};

// A clip's path for warping: where the body (the feet, following the
// pelvis) is through the clip, in the clip's own frame (x right, y up,
// z forward, metres from frame 0), and its windows. Plain data the
// editor can load, show on a timeline and save.
struct WarpTrack {
    std::string clip;
    float sampleRate = 30.0f;
    std::vector<glm::vec3> path; // path[0] = (0, 0, 0)
    std::vector<WarpWindow> windows; // sorted by start, not overlapping
    // The obstacle height the clip was made for (a vault: where the
    // planted hand is), 0 = not known. heightScale = real / this.
    float obstacleHeight = 0.0f;
    std::vector<WarpContact> contacts; // bakeContactPath; the runtime pins these limbs (contact IK)

    // How long the track lasts.
    float duration() const { return path.size() > 1 ? static_cast<float>(path.size() - 1) / sampleRate : 0.0f; }
    // Linear between samples, clamped.
    glm::vec3 at(float time) const;
    const WarpWindow* window(const std::string& target) const; // the window aimed at `target`, or null
    // The first contact of `limb` that holds at `time`, or null.
    const WarpContact* contactAt(uint8_t limb, float time) const;
    // The highest point of the path (metres above frame 0).
    float peak() const;

    // {"clip": "SafetyVault", "sampleRate": 30, "obstacleHeight": 1.1,
    //  "path": [[x, y, z], ...],
    //  "windows": [{"target": "frontLedge", "start": 0, "end": 0.16}, ...],
    //  "contacts": [{"limb": "handL", "start": 0, "end": 0.5, "offset": [x, y, z]}, ...]}
    // Missing fields keep their value, unknown ones are errors (a typo
    // shows), windows come out sorted.
    [[nodiscard]] bool fromJson(const std::string& json, std::string* error = nullptr);
    std::string toJson() const; // the same format back
};

// The path of `bone` (the pelvis) through `clip` as a WarpTrack with no
// windows: its travel from frame 0, in the model's frame (modelForward is
// +z). Read it before a clip's travel is taken out. Empty when the bone
// or the clip is missing.
WarpTrack bakeWarpTrack(const AnimationSet& set, const ModelData& model, int clip, int bone);

// The body's path from the clip's contacts (what makes a climb sit on the
// world instead of sinking into it or stepping on air): a hand is on the
// edge while it stays at `edgeY` (clip height, metres above where the
// clip starts) and hardly moves up or down; a foot is on the floor while
// it stays at `floorY`, on the top while it stays at `topY` (after a hand
// held the edge). While limbs hold on, the body moves so they stay where
// they took hold; up, the body's origin is the floor under the feet (from
// where they start to where they end), so only that rise is the body's:
// take exactly track.at(t).y out of the pelvis (AnimationSet::moveBone)
// and the played clip's feet stand on the origin at the end.
// `limbs`: hand_l, hand_r, foot_l, foot_r bones (-1 = none). Replaces
// track.path (and contacts); read the clip before anything comes out.
// False when no limb ever holds on (the path is left alone).
[[nodiscard]] bool bakeContactPath(WarpTrack& track, const AnimationSet& set, const ModelData& model, int clip, int pelvis, const int limbs[4],
                     float floorY, float topY, float edgeY);

// Vault windows for a track nobody has set any for, from its own path:
// frontLedge ends where the body is halfway up, backLedge where it is
// halfway down again, backFloor where it is back down. With the hands
// (handL/handR >= 0) also the obstacle height: where the planted hand
// (the one that moves least) is while the body goes over. False (and
// `track` unchanged) when the path doesn't rise and fall like a vault.
bool findVaultWindows(WarpTrack& track, const AnimationSet* set = nullptr, const ModelData* model = nullptr, int clip = -1, int handL = -1,
                      int handR = -1);

// A named world position for one move, and the axes it pins.
struct WarpTarget {
    std::string name;
    glm::vec3 position{0.0f};
    uint8_t axes = WarpAll;
};

// The body's path through one warped move.
class MotionWarp {
public:
    // `startFeet` where the body is, `yaw` the move's direction (degrees,
    // 0 = -Z, khy::Locomotion's convention), `targets` by window name (a
    // window without its target bends nothing). The clip starts at
    // `startTime` (seconds), which is where the body is now.
    void start(std::shared_ptr<const WarpTrack> track, const glm::vec3& startFeet, float yaw, const std::vector<WarpTarget>& targets,
               float heightScale = 1.0f, float startTime = 0.0f);
    // Feet at clip time `time` (world).
    glm::vec3 at(float time) const;
    float startTime() const { return m_startTime; }                              // clip seconds it started at
    float duration() const { return m_track ? m_track->duration() : 0.0f; }      // the track's length (s)
    bool active() const { return m_track != nullptr; }                           // started and not stopped
    void stop() { m_track.reset(); }                                             // ends the move
    const WarpTrack* track() const { return m_track.get(); }                     // the track playing, or null
    float heightScale() const { return m_scale; }                                // real obstacle height / the clip's

private:
    // A point of a bend curve: its time, value and slope there.
    struct Knot {
        float time = 0.0f, value = 0.0f, slope = 0.0f;
    };
    glm::vec3 local(float time) const; // move frame, from the start
    std::shared_ptr<const WarpTrack> m_track;
    glm::vec3 m_origin{0.0f};
    glm::vec3 m_right{1, 0, 0}, m_forward{0, 0, -1};
    glm::vec3 m_clipStart{0.0f};
    float m_startTime = 0.0f, m_scale = 1.0f;
    std::vector<Knot> m_knots[3]; // per axis: the correction
};

} // namespace khy
