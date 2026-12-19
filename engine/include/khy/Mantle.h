#pragma once

#include "khy/MotionWarp.h"

#include <glm/glm.hpp>

#include <cstdint>
#include <memory>
#include <string>
#include <vector>

namespace khy {

class AnimationSet;
struct ModelData;

// ALS-style mantling (docs/LOCOMOTION_ALS.md): climbing onto a ledge with
// the body moved in step with the mantle clip, so the hands land on the
// edge because the clip and the movement agree.
//
// Ported from ALS-Community's UALSMantleComponent (MIT, copyright 2020
// Doğa Can Yanıkoğlu & LongmireLocomotion; docs/DEPENDENCIES.md). What it
// keeps: the three mantle types, a clip per type with a position /
// correction curve and a starting offset, the low/high height mapping of
// play rate and start position, the blend from the real start onto the
// curve, and a target that follows a moving ledge. What is ours: one more
// curve channel (height progress, so a climb can go up before it goes
// in), curves baked from the clip's own pelvis path (bakeMantle) instead
// of hand-drawn Unreal curve assets, and plain data (JSON) the editor can
// load and save. Pure math, deterministic, no GPU: tests/test_mantle.cpp.

// FromHang: climbing up from a ledge hang (ours; ALS has no hang).
enum class MantleType : uint8_t { Low, High, FallingCatch, FromHang };
constexpr int kMantleTypes = 4;
const char* mantleTypeName(MantleType type); // "low", "high", "fallingCatch", "fromHang"

// One key of a mantle's curve (ALS's PositionCorrectionCurve X, Y, Z,
// plus our height channel). Times are seconds into the clip.
struct MantleKey {
    float time = 0.0f;
    float position = 0.0f;     // 0 = at the (corrected) start, 1 = at the target, sideways (ALS X)
    float xyCorrection = 0.0f; // 0 = the real start, 1 = where the clip starts, sideways (ALS Y)
    float zCorrection = 0.0f;  // the same for height (ALS Z)
    float height = -1.0f;      // height progress, 0..1; below 0 = the same as position
};

// A mantle's motion over time as keys: where the body goes and when.
struct MantleCurve {
    std::vector<MantleKey> keys; // sorted by time
    // How long the curve lasts, in seconds.
    float length() const { return keys.empty() ? 0.0f : keys.back().time; }
    // Linear between keys, clamped at both ends; `height` is filled in.
    MantleKey sample(float time) const;
};

// How the body follows a mantle clip: ALS's correction curve, or motion
// warping (khy/MotionWarp.h: the clip's path bent onto the wall and the
// top, "frontLedge" and "top" windows). bakeMantle picks Warp when the
// clip's hands and feet hold on (bakeContactPath), else the curve.
enum class MantleFollow : uint8_t { Curve, Warp };

// One mantle type: the clip and how the body follows it (ALS FALSMantleAsset).
struct MantleAsset {
    std::string clip;  // what the animation side plays (AnimPlayer::findClip); empty = none
    MantleCurve curve;
    // Where the clip starts, from the target feet: `back` metres away from
    // the wall and `down` metres below (ALS StartingOffset Y and Z).
    float back = 0.55f, down = 1.0f;
    // Tops between lowHeight and highHeight (above the feet) map the play
    // rate and the start position (seconds into the clip) between these:
    // a lower top skips the clip's first part (ALS Low/High*).
    float lowHeight = 0.5f, lowPlayRate = 1.0f, lowStartPosition = 0.5f;
    float highHeight = 1.0f, highPlayRate = 1.0f, highStartPosition = 0.0f;
    float blendIn = 0.2f; // seconds of the curve to blend from the real start onto it
    MantleFollow follow = MantleFollow::Curve;
    WarpTrack warp; // the clip's path and windows for MantleFollow::Warp (bakeMantle fills it)

    // How fast to play the mantle for a ledge of this height.
    float playRate(float height) const;
    // Where in the mantle to start for a ledge of this height.
    float startPosition(float height) const;
    // Start positions where the curve's height progress matches a top of
    // lowHeight and highHeight (1 - height / down), so the body starts at
    // its real height. Keeps a start that is already later.
    void fitStartPositions();
};

// The mantles a character has: low, high, a catch while falling and one from a hang.
struct MantleSet {
    MantleAsset low, high, fallingCatch, fromHang;
    float highFrom = 1.25f; // tops higher than this above the feet take the high mantle (ALS: 125 cm)

    // The mantle for a type.
    const MantleAsset& get(MantleType type) const;
    // The mantle for a type, to change.
    MantleAsset& get(MantleType type);
    // Hand-made curves that need no clip (UAL1's stand-ins), clip names for
    // the Universal Animation Library 2 (ClimbUp_1m, ClimbUp_2m).
    static MantleSet defaults();
    // {"highFrom": 1.25, "low": {"clip": "ClimbUp_1m", "back": 0.55, "down": 1,
    //   "lowHeight": .., "lowPlayRate": .., "lowStartPosition": .., "highHeight": ..,
    //   "highPlayRate": .., "highStartPosition": .., "blendIn": ..,
    //   "keys": [[time, position, xy, z, height], ...], "follow": "curve" or "warp",
    //   "warp": {WarpTrack's JSON}}, "high": {..}, "fallingCatch": {..}, "fromHang": {..}}
    // Missing fields keep their value; unknown fields are errors (a typo shows).
    [[nodiscard]] bool fromJson(const std::string& json, std::string* error = nullptr);
    std::string toJson() const;
};

// Which mantle a top `height` metres above the feet takes (ALS MantleCheck step 4).
// The shared defaults (what a null set means).
const MantleSet& defaultMantles();

// From a hang it is always FromHang.
MantleType chooseMantle(const MantleSet& set, float height, bool inAir, bool fromHang = false);

// The body's path through one mantle (ALS MantleStart + MantleUpdate).
// Yaw in degrees, 0 = -Z (khy::Locomotion's convention).
class MantleMotion {
public:
    struct Pose {
        glm::vec3 feet{0.0f};
        float yaw = 0.0f;
    };
    // `set` is shared, not copied: a Locomotion copy (replays, rollback)
    // stays cheap. Null = MantleSet::defaults().
    // `wallDistance`: how far from the target feet (horizontally, back
    // from the wall) the body stands with its hands on the edge; the warp
    // mode reaches it at the end of the "frontLedge" window (below 0: `back`).
    void start(std::shared_ptr<const MantleSet> set, MantleType type, float height, const glm::vec3& startFeet, float startYaw,
               const glm::vec3& targetFeet, float targetYaw, float wallDistance = -1.0f);
    // Moves the timeline on by dt (times the play rate) and returns where
    // the body is, for this frame's target (it moves with a moving ledge).
    Pose update(float dt, const glm::vec3& targetFeet, float targetYaw);
    // The pose at the current time without moving on.
    Pose pose(const glm::vec3& targetFeet, float targetYaw) const;

    // True while a mantle is playing.
    bool active() const { return m_active; }
    // True when the mantle is over.
    bool finished() const { return m_active && m_time >= m_length; }
    // Stops the mantle at once.
    void stop() { m_active = false; }
    // Which kind of mantle is playing.
    MantleType type() const { return m_type; }
    // The height of the ledge being climbed.
    float height() const { return m_height; }
    // The mantle being played.
    const MantleAsset& asset() const;
    // Seconds into the clip (start position + timeline): pose the clip here.
    float clipTime() const { return m_startPosition + m_time; }
    float playRate() const { return m_playRate; } // how fast the clip plays for this ledge's height (at least 0.05)
    // 0..1 through the timeline, and its length in real seconds.
    float progress() const { return m_length > 0.0f ? glm::clamp(m_time / m_length, 0.0f, 1.0f) : 1.0f; }
    float duration() const { return m_playRate > 0.0f ? m_length / m_playRate : m_length; } // the length at playRate
    // Warp mode: the asset follows MantleFollow::Warp and has a path.
    bool warping() const { return m_warp.active(); }

private:
    std::shared_ptr<const MantleSet> m_set;
    MantleType m_type = MantleType::Low;
    bool m_active = false;
    float m_height = 0.0f, m_playRate = 1.0f, m_startPosition = 0.0f;
    float m_time = 0.0f, m_length = 0.0f; // timeline, curve seconds
    glm::vec3 m_actual{0.0f};             // start feet - target feet
    float m_actualYaw = 0.0f;             // start yaw - target yaw
    MotionWarp m_warp;                    // in the target's frame (origin = m_actual)
};

// A mantle asset from a clip: the pelvis path through `clip` gives the
// curve (height and forward progress), `down` (how far the clip rises:
// the feet's rise when the rig has feet, else the pelvis's) and `back`
// (how far it travels in), and the warp track (the pelvis path with
// "frontLedge" and "top" windows). With makeInPlace the pelvis travel
// then comes out of the clip, since the body now carries it. Fails (and
// changes nothing) for a clip that doesn't climb (rises under 0.3 m).
struct MantleBake {
    bool ok = false;
    std::string why;
    MantleAsset asset;
    float rise = 0.0f, forward = 0.0f; // metres the pelvis travelled
    float climb = 0.0f;                 // metres the feet end up higher (asset.down)
};
// Reads a mantle out of a clip's movement; with `makeInPlace` it also removes that movement from the clip.
MantleBake bakeMantle(AnimationSet& set, const ModelData& model, int clip, int pelvisBone, bool makeInPlace = true);

} // namespace khy
