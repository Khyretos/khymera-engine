// The Animation Studio (G157, docs/EDITOR.md "Animation Studio"): the place to look at animations safely, as Unreal's
// Persona and Unity's Animation window preview do. A copy of a character stands on a stage beside the game (the
// game's own character is never touched); the library lists every model and animation file in the project and the
// engine's assets; pick a clip from any of them and it plays on the copy, retargeted when it was made for another
// skeleton (khy/AnimRig.h matchBones + retargetAnimations, the same as the retarget proof demo; what did not match
// is listed, so a half-working retarget shows). Play, pause, loop, scrub, step and slow it down; the body clipping
// check (khy/BodyClipping.h) marks the frames where a limb goes through the body and draws the parts that meet.
// For trims, bone fixes and joint limits the clip opens in the Clip Viewer on the same copy; what the game's code does
// to a pose (procedural legs, IK) is the Motion Recorder's, which runs the same clipping check.

#include "khy/modules/EditorModule.h"

#include "EditorWindows.h"
#include "khy/AnimRig.h"
#include "khy/Animator.h"
#include "khy/Application.h"
#include "khy/AssetCatalog.h"
#include "khy/BodyClipping.h"
#include "khy/DevTools.h"
#include "khy/Equipment.h"
#include "khy/EditorClip.h"
#include "khy/EditorIcons.h"
#include "khy/EditorUi.h"
#include "khy/EditorView.h"
#include "khy/Gui.h"
#include "khy/Interactions.h"
#include "khy/Isolation.h"
#include "khy/AnimEdits.h"
#include "khy/LiveWatch.h"
#include "khy/RiderPose.h"
#include "khy/SceneFile.h"
#include "khy/VehicleModel.h"
#include "khy/Log.h"
#include "khy/ModelAsset.h"
#include "khy/modules/ModelModule.h"
#include "khy/modules/RigidBodyModule.h"
#include "khy/modules/ScriptModule.h"
#include "khy/Text.h"

#include <glm/gtc/matrix_transform.hpp>
#include <glm/gtc/quaternion.hpp>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cctype>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <future>
#include <map>
#include <memory>
#include <string>
#include <system_error>
#include <vector>

namespace khy {

namespace tb = ui::icons::tb;
namespace fs = std::filesystem;
using editor_windows::kStudio;

namespace {

// The Studio's bone lists step in this many font sizes a level (0.6 left no room for a guide line's dash).
constexpr float kBoneIndent = 0.8f;
// A bone row's guide lines (ui::treeGuide, Kees 19 Dec: every tree shows where each row stems from): the line hangs
// under the parent's first 0.3 font sizes and its dash stops a small gap before the row's tick box or name. Call it
// right after the row's item; rowAt is where the row started, before its indent.
void boneTreeGuide(const gui::edges::TreeRow& row, const glm::vec2& rowAt, float fs) {
    const glm::vec2 lo = gui::itemRectMin(), hi = gui::itemRectMax();
    ui::treeGuide(gui::windowDrawList(), row, rowAt.x + fs * 0.3f, fs * kBoneIndent, rowAt.y, hi.y + gui::style().itemSpacing.y, (lo.y + hi.y) * 0.5f,
                  lo.x - std::max(2.0f, std::round(fs * 0.15f)));
}

struct StudioFile {
    std::string path;   // on this machine
    std::string shown;  // "project/anims/run.fbx", "assets/animations/UAL1_Standard.fbx"
};

struct StudioLoad {
    std::shared_ptr<const ModelData> data;
    std::string why;
};

// The clips of one source file made for the character on the stage.
struct StudioRetarget {
    int base = -1;           // the first of them in the stage model's clips
    int count = 0;
    bool sameSkeleton = false; // the bones matched by name: no retarget needed
    bool matchRest = true;
    BoneMatch match;
    size_t targetBones = 0;
};

struct StudioClip {
    std::string name;
    std::string from;        // the file it came from ("" its own)
    int index = -1;          // in the stage model's clips
};

// Where the game's scripts name a clip: a quoted word in a .lua file ("Punch_Jab" in slap.lua), with the speed the
// same line asks for (rate = 1.4), so the Studio can play a clip as the game does.
struct ScriptUse {
    std::string where; // "scripts/slap.lua:94"
    float rate = 0.0f; // 0: the line names none
};
using ScriptUses = std::map<std::string, std::vector<ScriptUse>>;

struct StudioState {
    // The library.
    std::vector<StudioFile> files;
    std::future<std::vector<StudioFile>> scan;
    bool scanned = false;
    std::string filter;
    std::map<std::string, std::shared_future<StudioLoad>> loads;
    std::string openFile;
    ScriptUses uses;
    std::future<ScriptUses> usesScan;
    bool usesScanned = false;
    // The stage.
    std::string label;       // the character's name
    std::string source;      // its file
    ModelModule::ModelId model = 0;
    ModelModule::InstanceId instance = 0;
    int serial = 0;
    std::shared_ptr<ModelData> rig; // the character's bones (its meshes dropped once measured)
    BodyCapsules body;
    std::vector<StudioClip> clips;
    std::map<std::string, StudioRetarget> retargets; // by source file
    std::string waitingFor;  // a file being loaded to stand on the stage
    glm::mat4 waitingPlace{ 1.0f };
    bool isolate = false;
    std::vector<ModelModule::InstanceId> hidden;
    // The plain stage (Kees 2026-11-29: "why not just open a new scene with a simple plane to test the bones and bike"):
    // the posed thing goes far from the level, everything else is hidden, so only the character, the thing and the grid
    // show. Its place in the level comes back when the stage is left. The points are kept in the thing's own space, so
    // they are the same on the stage and in the level.
    bool stage = false;
    ModelModule::InstanceId stagedThing = 0;
    glm::mat4 stageFrom{ 1.0f };
    bool stageIsolated = false; // the stage turned Isolate on (so leaving it turns it off again)
    // Where the editor camera was when the stage opened: leaving puts it back there (Kees's PC 2026-11-30: framing the
    // thing back in the level put the camera behind a wall).
    editor::FlyCamera stageCam;
    bool stageCamFree = false;
    // A bone picked but not turned yet: its rotation shape is in the table only to carry the gizmo, not a change.
    // Picking another, or Stop posing, takes it away again if it was never turned (Kees's PC 2026-11-30: a pick alone
    // counted as an unsaved change).
    std::string trialKey, trialShape;
    bool handedOff = false;  // the Clip Viewer drives the copy now
    // The editor's four tabs (Kees 2026-11-30: one Animation editor): 0 Clips, 1 Holding, 2 Object, 3 Interactions.
    int tab = 0;
    int wantTab = -1;        // a tab to open next frame (openObjectAnims: Object)
    bool tabShown = false;   // the Studio's tab was in front last frame
    // The player.
    int clip = -1;
    float time = 0.0f;
    bool playing = true;
    bool loop = true;
    float speed = 1.0f;
    std::vector<glm::mat4> bones;  // the pose shown, model space
    std::unique_ptr<AnimationSet> set; // the copy's clips, sampled here (made again when clips are added)
    size_t setClips = 0;
    std::shared_ptr<const AnimEdits> editsOn; // the game's clip edits laid on `set` (the Clip Viewer's fixes and trims show here too)
    bool editsLaid = false;
    // Events (G157): the clip's events as marks on a lane under the fixes, placed, moved, renamed and deleted here.
    int eventPick = -1;         // the picked event of the clip shown, an index into its ClipEdit::events
    std::string eventPickClip;  // ...on this clip
    int eventDrag = -1;         // the event being dragged along the lane
    float eventDragFrame = 0.0f;
    std::string eventName = "footstep"; // what "Add event" names the next one
    std::string eventRename;    // the picked event's name while it is typed
    std::string keyPoseName = "idle"; // the name the next kept key pose gets (Pose on a thing > Key poses)
    // Key poses > In-betweens: the body shown part way from one key pose to another (the thing's points stay as they
    // are; only what the body shows changes). Play runs t from 0 to 1 over `betweenSeconds`; each frame's clipping is
    // counted so the row says how deep the worst one went.
    float walkSpeed = 0.0f;       // Pose on a thing > Walk: m/s the standing body walks while it holds on (0 stands)
    bool betweenOn = false;
    bool betweenPlaying = false;
    std::string betweenFrom, betweenTo;
    float betweenT = 0.0f;
    float betweenSeconds = 1.5f;
    int betweenFrames = 0;        // frames played
    // What the two key poses clip themselves (worked out when Play starts): those bone pairs are the poses' own, shown
    // apart from what the move adds (BUILD's PC check: hands posed into the thighs read as the move clipping).
    bool betweenEndsKnown = false;
    std::map<std::pair<int, int>, float> betweenPosePairs; // bone pair -> how deep (m) the deeper pose clips it
    float betweenPoseDeepest = 0.0f; // m
    std::string betweenPoseWhere;    // "hand_l in thigh_l" of the deepest
    int betweenMoveFrames = 0;       // frames where the move clips a pair the poses don't
    float betweenMoveDeepest = 0.0f; // m
    std::string betweenMoveWhere;
    // How the hands go round the body between the two poses (RiderRig::planBetween), worked out once per pair.
    interact::HandDetours betweenPlan;
    std::string betweenPlanFor; // the thing, poses and body it was worked out for
    float eventsSeenAt = -1.0f; // the time the last frame showed, so the events passed while it plays light up
    std::string eventFired;     // the last one passed...
    float eventFiredFor = 0.0f; // ...and how long it stays lit, seconds
    // Clipping.
    bool showClipping = true;
    bool showBody = false;
    bool showBones = true; // the bone handles while a clip plays (a click fixes that bone in the Clip Viewer)
    std::vector<BodyClip> now;
    std::vector<float> graph;      // per frame of the clip: the deepest clip, in cm
    int graphFor = -1;
    std::string note;
    // Pose on a thing (a vehicle's seat, hands and feet, a box's grips): the copy sits or holds on `poseOn` with the
    // same solve as player.ride (khy/RiderPose.h), following the thing's interactions.json shapes as they are moved.
    uint32_t poseOn = 0;
    std::unique_ptr<RiderRig> rider;
    const ModelData* riderFor = nullptr;
    std::vector<interact::Shape> guesses; // vehicleRiderShapes of the thing (a vehicle), else none
    uint32_t guessesFor = 0;
    VehicleRiderPoints points;
    std::string poseKey;                  // the thing's interactions.json key
    bool boneAim = false;                 // the picked bone rotation's gizmo moves the bone's tip (else turns it)
    bool boneTip = false;                 // the bone was picked by its tip (else by its joint: the list, its middle)
    bool boneListScroll = false;          // the Bones list brings the picked bone's row into view once
    // Hold in hand (Kees 2026-11-30): a thing from the scene in the copy's hand while a clip plays (a hammer while running),
    // and which bones keep still while it is held (its interactions.json "still").
    uint32_t holding = 0;
    glm::mat4 holdFrom{ 1.0f };   // where the thing stood in the scene: it goes back there
    bool holdingOwn = false;      // the copy in the hand was made for it (a game's tool from the list): let go removes it
    int holdHand = -1;            // the hand bone it hangs on
    glm::mat4 holdPalm{ 1.0f };   // the palm socket in that bone (khy::HandRig::palm, out by the handle's radius), as the game holds it
    float holdRadius = -1.0f;     // the radius it was hung with
    glm::mat4 holdGrip{ 1.0f };   // its grab point when it was put there: moved in the Interactions tab, it is put there again
    bool placing = false;         // Place it in the hand: the scene's one gizmo is on the held thing (Kees 9 Dec 21:40)
    glm::mat4 placeDrag{ 1.0f };  // where the drag last put it: the gizmo reads this back while dragging, not the
    bool placeDragging = false;   // hung copy, which follows a frame later (ImGuizmo adds its step to what it is given)
    std::string toolPick;         // the game's tool picked in the list (its interactions key)
    bool stillPreview = true;     // show the still bones kept still (off: the clip as it is, to compare)
    Pose standPose;               // the idle's first frame (else the rest pose): what still bones keep
    const ModelData* standFor = nullptr;
};

// The points a pose uses: (name, kind, what it is for).
struct PosePoint {
    const char* name;
    interact::ShapeKind kind;
    const char* what;
};
constexpr PosePoint kPosePoints[] = {
    { "seat", interact::ShapeKind::Sit, "Where the hips sit and which way the body faces (+z)." },
    { "stand", interact::ShapeKind::Use, "Where the feet stand and which way the body faces (+z): a body standing at the thing (a wheelbarrow, a jackhammer)." },
    { "hand_l", interact::ShapeKind::Grab, "Where the left hand holds (a handlebar grip, a box's side)." },
    { "hand_r", interact::ShapeKind::Grab, "Where the right hand holds." },
    { "foot_l", interact::ShapeKind::Use, "Where the left foot rests (a peg, a pedal)." },
    { "foot_r", interact::ShapeKind::Use, "Where the right foot rests." },
    { "elbow_l", interact::ShapeKind::Use, "Optional: where the left elbow points (else it bends the natural way)." },
    { "elbow_r", interact::ShapeKind::Use, "Optional: where the right elbow points." },
    { "knee_l", interact::ShapeKind::Use, "Optional: where the left knee points." },
    { "knee_r", interact::ShapeKind::Use, "Optional: where the right knee points." },
};

StudioState& studio() {
    static StudioState s;
    return s;
}

std::string lower(std::string s) {
    for (char& c : s) c = char(std::tolower(static_cast<unsigned char>(c)));
    return s;
}

bool isModelFile(const fs::path& p) {
    const std::string e = lower(p.extension().string());
    return e == ".fbx" || e == ".glb" || e == ".gltf";
}

// Every model file under the project and the engine's asset folders (the ones a CC0-only build may use), the
// animation ones first.
std::vector<StudioFile> scanFiles(const std::string& project, const std::vector<std::string>& assetRoots) {
    std::vector<StudioFile> out;
    constexpr size_t kMost = 4000;
    auto walk = [&](const fs::path& root, const std::string& name) {
        std::error_code ec;
        if (root.empty() || !fs::is_directory(root, ec)) return;
        fs::recursive_directory_iterator it(root, fs::directory_options::skip_permission_denied, ec), end;
        for (; !ec && it != end && out.size() < kMost; it.increment(ec)) {
            const fs::path& p = it->path();
            const std::string leaf = p.filename().string();
            if (it->is_directory(ec)) {
                if (it.depth() >= 6 || (!leaf.empty() && leaf[0] == '.') || leaf == "build" || leaf == "exports" || it->is_symlink(ec))
                    it.disable_recursion_pending();
                continue;
            }
            if (!isModelFile(p)) continue;
            const std::string full = p.string();
            if (cc0OnlyAssets() && isPaidAssetPath(full)) continue;
            // The same file under two asset folders (the source tree's and a build's copy): listed once.
            const std::string shown = name + "/" + fs::relative(p, root, ec).generic_string();
            if (std::any_of(out.begin(), out.end(), [&](const StudioFile& f) { return f.path == full || f.shown == shown; })) continue;
            out.push_back({ full, shown });
        }
    };
    walk(project, "project");
    for (const std::string& a : assetRoots) walk(a, "assets");
    std::stable_sort(out.begin(), out.end(), [](const StudioFile& a, const StudioFile& b) {
        const bool aa = lower(a.shown).find("anim") != std::string::npos, ba = lower(b.shown).find("anim") != std::string::npos;
        return aa != ba ? aa : a.shown < b.shown;
    });
    return out;
}

// The quoted words of every .lua file in the project, each with where it is and the rate its line asks for.
ScriptUses scanScriptUses(const std::string& project) {
    ScriptUses out;
    std::error_code ec;
    if (project.empty() || !fs::is_directory(project, ec)) return out;
    fs::recursive_directory_iterator it(project, fs::directory_options::skip_permission_denied, ec), end;
    size_t files = 0;
    for (; !ec && it != end && files < 2000; it.increment(ec)) {
        const fs::path& p = it->path();
        const std::string leaf = p.filename().string();
        if (it->is_directory(ec)) {
            if (it.depth() >= 6 || (!leaf.empty() && leaf[0] == '.') || leaf == "build" || leaf == "exports" || it->is_symlink(ec))
                it.disable_recursion_pending();
            continue;
        }
        if (p.extension() != ".lua") continue;
        ++files;
        std::ifstream in(p);
        const std::string shown = fs::relative(p, project, ec).generic_string();
        std::string line;
        for (int n = 1; std::getline(in, line); ++n) {
            float rate = 0.0f;
            if (const size_t r = line.find("rate"); r != std::string::npos) {
                size_t i = r + 4;
                while (i < line.size() && (line[i] == ' ' || line[i] == '=')) ++i;
                if (i < line.size() && (std::isdigit(static_cast<unsigned char>(line[i])) || line[i] == '.')) rate = std::strtof(line.c_str() + i, nullptr);
            }
            for (size_t a = line.find('"'); a != std::string::npos;) {
                const size_t b = line.find('"', a + 1);
                if (b == std::string::npos) break;
                const std::string word = line.substr(a + 1, b - a - 1);
                if (word.size() >= 3 && word.size() <= 64 &&
                    std::all_of(word.begin(), word.end(), [](char c) { return std::isalnum(static_cast<unsigned char>(c)) || c == '_' || c == '|' || c == '-' || c == '.'; }))
                    out[word].push_back({ shown + ":" + std::to_string(n), rate });
                a = line.find('"', b + 1);
            }
        }
    }
    return out;
}

// A clip's name without the file's prefix ("Armature|Punch_Jab" is "Punch_Jab").
std::string shortClip(const std::string& name) {
    const size_t bar = name.rfind('|');
    return bar == std::string::npos ? name : name.substr(bar + 1);
}

// Where the game names this clip, or null.
const std::vector<ScriptUse>* usesOf(const ScriptUses& uses, const std::string& clip) {
    auto it = uses.find(clip);
    if (it == uses.end()) it = uses.find(shortClip(clip));
    return it == uses.end() ? nullptr : &it->second;
}

bool ready(const std::shared_future<StudioLoad>& f) { return f.valid() && f.wait_for(std::chrono::seconds(0)) == std::future_status::ready; }

// The pose `clip` gives at `time` as model-space bones.
std::vector<glm::mat4> poseAt(const AnimationSet& set, const ModelData& rig, int clip, float time, bool loop) {
    Pose pose;
    set.sample(clip, time, loop, pose);
    std::vector<glm::mat4> locals;
    poseToLocals(pose, locals);
    return editor::modelSpaceBones(rig, locals);
}

void ring(const std::function<void(const glm::vec3&, const glm::vec3&, uint32_t, float)>& line, const glm::vec3& at, const glm::vec3& axis, float r,
          uint32_t colour) {
    const glm::vec3 a = glm::length(axis) > 1e-6f ? glm::normalize(axis) : glm::vec3(0, 1, 0);
    const glm::vec3 side = std::abs(a.y) > 0.9f ? glm::vec3(1, 0, 0) : glm::vec3(0, 1, 0);
    const glm::vec3 u = glm::normalize(glm::cross(a, side)), w = glm::cross(a, u);
    constexpr int kSteps = 16;
    glm::vec3 last = at + u * r;
    for (int i = 1; i <= kSteps; ++i) {
        const float t = float(i) / float(kSteps) * 6.2831853f;
        const glm::vec3 p = at + (u * std::cos(t) + w * std::sin(t)) * r;
        line(last, p, colour, 1.5f);
        last = p;
    }
}

// A capsule drawn as three rings and four lines along it.
void drawCapsule(const std::function<void(const glm::vec3&, const glm::vec3&, uint32_t, float)>& line, const glm::mat4& place, const BodyCapsule& c,
                 const std::vector<glm::mat4>& bones, uint32_t colour) {
    glm::vec3 a, b;
    float r;
    capsuleIn(c, bones, a, b, r);
    const float scale = glm::length(glm::vec3(place[0]));
    a = glm::vec3(place * glm::vec4(a, 1.0f));
    b = glm::vec3(place * glm::vec4(b, 1.0f));
    r *= scale;
    const glm::vec3 axis = b - a;
    ring(line, a, axis, r, colour);
    ring(line, (a + b) * 0.5f, axis, r, colour);
    ring(line, b, axis, r, colour);
    const glm::vec3 n = glm::length(axis) > 1e-6f ? glm::normalize(axis) : glm::vec3(0, 1, 0);
    const glm::vec3 side = std::abs(n.y) > 0.9f ? glm::vec3(1, 0, 0) : glm::vec3(0, 1, 0);
    const glm::vec3 u = glm::normalize(glm::cross(n, side)), w = glm::cross(n, u);
    for (const glm::vec3& o : { u, -u, w, -w }) line(a + o * r, b + o * r, colour, 1.5f);
}

} // namespace

bool EditorModule::studioHasStage() const { return studio().instance != 0; }

void EditorModule::studioIsolate(bool on) {
    StudioState& s = studio();
    auto* models = m_app ? m_app->getModule<ModelModule>() : nullptr;
    s.isolate = on;
    if (!models) return;
    if (on) {
        for (const ModelModule::InstanceId id : models->instanceIds())
            if (id != s.instance && id != s.poseOn && id != s.holding && models->instanceVisible(id)) {
                models->setVisible(id, false);
                s.hidden.push_back(id);
            }
    } else {
        for (const ModelModule::InstanceId id : s.hidden)
            if (models->instanceModel(id) != 0) models->setVisible(id, true);
        s.hidden.clear();
    }
}

void EditorModule::studioPlayCheck() {
    if (studioCopyStays(m_open, m_gameInput) || !studio().instance) return;
    studioClear();
    log::get(name())->info("animation studio: the stage copy was taken away for Play");
}

void EditorModule::studioClear() {
    StudioState& s = studio();
    auto* models = m_app ? m_app->getModule<ModelModule>() : nullptr;
    studioStage(false);
    studioIsolate(false);
    studioLetGo();
    if (models && s.instance) {
        models->setBoneWorldOverride(s.instance, {});
        models->remove(s.instance);
    }
    if (models && s.model) models->unload(s.model); // freed once the frames in flight are done with it
    s.instance = 0;
    s.model = 0;
    s.rig.reset();
    s.set.reset();
    s.setClips = 0;
    s.rider.reset();
    s.riderFor = nullptr;
    s.poseOn = 0;
    s.body = BodyCapsules();
    s.clips.clear();
    s.retargets.clear();
    s.clip = -1;
    s.graph.clear();
    s.graphFor = -1;
    s.now.clear();
    s.bones.clear();
    s.handedOff = false;
}

bool EditorModule::studioStage(const ModelData& data, const std::string& label, const std::string& source, const glm::mat4& place) {
    StudioState& s = studio();
    auto* models = m_app ? m_app->getModule<ModelModule>() : nullptr;
    if (!models || !data.isSkinned()) {
        s.note = label + " has no skeleton: pick a character";
        return false;
    }
    const bool wasIsolated = s.isolate;
    studioClear();
    // The character's own copy: its clips get added to, the game's model never.
    ModelData copy = data;
    s.model = models->add(std::move(copy), "studio:" + source + "#" + std::to_string(++s.serial));
    if (!s.model) {
        s.note = "Could not put " + label + " on the stage";
        return false;
    }
    s.instance = models->spawn(s.model, place);
    s.label = label;
    s.source = source;
    s.rig = std::make_shared<ModelData>(data);
    s.body = measureBodyCapsules(*s.rig);
    s.rig->meshes.clear(); // the bones and clips are all the retarget needs
    for (size_t i = 0; i < data.animations.size(); ++i) s.clips.push_back({ data.animations[i].name, "", int(i) });
    s.clip = s.clips.empty() ? -1 : 0;
    s.time = 0.0f;
    s.note.clear();
    if (wasIsolated) studioIsolate(true);
    studioFrame();
    return true;
}

// After framing a box: if a wall or the level is between the camera and the box, the camera goes round it (turned about the
// box in eighths, then looking down more) to the first spot that sees it clear (round 4 PC run: Frame in the level put the
// camera behind a wall). Unchanged when nothing is in the way or no spot is clear.
void EditorModule::studioClearView(const glm::vec3& lo, const glm::vec3& hi) {
    auto* rb = m_app ? m_app->getModule<RigidBodyModule>() : nullptr;
    if (!rb) return;
    const glm::vec3 c = (lo + hi) * 0.5f;
    const float r = 0.5f * glm::length(hi - lo);
    const float dist = glm::length(m_fly.position - c);
    if (dist <= r + 0.05f) return;
    auto clear = [&](float yaw, float pitch, glm::vec3& pos) {
        editor::FlyCamera f = m_fly;
        f.yaw = yaw;
        f.pitch = pitch;
        pos = c - f.forward() * dist;
        const glm::vec3 dir = glm::normalize(pos - c);
        const glm::vec3 start = c + dir * r;
        // The level's physics shapes are what stands in the way (walls, floors, terrain); models without a body are not.
        const RigidWorld::RayHit h = rb->world().raycast(start, dir, dist - r);
        return !h.hit || h.distance > dist - r;
    };
    const float baseYaw = m_fly.yaw, basePitch = m_fly.pitch;
    constexpr float kEighth = 0.7853982f;
    for (const float down : { 0.0f, 0.35f, 0.7f }) {
        const float pitch = std::max(basePitch - down, -1.4f);
        for (int k = 0; k < 8; ++k) {
            const float turn = float((k + 1) / 2) * kEighth * (k % 2 ? 1.0f : -1.0f); // 0, +45, -45, +90, -90...
            glm::vec3 pos;
            if (clear(baseYaw + turn, pitch, pos)) {
                m_fly.yaw = baseYaw + turn;
                m_fly.pitch = pitch;
                m_fly.position = pos;
                return;
            }
        }
    }
}

bool EditorModule::studioFrame() {
    StudioState& s = studio();
    auto* models = m_app ? m_app->getModule<ModelModule>() : nullptr;
    glm::vec3 lo, hi;
    if (!models || !s.instance || !models->instanceBounds(s.instance, lo, hi)) return false;
    if (!m_freeCam) setFreeCamera(true);
    const float aspect = m_sceneRect.h > 0.0f ? m_sceneRect.w / m_sceneRect.h : 16.0f / 9.0f;
    m_fly.frameTight(lo, hi, m_app->gameCamera().fovDegrees, aspect, 0.7f);
    studioClearView(lo, hi);
    return true;
}

bool EditorModule::studioFrameThing(uint32_t instance) {
    auto* models = m_app ? m_app->getModule<ModelModule>() : nullptr;
    glm::vec3 lo, hi;
    if (!models || !instance || models->instanceModel(instance) == 0 || !models->instanceBounds(instance, lo, hi)) return false;
    // Room for the rider: two metres above the thing's top.
    hi.y = std::max(hi.y, lo.y + 2.0f);
    if (!m_freeCam) setFreeCamera(true);
    const float aspect = m_sceneRect.h > 0.0f ? m_sceneRect.w / m_sceneRect.h : 16.0f / 9.0f;
    m_fly.frameTight(lo, hi, m_app->gameCamera().fovDegrees, aspect, 0.7f);
    studioClearView(lo, hi);
    return true;
}

// Where a new copy stands: a metre and a half right of the picked character (on its floor), else of the first
// character in the scene, else where the game's camera looks.
glm::mat4 EditorModule::studioPlace() const {
    auto* models = m_app ? m_app->getModule<ModelModule>() : nullptr;
    const StudioState& s = studio();
    glm::mat4 base(1.0f);
    bool found = false;
    if (models) {
        if (m_hasSelection && m_selected.kind == Item::Kind::Model && m_selected.id != s.instance && !models->boneWorld(m_selected.id).empty()) {
            base = models->transform(m_selected.id);
            found = true;
        }
        if (!found)
            for (const ModelModule::InstanceId id : models->instanceIds()) {
                if (id == s.instance) continue;
                const ModelData* d = models->model(models->instanceModel(id));
                if (d && d->isSkinned()) {
                    base = models->transform(id);
                    found = true;
                    break;
                }
            }
    }
    if (!found) return glm::translate(glm::mat4(1.0f), m_app ? m_app->gameCamera().target : glm::vec3(0.0f));
    // Beside it, turned as it is, at its size.
    const glm::vec3 right = glm::length(glm::vec3(base[0])) > 1e-6f ? glm::normalize(glm::vec3(base[0])) : glm::vec3(1, 0, 0);
    glm::mat4 place = base;
    place[3] = glm::vec4(glm::vec3(base[3]) + right * 1.5f, 1.0f);
    return place;
}

bool EditorModule::studioStageFile(const std::string& path) {
    StudioState& s = studio();
    auto it = s.loads.find(path);
    if (it == s.loads.end())
        it = s.loads.emplace(path, std::async(std::launch::async, [path] {
                                         StudioLoad l;
                                         ModelData d = loadModel(path);
                                         if (d.bones.empty() && d.meshes.empty()) l.why = "could not be read";
                                         l.data = std::make_shared<const ModelData>(std::move(d));
                                         return l;
                                     }).share())
                 .first;
    s.waitingFor = path;
    s.waitingPlace = studioPlace();
    return true;
}

bool EditorModule::studioStageScene(uint32_t instance) {
    auto* models = m_app ? m_app->getModule<ModelModule>() : nullptr;
    if (!models) return false;
    const auto model = models->instanceModel(instance);
    const ModelData* d = models->model(model);
    if (!d) return false;
    const std::string path = models->modelPath(model);
    const std::string label = path.empty() ? "character" : fs::path(path).stem().string();
    return studioStage(*d, label, path, studioPlace());
}

// The clips of `source` made for the stage's character (once per file): as they are when the bones match by name,
// else retargeted.
int EditorModule::studioUseClips(const ModelData& source, const std::string& path, bool matchRest) {
    StudioState& s = studio();
    auto* models = m_app ? m_app->getModule<ModelModule>() : nullptr;
    if (!models || !s.model || !s.rig || source.animations.empty()) return -1;
    auto found = s.retargets.find(path);
    if (found != s.retargets.end() && found->second.matchRest == matchRest) return found->second.base;
    StudioRetarget r;
    r.matchRest = matchRest;
    r.targetBones = s.rig->bones.size();
    size_t same = 0;
    for (const ModelBone& b : s.rig->bones)
        if (source.findBone(b.name) >= 0) ++same;
    std::vector<ModelAnimation> clips;
    if (path == s.source || (!s.rig->bones.empty() && same == s.rig->bones.size())) {
        r.sameSkeleton = true;
        r.match.matched = int(same);
        ModelData scratch;
        scratch.bones = s.rig->bones;
        appendClipsByBoneName(scratch, source);
        clips = std::move(scratch.animations);
    } else {
        r.match = matchBones(source, *s.rig);
        if (r.match.matched == 0) {
            s.note = "No bone of " + fs::path(path).filename().string() + " matches " + s.label + ": these clips are for another kind of skeleton";
            return -1;
        }
        clips = retargetAnimations(source, *s.rig, r.match, matchRest);
    }
    r.count = int(clips.size());
    std::vector<std::string> names;
    names.reserve(clips.size());
    for (const ModelAnimation& c : clips) names.push_back(c.name);
    // The copy's own clip list (what the Studio samples) and the stage model's (what the Clip Viewer plays) grow alike.
    const int base = int(s.rig->animations.size());
    for (const ModelAnimation& c : clips) s.rig->animations.push_back(c);
    if (models->addAnimations(s.model, std::move(clips)) != base)
        log::get("Editor")->warn("Animation Studio: the stage model's clips and the Studio's are out of step");
    r.base = base;
    // A second look with the other rest setting adds a second set: the list shows the newest.
    const std::string from = fs::path(path).filename().string();
    s.clips.erase(std::remove_if(s.clips.begin(), s.clips.end(), [&](const StudioClip& c) { return c.from == from; }), s.clips.end());
    for (size_t i = 0; i < names.size(); ++i) s.clips.push_back({ names[i], from, r.base + int(i) });
    s.retargets[path] = r;
    return r.base;
}

bool EditorModule::studioPlay(const std::string& clip) {
    StudioState& s = studio();
    const std::string want = lower(clip);
    for (const StudioClip& c : s.clips)
        if (lower(c.name).find(want) != std::string::npos) {
            s.clip = c.index;
            s.time = 0.0f;
            s.playing = true;
            s.handedOff = false;
            return true;
        }
    return false;
}

namespace {
// The radius the game's hand holds a grab point at (PlayerModule gripFromInteractions): half its width and the finger room.
float holdRadiusOf(const interact::Shape& g) { return g.halfSize.x > 0.0f ? g.halfSize.x + g.fingerRoom : 0.02f; }
// Where the game puts a held thing on the hand bone (khy::Equipment::inHand): the palm socket, out by the radius, then the
// grab point's inverse. The Studio's copy holds it the same way, so what is placed here is what the game shows.
glm::mat4 palmOut(const glm::mat4& palm, float radius) { return palm * glm::translate(glm::mat4(1.0f), glm::vec3(0.0f, 0.0f, radius)); }
} // namespace

namespace {
// Test hook (pictures of the Holding tab): KHY_EDITOR_HOLD=<asset key> opens the Studio on Holding, stages the scene's
// first character and puts that asset in the copy's hand once the game has its models (a few seconds in).
// KHY_EDITOR_HOLD=<asset key>@player: the game's player holds it too, then wears it on its right hip (player.stow),
// and the Move tool is on, for pictures of the gizmo on where it hangs.
struct HoldHook {
    std::string key;
    bool player = false;
    int frames = 0, stowAt = 0;
    // KHY_EDITOR_HOLD_CLIP=<clip>: that clip on the copy, paused at its first frame, the held thing picked with its grab
    // point on the gizmo, the scene isolated and framed on the hand (Kees 9 Dec 21:12: "isolate ... frame zero when he has
    // the gun hold up ... what would be the actual position if the gun is equipped")
    std::string clip;
    int pickAt = 0;
    int frameAt = 0; // frame the camera on the hand and what it holds (once the copy has posed it)
};
HoldHook& holdHook() {
    static HoldHook hook = [] {
        HoldHook h;
        const char* v = dev::env("KHY_EDITOR_HOLD");
        h.key = v ? v : "";
        if (const char* c = dev::env("KHY_EDITOR_HOLD_CLIP"); c && *c) h.clip = c;
        const size_t at = h.key.rfind("@player");
        if (at != std::string::npos && at + 7 == h.key.size()) {
            h.key.erase(at);
            h.player = true;
        }
        return h;
    }();
    return hook;
}
} // namespace

// Every frame, whether the Studio shows or not (it is drawn only in the Animation view): the hook's clock, opening the
// Studio, and the stow once the player holds the asset.
// The palm socket in the world now (the copy's hand bone as posed, the palm, out by the radius).
static std::optional<glm::mat4> studioPalmWorld(const StudioState& s, const ModelModule& models) {
    if (!s.instance || s.holdHand < 0 || size_t(s.holdHand) >= s.bones.size()) return std::nullopt;
    return models.transform(s.instance) * s.bones[size_t(s.holdHand)] * palmOut(s.holdPalm, s.holdRadius);
}

// A grab point that holds a gun-like thing by its handle: under the barrel at the back, the handle leaning back a little,
// the palm on its right side. `forward` = where it points (the muzzle), `up` its top; both in model space.
static glm::mat4 defaultHandleGrip(const ModelData& d, glm::vec3 forward, glm::vec3 up) {
    const glm::vec3 size = d.boundsMax - d.boundsMin, mid = (d.boundsMax + d.boundsMin) * 0.5f;
    if (glm::length(forward) < 1e-4f) forward = size.x >= size.z ? glm::vec3(1, 0, 0) : glm::vec3(0, 0, 1);
    if (glm::length(up) < 1e-4f) up = glm::vec3(0, 1, 0);
    forward = glm::normalize(forward);
    up = glm::normalize(up - forward * glm::dot(up, forward));
    const float len = std::abs(glm::dot(size, forward)), tall = std::abs(glm::dot(size, up));
    const glm::vec3 at = mid - forward * (len * 0.28f) - up * (tall * 0.22f);
    const glm::vec3 y = glm::normalize(up - forward * 0.25f); // along the handle, toward the thumb (the barrel)
    glm::vec3 z = glm::normalize(glm::cross(forward, up));     // the palm's side: the right of the gun
    const glm::vec3 x = glm::normalize(glm::cross(y, z));
    z = glm::cross(x, y);
    return glm::mat4(glm::vec4(x, 0), glm::vec4(y, 0), glm::vec4(z, 0), glm::vec4(at, 1));
}

void EditorModule::studioSanePlacement() {
    StudioState& s = studio();
    auto* models = m_app ? m_app->getModule<ModelModule>() : nullptr;
    auto* scripts = m_app ? m_app->getModule<ScriptModule>() : nullptr;
    if (!models || !scripts || !s.holding) return;
    std::string key;
    const interact::Entry* e = scripts->interactionsOf(s.holding, &key);
    const interact::Shape* g = e ? e->firstOf(interact::ShapeKind::Grab) : nullptr;
    const ModelData* d = models->model(models->instanceModel(s.holding));
    if (!g || !d) return;
    const float off = glm::length(glm::vec3(glm::inverse(g->local())[3]));
    const glm::vec3 size = d->boundsMax - d->boundsMin;
    if (off <= std::max(0.2f, 0.75f * glm::length(size))) return;
    studioWriteGrip(key, g->name, defaultHandleGrip(*d, e->forward, e->up), "a placement near the palm");
    log::get(name())->info("place in hand: '{}' sat {:.2f} m from the palm; it starts from the handle in the palm (not saved until Save placement)",
                           key, off);
}

void EditorModule::studioFrameHand() {
    StudioState& s = studio();
    auto* models = m_app ? m_app->getModule<ModelModule>() : nullptr;
    if (!models || !s.holding) return;
    glm::vec3 lo, hi;
    if (!models->instanceBounds(s.holding, lo, hi)) return;
    if (const std::optional<glm::mat4> palm = studioPalmWorld(s, *models)) {
        lo = glm::min(lo, glm::vec3((*palm)[3]) - glm::vec3(0.12f));
        hi = glm::max(hi, glm::vec3((*palm)[3]) + glm::vec3(0.12f));
    }
    if (!m_freeCam) setFreeCamera(true);
    const float aspect = m_sceneRect.h > 0.0f ? m_sceneRect.w / m_sceneRect.h : 16.0f / 9.0f;
    m_fly.frameTight(lo, hi, m_app->gameCamera().fovDegrees, aspect, 0.8f);
}

bool EditorModule::studioHolds(uint32_t instance) const {
    const StudioState& s = studio();
    return instance != 0 && s.holding == instance && s.instance != 0 && s.holdHand >= 0 && m_showStudio;
}

// Place it in the hand is on (Move it with the gizmo): the viewport shows this one gizmo and no bone rings or other handles.
bool EditorModule::studioPlacing() const {
    const StudioState& s = studio();
    return s.placing && studioHolds(s.holding);
}

bool EditorModule::studioPlaceGizmo(GizmoTarget& out) {
    StudioState& s = studio();
    auto* scripts = m_app ? m_app->getModule<ScriptModule>() : nullptr;
    const interact::Entry* e = scripts ? scripts->interactionsOf(s.holding) : nullptr;
    const interact::Shape* g = e ? e->firstOf(interact::ShapeKind::Grab) : nullptr;
    return g && studioHeldGizmo(s.holding, g->name, out);
}

// Writes grab point `shape` of `key` as `grip` (model space): position and the turn Shape::local reads back.
void EditorModule::studioWriteGrip(const std::string& key, const std::string& shape, const glm::mat4& grip, const char* what) {
    auto* sc = m_app ? m_app->getModule<ScriptModule>() : nullptr;
    const interact::Entry* cur = sc ? sc->interactions().get(key) : nullptr;
    const int i = cur ? cur->find(shape) : -1;
    if (i < 0) return;
    interact::Entry next = *cur;
    interact::Shape& sh = next.shapes[size_t(i)];
    sh.position = glm::vec3(grip[3]);
    sh.rotationDegrees = interact::turnOfFrame(grip);
    (void)what;
    sc->interactions().put(key, next);
    m_interactDirty = true;
}

// "Gun in the palm" (Kees 9 Dec 21:31: "I just want the gun to be at the correct point"): where the held thing sits against
// the palm socket, as two rows of numbers, the hand left as the clip poses it.
void EditorModule::studioPlaceInHandFields() {
    StudioState& s = studio();
    auto* scripts = m_app ? m_app->getModule<ScriptModule>() : nullptr;
    if (!scripts || !s.holding) return;
    std::string key;
    const interact::Entry* e = scripts->interactionsOf(s.holding, &key);
    const interact::Shape* g = e ? e->firstOf(interact::ShapeKind::Grab) : nullptr;
    ui::heading(tb::HandGrab, "Place it in the hand");
    if (!g) {
        gui::textDisabled("It has no grab point yet: Interactions > Add > Grab point, then place it here.");
        return;
    }
    gui::textDisabled("The hand stays as the clip poses it. Move the %s: the gizmo is on it (W move, E turn), or type here.", "thing");
    if (!s.placing) {
        if (ui::button(tb::ArrowsMove, "Move it with the gizmo", "Puts the scene's only gizmo on it (bone rings and other handles hide): drag it into the palm.")) {
            pickModelItem(s.holding);
            pickInteractShape(g->name);
            if (m_tool == Tool::Select || m_tool == Tool::Scale) m_tool = Tool::Move;
            s.placing = true;
            studioFrameHand();
        }
    } else if (ui::button(tb::Check, "Done moving", "Gives the scene its other handles back (bone rings, picked items).")) {
        s.placing = false;
    }
    gui::sameLine();
    if (ui::button(tb::Refresh, "Start over", "Puts it back to its handle in the palm (not saved until Save placement).")) {
        const ModelData* d = m_app->getModule<ModelModule>()->model(m_app->getModule<ModelModule>()->instanceModel(s.holding));
        if (d) studioWriteGrip(key, g->name, defaultHandleGrip(*d, e->forward, e->up), "start over");
        return;
    }
    const glm::mat4 inPalm = glm::inverse(g->local());
    glm::vec3 pos(inPalm[3]);
    glm::vec3 turn = interact::turnOfFrame(inPalm);
    bool changed = false;
    gui::text("Position in the palm (m)");
    gui::setNextItemWidth(-1.0f);
    changed |= gui::dragFloat3("##placepos", &pos.x, 0.002f, -1.0f, 1.0f, "%.3f m");
    ui::explain("Position in the palm (m)", "Where its origin is from the palm socket: x across the palm, y along the fingers' grip (toward "
                                            "the thumb), z out of the palm.");
    gui::text("Rotation in the palm (deg)");
    gui::setNextItemWidth(-1.0f);
    changed |= gui::dragFloat3("##placeturn", &turn.x, 0.5f, -360.0f, 360.0f, "%.1f deg");
    ui::explain("Rotation in the palm (deg)", "Pitch (x), yaw (y) and roll (z) against the palm socket.");
    if (changed) {
        interact::Shape tmp;
        tmp.position = pos;
        tmp.rotationDegrees = turn;
        studioWriteGrip(key, g->name, glm::inverse(tmp.local()), "place in hand");
    }
    if (ui::button(tb::DeviceFloppy, "Save placement", "Writes it into interactions.json (Ctrl+S too): the game holds it this way.")) {
        std::string msg;
        saveInteractions(&msg);
        m_status = msg;
        m_statusUntil = float(gui::time()) + 5.0f;
    }
}

bool EditorModule::studioHeldGizmo(uint32_t instance, const std::string& shape, GizmoTarget& out) {
    StudioState& s = studio();
    auto* models = m_app ? m_app->getModule<ModelModule>() : nullptr;
    auto* scripts = m_app ? m_app->getModule<ScriptModule>() : nullptr;
    if (!models || !scripts || !s.holding || s.holding != instance || !s.instance || s.holdHand < 0) return false;
    std::string key;
    const interact::Entry* e = scripts->interactionsOf(instance, &key);
    if (!e || e->find(shape) < 0) return false;
    // hung as gun = hand * inverse(grip), so the hand is gun * grip; a gun placed at M needs the grip inverse(M) * hand
    // while dragging: where the drag put it (the hung copy follows a frame later; fed that, ImGuizmo adds each step twice)
    out.matrix = s.placeDragging && gui::gizmo::isUsing() ? s.placeDrag : models->transform(instance);
    s.placeDragging = s.placeDragging && gui::gizmo::isUsing();
    out.allowed = gui::gizmo::Translate | gui::gizmo::Rotate;
    out.fallback = gui::gizmo::Translate;
    out.label = key + ": move it in the hand";
    out.set = [this, instance, key, shape](const glm::mat4& world) {
        StudioState& st = studio();
        auto* m = m_app->getModule<ModelModule>();
        if (!m || st.holding != instance) return;
        // the palm socket now, from the copy's posed hand bone (not from the thing's own matrix, which may carry its
        // file's scale: BUILD 9 Dec 21:37, a placement read back ~1 m off)
        if (st.holdHand < 0 || size_t(st.holdHand) >= st.bones.size()) return;
        const glm::mat4 hand = m->transform(st.instance) * st.bones[size_t(st.holdHand)] * palmOut(st.holdPalm, st.holdRadius);
        glm::mat4 place = world;
        for (int c = 0; c < 3; ++c) {
            const float len = glm::length(glm::vec3(place[c]));
            if (len > 1e-6f) place[c] = glm::vec4(glm::vec3(place[c]) / len, 0.0f);
        }
        studioWriteGrip(key, shape, glm::inverse(place) * hand, "move it in the hand");
        st.placeDrag = world;
        st.placeDragging = true;
        // hang it by the new grip now, not on the next tick
        if (auto* sc = m_app->getModule<ScriptModule>())
            if (const interact::Entry* now = sc->interactionsOf(instance))
                if (const int i = now->find(shape); i >= 0) {
                    const glm::mat4 grip = now->shapes[size_t(i)].local();
                    m->attach(instance, st.instance, st.holdHand, palmOut(st.holdPalm, st.holdRadius) * glm::inverse(grip));
                    st.holdGrip = grip;
                }
    };
    return true;
}

void EditorModule::studioHookFrame() {
    HoldHook& hook = holdHook();
    if (hook.key.empty() && hook.stowAt == 0 && hook.pickAt == 0 && hook.frameAt == 0) return;
    ++hook.frames;
    if (!hook.key.empty() && hook.frames > 180 && (!m_showStudio || m_view != Workspace::Animation)) { // shown only there
        log::get(name())->info("KHY_EDITOR_HOLD: opening Animation Studio > Holding for {}", hook.key);
        studioOpenTab(1);
    }
    if (!hook.key.empty() && hook.frames > 1200) hook.key.clear(); // nothing to stage: give up
    if (hook.pickAt > 0 && hook.frames >= hook.pickAt) {
        hook.pickAt = 0;
        StudioState& s = studio();
        auto* scripts = m_app ? m_app->getModule<ScriptModule>() : nullptr;
        if (!studioPlay(hook.clip)) log::get(name())->warn("KHY_EDITOR_HOLD_CLIP: the copy has no clip '{}'", hook.clip);
        s.playing = false;
        s.time = 0.0f;
        studioIsolate(true);
        s.showClipping = false; // the red clipping marks and the bone lines off: only the body and the gun (Kees 9 Dec 21:18)
        s.showBones = false;
        if (s.holding) {
            pickModelItem(s.holding);
            const interact::Entry* e = scripts ? scripts->interactionsOf(s.holding) : nullptr;
            const interact::Shape* g = e ? e->firstOf(interact::ShapeKind::Grab) : nullptr;
            if (g) pickInteractShape(g->name);
            m_tool = Tool::Move;
            s.placing = g != nullptr;
            studioSanePlacement(); // a placement far off the palm (an older save) starts from the handle in the palm
            hook.frameAt = hook.frames + 20;
            log::get(name())->info("KHY_EDITOR_HOLD_CLIP: {} at frame 0, holding picked{}", hook.clip,
                                   g ? ", its grab point '" + g->name + "' on the gizmo" : " (it has no grab point: Interactions > Add > Grab point)");
        }
        studioOpenTab(1); // Holding: Place it in the hand (the gun on the gizmo, its numbers)
    }
    if (hook.frameAt > 0 && hook.frames >= hook.frameAt) {
        hook.frameAt = 0;
        studioFrameHand();
    }
    if (hook.stowAt > 0 && hook.frames >= hook.stowAt) {
        hook.stowAt = 0;
        if (auto* sc = m_app ? m_app->getModule<ScriptModule>() : nullptr;
            sc && !sc->vm().runString("player.holster({ slot = \"hip_right\" }) player.stow(true)", "editor"))
            m_status = "player.stow failed";
    }
}

void EditorModule::studioTick() {
    StudioState& s = studio();
    auto* models = m_app ? m_app->getModule<ModelModule>() : nullptr;
    if (!models) return;
    // KHY_EDITOR_HOLD (studioHookFrame opens the Studio): stage the scene's first character, then hold the asset.
    HoldHook& hook = holdHook();
    if (!hook.key.empty() && hook.frames > 180) {
        if (!s.instance) {
            for (const ModelModule::InstanceId id : models->instanceIds()) {
                const ModelData* d = models->model(models->instanceModel(id));
                if (d && d->isSkinned() && studioStageScene(id)) break;
            }
        } else if (!s.holding) {
            log::get(name())->info("KHY_EDITOR_HOLD: holding {}{}", hook.key, hook.player ? " (and on the player)" : "");
            studioHoldAsset(hook.key, false);
            if (!hook.clip.empty()) hook.pickAt = hook.frames + 30; // once the copy holds it (studioHookFrame)
            if (hook.player) {
                studioHoldAsset(hook.key, true);
                hook.stowAt = hook.frames + 90;
                m_tool = Tool::Move;
            }
            hook.key.clear();
        }
    }
    // The held thing's grab point moved (Interactions tab, the gizmo): hang it on the hand by the new one at once.
    if (s.holding && s.instance && s.holdHand >= 0 && models->instanceModel(s.holding) != 0)
        if (auto* scripts = m_app->getModule<ScriptModule>())
            if (const interact::Entry* e = scripts->interactionsOf(s.holding))
                if (const interact::Shape* g = e->firstOf(interact::ShapeKind::Grab)) {
                    const glm::mat4 now = g->local();
                    const float radius = holdRadiusOf(*g);
                    bool moved = std::abs(radius - s.holdRadius) > 1e-6f;
                    for (int c = 0; c < 4 && !moved; ++c) moved = glm::length(now[c] - s.holdGrip[c]) > 1e-6f;
                    if (moved) {
                        models->attach(s.holding, s.instance, s.holdHand, palmOut(s.holdPalm, radius) * glm::inverse(now));
                        s.holdGrip = now;
                        s.holdRadius = radius;
                    }
                }
    // A file asked for the stage has loaded.
    if (!s.waitingFor.empty()) {
        auto it = s.loads.find(s.waitingFor);
        if (it == s.loads.end()) s.waitingFor.clear();
        else if (ready(it->second)) {
            const StudioLoad& l = it->second.get();
            const std::string path = s.waitingFor;
            s.waitingFor.clear();
            if (l.data && l.why.empty()) studioStage(*l.data, fs::path(path).stem().string(), path, s.waitingPlace);
            else s.note = fs::path(path).filename().string() + " " + (l.why.empty() ? "has no skeleton" : l.why);
        }
    }
    if (!s.instance) return;
    if (models->instanceModel(s.instance) != s.model) { // the level changed under it
        s.instance = 0;
        studioClear();
        return;
    }
    // Isolate holds every frame: a game that shows its own character each frame (the starter game's player) would
    // otherwise undo it at once (mouse pass 2026-11-29). What appears later (a spawned crate) is hidden too.
    if (s.isolate && models) {
        for (const ModelModule::InstanceId id : models->instanceIds())
            if (id != s.instance && id != s.poseOn && id != s.holding && models->instanceVisible(id)) {
                models->setVisible(id, false);
                if (std::find(s.hidden.begin(), s.hidden.end(), id) == s.hidden.end()) s.hidden.push_back(id);
            }
    }
    if (s.handedOff) return;
    if (s.poseOn && studioPoseTick()) return;
    if (!s.rig) return;
    if (!s.set || s.setClips != s.rig->animations.size()) {
        s.set = std::make_unique<AnimationSet>(*s.rig);
        s.setClips = s.rig->animations.size();
        s.editsLaid = false;
    }
    if (std::shared_ptr<const AnimEdits> live = liveClipEdits(); !s.editsLaid || s.editsOn != live) {
        s.editsOn = std::move(live);
        s.editsLaid = true;
        applyAnimEdits(*s.set, *s.rig, s.editsOn ? *s.editsOn : AnimEdits{});
        s.graphFor = -1; // the clipping graph again, with the fixes
    }
    AnimationSet* set = s.set.get();
    if (s.clip < 0 || size_t(s.clip) >= set->clipCount()) {
        models->setBoneWorldOverride(s.instance, {});
        s.bones.clear();
        s.now.clear();
        return;
    }
    const float length = std::max(1e-3f, set->duration(s.clip));
    if (s.playing) {
        s.time += float(gui::deltaTime()) * s.speed;
        if (s.time > length) {
            if (s.loop) s.time = std::fmod(s.time, length);
            else {
                s.time = length;
                s.playing = false;
            }
        }
    }
    s.bones = poseAt(*set, *s.rig, s.clip, s.time, s.loop);
    if (s.holding && s.stillPreview) studioHoldStill(*set);
    models->setBoneWorldOverride(s.instance, s.bones);
    s.now = s.showClipping ? findBodyClipping(s.body, s.bones) : std::vector<BodyClip>{};
    // The clip's clipping, frame by frame, once per clip.
    if (s.graphFor != s.clip) {
        s.graphFor = s.clip;
        s.graph.clear();
        const float rate = std::max(1.0f, set->sampleRate(s.clip));
        const int frames = std::clamp(int(std::floor(length * rate + 0.5f)), 1, 1800);
        for (int f = 0; f <= frames; ++f) {
            const std::vector<BodyClip> c = findBodyClipping(s.body, poseAt(*set, *s.rig, s.clip, float(f) / rate, false));
            s.graph.push_back(c.empty() ? 0.0f : c.front().depth * 100.0f);
        }
    }
}

bool EditorModule::studioPoseTick(bool advance) {
    StudioState& s = studio();
    auto* models = m_app ? m_app->getModule<ModelModule>() : nullptr;
    auto* scripts = m_app ? m_app->getModule<ScriptModule>() : nullptr;
    if (!models || !scripts || !s.rig || !models->instanceModel(s.poseOn)) {
        s.poseOn = 0;
        return false;
    }
    const ModelData* thing = models->model(models->instanceModel(s.poseOn));
    if (!thing) return false;
    if (s.guessesFor != s.poseOn) {
        s.guessesFor = s.poseOn;
        s.guesses.clear();
        VehicleModelParts parts;
        if (splitVehicleModel(*thing, parts)) s.guesses = vehicleRiderShapes(parts);
    }
    const interact::Entry* own = scripts->interactionsOf(s.poseOn, &s.poseKey);
    // In-betweens: the body shows the pose part way between two key poses; the thing's own points are not changed.
    interact::Entry between;
    const interact::KeyPose* betweenA = nullptr;
    const interact::KeyPose* betweenB = nullptr;
    const interact::Entry* ownReal = nullptr;
    if (s.betweenOn && own) {
        const interact::KeyPose* a = own->keyPose(s.betweenFrom);
        const interact::KeyPose* b = own->keyPose(s.betweenTo);
        if (a && b) {
            betweenA = a;
            betweenB = b;
            ownReal = own;
            if (advance && s.betweenPlaying) {
                s.betweenT = std::min(1.0f, s.betweenT + float(gui::deltaTime()) / std::max(0.1f, s.betweenSeconds));
                if (s.betweenT >= 1.0f) s.betweenPlaying = false;
            }
            // How the hands go round the body, planned once per pair of poses against the clipping check itself.
            const glm::mat4 thingAt = models->transform(s.poseOn) * objectAnimWhole(s.poseOn);
            const std::string planFor = std::to_string(s.poseOn) + "|" + s.betweenFrom + "|" + s.betweenTo + "|" +
                                        std::to_string(reinterpret_cast<uintptr_t>(s.rider.get()));
            if (s.rider && s.betweenPlanFor != planFor) {
                s.betweenPlanFor = planFor;
                const glm::vec3 lid(0.5f * (thing->boundsMin.x + thing->boundsMax.x), thing->boundsMax.y, 0.5f * (thing->boundsMin.z + thing->boundsMax.z));
                const interact::Entry base = *own;
                s.betweenPlan = s.rider->planBetween(*a, *b, [&](const interact::KeyPose& k) {
                    interact::Entry e = base;
                    e.applyPose(k);
                    return riderPoints(thingAt, &e, s.guesses, lid);
                }, s.time);
            }
            between = *own;
            between.applyPose(interact::inBetween(*a, *b, s.betweenT, s.betweenPlan));
            own = &between;
        } else {
            s.betweenOn = s.betweenPlaying = false;
        }
    }
    // Where the thing stands, with its own animation's lean in the Animations screen's preview (G157 C): the body on it
    // follows a bike leaning onto its stand, a seat tipping back.
    const glm::mat4 at = models->transform(s.poseOn) * objectAnimWhole(s.poseOn);
    // Without a seat or guesses: on top of the thing, in the middle.
    const glm::vec3 top(0.5f * (thing->boundsMin.x + thing->boundsMax.x), thing->boundsMax.y, 0.5f * (thing->boundsMin.z + thing->boundsMax.z));
    s.points = riderPoints(at, own, s.guesses, top);
    s.points.walk = s.points.standing ? s.walkSpeed : 0.0f;
    // A new body, or the seat names another sitting clip: the rig sits in that one.
    if (s.riderFor != s.rig.get() || !s.rider || s.rider->clipName() != s.points.clip || s.rider->standing() != s.points.standing) {
        s.rider = std::make_unique<RiderRig>(*s.rig, s.points.clip, s.points.standing);
        s.rider->setBodyCapsules(s.body); // s.rig has no meshes: the in-betweens plan against the clip report's own body
        s.riderFor = s.rig.get();
    }
    if (advance && (s.playing || s.points.walk != 0.0f)) s.time += float(gui::deltaTime()) * (s.playing ? s.speed : 1.0f);
    models->setTransform(s.instance, s.rider->place(s.points));
    s.bones = s.rider->bones(s.points, s.time);
    models->setBoneWorldOverride(s.instance, s.bones);
    const bool countClips = s.betweenOn && s.betweenPlaying;
    s.now = s.showClipping || countClips ? findBodyClipping(s.body, s.bones) : std::vector<BodyClip>{};
    const auto pairOf = [](const BodyClip& c) { return std::make_pair(std::min(c.a, c.b), std::max(c.a, c.b)); };
    const auto where = [&s](const BodyClip& c) {
        const auto name = [&s](int b) { return b >= 0 && size_t(b) < s.rig->bones.size() ? s.rig->bones[size_t(b)].name : std::string("?"); };
        return name(c.a) + " in " + name(c.b);
    };
    if (countClips && !s.betweenEndsKnown && betweenA && betweenB && ownReal) {
        // The two key poses on their own, once: the pairs they clip are theirs, not the move's.
        s.betweenEndsKnown = true;
        for (const interact::KeyPose* k : { betweenA, betweenB }) {
            interact::Entry e = *ownReal;
            e.applyPose(*k);
            const VehicleRiderPoints p = riderPoints(at, &e, s.guesses, top);
            for (const BodyClip& c : findBodyClipping(s.body, s.rider->bones(p, s.time))) {
                float& deepest = s.betweenPosePairs[pairOf(c)];
                deepest = std::max(deepest, c.depth);
                if (c.depth > s.betweenPoseDeepest) {
                    s.betweenPoseDeepest = c.depth;
                    s.betweenPoseWhere = k->name + ": " + where(c);
                }
            }
        }
    }
    if (countClips && advance) {
        ++s.betweenFrames;
        bool moveClips = false;
        for (const BodyClip& c : s.now) {
            // A pair the poses clip counts for the move only where the move goes 5 mm deeper than the poses do.
            if (const auto pose = s.betweenPosePairs.find(pairOf(c)); pose != s.betweenPosePairs.end() && c.depth <= pose->second + 0.005f) continue;
            moveClips = true;
            if (c.depth > s.betweenMoveDeepest) {
                s.betweenMoveDeepest = c.depth;
                s.betweenMoveWhere = where(c);
            }
        }
        if (moveClips) ++s.betweenMoveFrames;
    }
    if (!s.showClipping && countClips) s.now.clear(); // counted, not drawn
    return true;
}

bool EditorModule::studioPoseOn(uint32_t instance) {
    StudioState& s = studio();
    auto* models = m_app ? m_app->getModule<ModelModule>() : nullptr;
    if (!models || !s.instance || !instance || instance == s.instance || !models->instanceModel(instance)) return false;
    if (s.stage && s.stagedThing != instance) studioStage(false); // the stage holds one thing at a time
    s.poseOn = instance;
    s.guessesFor = 0;
    s.handedOff = false;
    // Isolate keeps what the copy sits on (Kees 2026-11-29: Isolate hid the bike too).
    if (auto it = std::find(s.hidden.begin(), s.hidden.end(), instance); it != s.hidden.end()) {
        models->setVisible(instance, true);
        s.hidden.erase(it);
    }
    return true;
}

bool EditorModule::studioMakeInteraction(uint32_t thing) {
    StudioState& s = studio();
    auto* models = m_app ? m_app->getModule<ModelModule>() : nullptr;
    auto* scripts = m_app ? m_app->getModule<ScriptModule>() : nullptr;
    if (!models || !scripts || !thing || models->instanceModel(thing) == 0) return false;
    const ModelData* data = models->model(models->instanceModel(thing));
    std::string key;
    const interact::Entry* had = scripts->interactionsOf(thing, &key);
    auto say = [this, &s](const std::string& why) {
        s.note = why;
        m_status = why;
        m_statusUntil = float(gui::time()) + 6.0f;
        return false;
    };
    if (key.empty() || !data) return say("This thing has no asset to keep its slots under: make it a prefab first.");
    const int left = had ? had->find("hand_l") : -1, right = had ? had->find("hand_r") : -1;
    if (left < 0 && right < 0) return say("Add a hand_l or hand_r slot where a hand grabs it first (Slots > Add), then Make interaction.");
    // A character to pose: the studio's copy, else the first character in the scene.
    if (!s.instance) {
        for (const ModelModule::InstanceId id : models->instanceIds()) {
            const ModelData* d = models->model(models->instanceModel(id));
            if (id != thing && d && d->isSkinned() && models->modelPath(models->instanceModel(id)).rfind("studio:", 0) != 0 && studioStageScene(id)) break;
        }
        if (!s.instance) return say("No character in the scene to pose: add one (or pick one in Animation Studio > Pick a character).");
    }
    // No body point yet: a standing one behind the grips, facing them, its feet on the ground under the thing (Kees
    // 2026-11-30: "click make interaction and I see the character in front of the wheelbarrow with his hands attached").
    if (had->find("seat") < 0 && had->find("stand") < 0) {
        glm::vec3 grips(0.0f);
        int n = 0;
        for (const int i : { left, right })
            if (i >= 0) { grips += had->shapes[size_t(i)].position; ++n; }
        grips /= float(n);
        const glm::vec3 middle = 0.5f * (data->boundsMin + data->boundsMax);
        glm::vec3 out(grips.x - middle.x, 0.0f, grips.z - middle.z); // from the thing's middle out past the grips
        if (glm::length(out) < 0.05f) out = glm::vec3(0.0f, 0.0f, -1.0f);
        out = glm::normalize(out);
        interact::Entry next = *had;
        interact::Shape stand;
        stand.name = "stand";
        stand.kind = interact::ShapeKind::Use;
        stand.position = glm::vec3(grips.x, data->boundsMin.y, grips.z) + out * 0.35f;
        stand.halfSize = glm::vec3(0.15f, 0.0f, 0.15f);
        stand.rotationDegrees = glm::vec3(0.0f, glm::degrees(std::atan2(-out.x, -out.z)), 0.0f); // its +Z toward the grips
        next.shapes.push_back(stand);
        studioPut(key, *had, next, "make interaction");
    }
    if (!studioPoseOn(thing)) return false;
    studioOpenTab(2);
    s.note = "The character stands at the thing with its hands on the grips. Move the grips or the stand with the gizmo (click "
             "their names under Pose on a thing); the standing clip is picked there too.";
    return true;
}

void EditorModule::studioStage(bool on) {
    StudioState& s = studio();
    auto* models = m_app ? m_app->getModule<ModelModule>() : nullptr;
    if (!models) return;
    if (on && s.poseOn && !s.stage) {
        s.stage = true;
        s.stagedThing = s.poseOn;
        s.stageFrom = models->transform(s.poseOn);
        s.stageCam = m_fly;
        s.stageCamFree = m_freeCam;
        // Far from any level (2 km out), on the ground plane where the editor's grid is drawn, turned as it was.
        glm::mat4 at = s.stageFrom;
        at[3] = glm::vec4(2000.0f, 0.0f, 2000.0f, 1.0f);
        models->setTransform(s.poseOn, at);
        s.stageIsolated = !s.isolate;
        if (!s.isolate) studioIsolate(true);
        // Frame the thing where it now stands: the copy only follows it on the next pose tick, so framing the copy
        // here looked at the old spot (Kees's PC 2026-11-30).
        studioFrameThing(s.poseOn);
        s.note = "On the plain stage: only the character and the thing show. Leave the stage to put the thing back in the level.";
    } else if (!on && s.stage) {
        s.stage = false;
        if (s.stagedThing && models->instanceModel(s.stagedThing) != 0) models->setTransform(s.stagedThing, s.stageFrom);
        const ModelModule::InstanceId back = s.stagedThing;
        s.stagedThing = 0;
        if (s.stageIsolated && s.isolate) studioIsolate(false);
        s.stageIsolated = false;
        s.note.clear();
        // The view goes back to where it was before the stage, not left on the empty stage.
        if (s.stageCamFree) {
            m_fly = s.stageCam;
            if (!m_freeCam) setFreeCamera(true);
        } else if (m_freeCam) {
            setFreeCamera(false);
        }
        (void)back;
    }
}

bool EditorModule::studioPosePoint(const std::string& name) {
    StudioState& s = studio();
    auto* models = m_app ? m_app->getModule<ModelModule>() : nullptr;
    auto* scripts = m_app ? m_app->getModule<ScriptModule>() : nullptr;
    if (!models || !scripts || !s.poseOn) return false;
    const PosePoint* point = nullptr;
    for (const PosePoint& p : kPosePoints)
        if (name == p.name) point = &p;
    if (!point) return false;
    std::string key;
    const interact::Entry* had = scripts->interactionsOf(s.poseOn, &key);
    if (key.empty()) {
        s.note = "This thing has no asset to keep shapes under: make it a prefab first";
        return false;
    }
    // Not on the thing yet: the guess, else where the pose has it now, as the thing's own shape to move.
    if (!had || had->find(name) < 0) {
        interact::Entry next = had ? *had : interact::Entry{};
        interact::Shape shape;
        bool found = false;
        for (const interact::Shape& g : s.guesses)
            if (g.name == name) { shape = g; found = true; }
        if (!found) {
            const glm::mat4 toThing = glm::inverse(models->transform(s.poseOn));
            auto local = [&](const glm::vec3& w) { return glm::vec3(toThing * glm::vec4(w, 1.0f)); };
            shape.name = name;
            shape.kind = point->kind;
            const int side = name.back() == 'r' ? 1 : 0;
            // Where a hand or foot is now: its point when it has one, else where the sitting pose put that bone (a
            // point it has not got is not set: (0, 0, 0)).
            const glm::mat4 copyAt = models->transform(s.instance);
            auto boneAt = [&](const char* bone, const glm::vec3& pointHere, bool has) {
                if (has || !s.rig) return pointHere;
                const int b = s.rig->findBone(bone);
                if (b < 0 || size_t(b) >= s.bones.size()) return glm::vec3(s.points.seat[3]);
                return glm::vec3(copyAt * s.bones[size_t(b)][3]);
            };
            const glm::vec3 hand = boneAt(side ? "hand_r" : "hand_l", s.points.hand[side], s.points.hasHand[side]);
            const glm::vec3 foot = boneAt(side ? "foot_r" : "foot_l", s.points.foot[side], s.points.hasFoot[side]);
            if (name == "seat") { shape.position = local(glm::vec3(s.points.seat[3])); shape.halfSize = glm::vec3(0.15f, 0.0f, 0.15f); }
            else if (name == "stand") { shape.position = local(glm::vec3(s.points.seat[3])); shape.halfSize = glm::vec3(0.15f, 0.0f, 0.15f); }
            else if (name.rfind("hand", 0) == 0) shape.position = local(hand);
            else if (name.rfind("foot", 0) == 0) shape.position = local(foot);
            else {
                // A pole: half a metre out from the limb's joint, the way it bends at rest (out for elbows, forward for knees).
                const bool elbow = name.rfind("elbow", 0) == 0;
                const glm::vec3 base = elbow ? hand : foot;
                const glm::vec3 seat(s.points.seat[3]);
                const glm::vec3 fwd = glm::normalize(glm::vec3(s.points.seat[2]));
                const glm::vec3 out = glm::normalize(glm::vec3(s.points.seat[0])) * (side == 0 ? 1.0f : -1.0f);
                shape.position = local(0.5f * (base + seat) + (elbow ? out * 0.4f - fwd * 0.2f : fwd * 0.5f));
            }
            if (point->kind == interact::ShapeKind::Use) shape.halfSize = glm::vec3(0.04f);
        }
        next.shapes.push_back(shape);
        studioPut(key, had ? *had : interact::Entry{}, next, "add " + name);
    }
    // The thing picked, the shape on the gizmo: drag it and the copy follows.
    // Picked already (its row in the tree): kept as it is, so the Inspector's header keeps its name.
    if (!m_hasSelection || m_selected.kind != Item::Kind::Model || m_selected.id != s.poseOn) pickAgain(modelItem(s.poseOn));
    pickInteractShape(name);
    return true;
}

void EditorModule::studioSitClip(const std::string& clip) {
    StudioState& s = studio();
    auto* scripts = m_app ? m_app->getModule<ScriptModule>() : nullptr;
    if (!scripts || !s.poseOn) return;
    std::string key;
    const interact::Entry* had = scripts->interactionsOf(s.poseOn, &key);
    // The body's point: the stand of a standing body, else the seat. No seat of its own yet: set it where it is now
    // first (as clicking "seat" does), then name its clip.
    const char* body = s.points.standing ? "stand" : "seat";
    if (!had || had->find(body) < 0) {
        if (!studioPosePoint(body)) return;
        had = scripts->interactionsOf(s.poseOn, &key);
        if (!had || had->find(body) < 0) return;
    }
    interact::Entry next = *had;
    interact::Shape& seat = next.shapes[size_t(next.find(body))];
    if (seat.clip == clip) return;
    seat.clip = clip;
    studioPut(key, *had, next, clip.empty() ? std::string("sitting clip: the defaults") : "sitting clip " + clip);
}

void EditorModule::studioPut(const std::string& keyIn, const interact::Entry& beforeIn, const interact::Entry& afterIn, const std::string& what) {
    // Copies first: a caller's `before` (or key) is often the table's own entry, which applying `after` overwrites (round 5
    // PC run: undo after Suggest parts put the new parts back, not the old).
    const std::string key(keyIn.data(), keyIn.size());
    interact::Entry before, after;
    before = beforeIn;
    after = afterIn;
    auto apply = [this, key](const interact::Entry& e) {
        if (auto* scripts = m_app ? m_app->getModule<ScriptModule>() : nullptr) {
            scripts->interactions().put(key, e);
            m_interactDirty = true; // kept by Save interactions (or Ctrl+S)
        }
    };
    apply(after);
    m_undo.push({ key + ": " + what, [apply, before] { apply(before); }, [apply, after] { apply(after); } });
}

namespace {
// A sitting body has a seat, a standing one a stand: the other is not shown.
bool poseShows(const std::string& point, bool standing) {
    if (point == "seat") return !standing;
    if (point == "stand") return standing;
    return true;
}
// The joint a pose point is drawn at when the thing has no shape for it yet (a hand or a foot: its own bone).
const char* jointOfPoint(const std::string& point) {
    if (point == "seat") return "pelvis";
    if (point == "elbow_l") return "lowerarm_l";
    if (point == "elbow_r") return "lowerarm_r";
    if (point == "knee_l") return "calf_l";
    if (point == "knee_r") return "calf_r";
    return nullptr;
}
// The copy's bone by its usual name (canonicalBoneName: "Spine_01", "mixamorig:Spine1"...), -1 when it has none.
// The bone a saved key names (boneKey: its usual name, "#2" for the second bone of that name), -1 for none.
int studioBone(const ModelData& rig, const std::string& name) { return boneOfKey(rig, name); }
glm::mat3 unitFrame(const glm::mat4& m) {
    glm::mat3 r(m);
    for (int c = 0; c < 3; ++c) {
        const float len = glm::length(r[c]);
        if (len > 1e-6f) r[c] /= len;
    }
    return r;
}
// Each bone in the world.
std::vector<glm::mat4> worldBones(const std::vector<glm::mat4>& bones, const glm::mat4& at) {
    std::vector<glm::mat4> out;
    out.reserve(bones.size());
    for (const glm::mat4& b : bones) out.push_back(at * b);
    return out;
}
// The name a bone's rotation is kept under: its canonical name when it has one (so it suits every rig), else its own.
std::string rotationName(const ModelData& rig, int bone) { return boneKey(rig, bone); }
} // namespace

void EditorModule::studioDropTrialBone() {
    StudioState& s = studio();
    auto* scripts = m_app ? m_app->getModule<ScriptModule>() : nullptr;
    const std::string key = s.trialKey, name = s.trialShape;
    s.trialKey.clear();
    s.trialShape.clear();
    if (!scripts || key.empty() || name.empty()) return;
    const interact::Entry* cur = scripts->interactions().get(key);
    const int i = cur ? cur->find(name) : -1;
    if (i < 0 || cur->shapes[size_t(i)].rotationDegrees != glm::vec3(0.0f)) return;
    interact::Entry next = *cur;
    next.shapes.erase(next.shapes.begin() + i);
    const bool wasDirty = m_interactDirty;
    scripts->interactions().put(key, next);
    m_interactDirty = wasDirty;
}

bool EditorModule::studioPoseBone(const std::string& bone, bool aim) {
    StudioState& s = studio();
    return s.rig && studioPoseBone(studioBone(*s.rig, bone), aim);
}

// By the bone itself (its index in the rig), never by its name: two bones may share one (Kees 2026-11-29).
bool EditorModule::studioPoseBone(int b, bool aim) {
    StudioState& s = studio();
    auto* models = m_app ? m_app->getModule<ModelModule>() : nullptr;
    auto* scripts = m_app ? m_app->getModule<ScriptModule>() : nullptr;
    if (!models || !scripts || !s.poseOn || !s.rig) return false;
    if (b < 0 || size_t(b) >= s.bones.size()) return false;
    // A bone's tip ring sits on the joint of the bone that starts there (the forearm's tip is the wrist): a click on it
    // picks that bone, turned at that joint, as Blender and Unity pick the bone whose head is clicked (Kees 2026-11-29:
    // "I want to rotate it on itself so that the hand is rotated"). Only a bone that ends the chain is aimed by its tip.
    if (aim) {
        editor::BoneLine own;
        const std::vector<glm::mat4> world = worldBones(s.bones, models->transform(s.instance));
        if (editor::boneLineOf(*s.rig, world, b, own)) {
            int best = -1;
            float bestD = 1e30f;
            for (size_t c = 0; c < s.rig->bones.size(); ++c) {
                if (s.rig->bones[c].parent != b || c >= world.size()) continue;
                const float d = glm::length(glm::vec3(world[c][3]) - own.tip);
                if (d < bestD) { bestD = d; best = int(c); }
            }
            if (best >= 0 && bestD < 0.25f * std::max(0.01f, glm::length(own.tip - own.joint)) + 1e-4f) {
                b = best;
                aim = false;
            }
        }
    }
    s.boneListScroll = true;
    std::string key;
    const interact::Entry* had = scripts->interactionsOf(s.poseOn, &key);
    if (key.empty()) {
        s.note = "This thing has no asset to keep shapes under: make it a prefab first";
        return false;
    }
    const std::string kept = rotationName(*s.rig, b);
    const std::string name = interact::kBoneRotationPrefix + kept;
    if (!had || had->find(name) < 0) {
        interact::Entry next = had ? *had : interact::Entry{};
        interact::Shape shape;
        shape.name = name;
        shape.kind = interact::ShapeKind::Use;
        shape.bone = kept;
        shape.halfSize = glm::vec3(0.03f);
        const glm::vec3 joint(models->transform(s.instance) * s.bones[size_t(b)][3]);
        shape.position = glm::vec3(glm::inverse(models->transform(s.poseOn)) * glm::vec4(joint, 1.0f));
        next.shapes.push_back(shape);
        // Not a change yet: only the gizmo's handle. The first turn makes it one (the drag's own undo step).
        studioDropTrialBone();
        const bool wasDirty = m_interactDirty;
        scripts->interactions().put(key, next);
        m_interactDirty = wasDirty;
        s.trialKey = key;
        s.trialShape = name;
    } else if (s.trialShape != name) {
        studioDropTrialBone();
    }
    s.boneAim = aim;
    s.boneTip = aim;
    if (!m_hasSelection || m_selected.kind != Item::Kind::Model || m_selected.id != s.poseOn) pickAgain(modelItem(s.poseOn));
    pickInteractShape(name);
    m_tool = aim ? Tool::Move : Tool::Rotate;
    return true;
}

bool EditorModule::studioBoneGizmo(uint32_t instance, GizmoTarget& out) {
    StudioState& s = studio();
    if (m_interShape.rfind(interact::kBoneRotationPrefix, 0) != 0 || instance != s.poseOn || !s.instance || !s.rig) return false;
    auto* models = m_app->getModule<ModelModule>();
    auto* scripts = m_app->getModule<ScriptModule>();
    std::string key;
    const interact::Entry* e = scripts ? scripts->interactionsOf(instance, &key) : nullptr;
    const int i = e ? e->find(m_interShape) : -1;
    if (!models || i < 0) return false;
    const interact::Shape& shape = e->shapes[size_t(i)];
    const int bone = studioBone(*s.rig, shape.bone);
    editor::BoneLine line;
    if (!editor::boneLineOf(*s.rig, worldBones(s.bones, models->transform(s.instance)), bone, line)) return false;
    const glm::mat4 thingAt = models->transform(instance);
    const std::string name = m_interShape;
    // Writes a new turn (the world frame `turned`), keeping the shape at the joint.
    auto write = [this, instance, key, name](const glm::mat3& turned, const glm::vec3& jointNow) {
        auto* sc = m_app->getModule<ScriptModule>();
        auto* m = m_app->getModule<ModelModule>();
        const interact::Entry* cur = sc ? sc->interactions().get(key) : nullptr;
        const int k = cur ? cur->find(name) : -1;
        if (!m || k < 0) return;
        interact::Entry next = *cur;
        const glm::mat4 thing = m->transform(instance);
        interact::Shape& sh = next.shapes[size_t(k)];
        sh.rotationDegrees = interact::turnOfFrame(glm::mat4(glm::transpose(unitFrame(thing)) * turned));
        sh.position = glm::vec3(glm::inverse(thing) * glm::vec4(jointNow, 1.0f));
        sc->interactions().put(key, next);
        m_interactDirty = true;
        if (studio().trialShape == name) studio().trialShape.clear(); // turned: a real change now
        studioPoseTick(false); // posed again now: the next drag step starts from where this one put the bone
    };
    // The tool says how (Kees 2026-11-29: "I press the E, I do not see the gizmo to rotate"): Move (W) drags the tip,
    // every other tool turns the bone about its own joint with the rings (E), as a picked node's gizmo follows W and E.
    s.boneAim = m_tool == Tool::Move;
    // Move keeps the point you picked (Kees 2026-11-29: picked hand_l at the wrist, W sent the handle to the fingertips,
    // "why can I not just move that point that I selected?"). Picked at its joint: a hand's or a foot's joint is its
    // grip or rest point, which the limb's solve follows (hands lead, the body follows), so Move picks that point; any
    // other joint moves by turning the bone above it, as Blender's and Unity's pose modes drag a joint with its parent.
    if (s.boneAim && !s.boneTip) {
        for (const PosePoint& p : kPosePoints)
            if (shape.bone == p.name && p.kind != interact::ShapeKind::Sit && (shape.bone.rfind("hand", 0) == 0 || shape.bone.rfind("foot", 0) == 0)) {
                const std::string point = p.name;
                studioPosePoint(point); // picks it: the caller goes on with that shape's own gizmo
                s.note = "Move picked the " + point + " point: drag it and the " + (point[0] == 'h' ? "arm" : "leg") + " follows. To turn the " + (point[0] == 'h' ? "hand" : "foot") + ", pick its bone and press E.";
                return false;
            }
        const int parent = bone >= 0 ? s.rig->bones[size_t(bone)].parent : -1;
        editor::BoneLine above;
        if (parent >= 0 && editor::boneLineOf(*s.rig, worldBones(s.bones, models->transform(s.instance)), parent, above)) {
            const std::string upName = interact::kBoneRotationPrefix + rotationName(*s.rig, parent);
            out.matrix = glm::translate(glm::mat4(1.0f), line.joint);
            out.allowed = gui::gizmo::Translate | gui::gizmo::Rotate;
            out.fallback = gui::gizmo::Translate;
            out.label = key + ": move joint " + shape.bone;
            out.set = [this, instance, key, parent, upName](const glm::mat4& m) {
                StudioState& st = studio();
                auto* mm = m_app->getModule<ModelModule>();
                auto* sc = m_app->getModule<ScriptModule>();
                if (!mm || !sc || !st.rig) return;
                const interact::Entry* cur = sc->interactions().get(key);
                if (!cur) return;
                interact::Entry next = *cur;
                int k = next.find(upName);
                if (k < 0) { // the bone above has no turn of its own yet: one, at its joint
                    interact::Shape up;
                    up.name = upName;
                    up.kind = interact::ShapeKind::Use;
                    up.bone = upName.substr(std::char_traits<char>::length(interact::kBoneRotationPrefix));
                    up.halfSize = glm::vec3(0.03f);
                    next.shapes.push_back(up);
                    k = int(next.shapes.size()) - 1;
                }
                editor::BoneLine now;
                if (!editor::boneLineOf(*st.rig, worldBones(st.bones, mm->transform(st.instance)), parent, now)) return;
                const glm::mat4 thing = mm->transform(instance);
                interact::Shape& sh = next.shapes[size_t(k)];
                const glm::quat delta = editor::shortestTurn(now.tip - now.joint, glm::vec3(m[3]) - now.joint);
                const glm::mat3 turned = glm::mat3_cast(delta) * unitFrame(thing) * unitFrame(sh.local());
                sh.rotationDegrees = interact::turnOfFrame(glm::mat4(glm::transpose(unitFrame(thing)) * turned));
                sh.position = glm::vec3(glm::inverse(thing) * glm::vec4(now.joint, 1.0f));
                sc->interactions().put(key, next);
                m_interactDirty = true;
                studioPoseTick(false);
            };
            return true;
        }
    }
    if (s.boneAim) {
        // The tip on the gizmo: the bone turns about its joint to point at it.
        out.matrix = glm::translate(glm::mat4(1.0f), line.tip);
        out.allowed = gui::gizmo::Translate | gui::gizmo::Rotate;
        out.fallback = gui::gizmo::Translate;
        out.label = key + ": bone rotation " + shape.bone;
        out.set = [this, bone, write, name, instance](const glm::mat4& m) {
            StudioState& st = studio();
            auto* mm = m_app->getModule<ModelModule>();
            auto* sc = m_app->getModule<ScriptModule>();
            const interact::Entry* cur = sc ? sc->interactionsOf(instance) : nullptr;
            const int k = cur ? cur->find(name) : -1;
            editor::BoneLine now;
            if (!mm || !st.rig || k < 0 || !editor::boneLineOf(*st.rig, worldBones(st.bones, mm->transform(st.instance)), bone, now)) return;
            const glm::quat delta = editor::shortestTurn(now.tip - now.joint, glm::vec3(m[3]) - now.joint);
            const glm::mat3 had = unitFrame(mm->transform(instance)) * unitFrame(cur->shapes[size_t(k)].local());
            write(glm::mat3_cast(delta) * had, now.joint);
        };
    } else {
        // Turned at its joint with the rings.
        out.matrix = glm::translate(glm::mat4(1.0f), line.joint) * glm::mat4(unitFrame(thingAt) * unitFrame(shape.local()));
        out.allowed = gui::gizmo::Translate | gui::gizmo::Rotate;
        out.fallback = gui::gizmo::Rotate;
        out.label = key + ": bone rotation " + shape.bone;
        out.set = [write](const glm::mat4& m) { write(unitFrame(m), glm::vec3(m[3])); };
    }
    return true;
}

void EditorModule::studioHandOff(const std::string& bone, bool aim) {
    StudioState& s = studio();
    auto* models = m_app ? m_app->getModule<ModelModule>() : nullptr;
    if (!models || !s.instance || !s.set || s.clip < 0 || size_t(s.clip) >= s.set->clipCount()) return;
    models->animPlayer(s.instance); // the copy shows among the characters the Clip Viewer lists
    models->setBoneWorldOverride(s.instance, {});
    s.handedOff = true;
    s.playing = false;
    // The Clip Viewer's list looks for animated characters twice a second: when the copy is not on it yet,
    // it waits for it (as KHY_EDITOR_CLIP does) instead of showing the game's character. It lands on the same
    // moment, with the bone picked, so a fix starts where the Studio showed the problem.
    showClipsAt(" #" + std::to_string(s.instance), s.set->clipName(s.clip), s.time, bone, aim);
}

void EditorModule::studioHandles(gui::DrawList dl, const glm::mat4& viewProj, const glm::vec4& rect) {
    StudioState& s = studio();
    auto* models = m_app ? m_app->getModule<ModelModule>() : nullptr;
    auto* scripts = m_app ? m_app->getModule<ScriptModule>() : nullptr;
    if (!models || !scripts || m_gameInput || !s.instance || !s.rig || s.bones.empty() || s.handedOff || !m_showStudio) return;
    const float fs = gui::fontSize();
    const float grab = fs * 0.55f; // how near a click must be, in pixels
    if (!s.poseOn) {
        studioClipHandles(dl, viewProj, rect, grab);
        return;
    }
    const glm::mat4 copyAt = models->transform(s.instance);
    const glm::mat4 thingAt = models->transform(s.poseOn);
    const interact::Entry* own = scripts->interactionsOf(s.poseOn);
    const bool onThing = m_hasSelection && m_selected.kind == Item::Kind::Model && m_selected.id == s.poseOn;
    const std::optional<glm::vec2> click = m_click && !gui::gizmo::isOver() && !gui::gizmo::isUsing() ? m_click : std::nullopt;
    const glm::vec2 mouse = gui::mousePos();
    auto near = [&](const glm::vec2& at) { return glm::length(at - mouse) < grab; };
    const glm::vec2 off(std::nanf(""), std::nanf(""));

    // Every bone: a line, a square at its middle (turn it at its joint), a ring at its tip (drag the tip).
    const std::vector<editor::BoneLine> lines = editor::boneLines(*s.rig, worldBones(s.bones, copyAt));
    std::vector<glm::vec2> mids(lines.size(), off), tips(lines.size(), off);
    const uint32_t lineCol = ui::colour(ui::Colour::Lilac, 0.85f), hot = ui::colour(ui::Colour::Orange, 0.95f);
    int pickedBone = -1;
    if (onThing && m_interShape.rfind(interact::kBoneRotationPrefix, 0) == 0)
        pickedBone = studioBone(*s.rig, m_interShape.substr(std::char_traits<char>::length(interact::kBoneRotationPrefix)));
    for (size_t i = 0; i < lines.size(); ++i) {
        glm::vec2 a, b;
        if (!editor::projectPoint(viewProj, rect, lines[i].joint, a) || !editor::projectPoint(viewProj, rect, lines[i].tip, b)) continue;
        const bool picked = lines[i].bone == pickedBone;
        dl.addLine(a, b, picked ? hot : lineCol, picked ? 3.0f : 1.5f);
        if (!picked && glm::length(b - a) < grab) continue; // too short here to grab apart (a finger from afar): come closer
        mids[i] = 0.5f * (a + b);
        tips[i] = b;
        const float r = fs * (near(mids[i]) || picked ? 0.24f : 0.16f);
        dl.addRectFilled(mids[i] - glm::vec2(r), mids[i] + glm::vec2(r), picked ? hot : lineCol);
        dl.addCircle(b, fs * (near(b) ? 0.26f : 0.18f), picked ? hot : lineCol, 0, 1.5f);
        if (near(mids[i]) || near(b) || picked) {
            const std::string& n = s.rig->bones[size_t(lines[i].bone)].name;
            // A bone's ends and the pose points apart: a hand's bone and its grip point shared a name and a place
            // (Kees 2026-11-29: "they're both hand L").
            // Each end by number (Kees 2026-11-29): .0 its joint (the square turns it there), .1 its tip.
            const bool atTip = picked ? s.boneTip : (near(b) && !near(mids[i]));
            dl.addText(mids[i] + glm::vec2(fs * 0.4f, -fs * 1.1f), picked ? hot : lineCol, (n + (atTip ? ".1" : ".0")).c_str());
            if (picked) // which key does what, beside the gizmo (Kees 2026-11-29 could not find the rings)
                dl.addText(mids[i] + glm::vec2(fs * 0.4f, fs * 0.2f), ui::colour(ui::Colour::Mist),
                           !s.boneTip ? "E: turn it with the rings  ·  W: move this joint"
                           : m_tool == Tool::Rotate ? "E: turn it with the rings  ·  W: drag its tip" : "W: drag its tip  ·  E: turn it with the rings");
        }
    }
    // The pose points: a filled dot when the thing has the shape, a ring when the solve works it out.
    struct Dot {
        glm::vec2 at;
        std::string name;
    };
    std::vector<Dot> dots;
    for (const PosePoint& p : kPosePoints) {
        const std::string name = p.name;
        if (!poseShows(name, s.points.standing)) continue;
        const int i = own ? own->find(name) : -1;
        glm::vec3 at;
        if (i >= 0) {
            at = glm::vec3(interact::shapeWorld(thingAt, own->shapes[size_t(i)])[3]);
        } else {
            const char* j = jointOfPoint(name);
            const int b = studioBone(*s.rig, j ? std::string(j) : name);
            if (b < 0 || size_t(b) >= s.bones.size()) continue;
            at = glm::vec3(copyAt * s.bones[size_t(b)][3]);
        }
        glm::vec2 c;
        if (!editor::projectPoint(viewProj, rect, at, c)) continue;
        const bool picked = onThing && m_interShape == name;
        const uint32_t col = picked ? hot : ui::colour(ui::Colour::Good, 0.95f);
        const float r = fs * (near(c) || picked ? 0.36f : 0.28f);
        if (i >= 0) dl.addCircleFilled(c, r, col);
        else dl.addCircle(c, r, col, 0, 2.0f);
        if (near(c) || picked) dl.addText(c + glm::vec2(fs * 0.45f, -fs * 0.5f), col, (name + " point").c_str());
        dots.push_back({ c, name });
    }
    if (!click) return;
    // A click: the nearest pose point, else the nearest bone handle.
    float best = grab * grab;
    const Dot* dot = nullptr;
    for (const Dot& d : dots)
        if (const float dd = glm::dot(d.at - *click, d.at - *click); dd < best) { best = dd; dot = &d; }
    if (dot) {
        if (studioPosePoint(dot->name) && m_tool == Tool::Select) m_tool = Tool::Move; // Move drags it, Rotate turns it
        m_click.reset(); // this click picked a handle, not a model
        return;
    }
    const editor::BoneHandleHit hit = editor::nearestBoneHandle(mids, tips, *click, grab);
    if (hit.line >= 0) {
        studioPoseBone(lines[size_t(hit.line)].bone, hit.tip);
        m_click.reset();
    }
}

// Playing a clip: the same bone handles. A click hands the copy to the Clip Viewer at this moment with that bone
// picked (its middle: the rings; its tip: aim), where a fix is a key over a frame range, as in Unity's Animation
// window or Unreal's Persona, rather than a second, Studio-only way to change a clip.
void EditorModule::studioClipHandles(gui::DrawList dl, const glm::mat4& viewProj, const glm::vec4& rect, float grab) {
    StudioState& s = studio();
    auto* models = m_app->getModule<ModelModule>();
    if (!s.showBones) return;
    const float fs = gui::fontSize();
    const glm::vec2 mouse = gui::mousePos();
    const glm::vec2 off(std::nanf(""), std::nanf(""));
    const std::vector<editor::BoneLine> lines = editor::boneLines(*s.rig, worldBones(s.bones, models->transform(s.instance)));
    std::vector<glm::vec2> mids(lines.size(), off), tips(lines.size(), off);
    const uint32_t lineCol = ui::colour(ui::Colour::Lilac, 0.6f), hot = ui::colour(ui::Colour::Orange, 0.95f);
    // Where each handle is first, so only the one under the mouse lights up and says what a click does.
    std::vector<std::pair<glm::vec2, glm::vec2>> ends(lines.size(), { off, off });
    for (size_t i = 0; i < lines.size(); ++i) {
        glm::vec2 a, b;
        if (!editor::projectPoint(viewProj, rect, lines[i].joint, a) || !editor::projectPoint(viewProj, rect, lines[i].tip, b)) continue;
        ends[i] = { a, b };
        if (glm::length(b - a) < grab) continue; // too short here to grab apart (a finger from afar): come closer
        mids[i] = 0.5f * (a + b);
        tips[i] = b;
    }
    const editor::BoneHandleHit over = editor::nearestBoneHandle(mids, tips, mouse, grab);
    for (size_t i = 0; i < lines.size(); ++i) {
        const auto& [a, b] = ends[i];
        if (std::isnan(a.x)) continue;
        const bool lit = int(i) == over.line;
        dl.addLine(a, b, lit ? hot : lineCol, lit ? 2.5f : 1.25f);
        if (std::isnan(mids[i].x)) continue;
        const float r = fs * (lit && !over.tip ? 0.22f : 0.13f);
        dl.addRectFilled(mids[i] - glm::vec2(r), mids[i] + glm::vec2(r), lit && !over.tip ? hot : lineCol);
        dl.addCircle(b, fs * (lit && over.tip ? 0.24f : 0.15f), lit && over.tip ? hot : lineCol, 0, 1.25f);
    }
    if (over.line >= 0) {
        const std::string text =
            s.rig->bones[size_t(lines[size_t(over.line)].bone)].name + (over.tip ? ": click to aim it in the Clip Viewer" : ": click to fix it in the Clip Viewer");
        const glm::vec2 at = mouse + glm::vec2(fs * 0.9f, -fs * 1.4f);
        dl.addRectFilled(at - glm::vec2(fs * 0.3f), at + gui::calcTextSize(text.c_str()) + glm::vec2(fs * 0.3f), ui::colour(ui::Colour::Night, 0.85f), fs * 0.25f);
        dl.addText(at, hot, text.c_str());
    }
    if (!m_click || gui::gizmo::isOver() || gui::gizmo::isUsing()) return;
    const editor::BoneHandleHit hit = editor::nearestBoneHandle(mids, tips, *m_click, grab);
    if (hit.line < 0) return;
    studioHandOff(s.rig->bones[size_t(lines[size_t(hit.line)].bone)].name, hit.tip);
    m_click.reset(); // this click picked a bone, not a model
}

// The clip's fixes (made in the Clip Viewer) as bars, a row per bone, with the playhead: where the clip was
// changed, read at a glance as in a dopesheet. A click on a bar hands the copy to the Clip Viewer on that fix.
void EditorModule::studioFixStrip(const std::string& clipName, float rate, int last) {
    StudioState& s = studio();
    const ClipEdit* edit = s.editsOn ? s.editsOn->clip(clipName) : nullptr;
    if (!edit || edit->fixes.empty()) {
        gui::textDisabled("No fixes on this clip: click a bone in the scene to fix it in the Clip Viewer");
        return;
    }
    std::vector<std::string> bones; // a row each, in the order first fixed
    for (const BoneFix& f : edit->fixes)
        if (std::find(bones.begin(), bones.end(), f.bone) == bones.end()) bones.push_back(f.bone);
    const float em = gui::fontSize(), rowH = gui::textLineHeight() + em * 0.2f, nameW = em * 7.0f;
    const glm::vec2 at = gui::cursorScreenPos();
    const float width = std::max(em * 10.0f, gui::contentRegionAvail().x);
    const glm::vec2 size(width, rowH * float(bones.size()));
    gui::invisibleButton("##studiofixes", size);
    const bool hovered = gui::isItemHovered(), clicked = gui::isItemClicked();
    gui::DrawList dl = gui::windowDrawList();
    const float x0 = at.x + nameW, x1 = at.x + width;
    auto xOf = [&](float frame) { return x0 + (x1 - x0) * std::clamp(frame / float(std::max(1, last)), 0.0f, 1.0f); };
    const glm::vec2 mouse = gui::mousePos();
    const BoneFix* under = nullptr;
    for (size_t row = 0; row < bones.size(); ++row) {
        const float y = at.y + rowH * float(row);
        dl.addRectFilled(glm::vec2(x0, y + 1.0f), glm::vec2(x1, y + rowH - 1.0f), ui::colour(ui::Colour::Night, 0.6f));
        dl.addText(glm::vec2(at.x, y), ui::colour(ui::Colour::Muted), bones[row].c_str());
        for (const BoneFix& f : edit->fixes) {
            if (f.bone != bones[row]) continue;
            const glm::vec2 a(xOf(f.from - f.easeIn), y + rowH * 0.2f), b(xOf(f.to + f.easeOut), y + rowH * 0.8f);
            const glm::vec2 fa(xOf(f.from), a.y), fb(xOf(f.to) + 2.0f, b.y);
            const bool over = hovered && mouse.x >= a.x - 2.0f && mouse.x <= b.x + 2.0f && mouse.y >= y && mouse.y < y + rowH;
            if (over) under = &f;
            const ui::Colour c = !f.enabled ? ui::Colour::Muted : over ? ui::Colour::Orange : ui::Colour::Violet;
            dl.addRectFilled(a, b, ui::colour(c, 0.35f), 3.0f); // easing in and out
            dl.addRectFilled(fa, fb, ui::colour(c, 0.9f), 3.0f); // the whole fix
        }
    }
    const float head = xOf(s.time * rate);
    dl.addLine(glm::vec2(head, at.y), glm::vec2(head, at.y + size.y), ui::colour(ui::Colour::Orange), 2.0f);
    if (under) {
        gui::setTooltip("%s, frames %.0f to %.0f%s%s\nClick: open it in the Clip Viewer on this fix", under->bone.c_str(), double(under->from),
                        double(under->to), under->note.empty() ? "" : ": ", under->note.c_str());
        if (clicked) {
            s.time = under->from / rate;
            studioHandOff(under->bone, false);
        }
    } else if (clicked && hovered && mouse.x >= x0) { // the strip as a scrubber, like the frame slider
        s.playing = false;
        s.time = std::floor((mouse.x - x0) / (x1 - x0) * float(last) + 0.5f) / rate;
    }
}

// The clip's events (Unity's animation events, Unreal's anim notifies): a lane of marks under the fixes, one per event,
// at its frame. Double-click the lane (or Add event) to place one at the playhead, drag one to move it, click one to
// pick it and rename or delete it under the lane. Kept in editor_animation.json with the clip's other edits and fired
// in game by every model and player that plays a clip of this name (the AnimEvent hook). One undo step per change.
void EditorModule::studioEventStrip(const std::string& clipName, float rate, int last) {
    StudioState& s = studio();
    const ClipEdit* edit = clipEditsNow().clip(clipName);
    // This frame's own: a button below may take the last event away, and the clip's entry with it (R39).
    const std::vector<ClipEventMark> events = edit ? edit->events : std::vector<ClipEventMark>();
    // Frames on the lane are the clip as played; an event keeps its frame on the clip as authored (a trim moves the lane).
    const float trim = edit && edit->trimmed() ? edit->trimStart : 0.0f;
    if (s.eventPickClip != clipName || s.eventPick >= int(events.size())) { s.eventPick = -1; s.eventDrag = -1; s.eventPickClip = clipName; }
    auto change = [&](const std::string& label, const std::function<void(ClipEdit&)>& apply) { changeClipEdit(clipName, label, apply); };
    auto add = [&](float laneFrame, const std::string& name) {
        const float at = std::round(laneFrame) + trim;
        change("Add event " + name, [&](ClipEdit& e) { e.events.push_back(ClipEventMark{ at, name }); });
        const ClipEdit* now = clipEditsNow().clip(clipName);
        s.eventPick = -1;
        for (size_t i = 0; now && i < now->events.size(); ++i)
            if (now->events[i].frame == at && now->events[i].name == name) s.eventPick = int(i);
        if (s.eventPick >= 0) s.eventRename = name;
    };
    const int playFrame = std::clamp(int(std::floor(s.time * rate + 0.5f)), 0, last);

    // What passed while it played: the name lights up beside the heading, as the game would hear it.
    if (s.playing && s.eventsSeenAt >= 0.0f && !events.empty()) {
        const float a = s.eventsSeenAt * rate + trim, b = s.time * rate + trim;
        for (const ClipEventMark& v : events)
            if ((b >= a && v.frame > a && v.frame <= b) || (b < a && (v.frame > a || v.frame <= b))) { s.eventFired = v.name; s.eventFiredFor = 0.6f; }
    }
    s.eventsSeenAt = s.time;
    s.eventFiredFor = std::max(0.0f, s.eventFiredFor - gui::deltaTime());

    ui::heading(tb::Bolt, "Events");
    if (s.eventFiredFor > 0.0f) {
        gui::sameLine();
        gui::textColored(gui::toVec4(ui::colour(ui::Colour::Orange)), "%s", s.eventFired.c_str());
    }
    gui::setNextItemWidth(gui::fontSize() * 8.0f);
    const bool enter = gui::inputTextWithHint("##studioeventname", "event name", s.eventName, gui::InputTextFlags::EnterReturnsTrue);
    ui::itemTip("The name the next event gets: what the game's AnimEvent hook sees as e.name (footstep, hit, release, sound).");
    gui::sameLine();
    if (gui::beginCombo("##studioeventkinds", "", gui::ComboFlags::NoPreview)) {
        for (const char* n : { "footstep_l", "footstep_r", "hit", "release", "grab", "sound", "swing", "land" })
            if (gui::selectable(n, s.eventName == n)) s.eventName = n;
        gui::endCombo();
    }
    ui::itemTip("Common event names.");
    gui::sameLine();
    gui::beginDisabled(s.eventName.empty());
    if (ui::button(tb::Plus, "Add event", "Puts an event with this name on the frame the playhead is on (Enter in the name does the same, a "
                                          "double-click on the lane puts one there).") ||
        (enter && !s.eventName.empty()))
        add(float(playFrame), s.eventName);
    gui::endDisabled();
    if (clipEditsDirty()) {
        gui::sameLine();
        if (ui::button(tb::DeviceFloppy, "Save##studioevents", "Writes the clip edits (events, fixes, trims) to editor_animation.json (Ctrl+S saves "
                                                             "everything).")) {
            std::string msg;
            saveClipEdits(&msg);
            m_status = msg;
        }
    }

    // The lane.
    const float em = gui::fontSize(), laneH = gui::textLineHeight() + em * 0.5f;
    const glm::vec2 at = gui::cursorScreenPos();
    const float width = std::max(em * 10.0f, gui::contentRegionAvail().x);
    gui::invisibleButton("##studioevents", glm::vec2(width, laneH));
    const bool hovered = gui::isItemHovered(), active = gui::isItemActive();
    const bool clicked = gui::isItemClicked(), doubled = hovered && gui::isMouseDoubleClicked(MouseButton::Left);
    const float x0 = at.x + em * 0.5f, x1 = at.x + width - em * 0.5f;
    auto xOf = [&](float laneFrame) { return x0 + (x1 - x0) * std::clamp(laneFrame / float(std::max(1, last)), 0.0f, 1.0f); };
    auto frameAt = [&](float x) { return std::clamp(std::round((x - x0) / (x1 - x0) * float(last)), 0.0f, float(last)); };
    const glm::vec2 mouse = gui::mousePos();
    gui::DrawList dl = gui::windowDrawList();
    dl.addRectFilled(at, at + glm::vec2(width, laneH), ui::colour(ui::Colour::Night, 0.6f), 3.0f);
    for (int f = 0; f <= last; f += std::max(1, last / 10)) // a tick every tenth of the clip
        dl.addLine(glm::vec2(xOf(float(f)), at.y + laneH * 0.75f), glm::vec2(xOf(float(f)), at.y + laneH), ui::colour(ui::Colour::Muted, 0.6f), 1.0f);
    int under = -1;
    const float r = laneH * 0.32f, cy = at.y + laneH * 0.5f;
    for (size_t i = 0; i < events.size(); ++i) {
        const float lf = int(i) == s.eventDrag ? s.eventDragFrame : events[i].frame - trim;
        if (lf < 0.0f || lf > float(last)) continue; // trimmed away
        const float x = xOf(lf);
        if (hovered && std::abs(mouse.x - x) <= r + 2.0f) under = int(i);
    }
    for (size_t i = 0; i < events.size(); ++i) {
        const float lf = int(i) == s.eventDrag ? s.eventDragFrame : events[i].frame - trim;
        if (lf < 0.0f || lf > float(last)) continue;
        const float x = xOf(lf);
        const bool lit = int(i) == under || int(i) == s.eventPick;
        const ui::Colour c = int(i) == s.eventPick ? ui::Colour::Orange : ui::Colour::Magenta;
        const glm::vec2 p(x, cy);
        dl.addTriangleFilled(p + glm::vec2(0, -r), p + glm::vec2(r, 0), p + glm::vec2(0, r), ui::colour(c, lit ? 1.0f : 0.85f));
        dl.addTriangleFilled(p + glm::vec2(0, -r), p + glm::vec2(-r, 0), p + glm::vec2(0, r), ui::colour(c, lit ? 1.0f : 0.85f));
        const glm::vec2 tp(x + r + 3.0f, at.y + (laneH - gui::textLineHeight()) * 0.5f);
        dl.addText(tp, ui::colour(lit ? ui::Colour::Mist : ui::Colour::Muted), events[i].name.c_str());
    }
    const float head = xOf(s.time * rate);
    dl.addLine(glm::vec2(head, at.y), glm::vec2(head, at.y + laneH), ui::colour(ui::Colour::Orange), 2.0f);
    if (events.empty()) {
        const char* hint = "Double-click to put an event here";
        dl.addText(glm::vec2(x0 + em, at.y + (laneH - gui::textLineHeight()) * 0.5f), ui::colour(ui::Colour::Muted), hint);
    }
    // Press on a mark: pick it and start dragging; press on the lane: scrub. Let go of a dragged mark: one undo step.
    if (clicked) {
        if (under >= 0) {
            s.eventPick = s.eventDrag = under;
            s.eventDragFrame = events[size_t(under)].frame - trim;
            s.eventRename = events[size_t(under)].name;
            s.playing = false;
            s.time = std::max(0.0f, s.eventDragFrame) / rate;
        } else if (!doubled) {
            s.playing = false;
            s.eventPick = -1;
            s.time = frameAt(mouse.x) / rate;
        }
    }
    if (doubled && under < 0) add(frameAt(mouse.x), s.eventName.empty() ? std::string("event") : s.eventName);
    if (s.eventDrag >= 0) {
        if (active) {
            s.eventDragFrame = frameAt(mouse.x);
            s.time = s.eventDragFrame / rate;
        } else {
            const int i = s.eventDrag;
            s.eventDrag = -1;
            const float to = s.eventDragFrame + trim;
            if (i < int(events.size()) && events[size_t(i)].frame != to) {
                const std::string name = events[size_t(i)].name;
                change("Move event " + name, [&](ClipEdit& e) { e.events[size_t(i)].frame = to; });
                const ClipEdit* now = clipEditsNow().clip(clipName);
                for (size_t k = 0; now && k < now->events.size(); ++k)
                    if (now->events[k].frame == to && now->events[k].name == name) s.eventPick = int(k);
            }
        }
    }
    if (under >= 0 && s.eventDrag < 0)
        gui::setTooltip("%s on frame %.0f\nDrag to move it, click to pick it (rename or delete it below)", events[size_t(under)].name.c_str(),
                        double(events[size_t(under)].frame - trim));
    else if (hovered && under < 0 && s.eventDrag < 0)
        gui::setTooltip("Frame %.0f: double-click to put an event \"%s\" here, click to go there", double(frameAt(mouse.x)), s.eventName.c_str());

    // The picked one.
    const ClipEdit* now = clipEditsNow().clip(clipName);
    if (!now || s.eventPick < 0 || s.eventPick >= int(now->events.size())) {
        if (now && !now->events.empty()) gui::textDisabled("%zu event%s on this clip: click one to rename, move or delete it", now->events.size(),
                                                           now->events.size() == 1 ? "" : "s");
        return;
    }
    const int pick = s.eventPick;
    const ClipEventMark picked = now->events[size_t(pick)];
    gui::setNextItemWidth(em * 8.0f);
    gui::inputText("##studioeventrename", s.eventRename);
    ui::itemTip("The picked event's name: press Enter or click away to keep it.");
    if (gui::isItemDeactivatedAfterEdit() && !s.eventRename.empty() && s.eventRename != picked.name)
        change("Rename event " + picked.name, [&](ClipEdit& e) { e.events[size_t(pick)].name = s.eventRename; });
    gui::sameLine();
    int frame = int(picked.frame - trim);
    gui::setNextItemWidth(em * 6.0f);
    if (gui::inputInt("##studioeventframe", &frame, 1, 5, gui::InputTextFlags::EnterReturnsTrue)) {
        const float to = float(std::clamp(frame, 0, last)) + trim;
        if (to != picked.frame) {
            change("Move event " + picked.name, [&](ClipEdit& e) { e.events[size_t(pick)].frame = to; });
            const ClipEdit* again = clipEditsNow().clip(clipName);
            for (size_t k = 0; again && k < again->events.size(); ++k)
                if (again->events[k].frame == to && again->events[k].name == picked.name) s.eventPick = int(k);
            s.playing = false;
            s.time = (to - trim) / rate;
        }
    }
    ui::itemTip("Its frame (the arrows step one, Ctrl+arrows five).");
    gui::sameLine();
    if (ui::button(tb::Trash, "Delete event", "Takes the picked event off the clip (Ctrl+Z brings it back).")) {
        change("Delete event " + picked.name, [&](ClipEdit& e) { e.events.erase(e.events.begin() + pick); });
        s.eventPick = -1;
    }
}

// ---- Hold in hand: a thing in the copy's hand while a clip plays, and the bones that keep still while it is held.

void EditorModule::studioLetGo() {
    StudioState& s = studio();
    auto* models = m_app ? m_app->getModule<ModelModule>() : nullptr;
    if (models && s.holding && models->instanceModel(s.holding) != 0) {
        models->detach(s.holding);
        if (s.holdingOwn) models->remove(s.holding);
        else models->setTransform(s.holding, s.holdFrom);
    }
    s.holding = 0;
    s.holdingOwn = false;
}

bool EditorModule::studioHold(uint32_t thing) {
    StudioState& s = studio();
    auto* models = m_app ? m_app->getModule<ModelModule>() : nullptr;
    auto* scripts = m_app ? m_app->getModule<ScriptModule>() : nullptr;
    if (!models || !scripts || !s.rig || !s.instance || !thing || thing == s.instance || !models->instanceModel(thing)) return false;
    studioLetGo();
    int hand = studioBone(*s.rig, "hand_r");
    if (hand < 0) hand = studioBone(*s.rig, "hand_l");
    if (hand < 0) {
        s.note = "This body has no hand bone (hand_r or hand_l) to hold it in";
        return false;
    }
    // The hand on the thing's grab point (Interactions), else on its origin.
    glm::mat4 grip(1.0f);
    float radius = 0.02f;
    if (const interact::Entry* e = scripts->interactionsOf(thing))
        if (const interact::Shape* g = e->firstOf(interact::ShapeKind::Grab)) {
            grip = g->local();
            radius = holdRadiusOf(*g);
        }
    // the palm socket as the game measures it (Kees 9 Dec 21:31: the copy held it off the hand bone itself, so what he
    // placed here was not what the game showed, and the ghost hand did not match the real one)
    glm::mat4 palm(1.0f);
    if (const ModelData* full = models->model(models->instanceModel(s.instance))) {
        const HandRig rig = makeHandRig(*full, s.rig->bones[size_t(hand)].name.find("_l") != std::string::npos);
        if (rig.valid() && rig.hand == hand) palm = rig.palm;
    }
    s.holdFrom = models->transform(thing);
    s.holdPalm = palm;
    s.holdRadius = radius;
    models->attach(thing, s.instance, hand, palmOut(palm, radius) * glm::inverse(grip));
    s.holdHand = hand;
    s.holdGrip = grip;
    s.holding = thing;
    s.note.clear();
    return true;
}

void EditorModule::studioHoldStill(const AnimationSet& set) {
    StudioState& s = studio();
    auto* scripts = m_app ? m_app->getModule<ScriptModule>() : nullptr;
    const interact::Entry* e = scripts ? scripts->interactionsOf(s.holding) : nullptr;
    if (!e || (e->stillBones.empty() && e->holdPose.empty()) || !s.rig) return;
    if (s.standFor != s.rig.get()) {
        s.standFor = s.rig.get();
        s.standPose.clear();
        for (size_t c = 0; c < set.clipCount(); ++c) // the idle's first frame, as the game's body keeps
            if (set.clipName(int(c)).find("Idle") != std::string::npos) {
                set.sample(int(c), 0.0f, true, s.standPose);
                break;
            }
        if (s.standPose.empty()) s.standPose = set.restPose();
    }
    Pose pose;
    set.sample(s.clip, s.time, s.loop, pose);
    holdBonesStill(*s.rig, pose, s.standPose, e->stillBones);
    turnBones(*s.rig, pose, e->holdPose); // the arm as you posed it for this thing
    std::vector<glm::mat4> locals;
    poseToLocals(pose, locals);
    s.bones = editor::modelSpaceBones(*s.rig, locals);
}

void EditorModule::studioHoldSection() {
    StudioState& s = studio();
    auto* models = m_app ? m_app->getModule<ModelModule>() : nullptr;
    auto* scripts = m_app ? m_app->getModule<ScriptModule>() : nullptr;
    if (!models || !scripts || !s.rig) return;
    if (s.holding && models->instanceModel(s.holding) == 0) s.holding = 0; // the thing was removed
    if (!ui::section(tb::Hammer, "Hold in hand", s.holding != 0,
                     "Put a thing from the scene in the copy's hand and play a clip (a run) to see how the arm carries it. Tick the "
                     "bones that should keep still while it is held: they keep the standing pose instead of swinging. The list is the "
                     "thing's own (Interactions \"still\"), so every copy of it and the game's player use it. Save interactions keeps it."))
        return;
    studioToolList();
    const bool pickedThing = m_hasSelection && m_selected.kind == Item::Kind::Model && m_selected.id != s.instance && m_selected.id != s.holding &&
                             models->instanceModel(m_selected.id) != 0;
    gui::beginDisabled(!pickedThing);
    if (ui::button(tb::HandGrab, "Hold the picked thing", pickedThing ? "Put the thing picked in the scene in the copy's right hand, on its grab point."
                                                                        : "Pick a tool or weapon in the scene first."))
        studioHold(m_selected.id);
    gui::endDisabled();
    if (!s.holding) {
        gui::textDisabled("Pick the thing in the scene, then press Hold the picked thing, and play a clip such as a run.");
        ui::endSection();
        return;
    }
    gui::sameLine();
    if (ui::button(tb::X, "Let go", "Put the thing back where it stood in the scene.")) {
        studioLetGo();
        ui::endSection();
        return;
    }
    std::string key;
    const interact::Entry* had = scripts->interactionsOf(s.holding, &key);
    const std::string thing = fs::path(models->modelPath(models->instanceModel(s.holding))).stem().string();
    gui::text("Holding %s", thing.c_str());
    studioPlaceInHandFields();
    gui::checkbox("Show still bones kept still", &s.stillPreview);
    ui::explain("Show still bones kept still", "On: the ticked bones keep the standing pose while the clip plays, as in the game. Off: the clip "
                                               "as it is, to compare.");
    if (key.empty()) {
        ui::message(ui::Colour::Warn, "This thing has no asset to keep a list under: make it a prefab first.");
        ui::endSection();
        return;
    }
    ui::heading(tb::Lock, "Keep still while held");
    const float fs = gui::fontSize();
    gui::beginChild("##holdstill", glm::vec2(0.0f, fs * 12.0f), gui::ChildFlags::Borders);
    std::vector<int> depth(s.rig->bones.size(), 0);
    for (size_t b = 0; b < s.rig->bones.size(); ++b) {
        const int p = s.rig->bones[b].parent;
        depth[b] = p >= 0 && size_t(p) < b ? depth[size_t(p)] + 1 : 0;
    }
    // The tree's guide lines (ui::treeGuide), over the rows that are listed (a bone with no key has none).
    std::vector<size_t> listed;
    std::vector<int> listedDepth;
    for (size_t b = 0; b < s.rig->bones.size(); ++b)
        if (!boneKey(*s.rig, int(b)).empty()) {
            listed.push_back(b);
            listedDepth.push_back(std::min(depth[b], 24));
        }
    const std::vector<gui::edges::TreeRow> guides = gui::edges::treeRows(listedDepth);
    for (size_t li = 0; li < listed.size(); ++li) {
        const size_t b = listed[li];
        const std::string bkey = boneKey(*s.rig, int(b));
        const std::vector<std::string> now = had ? had->stillBones : std::vector<std::string>{};
        bool still = false;
        for (const std::string& n : now)
            if (boneOfKey(*s.rig, n) == int(b)) still = true;
        gui::pushId(int(b));
        const glm::vec2 rowAt = gui::cursorScreenPos();
        gui::setCursorPosX(gui::cursorPosX() + float(listedDepth[li]) * fs * kBoneIndent);
        const bool ticked = gui::checkbox(s.rig->bones[b].name.c_str(), &still);
        boneTreeGuide(guides[li], rowAt, fs);
        if (ticked) {
            interact::Entry next = had ? *had : interact::Entry{};
            std::vector<std::string> list;
            for (const std::string& n : next.stillBones)
                if (boneOfKey(*s.rig, n) != int(b)) list.push_back(n);
            if (still) list.push_back(bkey);
            next.stillBones = list;
            studioPut(key, had ? *had : interact::Entry{}, next, std::string(still ? "keep " : "free ") + bkey);
            had = scripts->interactionsOf(s.holding, &key);
        }
        gui::popId();
    }
    gui::endChild();
    gui::textDisabled("Ticked bones keep still; their children follow (a still forearm carries the hand). Save interactions keeps the list.");

    // The arm's pose while it holds this (Kees 2026-11-30: "edit the hammer's idle in the pose editor"): each still bone
    // (and any bone already turned) gets a turn of its own, on top of how the body holds it, kept with the thing.
    ui::heading(tb::Rotate, "Arm pose while held");
    ui::explain("Arm pose while held", "Turn the holding arm's bones to the pose you want for this thing: pitch, yaw and roll in degrees, in "
                                       "each bone's own axes, on top of how the body holds it. Drag a number, or Ctrl+click it to type. The copy "
                                       "shows it at once (Show still bones kept still on); the game's player holds it the same way. Ctrl+Z "
                                       "takes a drag back; Save interactions keeps it.");
    had = scripts->interactionsOf(s.holding, &key);
    std::vector<std::string> rows = had ? had->stillBones : std::vector<std::string>{};
    if (had)
        for (const auto& [bone, turn] : had->holdPose)
            if (std::find(rows.begin(), rows.end(), bone) == rows.end()) rows.push_back(bone);
    if (rows.empty()) gui::textDisabled("Tick a bone above (upperarm_r, lowerarm_r, hand_r) to pose it here.");
    static bool dragging = false;
    static std::string dragKey;
    static interact::Entry dragBefore;
    for (const std::string& bone : rows) {
        gui::pushId(bone.c_str());
        glm::vec3 turn(0.0f);
        if (had)
            if (const auto it = had->holdPose.find(bone); it != had->holdPose.end()) turn = it->second;
        gui::text("%s", bone.c_str());
        gui::sameLine(fs * 7.0f);
        gui::setNextItemWidth(-fs * 2.2f);
        if (gui::dragFloat3("##turn", &turn.x, 0.5f, -180.0f, 180.0f, "%.1f deg")) {
            interact::Entry next = had ? *had : interact::Entry{};
            if (turn == glm::vec3(0.0f)) next.holdPose.erase(bone);
            else next.holdPose[bone] = turn;
            if (!dragging) {
                dragging = true;
                dragKey = key;
                dragBefore = had ? *had : interact::Entry{};
            }
            scripts->interactions().put(key, next);
            m_interactDirty = true;
            had = scripts->interactionsOf(s.holding, &key);
        }
        ui::tip("Pitch (about x), yaw (about y), roll (about z), degrees, in this bone's own axes.");
        gui::sameLine();
        if (ui::iconButton(tb::Refresh, "reset", "Back to how the body holds it (no turn of its own).") && had && had->holdPose.count(bone)) {
            interact::Entry next = *had;
            next.holdPose.erase(bone);
            studioPut(key, *had, next, "reset hold pose " + bone);
            had = scripts->interactionsOf(s.holding, &key);
        }
        gui::popId();
    }
    if (dragging && !gui::isAnyItemActive()) {
        dragging = false;
        if (const interact::Entry* now = scripts->interactions().get(dragKey)) studioPut(dragKey, dragBefore, *now, "hold pose");
    }
    studioCarryAndWorn(key);
    ui::endSection();
}

// The game's tools (Kees 2026-12-06: "you now added a power tool, let me correct the hand poses and see where the hand will
// be placed when you equip the item and what the idle pose is"): every thing the game's interactions.json knows as held
// (tagged tool, weapon or holdable, or with a grab point, or a carry or worn of its own). Hold one on the copy (made for
// it, gone again on Let go) to pose it while a clip plays, or try it on the game's player, who follows every edit here.
void EditorModule::studioToolList() {
    StudioState& s = studio();
    auto* models = m_app ? m_app->getModule<ModelModule>() : nullptr;
    auto* scripts = m_app ? m_app->getModule<ScriptModule>() : nullptr;
    if (!models || !scripts) return;
    std::vector<std::string> tools;
    for (const auto& [key, e] : scripts->interactions().all()) {
        if (key.rfind("copy:", 0) == 0 || key.rfind("prefab:", 0) == 0) continue;
        if (e.hasTag("tool") || e.hasTag("weapon") || e.hasTag("holdable") || e.firstOf(interact::ShapeKind::Grab) || !e.carry.empty() ||
            !e.worn.empty())
            tools.push_back(key);
    }
    // One sent here from the Assets view (See it held) is listed too, tagged or not.
    if (!s.toolPick.empty() && std::find(tools.begin(), tools.end(), s.toolPick) == tools.end()) tools.push_back(s.toolPick);
    ui::heading(tb::Hammer, "The game's tools");
    ui::explain("The game's tools", "Every thing this game's interactions.json knows as held: tagged tool, weapon or holdable, or "
                                    "with a grab point. Tag a thing tool in the Interactions tab to add it here.");
    if (tools.empty()) {
        gui::textDisabled("None yet: tag a thing tool (Interactions tab), or hold one from the scene below.");
        return;
    }
    const float fs = gui::fontSize();
    auto shortName = [](const std::string& key) { return fs::path(key).stem().string(); };
    if (std::find(tools.begin(), tools.end(), s.toolPick) == tools.end()) s.toolPick = tools.front();
    gui::setNextItemWidth(fs * 14.0f);
    if (gui::beginCombo("##studiotool", shortName(s.toolPick).c_str())) {
        for (const std::string& k : tools)
            if (gui::selectable((shortName(k) + "##" + k).c_str(), k == s.toolPick)) s.toolPick = k;
        gui::endCombo();
    }
    ui::tip(s.toolPick.c_str());
    gui::sameLine();
    gui::beginDisabled(!s.instance);
    if (ui::button(tb::HandGrab, "Hold on the copy", s.instance ? "Put this tool in the copy's hand, on its grab point, and pose it there."
                                                                  : "Stage a character first (top left)."))
        studioHoldAsset(s.toolPick, false);
    gui::endDisabled();
    gui::sameLine();
    if (ui::button(tb::Walk, "Try on the player", "The game's player takes this tool now (player.hold with its grab point), so you see the "
                                                     "carry, the rest pose and where it hangs as the game shows them. Every change here shows on it."))
        studioHoldAsset(s.toolPick, true);
}

void EditorModule::studioHoldAsset(const std::string& key, bool onPlayer) {
    StudioState& s = studio();
    auto* models = m_app ? m_app->getModule<ModelModule>() : nullptr;
    auto* scripts = m_app ? m_app->getModule<ScriptModule>() : nullptr;
    if (!models || !scripts || key.empty()) return;
    s.toolPick = key;
    if (onPlayer) {
        std::string lua = "player.hold(models.load(\"";
        for (char c : key) {
            if (c == '"' || c == '\\') lua += '\\';
            lua += c;
        }
        lua += "\"), { grab = true })";
        if (!scripts->vm().runString(lua, "editor")) m_status = "The game has no player to try it on (player.hold failed).";
        return;
    }
    studioOpenTab(1); // Holding
    if (!s.instance) {
        s.note = "Stage a character (top left), then press Hold on the copy.";
        return;
    }
    std::string why;
    const ModelModule::ModelId model = scripts->loadAsset(key, &why);
    if (!model) s.note = "Can't load " + key + ": " + why;
    else if (const ModelModule::InstanceId copy = models->spawn(model)) {
        if (studioHold(copy)) s.holdingOwn = true;
        else models->remove(copy);
    }
}

// How the held thing is carried at rest and where it hangs when the hands are needed (interactions.json "carry" and
// "worn"). Each value is the game's own until set here; the reset button gives it back to the game.
void EditorModule::studioCarryAndWorn(const std::string& key) {
    auto* scripts = m_app ? m_app->getModule<ScriptModule>() : nullptr;
    if (!scripts || key.empty()) return;
    const interact::Entry* had = scripts->interactions().get(key);
    const interact::Entry before = had ? *had : interact::Entry{};
    interact::Entry next = before;
    const float fs = gui::fontSize();
    static bool dragging = false;
    static std::string dragKey;
    static interact::Entry dragBefore;
    bool changed = false, changedNow = false; // changedNow: a click, one undo step at once (a drag waits for its end)
    auto label = [&](const char* text) {
        gui::text("%s", text);
        gui::sameLine(fs * 9.0f);
    };
    auto reset = [&](const char* id, bool isSet, auto&& clear) {
        gui::sameLine();
        gui::beginDisabled(!isSet);
        if (ui::iconButton(tb::Refresh, id, "Back to the game's own value (its script's).")) {
            clear();
            changedNow = true;
        }
        gui::endDisabled();
    };
    auto yesNo = [&](const char* text, const char* id, std::optional<bool>& v, const char* yes, const char* no, const char* tip) {
        label(text);
        gui::setNextItemWidth(fs * 10.0f);
        if (gui::beginCombo(id, v ? (*v ? yes : no) : "Game's own")) {
            if (gui::selectable(yes, v && *v)) { v = true; changedNow = true; }
            if (gui::selectable(no, v && !*v)) { v = false; changedNow = true; }
            gui::endCombo();
        }
        ui::tip(tip);
        reset((std::string(id) + "r").c_str(), v.has_value(), [&] { v.reset(); });
    };
    auto number = [&](const char* text, const char* id, std::optional<float>& v, float shown, float speed, float lo, float hi, const char* fmt,
                      const char* tip) {
        label(text);
        float x = v.value_or(shown);
        gui::setNextItemWidth(fs * 10.0f);
        const bool own = !v; // the game's value: greyed
        if (own) gui::pushStyleVar(gui::StyleVar::Alpha, 0.55f);
        if (gui::dragFloat(id, &x, speed, lo, hi, fmt)) {
            v = std::clamp(x, lo, hi);
            changed = true;
        }
        if (own) gui::popStyleVar();
        ui::tip(tip);
        reset((std::string(id) + "r").c_str(), v.has_value(), [&] { v.reset(); });
    };

    ui::heading(tb::HandGrab, "Carried at rest");
    ui::explain("Carried at rest", "How the body carries this when it is in the hand but not in use. Greyed values are the game's own; "
                                   "drag one to set it for this thing (every game that holds it uses it), the arrow gives it back. "
                                   "Try it on the player to see it as the game does; Save interactions (Ctrl+S) keeps it.");
    interact::Carry& c = next.carry;
    yesNo("Where", "##carrylow", c.low, "Low, arm hanging", "Up in front", "Low: at the side, the arm hanging (a hammer, a lantern). Up: held in front.");
    number("Rest tilt", "##carrytilt", c.restTilt, 0.0f, 0.5f, 0.0f, 170.0f, "%.0f deg",
           "While low: how far the handle leans forward from upright (0 upright, 90 level, 125 forward and down as a tool rests).");
    yesNo("Hand", "##carryhand", c.leftHand, "Left", "Right", "Which hand carries it.");
    yesNo("Hands", "##carrytwo", c.twoHands, "Both hands", "One hand", "Both: the upper hand at the grab point, the other at Support (or a grab shape called bottom).");
    number("Support", "##carrysupport", c.support, 0.06f, 0.005f, 0.0f, 1.0f, "%.2f of its length",
           "With both hands and no bottom grab shape: where the second hand goes, from the end of the handle.");
    number("Weight", "##carrykg", c.kg, 1.5f, 0.05f, 0.0f, 500.0f, "%.2f kg", "How heavy it feels: the arm sags and the swing slows with it.");

    ui::heading(tb::Backpack, "Worn when the hands are needed");
    ui::explain("Worn when the hands are needed", "Where it goes while the body carries something else (player.stow): a hip, hanging "
                                                  "from the belt and swinging like keys on a ring, or the back.");
    interact::Worn& w = next.worn;
    {
        label("Where");
        const char* names[] = { "hip_right", "hip_left", "back" };
        const char* shown[] = { "Right hip", "Left hip", "Back" };
        int at = -1;
        for (int i = 0; i < 3; ++i)
            if (w.slot && *w.slot == names[i]) at = i;
        gui::setNextItemWidth(fs * 10.0f);
        if (gui::beginCombo("##wornslot", at >= 0 ? shown[at] : "Game's own")) {
            for (int i = 0; i < 3; ++i)
                if (gui::selectable(shown[i], at == i)) {
                    w.slot = names[i];
                    changedNow = true;
                }
            gui::endCombo();
        }
        ui::tip("Right or left hip (hanging from the belt), or the back.");
        reset("##wornslotr", w.slot.has_value(), [&] { w.slot.reset(); });
    }
    yesNo("Swings", "##wornswing", w.swing, "Swings", "Stays still", "On a hip: it swings with the body as it walks and runs.");
    number("Spring", "##wornspring", w.spring, 22.0f, 0.2f, 0.0f, 400.0f, "%.1f /s2", "How hard it swings back to hanging straight.");
    number("Damping", "##worndamp", w.damping, 2.5f, 0.05f, 0.0f, 50.0f, "%.2f /s", "How fast the swinging dies down.");
    number("Swings at most", "##wornmax", w.maxAngle, 40.0f, 0.5f, 0.0f, 90.0f, "%.0f deg", "It swings no further than this from hanging straight.");
    number("Tilt out", "##worntilt", w.tiltOut, 10.0f, 0.5f, -45.0f, 45.0f, "%.0f deg", "Hanging, its bottom out from the leg (it clears the thigh).");
    number("Loop below top", "##wornloop", w.loopBelowTop, 0.06f, 0.002f, -0.5f, 0.5f, "%.3f m", "The belt loop under the thing's top (its head rests on it).");
    number("Out from hip", "##wornout", w.out, 0.09f, 0.002f, -0.3f, 0.3f, "%.3f m", "The belt loop out from the hip's skin.");
    // The worn spot as a handle in the scene: the player wearing this on a hip reports where (khy::ShownEquip).
    m_wornGizmoKey = key;
    m_wornGizmoFrame = gui::frameCount();
    ShownEquip shownNow;
    if (shownEquip(key, EquipSlot::HipRight, shownNow) || shownEquip(key, EquipSlot::HipLeft, shownNow))
        ui::hintf("Worn on the player now: with the Move tool (W) drag the handle at its top in the scene to set Loop below top and Out from hip.");
    else
        ui::hintf("Try it on the player and let it hang on a hip (player.stow) to place it with a handle in the scene.");

    if (changedNow) {
        studioPut(key, before, next, "carry and worn");
    } else if (changed) {
        if (!dragging) {
            dragging = true;
            dragKey = key;
            dragBefore = before;
        }
        scripts->interactions().put(key, next);
        m_interactDirty = true;
    }
    if (dragging && !gui::isAnyItemActive()) {
        dragging = false;
        if (const interact::Entry* now = scripts->interactions().get(dragKey)) studioPut(dragKey, dragBefore, *now, "carry and worn");
    }
}

// The gizmo on where the player's tool hangs (the Holding tab's worn values showing): its top in the hip's socket, up by
// Loop below top and out by Out from hip. Dragging it writes both, as dragging the two numbers does; Ctrl+S keeps them.
bool EditorModule::studioWornGizmo(GizmoTarget& out) {
    auto* scripts = m_app ? m_app->getModule<ScriptModule>() : nullptr;
    if (!scripts || m_wornGizmoKey.empty() || gui::frameCount() - m_wornGizmoFrame > 2) return false; // the section is not showing
    ShownEquip shown;
    if (!shownEquip(m_wornGizmoKey, EquipSlot::HipRight, shown) && !shownEquip(m_wornGizmoKey, EquipSlot::HipLeft, shown)) return false;
    glm::mat4 hip = shown.parent;
    for (int c = 0; c < 3; ++c) hip[c] = glm::vec4(glm::normalize(glm::vec3(hip[c])), 0.0f); // axes only: metres stay metres
    out.matrix = hip * shown.own;
    out.allowed = gui::gizmo::Translate;
    out.fallback = gui::gizmo::Translate;
    out.label = m_wornGizmoKey + ": where it hangs";
    const std::string key = m_wornGizmoKey;
    out.set = [this, key, hip](const glm::mat4& m) {
        auto* sc = m_app ? m_app->getModule<ScriptModule>() : nullptr;
        if (!sc) return;
        const glm::vec3 at(glm::inverse(hip) * m[3]);
        const interact::Entry* had = sc->interactions().get(key);
        interact::Entry next = had ? *had : interact::Entry{};
        next.worn.loopBelowTop = std::clamp(at.y, -0.5f, 0.5f);
        next.worn.out = std::clamp(at.z, -0.3f, 0.3f);
        sc->interactions().put(key, next);
        m_interactDirty = true; // Save interactions (Ctrl+S) keeps it
    };
    // Undo as the two values, never a world matrix: the body under the tool moves between the drag and an undo.
    out.save = [this, key] {
        auto* sc = m_app ? m_app->getModule<ScriptModule>() : nullptr;
        const interact::Entry* e = sc ? sc->interactions().get(key) : nullptr;
        auto one = [](const std::optional<float>& v) { return v ? khy::floatText(double(*v)) : std::string("-"); };
        return e ? one(e->worn.loopBelowTop) + " " + one(e->worn.out) : std::string("- -");
    };
    out.load = [this, key](const std::string& text) {
        auto* sc = m_app ? m_app->getModule<ScriptModule>() : nullptr;
        if (!sc) return;
        const interact::Entry* had = sc->interactions().get(key);
        interact::Entry next = had ? *had : interact::Entry{};
        const size_t space = text.find(' ');
        auto one = [](const std::string& word) { return word.empty() || word == "-" ? std::optional<float>() : std::optional<float>(std::stof(word)); };
        next.worn.loopBelowTop = one(text.substr(0, space));
        next.worn.out = one(space == std::string::npos ? std::string() : text.substr(space + 1));
        sc->interactions().put(key, next);
        m_interactDirty = true;
    };
    return true;
}

void EditorModule::studioPoseSection() {
    StudioState& s = studio();
    auto* models = m_app ? m_app->getModule<ModelModule>() : nullptr;
    auto* scripts = m_app ? m_app->getModule<ScriptModule>() : nullptr;
    if (!models || !scripts) return;
    if (!ui::section(tb::SteeringWheel, "Pose on a thing", s.poseOn != 0,
                     "Seat the copy on a vehicle, chair or box and set where its hips, hands and feet go, with the gizmo. The points are the "
                     "thing's Interactions shapes (seat, hand_l, hand_r, foot_l, foot_r, and elbow and knee hints): every copy of it and "
                     "the game's rider use them. Save interactions keeps them."))
        return;
    studioPoseBody();
    ui::endSection();
}

void EditorModule::studioPoseBody() {
    StudioState& s = studio();
    auto* models = m_app->getModule<ModelModule>();
    auto* scripts = m_app->getModule<ScriptModule>();
    const bool pickedThing = m_hasSelection && m_selected.kind == Item::Kind::Model && m_selected.id != s.instance && m_selected.id != s.poseOn &&
                             models->instanceModel(m_selected.id) != 0;
    gui::beginDisabled(!pickedThing);
    if (ui::button(tb::Pointer, "Use the picked thing", pickedThing ? "Seat the copy on the thing picked in the scene (a bike, a chair, a box)."
                                                                     : "Pick a vehicle, chair or box in the scene first."))
        studioPoseOn(m_selected.id);
    gui::endDisabled();
    if (s.poseOn) {
        gui::sameLine();
        if (ui::button(tb::X, "Stop posing", "Take the copy off the thing and back to the clips.")) {
            studioStage(false);
            studioDropTrialBone();
            if (m_interShape.rfind(interact::kBoneRotationPrefix, 0) == 0) m_interShape.clear(); // no rings left behind
            s.poseOn = 0;
            if (auto* m = m_app->getModule<ModelModule>()) m->setTransform(s.instance, studioPlace());
            return;
        }
    }
    if (!s.poseOn) {
        gui::textDisabled("Pick the thing in the scene, then press Use the picked thing.");
        return;
    }
    const interact::Entry* own = scripts->interactionsOf(s.poseOn);
    const std::string thing = fs::path(models->modelPath(models->instanceModel(s.poseOn))).stem().string();
    gui::text("On %s", thing.c_str());
    gui::sameLine();
    gui::textDisabled("(%s)", s.poseKey.c_str());
    bool stage = s.stage;
    if (ui::toggle(tb::Square, "Plain stage", &stage, "Plain stage",
                   "Pose away from the level: the thing and the character go to an empty spot with only the ground grid, everything else is "
                   "hidden. Press it again (or Stop posing) and the thing is back where it was. The points are the thing's own, so they are "
                   "the same here and in the game; Save interactions keeps them."))
        studioStage(stage);
    gui::sameLine();
    if (ui::button(tb::Map, "Interaction scene",
                   "A scene of its own for this thing (scenes/interaction_<thing>.scene.json): the thing where it stands and the game's "
                   "start in front of it, at its stand. It opens at once (the open scene asks to be saved first when it has changes). "
                   "Play (F5) there to try it in the game; the game's scripts run as in every scene."))
        studioInteractionScene();
    // The clip it sits in: the seat's own (interactions.json "clip"), picked from the body's clips; none picked, the
    // first of RiderRig::kDefaultSitClips the body has. Nothing about the clip is fixed in code (pass 2026-11-29).
    if (s.rider) {
        const std::vector<std::string> clips = s.rider->clipNames();
        std::string defaults;
        if (s.points.standing)
            for (const char* d : RiderRig::kDefaultStandClips) defaults += (defaults.empty() ? "" : ", then ") + std::string(d);
        else
            for (const char* d : RiderRig::kDefaultSitClips) defaults += (defaults.empty() ? "" : ", then ") + std::string(d);
        const std::string now = s.points.clip.empty() ? "Default (" + defaults + ")" : s.points.clip;
        ui::fieldLabel(s.points.standing ? "Standing clip" : "Sitting clip");
        gui::setNextItemWidth(-1.0f);
        if (gui::beginCombo("##sitclip", now.c_str())) {
            if (gui::selectable(("Default (" + defaults + ")").c_str(), s.points.clip.empty())) studioSitClip(std::string());
            for (const std::string& c : clips)
                if (gui::selectable(c.c_str(), c == s.points.clip)) studioSitClip(c);
            gui::endCombo();
        }
        ui::tip("The clip the body sits in on this thing, kept on its seat in interactions.json (\"clip\"); every copy of the thing "
                "and the game's rider use it. Default: the first of these the body has.");
        if (s.rider->clip() < 0)
            gui::textColored(gui::toVec4(ui::colour(ui::Colour::Warn)), "%s has no clip by that name: it sits in its rest pose", s.label.c_str());
    }
    for (const PosePoint& p : kPosePoints) {
        if (!poseShows(p.name, s.points.standing)) continue;
        gui::pushId(p.name);
        const bool mine = own && own->find(p.name) >= 0;
        bool guessed = false;
        for (const interact::Shape& g : s.guesses) guessed = guessed || g.name == p.name;
        const bool onGizmo = m_interShape == p.name && m_hasSelection && m_selected.id == s.poseOn;
        if (gui::selectable(p.name, onGizmo, 0, glm::vec2(gui::fontSize() * 6.0f, 0.0f))) studioPosePoint(p.name);
        ui::tip(p.what);
        gui::sameLine();
        // The words are part of the row: clicking them picks the point too.
        const char* state = mine ? "set on this thing" : guessed ? "first guess from the vehicle's parts" : "worked out (click to set it yourself)";
        gui::pushStyleColor(gui::StyleColor::Text, mine ? ui::colour(ui::Colour::Good) : gui::colorU32(gui::StyleColor::TextDisabled));
        if (gui::selectable(state, onGizmo)) studioPosePoint(p.name);
        gui::popStyleColor();
        // Back to the default (Kees 2026-11-29: "see the default position and then adjust it from the default"): the
        // thing's own point goes, so the first guess (or the solve) holds it again, shown as a ring. Undo brings it back.
        if (mine) {
            gui::sameLine();
            if (ui::iconButton(tb::ArrowBackUp, "reset", "Back to the default: forget this thing's own point (Ctrl+Z brings it back).")) {
                std::string key;
                if (const interact::Entry* had = m_app->getModule<ScriptModule>()->interactionsOf(s.poseOn, &key); had && !key.empty()) {
                    interact::Entry next = *had;
                    next.shapes.erase(next.shapes.begin() + next.find(p.name));
                    const interact::Entry before = *had;
                    if (m_interShape == p.name) pickInteractShape(std::string());
                    studioPut(key, before, next, std::string("reset ") + p.name);
                }
            }
        }
        gui::popId();
    }
    gui::pushStyleColor(gui::StyleColor::Text, gui::colorU32(gui::StyleColor::TextDisabled));
    gui::textWrapped("%s", "Click a point: the gizmo moves it in the scene and the copy follows. The Inspector shows its numbers.");
    gui::popStyleColor();
    studioKeyPoses();
    studioWalk();
    studioBoneList();
    // The game's own UI (a HUD, a guide card) draws over the scene view and can cover the body: one press hides it, as
    // the scene toolbar's eye does (the editor never hides it by itself).
    if (gameUiShown()) {
        if (ui::button(tb::EyeOff, "Hide the game's UI", "The game's own pages (its HUD, the guide card) draw over the scene and can cover the body "
                                                          "while posing. Hides them in the editor; the scene toolbar's eye shows them again."))
            setGameUiShown(false);
    } else if (ui::button(tb::Eye, "Show the game's UI", "Draw the game's own pages (its HUD, menus) over the scene again.")) {
        setGameUiShown(true);
    }
    if (ui::button(tb::DeviceFloppy, "Save interactions", "Write the points into interactions.json (Ctrl+S too).")) {
        std::string msg;
        saveInteractions(&msg);
        s.note = msg;
    }
}

// Named key poses (Kees 2026-11-30: idle, aim with both hands, a wheelbarrow's dump_end): the body's points as they are
// now are kept under a name (with an id) on the thing; clicking one puts its points back, to look at or change and keep
// again. Code finds them by name or id (interact.pose) and makes the in-betweens from them. Undo covers all of it.
void EditorModule::studioKeyPoses() {
    StudioState& s = studio();
    auto* scripts = m_app->getModule<ScriptModule>();
    std::string key;
    const interact::Entry* had = scripts ? scripts->interactionsOf(s.poseOn, &key) : nullptr;
    ui::heading(tb::Bookmark, "Key poses");
    const float em = gui::fontSize();
    gui::setNextItemWidth(em * 8.0f);
    gui::inputText("##studiokeyposename", s.keyPoseName);
    ui::itemTip("The name the pose is kept under: idle, aim, dump_start, dump_end... A name that is kept already is replaced (its id stays).");
    gui::sameLine();
    const bool canKeep = had && !key.empty() && !s.keyPoseName.empty();
    gui::beginDisabled(!canKeep);
    if (ui::button(tb::Plus, "Keep pose", canKeep ? "Keep the body's points as they are now (seat or stand, hands, feet, elbows, knees, turned bones) as this key pose."
                                                    : "Set a point on the thing first (and give the pose a name).")) {
        interact::Entry next = *had;
        interact::KeyPose k = had->takePose(s.keyPoseName);
        bool replaced = false;
        for (interact::KeyPose& old : next.poses)
            if (old.name == k.name) {
                k.uuid = old.uuid;
                old = k;
                replaced = true;
            }
        if (!replaced) next.poses.push_back(k);
        const interact::Entry before = *had;
        studioPut(key, before, next, "keep pose " + k.name);
        s.note = (replaced ? "Key pose " : "New key pose ") + k.name + ": " + std::to_string(k.shapes.size()) + " points kept. Save interactions writes it.";
    }
    gui::endDisabled();
    if (!had || had->poses.empty()) {
        gui::textDisabled("None yet: pose the body, name it, Keep pose.");
        return;
    }
    // Copies: a click changes the entry the list is read from.
    const std::vector<interact::KeyPose> poses = had->poses;
    for (size_t i = 0; i < poses.size(); ++i) {
        const interact::KeyPose& k = poses[i];
        gui::pushId(int(i));
        if (gui::selectable(k.name.c_str(), s.keyPoseName == k.name, 0, glm::vec2(em * 7.0f, 0.0f))) {
            interact::Entry next = *had;
            next.applyPose(k);
            const interact::Entry before = *had;
            s.keyPoseName = k.name;
            studioPut(key, before, next, "load pose " + k.name);
            s.note = "Key pose " + k.name + " is on the body: change it and press Keep pose to keep the change.";
        }
        ui::tip(("Put this pose's points back on the body. Its id: " + k.uuid).c_str());
        gui::sameLine();
        gui::textDisabled("%d points", int(k.shapes.size()));
        gui::sameLine();
        if (ui::iconButton(tb::Trash, "forget", "Forget this key pose (Ctrl+Z brings it back).")) {
            interact::Entry next = *had;
            next.poses.erase(next.poses.begin() + long(i));
            const interact::Entry before = *had;
            studioPut(key, before, next, "forget pose " + k.name);
            gui::popId();
            return;
        }
        gui::popId();
    }
    studioInBetweens(*had);
}

// Pose on a thing > Walk (Kees 2026-11-30: "the walk cycle on top"): the standing body walks at this speed while it
// holds on, its legs from the walk clip under the held pose or in-between, as a game's pushed wheelbarrow walks it
// (VehicleRiderPoints::walk, from the thing's speed).
void EditorModule::studioInteractionScene() {
    StudioState& s = studio();
    auto* models = m_app ? m_app->getModule<ModelModule>() : nullptr;
    auto* scripts = m_app ? m_app->getModule<ScriptModule>() : nullptr;
    if (!models || !scripts || !s.poseOn || models->instanceModel(s.poseOn) == 0) return;
    // What the scene places: the interactions' own key names the asset ("game/wheelbarrow_standin", "POLYGON_Dungeon/
    // SM_Prop_Chest_01"); a prefab's or one copy's key does not, so then the model's file name.
    std::string key;
    const interact::Entry* own = scripts->interactionsOf(s.poseOn, &key);
    SceneObject thing;
    if (!key.empty() && key.rfind("prefab:", 0) != 0 && key.rfind("copy:", 0) != 0 && key.find('/') != std::string::npos) {
        thing.pack = key.substr(0, key.rfind('/'));
        thing.asset = key.substr(key.rfind('/') + 1);
    } else {
        thing.asset = fs::path(models->modelPath(models->instanceModel(s.poseOn))).stem().string();
    }
    // Where it stands in the scene (not on the plain stage, which only moves it while posing).
    const glm::mat4 at = s.stage && s.stagedThing == s.poseOn ? s.stageFrom : models->transform(s.poseOn);
    thing.position = glm::vec3(at[3]);
    thing.yaw = glm::degrees(std::atan2(at[2].x, at[2].z));
    thing.scale = glm::vec3(glm::length(glm::vec3(at[0])), glm::length(glm::vec3(at[1])), glm::length(glm::vec3(at[2])));
    thing.collision = SceneObject::Collision::Box;
    thing.label = thing.asset;
    SceneFile scene;
    std::string slug;
    for (const char c : thing.asset) slug += std::isalnum(static_cast<unsigned char>(c)) ? char(std::tolower(static_cast<unsigned char>(c))) : '_';
    scene.name = "interaction_" + slug.substr(0, 48);
    scene.description = "Trying " + thing.asset + "'s interaction (made by the Animation Studio).";
    // The start: on the thing's stand when it has one, else a metre in front of it; facing the thing.
    // Its box from the model's own bounds put where it stands (`at`): the live copy may be on the plain stage meanwhile
    // (a chest at y 40 put its start at y 0, BUILD 2026-12-01).
    glm::vec3 start = thing.position + glm::vec3(0.0f, 0.0f, 1.5f);
    if (const ModelData* data = models->model(models->instanceModel(s.poseOn))) {
        glm::vec3 lo(1e30f), hi(-1e30f);
        for (int c = 0; c < 8; ++c) {
            const glm::vec3 corner((c & 1) ? data->boundsMax.x : data->boundsMin.x, (c & 2) ? data->boundsMax.y : data->boundsMin.y,
                                   (c & 4) ? data->boundsMax.z : data->boundsMin.z);
            const glm::vec3 w(at * glm::vec4(corner, 1.0f));
            lo = glm::min(lo, w); hi = glm::max(hi, w);
        }
        start = glm::vec3(thing.position.x, lo.y, thing.position.z) +
                glm::normalize(glm::vec3(at[2].x, 0.0f, at[2].z) + glm::vec3(1e-6f)) * (0.5f * std::max(hi.x - lo.x, hi.z - lo.z) + 1.0f);
    }
    if (own)
        for (const interact::Shape& sh : own->shapes)
            if (sh.name == "stand") start = glm::vec3(at * glm::vec4(sh.position, 1.0f));
    scene.spawn = start;
    const glm::vec3 look = thing.position - start;
    scene.spawnYaw = glm::degrees(std::atan2(look.x, look.z));
    // Placed in the editor, it belongs to the open scene and goes when another opens: the new scene places it again. A
    // script's thing stays in every scene, so the scene only gets the start (else there would be two).
    const std::string placed = scripts->placedKey(s.poseOn);
    const bool byScript = !placed.empty() && placed.rfind("editor#", 0) != 0;
    if (!byScript) scene.objects.push_back(thing);
    scene.ensureIds();
    const std::filesystem::path file = scripts->sceneFileOf(scene.name);
    std::error_code ec;
    if (std::filesystem::exists(file, ec)) {
        // Made before: opened as it is (the edits made in it are kept).
        s.note = "scenes/" + scene.name + ".scene.json is there already: opening it. Play (F5) to try it.";
    } else {
        std::string why;
        if (!isolation::checkWrite(file, &why) || !isolation::makeFolders(file.parent_path(), ec)) {
            s.note = "Interaction scene not made: " + (!why.empty() ? why : ec ? ec.message() : std::string("the scenes folder could not be made"));
            return;
        }
        try {
            scene.save(file.string());
        } catch (const std::exception& e) {
            s.note = std::string("Interaction scene not made: ") + e.what();
            return;
        }
        s.note = "Made scenes/" + scene.name + ".scene.json: " + (byScript ? thing.asset + " (its script places it), " : thing.asset + " where it stands, ") +
                 "the start in front of it. Play (F5) to try it.";
    }
    studioStage(false);
    sceneRequest("open", scene.name, true); // a scene to try the thing in, not the game's start
}

void EditorModule::studioWalk() {
    StudioState& s = studio();
    if (!s.points.standing) return;
    ui::heading(tb::Walk, "Walk");
    gui::setNextItemWidth(gui::fontSize() * 6.0f);
    gui::dragFloat("##walkspeed", &s.walkSpeed, 0.02f, -2.0f, 3.0f, "%.2f m/s");
    ui::itemTip("The body walks at this speed while it holds on (negative: backwards), legs from the walk clip under the pose. 0 stands. "
                "In a game it walks at the speed the thing is pushed.");
    gui::sameLine();
    if (ui::button(tb::PlayerStop, "Stand", "Stop walking.")) s.walkSpeed = 0.0f;
    gui::sameLine();
    if (ui::button(tb::Walk, "Walk 1.2 m/s", "A steady walk, as pushing a loaded wheelbarrow.")) s.walkSpeed = 1.2f;
}

// Key poses > In-betweens (Kees 2026-11-30: "Claude builds the in-betweens"): pick two key poses and play or scrub the
// body between them, as interact.between makes it for a game. Only what the body shows changes, never the thing's
// points; Keep pose keeps the one on screen as a new key pose. Played frames are checked for clipping.
void EditorModule::studioInBetweens(const interact::Entry& had) {
    StudioState& s = studio();
    if (had.poses.size() < 2) {
        s.betweenOn = s.betweenPlaying = false;
        return;
    }
    ui::heading(tb::Route, "In-betweens");
    const float em = gui::fontSize();
    if (!had.keyPose(s.betweenFrom)) s.betweenFrom = had.poses[0].name;
    if (!had.keyPose(s.betweenTo) || s.betweenTo == s.betweenFrom)
        for (const interact::KeyPose& k : had.poses)
            if (k.name != s.betweenFrom) {
                s.betweenTo = k.name;
                break;
            }
    auto pick = [&](const char* id, std::string& name) {
        gui::setNextItemWidth(em * 6.0f);
        if (gui::beginCombo(id, name.c_str())) {
            for (const interact::KeyPose& k : had.poses)
                if (gui::selectable(k.name.c_str(), k.name == name)) {
                    name = k.name;
                    s.betweenT = 0.0f;
                    s.betweenPlaying = false;
                }
            gui::endCombo();
        }
    };
    pick("##betweenfrom", s.betweenFrom);
    ui::itemTip("The key pose the move starts from.");
    gui::sameLine();
    gui::textUnformatted("to");
    gui::sameLine();
    pick("##betweento", s.betweenTo);
    ui::itemTip("The key pose the move ends on.");
    gui::setNextItemWidth(em * 9.0f);
    if (gui::sliderFloat("##betweent", &s.betweenT, 0.0f, 1.0f, "%.2f")) {
        s.betweenOn = true;
        s.betweenPlaying = false;
    }
    ui::itemTip("Scrub the move: 0 is the first pose, 1 the second. Limbs lead, the body follows; hands go round the body.");
    gui::sameLine();
    gui::setNextItemWidth(em * 4.0f);
    gui::dragFloat("##betweensecs", &s.betweenSeconds, 0.05f, 0.2f, 10.0f, "%.1f s");
    ui::itemTip("How long Play takes, seconds.");
    if (ui::button(s.betweenPlaying ? tb::PlayerPause : tb::PlayerPlay, s.betweenPlaying ? "Pause" : "Play move",
                   "Play the body from the first pose to the second, and check every frame for clipping.")) {
        if (s.betweenPlaying) {
            s.betweenPlaying = false;
        } else {
            if (s.betweenT >= 1.0f || !s.betweenOn) s.betweenT = 0.0f;
            s.betweenOn = s.betweenPlaying = true;
            s.betweenFrames = s.betweenMoveFrames = 0;
            s.betweenEndsKnown = false;
            s.betweenPosePairs.clear();
            s.betweenPoseDeepest = s.betweenMoveDeepest = 0.0f;
            s.betweenPoseWhere.clear();
            s.betweenMoveWhere.clear();
        }
    }
    gui::sameLine();
    gui::beginDisabled(!s.betweenOn);
    if (ui::button(tb::ArrowBackUp, "Show the points", "Stop showing the in-between: the body shows the thing's points again.")) s.betweenOn = s.betweenPlaying = false;
    gui::endDisabled();
    if (s.betweenFrames > 0) {
        // Depths in mm (BUILD's PC check: "deepest 312%" read oddly). The poses' own clipping is told apart from the
        // move's: a pose with its hands in its thighs is fixed in the pose, not in the in-betweens.
        // Wrapped: the bone names make these lines long for a narrow panel.
        char line[256];
        const auto say = [&line](bool warn) {
            gui::pushStyleColor(gui::StyleColor::Text, warn ? ui::colour(ui::Colour::Warn) : gui::colorU32(gui::StyleColor::TextDisabled));
            gui::textWrapped("%s", line);
            gui::popStyleColor();
        };
        if (s.betweenMoveFrames == 0)
            std::snprintf(line, sizeof line, "Last play: %d frames; the move clips nowhere.", s.betweenFrames);
        else
            std::snprintf(line, sizeof line, "Last play: the move clips in %d of %d frames (deepest %.0f mm, %s).", s.betweenMoveFrames, s.betweenFrames,
                          double(s.betweenMoveDeepest * 1000.0f), s.betweenMoveWhere.c_str());
        say(s.betweenMoveFrames > 0);
        if (!s.betweenPosePairs.empty()) {
            std::snprintf(line, sizeof line, "The poses clip themselves (deepest %.0f mm, %s): fix that in the pose.", double(s.betweenPoseDeepest * 1000.0f),
                          s.betweenPoseWhere.c_str());
            say(true);
        }
    }
}

// Every bone of the posed body as a tree (indented by depth): the picked one is lit and brought into view, a click
// picks it with the rings on its joint and flies the camera to it (Kees 2026-11-29: "I don't even know which one I have
// selected"). A turned bone (a bone: shape on the thing) shows its turn.
void EditorModule::studioBoneList() {
    StudioState& s = studio();
    auto* models = m_app->getModule<ModelModule>();
    auto* scripts = m_app->getModule<ScriptModule>();
    if (!s.rig || s.rig->bones.empty() || !models || !scripts) return;
    const interact::Entry* own = scripts->interactionsOf(s.poseOn);
    std::string picked;
    if (m_hasSelection && m_selected.id == s.poseOn && m_interShape.rfind(interact::kBoneRotationPrefix, 0) == 0)
        picked = m_interShape.substr(std::char_traits<char>::length(interact::kBoneRotationPrefix));
    const int pickedBone = picked.empty() ? -1 : studioBone(*s.rig, picked);
    ui::heading(tb::Hierarchy2, "Bones");
    if (pickedBone >= 0) {
        gui::sameLine();
        gui::textColored(gui::toVec4(ui::colour(ui::Colour::Orange)), "%s", s.rig->bones[size_t(pickedBone)].name.c_str());
        gui::sameLine();
        if (ui::iconButton(tb::Focus, "studioboneframe", "Fly the camera to the picked bone.")) studioFrameBone(pickedBone);
    }
    const float fs = gui::fontSize();
    gui::beginChild("##studiobones", glm::vec2(0.0f, fs * 12.0f), gui::ChildFlags::Borders);
    std::vector<int> depth(s.rig->bones.size(), 0);
    for (size_t b = 0; b < s.rig->bones.size(); ++b) {
        const int p = s.rig->bones[b].parent;
        depth[b] = std::min(p >= 0 && size_t(p) < b ? depth[size_t(p)] + 1 : 0, 24);
    }
    const std::vector<gui::edges::TreeRow> guides = gui::edges::treeRows(depth); // the tree's guide lines (ui::treeGuide)
    for (size_t b = 0; b < s.rig->bones.size(); ++b) {
        const std::string& name = s.rig->bones[b].name;
        gui::pushId(int(b));
        const glm::vec2 rowAt = gui::cursorScreenPos();
        gui::setCursorPosX(gui::cursorPosX() + float(depth[b]) * fs * kBoneIndent);
        const bool isPicked = int(b) == pickedBone;
        const std::string turned = own ? std::string(interact::kBoneRotationPrefix) + rotationName(*s.rig, int(b)) : std::string();
        // Picking a bone adds its handle unturned; it says "turned" once E has turned it (Kees's PC 2026-11-30).
        const int at = own ? own->find(turned) : -1;
        const bool hasTurn = at >= 0 && glm::length(own->shapes[size_t(at)].rotationDegrees) > 0.01f;
        const bool clicked = gui::selectable(hasTurn ? (name + "  (turned)").c_str() : name.c_str(), isPicked);
        boneTreeGuide(guides[b], rowAt, fs);
        if (clicked) {
            if (studioPoseBone(int(b), false)) studioFrameBone(int(b));
        }
        if (isPicked && s.boneListScroll) {
            gui::setScrollHereY(0.5f);
            s.boneListScroll = false;
        }
        gui::popId();
    }
    gui::endChild();
    gui::textDisabled("Click a bone (here or its square or joint ring in the scene): E turns it at its joint (.0); W moves that joint (a hand or foot: its point), or the tip (.1) when you picked the tip.");
}

// The free camera close on one bone of the posed copy.
void EditorModule::studioFrameBone(int bone) {
    StudioState& s = studio();
    auto* models = m_app->getModule<ModelModule>();
    if (!models || !s.rig || bone < 0 || size_t(bone) >= s.bones.size()) return;
    editor::BoneLine line;
    const std::vector<glm::mat4> world = worldBones(s.bones, models->transform(s.instance));
    glm::vec3 lo, hi;
    if (editor::boneLineOf(*s.rig, world, bone, line)) {
        lo = glm::min(line.joint, line.tip);
        hi = glm::max(line.joint, line.tip);
    } else {
        lo = hi = glm::vec3(world[size_t(bone)][3]);
    }
    const glm::vec3 pad(0.12f); // a hand's span around a short bone
    if (!m_freeCam) setFreeCamera(true);
    const float aspect = m_sceneRect.h > 0.0f ? m_sceneRect.w / m_sceneRect.h : 16.0f / 9.0f;
    m_fly.frameTight(lo - pad, hi + pad, m_app->gameCamera().fovDegrees, aspect, 0.7f);
}

void EditorModule::studioPanel() {
    m_objAnimOpen = false; // the Object tab says again this frame that it shows (its preview stops otherwise)
    studioTick();
    StudioState& s = studio();
    auto* models = m_app ? m_app->getModule<ModelModule>() : nullptr;
    if (!m_showStudio) {
        if (s.instance) studioClear(); // closing the Studio takes the copy away
        return;
    }
    const std::string title = std::string(ui::utf8(tb::Movie).s) + "  Animation Studio" + kStudio;
    if (!gui::begin(title.c_str(), &m_showStudio) || !models) {
        s.tabShown = false;
        gui::end();
        return;
    }
    // Coming back to the Studio's tab takes the copy back from the Clip Viewer, on the frame the Clip Viewer left it
    // (the pass of 2026-11-29 found the copy standing in its rest pose until Play was pressed).
    if (!s.tabShown && s.handedOff) s.handedOff = false;
    s.tabShown = true;
    const float em = gui::fontSize();
    if (!s.scanned) {
        s.scanned = true;
        std::string project;
        if (auto* scripts = m_app->getModule<ScriptModule>()) project = scripts->projectFolder();
        const std::vector<std::string> roots = findAssetFolders("assets", {});
        s.scan = std::async(std::launch::async, [project, roots] { return scanFiles(project, roots); });
    }
    if (s.scan.valid() && s.scan.wait_for(std::chrono::seconds(0)) == std::future_status::ready) s.files = s.scan.get();
    if (!s.usesScanned) {
        s.usesScanned = true;
        std::string project;
        if (auto* scripts = m_app->getModule<ScriptModule>()) project = scripts->projectFolder();
        s.usesScan = std::async(std::launch::async, [project] { return scanScriptUses(project); });
    }
    if (s.usesScan.valid() && s.usesScan.wait_for(std::chrono::seconds(0)) == std::future_status::ready) s.uses = s.usesScan.get();

    // The toolbar: who stands on the stage, and how the stage shows.
    ui::icon(tb::User, ui::colour(ui::Colour::Magenta));
    gui::sameLine();
    // G351 (PC 1200 px: Isolate cut at the column's edge): the list gives way to Isolate down to 8 em, then Isolate wraps.
    const float isoW = ui::buttonWidth(tb::Focus2, "Isolate") + gui::style().itemSpacing.x;
    gui::setNextItemWidth(std::clamp(gui::contentRegionAvail().x - isoW, em * 8.0f, em * 13.0f));
    const std::string current = s.instance ? s.label : (s.waitingFor.empty() ? std::string("Pick a character") : "Loading...");
    if (gui::beginCombo("##studiochar", current.c_str())) {
        std::vector<ModelModule::ModelId> seen;
        bool any = false;
        for (const ModelModule::InstanceId id : models->instanceIds()) {
            if (id == s.instance) continue;
            const auto model = models->instanceModel(id);
            const ModelData* d = models->model(model);
            if (!d || !d->isSkinned() || std::find(seen.begin(), seen.end(), model) != seen.end()) continue;
            seen.push_back(model);
            const std::string path = models->modelPath(model);
            if (path.rfind("studio:", 0) == 0) continue;
            any = true;
            const std::string row = (path.empty() ? std::string("character") : fs::path(path).stem().string()) + "  (in the scene)##" + std::to_string(model);
            if (gui::selectable(row.c_str(), false)) studioStageScene(id);
        }
        if (!any) gui::textDisabled("No character in the scene: pick a file in the library and press Stage");
        gui::endCombo();
    }
    ui::explain("Character", "Who stands on the stage: a copy of a character in the scene, or of a file in the library (its Stage button). "
                             "The game's own character is never changed.");
    ui::sameLineIfFits(ui::buttonWidth(tb::Focus2, "Isolate"));
    gui::beginDisabled(!s.instance);
    bool iso = s.isolate;
    if (ui::toggle(tb::Focus2, "Isolate", &iso, "Hide every other model, the game's characters too, while you look (the level's blocks stay). Press it again, Clear or closing the Studio shows them again."))
        studioIsolate(iso);
    ui::sameLineIfFits(ui::buttonWidth(tb::Focus, "Frame")); // G754: the row wraps in a narrow panel (1280 x 720)
    if (ui::button(tb::Focus, "Frame", "Fly the free camera to the copy so it fills the view.")) studioFrame();
    ui::sameLineIfFits(ui::buttonWidth(tb::X, "Clear"));
    if (ui::button(tb::X, "Clear", "Take the copy off the stage.")) studioClear();
    gui::endDisabled();
    ui::sameLineIfFits(ui::buttonWidth(tb::PlayerRecord, "Motion Recorder"));
    if (ui::button(tb::PlayerRecord, "Motion Recorder", "What the game's code does to a pose (procedural legs, look-at, IK) is no clip: record the "
                                                         "character while you play, then scrub it, with the same clipping check."))
        m_rewindOpen = true;
    if (!s.note.empty()) { // G754: wrapped at the panel's edge ("Can't load <file>: why" ran off it at 1280 x 720)
        gui::pushTextWrapPos(0.0f);
        gui::textColored(gui::toVec4(ui::colour(ui::Colour::Warn)), "%s", s.note.c_str());
        gui::popTextWrapPos();
    }

    // Left: the library. Right: the player, the retarget and the clipping.
    // G351 (PC 322e12fe7, 1200 px window): side by side in a narrow panel, the library kept 16 em and the player column
    // shrank to one word a line, its tabs (Object) behind scroll arrows. The player keeps at least 22 em; when the panel
    // can't give both, the library goes above it, a third of the height, and the player gets the whole width.
    const float wide = gui::contentRegionAvail().x;
    const bool stackedLib = wide < em * 36.0f;
    const float leftW = stackedLib ? 0.0f : std::clamp(wide * 0.38f, em * 14.0f, wide - em * 22.0f);
    // G351 (PC be78b53e6, 1200 x 1000: two library rows): with nobody on the stage the part under it is only a hint, so
    // the library takes most of the column; with a character, still room for about eight rows.
    const float libH = stackedLib ? std::floor(std::max(em * 12.0f, gui::contentRegionAvail().y * (s.instance ? 0.42f : 0.6f))) : 0.0f;
    gui::beginChild("##studiolib", glm::vec2(leftW, libH), gui::ChildFlags::Borders);
    {
        gui::setNextItemWidth(-1.0f);
        gui::inputTextWithHint("##studiofilter", "Search files and clips", s.filter);
        ui::tip("Shows only the files and clips with this in their name.");
        const std::string want = lower(s.filter);
        // The clips the game's scripts name (a slap's punches, a jump), played at the rate the script asks for.
        if (s.instance) {
            std::vector<std::pair<const StudioClip*, const std::vector<ScriptUse>*>> used;
            for (const StudioClip& c : s.clips)
                if (const auto* u = usesOf(s.uses, c.name)) used.push_back({ &c, u });
            char count[16];
            std::snprintf(count, sizeof count, "%zu", used.size());
            if (ui::section(tb::Code, "Used by the game", true,
                            "The clips the game's scripts name, with where (file and line). Picking one plays it at the speed that line asks "
                            "for (rate = ...). Edit it in the Clip Viewer: the game plays the edited clip.",
                            count)) {
                for (const auto& [c, u] : used) {
                    if (!want.empty() && lower(c->name).find(want) == std::string::npos && lower(u->front().where).find(want) == std::string::npos) continue;
                    char row[256];
                    std::snprintf(row, sizeof row, "%s   %s%s##u%d", shortClip(c->name).c_str(), u->front().where.c_str(),
                                  u->size() > 1 ? " (and more)" : "", c->index);
                    if (gui::selectable(row, s.clip == c->index)) {
                        s.clip = c->index;
                        s.time = 0.0f;
                        s.playing = true;
                        s.handedOff = false;
                        s.speed = u->front().rate > 0.0f ? u->front().rate : 1.0f;
                    }
                    if (gui::isItemHovered()) {
                        std::string all;
                        for (const ScriptUse& w : *u) {
                            char one[160];
                            std::snprintf(one, sizeof one, w.rate > 0.0f ? "%s  (rate %.2f)\n" : "%s\n", w.where.c_str(), double(w.rate));
                            all += one;
                        }
                        ui::tip(all.c_str());
                    }
                }
                if (used.empty())
                    gui::textDisabled(s.usesScan.valid() ? "Reading the scripts..." : "No clip on the stage is named in the game's scripts. Its clips may be in a file below.");
                if (gui::smallButton("Read the scripts again")) s.usesScanned = false;
                ui::tip("After you change a script: look again for the clips it names.");
                ui::endSection();
            }
        }
        // The stage character's clips.
        if (s.instance) {
            if (ui::section(tb::User, "On the stage", true, "The clips the copy can play now: its own and those taken from other files.")) {
                for (const StudioClip& c : s.clips) {
                    if (!want.empty() && lower(c.name).find(want) == std::string::npos && lower(c.from).find(want) == std::string::npos) continue;
                    const std::string row = c.name + (c.from.empty() ? std::string() : "   " + c.from) + "##c" + std::to_string(c.index);
                    if (gui::selectable(row.c_str(), s.clip == c.index)) {
                        s.clip = c.index;
                        s.time = 0.0f;
                        s.playing = true;
                        s.handedOff = false;
                    }
                    ui::tip("Play this clip on the character.");
                }
                if (s.clips.empty()) gui::textDisabled("No clips yet: open a file below and pick one");
                ui::endSection();
            }
        }
        char summary[32];
        std::snprintf(summary, sizeof summary, "%zu", s.files.size());
        if (ui::section(tb::Folder, "Library", true, "Every model and animation file in the project and the engine's assets. Open one to see its clips.", summary)) {
            if (s.scan.valid()) gui::textDisabled("Looking for files...");
            int shownRows = 0;
            // A tree (Kees 2026-12-04: "no tree view ... add the arrow so you can see that it can expand"): each folder a
            // node with its folder icon, each file a row with an arrow and a model or clip icon, its clips under it.
            std::vector<std::string> folders;
            auto folderOf = [](const std::string& shown) {
                const size_t slash = shown.rfind('/');
                return slash == std::string::npos ? std::string() : shown.substr(0, slash);
            };
            for (const StudioFile& f : s.files)
                if (const std::string d = folderOf(f.shown); std::find(folders.begin(), folders.end(), d) == folders.end()) folders.push_back(d);
            bool folderClosed = false;
            for (const std::string& folder : folders) {
            bool anyHere = false;
            for (const StudioFile& f : s.files) {
                if (folderOf(f.shown) != folder) continue;
                if (!want.empty() && lower(f.shown).find(want) == std::string::npos) {
                    // Kept when one of its clips (read already) matches.
                    auto l = s.loads.find(f.path);
                    if (l == s.loads.end() || !ready(l->second) || !l->second.get().data) continue;
                    const auto& anims = l->second.get().data->animations;
                    if (std::none_of(anims.begin(), anims.end(), [&](const auto& a) { return lower(a.name).find(want) != std::string::npos; })) continue;
                }
                if (++shownRows > 400) {
                    gui::textDisabled("More: type to narrow the list");
                    break;
                }
                if (!anyHere) {
                    anyHere = true;
                    if (!folder.empty()) {
                        if (!want.empty()) gui::setNextItemOpen(true);
                        const std::string head = std::string(ui::utf8(tb::Folder).s) + "  " + folder + "##folder";
                        folderClosed = !gui::treeNodeEx(head.c_str(), gui::TreeNodeFlags::SpanAvailWidth | gui::TreeNodeFlags::DefaultOpen);
                        ui::tip("A folder: click to show or hide its files.");
                    }
                }
                if (folderClosed) { --shownRows; continue; }
                gui::pushId(f.path.c_str());
                const bool open = s.openFile == f.path;
                const bool clipsOnly = lower(f.shown).find("anim") != std::string::npos;
                const std::string name = folder.empty() ? f.shown : f.shown.substr(folder.size() + 1);
                const std::string rowLabel = std::string(ui::utf8(open ? tb::ChevronDown : tb::ChevronRight).s) + " " +
                                             ui::utf8(clipsOnly ? tb::Movie : tb::User).s + "  " + name;
                const bool picked = gui::selectable(rowLabel.c_str(), open);
                ui::tip(open ? "Click to hide its clips." : clipsOnly ? "An animation file: click to see its clips." : "A model: click to see its clips and to put it on the stage.");
                gui::treeLeafItem(); // its folder's guide line reaches the file
                if (picked) {
                    s.openFile = open ? std::string() : f.path;
                    if (!open && !s.loads.count(f.path))
                        s.loads.emplace(f.path, std::async(std::launch::async, [path = f.path] {
                                                    StudioLoad l;
                                                    ModelData d = loadModel(path);
                                                    if (d.bones.empty() && d.meshes.empty()) l.why = "could not be read";
                                                    l.data = std::make_shared<const ModelData>(std::move(d));
                                                    return l;
                                                }).share());
                }
                if (open) {
                    gui::indent();
                    auto it = s.loads.find(f.path);
                    if (it == s.loads.end() || !ready(it->second)) gui::textDisabled("Reading...");
                    else {
                        const StudioLoad& l = it->second.get();
                        if (!l.why.empty() || !l.data) gui::textDisabled("%s", l.why.empty() ? "could not be read" : l.why.c_str());
                        else {
                            const ModelData& d = *l.data;
                            gui::textDisabled("%zu bones, %zu clips%s", d.bones.size(), d.animations.size(), d.meshes.empty() ? ", no mesh" : "");
                            if (d.isSkinned() && !d.meshes.empty()) {
                                gui::sameLine();
                                if (gui::smallButton("Stage")) studioStageFile(f.path);
                                ui::tip("Put a copy of this character on the stage.");
                            }
                            for (size_t i = 0; i < d.animations.size(); ++i) {
                                const std::string& clipName = d.animations[i].name;
                                if (!want.empty() && lower(clipName).find(want) == std::string::npos && lower(f.shown).find(want) == std::string::npos) continue;
                                gui::pushId(int(i));
                                gui::beginDisabled(!s.instance);
                                const auto* u = usesOf(s.uses, clipName);
                                const std::string row = std::string(ui::utf8(tb::PlayerPlay).s) + "  " + (u ? clipName + "   used: " + u->front().where : clipName);
                                if (gui::selectable(row.c_str(), false)) {
                                    if (u) s.speed = u->front().rate > 0.0f ? u->front().rate : 1.0f;
                                    bool rest = true;
                                    if (auto r = s.retargets.find(f.path); r != s.retargets.end()) rest = r->second.matchRest;
                                    const int base = studioUseClips(d, f.path, rest);
                                    if (base >= 0) {
                                        s.clip = base + int(i);
                                        s.time = 0.0f;
                                        s.playing = true;
                                        s.handedOff = false;
                                    }
                                }
                                gui::endDisabled();
                                ui::tip(s.instance ? "Play this clip on the character on the stage." : "Put a character on the stage first.");
                                gui::popId();
                            }
                        }
                    }
                    gui::unindent();
                }
                gui::popId();
            }
            if (anyHere && !folder.empty() && !folderClosed) gui::treePop();
            folderClosed = false;
            if (shownRows > 400) break;
            }
            ui::endSection();
        }
    }
    gui::endChild();
    if (!stackedLib) gui::sameLine();
    gui::beginChild("##studioplayer", glm::vec2(0.0f, 0.0f));
    // One editor, four tabs (Kees 2026-11-30, like Unreal's animation editor): the clip on the stage is checked and fixed
    // (Clips), a thing is held (Holding), a thing moves and is sat on (Object), and what it is to the game (Interactions).
    // The library on the left and the copy on the stage serve all four: a run clip plays while the arm is posed.
    // What is drawn over the copy, in every tab (Kees 9 Dec 21:18/21:20: the red clipping marks and the light-blue bone
    // lines hide the gun while posing it): off, only the body and what it holds show.
    {
        StudioState& st = studio();
        ui::toggle(tb::Link, "Bones##studioall", &st.showBones, "The light-blue bone lines and their handles over the body.");
        ui::sameLineIfFits(ui::buttonWidth(tb::AlertTriangle, "Clipping")); // G754: wraps in a narrow column
        ui::toggle(tb::AlertTriangle, "Clipping##studioall", &st.showClipping, "The red marks where a limb goes into the body.");
    }
    // G754 (PC 1280 x 720: the tab row showed "Cl" between scroll arrows): when the four names don't fit the column, the
    // tabs show their icons only, the open one with its name too (G351, PC be78b53e6: icons alone didn't say where you
    // are); every name is in its tab's tooltip.
    const bool tabIconsOnly = [&] {
        const gui::Style& gs = gui::style();
        float need = 0.0f;
        for (const char* n : { "Clips", "Holding", "Object", "Interactions" })
            need += gui::calcTextSize(n).x + gui::fontSize() * 1.5f + gs.framePadding.x * 2.0f + gs.itemInnerSpacing.x;
        return need > gui::contentRegionAvail().x;
    }();
    if (gui::beginTabBar("##studiotabs")) {
        auto tab = [&](int i, ui::Icon icon, const char* name, const char* tip) {
            const std::string label = std::string(ui::utf8(icon).s) + (tabIconsOnly && s.tab != i ? std::string() : std::string("  ") + name) + "###st" + std::to_string(i);
            // ### (G351, Windows 5d4b9a34d: Object couldn't be opened when narrow): the label changes once a tab opens (its
            // name shows), and with ## the label is part of the id, so the clicked tab got a new id and lost the click.
            const bool want = s.wantTab == i;
            const bool open = gui::beginTabItem(label.c_str(), nullptr, want ? gui::TabItemFlags::SetSelected : 0);
            ui::itemTip("%s: %s", name, tip);
            if (want) s.wantTab = -1;
            if (open) s.tab = i;
            return open;
        };
        if (tab(0, tb::Movie, "Clips", "Check a clip on the character (clipping, the worst frame) and fix it: a bone turned or held over some frames, events.")) {
            studioClipsTab();
            gui::endTabItem();
        }
        if (tab(1, tb::HandGrab, "Holding", "How the body holds a thing: the grip, the bones kept still, the arm's pose, and where an item sits when worn.")) {
            gui::beginChild("##studiohold");
            if (!studio().rig) {
                // G831 (Windows 1b71ea8cb: the tab was blank with no character picked: Hold in hand needs its skeleton, and a
                // game without data/items.json has no Items section either)
                gui::pushTextWrapPos(0.0f);
                gui::textDisabled("Pick a character (top left) or open a file in the library and press Stage. Then put a thing from the "
                                  "scene in its hand here and play a clip to see how the arm carries it.");
                gui::popTextWrapPos();
            } else {
                studioHoldSection();
            }
            studioItemsSection();
            gui::endChild();
            gui::endTabItem();
        }
        if (tab(2, tb::Bike, "Object", "The thing itself: its parts (wheels, doors), seats and hand spots, its own animations, and a body posed on it.")) {
            gui::beginChild("##studioobject");
            studioPoseSection();
            studioObjectTab();
            gui::endChild();
            gui::endTabItem();
        }
        if (tab(3, tb::PointerSearch, "Interactions", "What the thing is to the game: its tags, where a body meets it, and the grip; saved in interactions.json.")) {
            gui::beginChild("##studiointeract");
            studioInteractTab();
            gui::endChild();
            gui::endTabItem();
        }
        gui::endTabBar();
    }
    gui::endChild();
    gui::end();
}

// The Clips tab: the clip on the stage played, checked for clipping, its fixes and events.
void EditorModule::studioClipsTab() {
    StudioState& s = studio();
    const float em = gui::fontSize();
    gui::beginChild("##studioclips");
    if (!s.instance) {
        gui::pushTextWrapPos(0.0f);
        gui::textDisabled("Pick a character (top left) or open a file in the library and press Stage. A copy stands beside the game's "
                          "character; pick any clip, from any file, and it plays on the copy, retargeted when it was made for another skeleton.");
        gui::popTextWrapPos();
    } else {
        const AnimationSet* set = s.set.get();
        const bool have = set && s.clip >= 0 && size_t(s.clip) < set->clipCount();
        const StudioClip* shown = nullptr;
        for (const StudioClip& c : s.clips)
            if (c.index == s.clip) shown = &c;
        if (!have) {
            gui::textDisabled(s.poseOn ? "Sitting on the thing (its sitting clip)." : "Pick a clip on the left.");
        } else {
            const float length = set->duration(s.clip), rate = std::max(1.0f, set->sampleRate(s.clip));
            const int last = std::max(1, int(std::floor(length * rate + 0.5f)));
            gui::text("%s", set->clipName(s.clip).c_str());
            if (shown && !shown->from.empty()) {
                gui::sameLine();
                gui::textDisabled("from %s", shown->from.c_str());
            }
            if (ui::iconButton(s.playing ? tb::PlayerPause : tb::PlayerPlay, "studioplay", s.playing ? "Pause (Space in the Clip Viewer too)." : "Play."))
                { s.playing = !s.playing; s.handedOff = false; }
            gui::sameLine();
            if (ui::iconButton(tb::PlayerTrackPrev, "studioprev", "One frame back.")) { s.playing = false; s.handedOff = false; s.time = std::max(0.0f, std::round(s.time * rate - 1.0f) / rate); }
            gui::sameLine();
            if (ui::iconButton(tb::PlayerTrackNext, "studionext", "One frame on.")) { s.playing = false; s.handedOff = false; s.time = std::min(length, std::round(s.time * rate + 1.0f) / rate); }
            gui::sameLine();
            ui::toggle(tb::Repeat, "Loop", &s.loop, "Play the clip round and round.");
            gui::sameLine();
            gui::setNextItemWidth(em * 6.0f);
            gui::sliderFloat("##studiospeed", &s.speed, 0.05f, 3.0f, "%.2fx");
            ui::explain("Speed", "How fast it plays, of the clip's own speed (a clip the game names starts at the rate its script asks for). "
                                 "Ctrl+click to type one.");
            int frame = std::clamp(int(std::floor(s.time * rate + 0.5f)), 0, last);
            gui::setNextItemWidth(-1.0f);
            char fmt[64];
            std::snprintf(fmt, sizeof fmt, "frame %%d of %d   %.2f s", last, double(s.time));
            if (gui::sliderInt("##studioframe", &frame, 0, last, fmt)) {
                s.playing = false;
                s.handedOff = false;
                s.time = float(frame) / rate;
            }
            // Clipping: the clip's frames as a graph, the parts that meet now as words, drawn in the scene.
            ui::toggle(tb::AlertTriangle, "Clipping", &s.showClipping, "Mark where a limb goes into the body (red in the scene and on the graph).");
            gui::sameLine();
            ui::toggle(tb::User, "Body parts", &s.showBody, "Draw the body as the capsules the clipping check uses (thin lines).");
            gui::sameLine();
            ui::toggle(tb::Link, "Bones", &s.showBones,
                       "Draw every bone in the scene. Click a bone's middle (turn it) or its tip (aim it): the Clip Viewer opens on this frame "
                       "with that bone picked, to fix it over a frame range.");
            if (s.showClipping && !s.graph.empty()) {
                gui::sameLine();
                const auto worst = std::max_element(s.graph.begin(), s.graph.end());
                gui::beginDisabled(*worst <= 0.0f);
                if (ui::button(tb::AlertTriangle, "Worst frame", "Jump to the frame where a limb goes deepest into the body.")) {
                    s.playing = false;
                    s.time = float(worst - s.graph.begin()) / rate;
                }
                gui::endDisabled();
                int clipped = 0;
                for (float g : s.graph) clipped += g > 0.0f;
                char overlay[96];
                std::snprintf(overlay, sizeof overlay, "%d of %zu frames clip", clipped, s.graph.size());
                gui::plotLines("##studioclip", s.graph.data(), int(s.graph.size()), 0, overlay, 0.0f, std::max(5.0f, *worst), glm::vec2(-1.0f, em * 3.0f));
                ui::explain("Clipping per frame", "How deep the deepest limb goes into another part of the body, per frame, in centimetres "
                                                  "(a hand resting on a thigh is a few millimetres; an arm through the chest is ten or more). Touching as much as at rest does not count.");
                for (size_t i = 0; i < s.now.size() && i < 4; ++i) {
                    const BodyClip& c = s.now[i];
                    gui::textColored(gui::toVec4(ui::colour(ui::Colour::Bad)), "%s into %s  %.1f cm", s.rig->bones[size_t(c.a)].name.c_str(),
                                     s.rig->bones[size_t(c.b)].name.c_str(), double(c.depth * 100.0f));
                }
                if (s.now.empty()) gui::textDisabled("No clipping on this frame");
                // Always four lines high, so the buttons under it stay put while it plays.
                const size_t lines = std::max<size_t>(1, std::min<size_t>(s.now.size(), 4));
                if (lines < 4) gui::dummy(glm::vec2(1.0f, float(4 - lines) * gui::textLineHeightWithSpacing()));
            }
            studioFixStrip(set->clipName(s.clip), rate, last);
            studioEventStrip(set->clipName(s.clip), rate, last);
            if (s.body.capsules.empty()) gui::textDisabled("This character's skin gave no body parts to check");
            // The retarget, when the clip came from another file.
            if (shown && !shown->from.empty()) {
                for (auto& [path, r] : s.retargets) {
                    if (fs::path(path).filename().string() != shown->from) continue;
                    gui::separator();
                    if (r.sameSkeleton) gui::textDisabled("Same skeleton as %s: played as made (bones matched by name)", s.label.c_str());
                    else {
                        gui::text("Retargeted: %d of %zu bones matched", r.match.matched, r.targetBones);
                        bool rest = r.matchRest;
                        gui::sameLine();
                        if (gui::checkbox("Match rest pose", &rest)) {
                            auto it = s.loads.find(path);
                            if (it != s.loads.end() && ready(it->second) && it->second.get().data) {
                                const std::string clipName = set->clipName(s.clip);
                                const int offset = s.clip - r.base;
                                const int base = studioUseClips(*it->second.get().data, path, rest);
                                if (base >= 0) s.clip = base + offset;
                                (void)clipName;
                            }
                            break; // the map changed
                        }
                        ui::explain("Match rest pose", "Turn each arm and leg so the source's rest pose becomes this character's first (a T-pose onto an "
                                                       "A-pose). Off plays the turns as they are.");
                        if (!r.match.unmatchedTarget.empty() && gui::treeNode("studiounmatched", "%zu bones left at rest", r.match.unmatchedTarget.size())) {
                            for (const std::string& b : r.match.unmatchedTarget) {
                                gui::textDisabled("%s", b.c_str());
                                gui::treeLeafItem();
                            }
                            gui::treePop();
                        }
                    }
                    break;
                }
            }
            gui::separator();
            if (ui::button(tb::Photo, "Open in the Clip Viewer", "Trim it, fix bones over a frame range, set joint limits, note frames: on the same copy.")) {
                studioHandOff(std::string(), false);
            }
            if (s.handedOff) {
                gui::sameLine();
                gui::textDisabled("The Clip Viewer has it now: press Play, step or scrub here to take it back");
            }
        }
    }
    gui::endChild();
}

void EditorModule::openAnimationEditorOn(uint32_t instance) {
    auto* models = m_app ? m_app->getModule<ModelModule>() : nullptr;
    if (!models || !instance || models->instanceModel(instance) == 0) return;
    const ModelData* d = models->model(models->instanceModel(instance));
    if (d && d->isSkinned()) {
        studioOpenTab(0);
        studioStageScene(instance); // a copy of the character on the stage: its clips play there
    } else {
        openObjectAnims(instance);  // the Object tab, on this thing
    }
    focusWindow(editor_windows::kStudio);
}

void EditorModule::studioOpenTab(int tab) {
    m_showStudio = true;
    openView(Workspace::Animation, editor_windows::kStudio); // the studio fills the Animation view's middle
    studio().wantTab = tab;
}

bool& EditorModule::studioShowClipping() { return studio().showClipping; }

void EditorModule::studioOverlay(const std::function<void(const glm::vec3&, const glm::vec3&, uint32_t, float)>& line) const {
    const StudioState& s = studio();
    auto* models = m_app ? m_app->getModule<ModelModule>() : nullptr;
    if (!models || !s.instance || s.bones.empty() || s.handedOff || !m_showStudio) return;
    const glm::mat4 place = models->transform(s.instance);
    // Hitboxes on: the copy's body parts too (Kees 2026-11-29: the toggle showed nothing on the character; a fighter's
    // hurt boxes are the only hitboxes a mannequin would otherwise have).
    if (s.showBody || m_showHitboxes)
        for (const BodyCapsule& c : s.body.capsules) drawCapsule(line, place, c, s.bones, ui::colour(ui::Colour::Info, m_showHitboxes ? 0.6f : 0.2f));
    if (!s.showClipping) return;
    for (const BodyClip& c : s.now)
        for (const BodyCapsule& cap : s.body.capsules)
            if (cap.bone == c.a || cap.bone == c.b) // fainter while posing: the bones and their handles are what is worked on there
                drawCapsule(line, place, cap, s.bones, ui::colour(ui::Colour::Bad, s.poseOn ? 0.3f : 0.6f));
}

} // namespace khy
