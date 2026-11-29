#pragma once

#include "khy/AnimEvents.h"
#include "khy/Index.h"
#include "khy/ModelAsset.h"

#include <glm/glm.hpp>
#include <glm/gtc/quaternion.hpp>

#include <functional>
#include <memory>
#include <string>
#include <utility>
#include <vector>

namespace khy {

// Credit: idea only (product features, no code taken): blend spaces and a crossfading state machine as
// in Unreal Engine's AnimGraph and Unity's Animator. Rotations are blended by spherical linear
// interpolation (Shoemake 1985, "Animating Rotation with Quaternion Curves", SIGGRAPH 1985).
// Character animation on the CPU: sampling, blending, 1D blend spaces and a
// crossfading state machine — the part of Unreal's AnimGraph / Unity's
// Animator that every game needs first. Pure data (no GPU), unit-tested;
// the result goes into ModelModule::boneLocals().
//
// Poses are per-bone translation / rotation / scale, not matrices:
// rotations must be interpolated as rotations (slerp), which blending
// matrices directly gets wrong (they shrink halfway between two poses).

// A bone's position, turn and scale.
struct BoneTRS {
    glm::vec3 t{0.0f};
    glm::quat r{1.0f, 0.0f, 0.0f, 0.0f};
    glm::vec3 s{1.0f};
};
using Pose = std::vector<BoneTRS>;

class PackedClip;
struct ClipLayer;
struct LimitLayer;
struct AnimCompressionOptions;
struct AnimCompressionStats;

void blendPoses(const Pose& a, const Pose& b, float weight, Pose& out); // weight 0 = a, 1 = b
// A pose's bones as local matrices (translate * rotate * scale), resized to fit.
void poseToLocals(const Pose& pose, std::vector<glm::mat4>& locals);

// A model's clips converted once to TRS frames (decomposing matrices every
// frame would cost more than the blending itself).
class AnimationSet {
public:
    AnimationSet() = default;
    // Reads the model's rest pose and turns each of its clips into TRS frames.
    explicit AnimationSet(const ModelData& model);

    // How many bones there are.
    size_t boneCount() const { return m_rest.size(); }
    // How many clips there are.
    size_t clipCount() const { return m_clips.size(); }
    // First clip whose name contains `part` (e.g. "Walk_Loop"), or -1.
    int find(const std::string& part) const;
    // A clip's name (as exported, e.g. "Walk_Loop").
    const std::string& clipName(int clip) const { return m_clips[static_cast<size_t>(clip)].name; }
    // A clip's length in seconds (trimmed, when a clip layer trims it).
    float duration(int clip) const { return m_clips[static_cast<size_t>(clip)].duration; }
    // The bones at rest, as TRS.
    const Pose& restPose() const { return m_rest; }
    // Pose at `time` seconds (wrapped when looping, clamped otherwise).
    void sample(int clip, float time, bool loop, Pose& out) const;

    // Clip edits (khy/AnimEdits.h, applyAnimEdits): a layer over one clip
    // (a trim, bone fixes; null takes it off) and the joint limits held
    // over every clip. sample() lays them on; duration() is then the
    // trimmed length, and sample's time runs from the trim's start.
    void setClipLayer(int clip, std::shared_ptr<const ClipLayer> layer);
    // The layer laid over `clip`, or null.
    const ClipLayer* clipLayer(int clip) const;
    // The joint limits held over every clip (null takes them off).
    void setLimitLayer(std::shared_ptr<const LimitLayer> layer) { m_limits = std::move(layer); }
    // Those limits, or null.
    const LimitLayer* limitLayer() const { return m_limits.get(); }
    // A clip's frames per second (30 when the file gives none).
    float sampleRate(int clip) const { return m_clips[toIndex(clip)].sampleRate; }
    float fullDuration(int clip) const { return m_clips[toIndex(clip)].fullDuration; } // as authored, before a trim
    // Which of them sample() lays on: All (as the game plays it), NoLimits
    // (the trim and fixes: what the checker measures), None (the clip as
    // authored: no trim either, `time` on its own timeline).
    enum class Layers { All, NoLimits, None };
    // sample() with only `layers` laid on.
    void sample(int clip, float time, bool loop, Pose& out, Layers layers) const;

    // Root motion (Unreal's "root motion from animation", as data): the
    // horizontal travel of `bone` (the root, or the pelvis for clips made
    // in place-less style) moves out of every clip into a track, so the
    // clip plays in place and the game decides where the capsule goes.
    // `model` gives the bone's parents (assumed not animated).
    void extractRootMotion(const ModelData& model, int bone);
    // Vertical travel (a climb or vault authored in place: the pelvis goes
    // up and over, then the clip snaps back) moves out of the clips whose
    // name contains `clipPart`, so a controller that moves the capsule up
    // doesn't lift the body twice. Returns how many clips it changed.
    int removeLift(const ModelData& model, int bone, const std::string& clipPart);
    // Every axis of `bone`'s travel since frame 0 comes out of one clip (a
    // mantle the body now carries, khy/Mantle.h). Parents are posed per
    // frame, so travel on an animated root (root-motion exports) works.
    bool removeTravel(const ModelData& model, int bone, int clip);
    // `bone` moved by `delta` (model space) in every frame of one clip:
    // lines up clips exported with different root heights (a hang clip's
    // hands where the game holds the edge).
    bool offsetBone(const ModelData& model, int bone, int clip, const glm::vec3& delta);
    // Each frame's model-space position of `bone` replaced by
    // to(at, start, time), `start` being frame 0's and `time` the frame's
    // seconds. What the two above are made of.
    bool moveBone(const ModelData& model, int bone, int clip,
                  const std::function<glm::vec3(const glm::vec3& at, const glm::vec3& start, float time)>& to);
    // Model-space position of `bone` through `clip` at `samples` evenly
    // spaced times (the first at 0, the last at the end), parents posed.
    std::vector<glm::vec3> boneTrack(const ModelData& model, int bone, int clip, int samples) const;
    // Whether extractRootMotion() set a root bone.
    bool hasRootMotion() const { return m_rootBone >= 0; }
    // Adds `model`'s clips from index `first` on (ModelModule::addAnimations:
    // a retargeted library, mirrored clips) to this set, so players already
    // playing it can play them too. Root motion and packing apply to them
    // the way they did to the others. Returns how many were added.
    size_t appendClips(const ModelData& model, size_t first);

    // Packs every clip (khy/AnimCompress.h): translation, rotation and scale
    // tracks with only the keys the curve needs, 16 bits each. The frames
    // are freed; sample() plays the packed clip within the tolerance. Root
    // motion and lift removal still work: they unpack the clips they edit.
    // Returns how many clips were packed; `stats` adds up their sizes.
    size_t compress(const AnimCompressionOptions& options, AnimCompressionStats* stats = nullptr);
    // Whether compress() packed `clip` (false for a clip that isn't there).
    bool isPacked(int clip) const { return clip >= 0 && clip < static_cast<int>(m_clips.size()) && m_clips[static_cast<size_t>(clip)].packed != nullptr; }
    // Model-space travel between two clip times (seconds, unwrapped:
    // a looping clip adds a whole cycle's travel per wrap).
    glm::vec3 rootTravel(int clip, float from, float to, bool loop) const;

private:
    // One clip: its frames (or packed tracks), lengths, layer and root travel.
    struct Clip {
        std::string name;
        float duration = 0.0f, sampleRate = 30.0f; // duration: trimmed by the layer, if it has one
        float fullDuration = 0.0f;    // as authored
        std::vector<Pose> frames;     // empty once the clip is packed
        std::shared_ptr<const ClipLayer> layer;
        std::shared_ptr<const PackedClip> packed;
        std::vector<glm::vec3> root; // travel since frame 0, per frame (root motion)
    };
    static void unpack(Clip& c); // back to frames, to edit them
    static void sampleFrames(const Clip& c, float time, bool loop, Pose& out); // as authored
    // A clip from the file's animation: frames decomposed to TRS, 30 per second when it gives no rate.
    static Clip makeClip(const ModelAnimation& a);
    void takeRootMotion(const ModelData& model, Clip& c) const; // m_rootBone's travel into c.root
    glm::vec3 rootAt(const Clip& c, float time) const; // time within [0, duration]
    std::vector<Clip> m_clips;
    Pose m_rest;
    int m_rootBone = -1;
    std::shared_ptr<const AnimCompressionOptions> m_packOptions; // set by compress(): appendClips packs too
    std::shared_ptr<const LimitLayer> m_limits;
};

// Task 175b: a swing's strike in `clip`: the time (seconds from its start)
// at which `bone` (the weapon hand) is furthest forward (khy::modelForward)
// while it moves at least a third as fast as its fastest, so the stance
// before and after doesn't count: where the blade is in front of the
// swinger, in what it hits. `relativeTo` (the bone an upper-body layer's
// mask starts under, e.g. pelvis) measures the hand as that layer plays it:
// riding the base pose's hips, taken here as the rest pose's. -1 when the
// bone or the clip isn't there or the bone never moves. Samples at 120 per
// second, speed smoothed over three.
float boneStrikeAt(const AnimationSet& set, const ModelData& model, int bone, int clip, int relativeTo = -1);
// The end of a strike's wind-up: the time before boneStrikeAt where `bone` is furthest back (along the model's
// forward), measured as boneStrikeAt does. A charged strike holds its pose between 0 and here (khy/ChargedStrike.h).
// 0 when the bone never goes back before the strike (a jab from the guard); -1 as boneStrikeAt.
float boneWindUpAt(const AnimationSet& set, const ModelData& model, int bone, int clip, int relativeTo = -1);
// The playback rate that puts clip time `clipAt` at `at` seconds of play
// (rate = clipAt / at), clamped to 0.4..3 so a clip never crawls or blurs;
// `fallback` when either is not above 0.
float rateToReachAt(float clipAt, float at, float fallback);

// Clips spread along one parameter (usually speed): idle at 0, walk at
// 1.4 m/s, jog at 3, sprint at 6. The two nearest are blended, and all
// run at a shared *phase* so feet land together (no foot sliding when
// walk and jog have different lengths).
struct BlendSpace1D {
    // One clip at its place on the line.
    struct Point { int clip; float value; };
    std::vector<Point> points; // sorted by value
};

// Clips spread over two parameters (ENG-G19), usually the velocity in the
// character's own frame: x = sideways (right +), y = forward (m/s). Idle at
// (0, 0), walk forward at (0, 1.4), jog left at (-3, 0), back at (0, -2)...
// Any layout: every clip gets a weight by gradient band interpolation
// (Johansen 2009, what Unity's freeform blend trees use), smooth as the
// parameters move and exactly one clip on each point. `polar` (the
// default) measures direction as an angle and speed as a length, so a
// full-speed diagonal blends forward and right only, never idle. All
// weighted clips play at one shared phase, like BlendSpace1D.
struct BlendSpace2D {
    // One clip at its place on the plane.
    struct Point { int clip; glm::vec2 at; };
    std::vector<Point> points;
    bool polar = true;
};
// The weight of each point (same order) at `at`; they sum to 1.
void blendSpace2DWeights(const BlendSpace2D& space, glm::vec2 at, std::vector<float>& weights);

// Plays clips on a character: states, blends and cross-fades between them.
class Animator {
public:
    // Plays from `set`, which must outlive the animator; starts in the rest pose with no states.
    explicit Animator(const AnimationSet& set);

    // Adds a state that plays one clip; returns its number.
    int addClipState(const std::string& name, int clip, bool loop = true, float speed = 1.0f);
    // Adds a state that blends clips along one number.
    int addBlendState(const std::string& name, BlendSpace1D space, bool loop = true);
    // Adds a state that blends clips along two numbers.
    int addBlendState2D(const std::string& name, BlendSpace2D space, bool loop = true);
    // A state's number from its name, or -1.
    int findState(const std::string& name) const;
    // What tools show (the editor's inspector): the states by index, their
    // clip (-1 for a blend space) and the set they play from.
    int stateCount() const { return static_cast<int>(m_states.size()); }
    // A state's name.
    const std::string& stateName(int state) const { return m_states[static_cast<size_t>(state)].name; }
    // A state's clip, -1 for a blend space.
    int stateClip(int state) const { return m_states[static_cast<size_t>(state)].clip; }
    // Whether a state loops.
    bool stateLoops(int state) const { return m_states[static_cast<size_t>(state)].loop; }
    // The set it plays from.
    const AnimationSet& clips() const { return *m_set; }
    // The blend-space parameter, as setParameter() left it.
    float parameter() const { return m_param; }
    // The 2D blend space's parameters, as setParameter2() left it.
    glm::vec2 parameter2() const { return m_param2; }

    // Switch state, crossfading over `fade` seconds. Re-playing the current
    // state does nothing unless `restart`.
    void play(int state, float fade = 0.2f, bool restart = false);
    // The state playing now, -1 before the first play().
    int current() const { return m_current; }
    // Seconds spent in the current state, and whether a non-looping
    // state has reached its end (e.g. "Jump_Land" done -> back to move).
    float stateTime() const { return m_time; }
    // Whether a non-looping state has played to its end (true with no state).
    bool finished() const;
    // Moves the controller times (a vault or climb lasts as long as the
    // obstacle needs): pose the current clip state at `fraction` (0..1) of
    // its length; the next update() stays there instead of advancing.
    void setProgress(float fraction);
    // The blend-space parameter (e.g. ground speed in m/s).
    void setParameter(float value) { m_param = value; }
    // A 2D blend space's parameters (e.g. sideways and forward speed, m/s).
    void setParameter2(glm::vec2 value) { m_param2 = value; }

    // Moves the animation forward by dt seconds.
    void update(float dt);
    // The pose now.
    const Pose& pose() const { return m_pose; }
    // Model-space root travel during the last update(), from clip states
    // (blend spaces are locomotion: the controller moves those). Zero
    // unless the set has root motion.
    glm::vec3 rootMotion() const { return m_rootDelta; }

    // Animation events (khy/AnimEvents.h): `name` at `fraction` (0..1) of
    // a state's cycle, so it works for blend spaces too (a footstep at
    // 0.25 and 0.75 of a walk/jog blend). Several per state, any order.
    void addEvent(int state, float fraction, const std::string& name);
    // What the last update() passed, in time order: only the current
    // state's (one that is fading out reports nothing), each once per
    // pass (a looping state again every cycle), events at 0 on the first
    // update after play(). setProgress() forward reports what it skips
    // over; backward reports nothing.
    struct FiredEvent { int state; std::string name; };
    // The events the last update() passed (see above).
    const std::vector<FiredEvent>& events() const { return m_fired; }

private:
    // One state: a clip or a blend space, how it plays, and its events.
    struct State {
        std::string name;
        int clip = -1;
        BlendSpace1D space;
        BlendSpace2D space2; // used when it has points
        bool loop = true;
        float speed = 1.0f;
        std::vector<AnimEvent> events; // at = fraction of the cycle
    };
    // A state's pose at `time`: its clip, or its blend space at shared `phase`.
    void evaluate(const State& s, float time, float& phase, Pose& out) const;
    // A state's length in seconds: its clip's over its speed, or the blend's weighted mean.
    float stateDuration(const State& s) const;

    const AnimationSet* m_set;
    std::vector<State> m_states;
    int m_current = -1, m_previous = -1;
    float m_time = 0.0f, m_prevTime = 0.0f;
    float m_phase = 0.0f, m_prevPhase = 0.0f;
    float m_fade = 0.0f, m_fadeLength = 0.0f;
    float m_param = 0.0f;
    glm::vec2 m_param2{0.0f};
    mutable std::vector<float> m_weights; // a 2D space's, this update
    bool m_held = false; // setProgress() since the last update()
    bool m_started = false; // play() since the last update(): events at 0 fire
    float m_eventPhase = 0.0f; // the current state's phase at the last update (events)
    std::vector<FiredEvent> m_fired;
    std::vector<const AnimEvent*> m_passed;
    glm::vec3 m_rootDelta{0.0f};
    Pose m_pose, m_scratchA, m_scratchB;
};

} // namespace khy
