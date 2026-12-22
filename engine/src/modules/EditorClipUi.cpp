// Credit: see khy/MotionMatching.h.

// Credit: see khy/EditorShell.h.
// The editor's clip viewer (phase 3, docs/EDITOR.md "The clip viewer"): a
// character's clips, the ones the game uses first, played on the character
// itself where it stands in the game, frame by frame. Scrub, step, play
// slower, loop, trim, mirror; the bones drawn over the model (click one to
// pick it); notes on frames ("the left elbow cracks here"); bone fixes over a
// frame range, eased in and out; joint limits and a checker that finds the
// frames past them and the frames where a bone jumps. What changes is kept in
// editor_animation.json next to the scripts and laid over the clips in game
// at once (khy/AnimEdits.h); the clip files never change. The sums are in
// khy/EditorClip.h and khy/AnimEdits.h (tested); this file draws.
#include "khy/modules/EditorModule.h"
#include "khy/Steps.h"
#include "khy/Parse.h"

#include "EditorAnimSources.h"
#include "EditorWindows.h"
#include "khy/AnimEdits.h"
#include "khy/AnimPlayer.h"
#include "khy/AnimRig.h"
#include "khy/Application.h"
#include "khy/DevTools.h"
#include "khy/EditorAnim.h"
#include "khy/EditorClip.h"
#include "khy/EditorIcons.h"
#include "khy/EditorUi.h"
#include "khy/EditorView.h"
#include "khy/LiveWatch.h"
#include "khy/Log.h"
#include "khy/MotionMatching.h"
#include "khy/modules/ModelModule.h"
#include "khy/modules/ScriptModule.h"

#include <glm/glm.hpp>
#include "khy/Gui.h"

#include <algorithm>
#include <cctype>
#include <cfloat>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <optional>
#include <filesystem>
#include <future>
#include <limits>
#include <memory>
#include <set>
#include <string>
#include <vector>

namespace khy {

namespace tb = ui::icons::tb;
using namespace editor_windows;

struct ClipViewState {
    std::string picked; // AnimSource::key
    AnimSource src;
    bool has = false;
    std::string clipName; // the shown clip, by name (a set made again keeps the pick)
    bool madeTall = false; // the panel was made taller once because the timeline had no room (a 1080p window)
    int laidOut = -1;      // the narrow layout's last list height, logged when it changes (G794)
    int clip = -1;
    float frame = 0.0f;   // the playhead, in frames on the clip as made
    bool playing = true, loop = true, mirror = false, onCharacter = true, original = false, bones = true, inTrim = true;
    float speed = 1.0f;
    int bone = -1, fix = -1, mark = -1;
    enum class Pick : uint8_t { None, Bone, Fix, Mark } pick = Pick::None; // what the inspector shows
    uint64_t overridden = 0; // the instance posed with setBoneWorldOverride
    char filter[64] = {};
    char boneFilter[64] = {};
    // Where the game names its clips (a background scan).
    std::vector<std::filesystem::path> folders;
    std::future<std::vector<std::vector<editor::ClipUse>>> scan;
    std::vector<std::vector<editor::ClipUse>> uses;
    std::vector<std::string> usesNames; // the clip names the scan was for
    size_t scannedFiles = 0;
    bool scanWanted = true;
    std::set<std::string> seen; // clips seen playing on this character
    // The edits: what is live, and what the file has.
    bool editsLoaded = false;
    AnimEdits edits, saved;
    std::filesystem::path file;
    uint64_t version = 0;
    AnimEdits before; // the edits when a drag started (one undo step for the whole drag)
    bool dragging = false;
    // The checker's findings on the shown clip.
    std::vector<ClipFinding> findings;
    std::string findingsFor;
    uint64_t findingsVersion = ~0ull;
    struct ClipCount {
        int clip;
        int limits, jumps;
    };
    std::vector<ClipCount> allFindings;
    int finding = -1;
    // This frame's pose and what it measures.
    Pose pose, measure;
    std::vector<float> over; // per bone: degrees past its limit now (0: inside)
    std::vector<JointAngles> angles;
    editor::PoseMirror mirrorer;
    const ModelData* mirrorRig = nullptr;
    std::vector<glm::vec2> joints; // the bones' screen positions this frame (NaN: off screen)
    // Under the timeline: the picked bone's swing and twist through the clip,
    // or (no bone) how much the whole body turns each frame.
    struct Curve {
        std::string key;
        std::vector<float> a, b;
    } curve;
    int sideTab = 0; // 0 bones, 1 marks, 2 fixes, 3 check, 4 warp, 5 matching
    int wantTab = -1; // a tab to bring to the front once (KHY_EDITOR_CLIP_TAB, a pick in the scene)
    char markText[128] = {};
    bool markProblem = true;
    int drag = 0; // on the timeline: 1 scrub, 2 trim start, 3 trim end, 4 a warp window or contact end (task 46b)
    WarpSpan warpDrag;     // drag 4: the span being moved (name, index, its frames)
    bool warpDragEnd = false; // drag 4: the end moves (else the start)
    bool warpDragWindow = true; // drag 4: a window (else a contact)
    AnimEdits warpBefore;     // the Warp tab: the edits before a drag of its numbers (one undo step)
    std::string warpNote;     // the Warp tab: why Find vault windows found none
    bool visible = false; // the panel showed last frame (a tab behind another doesn't drive the character)
    bool scrollToBone = false; // G169: a bone picked in the scene: the Bones list scrolls to its row once
    // G774: bones (by name) the eye took out of the view, and bones the lock keeps from being picked there (this session).
    std::set<std::string> hiddenBones, lockedBones;
    // KHY_EDITOR_CLIP: a player (and clip) to show once there.
    std::string want, wantClip, wantBone;
    float wantFrame = -1.0f;
    float wantSeconds = -1.0f; // a hand-off from the Studio: its playhead, in seconds
    bool wantAim = false;      // ... and the picked bone's tip (aim) rather than its rings
    int wantFrames = 0;
    // The turning handle on the picked bone (task 54): a drag in progress, one undo step for all of it.
    bool handleDrag = false;
    glm::mat4 handleM{ 1.0f }, handleW0{ 1.0f }; // the rings' matrix while dragged, and the bone where the drag began
    glm::vec3 handleTurn0{ 0.0f };               // the fix's turn when the drag began
    int handleFix = -1;
    AnimEdits handleBefore;
    // Bone rotation by the tip (as in the Studio): the handle moves the picked bone's tip, the bone turns to point there.
    bool aim = false;
    glm::vec3 aimJoint0{ 0.0f }, aimTip0{ 0.0f }; // where the joint and the tip were when the drag began
};

namespace {

// A row of the clip list (G794): the text and a little room, as a list's rows are, not a button's frame height; the
// narrow layout counts its room from the same numbers.
float clipRowHeight() { return gui::fontSize() + gui::style().framePadding.y; }
constexpr float kClipRowGap = 2.0f; // px between two rows

glm::vec4 colourVec(ui::Colour c, float alpha = 1.0f) { return gui::toVec4(ui::colour(c, alpha)); }

std::string lower(std::string s) {
    for (char& c : s) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    return s;
}

// Which side of the body a bone is on: -1 left, 1 right, 0 the middle.
int sideOf(const std::string& bone) {
    const std::string c = canonicalBoneName(bone);
    if (c.ends_with("_l")) return -1;
    if (c.ends_with("_r")) return 1;
    const std::string l = lower(bone);
    if (l.ends_with("_l") || l.ends_with(".l") || l.find("left") != std::string::npos) return -1;
    if (l.ends_with("_r") || l.ends_with(".r") || l.find("right") != std::string::npos) return 1;
    return 0;
}
// Left cyan, right magenta, the middle lime (the scene's bones and the bone list alike).
ui::Colour sideColour(int side) { return side < 0 ? ui::Colour::Cyan : side > 0 ? ui::Colour::Magenta : ui::Colour::Lime; }

int lastFrame(const AnimationSet& set, int clip) { return std::max(1, int(std::floor(set.fullDuration(clip) * set.sampleRate(clip) + 0.5f))); }

// The trim in frames on the clip as made: [first, last].
void trimFrames(const ClipEdit* e, int last, float& first, float& end) {
    first = 0.0f;
    end = float(last);
    if (!e || !e->trimmed()) return;
    first = std::clamp(e->trimStart, 0.0f, float(last));
    end = e->trimEnd < 0.0f ? float(last) : std::clamp(e->trimEnd, first, float(last));
}

// The pose at a frame of the clip as made: as the game plays it (`layers`:
// its trim, fixes, held limits), or as made (`original`, or outside the trim).
void samplePlayed(const AnimationSet& set, int clip, float frame, bool original, AnimationSet::Layers layers, Pose& out) {
    const float seconds = frame / set.sampleRate(clip);
    const ClipLayer* layer = set.clipLayer(clip);
    const bool trimmed = layer && layer->trimmed();
    const bool inside = !trimmed || (seconds >= layer->trimStart - 1e-4f && seconds <= layer->trimEnd + 1e-4f);
    if (original || !inside)
        set.sample(clip, seconds, false, out, AnimationSet::Layers::None);
    else
        set.sample(clip, trimmed ? std::max(0.0f, seconds - layer->trimStart) : seconds, false, out, layers);
}

float turnBetween(const glm::quat& a, const glm::quat& b) {
    return glm::degrees(2.0f * std::acos(std::clamp(std::abs(glm::dot(a, b)), 0.0f, 1.0f)));
}

// x y z side by side, each marked with Godot's red, green and blue.
bool dragAxes(const char* id, glm::vec3& v, float speed, float lo, float hi, const char* format, bool* activated, bool* released) {
    gui::pushId(id);
    bool changed = false;
    const float gap = std::round(gui::style().itemSpacing.x * 0.75f);
    const float w = std::max(20.0f, (gui::contentRegionAvail().x - gap * 2.0f) / 3.0f);
    static constexpr ui::Colour kAxis[] = { ui::Colour::Bad, ui::Colour::Good, ui::Colour::Info };
    static constexpr const char* kNames[] = { "x", "y", "z" };
    for (int k = 0; k < 3; ++k) {
        if (k) gui::sameLine(0.0f, gap);
        gui::pushId(k);
        gui::setNextItemWidth(w);
        const glm::vec2 at = gui::cursorScreenPos();
        changed |= gui::dragFloat("##c", &v[k], speed, lo, hi, format);
        if (activated) *activated |= gui::isItemActivated();
        if (released) *released |= gui::isItemDeactivatedAfterEdit();
        ui::itemTip("%s (Ctrl+click to type)", kNames[k]);
        gui::windowDrawList().addRectFilled(at, glm::vec2(at.x + 3.0f, at.y + gui::itemRectSize().y), ui::colour(kAxis[k]), 2.0f);
        gui::popId();
    }
    gui::popId();
    return changed;
}

// A bar from 0 to `limit`, filled to `value`: green inside, yellow near it, red past it.
void limitBar(float value, float limit, const char* text) {
    const float w = gui::contentRegionAvail().x, h = gui::frameHeight();
    const glm::vec2 at = gui::cursorScreenPos();
    gui::dummy(glm::vec2(w, h));
    gui::DrawList dl = gui::windowDrawList();
    const float top = std::max(limit * 1.25f, value) + 1e-3f;
    dl.addRectFilled(at, glm::vec2(at.x + w, at.y + h), ui::colour(ui::Colour::Night, 0.8f), 3.0f);
    const ui::Colour c = value > limit ? ui::Colour::Bad : value > limit * 0.9f ? ui::Colour::Warn : ui::Colour::Good;
    dl.addRectFilled(at, glm::vec2(at.x + w * std::min(1.0f, value / top), at.y + h), ui::colour(c, 0.75f), 3.0f);
    const float lx = at.x + w * (limit / top);
    ui::line(dl, glm::vec2(lx, at.y), glm::vec2(lx, at.y + h), ui::colour(ui::Colour::Mist), 2.0f);
    const glm::vec2 sz = gui::calcTextSize(text);
    dl.addText(glm::vec2(at.x + 6.0f, at.y + (h - sz.y) * 0.5f), ui::colour(ui::Colour::Mist), text);
}

} // namespace

ClipViewState& EditorModule::clipView() const {
    if (!m_clipView) m_clipView = std::make_shared<ClipViewState>();
    return *m_clipView;
}

// ---------------------------------------------------------------- edits

void EditorModule::loadClipEdits() {
    ClipViewState& c = clipView();
    if (c.editsLoaded) return;
    c.editsLoaded = true;
    auto* scripts = m_app ? m_app->getModule<ScriptModule>() : nullptr;
    c.file = scripts ? AnimEdits::fileIn(scripts->scriptsDir()) : std::filesystem::path("editor_animation.json");
    // The game loaded them already when it started (ScriptModule); else the file.
    if (const auto& live = watch::animEdits())
        c.edits = *live;
    else if (std::string why; !c.edits.load(c.file, &why))
        log::get(name())->warn("clip viewer: {}", why);
    c.saved = c.edits; // nothing to save until something changes
}

void EditorModule::setClipEdits(const AnimEdits& edits) {
    ClipViewState& c = clipView();
    c.edits = edits;
    ++c.version;
    watch::setAnimEdits(std::make_shared<AnimEdits>(c.edits)); // live in game: every named player, every model's clips
}

void EditorModule::clipEditStep(const std::string& label, const AnimEdits& before) {
    ClipViewState& c = clipView();
    const AnimEdits after = c.edits;
    setClipEdits(after);
    m_undo.push({ label, [this, before] { setClipEdits(before); }, [this, after] { setClipEdits(after); } });
}

const AnimEdits& EditorModule::clipEditsNow() {
    loadClipEdits();
    return clipView().edits;
}

void EditorModule::changeClipEdit(const std::string& clip, const std::string& label, const std::function<void(ClipEdit&)>& apply) {
    loadClipEdits();
    ClipViewState& c = clipView();
    const AnimEdits before = c.edits;
    ClipEdit& e = c.edits.clips[clip];
    apply(e);
    e.sortEvents();
    if (e.empty()) c.edits.clips.erase(clip);
    clipEditStep(label, before);
}

std::shared_ptr<const AnimEdits> EditorModule::liveClipEdits() {
    loadClipEdits();
    // Read from the file, the game not started yet: made live like an edit would, so every view plays the same.
    if (!watch::animEdits() && !(clipView().edits == AnimEdits{})) watch::setAnimEdits(std::make_shared<AnimEdits>(clipView().edits));
    return watch::animEdits();
}

bool EditorModule::clipEditsDirty() const { return m_clipView && m_clipView->editsLoaded && !(m_clipView->edits == m_clipView->saved); }

bool EditorModule::saveClipEdits(std::string* message) {
    ClipViewState& c = clipView();
    // Not read yet (no character shown): nothing was changed, and the file's place is not known, so nothing is written.
    // It wrote "<program>/runtime/.tmp" before (U3 sweep b54: refused as outside the project).
    if (!c.editsLoaded || c.file.empty()) {
        if (message) *message = "No clip edits to save";
        return true;
    }
    std::string why;
    if (!c.edits.save(c.file, &why)) {
        if (message) *message = "clip edits not saved: " + why;
        return false;
    }
    c.saved = c.edits;
    if (message) *message = "clip edits to " + c.file.string();
    return true;
}

// ---------------------------------------------------------------- picking things

bool EditorModule::showClips(const std::string& player, const std::string& clip) {
    openView(Workspace::Animation, editor_windows::kClips);
    ClipViewState& c = clipView();
    m_showClips = true;
    m_prefs.showPanel = true;
    focusWindow(kClips);
    const std::vector<AnimSource>& sources = animSources(m_app);
    bool found = player.empty() && c.has;
    for (const AnimSource& s : sources) {
        if (!s.clips || !s.rig) continue;
        if (player.empty() ? !c.has : lower(s.label).find(lower(player)) != std::string::npos) {
            if (c.picked != s.key) {
                c.picked = s.key;
                c.clip = -1;
                c.clipName.clear();
                c.bone = -1;
                c.scanWanted = true;
            }
            c.src = s;
            c.has = true;
            found = true;
            break;
        }
    }
    if (!found) return false;
    if (!clip.empty()) {
        std::vector<std::string> names;
        names.reserve(static_cast<size_t>(c.src.clips->clipCount()));
        for (size_t i = 0; i < c.src.clips->clipCount(); ++i) names.push_back(c.src.clips->clipName(int(i)));
        const int i = editor::clipNamed(names, clip);
        if (i < 0) return false;
        pickClip(i);
    }
    return true;
}

void EditorModule::showClipsAt(const std::string& player, const std::string& clip, float seconds, const std::string& bone, bool aim) {
    ClipViewState& c = clipView();
    loadClipEdits();
    auto land = [this, seconds, bone, aim] {
        ClipViewState& v = clipView();
        if (!v.src.clips || v.clip < 0) return;
        v.frame = std::clamp(seconds * v.src.clips->sampleRate(v.clip), 0.0f, float(lastFrame(*v.src.clips, v.clip)));
        v.playing = false;
        if (!bone.empty() && v.src.rig)
            if (const int b = v.src.rig->findBone(bone); b >= 0) {
                pickBone(b);
                v.aim = aim;
            }
    };
    if (showClips(player, clip)) {
        land();
        return;
    }
    // Not listed yet (the list looks twice a second): wait for it, then land on the same frame and bone.
    watchForClip(player + ":" + clip);
    c.wantSeconds = seconds;
    c.wantBone = bone;
    c.wantAim = aim;
}

void EditorModule::pickClip(int clip) {
    ClipViewState& c = clipView();
    if (!c.has || !c.src.clips || clip < 0 || size_t(clip) >= c.src.clips->clipCount()) return;
    c.clip = clip;
    c.clipName = c.src.clips->clipName(clip);
    const ClipEdit* e = c.edits.clip(c.clipName);
    float first = 0.0f, end = 0.0f;
    trimFrames(e, lastFrame(*c.src.clips, clip), first, end);
    c.frame = first;
    c.fix = c.mark = c.finding = -1;
    if (c.pick == ClipViewState::Pick::Fix || c.pick == ClipViewState::Pick::Mark) c.pick = c.bone >= 0 ? ClipViewState::Pick::Bone : ClipViewState::Pick::None;
    c.loop = true; // the viewer goes round and round, like a viewer should; the checker's seam goes by the clip's name
    c.playing = true;
}

// G169: the camera flies to a bone of the Clip Viewer's character, as the Studio's studioFrameBone does for its copy.
void EditorModule::clipFrameBone(int bone) {
    ClipViewState& c = clipView();
    auto* models = m_app ? m_app->getModule<ModelModule>() : nullptr;
    if (!models || !c.src.instance || !c.src.rig || bone < 0) return;
    const auto inst = ModelModule::InstanceId(c.src.instance);
    const std::vector<glm::mat4> bones = models->boneWorld(inst);
    if (size_t(bone) >= bones.size()) return;
    const glm::mat4 place = models->transform(inst);
    std::vector<glm::mat4> world(bones.size());
    for (size_t b = 0; b < bones.size(); ++b) world[b] = place * bones[b];
    editor::BoneLine line;
    glm::vec3 lo, hi;
    if (editor::boneLineOf(*c.src.rig, world, bone, line)) {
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

// G169 (PC b302d76a4: the bone overlay stayed in the Scene view after leaving the Clip Viewer): the panel only runs while
// it is the Animation view's middle, so leaving it let go of nothing. Called each frame from syncView: once the Clip Viewer
// is not shown, it lets go of the character's pose and its bones stop drawing.
void EditorModule::clipLeftView() {
    if (!m_clipView || !m_clipView->visible) return;
    if (m_view == Workspace::Animation && m_middle[size_t(Workspace::Animation)] == editor_windows::kClips) return;
    m_clipView->visible = false;
    if (m_clipView->overridden) {
        if (auto* models = m_app ? m_app->getModule<ModelModule>() : nullptr)
            models->setBoneWorldOverride(ModelModule::InstanceId(m_clipView->overridden), {});
        m_clipView->overridden = 0;
    }
    m_boneHandleShown = false;
}

void EditorModule::pickBone(int bone) {
    ClipViewState& c = clipView();
    c.bone = bone;
    c.pick = bone >= 0 ? ClipViewState::Pick::Bone : ClipViewState::Pick::None;
    c.fix = -1;
    if (bone >= 0) inspectClip();
}

std::string EditorModule::clipShown() const {
    if (!m_clipView || !m_clipView->has || m_clipView->clip < 0 || !m_clipView->src.clips) return std::string();
    const ClipViewState& c = *m_clipView;
    char text[256];
    std::snprintf(text, sizeof text, "%s: %s frame %d/%d", c.src.label.c_str(), editor::clipShortName(c.clipName).c_str(), int(std::floor(c.frame + 0.5f)),
                  lastFrame(*c.src.clips, c.clip));
    return text;
}

void EditorModule::watchForClip(const std::string& spec) {
    ClipViewState& c = clipView();
    const size_t colon = spec.find(':');
    c.want = spec.substr(0, colon);
    c.wantClip = colon == std::string::npos ? std::string() : spec.substr(colon + 1);
    if (const char* f = dev::env("KHY_EDITOR_CLIP_FRAME"); f && *f) c.wantFrame = float(khy::toDouble(f));
    if (const char* b = dev::env("KHY_EDITOR_CLIP_BONE"); b && *b) c.wantBone = b;
    // KHY_EDITOR_CLIP_TIP=1: the picked bone's tip handle (drag where its tip goes: lowerarm_r's tip is the hand), as a
    // click on the tip does (Kees 9 Dec 20:56: a session moving the hands per clip)
    if (const char* t = dev::env("KHY_EDITOR_CLIP_TIP"); t && *t == '1') c.wantAim = true;
    if (const char* t = dev::env("KHY_EDITOR_CLIP_TAB"); t && *t) {
        const std::string tab = lower(t);
        c.wantTab = tab == "notes" || tab == "marks" ? 1 : tab == "fixes" ? 2 : tab == "check" ? 3 : tab == "warp" ? 4 : tab == "matching" ? 5 : 0;
    }
    c.wantFrames = 0;
    if (c.want.empty()) c.want = "*";
    // The Clip Viewer in front at once, also while the game has no player yet (a menu first): it fills in when
    // the player turns up, instead of the scene view (Kees 9 Dec 20:10, the slide clips).
    openView(Workspace::Animation, editor_windows::kClips);
    m_showClips = true;
    m_prefs.showPanel = true;
    focusWindow(kClips);
}

// ---------------------------------------------------------------- every frame

void EditorModule::clipFrame() {
    ClipViewState& c = clipView();
    auto* models = m_app ? m_app->getModule<ModelModule>() : nullptr;
    if (!c.want.empty() && m_openFrames >= 3) {
        loadClipEdits();
        if (showClips(c.want == "*" ? std::string() : c.want, c.wantClip)) {
            if (c.wantFrame >= 0.0f) {
                c.frame = c.wantFrame;
                c.playing = false;
            } else if (c.wantSeconds >= 0.0f && c.src.clips && c.clip >= 0) {
                c.frame = std::clamp(c.wantSeconds * c.src.clips->sampleRate(c.clip), 0.0f, float(lastFrame(*c.src.clips, c.clip)));
                c.playing = false;
            }
            if (!c.wantBone.empty() && c.src.rig) {
                const int b = c.src.rig->findBone(c.wantBone);
                if (b >= 0) pickBone(b);
                c.aim = b >= 0 && c.wantAim;
            }
            c.want.clear();
            c.wantSeconds = -1.0f;
            c.wantAim = false;
        } else if (++c.wantFrames > 3600) { // a minute: a game can start on its menu (KHY_MAIN_MENU=0 skips it)
            std::string seen;
            for (const AnimSource& s : animSources(m_app))
                if (s.clips && s.rig) seen += (seen.empty() ? "" : ", ") + s.label;
            log::get(name())->warn("clip viewer: no player or clip like '{}{}{}' turned up (players: {})", c.want, c.wantClip.empty() ? "" : ":",
                                   c.wantClip, seen.empty() ? std::string("none") : seen);
            c.want.clear();
        }
    }
    // The pick, this frame (a player can go away).
    const std::vector<AnimSource>& sources = animSources(m_app);
    bool alive = false;
    for (const AnimSource& s : sources)
        if (s.key == c.picked && s.clips && s.rig) {
            c.src = s;
            alive = true;
        }
    if (!alive) {
        c.has = false;
        for (const AnimSource& s : sources)
            if (s.clips && s.rig) { // the first that can show its clips
                c.picked = s.key;
                c.src = s;
                c.has = true;
                c.clip = -1;
                c.clipName.clear();
                c.scanWanted = true;
                break;
            }
    } else {
        c.has = true;
    }
    // Let go of a character it no longer shows (or when the panel is closed, or behind another tab).
    const bool drive = c.has && m_showClips && c.visible && c.onCharacter && c.clip >= 0 && c.src.instance && models;
    if (c.overridden && models && (!drive || c.overridden != c.src.instance)) {
        models->setBoneWorldOverride(ModelModule::InstanceId(c.overridden), {});
        c.overridden = 0;
    }
    if (!c.has || !m_showClips) return;
    loadClipEdits();
    AnimationSet& set = *c.src.clips;
    const ModelData& rig = *c.src.rig;
    // The clip kept by name: a set made again, or clips added, keep the pick.
    if (!c.clipName.empty() && (c.clip < 0 || size_t(c.clip) >= set.clipCount() || set.clipName(c.clip) != c.clipName)) {
        c.clip = -1;
        for (size_t i = 0; i < set.clipCount(); ++i)
            if (set.clipName(int(i)) == c.clipName) c.clip = int(i);
    }
    // What the character plays now, noted as used.
    if (c.src.player)
        for (const editor::AnimRow& r : editor::animRows(*c.src.player))
            if (!r.clip.empty() && r.shows > 0.02f) c.seen.insert(r.clip);
    // Where the game names its clips: once per character, in the background.
    if (c.scanWanted && !c.scan.valid()) {
        c.scanWanted = false;
        c.folders.clear();
        if (auto* scripts = m_app->getModule<ScriptModule>()) {
            c.folders.emplace_back(scripts->scriptsDir());
            // The game's own folder (games/<game>: its C++ too) when it is one: a game.json or CMakeLists.txt in it.
            const std::filesystem::path game = scripts->projectFolder();
            std::error_code ec;
            if (!game.empty() && (std::filesystem::exists(game / "game.json", ec) || std::filesystem::exists(game / "CMakeLists.txt", ec))) c.folders.push_back(game);
        }
        if (const char* more = dev::env("KHY_EDITOR_SOURCE"); more && *more) { // more folders, ':' between them
            std::string list = more;
            for (size_t at = 0; at <= list.size();) {
                const size_t colon = std::min(list.find(':', at), list.size());
                if (colon > at) c.folders.emplace_back(list.substr(at, colon - at));
                at = colon + 1;
            }
        }
        c.usesNames.clear();
        for (size_t i = 0; i < set.clipCount(); ++i) c.usesNames.push_back(set.clipName(int(i)));
        const std::vector<std::string> names = c.usesNames;
        const std::vector<std::filesystem::path> folders = c.folders;
        c.scan = std::async(std::launch::async, [names, folders] { return editor::findClipUses(names, editor::gameSourceFiles(folders)); });
    }
    if (c.scan.valid() && c.scan.wait_for(std::chrono::seconds(0)) == std::future_status::ready) {
        c.uses = c.scan.get();
        c.scannedFiles = 0;
        for (const auto& u : c.uses) c.scannedFiles += u.size();
    }
    if (c.clip < 0) return;

    // The playhead.
    const int last = lastFrame(set, c.clip);
    const ClipEdit* edit = c.edits.clip(c.clipName);
    float first = 0.0f, end = float(last);
    if (c.inTrim) trimFrames(edit, last, first, end);
    const float rate = set.sampleRate(c.clip);
    if (c.playing && c.drag == 0) {
        c.frame += gui::deltaTime() * c.speed * rate;
        if (c.frame > end || c.frame < first) {
            if (c.loop && end > first)
                c.frame = c.frame > end ? first + std::fmod(c.frame - first, end - first) : end - std::fmod(first - c.frame, end - first);
            else {
                c.frame = std::clamp(c.frame, first, end);
                c.playing = false;
            }
        }
    }
    c.frame = std::clamp(c.frame, 0.0f, float(last));

    // The pose at the playhead: as the game plays it (its trim, fixes and held
    // limits), or as made (Original). Outside the trim it is shown as made.
    samplePlayed(set, c.clip, c.frame, c.original, AnimationSet::Layers::All, c.pose);
    samplePlayed(set, c.clip, c.frame, c.original, AnimationSet::Layers::NoLimits, c.measure);
    // How far each bone is from its limit (the pose before held limits, so they still show).
    const size_t n = std::min(rig.bones.size(), c.measure.size());
    c.over.assign(n, 0.0f);
    c.angles.assign(n, JointAngles{});
    const Pose& rest = set.restPose();
    for (size_t b = 0; b < n && b < rest.size(); ++b) {
        const JointLimit lim = c.edits.limit(rig.bones[b].name);
        c.angles[b] = jointAngles(rest[b].r, c.measure[b].r, boneAxis(rig, int(b)));
        if (lim.swing < 180.0f || lim.twist < 180.0f) c.over[b] = std::max({ 0.0f, c.angles[b].swing - lim.swing, c.angles[b].twist - lim.twist });
    }
    // Onto the character, where it stands in the game.
    if (drive) {
        std::vector<glm::mat4> locals;
        poseToLocals(c.pose, locals);
        if (c.mirror) {
            if (c.mirrorRig != &rig) {
                c.mirrorer = editor::PoseMirror(rig);
                c.mirrorRig = &rig;
            }
            c.mirrorer.apply(rig, locals);
        }
        models->setBoneWorldOverride(ModelModule::InstanceId(c.src.instance), editor::modelSpaceBones(rig, locals));
        c.overridden = c.src.instance;
    }
    // The checker, again whenever the clip or the edits change.
    if (c.findingsFor != c.clipName || c.findingsVersion != c.version) {
        CheckOptions o;
        o.loop = lower(c.clipName).find("loop") != std::string::npos; // UAL and Synty name their cycles *_Loop: their seam counts
        c.findings = checkClip(set, rig, c.clip, c.edits, o);
        c.findingsFor = c.clipName;
        c.findingsVersion = c.version;
        c.finding = -1;
    }
}

// ---------------------------------------------------------------- the panel

void EditorModule::clipPanel() {
    clipFrame();
    ClipViewState& c = clipView();
    if (!m_showClips) {
        c.visible = false;
        return;
    }
    const std::string title = std::string(ui::utf8(tb::Photo).s) + "  Clip Viewer" + kClips;
    c.visible = gui::begin(title.c_str(), &m_showClips);
    if (!c.visible) {
        gui::end();
        return;
    }
    const float fs = gui::fontSize();
    const std::vector<AnimSource>& sources = animSources(m_app);
    // The toolbar: whose clips, then how they show.
    ui::icon(tb::User, ui::colour(ui::Colour::Orange));
    gui::sameLine();
    gui::setNextItemWidth(fs * 11.0f);
    if (gui::beginCombo("##clipplayer", c.has ? c.src.label.c_str() : "No character")) {
        for (const AnimSource& s : sources) {
            if (!s.clips || !s.rig) continue;
            if (gui::selectable(s.label.c_str(), s.key == c.picked) && s.key != c.picked) {
                c.picked = s.key;
                c.src = s;
                c.has = true;
                c.clip = -1;
                c.clipName.clear();
                c.bone = -1;
                c.scanWanted = true;
            }
        }
        gui::endCombo();
    }
    ui::explain("Character", "Whose clips to show. A game's own player shows here once it names it with its clips (khy::watch::add with its "
                             "AnimationSet and rig); models a script animates show by name.");
    if (c.has) {
        ui::sameLineIfFits(ui::buttonWidth(tb::User, "On the character")); // G169: a narrow panel wraps the row, never clips it
        ui::pushIconTint(ui::colour(c.onCharacter ? ui::Colour::Good : ui::Colour::Mist));
        ui::toggle(tb::User, "On the character", &c.onCharacter, "Play it on the character",
                   "The character in the game takes the clip's pose at the playhead, where it stands, in the game's light. Off gives it back "
                   "to the game.");
        ui::popIconTint();
        ui::sameLineIfFits(ui::buttonWidth(tb::FileDiff, "Original"));
        ui::pushIconTint(ui::colour(c.original ? ui::Colour::Warn : ui::Colour::Mist));
        ui::toggle(tb::FileDiff, "Original", &c.original, "The clip as made",
                   "Shows the clip without its trim, fixes and held limits, to compare. Off: as the game plays it now.");
        ui::popIconTint();
        ui::sameLineIfFits(ui::buttonWidth(tb::Hierarchy2, "Bones"));
        ui::pushIconTint(ui::colour(c.bones ? ui::Colour::Lime : ui::Colour::Mist));
        ui::toggle(tb::Hierarchy2, "Bones", &c.bones, "Draw the bones",
                   "The skeleton over the model in the scene view: left cyan, right magenta, the middle lime, the picked bone orange with its x y "
                   "z, a bone past its limit red. Click a joint to pick it.");
        ui::popIconTint();
    }
    ui::sameLineIfFits(gui::frameHeight() * 3.0f); // the bar, Save and Back to saved stay together
    gui::textDisabled("|");
    gui::sameLine();
    const bool dirty = clipEditsDirty();
    ui::pushIconTint(ui::colour(dirty ? ui::Colour::Warn : ui::Colour::Muted));
    gui::beginDisabled(!dirty); // greyed with nothing to save, like Back to saved
    if (ui::iconButton(tb::DeviceFloppy, "##clipsave", dirty ? "Save the clip edits" : "Clip edits saved: nothing to save",
                       "Writes the marks, trims, fixes and limits to editor_animation.json in the scripts folder; the game uses them from then on "
                       "(they already play live now). Ctrl+S saves them with the rest.")) {
        std::string msg;
        saveClipEdits(&msg);
        m_status = msg;
        m_statusUntil = float(gui::time()) + 4.0f;
    }
    gui::endDisabled();
    ui::popIconTint();
    gui::sameLine();
    gui::beginDisabled(!dirty);
    if (ui::iconButton(tb::ArrowBackUp, "##cliprevert", "Back to the saved edits", "Drops what changed since the last save (one undo step).")) {
        const AnimEdits before = c.edits;
        c.edits = c.saved;
        clipEditStep("Clip edits: back to saved", before);
    }
    gui::endDisabled();
    // At the right edge when the row leaves room for it; on a row of its own otherwise (G169, PC 179adf965 at 1920x1080: a
    // fixed sameLine(right) drew it over the Bones button's text when the toolbar already reached the edge).
    // Only in the bottom panel (Windows 5d4b9a34d: with the Clip Viewer in the middle, Taller grew the bottom panel
    // under it and pushed its lists off the screen; a second press didn't bring them back). Docked elsewhere it is hidden.
    const bool inBottom = [] {
        gui::dock::Window me, problems;
        if (!gui::dock::window(gui::hash(editor_windows::kProblems), problems) || problems.dockId == 0) return true; // no bottom panel known
        return gui::dock::window(gui::hash(editor_windows::kClips), me) && me.dockId == problems.dockId;
    }();
    if (inBottom) {
        const float tallX = ui::contentRight() - gui::frameHeight();
        if (gui::itemRectMax().x - gui::windowPos().x + fs * 0.4f <= tallX) gui::sameLine(tallX);
        bool tall = m_tallPanel;
        if (ui::toggle(tall ? tb::Minimize : tb::Maximize, "##cliptall", &tall, "Taller panel",
                       "Makes the bottom panel about half the window (the scene view shrinks above it); again to put it back.")) setTallPanel(tall);
    }

    if (!c.has) {
        ui::emptyState(tb::User, "No animated character yet",
                       "This panel plays a character's animations (walk, run, jump) one by one. A Blank game has no character: add "
                       "the 3D base kit with File > Import Starter Kit (a character with its animations), then press Play.");
        gui::end();
        return;
    }
    const float h = gui::contentRegionAvail().y;
    // Too short for the toolbar, the ruler, a lane and the swing curve (a 1080p window, a big font): the panel
    // is made taller once. The button above puts it back, and then it stays as the person left it.
    if (inBottom && !c.madeTall && !m_tallPanel && h < gui::frameHeight() * 12.0f) {
        c.madeTall = true;
        setTallPanel(true);
    }
    const float wide = gui::contentRegionAvail().x;
    const float listW = std::max(fs * 14.0f, wide * 0.22f);
    const float sideW = std::max(fs * 16.0f, wide * 0.26f);
    const glm::vec2 spacing = gui::style().itemSpacing;
    if (wide - listW - sideW - spacing.x * 2.0f >= fs * 22.0f) {
        gui::beginChild("##cliplist", glm::vec2(listW, h), gui::ChildFlags::None);
        clipList();
        gui::endChild();
        gui::sameLine();
        const float midW = gui::contentRegionAvail().x - sideW - spacing.x;
        gui::beginChild("##cliptime", glm::vec2(midW, h), gui::ChildFlags::None);
        clipTimeline();
        gui::endChild();
        gui::sameLine();
        gui::beginChild("##clipside", glm::vec2(0, h), gui::ChildFlags::None);
        clipSide();
        gui::endChild();
    } else {
        // G169 (PC 1920 x 1080, the Clip Viewer beside the stage): three columns left the timeline 55 px. Narrow, the
        // timeline takes the whole width on top and the clips and the side tabs share the rest under it.
        // (Windows 5d4b9a34d: the bone list showed about 3 rows while an empty timeline kept about 200 px): no clip
        // picked, the timeline keeps a few lines for its message; with one, it keeps its transport, ruler, marks and one
        // lane, and the lists under it get room for the filter, a heading and 9 names. G794 (Windows dfa439c21, a 580 px
        // panel showed 6 names): that room was counted in frame heights, but a name row was a frame height plus the item
        // spacing (39 px for 30) and the timeline kept 6 frame heights; now the rows are list rows (clipRowHeight, 2 px
        // apart) and the room is counted from the same numbers clipList and clipTimeline draw with.
        const float fh = gui::frameHeight();
        const float pitch = clipRowHeight() + kClipRowGap;
        const float listNeed = fh + spacing.y /* filter */ + fh + kClipRowGap /* heading */ + pitch * 9.0f /* names */ + spacing.y;
        const float timeMin = c.clip < 0 ? fh * 3.0f : fh * 1.0f + spacing.y + fh * (1.25f + 1.0f + 0.9f) /* transport, ruler, marks, a lane */;
        const float wantTime = c.clip < 0 ? fh * 3.0f : std::max(h * 0.45f, std::min(h, fh * 12.0f) - spacing.y);
        const float timeH = std::floor(std::min(wantTime, std::max(timeMin, h - listNeed - spacing.y)));
        gui::beginChild("##cliptime", glm::vec2(0, timeH), gui::ChildFlags::None);
        clipTimeline();
        gui::endChild();
        const float lowH = std::max(gui::frameHeight() * 4.0f, h - timeH - spacing.y);
        if (const int key = int(lowH); key != c.laidOut) { // the computed room, for a PC check (G794)
            c.laidOut = key;
            const int names = int(std::floor((lowH - (fh + spacing.y) - (fh + kClipRowGap)) / pitch));
            log::get(name())->info("clip viewer narrow: panel {:.0f} px, timeline {:.0f}, lists {:.0f} = filter, heading and {} name rows of {:.0f} px",
                                   double(h), double(timeH), double(lowH), std::max(0, names), double(pitch));
        }
        gui::beginChild("##cliplist", glm::vec2(std::floor((wide - spacing.x) * 0.45f), lowH), gui::ChildFlags::None);
        clipList();
        gui::endChild();
        gui::sameLine();
        gui::beginChild("##clipside", glm::vec2(0, lowH), gui::ChildFlags::None);
        clipSide();
        gui::endChild();
    }
    // Space plays and pauses, the arrows step a frame, while the panel has the keys.
    if (gui::isWindowFocused(gui::FocusedFlags::RootAndChildWindows) && !gui::wantTextInput() && c.clip >= 0) {
        if (gui::isKeyPressed(khy::Key::Space, false)) c.playing = !c.playing;
        if (gui::isKeyPressed(khy::Key::Left)) {
            c.playing = false;
            c.frame = std::max(0.0f, std::floor(c.frame + 0.5f) - 1.0f);
        }
        if (gui::isKeyPressed(khy::Key::Right)) {
            c.playing = false;
            c.frame = std::min(float(lastFrame(*c.src.clips, c.clip)), std::floor(c.frame + 0.5f) + 1.0f);
        }
    }
    gui::end();
}

void EditorModule::clipList() {
    ClipViewState& c = clipView();
    AnimationSet& set = *c.src.clips;
    const float fs = gui::fontSize();
    gui::setNextItemWidth(-FLT_MIN);
    gui::inputTextWithHint("##clipfilter", "Filter clips (words)", c.filter, sizeof c.filter);
    ui::explain("Filter", "Shows the clips whose names have every word typed here (any case).");
    const std::vector<int> shown = editor::findClips(set, c.filter);
    auto usesOf = [&](int clip) -> const std::vector<editor::ClipUse>* {
        if (size_t(clip) >= c.uses.size() || size_t(clip) >= c.usesNames.size() || c.usesNames[size_t(clip)] != set.clipName(clip)) return nullptr;
        return &c.uses[size_t(clip)];
    };
    std::vector<int> used, other;
    for (int i : shown) {
        const auto* u = usesOf(i);
        ((u && !u->empty()) || c.seen.count(set.clipName(i)) ? used : other).push_back(i);
    }
    gui::beginChild("##clips", glm::vec2(0, 0), gui::ChildFlags::None);
    // List rows, 2 px apart (G794: a frame height and the full item spacing each showed 6 names in a 580 px panel).
    const float rowH = clipRowHeight();
    gui::pushStyleVar(gui::StyleVar::ItemSpacing, glm::vec2(gui::style().itemSpacing.x, kClipRowGap));
    auto rows = [&](const std::vector<int>& list) {
        for (int i : list) {
            const std::string& name = set.clipName(i);
            const std::string label = editor::clipShortName(name);
            const ClipEdit* e = c.edits.clip(name);
            const auto* u = usesOf(i);
            const bool seen = c.seen.count(name) > 0;
            gui::pushId(i);
            const bool sel = i == c.clip;
            const glm::vec2 at = gui::cursorScreenPos();
            if (gui::selectable("##row", sel, gui::SelectableFlags::AllowOverlap, glm::vec2(0, rowH))) pickClip(i);
            ui::hasTip(); // its name, length, where the game names it (below)
            if (gui::isItemHovered(gui::HoveredFlags::ForTooltip) && gui::beginTooltip()) {
                gui::textUnformatted(name.c_str());
                gui::textColored(colourVec(ui::Colour::Muted), "%d frames, %.2f s at %.0f a second", lastFrame(set, i) + 1, double(set.fullDuration(i)),
                                   double(set.sampleRate(i)));
                if (seen) gui::textColored(colourVec(ui::Colour::Good), "Seen playing on %s", c.src.label.c_str());
                if (u && !u->empty()) {
                    gui::textColored(colourVec(ui::Colour::Info), "Named in the game's files:");
                    for (size_t k = 0; k < u->size() && k < 8; ++k)
                        gui::textColored(colourVec(ui::Colour::Muted), "  %s:%d  %s", std::filesystem::path((*u)[k].file).filename().string().c_str(),
                                           (*u)[k].line, (*u)[k].text.c_str());
                    if (u->size() > 8) gui::textColored(colourVec(ui::Colour::Muted), "  and %zu more", u->size() - 8);
                }
                if (e && !e->empty())
                    gui::textColored(colourVec(ui::Colour::Warn), "%zu mark(s), %zu fix(es)%s", e->marks.size(), e->fixes.size(), e->trimmed() ? ", trimmed" : "");
                gui::endTooltip();
            }
            // The row: an icon by what it is, the name, then its badges.
            gui::DrawList dl = gui::windowDrawList();
            const float y = at.y + (rowH - fs) * 0.5f;
            const bool cycle = lower(name).find("loop") != std::string::npos;
            const ui::Utf8 icon = ui::utf8(cycle ? tb::RefreshDot : tb::PlayerPlay);
            dl.addText(glm::vec2(at.x + 2.0f, y), ui::colour(seen ? ui::Colour::Good : cycle ? ui::Colour::Teal : ui::Colour::Orange), icon.s);
            float right = at.x + gui::contentRegionAvail().x - 2.0f;
            auto badge = [&](ui::Icon ic, ui::Colour col, const char* text) {
                const ui::Utf8 g = ui::utf8(ic);
                const float gw = gui::calcTextSize(g.s).x, tw = gui::calcTextSize(text).x;
                right -= gw + fs * 0.2f + tw;
                dl.addText(glm::vec2(right, y), ui::colour(col), g.s);
                dl.addText(glm::vec2(right + gw + fs * 0.2f, y), ui::colour(col), text);
                right -= fs * 0.5f;
            };
            char t[24]; // any size_t, so GCC 16 sees no truncation
            if (e && !e->fixes.empty()) {
                std::snprintf(t, sizeof t, "%zu", e->fixes.size());
                badge(tb::Tool, ui::Colour::Warn, t);
            }
            if (e) {
                const size_t problems = size_t(std::count_if(e->marks.begin(), e->marks.end(), [](const ClipMark& m) { return m.problem; }));
                if (!e->marks.empty()) {
                    std::snprintf(t, sizeof t, "%zu", e->marks.size());
                    badge(tb::Bookmark, problems ? ui::Colour::Bad : ui::Colour::Periwinkle, t);
                }
            }
            if (u && !u->empty()) {
                std::snprintf(t, sizeof t, "%zu", u->size());
                badge(tb::Link, ui::Colour::Info, t);
            }
            // The name in the room left of the badges, cut with "..." (G830, Windows 1b71ea8cb: a narrow list drew the link
            // icon and its count over Crouch_Fwd_Loop and Jog_Fwd_Loop); the whole name is in the tooltip.
            const float nameX = at.x + fs * 1.4f, room = right - nameX - fs * 0.2f;
            std::string shownHere = label;
            if (gui::calcTextSize(shownHere.c_str()).x > room) {
                while (!shownHere.empty() && gui::calcTextSize((shownHere + "...").c_str()).x > room) {
                    while (!shownHere.empty() && (static_cast<unsigned char>(shownHere.back()) & 0xC0) == 0x80) shownHere.pop_back(); // a whole UTF-8 letter
                    if (!shownHere.empty()) shownHere.pop_back();
                }
                shownHere += "...";
            }
            if (room > gui::calcTextSize("...").x) dl.addText(glm::vec2(nameX, y), ui::colour(ui::Colour::Mist, sel ? 1.0f : 0.92f), shownHere.c_str());
            gui::treeLeafLine(glm::vec2(at.x + 2.0f, at.y + rowH * 0.5f)); // its group's guide line reaches its icon (Kees 19 Dec)
            gui::popId();
        }
    };
    char head[64];
    std::snprintf(head, sizeof head, "Used by the game (%zu)", used.size());
    if (ui::treeNode(tb::DeviceGamepad2, head, true, "Clips the game's scripts or code name, or that played on this character while the editor watched.")) { // rows draw their lines in rows
        rows(used);
        if (used.empty()) gui::textDisabled(c.scan.valid() ? "Looking through the game's files..." : "None named or seen yet.");
        gui::treePop();
    }
    std::snprintf(head, sizeof head, "Other clips (%zu)", other.size());
    if (ui::treeNode(tb::Books, head, used.empty(), "The rest of this character's clips: in its files, not named by the game.")) { // rows draw their lines in rows
        rows(other);
        gui::treePop();
    }
    gui::popStyleVar();
    gui::dummy(glm::vec2(0, fs * 0.2f));
    if (ui::button(tb::Refresh, "Look again", "Looks through the game's files again for the clips they name (after you changed a script)."))
        c.scanWanted = true;
    std::string where;
    for (const auto& f : c.folders) where += (where.empty() ? "" : ", ") + f.string();
    ui::itemTip("Looked in: %s", where.empty() ? "nothing (no scripts folder)" : where.c_str());
    gui::endChild();
}

void EditorModule::clipTimeline() {
    ClipViewState& c = clipView();
    const float fs = gui::fontSize();
    if (c.clip < 0) {
        gui::dummy(glm::vec2(0, fs));
        gui::pushTextWrapPos(0.0f);
        gui::textDisabled("Pick a clip on the left: it plays on %s in the scene, frame by frame. The ones the game uses are at the top.",
                            c.src.label.c_str());
        gui::popTextWrapPos();
        return;
    }
    AnimationSet& set = *c.src.clips;
    const int last = lastFrame(set, c.clip);
    const float rate = set.sampleRate(c.clip);
    const ClipEdit* edit = c.edits.clip(c.clipName);
    float trimA = 0.0f, trimB = float(last);
    trimFrames(edit, last, trimA, trimB);

    // The transport: to the start, a frame back, play, a frame on, to the end; the frame; speed; loop, mirror, trim.
    auto jump = [&](float f) {
        c.playing = false;
        c.frame = std::clamp(f, 0.0f, float(last));
    };
    const float startAt = c.inTrim ? trimA : 0.0f, endAt = c.inTrim ? trimB : float(last);
    if (ui::iconButton(tb::PlayerSkipBack, "##first", "To the start", "The first frame (of the trim, when it plays inside it).", "Home")) jump(startAt);
    gui::sameLine();
    if (ui::iconButton(tb::CaretLeft, "##prev", "A frame back", "Pauses and goes back one frame.", "Left")) jump(std::floor(c.frame + 0.5f) - 1.0f);
    gui::sameLine();
    ui::pushIconTint(ui::colour(c.playing ? ui::Colour::Warn : ui::Colour::Good));
    if (ui::iconButton(c.playing ? tb::PlayerPause : tb::PlayerPlay, "##play", c.playing ? "Pause" : "Play", "Plays the clip on the character, or holds it.",
                       "Space"))
        c.playing = !c.playing;
    ui::popIconTint();
    gui::sameLine();
    if (ui::iconButton(tb::CaretRight, "##next", "A frame on", "Pauses and goes on one frame.", "Right")) jump(std::floor(c.frame + 0.5f) + 1.0f);
    gui::sameLine();
    if (ui::iconButton(tb::ArrowForward, "##last", "To the end", "The last frame (of the trim, when it plays inside it).", "End")) jump(endAt);
    gui::sameLine();
    // The clip's name, then the frame, large: what a note or a fix refers to.
    {
        gui::alignTextToFramePadding();
        const size_t bar = c.clipName.rfind('|'); // "Armature|Idle_Loop": the part after the rig's name
        gui::textUnformatted(bar == std::string::npos ? c.clipName.c_str() : c.clipName.c_str() + bar + 1);
        ui::explain("Clip", "The clip shown (picked in the list on the left).");
        gui::sameLine();
        char text[32];
        std::snprintf(text, sizeof text, "%d / %d", int(std::floor(c.frame + 0.5f)), last);
        ui::pushFont(ui::font(ui::Font::Heading));
        gui::alignTextToFramePadding();
        gui::textColored(colourVec(ui::Colour::Orange), "%s", text);
        gui::popFont();
        ui::explain("Frame", "The frame shown now and the clip's last frame (frames count from 0). Notes and fixes are by frame.");
        gui::sameLine();
        gui::textColored(colourVec(ui::Colour::Muted), "%.2f s", double(c.frame / rate));
    }
    gui::sameLine();
    gui::setNextItemWidth(fs * 6.5f);
    gui::sliderFloat("##clipspeed", &c.speed, 0.05f, 2.0f, "speed x%.2f", gui::SliderFlags::Logarithmic);
    ui::explain("Speed", "How fast it plays here: 0.1 to see a quick move, 1 as made. Only the viewer; the game plays at its own speed.");
    gui::sameLine();
    ui::toggle(tb::RefreshDot, "##cliploop", &c.loop, "Loop", "Starts again at the end; off, it stops on the last frame.");
    gui::sameLine();
    ui::pushIconTint(ui::colour(c.mirror ? ui::Colour::Magenta : ui::Colour::Mist));
    ui::toggle(tb::FlipVertical, "##clipmirror", &c.mirror, "Mirror",
               "Plays it on the other side: left and right swap (khy/AnimRig.h mirrorAnimation, one pose at a time). Only the viewer.");
    ui::popIconTint();
    gui::sameLine();
    gui::textDisabled("|");
    gui::sameLine();
    auto trimTo = [&](float a, float b, const char* label) {
        const AnimEdits before = c.edits;
        ClipEdit& e = c.edits.clips[c.clipName];
        e.trimStart = a;
        e.trimEnd = b;
        if (e.trimStart <= 0.0f && e.trimEnd >= float(last)) {
            e.trimStart = 0.0f;
            e.trimEnd = -1.0f;
        }
        if (e.empty()) c.edits.clips.erase(c.clipName);
        clipEditStep(label, before);
        edit = c.edits.clip(c.clipName); // Untrim may have taken the whole entry away, and the rest of this frame draws it (R39)
        trimFrames(edit, last, trimA, trimB);
    };
    const float here = std::floor(c.frame + 0.5f);
    if (ui::iconButton(tb::FoldUp, "##trimin", "Trim: start here", "The clip starts at this frame in game (the frames before it are left out).", "["))
        trimTo(std::min(here, trimB - 1.0f), trimB, "Trim start");
    gui::sameLine();
    if (ui::iconButton(tb::FoldDown, "##trimout", "Trim: end here", "The clip ends at this frame in game (the frames after it are left out).", "]"))
        trimTo(trimA, std::max(here, trimA + 1.0f), "Trim end");
    gui::sameLine();
    gui::beginDisabled(!(edit && edit->trimmed()));
    if (ui::iconButton(tb::X, "##trimclear", "Untrim", "The whole clip again.")) trimTo(0.0f, float(last), "Untrim");
    gui::endDisabled();
    gui::sameLine();
    ui::toggle(tb::Minimize, "##intrim", &c.inTrim, "Play inside the trim", "Plays and loops only the trimmed part, as the game does. Off: the whole clip.");
    if (gui::isWindowFocused(gui::FocusedFlags::RootAndChildWindows) && !gui::wantTextInput()) {
        if (gui::isKeyPressed(khy::Key::Home)) jump(startAt);
        if (gui::isKeyPressed(khy::Key::End)) jump(endAt);
        if (gui::isKeyPressed(khy::Key::LeftBracket)) trimTo(std::min(here, trimB - 1.0f), trimB, "Trim start");
        if (gui::isKeyPressed(khy::Key::RightBracket)) trimTo(trimA, std::max(here, trimA + 1.0f), "Trim end");
    }

    // The timeline: the ruler with the checker's ticks and the playhead, the
    // notes' flags, then a lane for each fixed bone with its fixes as bars.
    std::vector<std::string> lanes;
    if (edit)
        for (const BoneFix& f : edit->fixes)
            if (std::find(lanes.begin(), lanes.end(), f.bone) == lanes.end()) lanes.push_back(f.bone);
    // The clip's motion-warp track as the game baked it, with the moves made here (task 46b): its windows in one lane
    // (where the hands land on the edge, the body is over, the feet land), and a lane per limb for its contacts.
    const std::shared_ptr<const WarpTrack> warp = editedWarp(watch::warp(c.clipName), &c.edits);
    static const char* kLimbs[] = { "handL", "handR", "footL", "footR" };
    std::vector<int> warpLanes; // -1: the windows; 0..3: a limb's contacts
    if (warp && !warp->windows.empty()) warpLanes.push_back(-1);
    for (int l = 0; l < 4 && warp; ++l)
        if (std::any_of(warp->contacts.begin(), warp->contacts.end(), [&](const WarpContact& k) { return k.limb == l; })) warpLanes.push_back(l);
    const size_t laneCount = lanes.size() + warpLanes.size();
    gui::DrawList dl = gui::windowDrawList();
    const float line = gui::frameHeight();
    const float rulerH = line * 1.25f, markH = line, laneH = line * 0.9f;
    const float avail = gui::contentRegionAvail().x;
    const float labelW = std::min(fs * 7.5f, avail * 0.25f);
    const glm::vec2 origin = gui::cursorScreenPos();
    const float height = std::max(rulerH + markH + laneH * float(std::max<size_t>(laneCount, 1)), gui::contentRegionAvail().y - line * 0.2f);
    const float x0 = origin.x + labelW, x1 = origin.x + avail - fs * 1.4f; // room for the last frame's number
    auto xOf = [&](float f) { return x0 + (x1 - x0) * (f / float(last)); };
    auto frameAt = [&](float x) { return std::clamp((x - x0) / std::max(1.0f, x1 - x0) * float(last), 0.0f, float(last)); };
    gui::invisibleButton("##timeline", glm::vec2(avail, height));
    const bool hovered = gui::isItemHovered();
    const glm::vec2 mouse = gui::mousePos();
    dl.addRectFilled(origin, glm::vec2(origin.x + avail, origin.y + height), ui::colour(ui::Colour::Night, 0.55f), 4.0f);
    // The ruler.
    const float ry = origin.y;
    dl.addRectFilled(glm::vec2(x0, ry), glm::vec2(x1, ry + rulerH), ui::colour(ui::Colour::Panel, 0.9f), 3.0f);
    int step = 1;
    for (int s : { 1, 2, 5, 10, 20, 50, 100, 200, 500 }) {
        step = s;
        if ((x1 - x0) * float(s) / float(last) >= fs * 2.6f) break;
    }
    for (int f = 0; f <= last; ++f) {
        const float x = xOf(float(f));
        const bool major = f % step == 0;
        const float tick = major ? rulerH * 0.45f : rulerH * 0.18f;
        if (!major && (x1 - x0) / float(last) < 3.0f) continue;
        ui::line(dl, glm::vec2(x, ry + rulerH - tick), glm::vec2(x, ry + rulerH), ui::colour(ui::Colour::Muted, major ? 0.9f : 0.45f), 1.0f);
        if (major) {
            char t[12];
            std::snprintf(t, sizeof t, "%d", f);
            dl.addText(glm::vec2(x + 2.0f, ry + 1.0f), ui::colour(ui::Colour::Muted), t);
        }
    }
    dl.addText(glm::vec2(origin.x + fs * 0.4f, ry + (rulerH - fs) * 0.5f), ui::colour(ui::Colour::Muted), "Frame");
    // The trim: the frames left out are shaded, its ends are handles.
    const float yBottom = origin.y + height;
    if (trimA > 0.0f) dl.addRectFilled(glm::vec2(x0, ry), glm::vec2(xOf(trimA), yBottom), ui::colour(ui::Colour::Night, 0.55f));
    if (trimB < float(last)) dl.addRectFilled(glm::vec2(xOf(trimB), ry), glm::vec2(x1, yBottom), ui::colour(ui::Colour::Night, 0.55f));
    auto handle = [&](float f, bool start) { // at the ruler's foot, pointing in, clear of the numbers
        const float x = xOf(f), foot = ry + rulerH;
        const glm::vec2 a(x, foot), b(x + (start ? fs * 0.6f : -fs * 0.6f), foot), d(x, foot - fs * 0.7f);
        ui::line(dl, glm::vec2(x, ry + rulerH * 0.5f), glm::vec2(x, yBottom), ui::colour(ui::Colour::Teal, 0.8f), 1.5f);
        dl.addTriangleFilled(a, b, d, ui::colour(ui::Colour::Teal));
    };
    handle(trimA, true);
    handle(trimB, false);
    // The checker's ticks on the ruler: red past a limit, orange a jump.
    for (const ClipFinding& f : c.findings) {
        const float x = xOf(float(f.frame));
        const ui::Colour col = f.kind == ClipFinding::Kind::Limit ? ui::Colour::Bad : ui::Colour::Orange;
        dl.addRectFilled(glm::vec2(x - 1.5f, ry + rulerH - 5.0f), glm::vec2(x + 1.5f, ry + rulerH), ui::colour(col));
    }
    // The notes.
    const float my = ry + rulerH;
    dl.addText(glm::vec2(origin.x + fs * 0.4f, my + (markH - fs) * 0.5f), ui::colour(ui::Colour::Periwinkle), "Notes");
    int hoverMark = -1;
    if (edit)
        for (size_t i = 0; i < edit->marks.size(); ++i) {
            const ClipMark& m = edit->marks[i];
            const float x = xOf(m.frame);
            const ui::Colour col = m.problem ? ui::Colour::Bad : ui::Colour::Periwinkle;
            const bool sel = c.pick == ClipViewState::Pick::Mark && c.mark == int(i);
            ui::line(dl, glm::vec2(x, my + 2.0f), glm::vec2(x, my + markH - 2.0f), ui::colour(col), sel ? 2.5f : 1.5f);
            dl.addTriangleFilled(glm::vec2(x, my + 2.0f), glm::vec2(x + fs * 0.9f, my + 2.0f + fs * 0.4f), glm::vec2(x, my + 2.0f + fs * 0.8f), ui::colour(col));
            // Its text beside it, as far as the next note.
            float room = x1 - x;
            for (const ClipMark& o : edit->marks)
                if (o.frame > m.frame) room = std::min(room, xOf(o.frame) - x);
            if (room > fs * 3.0f && !m.text.empty()) {
                dl.pushClipRect(glm::vec2(x + fs * 1.0f, my), glm::vec2(x + room - fs * 0.3f, my + markH), true);
                dl.addText(glm::vec2(x + fs * 1.05f, my + (markH - fs) * 0.5f), ui::colour(col, 0.9f), m.text.c_str());
                dl.popClipRect();
            }
            if (hovered && std::abs(mouse.x - x) < fs * 0.6f && mouse.y >= my && mouse.y < my + markH) hoverMark = int(i);
        }
    // The fixes, a lane per bone.
    int hoverFix = -1;
    const float ly = my + markH;
    const ModelData& rig = *c.src.rig;
    for (size_t l = 0; l < lanes.size(); ++l) {
        const float y = ly + laneH * float(l);
        const int side = sideOf(lanes[l]);
        dl.addText(glm::vec2(origin.x + fs * 0.4f, y + (laneH - fs) * 0.5f), ui::colour(sideColour(side)), editor::clipShortName(lanes[l]).c_str());
        for (size_t i = 0; i < edit->fixes.size(); ++i) {
            const BoneFix& f = edit->fixes[i];
            if (f.bone != lanes[l]) continue;
            const float a = xOf(std::min(f.from, f.to)), b = xOf(std::max(f.from, f.to));
            const float ea = xOf(std::max(0.0f, std::min(f.from, f.to) - f.easeIn)), eb = xOf(std::min(float(last), std::max(f.from, f.to) + f.easeOut));
            const ui::Colour col = f.enabled ? ui::Colour::Warn : ui::Colour::Slate;
            const bool sel = c.pick == ClipViewState::Pick::Fix && c.fix == int(i);
            const float top = y + 3.0f, bot = y + laneH - 3.0f;
            // The ease as a slope either side of the full bar.
            dl.addQuadFilled(glm::vec2(ea, bot), glm::vec2(a, top), glm::vec2(a, bot), glm::vec2(ea, bot), ui::colour(col, 0.35f));
            dl.addQuadFilled(glm::vec2(b, top), glm::vec2(eb, bot), glm::vec2(b, bot), glm::vec2(b, bot), ui::colour(col, 0.35f));
            dl.addRectFilled(glm::vec2(a, top), glm::vec2(std::max(b, a + 2.0f), bot), ui::colour(col, sel ? 0.95f : 0.7f), 2.0f);
            if (sel) dl.addRect(glm::vec2(a, top), glm::vec2(std::max(b, a + 2.0f), bot), ui::colour(ui::Colour::Orange), 2.0f, 2.0f);
            if (hovered && mouse.x >= ea - 3.0f && mouse.x <= eb + 3.0f && mouse.y >= top && mouse.y <= bot) hoverFix = int(i);
        }
    }
    // The warp lanes, under the fixes: bars by clip seconds; their ends drag (task 46b).
    struct WarpHover {
        bool window = true;
        WarpSpan span;
        bool end = false;
        bool any = false;
    } hoverWarp;
    for (size_t w = 0; w < warpLanes.size(); ++w) {
        const float y = ly + laneH * float(lanes.size() + w);
        const int limb = warpLanes[w];
        const bool hand = limb == 0 || limb == 1;
        const ui::Colour col = limb < 0 ? ui::Colour::Info : hand ? ui::Colour::Good : ui::Colour::Lime;
        const char* label = limb < 0 ? "warp" : limb == 0 ? "hand_l holds" : limb == 1 ? "hand_r holds" : limb == 2 ? "foot_l holds" : "foot_r holds";
        dl.addText(glm::vec2(origin.x + fs * 0.4f, y + (laneH - fs) * 0.5f), ui::colour(col), label);
        const float top = y + 3.0f, bot = y + laneH - 3.0f;
        const float rateHere = warp->sampleRate > 0.0f ? warp->sampleRate : 30.0f;
        auto bar = [&](const std::string& name, int index, float start, float end, const char* text) {
            const float a = xOf(start * rateHere), b = std::max(xOf(end * rateHere), a + 2.0f);
            const bool moved = c.drag == 4 && c.warpDrag.name == name && c.warpDrag.index == index && c.warpDragWindow == (limb < 0);
            dl.addRectFilled(glm::vec2(a, top), glm::vec2(b, bot), ui::colour(col, moved ? 0.95f : 0.6f), 2.0f);
            ui::line(dl, glm::vec2(b, top - 1.0f), glm::vec2(b, bot + 1.0f), ui::colour(ui::Colour::Mist), 2.0f); // the end that counts: the target is reached here
            if (text && b - a > gui::calcTextSize(text).x + fs * 0.6f) dl.addText(glm::vec2(a + fs * 0.3f, top + (bot - top - fs) * 0.5f), ui::colour(ui::Colour::Night), text);
            if (hovered && mouse.y >= top && mouse.y <= bot && mouse.x >= a - fs * 0.5f && mouse.x <= b + fs * 0.5f) {
                hoverWarp.any = true;
                hoverWarp.window = limb < 0;
                hoverWarp.span = { name, index, start * rateHere, end * rateHere };
                hoverWarp.end = std::abs(mouse.x - b) <= std::abs(mouse.x - a);
            }
        };
        if (limb < 0) {
            for (const WarpWindow& win : warp->windows) bar(win.target, 0, win.start, win.end, win.target.c_str());
        } else {
            int index = 0;
            for (const WarpContact& k : warp->contacts)
                if (k.limb == limb) bar(kLimbs[limb], index++, k.start, k.end, nullptr);
        }
    }
    if (laneCount == 0)
        dl.addText(glm::vec2(x0 + fs * 0.4f, ly + (laneH - fs) * 0.5f), ui::colour(ui::Colour::Muted, 0.8f),
                    "Fixes show here (pick a bone, then Fix it here)");
    // Under the lanes: the picked bone's swing and twist through the clip with
    // its limits, or how much the whole body turns each frame (a pop is a spike).
    const float py0 = ly + laneH * float(std::max<size_t>(laneCount, 1)) + line * 0.35f, py1 = yBottom - line * 0.35f;
    int hoverPlot = -1;
    if (py1 - py0 > line * 1.6f) {
        const bool boneCurve = c.bone >= 0 && size_t(c.bone) < rig.bones.size();
        const std::string key = c.clipName + "|" + std::to_string(c.bone) + "|" + std::to_string(c.version) + (c.original ? "|o" : "");
        if (c.curve.key != key) {
            c.curve.key = key;
            c.curve.a.assign(size_t(last) + 1, 0.0f);
            c.curve.b.assign(size_t(last) + 1, 0.0f);
            Pose p, prev;
            const Pose& rest = set.restPose();
            const glm::vec3 axis = boneCurve ? boneAxis(rig, c.bone) : glm::vec3(0.0f, 1.0f, 0.0f);
            for (int f = 0; f <= last; ++f) {
                samplePlayed(set, c.clip, float(f), c.original, AnimationSet::Layers::NoLimits, p);
                if (boneCurve && size_t(c.bone) < p.size() && size_t(c.bone) < rest.size()) {
                    const JointAngles ja = jointAngles(rest[size_t(c.bone)].r, p[size_t(c.bone)].r, axis);
                    c.curve.a[size_t(f)] = ja.swing;
                    c.curve.b[size_t(f)] = ja.twist;
                } else if (!boneCurve && f > 0) {
                    float sum = 0.0f;
                    for (size_t b = 0; b < p.size() && b < prev.size(); ++b) sum += turnBetween(prev[b].r, p[b].r);
                    c.curve.a[size_t(f)] = sum;
                }
                prev = p;
            }
        }
        const JointLimit lim = boneCurve ? c.edits.limit(rig.bones[size_t(c.bone)].name) : JointLimit{};
        // Scaled to the motion, so a small move still reads; a limit far above it is named, not drawn.
        float top = 5.0f;
        for (size_t f = 0; f < c.curve.a.size(); ++f) top = std::max({ top, c.curve.a[f], boneCurve ? c.curve.b[f] : 0.0f });
        top *= 1.25f;
        const bool swingIn = boneCurve && lim.swing < 180.0f && lim.swing <= top, twistIn = boneCurve && lim.twist < 180.0f && lim.twist <= top;
        auto yOf = [&](float v) { return py1 - (py1 - py0) * std::clamp(v / top, 0.0f, 1.0f); };
        dl.addRectFilled(glm::vec2(x0, py0), glm::vec2(x1, py1), ui::colour(ui::Colour::Panel, 0.45f), 3.0f);
        // Frames past a limit, shaded red.
        if (boneCurve)
            for (int f = 0; f <= last; ++f)
                if (c.curve.a[size_t(f)] > lim.swing || c.curve.b[size_t(f)] > lim.twist) {
                    const float xa = xOf(std::max(0.0f, float(f) - 0.5f)), xb = xOf(std::min(float(last), float(f) + 0.5f));
                    dl.addRectFilled(glm::vec2(xa, py0), glm::vec2(xb, py1), ui::colour(ui::Colour::Bad, 0.22f));
                }
        auto dashed = [&](float v, ui::Colour col) {
            const float y = yOf(v);
            for (const float x : khy::stepsBelow<float>(x0, x1, 9.0f)) ui::line(dl, glm::vec2(x, y), glm::vec2(std::min(x + 5.0f, x1), y), ui::colour(col, 0.75f), 1.0f);
        };
        auto curveLine = [&](const std::vector<float>& v, ui::Colour col) {
            for (int f = 1; f <= last; ++f)
                ui::line(dl, glm::vec2(xOf(float(f - 1)), yOf(v[size_t(f - 1)])), glm::vec2(xOf(float(f)), yOf(v[size_t(f)])), ui::colour(col), 2.0f);
        };
        if (boneCurve) {
            if (swingIn) dashed(lim.swing, ui::Colour::Lime);
            if (twistIn) dashed(lim.twist, ui::Colour::Periwinkle);
            curveLine(c.curve.b, ui::Colour::Periwinkle);
            curveLine(c.curve.a, ui::Colour::Lime);
        } else {
            curveLine(c.curve.a, ui::Colour::Orange);
        }
        // Its name and what the lines are, on the left.
        const float lx = origin.x + fs * 0.4f;
        if (boneCurve) {
            dl.addText(glm::vec2(lx, py0), ui::colour(sideColour(sideOf(rig.bones[size_t(c.bone)].name))), rig.bones[size_t(c.bone)].name.c_str());
            dl.addText(glm::vec2(lx, py0 + fs * 1.25f), ui::colour(ui::Colour::Lime), "swing");
            dl.addText(glm::vec2(lx, py0 + fs * 2.4f), ui::colour(ui::Colour::Periwinkle), "twist");
        } else {
            dl.addText(glm::vec2(lx, py0), ui::colour(ui::Colour::Orange), "Movement");
            dl.addText(glm::vec2(lx, py0 + fs * 1.25f), ui::colour(ui::Colour::Muted), "all bones");
        }
        char t[96];
        const bool swingAbove = boneCurve && lim.swing < 180.0f && !swingIn, twistAbove = boneCurve && lim.twist < 180.0f && !twistIn;
        if (swingAbove && twistAbove)
            std::snprintf(t, sizeof t, "top %.0f deg; limits %.0f / %.0f above", double(top), double(lim.swing), double(lim.twist));
        else if (swingAbove || twistAbove)
            std::snprintf(t, sizeof t, "top %.0f deg; %s limit %.0f above", double(top), swingAbove ? "swing" : "twist", double(swingAbove ? lim.swing : lim.twist));
        else
            std::snprintf(t, sizeof t, "top %.0f deg", double(top));
        dl.addText(glm::vec2(x1 - gui::calcTextSize(t).x - 4.0f, py0 + 2.0f), ui::colour(ui::Colour::Muted, 0.8f), t);
        if (hovered && mouse.y >= py0 && mouse.y <= py1) hoverPlot = int(std::floor(frameAt(mouse.x) + 0.5f));
    }
    // The playhead.
    {
        const float x = xOf(c.frame);
        ui::line(dl, glm::vec2(x, ry), glm::vec2(x, yBottom), ui::colour(ui::Colour::Orange), 2.0f);
        dl.addTriangleFilled(glm::vec2(x - fs * 0.4f, ry), glm::vec2(x + fs * 0.4f, ry), glm::vec2(x, ry + fs * 0.5f), ui::colour(ui::Colour::Orange));
    }
    // Clicks and drags: a trim handle, a note, a fix, else the playhead.
    if (hovered && gui::isMouseClicked(khy::MouseButton::Left)) {
        const float grab = fs * 0.5f;
        if (std::abs(mouse.x - xOf(trimA)) < grab && mouse.y < ry + rulerH) {
            c.drag = 2;
            c.before = c.edits;
        } else if (std::abs(mouse.x - xOf(trimB)) < grab && mouse.y < ry + rulerH) {
            c.drag = 3;
            c.before = c.edits;
        } else if (hoverMark >= 0) {
            c.mark = hoverMark;
            c.pick = ClipViewState::Pick::Mark;
            inspectClip();
            jump(edit->marks[size_t(hoverMark)].frame);
        } else if (hoverFix >= 0) {
            c.fix = hoverFix;
            c.pick = ClipViewState::Pick::Fix;
            c.bone = rig.findBone(edit->fixes[size_t(hoverFix)].bone);
            inspectClip();
        } else if (hoverWarp.any) {
            c.drag = 4;
            c.before = c.edits;
            c.warpDrag = hoverWarp.span;
            c.warpDragEnd = hoverWarp.end;
            c.warpDragWindow = hoverWarp.window;
        } else {
            c.drag = 1;
        }
    }
    if (c.drag != 0) {
        if (gui::isMouseDown(khy::MouseButton::Left)) {
            const float f = std::floor(frameAt(mouse.x) + 0.5f);
            if (c.drag == 1) {
                c.playing = false;
                c.frame = frameAt(mouse.x);
            } else if (c.drag == 4) {
                // The span's end (or start) follows the mouse; the frame shown follows it too, to see the pose there.
                WarpSpan& d = c.warpDrag;
                if (c.warpDragEnd) d.to = std::clamp(f, d.from, float(last));
                else d.from = std::clamp(f, 0.0f, d.to);
                std::vector<WarpSpan>& list = c.warpDragWindow ? c.edits.clips[c.clipName].warpWindows : c.edits.clips[c.clipName].warpContacts;
                auto it = std::find_if(list.begin(), list.end(), [&](const WarpSpan& x) { return x.name == d.name && x.index == d.index; });
                if (it == list.end()) list.push_back(d);
                else *it = d;
                c.playing = false;
                c.frame = c.warpDragEnd ? d.to : d.from;
                setClipEdits(c.edits);
            } else {
                ClipEdit& e = c.edits.clips[c.clipName];
                if (c.drag == 2) {
                    e.trimStart = std::clamp(f, 0.0f, trimB - 1.0f);
                    if (e.trimEnd < 0.0f) e.trimEnd = float(last);
                } else {
                    e.trimEnd = std::clamp(f, trimA + 1.0f, float(last));
                }
                setClipEdits(c.edits);
            }
        } else {
            if (c.drag == 1) c.playing = false; // a scrub leaves it held where it was let go
            if (c.drag == 4 && !(c.before == c.edits))
                clipEditStep(c.warpDragWindow ? "Warp window " + c.warpDrag.name : "Contact " + c.warpDrag.name, c.before);
            if (c.drag == 2 || c.drag == 3) {
                ClipEdit& e = c.edits.clips[c.clipName];
                if (e.trimStart <= 0.0f && e.trimEnd >= float(last)) {
                    e.trimStart = 0.0f;
                    e.trimEnd = -1.0f;
                }
                if (e.empty()) c.edits.clips.erase(c.clipName);
                clipEditStep("Trim", c.before);
            }
            c.drag = 0;
        }
    }
    if (hovered && c.drag == 0) {
        if (hoverMark >= 0) {
            const ClipMark& m = edit->marks[size_t(hoverMark)];
            gui::setTooltip("Frame %d: %s%s", int(m.frame), m.text.empty() ? "(no text)" : m.text.c_str(), m.problem ? "  (looks wrong here)" : "");
        } else if (hoverFix >= 0) {
            const BoneFix& f = edit->fixes[size_t(hoverFix)];
            gui::setTooltip("%s: frames %d to %d, eased %d in and %d out%s%s%s", f.bone.c_str(), int(f.from), int(f.to), int(f.easeIn), int(f.easeOut),
                              f.enabled ? "" : " (off)", f.note.empty() ? "" : "\n", f.note.c_str());
        } else if (hoverWarp.any) {
            const WarpSpan& w = hoverWarp.span;
            if (hoverWarp.window)
                gui::setTooltip("Warp window %s: frames %d to %d\nAt frame %d the body reaches its target (%s). Drag an end to move it;\n"
                                  "the game's vault or mantle plays it from the next one.",
                                  w.name.c_str(), int(std::lround(w.from)), int(std::lround(w.to)), int(std::lround(w.to)),
                                  w.name == "frontLedge" ? "the hands on the near edge" : w.name == "backLedge" ? "over the far edge" : w.name == "backFloor" ? "the feet on the floor" : "a named target");
            else
                gui::setTooltip("%s holds on (contact %d): frames %d to %d\nThe body keeps that hand or foot where it took hold. Drag an end to move it.",
                                  w.name.c_str(), w.index + 1, int(std::lround(w.from)), int(std::lround(w.to)));
        } else if (hoverPlot >= 0 && size_t(hoverPlot) < c.curve.a.size()) {
            if (c.bone >= 0 && size_t(c.bone) < rig.bones.size())
                gui::setTooltip("Frame %d: %s %.0f deg off its rest direction, %.0f twisted\nThe dashed lines are its limits; red frames go past them.", hoverPlot,
                                  rig.bones[size_t(c.bone)].name.c_str(), double(c.curve.a[size_t(hoverPlot)]), double(c.curve.b[size_t(hoverPlot)]));
            else
                gui::setTooltip("Frame %d: every bone together turns %.0f deg from the frame before\nA spike that stands alone is a pop. Pick a bone to "
                                  "see its own swing and twist.",
                                  hoverPlot, double(c.curve.a[size_t(hoverPlot)]));
        } else if (mouse.y < ry + rulerH) {
            const int f = int(std::floor(frameAt(mouse.x) + 0.5f));
            std::string found;
            for (const ClipFinding& x : c.findings)
                if (std::abs(x.frame - f) <= 0 && x.bone >= 0 && size_t(x.bone) < rig.bones.size())
                    found += "\n" + rig.bones[size_t(x.bone)].name + (x.kind == ClipFinding::Kind::Jump ? " jumps" : " past its limit");
            gui::setTooltip("Frame %d%s%s", f, found.empty() ? "  (click or drag to go there; drag the teal ends to trim)" : "", found.c_str());
        }
    }
}

void EditorModule::clipSide() {
    ClipViewState& c = clipView();
    const float fs = gui::fontSize();
    if (!gui::beginTabBar("##clipside")) return;
    const ModelData& rig = *c.src.rig;
    const bool narrow = gui::contentRegionAvail().x < fs * 22.0f; // four tabs with words need about this much
    auto tab = [&](int i, ui::Icon icon, const char* name, const char* tip) {
        const std::string label = std::string(ui::utf8(icon).s) + (narrow ? std::string("##") : std::string("  ")) + name;
        const bool want = c.wantTab == i;
        const bool open = gui::beginTabItem(label.c_str(), nullptr, want ? gui::TabItemFlags::SetSelected : 0);
        ui::itemTip("%s: %s", name, tip);
        if (want) c.wantTab = -1;
        if (open) c.sideTab = i;
        return open;
    };
    if (tab(0, tb::Hierarchy2, "Bones", "The skeleton as a tree: pick a bone to see its angles and limit, and to fix it.")) {
        gui::setNextItemWidth(-FLT_MIN);
        gui::inputTextWithHint("##bonefilter", "Filter bones", c.boneFilter, sizeof c.boneFilter);
        ui::tip("Only the bones whose name has this in it (spine, hand, l_...); empty shows the whole tree.");
        gui::beginChild("##bones");
        const std::string want = lower(c.boneFilter);
        const ClipEdit* edit = c.clip >= 0 ? c.edits.clip(c.clipName) : nullptr;
        std::vector<int> depth(rig.bones.size(), 0);
        for (size_t b = 0; b < rig.bones.size(); ++b) {
            const int p = rig.bones[b].parent;
            depth[b] = p >= 0 && size_t(p) < b ? depth[size_t(p)] + 1 : 0;
        }
        // The tree's guide lines (ui::treeGuide), from each bone's dot to its children's; a filtered list is flat.
        std::vector<int> shown(rig.bones.size(), 0);
        for (size_t b = 0; b < rig.bones.size(); ++b) shown[b] = std::min(depth[b], 14);
        const std::vector<gui::edges::TreeRow> guides = want.empty() ? gui::edges::treeRows(shown) : std::vector<gui::edges::TreeRow>{};
        for (size_t b = 0; b < rig.bones.size(); ++b) {
            const std::string& name = rig.bones[b].name;
            if (!want.empty() && lower(name).find(want) == std::string::npos) continue;
            gui::pushId(int(b));
            const glm::vec2 at = gui::cursorScreenPos();
            const float indent = want.empty() ? float(std::min(depth[b], 14)) * fs * 0.65f : 0.0f;
            // The row's click area stops short of its lock and eye: overlapping them, it took a click made the moment the mouse
            // arrived (G774 on f6489df32: the first eye click after Pause did nothing; an overlapped item wins the hover only
            // from the frame after), so the eye and lock are never under it.
            const float togglesW = fs * 1.2f * 2.0f + fs * 0.2f;
            if (gui::selectable("##bone", c.bone == int(b), 0, glm::vec2(std::max(fs, gui::contentRegionAvail().x - togglesW), gui::textLineHeightWithSpacing()))) {
                pickBone(int(b));
                clipFrameBone(int(b)); // G169: the camera flies to a bone picked in the list (as the Studio's Bones list does)
            }
            if (c.scrollToBone && c.bone == int(b)) {
                gui::setScrollHereY(0.5f); // G169: a bone clicked in the scene shows its row
                c.scrollToBone = false;
            }
            ui::hasTip(); // its angles and limit (below)
            const bool fixed = edit && std::any_of(edit->fixes.begin(), edit->fixes.end(), [&](const BoneFix& f) { return f.bone == name; });
            const bool over = b < c.over.size() && c.over[b] > 0.0f;
            const JointLimit lim = c.edits.limit(name);
            if (gui::isItemHovered(gui::HoveredFlags::ForTooltip)) {
                if (b < c.angles.size())
                    gui::setTooltip("%s\nNow %.0f deg off its rest direction, %.0f twisted; its limit %.0f and %.0f%s", name.c_str(), double(c.angles[b].swing),
                                      double(c.angles[b].twist), double(lim.swing), double(lim.twist), over ? "\nPast its limit on this frame." : "");
                else
                    gui::setTooltip("%s\nPick a clip to see its angles; click to pick the bone.", name.c_str());
            }
            gui::DrawList dl = gui::windowDrawList();
            const float y = at.y + 1.0f;
            const ui::Colour col = over ? ui::Colour::Bad : sideColour(sideOf(name));
            if (b < guides.size())
                ui::treeGuide(dl, guides[b], at.x + fs * 0.45f, fs * 0.65f, at.y, at.y + gui::textLineHeightWithSpacing(), y + fs * 0.55f,
                              at.x + indent + fs * (0.45f - 0.26f) - std::max(2.0f, std::round(fs * 0.15f)));
            const bool boneHidden = c.hiddenBones.count(name) > 0, boneLocked = c.lockedBones.count(name) > 0;
            dl.addCircleFilled(glm::vec2(at.x + indent + fs * 0.45f, y + fs * 0.55f), fs * 0.26f, ui::colour(col, boneHidden ? 0.35f : 1.0f));
            dl.addText(glm::vec2(at.x + indent + fs * 1.0f, y), ui::colour(boneHidden ? ui::Colour::Muted : ui::Colour::Mist), name.c_str());
            // The eye and the lock at the row's right end, as on the Scene tree's rows (G774).
            const float rowEnd = at.x + gui::contentRegionAvail().x - fs * 0.2f, toggleW = fs * 1.2f;
            const float eyeX = rowEnd - toggleW, lockX = eyeX - toggleW;
            float right = lockX - fs * 0.2f;
            if (fixed) {
                const ui::Utf8 g = ui::utf8(tb::Tool);
                right -= fs * 1.1f;
                dl.addText(glm::vec2(right, y), ui::colour(ui::Colour::Warn), g.s);
            }
            if (lim.enforce) { // its joint limit holds it (the angle: the lock on the row is the pick lock)
                const ui::Utf8 g = ui::utf8(tb::Angle);
                right -= fs * 1.1f;
                dl.addText(glm::vec2(right, y), ui::colour(ui::Colour::Teal), g.s);
            }
            auto rowToggle = [&](const char* id, float x, ui::Icon icon, bool lit, const char* tip) {
                gui::setCursorScreenPos(glm::vec2(x, at.y));
                const bool hit = gui::invisibleButton(id, glm::vec2(toggleW, gui::textLineHeightWithSpacing()));
                const bool hover = gui::isItemHovered();
                if (hover) gui::setTooltip("%s", tip);
                ui::hasTip();
                const ui::Utf8 g = ui::utf8(icon);
                dl.addText(glm::vec2(x + fs * 0.1f, y), ui::colour(hover ? ui::Colour::Neon : lit ? ui::Colour::Mist : ui::Colour::Muted), g.s);
                return hit;
            };
            if (rowToggle("##lock", lockX, boneLocked ? tb::Lock : tb::LockOpen, boneLocked,
                          boneLocked ? "Locked: a click on its joint in the view passes over it. Click to unlock it."
                                     : "Lock it, so a click in the view can't pick it (the bones round it are easier to hit). This session."))
                boneLocked ? (void)c.lockedBones.erase(name) : (void)c.lockedBones.insert(name);
            if (rowToggle("##eye", eyeX, boneHidden ? tb::EyeOff : tb::Eye, !boneHidden,
                          boneHidden ? "Hidden: its line and joint are not drawn in the view and can't be picked there. Click to show it."
                                     : "Hide its line and joint in the view (the character still moves it). This session."))
                boneHidden ? (void)c.hiddenBones.erase(name) : (void)c.hiddenBones.insert(name);
            gui::popId();
        }
        gui::endChild();
        gui::endTabItem();
    }
    if (c.clip >= 0 && tab(1, tb::Bookmark, "Notes", "Notes on frames of this clip: where it starts to look wrong, what to change.")) {
        const int frame = int(std::floor(c.frame + 0.5f));
        gui::textColored(colourVec(ui::Colour::Muted), "On frame %d:", frame);
        gui::setNextItemWidth(-FLT_MIN);
        const bool enter = gui::inputTextWithHint("##marktext", "What you see (left elbow cracks)", c.markText, sizeof c.markText,
                                                    gui::InputTextFlags::EnterReturnsTrue);
        gui::checkbox("Looks wrong here", &c.markProblem);
        ui::itemTip("A red note: something to fix. Off: a plain note (a footstep, a cue).");
        gui::sameLine();
        if (ui::button(tb::Plus, "Note it", "Adds the note on this frame (Enter in the text does the same).") || enter) {
            const AnimEdits before = c.edits;
            ClipEdit& e = c.edits.clips[c.clipName];
            e.marks.push_back(ClipMark{ float(frame), c.markText, c.markProblem });
            std::stable_sort(e.marks.begin(), e.marks.end(), [](const ClipMark& a, const ClipMark& b) { return a.frame < b.frame; });
            c.markText[0] = 0;
            clipEditStep("Note on frame " + std::to_string(frame), before);
        }
        gui::separator();
        gui::beginChild("##marks");
        const ClipEdit* edit = c.edits.clip(c.clipName);
        if (!edit || edit->marks.empty()) gui::textDisabled("No notes on this clip yet.");
        if (edit)
            for (size_t i = 0; i < edit->marks.size(); ++i) {
                const ClipMark& m = edit->marks[i];
                gui::pushId(int(i));
                char label[200];
                std::snprintf(label, sizeof label, "%3d  %s", int(m.frame), m.text.empty() ? "(no text)" : m.text.c_str());
                ui::pushIconTint(ui::colour(m.problem ? ui::Colour::Bad : ui::Colour::Periwinkle));
                if (ui::selectable(tb::Bookmark, label, c.pick == ClipViewState::Pick::Mark && c.mark == int(i), "Go to that frame; the inspector edits the note.")) {
                    c.mark = int(i);
                    c.pick = ClipViewState::Pick::Mark;
                    c.playing = false;
                    c.frame = m.frame;
                    inspectClip();
                }
                ui::popIconTint();
                gui::popId();
            }
        gui::endChild();
        gui::endTabItem();
    }
    if (c.clip >= 0 && tab(2, tb::Tool, "Fixes", "The bone fixes on this clip: one bone turned or moved over some frames, on top of the clip.")) {
        const ClipEdit* edit = c.edits.clip(c.clipName);
        gui::beginDisabled(c.bone < 0);
        char label[160];
        std::snprintf(label, sizeof label, "Fix %s here", c.bone >= 0 ? rig.bones[size_t(c.bone)].name.c_str() : "a bone");
        if (ui::button(tb::Plus, label, "A new fix on the picked bone, around this frame (5 frames, eased 3 in and 3 out). Turn it in the inspector.")) {
            addClipFix();
            edit = c.edits.clip(c.clipName); // the list below shows it at once (R39)
        }
        gui::endDisabled();
        if (c.bone < 0) gui::textDisabled("Pick a bone first (Bones, or click a joint in the scene).");
        gui::separator();
        gui::beginChild("##fixes");
        if (!edit || edit->fixes.empty()) gui::textDisabled("No fixes on this clip.");
        if (edit)
            for (size_t i = 0; i < edit->fixes.size(); ++i) {
                const BoneFix& f = edit->fixes[i];
                gui::pushId(int(i));
                std::snprintf(label, sizeof label, "%s  %d-%d%s", f.bone.c_str(), int(f.from), int(f.to), f.enabled ? "" : "  (off)");
                ui::pushIconTint(ui::colour(f.enabled ? ui::Colour::Warn : ui::Colour::Slate));
                if (ui::selectable(tb::Tool, label, c.pick == ClipViewState::Pick::Fix && c.fix == int(i), "Pick it: the inspector edits it.")) {
                    c.fix = int(i);
                    c.pick = ClipViewState::Pick::Fix;
                    c.bone = rig.findBone(f.bone);
                    c.playing = false;
                    c.frame = std::clamp(c.frame, std::min(f.from, f.to), std::max(f.from, f.to));
                    inspectClip();
                }
                ui::popIconTint();
                gui::popId();
            }
        gui::endChild();
        gui::endTabItem();
    }
    if (c.clip >= 0 && tab(3, tb::Flask, "Check", "The checker: frames where a bone goes past its limit, and frames where a bone jumps.")) {
        const int limits = int(std::count_if(c.findings.begin(), c.findings.end(), [](const ClipFinding& f) { return f.kind == ClipFinding::Kind::Limit; }));
        const int jumps = int(c.findings.size()) - limits;
        if (c.findings.empty())
            gui::textColored(colourVec(ui::Colour::Good), "%s  Nothing found in this clip.", ui::utf8(tb::CircleCheck).s);
        else
            gui::textColored(colourVec(ui::Colour::Warn), "%d past a limit, %d jump%s", limits, jumps, jumps == 1 ? "" : "s");
        ui::explain("The checker", "Runs again whenever the clip or the edits change. Past a limit: the bone turned further from its rest pose than "
                                   "its joint limit (Bones: pick it to change the limit). A jump: a bone turned much more in one frame than in the frames "
                                   "around it (a pop). For a cycle (a clip named *_Loop) the step from the last frame back to the first counts too.");
        gui::sameLine();
        if (ui::button(tb::PlayerTrackNext, "Every clip", "Checks every clip of this character, and lists how many each has (click one to show it).")) {
            c.allFindings.clear();
            AnimationSet& set = *c.src.clips;
            for (size_t i = 0; i < set.clipCount(); ++i) {
                CheckOptions o;
                o.loop = lower(set.clipName(int(i))).find("loop") != std::string::npos;
                const std::vector<ClipFinding> f = checkClip(set, rig, int(i), c.edits, o);
                const int l = int(std::count_if(f.begin(), f.end(), [](const ClipFinding& x) { return x.kind == ClipFinding::Kind::Limit; }));
                if (!f.empty()) c.allFindings.push_back(ClipViewState::ClipCount{ int(i), l, int(f.size()) - l });
            }
            if (c.allFindings.empty()) c.allFindings.push_back(ClipViewState::ClipCount{ -1, 0, 0 });
        }
        gui::separator();
        gui::beginChild("##findings");
        if (!c.allFindings.empty()) {
            if (c.allFindings.front().clip < 0)
                gui::textColored(colourVec(ui::Colour::Good), "Every clip is clean.");
            else
                for (const ClipViewState::ClipCount& x : c.allFindings) {
                    char label[200];
                    std::snprintf(label, sizeof label, "%s  (%d limit, %d jump)", editor::clipShortName(c.src.clips->clipName(x.clip)).c_str(), x.limits, x.jumps);
                    if (ui::selectable(tb::Flask, label, x.clip == c.clip, "Show this clip.")) pickClip(x.clip);
                }
            gui::separator();
        }
        for (size_t i = 0; i < c.findings.size(); ++i) {
            const ClipFinding& f = c.findings[i];
            if (f.bone < 0 || size_t(f.bone) >= rig.bones.size()) continue;
            char label[200];
            if (f.kind == ClipFinding::Kind::Limit)
                std::snprintf(label, sizeof label, "%3d  %s %.0f deg past its %s limit%s", f.frame, rig.bones[size_t(f.bone)].name.c_str(), double(f.amount),
                              f.twist ? "twist" : "swing", f.held ? " (held in game)" : "");
            else
                std::snprintf(label, sizeof label, "%3d  %s jumps %.0f deg", f.frame, rig.bones[size_t(f.bone)].name.c_str(), double(f.amount));
            gui::pushId(int(i));
            ui::pushIconTint(ui::colour(f.kind == ClipFinding::Kind::Limit ? ui::Colour::Bad : ui::Colour::Orange));
            const std::string tip = std::string(label + 5) + ". Click: go to that frame and pick the bone.";
            if (ui::selectable(f.kind == ClipFinding::Kind::Limit ? tb::CircleX : tb::ActivityHeartbeat, label, c.finding == int(i), tip.c_str())) {
                c.finding = int(i);
                c.playing = false;
                c.frame = float(f.frame);
                pickBone(f.bone);
            }
            ui::popIconTint();
            gui::popId();
        }
        gui::endChild();
        gui::endTabItem();
    }
    if (c.clip >= 0 && tab(4, tb::GitCompare, "Warp",
                           "Motion warping: the windows that end where the hands land, the body is over and the feet land, and when each hand and foot holds on.")) {
        clipWarpTab();
        gui::endTabItem();
    }
    if (!watch::matchers().empty() &&
        tab(5, tb::Search, "Matching", "Motion matching (anim.match): the frames it can pick, the path asked for and what it picked.")) {
        clipMatchTab();
        gui::endTabItem();
    }
    gui::endTabBar();
}

// The Warp tab (task 46b): the game's baked track for this clip, its windows and contacts as frames to type or drag,
// the moves kept with the clip's edits (editor_animation.json) and played by the game's next vault or mantle.
// The Matching tab (task 46d): a motion matcher seen from above, its last search and its closest frames. Read only.
void EditorModule::clipMatchTab() {
    ClipViewState& c = clipView();
    const float fs = gui::fontSize();
    const auto& list = watch::matchers();
    // The one that poses this character, else the first.
    const watch::MatcherSource* src = &list.front();
    for (const watch::MatcherSource& m : list)
        if (c.has && m.instance == c.src.instance) src = &m;
    const mm::Matcher& m = *src->matcher;
    const mm::Database* db = m.database();
    const AnimationSet* set = m.clips();
    if (!db || !set || !db->ready()) {
        ui::emptyState(tb::Search, (src->name + " has no database yet").c_str(),
                       "anim.match builds it from the clips it is given the first time the script runs.");
        return;
    }
    auto shortName = [&](int clip) {
        const std::string& n = set->clipName(clip);
        const size_t bar = n.rfind('|');
        return bar == std::string::npos ? n : n.substr(bar + 1);
    };
    const mm::Match& last = m.lastMatch();
    // What it is and what it does now: property rows that fill the width (rule 1).
    if (ui::beginProps("##matchProps")) {
        ui::prop("Character", "The instance anim.match plays (the clip viewer's own character when it is one of them).");
        gui::textColored(colourVec(ui::Colour::Orange), "%s", src->name.c_str());
        ui::prop("Database", "Every frame it can pick from, and how often it has searched and jumped since it started.");
        gui::text("%d frames from %d clips; %llu searches, %llu jumps", db->frameCount(), int(db->clips().size()),
                  static_cast<unsigned long long>(m.searches()), static_cast<unsigned long long>(m.jumps()));
        ui::prop("Playing", "The clip and time it plays now.");
        gui::text("%s at %.2f s", m.clip() >= 0 ? shortName(m.clip()).c_str() : "-", double(m.time()));
        ui::prop("Last search", "Cost: how far the picked frame is from the pose now plus the path asked for, in normalised units (0 is a perfect "
                                "fit). It stays when nothing is cheaper by its jump margin.");
        gui::textColored(colourVec(last.frame >= 0 ? ui::Colour::Good : ui::Colour::Muted), "%s, cost %.2f", last.frame >= 0 ? "jumped" : "stayed",
                         double(last.cost));
        ui::endProps();
    }
    ui::beginSplit("##matchSplit", 18.0f, 0.45f);
    // The cost split by what is compared.
    if (ui::section(tb::ChartBar, "Cost by part", true, "The last search's cost split by what it compares: teal the pose, orange the path ahead.")) {
        float most = 1e-3f;
        for (float g : last.groupCost) most = std::max(most, g);
        gui::DrawList dl = gui::windowDrawList();
        const float w = gui::contentRegionAvail().x;
        for (int g = 0; g < int(mm::Group::Count); ++g) {
            const glm::vec2 at = gui::cursorScreenPos();
            const float bar = (w - fs * 7.5f) * last.groupCost[size_t(g)] / most;
            dl.addRectFilled(at + glm::vec2(fs * 7.5f, fs * 0.25f), at + glm::vec2(fs * 7.5f + std::max(1.0f, bar), fs * 0.95f),
                             ui::colour(g >= int(mm::Group::TrajPos) ? ui::Colour::Orange : ui::Colour::Teal, 0.8f), 2.0f);
            gui::textDisabled("%s", mm::groupName(mm::Group(g)));
        }
        ui::endSection();
    }
    // The closest frames of the last search.
    if (!m.lastBest().empty() &&
        ui::section(tb::ListNumbers, "Closest frames", true, "The frames the last search found nearest, best first.", (std::to_string(m.lastBest().size()) + " frames").c_str())) {
        if (gui::beginTable("##matchbest", 3, gui::TableFlags::SizingStretchProp | gui::TableFlags::RowBg)) {
            gui::tableSetupColumn("Clip", gui::TableColumnFlags::WidthStretch, 0.6f);
            gui::tableSetupColumn("Time (s)", gui::TableColumnFlags::WidthStretch, 0.2f);
            gui::tableSetupColumn("Cost", gui::TableColumnFlags::WidthStretch, 0.2f);
            gui::tableHeadersRow();
            for (const mm::Match& b : m.lastBest()) {
                const mm::Entry& e = db->entry(b.frame);
                gui::tableNextRow();
                gui::tableSetColumnIndex(0);
                gui::textUnformatted(shortName(e.clip).c_str());
                gui::tableSetColumnIndex(1);
                gui::text("%.2f", double(e.time));
                gui::tableSetColumnIndex(2);
                gui::text("%.2f", double(b.cost));
            }
            gui::endTable();
        }
        ui::endSection();
    }
    ui::splitNext();
    if (!ui::section(tb::Eye, "From above", true,
                     "From above, the character near the bottom facing up, a square a metre. Orange: the path the game asks for, a third, two "
                     "thirds and one second ahead, with the facing at each. Green: the path of the frame playing now. Blue rings: its feet.")) {
        ui::endSplit();
        return;
    }
    // Seen from above: the character near the bottom facing up (a sprint's second ahead fits), one grid square a metre.
    const float side = std::max(fs * 8.0f, gui::contentRegionAvail().x); // fills its column (rule 1)
    const glm::vec2 lo = gui::cursorScreenPos();
    gui::invisibleButton("##matchview", glm::vec2(side, side));
    gui::DrawList dl = gui::windowDrawList();
    dl.addRectFilled(lo, lo + glm::vec2(side), ui::colour(ui::Colour::Night), 4.0f);
    const glm::vec2 mid = lo + glm::vec2(side * 0.5f, side * 0.88f);
    const float px = side / 7.5f; // 7.5 m across
    for (int i = -4; i <= 4; ++i)
        dl.addLine(glm::vec2(mid.x + float(i) * px, lo.y), glm::vec2(mid.x + float(i) * px, lo.y + side), ui::colour(ui::Colour::Slate, 0.3f), 1.0f);
    for (int i = -7; i <= 1; ++i)
        dl.addLine(glm::vec2(lo.x, mid.y + float(i) * px), glm::vec2(lo.x + side, mid.y + float(i) * px), ui::colour(ui::Colour::Slate, 0.3f), 1.0f);
    // Character space (x right, z forward) -> the view (right is right, forward is up).
    auto S = [&](glm::vec2 p) { return mid + glm::vec2(p.x, -p.y) * px; };
    auto path = [&](const std::array<glm::vec2, 3>& pos, const std::array<glm::vec2, 3>& dir, ui::Colour col) {
        glm::vec2 prev = S(glm::vec2(0));
        for (size_t k = 0; k < pos.size(); ++k) {
            const glm::vec2 at = S(pos[k]);
            dl.addLine(prev, at, ui::colour(col), 2.0f);
            dl.addCircleFilled(at, fs * 0.22f, ui::colour(col));
            dl.addLine(at, at + glm::vec2(dir[k].x, -dir[k].y) * fs * 0.9f, ui::colour(col, 0.8f), 1.5f);
            prev = at;
        }
    };
    const int here = db->frameOf(m.clip(), m.time());
    if (here >= 0) {
        const float* raw = db->rawFeatures(here);
        std::array<glm::vec2, 3> pos, dir;
        const int tp = mm::groupStart(mm::Group::TrajPos), td = mm::groupStart(mm::Group::TrajDir), fp = mm::groupStart(mm::Group::FootPos);
        for (size_t k = 0; k < 3; ++k) {
            pos[k] = glm::vec2(raw[tp + 2 * int(k)], raw[tp + 2 * int(k) + 1]);
            dir[k] = glm::vec2(raw[td + 2 * int(k)], raw[td + 2 * int(k) + 1]);
        }
        path(pos, dir, ui::Colour::Good);
        for (int f = 0; f < 2; ++f) dl.addCircle(S(glm::vec2(raw[fp + 3 * f], raw[fp + 3 * f + 2])), fs * 0.3f, ui::colour(ui::Colour::Cyan), 0, 2.0f);
    }
    path(m.goal().pos, m.goal().dir, ui::Colour::Orange);
    dl.addTriangleFilled(mid + glm::vec2(0, -fs * 0.6f), mid + glm::vec2(-fs * 0.4f, fs * 0.4f), mid + glm::vec2(fs * 0.4f, fs * 0.4f), ui::colour(ui::Colour::Mist));
    dl.addText(lo + glm::vec2(fs * 0.4f, fs * 0.2f), ui::colour(ui::Colour::Orange), "asked for");
    dl.addText(lo + glm::vec2(fs * 0.4f, fs * 1.2f), ui::colour(ui::Colour::Good), "the clip's path");
    dl.addText(lo + glm::vec2(fs * 0.4f, fs * 2.2f), ui::colour(ui::Colour::Cyan), "feet");
    ui::itemTip("%s", "From above, the character near the bottom facing up, a square a metre. Orange: the path the game asks for, a third, two "
                      "thirds and one second ahead, with the facing at each. Green: the path of the frame playing now. Blue rings: its feet.");
    ui::endSection();
    ui::endSplit();
}

void EditorModule::clipWarpTab() {
    ClipViewState& c = clipView();
    const std::shared_ptr<const WarpTrack> baked = watch::warp(c.clipName);
    if (!baked) {
        gui::pushTextWrapPos(0.0f);
        gui::textDisabled("The game warps no path for this clip. A game bakes one for its vault and mantles (khy/MotionWarp.h); "
                            "the starter game does for SafetyVault and its climbs when UAL2 is there.");
        gui::popTextWrapPos();
        if (ui::button(tb::Search, "Find vault windows", "Reads the clip's own path (the pelvis) and looks for a rise and fall like a vault. "
                                                             "Shows what warping would do with it; the game uses a clip only when it bakes one."))
            clipFindWarp();
        gui::sameLine();
        const int clipLast = c.src.clips && c.clip >= 0 ? lastFrame(*c.src.clips, c.clip) : 0;
        if (clipLast > 0 && ui::button(tb::Plus, "Add a window by hand", "Bakes the clip's own path and puts one window (\"window\") in its middle half. "
                                                              "Drag its ends on the timeline or here."))
            clipWarpStep("window:" + std::to_string(clipLast / 4) + "-" + std::to_string(clipLast * 3 / 4));
        if (!c.warpNote.empty()) ui::message(ui::Colour::Warn, c.warpNote.c_str());
        return;
    }
    const std::shared_ptr<const WarpTrack> shown = editedWarp(baked, &c.edits);
    const float rate = shown->sampleRate > 0.0f ? shown->sampleRate : 30.0f;
    const float last = std::max(0.0f, shown->duration() * rate);
    gui::textDisabled("Rises %.2f m", double(shown->peak()));
    if (shown->obstacleHeight > 0.0f) {
        gui::sameLine();
        gui::textDisabled(", made for a %.2f m edge", double(shown->obstacleHeight));
    }
    bool changed = false, done = false;
    auto spanRow = [&](const std::string& name, int index, float from, float to, bool window, const char* label) {
        gui::pushId((name + std::to_string(index) + (window ? "w" : "c")).c_str());
        float range[2] = { from, to };
        gui::setNextItemWidth(-FLT_MIN);
        if (gui::dragFloat2("##span", range, 0.2f, 0.0f, last, "%.0f")) {
            range[0] = std::clamp(std::round(range[0]), 0.0f, last);
            range[1] = std::clamp(std::round(range[1]), range[0], last);
            std::vector<WarpSpan>& list = window ? c.edits.clips[c.clipName].warpWindows : c.edits.clips[c.clipName].warpContacts;
            auto it = std::find_if(list.begin(), list.end(), [&](const WarpSpan& x) { return x.name == name && x.index == index; });
            const WarpSpan span{ name, index, range[0], range[1] };
            if (it == list.end()) list.push_back(span);
            else *it = span;
            changed = true;
            c.playing = false;
            c.frame = range[1];
        }
        if (gui::isItemDeactivatedAfterEdit()) done = true;
        ui::itemTip("%s: from frame and to frame. %s", label,
                    window ? "At the second the body reaches the window's target." : "Between them that hand or foot stays where it took hold.");
        gui::popId();
    };
    ui::heading(tb::GitCompare, "Windows (frames)");
    for (const WarpWindow& w : shown->windows) {
        gui::textUnformatted(w.target.c_str());
        spanRow(w.target, 0, std::round(w.start * rate), std::round(w.end * rate), true, w.target.c_str());
    }
    static const char* kLimbs[] = { "handL", "handR", "footL", "footR" };
    static const char* kLimbWords[] = { "Left hand holds", "Right hand holds", "Left foot holds", "Right foot holds" };
    if (!shown->contacts.empty()) ui::heading(tb::Pinned, "Hands and feet (frames)");
    else {
        gui::pushTextWrapPos(0.0f);
        gui::textDisabled("No hand or foot holds in this track: the game pins hands to the edge only on mantles and climbs "
                            "(ClimbUp_1m, ClimbUp_2m), whose holds show here and as lanes. A vault's hands follow the clip.");
        gui::popTextWrapPos();
    }
    int seen[4] = {};
    for (const WarpContact& k : shown->contacts) {
        if (k.limb > 3) continue;
        const int index = seen[k.limb]++;
        gui::textUnformatted(kLimbWords[k.limb]);
        spanRow(kLimbs[k.limb], index, std::round(k.start * rate), std::round(k.end * rate), false, kLimbWords[k.limb]);
    }
    if (changed) setClipEdits(c.edits);
    if (done && !(c.warpBefore == c.edits)) clipEditStep("Warp", c.warpBefore);
    if (!changed && !gui::isAnyItemActive()) c.warpBefore = c.edits; // the state a drag starts from
    const ClipEdit* e = c.edits.clip(c.clipName);
    gui::beginDisabled(!e || (e->warpWindows.empty() && e->warpContacts.empty()));
    if (ui::button(tb::ArrowBackUp, "Back to the game's", "Drops the moves made here: the windows and contacts as the game baked them (Ctrl+Z brings them back).")) {
        const AnimEdits snapshot = c.edits;
        ClipEdit& ce = c.edits.clips[c.clipName];
        ce.warpWindows.clear();
        ce.warpContacts.clear();
        if (ce.empty()) c.edits.clips.erase(c.clipName);
        clipEditStep("Warp: back to the game's", snapshot);
    }
    gui::endDisabled();
}

// The shown clip's pelvis path as a track with no windows yet, or none (why says so).
static std::optional<WarpTrack> bakeShownClip(ClipViewState& c) {
    if (c.clip < 0 || !c.src.clips || !c.src.rig) return std::nullopt;
    const ModelData& rig = *c.src.rig;
    const int pelvis = rig.findBone("pelvis") >= 0 ? rig.findBone("pelvis") : rig.findBone("Hips");
    if (pelvis < 0) {
        c.warpNote = "No pelvis bone in this skeleton.";
        return std::nullopt;
    }
    return bakeWarpTrack(*c.src.clips, rig, c.clip, pelvis);
}

bool EditorModule::clipWarpStep(const std::string& arg) {
    ClipViewState& c = clipView();
    const size_t colon = arg.find(':'), dash = arg.find('-', colon == std::string::npos ? 0 : colon);
    if (c.clip < 0 || colon == std::string::npos || dash == std::string::npos) return false;
    if (!watch::warp(c.clipName)) { // a clip the game warps nothing for: its own path, and the window placed by hand
        std::optional<WarpTrack> t = bakeShownClip(c);
        if (!t) return false;
        c.warpNote.clear();
        watch::addWarp(std::make_shared<const WarpTrack>(std::move(*t)));
    }
    const AnimEdits snapshot = c.edits;
    WarpSpan span{ arg.substr(0, colon), 0, float(khy::toDouble(arg.substr(colon + 1, dash - colon - 1).c_str())),
                   float(khy::toDouble(arg.substr(dash + 1).c_str())) };
    span.to = std::max(span.to, span.from);
    std::vector<WarpSpan>& list = c.edits.clips[c.clipName].warpWindows;
    auto it = std::find_if(list.begin(), list.end(), [&](const WarpSpan& x) { return x.name == span.name; });
    if (it == list.end()) list.push_back(span);
    else *it = span;
    c.playing = false;
    c.frame = span.to;
    clipEditStep("Warp window " + span.name, snapshot);
    log::get("Editor")->info("clip.warp {}: frames {} to {}", span.name, span.from, span.to);
    return true;
}

// Find vault windows: the shown clip's pelvis path with findVaultWindows, shown as a track (watch::addWarp).
bool EditorModule::clipFindWarp() {
    ClipViewState& c = clipView();
    std::optional<WarpTrack> t = bakeShownClip(c);
    if (!t) return false;
    const ModelData& rig = *c.src.rig;
    if (!findVaultWindows(*t, c.src.clips, &rig, c.clip, rig.findBone("hand_l"), rig.findBone("hand_r"))) {
        c.warpNote = "No rise and fall like a vault in this clip's path (rises " + std::to_string(int(std::lround(t->peak() * 100.0f))) +
                     " cm). Add a window by hand instead.";
        return false;
    }
    c.warpNote.clear();
    watch::addWarp(std::make_shared<const WarpTrack>(std::move(*t)));
    return true;
}

int EditorModule::clipFixHere(bool make) {
    ClipViewState& c = clipView();
    if (c.clip < 0 || c.bone < 0 || !c.src.rig || size_t(c.bone) >= c.src.rig->bones.size()) return -1;
    const std::string& bone = c.src.rig->bones[size_t(c.bone)].name;
    const float here = std::floor(c.frame + 0.5f);
    if (ClipEdit* e = c.edits.clip(c.clipName) ? &c.edits.clips[c.clipName] : nullptr)
        for (size_t i = 0; i < e->fixes.size(); ++i)
            if (e->fixes[i].bone == bone && e->fixes[i].weight(here) >= 0.999f) return int(i);
    if (!make) return -1;
    const int last = lastFrame(*c.src.clips, c.clip);
    BoneFix f;
    f.bone = bone;
    f.from = std::max(0.0f, here - 2.0f);
    f.to = std::min(float(last), here + 2.0f);
    ClipEdit& e = c.edits.clips[c.clipName];
    e.fixes.push_back(f);
    c.fix = int(e.fixes.size()) - 1;
    c.pick = ClipViewState::Pick::Fix;
    inspectClip();
    return c.fix;
}

void EditorModule::addClipFix() {
    ClipViewState& c = clipView();
    if (c.clip < 0 || c.bone < 0 || !c.src.rig) return;
    const AnimEdits before = c.edits;
    // A new one even when a fix covers this frame already (the inspector offers it only when none does).
    const float here = std::floor(c.frame + 0.5f);
    const int last = lastFrame(*c.src.clips, c.clip);
    BoneFix f;
    f.bone = c.src.rig->bones[size_t(c.bone)].name;
    f.from = std::max(0.0f, here - 2.0f);
    f.to = std::min(float(last), here + 2.0f);
    ClipEdit& e = c.edits.clips[c.clipName];
    e.fixes.push_back(f);
    c.fix = int(e.fixes.size()) - 1;
    c.pick = ClipViewState::Pick::Fix;
    inspectClip();
    clipEditStep("Fix " + f.bone, before);
}

namespace {
// The bone's turn and place without its scale (a model in centimetres has bones scaled 0.01): the rings' frame.
glm::mat4 unitFrame(const glm::mat4& m) {
    glm::mat4 w(1.0f);
    for (int k = 0; k < 3; ++k) w[k] = glm::vec4(glm::normalize(glm::vec3(m[k])), 0.0f);
    w[3] = m[3];
    return w;
}
glm::quat turnOf(const glm::mat4& m) { return glm::normalize(glm::quat_cast(glm::mat3(m))); }
} // namespace

bool EditorModule::clipBoneHandle(gui::DrawList dl, const glm::vec4& rect, const glm::mat4& boneWorld, const glm::vec3& tip) {
    ClipViewState& c = *m_clipView;
    // The clip as made, the mirror and the game's own input have nothing to fix.
    if (!c.onCharacter || c.clip < 0 || c.original || c.mirror || m_gameInput) {
        c.handleDrag = false;
        return false;
    }
    glm::mat4 view, proj;
    if (!viewMatrices(view, proj)) return false;
    const glm::mat4 w = unitFrame(boneWorld);
    const glm::mat4 tipAt = glm::translate(glm::mat4(1.0f), tip);
    glm::mat4 m = c.handleDrag ? c.handleM : c.aim ? tipAt : w;
    glm::mat4 glProj = proj;
    glProj[1][1] *= -1.0f; // ImGuizmo wants OpenGL's Y up
    gui::gizmo::pushId(0xB0E5);
    gui::gizmo::setDrawList(dl);
    gui::gizmo::setRect(rect.x, rect.y, rect.z, rect.w);
    gui::gizmo::setOrthographic(false);
    gui::gizmo::setSize(0.11f);
    static const float kSteps[3] = { 5.0f, 5.0f, 5.0f }; // Ctrl: whole 5 degree steps
    dl.pushDrawFlag(gui::DrawFlags::StrokeLegacy, true);    // as the scene's handles (EditorViewport.cpp)
    const bool changed = c.aim ? gui::gizmo::manipulate(&view[0][0], &glProj[0][0], gui::gizmo::Translate, gui::gizmo::Space::World, &m[0][0], nullptr, nullptr)
                               : gui::gizmo::manipulate(&view[0][0], &glProj[0][0], gui::gizmo::Rotate, gui::gizmo::Space::Local, &m[0][0], nullptr,
                                                        gui::keyCtrl() ? kSteps : nullptr);
    dl.popDrawFlag();
    const bool using_ = gui::gizmo::isUsing();
    if (gui::gizmo::isOver() || using_) m_overHandle = true;
    gui::gizmo::popId();
    if (using_ && !c.handleDrag) {
        c.handleBefore = c.edits;
        c.handleFix = clipFixHere(true); // no fix whole here yet: the drag makes one (5 frames, eased)
        if (c.handleFix < 0) return true;
        c.playing = false; // the frame being fixed stays put
        c.handleTurn0 = c.edits.clips[c.clipName].fixes[size_t(c.handleFix)].turn;
        c.handleW0 = w;
        c.aimJoint0 = glm::vec3(boneWorld[3]);
        c.aimTip0 = tip;
        c.handleDrag = true;
        c.fix = c.handleFix;
        c.pick = ClipViewState::Pick::Fix;
    }
    if (!c.handleDrag) return true;
    c.handleM = m;
    ClipEdit& e = c.edits.clips[c.clipName];
    if (changed && size_t(c.handleFix) < e.fixes.size()) {
        // The turn about the bone's own axes since the drag began, on top of the fix's turn then.
        // The turn about the bone's own axes since the drag began, on top of the fix's turn then. Aiming: the shortest
        // turn from where the tip was to where the handle is, about the joint, in the bone's own axes.
        const glm::quat r0 = turnOf(c.handleW0);
        const glm::quat delta = c.aim ? glm::normalize(glm::inverse(r0) * editor::shortestTurn(c.aimTip0 - c.aimJoint0, glm::vec3(m[3]) - c.aimJoint0) * r0)
                                      : glm::normalize(glm::inverse(r0) * turnOf(m));
        e.fixes[size_t(c.handleFix)].turn = turnAfter(c.handleTurn0, delta);
        setClipEdits(c.edits);
    }
    if (!using_) {
        c.handleDrag = false;
        if (!(c.handleBefore == c.edits)) clipEditStep("Turn " + e.fixes[size_t(c.handleFix)].bone, c.handleBefore);
    }
    return true;
}

// "clip.turn=z:25" (or x, y): the picked bone turned 25 degrees about its own z, as a drag of the rings does (a fix made
// when none is whole here). One undo step.
bool EditorModule::clipTurnStep(const std::string& arg) {
    if (!m_clipView || arg.size() < 3 || arg[1] != ':' || (arg[0] != 'x' && arg[0] != 'y' && arg[0] != 'z')) return false;
    ClipViewState& c = *m_clipView;
    const AnimEdits before = c.edits;
    const int fix = clipFixHere(true);
    if (fix < 0) return false;
    glm::vec3 axis(0.0f);
    axis[arg[0] - 'x'] = 1.0f;
    BoneFix& f = c.edits.clips[c.clipName].fixes[size_t(fix)];
    f.turn = turnAfter(f.turn, glm::angleAxis(glm::radians(std::strtof(arg.c_str() + 2, nullptr)), axis));
    c.playing = false;
    setClipEdits(c.edits);
    clipEditStep("Turn " + f.bone, before);
    log::get(name())->info("clip.turn {}: {} turn {:.1f} {:.1f} {:.1f}", arg, f.bone, double(f.turn.x), double(f.turn.y), double(f.turn.z));
    return true;
}

// ---------------------------------------------------------------- the inspector

void EditorModule::inspectClip() {
    m_inspectorFor = InspectorFor::Clip;
    m_inspectorSceneLabel = selectedLabel();
}

bool EditorModule::clipInspector() {
    if (m_inspectorFor != InspectorFor::Clip || !m_clipView) return false;
    if (selectedLabel() != m_inspectorSceneLabel) { // something picked in the scene since: show that
        m_inspectorFor = InspectorFor::Scene;
        return false;
    }
    ClipViewState& c = *m_clipView;
    if (!c.has || !c.src.rig) return false;
    const ModelData& rig = *c.src.rig;
    const float fs = gui::fontSize();
    const AnimEdits snapshot = c.edits; // before this frame's widgets: a drag's undo starts here
    bool activated = false, released = false, changed = false;
    auto note = [&] {
        activated |= gui::isItemActivated();
        released |= gui::isItemDeactivatedAfterEdit();
    };
    auto rowName = [&](const char* name, const char* tip) {
        gui::tableNextRow();
        gui::tableSetColumnIndex(0);
        gui::alignTextToFramePadding();
        gui::textUnformatted(name);
        if (tip) ui::itemTip("%s", tip);
        gui::tableSetColumnIndex(1);
        gui::setNextItemWidth(-FLT_MIN);
    };
    const int here = int(std::floor(c.frame + 0.5f));

    if (c.pick == ClipViewState::Pick::Mark) {
        ClipEdit* e = c.clip >= 0 ? &c.edits.clips[c.clipName] : nullptr;
        if (!e || c.mark < 0 || size_t(c.mark) >= e->marks.size()) {
            c.pick = ClipViewState::Pick::None;
            return false;
        }
        ClipMark& m = e->marks[size_t(c.mark)];
        ui::pushIconTint(ui::colour(m.problem ? ui::Colour::Bad : ui::Colour::Periwinkle));
        ui::heading(tb::Bookmark, "Note");
        ui::popIconTint();
        gui::textColored(colourVec(ui::Colour::Muted), "%s, frame %d", editor::clipShortName(c.clipName).c_str(), int(m.frame));
        gui::separator();
        if (gui::beginTable("##mark", 2, gui::TableFlags::SizingStretchProp)) {
            gui::tableSetupColumn("n", gui::TableColumnFlags::WidthStretch, 0.35f);
            gui::tableSetupColumn("v", gui::TableColumnFlags::WidthStretch, 0.65f);
            rowName("Text", "What you see on this frame.");
            char text[256];
            std::snprintf(text, sizeof text, "%s", m.text.c_str());
            if (gui::inputText("##text", text, sizeof text)) {
                m.text = text;
                changed = true;
            }
            note();
            rowName("Frame", "Which frame it is on (drag, or Ctrl+click to type).");
            int f = int(m.frame);
            if (gui::dragInt("##frame", &f, 0.2f, 0, lastFrame(*c.src.clips, c.clip))) {
                m.frame = float(f);
                changed = true;
            }
            note();
            rowName("Looks wrong", "Red on the timeline: something to fix. Off: a plain note.");
            if (gui::checkbox("##problem", &m.problem)) {
                changed = true;
                released = true;
                activated = true;
            }
            gui::endTable();
        }
        if (ui::button(tb::Trash, "Delete the note", "Removes it (Ctrl+Z brings it back).")) {
            e->marks.erase(e->marks.begin() + c.mark);
            if (e->empty()) c.edits.clips.erase(c.clipName);
            c.pick = ClipViewState::Pick::None;
            clipEditStep("Delete note", snapshot);
            return true;
        }
    } else if (c.bone >= 0 && size_t(c.bone) < rig.bones.size()) {
        const std::string& bone = rig.bones[size_t(c.bone)].name;
        ui::pushIconTint(ui::colour(sideColour(sideOf(bone))));
        ui::heading(tb::Hierarchy2, bone.c_str());
        ui::popIconTint();
        const int parent = rig.bones[size_t(c.bone)].parent;
        gui::textColored(colourVec(ui::Colour::Muted), "Bone of %s%s%s", c.src.label.c_str(), parent >= 0 ? ", under " : "",
                           parent >= 0 ? rig.bones[size_t(parent)].name.c_str() : "");
        gui::separator();
        // Now: how far it is turned, against its limit.
        JointLimit lim = c.edits.limit(bone);
        const bool own = c.edits.limits.count(bone) > 0;
        if (size_t(c.bone) < c.angles.size()) {
            ui::heading(tb::RulerMeasure, "On this frame");
            char t[96];
            std::snprintf(t, sizeof t, "swing %.0f deg  (limit %.0f)", double(c.angles[size_t(c.bone)].swing), double(lim.swing));
            limitBar(c.angles[size_t(c.bone)].swing, lim.swing, t);
            ui::explain("Swing", "How far the bone points away from its rest direction (the way it points in the rest pose), and its limit (the white line).");
            std::snprintf(t, sizeof t, "twist %.0f deg  (limit %.0f)", double(c.angles[size_t(c.bone)].twist), double(lim.twist));
            limitBar(c.angles[size_t(c.bone)].twist, lim.twist, t);
            ui::explain("Twist", "How far it is turned about itself from the rest pose, either way, and its limit (the white line).");
        }
        gui::dummy(glm::vec2(0, fs * 0.2f));
        ui::heading(tb::Angle, "Joint limit"); // G774: the angle, as on its Bones row (a lock there is the pick lock)
        if (gui::beginTable("##limit", 2, gui::TableFlags::SizingStretchProp)) {
            gui::tableSetupColumn("n", gui::TableColumnFlags::WidthStretch, 0.35f);
            gui::tableSetupColumn("v", gui::TableColumnFlags::WidthStretch, 0.65f);
            rowName("Swing", "Degrees it may point away from its rest direction (180: anywhere).");
            if (gui::sliderFloat("##swing", &lim.swing, 0.0f, 180.0f, "%.0f deg")) changed = true;
            note();
            rowName("Twist", "Degrees it may turn about itself, either way (180: any).");
            if (gui::sliderFloat("##twist", &lim.twist, 0.0f, 180.0f, "%.0f deg")) changed = true;
            note();
            rowName("Hold in game", "On: the game keeps the bone inside its limit on every clip (a clip that goes past it is bent back). Off: the "
                                    "checker only flags it.");
            if (gui::checkbox("##enforce", &lim.enforce)) {
                changed = true;
                activated = released = true;
            }
            gui::endTable();
        }
        if (changed) c.edits.limits[bone] = lim;
        if (own) {
            if (ui::button(tb::ArrowBackUp, "Default limit", "Back to the human range for this bone (by its name), not held.")) {
                c.edits.limits.erase(bone);
                clipEditStep("Default limit " + bone, snapshot);
                return true;
            }
        } else {
            gui::textColored(colourVec(ui::Colour::Muted), "The default for a %s.", canonicalBoneName(bone).c_str());
        }
        // Its fix on this clip.
        if (c.clip >= 0) {
            gui::dummy(glm::vec2(0, fs * 0.2f));
            ui::heading(tb::Tool, "Fix on this clip");
            ClipEdit* e = c.edits.clip(c.clipName) ? &c.edits.clips[c.clipName] : nullptr;
            if (c.pick != ClipViewState::Pick::Fix || !e || c.fix < 0 || size_t(c.fix) >= e->fixes.size() || e->fixes[size_t(c.fix)].bone != bone) {
                c.fix = -1;
                if (e)
                    for (size_t i = 0; i < e->fixes.size(); ++i)
                        if (e->fixes[i].bone == bone && float(here) >= e->fixes[i].from - e->fixes[i].easeIn && float(here) <= e->fixes[i].to + e->fixes[i].easeOut) c.fix = int(i);
            }
            if (c.fix < 0) {
                gui::pushTextWrapPos(0.0f);
                gui::textDisabled("No fix on this bone at frame %d. A fix turns or moves it over a few frames, eased in and out, on top of the clip.", here);
                gui::popTextWrapPos();
                if (ui::button(tb::Plus, "Fix it here", "A new fix on this bone around this frame: 5 frames, eased 3 in and 3 out.")) addClipFix();
            } else {
                BoneFix& f = e->fixes[size_t(c.fix)];
                const int last = lastFrame(*c.src.clips, c.clip);
                if (gui::beginTable("##fix", 2, gui::TableFlags::SizingStretchProp)) {
                    gui::tableSetupColumn("n", gui::TableColumnFlags::WidthStretch, 0.35f);
                    gui::tableSetupColumn("v", gui::TableColumnFlags::WidthStretch, 0.65f);
                    rowName("On", "Off keeps the fix but plays the clip without it (to compare).");
                    if (gui::checkbox("##on", &f.enabled)) {
                        changed = true;
                        activated = released = true;
                    }
                    rowName("Turn", "Degrees about the bone's own x (red), y (green) and z (blue) axes, drawn on the bone in the scene. On top of the clip's turn.");
                    if (dragAxes("##turn", f.turn, 0.25f, -180.0f, 180.0f, "%.1f", &activated, &released)) changed = true;
                    rowName("Move", "Metres along its parent's axes (a hip lifted, a hand pulled in). Most fixes only turn.");
                    if (dragAxes("##move", f.move, 0.001f, -1.0f, 1.0f, "%.3f", &activated, &released)) changed = true;
                    rowName("From frame", "The first frame with the whole fix.");
                    int from = int(f.from), to = int(f.to);
                    const float hereW = gui::frameHeight() * 1.6f;
                    gui::setNextItemWidth(gui::contentRegionAvail().x - hereW - gui::style().itemSpacing.x);
                    if (gui::dragInt("##from", &from, 0.2f, 0, last)) {
                        f.from = float(std::min(from, to));
                        changed = true;
                    }
                    note();
                    gui::sameLine();
                    if (gui::button("Here##from", glm::vec2(hereW, 0))) {
                        f.from = float(std::min(here, int(f.to)));
                        changed = activated = released = true;
                    }
                    ui::itemTip("The frame shown now.");
                    rowName("To frame", "The last frame with the whole fix.");
                    gui::setNextItemWidth(gui::contentRegionAvail().x - hereW - gui::style().itemSpacing.x);
                    if (gui::dragInt("##to", &to, 0.2f, 0, last)) {
                        f.to = float(std::max(to, int(f.from)));
                        changed = true;
                    }
                    note();
                    gui::sameLine();
                    if (gui::button("Here##to", glm::vec2(hereW, 0))) {
                        f.to = float(std::max(here, int(f.from)));
                        changed = activated = released = true;
                    }
                    ui::itemTip("The frame shown now.");
                    rowName("Ease in", "Frames it fades in over before From (0: at once).");
                    if (gui::sliderFloat("##easein", &f.easeIn, 0.0f, 30.0f, "%.0f frames")) changed = true;
                    note();
                    rowName("Ease out", "Frames it fades out over after To (0: at once).");
                    if (gui::sliderFloat("##easeout", &f.easeOut, 0.0f, 30.0f, "%.0f frames")) changed = true;
                    note();
                    rowName("Note", "Why this fix (for you, later).");
                    char text[256];
                    std::snprintf(text, sizeof text, "%s", f.note.c_str());
                    if (gui::inputText("##note", text, sizeof text)) {
                        f.note = text;
                        changed = true;
                    }
                    note();
                    gui::endTable();
                }
                char t[64];
                std::snprintf(t, sizeof t, "Here: %.0f%% of it", double(f.weight(c.frame) * 100.0f));
                gui::textColored(colourVec(ui::Colour::Muted), "%s", t);
                ui::explain("Weight", "How much of the fix is on at the frame shown: 100% between From and To, less in the eases.");
                if (ui::button(tb::Trash, "Delete the fix", "Removes it (Ctrl+Z brings it back).")) {
                    e->fixes.erase(e->fixes.begin() + c.fix);
                    if (e->empty()) c.edits.clips.erase(c.clipName);
                    c.fix = -1;
                    c.pick = ClipViewState::Pick::Bone;
                    clipEditStep("Delete fix", snapshot);
                    return true;
                }
            }
        }
    } else {
        return false;
    }
    // A drag is one undo step; while it lasts the game plays each change.
    if (activated && !c.dragging) {
        c.before = snapshot;
        c.dragging = true;
    }
    if (changed) setClipEdits(c.edits);
    if (released || (c.dragging && !gui::isAnyItemActive())) {
        if (c.dragging && !(c.before == c.edits)) clipEditStep("Clip edit", c.before);
        c.dragging = false;
    }
    return true;
}

// ---------------------------------------------------------------- the bones in the scene view

bool EditorModule::clipOverlay(gui::DrawList dl, const glm::mat4& viewProj, const glm::vec4& rect) {
    if (!m_clipView || !m_showClips) return false;
    ClipViewState& c = *m_clipView;
    // A Clip Viewer tab behind another draws nothing in the scene: its bone rings sat over the Studio's pose gizmo (pass 2026-11-29).
    if (!c.visible) {
        m_boneHandleShown = false;
        return false;
    }
    auto* models = m_app ? m_app->getModule<ModelModule>() : nullptr;
    if (!c.has || !c.bones || !models || !c.src.instance || !c.src.rig) return false;
    const auto inst = ModelModule::InstanceId(c.src.instance);
    const std::vector<glm::mat4> bones = models->boneWorld(inst);
    const ModelData& rig = *c.src.rig;
    const size_t n = std::min(bones.size(), rig.bones.size());
    if (n == 0) return false;
    const glm::mat4 place = models->transform(inst);
    std::vector<glm::vec3> at(n);
    c.joints.assign(n, glm::vec2(std::numeric_limits<float>::quiet_NaN()));
    for (size_t b = 0; b < n; ++b) {
        at[b] = glm::vec3(place * bones[b][3]);
        glm::vec2 s;
        if (editor::projectPoint(viewProj, rect, at[b], s)) c.joints[b] = s;
    }
    const float fs = gui::fontSize();
    // G774: bones the Bones list's eye hid are not drawn; locked ones (and hidden) can't be picked here.
    auto boneHidden = [&](size_t b) { return b < rig.bones.size() && c.hiddenBones.count(rig.bones[b].name) > 0; };
    auto boneUnpickable = [&](size_t b) { return boneHidden(b) || (b < rig.bones.size() && c.lockedBones.count(rig.bones[b].name) > 0); };
    const bool live = c.onCharacter && c.clip >= 0; // the over-limit colours belong to the clip shown
    auto colourOf = [&](size_t b) {
        if (int(b) == c.bone) return ui::colour(ui::Colour::Orange);
        if (live && b < c.over.size() && c.over[b] > 0.0f) return ui::colour(ui::Colour::Bad);
        return ui::colour(sideColour(sideOf(rig.bones[b].name)), 0.9f);
    };
    // The bones: a dark edge under each, so they read on any background.
    for (size_t b = 0; b < n; ++b) {
        const int p = rig.bones[b].parent;
        if (p < 0 || size_t(p) >= n || boneHidden(b)) continue;
        glm::vec2 a, d;
        if (!editor::projectSegment(viewProj, rect, at[size_t(p)], at[b], a, d)) continue;
        const float w = int(b) == c.bone ? 3.5f : 2.0f;
        ui::line(dl, glm::vec2(a.x, a.y), glm::vec2(d.x, d.y), ui::colour(ui::Colour::Night, 0.7f), w + 2.0f);
        ui::line(dl, glm::vec2(a.x, a.y), glm::vec2(d.x, d.y), colourOf(b), w);
    }
    for (size_t b = 0; b < n; ++b) {
        const glm::vec2 j = c.joints[b];
        if (std::isnan(j.x) || boneHidden(b)) continue;
        const float r = int(b) == c.bone ? 4.5f : 2.6f;
        dl.addCircleFilled(glm::vec2(j.x, j.y), r + 1.2f, ui::colour(ui::Colour::Night, 0.75f));
        dl.addCircleFilled(glm::vec2(j.x, j.y), r, colourOf(b));
    }
    // Bone rotation's handles, as in the Studio: a square at each bone's middle (turn it), a ring at its tip (aim it).
    std::vector<glm::mat4> worldBones(n);
    for (size_t b = 0; b < n; ++b) worldBones[b] = place * bones[b];
    const std::vector<editor::BoneLine> lines = editor::boneLines(rig, worldBones);
    const glm::vec2 offScreen(std::numeric_limits<float>::quiet_NaN());
    std::vector<glm::vec2> mids(lines.size(), offScreen), tips(lines.size(), offScreen);
    for (size_t i = 0; i < lines.size(); ++i) {
        glm::vec2 a, d;
        if (!editor::projectPoint(viewProj, rect, lines[i].joint, a) || !editor::projectPoint(viewProj, rect, lines[i].tip, d)) continue;
        const bool picked = lines[i].bone == c.bone;
        if (lines[i].bone >= 0 && boneUnpickable(size_t(lines[i].bone)) && !(picked && !boneHidden(size_t(lines[i].bone)))) continue;
        if (!picked && glm::length(d - a) < 18.0f) continue; // too short here to grab apart: its joint still picks it
        mids[i] = 0.5f * (a + d);
        tips[i] = d;
        const uint32_t col = picked ? ui::colour(ui::Colour::Orange) : ui::colour(ui::Colour::Lilac, 0.7f);
        const float r = picked ? 3.5f : 2.5f;
        dl.addRectFilled(mids[i] - glm::vec2(r), mids[i] + glm::vec2(r), col);
        if (picked) dl.addCircle(d, c.aim ? 7.0f : 5.0f, col, 0, 1.5f);
    }
    // The clip's motion-warp path (task 46b): where the body goes through the clip, drawn so the frame shown sits on
    // the character; a dot where each window ends (its target), a ring where a hand or foot holds on.
    if (const std::shared_ptr<const WarpTrack> warp = c.clip >= 0 ? editedWarp(watch::warp(c.clipName), &c.edits) : nullptr;
        warp && warp->path.size() > 1) {
        const float rate = warp->sampleRate > 0.0f ? warp->sampleRate : 30.0f;
        const glm::vec3 now = warp->at(c.frame / rate);
        auto world = [&](const glm::vec3& p) { return glm::vec3(place * glm::vec4(p - now, 1.0f)); };
        for (size_t i = 1; i < warp->path.size(); ++i) {
            glm::vec2 a, d;
            if (!editor::projectSegment(viewProj, rect, world(warp->path[i - 1]), world(warp->path[i]), a, d)) continue;
            ui::line(dl, glm::vec2(a.x, a.y), glm::vec2(d.x, d.y), ui::colour(ui::Colour::Night, 0.6f), 4.0f);
            ui::line(dl, glm::vec2(a.x, a.y), glm::vec2(d.x, d.y), ui::colour(ui::Colour::Info, 0.9f), 2.0f);
        }
        for (const WarpWindow& w : warp->windows) {
            glm::vec2 sp;
            if (!editor::projectPoint(viewProj, rect, world(warp->at(w.end)), sp)) continue;
            dl.addCircleFilled(glm::vec2(sp.x, sp.y), 5.0f, ui::colour(ui::Colour::Info));
            dl.addText(glm::vec2(sp.x + 7.0f, sp.y - fs * 0.5f), ui::colour(ui::Colour::Info), w.target.c_str());
        }
        for (const WarpContact& k : warp->contacts) {
            glm::vec2 sp;
            if (!editor::projectPoint(viewProj, rect, world(warp->at(k.start) + k.offset), sp)) continue;
            const bool holding = c.frame / rate >= k.start && c.frame / rate <= k.end;
            const ui::Colour col = k.limb <= WarpHandR ? ui::Colour::Good : ui::Colour::Lime;
            dl.addCircle(glm::vec2(sp.x, sp.y), holding ? 8.0f : 6.0f, ui::colour(col, holding ? 1.0f : 0.6f), 16, holding ? 3.0f : 1.5f);
        }
    }
    // The picked bone's own axes: what a fix's Turn x y z turns about.
    if (c.bone >= 0 && size_t(c.bone) < n && boneHidden(size_t(c.bone))) m_boneHandleShown = false; // hidden: no rings either
    if (c.bone >= 0 && size_t(c.bone) < n && !boneHidden(size_t(c.bone))) {
        const size_t b = size_t(c.bone);
        float len = 0.08f;
        for (size_t k = 0; k < n; ++k)
            if (rig.bones[k].parent == int(b)) len = std::max(len, glm::length(at[k] - at[b]) * 0.6f);
        const glm::mat4 world = place * bones[b];
        static constexpr ui::Colour kAxis[] = { ui::Colour::Bad, ui::Colour::Good, ui::Colour::Info };
        for (int k = 0; k < 3; ++k) {
            glm::vec2 a, d;
            const glm::vec3 dir = glm::normalize(glm::vec3(world[k]));
            if (editor::projectSegment(viewProj, rect, at[b], at[b] + dir * len, a, d)) ui::line(dl, glm::vec2(a.x, a.y), glm::vec2(d.x, d.y), ui::colour(kAxis[k]), 2.5f);
        }
        editor::BoneLine pickedLine;
        const glm::vec3 tip = editor::boneLineOf(rig, worldBones, c.bone, pickedLine) ? pickedLine.tip : at[b];
        m_boneHandleShown = clipBoneHandle(dl, rect, world, tip); // rings to turn it (or the tip to aim it): drag to fix the pose here
        const glm::vec2 j = c.joints[b];
        if (!std::isnan(j.x)) {
            const char* name = rig.bones[b].name.c_str();
            const glm::vec2 sz = gui::calcTextSize(name);
            const glm::vec2 p(j.x + fs * 0.6f, j.y - fs * 1.4f);
            dl.addRectFilled(glm::vec2(p.x - 4.0f, p.y - 2.0f), glm::vec2(p.x + sz.x + 4.0f, p.y + sz.y + 2.0f), ui::colour(ui::Colour::Night, 0.8f), 3.0f);
            dl.addText(p, ui::colour(ui::Colour::Orange), name);
        }
    }
    // Hover shows a joint's name; a click on one picks it (and isn't a pick in the scene).
    const bool mouseIn = gui::mousePos().x >= rect.x && gui::mousePos().y >= rect.y && gui::mousePos().x < rect.x + rect.z && gui::mousePos().y < rect.y + rect.w;
    if (!mouseIn || m_flying || m_gameInput) return false;
    std::vector<glm::vec2> pickable = c.joints; // G774: hidden and locked bones are not there to click
    for (size_t b = 0; b < pickable.size(); ++b)
        if (boneUnpickable(b)) pickable[b] = glm::vec2(std::numeric_limits<float>::quiet_NaN());
    const int near = editor::nearestJoint(pickable, glm::vec2(gui::mousePos().x, gui::mousePos().y), 9.0f);
    if (near >= 0 && !gui::wantCaptureMouse()) gui::setTooltip("%s  (click to pick)", rig.bones[size_t(near)].name.c_str());
    if (m_click) {
        // A joint or a bone's middle: turn it with the rings. The picked bone's tip: aim it.
        const int hit = editor::nearestJoint(pickable, *m_click, 9.0f);
        const editor::BoneHandleHit handle = editor::nearestBoneHandle(mids, tips, *m_click, 9.0f);
        const bool tipOfPicked = handle.line >= 0 && handle.tip && lines[size_t(handle.line)].bone == c.bone;
        const int bone = tipOfPicked ? c.bone : hit >= 0 ? hit : handle.line >= 0 && !handle.tip ? lines[size_t(handle.line)].bone : -1;
        if (bone >= 0) {
            if (bone != c.bone) pickBone(bone);
            c.aim = tipOfPicked;
            c.wantTab = 0;
            c.scrollToBone = true;
            m_click.reset();
            return true;
        }
    }
    return false;
}

} // namespace khy
