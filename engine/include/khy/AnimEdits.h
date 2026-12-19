#pragma once
// AnimEdits: what the editor's clip viewer changes about a project's clips
// (docs/EDITOR.md "The clip viewer"), kept next to the game's scripts in
// editor_animation.json and used by the game whether the editor is open or
// not. The clip files themselves never change: the edits are laid over a
// clip when AnimationSet samples it.
//
// Per clip: frame marks (notes: "the left elbow cracks here"), a trim (the
// clip plays from one frame to another), and bone fixes (one bone turned or
// moved over a frame range, eased in and out, on top of what the clip does).
// Per bone: a joint limit, how far it may turn from its rest pose, by
// swing (off its rest direction) and twist (about itself). The checker flags
// frames past a limit and frames where a bone jumps; a limit set to `enforce`
// also holds the bone to it in game.
//
// Names are kept, not indices: a clip by its name, a bone by its name in the
// skeleton. applyAnimEdits() finds them in a set and its rig. Pure data and
// math, no GPU: tests/test_anim_edits.cpp.
#include "khy/AnimEvents.h"
#include "khy/Animator.h"
#include "khy/MotionWarp.h"

#include <glm/glm.hpp>
#include <glm/gtc/quaternion.hpp>

#include <cstddef>
#include <filesystem>
#include <map>
#include <memory>
#include <string>
#include <vector>

namespace khy {

struct ModelData;

// A note on one frame of a clip.
struct ClipMark {
    float frame = 0.0f;
    std::string text;
    bool problem = false; // it looks wrong from here (red on the timeline), not just a note
};

// One bone turned and/or moved over a frame range, on top of the clip.
struct BoneFix {
    std::string bone;
    float from = 0.0f, to = 0.0f;         // frames with the whole fix
    float easeIn = 3.0f, easeOut = 3.0f;  // frames it fades in before `from` and out after `to`
    glm::vec3 turn{ 0.0f };               // degrees about the bone's own x, y and z, after the clip's own turn
    glm::vec3 move{ 0.0f };               // metres, in its parent's space (a hip lifted, a hand pulled in)
    bool enabled = true;
    std::string note;
    // How much of it is on at `frame`: 0 outside, 1 between from and to, a smooth step between.
    float weight(float frame) const;
};

// A motion-warp window or contact moved by hand in the clip viewer (task 46b, khy/MotionWarp.h): laid over the
// track the game bakes from the clip, so the hands land on the edge and the feet on the floor at the frames chosen.
struct WarpSpan {
    std::string name;             // a window's target ("frontLedge", "backLedge", "backFloor") or a contact's limb ("handL", "footR")
    int index = 0;                // a contact: which of that limb's contacts (0 = its first); a window: unused
    float from = 0.0f, to = 0.0f; // frames
    bool operator==(const WarpSpan&) const = default;
};

// An animation event placed on a clip in the editor (the Animation Studio's Events lane, G157): `name` fires on the
// frame the clip's time passes it, for every model and player that plays a clip of that name, as Unity's animation
// events on an imported clip and Unreal's anim notifies do. Scripts get it as the AnimEvent hook (e.name).
struct ClipEventMark {
    float frame = 0.0f; // on the clip as authored, like the fixes (a trim does not move it)
    std::string name;
    bool operator==(const ClipEventMark&) const = default;
};

// The edits to one clip: the trim and the fixes.
struct ClipEdit {
    float trimStart = 0.0f; // frames: the clip plays from here...
    float trimEnd = -1.0f;  // ...to here (< 0: to its end)
    std::vector<ClipMark> marks;
    std::vector<BoneFix> fixes;
    std::vector<WarpSpan> warpWindows, warpContacts; // hand-moved warp windows and contacts (applyWarpEdit)
    std::vector<ClipEventMark> events;              // sorted by frame (sortEvents)
    // Keeps `events` in frame order (same frames keep their order).
    void sortEvents();
    // True when the clip is trimmed.
    bool trimmed() const { return trimStart > 0.0f || trimEnd >= 0.0f; }
    // Something the game sees: a trim or a fix that is on (marks are only notes).
    bool changesPose() const;
    // Nothing in it at all: no trim, marks, fixes, warp windows, contacts or events.
    bool empty() const { return !trimmed() && marks.empty() && fixes.empty() && warpWindows.empty() && warpContacts.empty() && events.empty(); }
};

// How far a bone may turn from its rest pose, in degrees.
struct JointLimit {
    float swing = 180.0f; // off its rest direction (the way it points to its child)
    float twist = 180.0f; // about that direction, either way
    bool enforce = false; // hold it there in game, not only flag it
    bool operator==(const JointLimit&) const = default;
};

// All edits of a project: per clip, limits and more.
struct AnimEdits {
    std::map<std::string, ClipEdit> clips;    // by clip name ("Armature|Walk_Loop")
    std::map<std::string, JointLimit> limits; // by bone name; a bone not here has defaultJointLimit()

    // In the scripts folder, like editor_placed.json: the build copies it with the scripts.
    static std::filesystem::path fileIn(const std::filesystem::path& scriptsDir) { return scriptsDir / "editor_animation.json"; }
    // A missing file: empty and true. A damaged one: false and why (and nothing changes).
    [[nodiscard]] bool load(const std::filesystem::path& file, std::string* error = nullptr);
    // Writes the file (false and why when it can't).
    [[nodiscard]] bool save(const std::filesystem::path& file, std::string* error = nullptr) const;
    std::string toJson() const; // the file's text
    // Reads the file's text: false and why for a damaged one (and nothing changes).
    [[nodiscard]] bool fromJson(const std::string& text, std::string* error = nullptr);

    // The edit of a clip by name, or null.
    const ClipEdit* clip(const std::string& name) const;
    // The bone's limit: its own, else defaultJointLimit(name).
    JointLimit limit(const std::string& bone) const;
    bool operator==(const AnimEdits& o) const;
};

// The clip's hand-moved warp windows and contacts laid over a track baked from it (frames become seconds at the
// track's sampleRate; a window the track hasn't gets added, a contact it hasn't is skipped). True when it changed
// anything. A game calls it on the tracks it bakes, with watch::animEdits(), so the editor's moves are played.
bool applyWarpEdit(WarpTrack& track, const ClipEdit& edit);
// A track with the project's edits for its clip (`edits` may be null): `baked` itself when nothing applies.
std::shared_ptr<const WarpTrack> editedWarp(const std::shared_ptr<const WarpTrack>& baked, const AnimEdits* edits);

// A person's range of motion from the rest pose, by the bone's canonical
// name (khy/AnimRig.h canonicalBoneName: "lowerarm_l", "thigh_r", "neck_01").
// Generous on purpose: past it a joint looks broken, not merely unusual. The
// root and pelvis are free (they carry the whole body); a bone that isn't a
// person's (a prop socket, a tail) gets 180/180, so it never flags.
JointLimit defaultJointLimit(const std::string& boneName);

// A bone's rest direction in its own space: towards its first child, or the
// way it continues from its parent when it has none (a hand's last finger bone).
glm::vec3 boneAxis(const ModelData& rig, int bone);

// A fix's turn after the bone was turned by `delta` more, about its own axes (the clip viewer's turning handle, task 54):
// degrees about x, y and z again, as BoneFix::turn keeps them.
glm::vec3 turnAfter(const glm::vec3& turnDegrees, const glm::quat& delta);

// How far `now` is turned from `rest` (both the bone's local rotation): the
// swing off `axis` and the twist about it, degrees (0..180).
struct JointAngles {
    float swing = 0.0f, twist = 0.0f;
};
// The angles of a joint from the rest turn to the turn now, around an axis.
JointAngles jointAngles(const glm::quat& rest, const glm::quat& now, const glm::vec3& axis);
// `now` brought back inside `limit` (swing and twist each), the rest kept.
glm::quat clampJoint(const glm::quat& rest, const glm::quat& now, const glm::vec3& axis, const JointLimit& limit);

// What AnimationSet lays over one clip: the edit with bone indices and seconds.
struct ClipLayer {
    float trimStart = 0.0f, trimEnd = 0.0f; // seconds on the clip as authored; trimEnd <= trimStart: untrimmed
    // One fix: a bone, its time range and the turn to add.
    struct Fix {
        int bone = -1;
        float from = 0.0f, to = 0.0f, easeIn = 0.0f, easeOut = 0.0f; // seconds
        glm::quat turn{ 1.0f, 0.0f, 0.0f, 0.0f };
        glm::vec3 move{ 0.0f };
    };
    std::vector<Fix> fixes;
    // The clip's events (ClipEdit::events) at a 0..1 fraction of the clip as played (after its trim: what an AnimPlayer
    // state's normalized time counts), sorted. Events outside the trim are left out.
    std::vector<AnimEvent> events;
    // A mirrored clip's layer (ModelAnimation::mirrorOf): the fixes were made on the clip it mirrors, so the pose is
    // mirrored back, fixed, and mirrored again (mirroring twice is the pose itself): a fix on the right arm of a jab
    // lands on the left arm of the mirrored jab, turned the mirrored way.
    struct Mirror {
        std::vector<int> partner, parent;
        std::vector<glm::mat4> rest, restInv; // model space, at rest
        glm::mat4 reflect{ 1.0f };            // through the character's middle plane
        // Mirrors `pose` through the middle plane, left for right.
        void apply(Pose& pose) const;
    };
    std::shared_ptr<const Mirror> mirror;
    // True when the layer is trimmed.
    bool trimmed() const { return trimEnd > trimStart; }
    // The fixes onto a pose sampled at `time` seconds into the clip as authored.
    void apply(float time, Pose& pose) const;
};

// The limits a set holds its bones to (the enforced ones).
struct LimitLayer {
    // One held bone: its rest turn, the direction it points and its limit.
    struct Held {
        int bone = -1;
        glm::quat rest{ 1.0f, 0.0f, 0.0f, 0.0f };
        glm::vec3 axis{ 0.0f, 1.0f, 0.0f };
        JointLimit limit;
    };
    std::vector<Held> held;
    // Applies the limits to a pose.
    void apply(Pose& pose) const;
};

// The layer for one clip of `rig` (bones by name; ones it hasn't are left
// out). Null when the edit changes nothing the game sees.
std::shared_ptr<const ClipLayer> makeClipLayer(const ModelData& rig, const ClipEdit& edit, float sampleRate, float duration);
// The same for a clip that mirrors the one `edit` was made on (the fixes land mirrored; the trim is the same).
std::shared_ptr<const ClipLayer> makeMirroredClipLayer(const ModelData& rig, const ClipEdit& edit, float sampleRate, float duration);
// The enforced limits of `edits` for `rig`'s bones; null when none is enforced.
std::shared_ptr<const LimitLayer> makeLimitLayer(const ModelData& rig, const AnimEdits& edits);

// Lays `edits` over `set`: each clip it names gets its layer, a mirrored
// clip it does not name gets the layer of the clip it mirrors (mirrored,
// found by ModelAnimation::mirrorOf in `rig`), every other clip loses any it
// had, and the enforced limits are held. `rig` is the
// skeleton the set was made from (bone names). Players made before keep
// their clip lengths until AnimPlayer::refreshClipLengths(). Returns how
// many clips have a layer now.
size_t applyAnimEdits(AnimationSet& set, const ModelData& rig, const AnimEdits& edits);

// ---- the checker
struct ClipFinding {
    // A bone past its limit, or one that turned too far in a single frame.
    enum class Kind { Limit, Jump };
    Kind kind = Kind::Limit;
    int frame = 0;
    int bone = -1;
    float amount = 0.0f; // degrees past the limit (Limit), or turned in that one frame (Jump)
    bool twist = false;  // Limit: the twist, not the swing
    bool held = false;   // Limit: the limit is enforced, so the game holds it there
};
// What counts as a problem: how big a jump or spin is.
struct CheckOptions {
    // A jump: a bone turning at least this many degrees in one frame (at 30
    // frames a second; scaled for other rates)...
    float jumpDegrees = 30.0f;
    // ...and this many times what it turns in the frames either side (a fast
    // swing speeds up and slows down over a few frames; a pop doesn't).
    float jumpRatio = 3.5f;
    // Also the step from the last frame back to the first (a looping clip's seam).
    bool loop = false;
    // One finding per bone per run of frames past its limit (its worst frame), not one per frame.
    bool mergeRuns = true;
};
// Every frame of `clip` as the game plays it (its layer on, enforced limits
// off so they still show), against `edits`' limits. In frame order.
std::vector<ClipFinding> checkClip(const AnimationSet& set, const ModelData& rig, int clip, const AnimEdits& edits, const CheckOptions& options = {});

} // namespace khy
