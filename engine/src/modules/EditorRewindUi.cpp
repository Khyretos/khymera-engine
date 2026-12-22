// The motion recorder (View > Motion Recorder): the animation viewer for what a character's code does to its pose
// (procedural legs, look-at, IK), which no clip preview can show. As Unreal's Rewind Debugger and Unity's Animation
// Rigging debug view: record the picked character while the game runs (spin round fast, run, jump), then stop and
// scrub the last seconds frame by frame, slow or still, and fly round it with the free camera. The scene draws the
// skeleton of the frame shown and the path each foot took; the stretch graph says, per frame, how far the bones
// were pulled out of their own length (noodle legs: a leg bone 20 % longer than it is), and "Worst frame" jumps there.
// The clipping graph (khy/BodyClipping.h, as the Animation Studio's) says how deep a limb went into the body.
//
// The pose is shown on the character itself (ModelModule::setBoneWorldOverride, the same override a ragdoll uses),
// while the game runs at a crawl, so its code does not move on meanwhile; Done gives the character back.

#include "khy/modules/EditorModule.h"

#include "khy/AnimRig.h"
#include "khy/BodyClipping.h"
#include "khy/Application.h"
#include "khy/EditorIcons.h"
#include "khy/EditorUi.h"
#include "khy/Gui.h"
#include "khy/Log.h"
#include "khy/modules/ModelModule.h"

#include <utility>
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <deque>
#include <string>
#include <vector>

namespace khy {

namespace tb = ui::icons::tb;

namespace {

struct RewindFrame {
    float time = 0.0f;               // seconds since the recording started
    glm::mat4 place{ 1.0f };         // the character's place in the world
    std::vector<glm::mat4> bones;    // model-space bones, as drawn (after the game's pose modifier)
    float stretch = 0.0f;            // the most any bone was longer or shorter than its rest length (0.2 = 20 %)
    int stretchBone = -1;
    float clip = 0.0f;               // how deep a limb went into the body (model units, metres)
    int clipA = -1, clipB = -1;      // the bones that met
};

struct RewindState {
    uint32_t instance = 0;           // the recorded copy (0: none yet)
    std::string label;
    std::deque<RewindFrame> frames;
    std::vector<int> parent;         // each bone's parent (-1: root)
    std::vector<float> restLength;   // each bone's distance to its parent in the rest pose (metres, model space)
    std::vector<std::string> boneName;
    std::vector<int> feet;           // the bones whose path is drawn (feet, else hands)
    float keep = 10.0f;              // seconds kept
    bool recording = false;
    bool replaying = false;
    bool playing = false;            // the replay moves on by itself
    float speed = 0.25f;             // of real time
    float cursor = 0.0f;             // the frame shown (fractional while playing)
    float timeScaleBefore = 1.0f;
    float clock = 0.0f;
    std::vector<float> graph;        // stretch per frame, in %
    BodyCapsules body;               // the body clipping check's parts (khy/BodyClipping.h)
    std::vector<float> clipGraph;    // clipping per frame, in cm
};

RewindState& rewind() {
    static RewindState s;
    return s;
}

// Rest-pose model-space bones of a model, to measure stretch against.
void restInfo(const ModelData& model, RewindState& s) {
    const size_t n = model.bones.size();
    std::vector<glm::mat4> world(n, glm::mat4(1.0f));
    s.parent.assign(n, -1);
    s.restLength.assign(n, 0.0f);
    s.boneName.assign(n, {});
    s.feet.clear();
    std::vector<int> hands;
    for (size_t i = 0; i < n; ++i) {
        const ModelBone& b = model.bones[i];
        s.parent[i] = b.parent;
        s.boneName[i] = b.name;
        world[i] = b.parent >= 0 ? world[size_t(b.parent)] * b.localRest : b.localRest;
        if (b.parent >= 0) s.restLength[i] = glm::length(glm::vec3(world[i][3]) - glm::vec3(world[size_t(b.parent)][3]));
        const std::string c = canonicalBoneName(b.name);
        if (c == "foot_l" || c == "foot_r") s.feet.push_back(int(i));
        if (c == "hand_l" || c == "hand_r") hands.push_back(int(i));
    }
    if (s.feet.empty()) s.feet = std::move(hands);
}

// How far the bones are pulled out of their own length in this pose.
void measure(RewindFrame& f, const RewindState& s) {
    f.stretch = 0.0f;
    f.stretchBone = -1;
    const size_t n = std::min(f.bones.size(), s.parent.size());
    for (size_t i = 0; i < n; ++i) {
        const int p = s.parent[i];
        // A root, a bone hung on a root (the hips move away from the floor-level root as they walk), or one too short
        // to matter (fingers' tips, twist bones): not a stretch.
        if (p < 0 || s.parent[size_t(p)] < 0 || s.restLength[i] < 0.02f) continue;
        const float len = glm::length(glm::vec3(f.bones[i][3]) - glm::vec3(f.bones[size_t(p)][3]));
        const float off = std::abs(len / s.restLength[i] - 1.0f);
        if (off > f.stretch) {
            f.stretch = off;
            f.stretchBone = int(i);
        }
    }
}

} // namespace

bool EditorModule::rewindShowing() const { return m_rewindOpen || rewind().recording || rewind().replaying; }

void EditorModule::rewindStopReplay() {
    RewindState& s = rewind();
    if (!s.replaying) return;
    s.replaying = false;
    s.playing = false;
    if (auto* models = m_app ? m_app->getModule<ModelModule>() : nullptr) models->setBoneWorldOverride(s.instance, {});
    if (m_app) m_app->setTimeScale(s.timeScaleBefore);
}

bool EditorModule::rewindRecord() {
    RewindState& s = rewind();
    auto* models = m_app ? m_app->getModule<ModelModule>() : nullptr;
    if (!models || !m_hasSelection || m_selected.kind != Item::Kind::Model || models->boneWorld(m_selected.id).empty()) {
        m_status = "Motion Recorder: pick a character with bones in the scene first";
        m_statusUntil = float(gui::time()) + 5.0f;
        return false;
    }
    rewindStopReplay();
    const float keep = s.keep, speed = s.speed;
    s = RewindState();
    s.keep = keep;
    s.speed = speed;
    s.instance = m_selected.id;
    s.label = selectedTitle();
    if (const ModelData* data = models->model(models->instanceModel(s.instance))) {
        restInfo(*data, s);
        s.body = measureBodyCapsules(*data);
    }
    s.recording = true;
    m_rewindOpen = true;
    return true;
}

void EditorModule::rewindStopRecording() { rewind().recording = false; }

void EditorModule::rewindWindow() {
    RewindState& s = rewind();
    auto* models = m_app ? m_app->getModule<ModelModule>() : nullptr;
    if (!models) return;
    const float dt = float(gui::deltaTime());
    // Record: one frame per editor frame while the game runs.
    if (s.recording && !m_app->isPaused()) {
        s.clock += dt * m_app->timeScale();
        RewindFrame f;
        f.time = s.clock;
        f.place = models->transform(s.instance);
        f.bones = models->boneWorld(s.instance);
        if (f.bones.empty()) {
            s.recording = false; // the copy is gone (the level changed)
        } else {
            measure(f, s);
            if (const std::vector<BodyClip> c = findBodyClipping(s.body, f.bones); !c.empty()) {
                f.clip = c.front().depth;
                f.clipA = c.front().a;
                f.clipB = c.front().b;
            }
            s.frames.push_back(std::move(f));
            while (!s.frames.empty() && s.frames.back().time - s.frames.front().time > s.keep) s.frames.pop_front();
        }
    }
    // Replay: the frame under the cursor on the character.
    if (s.replaying && !s.frames.empty()) {
        if (s.playing) {
            // Move on by real time x speed: find the next frame by its own time, so a recording at 30 fps replays right.
            const size_t at = std::min(size_t(s.cursor), s.frames.size() - 1);
            const float target = s.frames[at].time + dt * s.speed;
            size_t i = at;
            while (i + 1 < s.frames.size() && s.frames[i + 1].time <= target) ++i;
            s.cursor = float(i) + (i == at ? std::min(0.99f, s.cursor - float(at) + dt * s.speed * 60.0f) : 0.0f);
            if (i + 1 >= s.frames.size()) s.cursor = 0.0f; // loops
        }
        const RewindFrame& f = s.frames[std::min(size_t(s.cursor), s.frames.size() - 1)];
        models->setBoneWorldOverride(s.instance, f.bones);
    }
    if (!m_rewindOpen) {
        rewindStopReplay();
        return;
    }
    gui::setNextWindowSize(glm::vec2(gui::fontSize() * 34.0f, gui::fontSize() * 22.0f), gui::Cond::FirstUseEver);
    const std::string title = std::string(ui::utf8(tb::History).s) + "  Motion Recorder###MotionRecorder";
    if (!gui::begin(title.c_str(), &m_rewindOpen)) {
        gui::end();
        return;
    }
    const bool picked = m_hasSelection && m_selected.kind == Item::Kind::Model && !models->boneWorld(m_selected.id).empty();
    gui::pushTextWrapPos(0.0f);
    if (s.frames.empty() && !s.recording)
        gui::textDisabled("Pick a character in the scene, press Record and play the game (Ctrl+G): turn round fast, run, jump. "
                          "Press Stop, then scrub what it did frame by frame and fly round it with the free camera.");
    gui::popTextWrapPos();
    // Record / Stop
    if (!s.recording) {
        gui::beginDisabled(!picked);
        if (ui::button(tb::PlayerRecord, "Record", picked ? "Record the picked character's pose every frame (the last seconds are kept)."
                                                          : "Pick a character with bones in the scene first."))
            rewindRecord();
        gui::endDisabled();
    } else if (ui::button(tb::PlayerStop, "Stop", "Stop recording and look at what was recorded: the game runs at a crawl meanwhile.")) {
        s.recording = false;
    }
    gui::sameLine();
    gui::setNextItemWidth(gui::fontSize() * 8.0f);
    gui::sliderFloat("##keep", &s.keep, 2.0f, 30.0f, "keep %.0f s");
    ui::explain("Keep", "How many seconds the recorder keeps (the last ones).");
    if (s.recording) {
        gui::sameLine();
        gui::textColored(gui::toVec4(ui::colour(ui::Colour::Bad)), "Recording %s: %.1f s", s.label.c_str(),
                         double(s.frames.empty() ? 0.0f : s.frames.back().time - s.frames.front().time));
    }
    if (!s.recording && !s.frames.empty()) {
        if (!s.replaying) { // the first look after Stop: hold the game, show the last frame
            s.replaying = true;
            s.timeScaleBefore = m_app->timeScale();
            m_app->setTimeScale(0.0001f); // a crawl, not paused: the character is still skinned every frame
            s.cursor = float(s.frames.size() - 1);
            s.graph.clear();
            s.clipGraph.clear();
            for (const RewindFrame& f : s.frames) {
                s.graph.push_back(f.stretch * 100.0f);
                s.clipGraph.push_back(f.clip * 100.0f);
            }
        }
        const int last = int(s.frames.size()) - 1;
        int at = std::clamp(int(s.cursor), 0, last);
        const RewindFrame& f = s.frames[size_t(at)];
        gui::separator();
        if (ui::iconButton(s.playing ? tb::PlayerPause : tb::PlayerPlay, "play", s.playing ? "Hold this frame." : "Play the recording again (loops), at the speed beside."))
            s.playing = !s.playing;
        gui::sameLine();
        if (ui::iconButton(tb::PlayerTrackPrev, "prev", "One frame back.")) { s.playing = false; at = std::max(0, at - 1); }
        gui::sameLine();
        if (ui::iconButton(tb::PlayerTrackNext, "next", "One frame on.")) { s.playing = false; at = std::min(last, at + 1); }
        gui::sameLine();
        static const char* speeds[] = { "0.05x", "0.1x", "0.25x", "0.5x", "1x" };
        static const float speedValue[] = { 0.05f, 0.1f, 0.25f, 0.5f, 1.0f };
        int sp = 2;
        for (int i = 0; i < 5; ++i)
            if (std::abs(speedValue[i] - s.speed) < 0.001f) sp = i;
        gui::setNextItemWidth(gui::fontSize() * 5.0f);
        if (gui::combo("##speed", &sp, speeds, 5)) s.speed = speedValue[sp];
        ui::explain("Speed", "How fast Play goes, of the real speed.");
        gui::sameLine();
        if (ui::button(tb::AlertTriangle, "Worst frame", "Jump to the frame where a bone was pulled furthest out of its length.")) {
            s.playing = false;
            at = int(std::max_element(s.graph.begin(), s.graph.end()) - s.graph.begin());
        }
        gui::setNextItemWidth(-1.0f);
        if (gui::sliderInt("##frame", &at, 0, last, "frame %d")) s.playing = false;
        if (!s.playing) s.cursor = float(at);
        char overlay[160];
        const RewindFrame& g = s.frames[size_t(at)];
        std::snprintf(overlay, sizeof overlay, "%.2f s   stretch %.1f %%%s%s", double(g.time - s.frames.front().time), double(g.stretch * 100.0f),
                      g.stretchBone >= 0 ? "  " : "", g.stretchBone >= 0 ? s.boneName[size_t(g.stretchBone)].c_str() : "");
        gui::plotLines("##stretch", s.graph.data(), int(s.graph.size()), 0, overlay, 0.0f, std::max(5.0f, *std::max_element(s.graph.begin(), s.graph.end())),
                       glm::vec2(-1.0f, gui::fontSize() * 4.0f));
        ui::explain("Stretch", "Per frame, the most any bone was longer or shorter than its own length, in %. A healthy pose stays near 0; "
                               "legs that turn to noodles show as peaks. The name is the bone.");
        if (!s.body.capsules.empty()) {
            const float worstClip = *std::max_element(s.clipGraph.begin(), s.clipGraph.end());
            gui::beginDisabled(worstClip <= 0.0f);
            if (ui::button(tb::AlertTriangle, "Worst clipping", "Jump to the frame where a limb went deepest into the body.")) {
                s.playing = false;
                s.cursor = float(std::max_element(s.clipGraph.begin(), s.clipGraph.end()) - s.clipGraph.begin());
            }
            gui::endDisabled();
            char clipText[160];
            if (g.clipA >= 0 && g.clipB >= 0)
                std::snprintf(clipText, sizeof clipText, "clipping %.1f cm  %s into %s", double(g.clip * 100.0f), s.boneName[size_t(g.clipA)].c_str(),
                              s.boneName[size_t(g.clipB)].c_str());
            else
                std::snprintf(clipText, sizeof clipText, "no clipping on this frame");
            gui::plotLines("##clipping", s.clipGraph.data(), int(s.clipGraph.size()), 0, clipText, 0.0f, std::max(5.0f, worstClip),
                           glm::vec2(-1.0f, gui::fontSize() * 3.0f));
            ui::explain("Clipping", "Per frame, how deep the deepest limb went into another part of the body, in centimetres; touching as much "
                                    "as at rest does not count. The parts that meet are red in the scene.");
        }
        (void)f;
        gui::textDisabled("The scene shows this frame's skeleton (orange) and the path of each foot (blue). Fly with the right mouse button.");
        if (ui::button(tb::Check, "Done", "Give the character back to the game and let it run at its own speed again.")) {
            rewindStopReplay();
            s.frames.clear();
            s.graph.clear();
        }
    }
    gui::end();
}

void EditorModule::rewindOverlay(const std::function<void(const glm::vec3&, const glm::vec3&, uint32_t, float)>& line) const {
    const RewindState& s = rewind();
    if (!s.replaying || s.frames.empty()) return;
    const RewindFrame& f = s.frames[std::min(size_t(s.cursor), s.frames.size() - 1)];
    auto at = [](const RewindFrame& fr, int bone) { return glm::vec3(fr.place * glm::vec4(glm::vec3(fr.bones[size_t(bone)][3]), 1.0f)); };
    // The feet's paths, the whole recording: fading in toward the frame shown.
    for (int foot : s.feet) {
        for (size_t i = 1; i < s.frames.size(); ++i) {
            if (size_t(foot) >= s.frames[i].bones.size() || size_t(foot) >= s.frames[i - 1].bones.size()) continue;
            const float near = 1.0f - std::min(1.0f, std::abs(float(i) - s.cursor) / 60.0f);
            line(at(s.frames[i - 1], foot), at(s.frames[i], foot), ui::colour(ui::Colour::Info, 0.25f + 0.6f * near), 1.5f);
        }
    }
    // The parts that clip on the frame shown.
    if (f.clipA >= 0)
        for (const BodyCapsule& c : s.body.capsules) {
            if (c.bone != f.clipA && c.bone != f.clipB) continue;
            glm::vec3 a, b;
            float r;
            capsuleIn(c, f.bones, a, b, r);
            line(glm::vec3(f.place * glm::vec4(a, 1.0f)), glm::vec3(f.place * glm::vec4(b, 1.0f)), ui::colour(ui::Colour::Bad, 0.9f), 6.0f);
        }
    // The skeleton of the frame shown; the most stretched bone red.
    for (size_t i = 0; i < f.bones.size() && i < s.parent.size(); ++i) {
        const int p = s.parent[i];
        if (p < 0) continue;
        const bool worst = int(i) == f.stretchBone && f.stretch > 0.05f;
        line(at(f, p), at(f, int(i)), ui::colour(worst ? ui::Colour::Bad : ui::Colour::Orange, 0.95f), worst ? 3.0f : 2.0f);
    }
}

} // namespace khy
