// The editor's State Machine panel (phase 3, docs/EDITOR.md "The State
// Machine panel"): a live khy::fsm machine drawn as nested boxes (a
// compound state holds its children, a parallel one its regions side by
// side) with its transitions as labelled arrows, the active states lit, a
// transition flashing as it fires. Buttons send its events; double-click a
// state to go there. Scripts' machines (fsm.*) and the ones games name
// (khy/LiveWatch.h) are listed. The layout and sums are in
// khy/EditorMachine.h (tested); this file draws.
//
// Learned from, written anew (nothing copied): Godot's GraphEdit
// (https://docs.godotengine.org/en/stable/classes/class_graphedit.html) and Unity's Animator window
// (https://docs.unity3d.com/Manual/AnimatorWindow.html): while a graph panel has focus, undo, redo and save act on the
// graph, not on the scene.
#include "khy/Isolation.h"
#include "khy/modules/EditorModule.h"
#include "khy/Steps.h"

#include "EditorWindows.h"
#include "khy/AnimPlayer.h"
#include "khy/Application.h"
#include "khy/EditorGraph.h"
#include "khy/EditorIcons.h"
#include "khy/EditorMachine.h"
#include "khy/EditorUi.h"
#include "khy/DevTools.h"
#include "khy/LiveWatch.h"
#include "khy/MachineDoc.h"
#include "khy/Log.h"
#include "khy/Parse.h"
#include "khy/modules/ScriptModule.h"

#include <glm/glm.hpp>
#include "khy/Gui.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <filesystem>
#include <map>
#include <memory>
#include <string>
#include <vector>

namespace khy {

namespace tb = ui::icons::tb;
namespace tbf = ui::icons::tbf;
using namespace editor_windows;
using fsm::StateId;

struct MachineSource {
    std::string key;    // "s:3" (a script's, by id) or "w:Brain" (a game's, by name)
    std::string label;
    const fsm::StateMachine* machine = nullptr;
    fsm::StateMachine* own = nullptr; // a game's: driven straight
    int scriptId = 0;                 // a script's: driven through ScriptStateMachine (its Lua runs)
    std::string source;               // the script that made it
    bool doc = false;                 // a saved machine being edited (MachineDoc), not a running one
    uint64_t model = 0;               // a script's: the model it plays clips on (its layers' live weights, G158)
    std::vector<std::pair<StateId, int>> behaviours; // a script's: the trees its active states run now (G158)
};

struct MachineViewState {
    std::string picked;
    std::vector<MachineSource> sources;
    const MachineSource* shown = nullptr; // this frame's (points into sources)
    const fsm::Definition* def = nullptr; // the layout's definition
    editor::MachineLayout layout;
    std::vector<editor::MachineArrow> arrows;
    float layoutLine = 0.0f;
    editor::GraphCanvas canvas;
    bool fitPending = true;
    int fitFrames = 0;
    StateId state = fsm::kNoState; // picked
    int transition = -1;            // picked
    std::vector<uint8_t> active;    // last frame's
    std::map<int, double> flash;    // transition -> when it fired (ImGui time)
    uint64_t taken = 0;
    bool panning = false;
    glm::vec2 pressAt{ 0.0f };
    std::string want; // watchFor: a name to show once it exists
    int wantFrames = 0;
    // A saved machine (animation/<name>.fsm.json) open for editing (task 158-36).
    std::unique_ptr<editor::MachineDoc> doc;
    std::string docPath, docError;
    std::unique_ptr<fsm::StateMachine> docMachine; // the doc built and not started: what the canvas draws
    uint64_t docRevision = ~uint64_t(0);
    char addState[48]{}, addEvent[48]{}, rename[48]{}, anim[64]{};
    int toState = 0;
    StateId renameFor = fsm::kNoState; // the state the rename and animation boxes were filled for
    int eventFor = -2;                 // the transition the event box was filled for
    uint64_t fillRevision = 0;         // the doc revision the boxes were filled at
    // An arrow's condition boxes (task 158-36b), filled for guardFor at guardRevision.
    char gKey[48]{}, gValue[48]{}, gWhen[48]{};
    int gOp = 0; // kGuardOps
    float gAfter = 0.0f;
    bool gInternal = false;
    int guardFor = -2;
    uint64_t guardRevision = ~uint64_t(0);
    char tagKey[32]{}, tagValue[64]{};
    // A state's animation layer and behaviour boxes (G158), filled with the rename box.
    int layerIndex = -1;
    char layerMask[128]{}, behaviour[48]{};
    float layerWeight = 1.0f;
    bool layerAdditive = false;
    // Drag-to-link: a left drag from one box onto another makes an arrow (saved machines only).
    StateId linkFrom = fsm::kNoState;
    bool linking = false;
    glm::vec2 linkPress{ 0.0f };
    StateId linkShowTo = fsm::kNoState; // the picture script's: draws the drag as if the mouse were over this box
};

namespace {

// The condition kinds in the arrow inspector: the key is true, is false, or compares with a value.
const char* const kGuardOps[] = { "is true", "is false", "==", "!=", "<", "<=", ">", ">=" };

glm::vec2 iv(const glm::vec2& v) { return glm::vec2(v.x, v.y); }
glm::vec2 gv(const glm::vec2& v) { return glm::vec2(v.x, v.y); }
glm::vec4 colourVec(ui::Colour c, float alpha = 1.0f) { return gui::toVec4(ui::colour(c, alpha)); }

// A live layer's weight on a machine's model (G158): -1 when it has no player or no such layer yet.
float liveLayerWeight(Application* app, uint64_t model, int index) {
    auto* models = app && model ? app->getModule<ModelModule>() : nullptr;
    AnimPlayer* player = models ? models->findAnimPlayer(static_cast<ModelModule::InstanceId>(model)) : nullptr;
    if (!player || index < 0 || index >= player->layerCount()) return -1.0f;
    return player->layer(index).weight();
}

// The tree a live state runs (G158), 0 for none.
int treeOf(const MachineSource* src, StateId s) {
    if (!src) return 0;
    for (const auto& [state, tree] : src->behaviours)
        if (state == s) return tree;
    return 0;
}

// What a tree last answered, for its colour: Good success, Bad failure, Warn running, Muted not run.
ui::Colour treeColour(ScriptBehavior* bt, int tree) {
    ai::BehaviorTree* t = bt && tree ? bt->tree(tree) : nullptr;
    if (!t) return ui::Colour::Muted;
    switch (t->lastStatus()) {
    case ai::BtStatus::Success: return ui::Colour::Good;
    case ai::BtStatus::Failure: return ui::Colour::Bad;
    case ai::BtStatus::Running: return ui::Colour::Warn;
    }
    return ui::Colour::Muted;
}

// "a:b:c" -> a, b, c (the picture script's steps).
std::vector<std::string> splitOn(const std::string& text, char sep) {
    std::vector<std::string> out(1);
    for (char c : text) {
        if (c == sep) out.emplace_back();
        else out.back() += c;
    }
    return out;
}

// A layer as one short line: "layer 1  spine_01  80%  add".
std::string layerText(const fsm::AnimLayerSpec& l) {
    std::string t = "layer " + std::to_string(l.index);
    for (size_t i = 0; i < l.mask.size(); ++i) t += (i == 0 ? "  " : ", ") + l.mask[i];
    if (l.weight != 1.0f) t += "  " + std::to_string(int(std::lround(l.weight * 100.0f))) + "%";
    if (l.additive) t += "  add";
    return t;
}

std::string lower(std::string s) {
    for (char& c : s) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    return s;
}

ui::Colour arrowColour(const fsm::Transition& t) {
    if (t.op != fsm::Op::Change) return ui::Colour::Magenta;
    switch (editor::transitionKind(t)) {
    case 0: return ui::Colour::Info;
    case 2: return ui::Colour::Teal;
    default: return ui::Colour::Orange;
    }
}

const char* arrowWhy(const fsm::Transition& t) {
    if (t.op == fsm::Op::Push) return "Push: goes there and remembers where it was, for a Go back.";
    if (t.op == fsm::Op::Pop) return "Go back: returns to where the last push left from.";
    switch (editor::transitionKind(t)) {
    case 0: return "Fires when this event is sent (the Send buttons on the right send it).";
    case 2: return "Fires by itself once the state has been active this long.";
    default: return "Fires by itself as soon as its condition holds.";
    }
}

void arrowHead(gui::DrawList dl, glm::vec2 tip, glm::vec2 dir, float size, uint32_t col) {
    const float len = glm::length(dir);
    if (len < 1e-4f) return;
    dir /= len;
    const glm::vec2 side(-dir.y, dir.x);
    dl.addTriangleFilled(iv(tip), iv(tip - dir * size + side * size * 0.5f), iv(tip - dir * size - side * size * 0.5f), col);
}

void dashed(gui::DrawList dl, glm::vec2 a, glm::vec2 b, uint32_t col, float thick, float dash) {
    const float len = glm::length(b - a);
    if (len < 1e-3f) return;
    const glm::vec2 d = (b - a) / len;
    for (const float t : khy::stepsBelow<float>(0.0f, len, dash * 2.0f)) ui::line(dl, iv(a + d * t), iv(a + d * std::min(t + dash, len)), col, thick);
}

} // namespace

MachineViewState& EditorModule::machineView() const {
    if (!m_machineView) m_machineView = std::make_shared<MachineViewState>();
    return *m_machineView;
}

static std::vector<MachineSource> machineSources(Application* app) {
    std::vector<MachineSource> out;
    for (const watch::Machine& w : watch::machines())
        if (w.machine) out.push_back(MachineSource{ "w:" + w.name, w.name, w.machine, w.machine, 0, std::string(), false, 0, {} });
    if (auto* scripts = app ? app->getModule<ScriptModule>() : nullptr) {
        for (const ScriptStateMachine::MachineInfo& m : scripts->stateMachines().machines()) {
            std::string label = m.definition.empty() ? std::string("machine") : m.definition;
            label += " #" + std::to_string(m.id);
            if (!m.source.empty()) label += " (" + std::filesystem::path(m.source).filename().string() + ")";
            out.push_back(MachineSource{ "s:" + std::to_string(m.id), label, m.machine, nullptr, m.id, m.source, false, m.model, m.behaviours });
        }
    }
    return out;
}

// The folder saved machines live in: <game>/animation, or "" when no game is open.
static std::filesystem::path machineFolder(Application* app) {
    auto* scripts = app ? app->getModule<ScriptModule>() : nullptr;
    const std::string game = scripts ? scripts->projectFolder() : std::string();
    return game.empty() ? std::filesystem::path() : std::filesystem::path(game) / "animation";
}

static std::vector<std::filesystem::path> savedMachines(Application* app) {
    std::vector<std::filesystem::path> out;
    const std::filesystem::path dir = machineFolder(app);
    std::error_code ec;
    if (dir.empty() || !std::filesystem::is_directory(dir, ec)) return out;
    for (const auto& e : std::filesystem::directory_iterator(dir, ec))
        if (e.is_regular_file() && e.path().filename().string().size() > 9 && e.path().filename().string().ends_with(".fsm.json")) out.push_back(e.path());
    std::sort(out.begin(), out.end());
    return out;
}

// Makes the doc's machine (what the canvas draws) whenever the doc changed.
static void refreshDoc(MachineViewState& v) {
    if (!v.doc) {
        v.docMachine.reset();
        return;
    }
    if (v.docMachine && v.docRevision == v.doc->revision()) return;
    std::string error;
    if (auto def = v.doc->build(error)) {
        v.docMachine = std::make_unique<fsm::StateMachine>(def);
        v.docRevision = v.doc->revision();
    } else {
        v.docError = error;
    }
}

void EditorModule::watchFor(bool animation, const std::string& name) {
    if (animation) {
        watchForAnimation(name);
        return;
    }
    machineView().want = name;
    machineView().wantFrames = 0;
}

bool EditorModule::showStateMachine(const std::string& name) {
    openView(Workspace::Animation, editor_windows::kMachine);
    MachineViewState& v = machineView();
    v.sources = machineSources(m_app);
    m_showMachine = true;
    m_prefs.showPanel = true;
    focusWindow(kMachine);
    if (name.empty()) return !v.sources.empty();
    const std::string want = lower(name);
    // The same name first ("guard #1" is not "guard #12"), then a part of one.
    for (int pass = 0; pass < 2; ++pass)
        for (const MachineSource& s : v.sources)
            if (pass == 0 ? lower(s.label) == want || lower(s.label).rfind(want + " (", 0) == 0 : lower(s.label).find(want) != std::string::npos) {
                v.picked = s.key;
                v.state = fsm::kNoState;
                v.transition = -1;
                v.fitPending = true;
                return true;
            }
    return false;
}

std::string EditorModule::machineShown() const {
    if (!m_machineView || !m_machineView->shown || !m_machineView->shown->machine) return std::string();
    return m_machineView->shown->label + ": " + m_machineView->shown->machine->activePath();
}

void EditorModule::machinePanel() {
    MachineViewState& v = machineView();
    if (!v.want.empty() && m_openFrames >= 3) { // once the layout has its panels docked
        if (showStateMachine(v.want))
            v.want.clear();
        else if (++v.wantFrames > 600) {
            log::get(name())->warn("State Machine panel: no machine named like '{}' turned up", v.want);
            v.want.clear();
        }
    }
    v.sources = machineSources(m_app);
    refreshDoc(v);
    if (v.doc && v.docMachine) {
        const std::string file = std::filesystem::path(v.docPath).filename().string();
        v.sources.push_back(MachineSource{ "f:" + v.docPath, file + (v.doc->dirty() ? " *" : ""), v.docMachine.get(), nullptr, 0, v.docPath, true, 0, {} });
    }
    v.shown = nullptr;
    for (const MachineSource& s : v.sources)
        if (s.key == v.picked) v.shown = &s;
    if (!v.shown && !v.sources.empty()) {
        v.picked = v.sources.front().key;
        v.shown = &v.sources.front();
        v.state = fsm::kNoState;
        v.transition = -1;
        v.fitPending = true;
    }
    // What fired since last frame (also while the panel is hidden, so the flashes are right when it opens).
    if (v.shown) {
        const fsm::StateMachine& sm = *v.shown->machine;
        const fsm::Definition& def = sm.definition();
        std::vector<uint8_t> now(def.stateCount());
        for (size_t i = 0; i < now.size(); ++i) now[i] = sm.isActive(StateId(i)) ? 1 : 0;
        if (v.def == &def && v.active.size() == now.size() && now != v.active)
            for (int t : editor::transitionsTaken(def, v.active, now)) v.flash[t] = gui::time();
        if (v.def != &def) v.flash.clear();
        v.active = std::move(now);
    }

    if (!m_showMachine) return;
    const std::string title = std::string(ui::utf8(tb::Hierarchy).s) + "  State Machine" + kMachine;
    if (!gui::begin(title.c_str(), &m_showMachine)) {
        gui::end();
        return;
    }
    const float fs = gui::fontSize();
    ui::icon(tb::Hierarchy, ui::colour(ui::Colour::Orange));
    gui::sameLine();
    gui::setNextItemWidth(fs * 15.0f);
    if (gui::beginCombo("##machine", v.shown ? v.shown->label.c_str() : "No state machine")) {
        for (const MachineSource& s : v.sources) {
            if (gui::selectable(s.label.c_str(), s.key == v.picked)) {
                v.picked = s.key;
                v.state = fsm::kNoState;
                v.transition = -1;
                v.fitPending = true;
            }
            ui::itemTip("%s", s.scriptId ? ("Made by " + s.source + " (fsm.create).").c_str() : "Named by the game (khy/LiveWatch.h).");
        }
        // Saved machines: open one to edit it, or start a new one (task 158-36).
        const std::filesystem::path folder = machineFolder(m_app);
        if (!folder.empty()) {
            gui::separator();
            gui::textDisabled("Saved machines (animation/*.fsm.json)");
            for (const std::filesystem::path& f : savedMachines(m_app)) {
                const std::string label = f.filename().string();
                if (v.doc && v.docPath == f.string()) continue; // already in the list above
                if (gui::selectable(label.c_str(), false)) {
                    if (v.doc && v.doc->dirty()) {
                        v.docError = "Save or revert " + std::filesystem::path(v.docPath).filename().string() + " before opening another.";
                    } else {
                        auto d = std::make_unique<editor::MachineDoc>();
                        std::string error;
                        if (editor::MachineDoc::load(f.string(), *d, error)) {
                            v.doc = std::move(d);
                            v.docPath = f.string();
                            v.docMachine.reset();
                            v.docError.clear();
                            v.picked = "f:" + v.docPath;
                            v.state = fsm::kNoState;
                            v.transition = -1;
                            v.fitPending = true;
                        } else {
                            v.docError = label + ": " + error;
                            log::get(name())->warn("State machine {}", v.docError);
                        }
                    }
                }
                ui::itemTip("%s", "Opens this saved machine for editing.");
            }
            if (gui::selectable("New machine", false)) {
                if (v.doc && v.doc->dirty()) {
                    v.docError = "Save or revert " + std::filesystem::path(v.docPath).filename().string() + " before starting another.";
                } else {
                    std::filesystem::path path = folder / "machine.fsm.json";
                    for (int n = 2; std::filesystem::exists(path) && n < 1000; ++n) path = folder / ("machine" + std::to_string(n) + ".fsm.json");
                    const std::string stem = path.filename().string().substr(0, path.filename().string().size() - 9);
                    v.doc = std::make_unique<editor::MachineDoc>(editor::MachineDoc::blank(stem));
                    v.doc->setName(stem); // counts as a change: it is not on disk yet
                    v.docPath = path.string();
                    v.docMachine.reset();
                    v.docError.clear();
                    v.picked = "f:" + v.docPath;
                    v.state = fsm::kNoState;
                    v.transition = -1;
                    v.fitPending = true;
                }
            }
            ui::itemTip("%s", "Starts a new machine with one state, saved in the game's animation folder when you press Save.");
        }
        if (v.sources.empty()) gui::textDisabled("No state machines run now.");
        gui::endCombo();
    }
    ui::explain("Machine", "Which state machine to show: one a script made with fsm.create, or one the game named.");
    if (v.shown) {
        const fsm::StateMachine& sm = *v.shown->machine;
        gui::sameLine();
        ui::icon(tb::PlayerTrackNext, ui::colour(ui::Colour::Good));
        gui::sameLine();
        const std::string path = sm.activePath();
        gui::textColored(colourVec(ui::Colour::Good), "%s", path.empty() ? "(not started)" : path.c_str());
        ui::explain("Where it is", "The active state(s), outer first; parallel regions are joined with a comma.");
        gui::sameLine();
        const std::vector<StateId> leaves = sm.activeLeaves();
        gui::textColored(colourVec(ui::Colour::Muted), "%.1f s, %llu changes%s", leaves.empty() ? 0.0 : double(sm.timeIn(leaves.front())),
                           static_cast<unsigned long long>(sm.transitionsTaken()), sm.stackDepth() ? ", pushed" : "");
        ui::explain("Time and changes", "Seconds in the (first) active state, and how many transitions it has taken since it started.");
    }
    gui::sameLine(ui::contentRight() - gui::frameHeight() * 2.0f - gui::style().itemSpacing.x);
    if (ui::iconButton(tb::Minimize, "##fit", "Fit", "Fits the whole machine in the view.", "F")) v.fitPending = true;
    gui::sameLine();
    bool tall = m_tallPanel;
    if (ui::toggle(tall ? tb::Minimize : tb::Maximize, "##tall", &tall, "Taller panel",
                   "Makes the bottom panel about half the window (the scene view shrinks above it); again to put it back.")) setTallPanel(tall);
    if (!v.shown) {
        gui::dummy(glm::vec2(0, fs * 0.5f));
        ui::emptyState(tb::Hierarchy, "No state machine yet",
                       "A state machine switches a character between states, like idle, patrol and attack, by rules you set. A script "
                       "makes one with fsm.create (the guard_states recipe does); while the game runs, its states light up here.");
        showMeHow("fsm.create");
        gui::end();
        return;
    }
    const float sideW = std::max(fs * 15.0f, gui::contentRegionAvail().x * 0.22f);
    const float h = gui::contentRegionAvail().y;
    gui::beginChild("##fsmcanvas", glm::vec2(gui::contentRegionAvail().x - sideW - gui::style().itemSpacing.x, h), gui::ChildFlags::None,
                      gui::WindowFlags::NoScrollbar | gui::WindowFlags::NoScrollWithMouse);
    machineCanvas(gui::contentRegionAvail().x);
    gui::endChild();
    gui::sameLine();
    gui::beginChild("##fsmside", glm::vec2(0, h));
    machineSide();
    gui::endChild();
    // Keys while the panel has focus, for a saved machine being edited: Ctrl+Z, Ctrl+Y (or Ctrl+Shift+Z) and Ctrl+S act on
    // the machine, not on the scene (the panel's routes win over the editor's global ones, as a focused graph editor's
    // keys do). The pass of 2026-11-29 found Ctrl+Z undoing the scene while a state just added stayed.
    if (v.doc && !gui::wantTextInput()) {
        editor::MachineDoc& doc = *v.doc;
        if (gui::isWindowFocused(gui::FocusedFlags::RootAndChildWindows)) claimEditKeys(EditKeys::All);
        if (gui::shortcut(khy::Key::Z, gui::Mod::Ctrl, false) && doc.canUndo()) doc.undo();
        if ((gui::shortcut(khy::Key::Y, gui::Mod::Ctrl, false) || gui::shortcut(khy::Key::Z, gui::Mod::Ctrl | gui::Mod::Shift, false)) && doc.canRedo())
            doc.redo();
        if (gui::shortcut(khy::Key::S, gui::Mod::Ctrl, false)) {
            machineSave(nullptr);
        }
    }
    gui::end();
}

void EditorModule::machineCanvas(float) {
    MachineViewState& v = machineView();
    const fsm::StateMachine& sm = *v.shown->machine;
    const fsm::Definition& def = sm.definition();
    gui::DrawList dl = gui::windowDrawList();
    const float fs = gui::fontSize();
    const glm::vec2 origin = gv(gui::cursorScreenPos());
    const glm::vec2 size = gv(gui::contentRegionAvail());
    if (size.x < 8.0f || size.y < 8.0f) return;
    if (v.def != &def || v.layoutLine != fs) {
        v.layout = editor::layoutMachine(def, [](const std::string& s) { return gui::calcTextSize(s.c_str()).x; }, fs);
        v.arrows = editor::machineArrows(def, v.layout);
        v.def = &def;
        v.layoutLine = fs;
        v.fitPending = true;
    }
    gui::invisibleButton("##area", iv(size), gui::ButtonFlags::MouseButtonLeft | gui::ButtonFlags::MouseButtonRight | gui::ButtonFlags::MouseButtonMiddle);
    const bool hovered = gui::isItemHovered();
    const bool focused = gui::isWindowFocused(gui::FocusedFlags::ChildWindows);
    editor::GraphCanvas& cv = v.canvas;
    if (v.fitPending) {
        if (++v.fitFrames >= 3) {
            v.fitPending = false;
            v.fitFrames = 0;
        }
        // The boxes, and room right of them for a Go back arrow's or a self loop's label.
        float right = 0.0f;
        for (const editor::MachineArrow& a : v.arrows)
            if (a.shape != editor::MachineArrow::Shape::Line)
                right = std::max(right, a.label.x + gui::calcTextSize(editor::transitionLabel(def, def.transitions()[size_t(a.transition)]).c_str()).x + fs * 3.5f);
        cv.fit(glm::vec2(-fs * 1.2f), glm::vec2(std::max(v.layout.size.x, right), v.layout.size.y) + glm::vec2(fs * 0.8f), size);
        cv.zoom = std::min(cv.zoom, 1.25f);
    }
    const glm::vec2 mouse = gv(gui::mousePos());
    const glm::vec2 mc = cv.toCanvas(mouse, origin);
    const float z = cv.zoom;
    if (hovered && gui::mouseWheel() != 0.0f) cv.zoomAround(gui::mouseWheel(), mouse, origin);
    // Hover: an arrow first (they cross boxes), then the deepest box.
    int hoverArrow = -1;
    if (hovered) {
        float best = fs * 0.45f / z;
        for (size_t i = 0; i < v.arrows.size(); ++i) {
            const float d = editor::arrowDistance(v.arrows[i], mc);
            if (d < best) {
                best = d;
                hoverArrow = int(i);
            }
        }
    }
    const StateId hoverState = hovered && hoverArrow < 0 ? editor::stateAt(v.layout, def, mc) : fsm::kNoState;
    // The mouse: left picks (double-click goes there), right or middle drag pans, a right click opens a menu.
    auto goTo = [&](StateId s) {
        if (s <= fsm::kRoot) return;
        std::string error;
        bool ok = true;
        if (v.shown->scriptId) {
            if (auto* scripts = m_app->getModule<ScriptModule>()) ok = scripts->stateMachines().go(v.shown->scriptId, def.state(s).name, &error);
        } else if (v.shown->own) {
            ok = v.shown->own->go(s);
        }
        if (ok)
            log::get(name())->info("State machine {}: went to {}", v.shown->label, def.state(s).path);
        else
            log::get(name())->warn("State machine {}: could not go to {}: {}", v.shown->label, def.state(s).path, error);
    };
    if (hovered && gui::isMouseClicked(khy::MouseButton::Left)) {
        if (hoverArrow >= 0) {
            v.transition = v.arrows[size_t(hoverArrow)].transition;
            v.state = fsm::kNoState;
        } else {
            v.state = hoverState > fsm::kRoot ? hoverState : fsm::kNoState;
            v.transition = -1;
            if (v.state != fsm::kNoState && gui::isMouseDoubleClicked(khy::MouseButton::Left)) goTo(v.state);
            if (v.shown->doc && v.doc && v.state != fsm::kNoState) {
                v.linkFrom = v.state;
                v.linkPress = mouse;
            }
        }
        if (v.state != fsm::kNoState || v.transition >= 0) {
            m_inspectorFor = InspectorFor::Machine;
            m_inspectorSceneLabel = selectedLabel();
        }
    }
    // A saved machine: dragging from a box onto another adds an arrow between them (MachineDoc::link) and picks it.
    if (v.linkFrom != fsm::kNoState && v.linkShowTo == fsm::kNoState) {
        if (gui::isMouseDown(khy::MouseButton::Left)) {
            if (glm::length(mouse - v.linkPress) > 6.0f) v.linking = true;
        } else {
            const StateId target = editor::stateAt(v.layout, def, mc);
            if (v.linking && v.doc && size_t(v.linkFrom) < def.stateCount()) {
                if (target > fsm::kRoot && target != v.linkFrom) {
                    size_t at = 0;
                    v.docError = v.doc->link(def.state(v.linkFrom).name, def.state(target).name, &at);
                    if (v.docError.empty()) {
                        v.transition = int(at);
                        v.state = fsm::kNoState;
                        log::get(name())->info("State machine: new arrow {} -> {}", def.state(v.linkFrom).name, def.state(target).name);
                    } else {
                        log::get(name())->warn("State machine: {}", v.docError);
                    }
                }
            }
            v.linkFrom = fsm::kNoState;
            v.linking = false;
        }
    }
    for (khy::MouseButton b : { khy::MouseButton::Right, khy::MouseButton::Middle })
        if (hovered && gui::isMouseClicked(b)) {
            v.panning = true;
            v.pressAt = mouse;
        }
    if (v.panning) {
        if (gui::isMouseDown(khy::MouseButton::Right) || gui::isMouseDown(khy::MouseButton::Middle))
            cv.pan += gv(gui::mouseDelta()) / z;
        else {
            if (glm::length(mouse - v.pressAt) < 4.0f && hoverState > fsm::kRoot) {
                v.state = hoverState;
                v.transition = -1;
                gui::openPopup("##statemenu");
            }
            v.panning = false;
        }
    }
    if (hovered || focused) claimFrameKey();
    if ((hovered || focused) && !gui::wantTextInput() && gui::isKeyPressed(khy::Key::F, false)) v.fitPending = true;
    if (gui::beginPopup("##statemenu")) {
        if (v.state > fsm::kRoot) {
            gui::textColored(colourVec(ui::Colour::Mist), "%s", def.state(v.state).path.c_str());
            gui::separator();
            if (ui::menuItem(tb::ArrowDownToArc, "Go to this state", "double-click", false,
                             "Puts the machine in this state now, from wherever it is (fsm.go). Its enter and exit functions run.")) goTo(v.state);
            if (v.shown->own && ui::menuItem(tb::CircleArrowUp, "Push this state", nullptr, false, "Goes there and remembers where it was, for Go back."))
                v.shown->own->pushState(v.state);
        }
        gui::endPopup();
    }

    // ---- drawing
    dl.pushClipRect(iv(origin), iv(origin + size), true);
    dl.addRectFilled(iv(origin), iv(origin + size), ui::colour(ui::Colour::Night));
    // A dot grid, so panning shows.
    {
        const float step = fs * 2.0f * z;
        if (step > 6.0f) {
            const glm::vec2 first = cv.toScreen(glm::floor(cv.toCanvas(origin, origin) / (fs * 2.0f)) * (fs * 2.0f), origin);
            for (const float x : khy::stepsBelow<float>(first.x, origin.x + size.x, step))
                for (const float y : khy::stepsBelow<float>(first.y, origin.y + size.y, step)) dl.addRectFilled(glm::vec2(x, y), glm::vec2(x + 1.5f, y + 1.5f), ui::colour(ui::Colour::Slate, 0.35f));
        }
    }
    auto S = [&](glm::vec2 p) { return cv.toScreen(p, origin); };
    const double now = gui::time();
    const float thin = std::max(1.0f, 1.4f * z);
    auto initialMark = [&](const editor::StateBox& ib) {
        const glm::vec2 tip = S(ib.pos + glm::vec2(fs * 0.15f, fs * 0.15f));
        const glm::vec2 dot = S(ib.pos - glm::vec2(fs * 0.75f, fs * 0.75f));
        dl.addCircleFilled(iv(dot), std::max(2.5f, fs * 0.25f * z), ui::colour(ui::Colour::Mist));
        ui::line(dl, iv(dot), iv(tip), ui::colour(ui::Colour::Mist), thin);
        arrowHead(dl, tip, tip - dot, fs * 0.4f * z, ui::colour(ui::Colour::Mist));
    };
    // Boxes, parents first (depth order: a state's index comes after its parent's).
    std::vector<StateId> order;
    for (size_t i = 1; i < def.stateCount(); ++i) order.push_back(StateId(i));
    std::stable_sort(order.begin(), order.end(), [&](StateId a, StateId b) { return def.state(a).depth < def.state(b).depth; });
    for (StateId s : order) {
        const fsm::State& st = def.state(s);
        const editor::StateBox& b = v.layout.boxes[size_t(s)];
        const glm::vec2 lo = S(b.pos), hi = S(b.pos + b.size);
        const bool on = sm.isActive(s);
        const bool leaf = st.children.empty();
        const float r = fs * 0.35f * z;
        uint32_t fill = leaf ? ui::colour(ui::Colour::Panel) : ui::colour(ui::Colour::Plum, 0.85f);
        if (on && leaf) fill = ui::colour(ui::Colour::Good, 0.22f);
        dl.addRectFilled(iv(lo), iv(hi), fill, r);
        if (!leaf) {
            const glm::vec2 bandHi = S(b.pos + glm::vec2(b.size.x, b.header));
            dl.addRectFilled(iv(lo), glm::vec2(hi.x, bandHi.y), ui::colour(on ? ui::Colour::Good : ui::Colour::Violet, on ? 0.28f : 0.7f), r,
                              gui::DrawFlags::RoundTop);
        }
        ui::Colour border = on ? ui::Colour::Good : ui::Colour::Slate;
        float bw = on ? 2.0f * std::max(1.0f, z) : thin;
        if (s == hoverState) border = ui::Colour::Lilac;
        if (s == v.state) {
            border = ui::Colour::Orange;
            bw = 2.5f * std::max(1.0f, z);
        }
        dl.addRect(iv(lo), iv(hi), ui::colour(border), r, bw);
        // Its title (in the band for a compound or parallel state), with what kind it is.
        if (z > 0.3f) {
            const ui::Icon icon = st.kind == fsm::Kind::Parallel ? tb::LayoutRows : leaf ? tbf::Point : tb::Hierarchy;
            const glm::vec2 at = lo + glm::vec2(fs * 0.45f, fs * 0.25f) * z;
            const float textScale = std::min(z, 1.6f);
            gui::Font* font = gui::font();
            const uint32_t iconCol = ui::colour(on ? ui::Colour::Good : leaf ? ui::Colour::Slate : ui::Colour::Lilac);
            // The icon in its own set's font: a filled icon is not in the text font (it drew as "?").
            gui::Font* iconFont = ui::fontFor(icon.set);
            dl.addText(iconFont ? iconFont : font, fs * textScale, iv(at), ui::iconColour(iconCol), ui::utf8(icon).s);
            dl.addText(font, fs * textScale, iv(at + glm::vec2(fs * 1.25f * textScale, 0.0f)), ui::colour(on ? ui::Colour::Mist : ui::Colour::Lilac), st.name.c_str());
            // History: H (shallow) or H* (deep) on the band's right.
            if (st.history != fsm::History::None) {
                const char* hs = st.history == fsm::History::Deep ? "H*" : "H";
                dl.addText(font, fs * textScale, glm::vec2(hi.x - fs * 1.6f * textScale, at.y), ui::colour(ui::Colour::Cyan), hs);
            }
            // G158: the animation layer it plays on (a badge, and the live weight as a bar under it) and the
            // behaviour tree it runs (coloured by what the tree last answered while it runs).
            {
                const float small = fs * 0.8f * textScale;
                glm::vec2 badge = leaf ? at + glm::vec2(0.0f, fs * 2.25f * textScale) : glm::vec2(at.x, S(b.pos + glm::vec2(0.0f, b.header)).y + fs * 0.2f * z);
                if (st.layer.index >= 0) {
                    const std::string lt = std::string(ui::utf8(tb::Stack2).s) + " " + layerText(st.layer);
                    dl.addText(font, small, iv(badge), ui::colour(ui::Colour::Periwinkle), lt.c_str());
                    const float w = v.shown ? liveLayerWeight(m_app, v.shown->model, st.layer.index) : -1.0f;
                    if (w >= 0.0f) {
                        const float barW = fs * 5.0f * textScale, barH = std::max(2.0f, fs * 0.18f * z);
                        const glm::vec2 b0 = badge + glm::vec2(0.0f, small + 1.0f);
                        dl.addRectFilled(iv(b0), iv(b0 + glm::vec2(barW, barH)), ui::colour(ui::Colour::Slate, 0.6f));
                        dl.addRectFilled(iv(b0), iv(b0 + glm::vec2(barW * std::clamp(w, 0.0f, 1.0f), barH)), ui::colour(ui::Colour::Periwinkle));
                        badge.y += barH + 2.0f;
                    }
                    badge.y += small + 1.0f;
                }
                if (!st.behaviour.empty()) {
                    const int tree = treeOf(v.shown, s);
                    const ui::Colour bc = tree ? treeColour(scriptBehaviors(), tree) : ui::Colour::Muted;
                    std::string bt = std::string(ui::utf8(tb::BinaryTree).s) + " " + st.behaviour;
                    if (tree) {
                        ai::BehaviorTree* t = scriptBehaviors() ? scriptBehaviors()->tree(tree) : nullptr;
                        if (t) bt += std::string("  ") + ai::btStatusName(t->lastStatus());
                    }
                    dl.addText(font, small, iv(badge), ui::colour(bc), bt.c_str());
                }
            }
            if (leaf) {
                // The second line: its clip, or how long it has been active.
                const glm::vec2 l2 = at + glm::vec2(0.0f, fs * 1.15f * textScale);
                if (on) {
                    char t[32];
                    std::snprintf(t, sizeof t, "%.1f s", double(sm.timeIn(s)));
                    dl.addText(font, fs * 0.85f * textScale, iv(l2), ui::colour(ui::Colour::Good), t);
                    if (!st.anim.empty()) {
                        const float tw = gui::calcTextSize(t).x * 0.85f * textScale;
                        dl.addText(font, fs * 0.85f * textScale, iv(l2 + glm::vec2(tw + fs * 0.6f * textScale, 0.0f)), ui::colour(ui::Colour::Muted),
                                    (std::string(ui::utf8(tb::PlayerPlay).s) + " " + st.anim).c_str());
                    }
                } else if (!st.anim.empty()) {
                    dl.addText(font, fs * 0.85f * textScale, iv(l2), ui::colour(ui::Colour::Muted), (std::string(ui::utf8(tb::PlayerPlay).s) + " " + st.anim).c_str());
                }
            }
        }
        // Parallel regions: dashed lines between them.
        if (st.kind == fsm::Kind::Parallel)
            for (size_t c = 1; c < st.children.size(); ++c) {
                const editor::StateBox& prev = v.layout.boxes[size_t(st.children[c - 1])];
                const editor::StateBox& next = v.layout.boxes[size_t(st.children[c])];
                const float x = (prev.pos.x + prev.size.x + next.pos.x) * 0.5f;
                dashed(dl, S(glm::vec2(x, b.pos.y + b.header + fs * 0.3f)), S(glm::vec2(x, b.pos.y + b.size.y - fs * 0.3f)), ui::colour(ui::Colour::Lilac, 0.7f),
                       thin, fs * 0.4f * z);
            }
        // The initial child: a dot with a short arrow into its top left corner.
        if (!leaf && st.kind == fsm::Kind::Compound && st.initial != fsm::kNoState) initialMark(v.layout.boxes[size_t(st.initial)]);
    }
    // The top level's first state: the same mark.
    if (def.stateCount() > 1 && def.state(fsm::kRoot).initial != fsm::kNoState) initialMark(v.layout.boxes[size_t(def.state(fsm::kRoot).initial)]);
    // Arrows, then their labels on top.
    struct Label {
        glm::vec2 at;
        std::string text;
        uint32_t col;
        bool centre;
    };
    std::vector<Label> labels;
    for (size_t i = 0; i < v.arrows.size(); ++i) {
        const editor::MachineArrow& a = v.arrows[i];
        const fsm::Transition& t = def.transitions()[size_t(a.transition)];
        const bool armed = t.from == fsm::kRoot || sm.isActive(t.from);
        const auto f = v.flash.find(a.transition);
        const float glow = f == v.flash.end() ? 0.0f : std::max(0.0f, 1.0f - float(now - f->second) / 0.9f);
        ui::Colour c = arrowColour(t);
        float alpha = armed ? 1.0f : 0.45f;
        float w = thin * (armed ? 1.3f : 1.0f);
        if (int(i) == hoverArrow || a.transition == v.transition) {
            c = a.transition == v.transition ? ui::Colour::Orange : ui::Colour::Lilac;
            alpha = 1.0f;
            w = thin * 2.0f;
        }
        uint32_t col = ui::colour(c, alpha);
        if (glow > 0.0f) {
            col = ui::colour(ui::Colour::Good);
            w = thin * (1.5f + 2.5f * glow);
        }
        const glm::vec2 A = S(a.a), B = S(a.b);
        const float head = std::max(6.0f, fs * 0.5f * z);
        if (a.shape == editor::MachineArrow::Shape::Self) {
            glm::vec2 c1, c2;
            editor::selfLoopControls(a, c1, c2);
            dl.addBezierCubic(iv(A), iv(S(c1)), iv(S(c2)), iv(B), col, w);
            arrowHead(dl, B, B - S(c2), head, col);
        } else if (a.shape == editor::MachineArrow::Shape::Pop) {
            dashed(dl, A, B - glm::vec2(head * 0.6f, 0.0f), col, w, fs * 0.3f * z);
            arrowHead(dl, B, B - A, head, col);
        } else if (glm::length(a.bend) > 0.0f) {
            const glm::vec2 C = S(editor::bendControl(a));
            dl.addBezierQuadratic(iv(A), iv(C), iv(B), col, w);
            arrowHead(dl, B, B - C, head, col);
        } else {
            ui::line(dl, iv(A), iv(B - glm::normalize(B - A + glm::vec2(1e-5f)) * head * 0.6f), col, w);
            arrowHead(dl, B, B - A, head, col);
            if (a.shape == editor::MachineArrow::Shape::Anywhere) dl.addText(iv(A - glm::vec2(fs * 0.3f, fs * 1.0f) ), col, "*");
        }
        if (z > 0.3f || int(i) == hoverArrow) {
            std::string text = editor::transitionLabel(def, t);
            if (t.op == fsm::Op::Push) text = "push: " + text;
            if (t.op == fsm::Op::Pop) text = "back: " + text;
            labels.push_back(Label{ S(a.label), text, glow > 0.0f ? ui::colour(ui::Colour::Good) : ui::colour(c, std::max(alpha, 0.7f)),
                                    a.shape == editor::MachineArrow::Shape::Line });
        }
    }
    const float labelScale = std::min(z, 1.6f);
    for (const Label& l : labels) {
        const glm::vec2 full = gui::calcTextSize(l.text.c_str());
        const glm::vec2 ts(full.x * labelScale, full.y * labelScale);
        const glm::vec2 at = l.centre ? l.at - glm::vec2(ts.x, ts.y) * 0.5f : l.at - glm::vec2(0.0f, ts.y * 0.5f);
        dl.addRectFilled(iv(at - glm::vec2(4.0f, 1.0f)), iv(at + glm::vec2(ts.x + 4.0f, ts.y + 1.0f)), ui::colour(ui::Colour::Night, 0.88f), 4.0f);
        dl.addText(gui::font(), fs * labelScale, iv(at), l.col, l.text.c_str());
    }
    // A legend in the corner.
    {
        const char* keys[] = { "event", "condition", "time", "push / back" };
        const ui::Colour cols[] = { ui::Colour::Info, ui::Colour::Orange, ui::Colour::Teal, ui::Colour::Magenta };
        glm::vec2 at = origin + glm::vec2(fs * 0.6f, size.y - fs * 1.5f);
        for (int i = 0; i < 4; ++i) {
            ui::line(dl, iv(at + glm::vec2(0.0f, fs * 0.5f)), iv(at + glm::vec2(fs * 1.2f, fs * 0.5f)), ui::colour(cols[i]), 2.0f);
            dl.addText(iv(at + glm::vec2(fs * 1.5f, 0.0f)), ui::colour(ui::Colour::Muted), keys[i]);
            at.x += fs * 1.9f + gui::calcTextSize(keys[i]).x;
        }
    }
    // The arrow being dragged out of a box.
    if ((v.linking || v.linkShowTo != fsm::kNoState) && v.layout.box(v.linkFrom)) {
        const editor::StateBox& fb = *v.layout.box(v.linkFrom);
        const StateId over = v.linkShowTo != fsm::kNoState ? v.linkShowTo : editor::stateAt(v.layout, def, mc);
        const editor::StateBox* tb = over > fsm::kRoot && over != v.linkFrom ? v.layout.box(over) : nullptr;
        const glm::vec2 a = S(fb.pos + fb.size * 0.5f);
        const glm::vec2 b = v.linkShowTo != fsm::kNoState && tb ? S(tb->pos + tb->size * 0.5f) : mouse;
        const uint32_t col = ui::colour(tb ? ui::Colour::Good : ui::Colour::Orange);
        if (tb) dl.addRect(iv(S(tb->pos) - glm::vec2(3.0f)), iv(S(tb->pos + tb->size) + glm::vec2(3.0f)), col, fs * 0.4f * z, 2.5f);
        ui::line(dl, iv(a), iv(b), col, 2.5f);
        if (glm::length(b - a) > 1.0f) arrowHead(dl, b, b - a, fs * 0.55f, col);
        const std::string hint = tb ? "new arrow to " + def.state(over).name : std::string("drop on another state");
        const glm::vec2 ts = gui::calcTextSize(hint.c_str());
        const glm::vec2 at = b + glm::vec2(fs * 0.8f, -fs * 1.4f);
        dl.addRectFilled(iv(at - glm::vec2(4.0f, 2.0f)), iv(at + ts + glm::vec2(4.0f, 2.0f)), ui::colour(ui::Colour::Night, 0.9f), 4.0f);
        dl.addText(iv(at), col, hint.c_str());
    }
    dl.popClipRect();
    // Tooltips.
    if (hoverArrow >= 0 && !v.panning && !v.linking) {
        const fsm::Transition& t = def.transitions()[size_t(v.arrows[size_t(hoverArrow)].transition)];
        const std::string from = t.from == fsm::kRoot ? std::string("any state") : def.state(t.from).path;
        const std::string to = t.op == fsm::Op::Pop || t.to == fsm::kNoState ? std::string("where it was") : def.state(t.to).path;
        gui::beginTooltip();
        gui::textColored(colourVec(arrowColour(t)), "%s", editor::transitionLabel(def, t).c_str());
        gui::text("%s  to  %s", from.c_str(), to.c_str());
        gui::pushTextWrapPos(fs * 22.0f);
        gui::textDisabled("%s Click to see it in the inspector.", arrowWhy(t));
        gui::popTextWrapPos();
        gui::endTooltip();
    } else if (hoverState > fsm::kRoot && !v.panning && !v.linking && gui::isItemHovered(gui::HoveredFlags::DelayShort)) {
        const fsm::State& st = def.state(hoverState);
        gui::beginTooltip();
        gui::textColored(colourVec(sm.isActive(hoverState) ? ui::Colour::Good : ui::Colour::Mist), "%s", st.path.c_str());
        gui::textDisabled("%s%s", fsm::kindName(st.kind), sm.isActive(hoverState) ? ", active" : "");
        if (sm.isActive(hoverState)) gui::text("Active for %.1f s", double(sm.timeIn(hoverState)));
        if (!st.anim.empty()) gui::text("Plays %s", st.anim.c_str());
        if (st.layer.index >= 0) {
            const float w = liveLayerWeight(m_app, v.shown->model, st.layer.index);
            if (w >= 0.0f) gui::text("On %s, weight now %.0f%%", layerText(st.layer).c_str(), double(w * 100.0f));
            else gui::text("On %s", layerText(st.layer).c_str());
        } else if (def.layered()) {
            const StateId ls = def.layerState(hoverState);
            gui::textDisabled("Plays on %s", ls == fsm::kNoState ? "layer 0 (no region sets one)" : (def.state(ls).name + "'s " + layerText(def.state(ls).layer)).c_str());
        }
        if (!st.behaviour.empty()) {
            const int tree = treeOf(v.shown, hoverState);
            ai::BehaviorTree* t = tree && scriptBehaviors() ? scriptBehaviors()->tree(tree) : nullptr;
            if (t) gui::text("Runs behaviour %s (tree %d): %s", st.behaviour.c_str(), tree, ai::btStatusName(t->lastStatus()));
            else gui::text("Runs behaviour %s while active", st.behaviour.c_str());
        }
        gui::textDisabled("%s", v.shown->doc ? "Click: the inspector. Drag onto another state: a new arrow." : "Click: the inspector. Double-click: go there.");
        gui::endTooltip();
    }
}

void EditorModule::machineSide() {
    MachineViewState& v = machineView();
    const fsm::StateMachine& sm = *v.shown->machine;
    const fsm::Definition& def = sm.definition();
    if (v.shown->doc && v.doc) {
        machineDocSide();
        return;
    }
    ui::heading(tb::Send, "Send an event");
    if (def.eventCount() == 0) gui::textDisabled("It listens to no events.");
    // One button per event; the ones an active state listens to are lit.
    for (size_t e = 0; e < def.eventCount(); ++e) {
        bool listened = false;
        for (const fsm::Transition& t : def.transitions())
            if (t.event == int(e) && (t.from == fsm::kRoot || sm.isActive(t.from))) listened = true;
        const std::string& ev = def.eventName(int(e));
        ui::pushIconTint(ui::colour(listened ? ui::Colour::Info : ui::Colour::Slate));
        gui::pushId(int(e));
        const float w = gui::calcTextSize(ev.c_str()).x + gui::fontSize() * 2.6f;
        if (gui::contentRegionAvail().x < w && e > 0) gui::newLine();
        if (ui::button(tb::Send, ev.c_str(), listened ? "Sends this event: an active state listens to it, so the machine changes state."
                                                        : "Sends this event. No active state listens to it now, so nothing happens yet.")) {
            bool taken = false;
            std::string error;
            if (v.shown->scriptId) {
                if (auto* scripts = m_app->getModule<ScriptModule>()) scripts->stateMachines().send(v.shown->scriptId, ev, &taken, &error);
            } else if (v.shown->own) {
                taken = v.shown->own->send(ev);
            }
            log::get(name())->info("State machine {}: sent \"{}\" ({}){}", v.shown->label, ev, taken ? "taken" : "nothing listened",
                                   error.empty() ? "" : ": " + error);
        }
        gui::popId();
        ui::popIconTint();
        gui::sameLine();
    }
    gui::newLine();
    gui::dummy(glm::vec2(0, gui::fontSize() * 0.3f));
    ui::heading(tb::Variable, "Blackboard");
    const std::vector<std::string> keys = sm.blackboard().keys();
    if (keys.empty()) gui::textDisabled("Empty: no values set (fsm.set).");
    if (!keys.empty() && gui::beginTable("##board", 2, gui::TableFlags::SizingStretchProp | gui::TableFlags::RowBg)) {
        for (const std::string& k : keys) {
            gui::tableNextRow();
            gui::tableSetColumnIndex(0);
            gui::textUnformatted(k.c_str());
            gui::tableSetColumnIndex(1);
            if (const auto* val = sm.blackboard().find(k)) gui::textColored(colourVec(ui::Colour::Lime), "%s", ai::Blackboard::text(*val).c_str());
        }
        gui::endTable();
    }
    // G158: the animation layers its states play on, with their weight on the model now.
    if (def.layered()) {
        gui::dummy(glm::vec2(0, gui::fontSize() * 0.3f));
        ui::heading(tb::Stack2, "Animation layers");
        for (size_t i = 1; i < def.stateCount(); ++i) {
            const fsm::State& st = def.state(StateId(i));
            if (st.layer.index < 0) continue;
            const float w = liveLayerWeight(m_app, v.shown->model, st.layer.index);
            gui::textColored(colourVec(sm.isActive(StateId(i)) ? ui::Colour::Good : ui::Colour::Muted), "%s", st.name.c_str());
            gui::sameLine();
            gui::textUnformatted(layerText(st.layer).c_str());
            if (w >= 0.0f) {
                char t[32];
                std::snprintf(t, sizeof t, "%.0f%%", double(w * 100.0f));
                gui::progressBar(w, glm::vec2(-1.0f, gui::fontSize() * 0.6f), t);
                ui::itemTip("%s", "The layer's weight on the model now (fading in and out as its states change).");
            } else {
                gui::textDisabled("%s", v.shown->model ? "Not on the model yet." : "The machine has no model (fsm.create's model option).");
            }
        }
    }
    // G158: the behaviour trees its active states run, coloured by their last answer; Open shows one in the Behaviour panel.
    bool anyBehaviour = false;
    for (size_t i = 1; i < def.stateCount(); ++i) anyBehaviour = anyBehaviour || !def.state(StateId(i)).behaviour.empty();
    if (anyBehaviour) {
        gui::dummy(glm::vec2(0, gui::fontSize() * 0.3f));
        ui::heading(tb::BinaryTree, "Behaviours");
        for (size_t i = 1; i < def.stateCount(); ++i) {
            const fsm::State& st = def.state(StateId(i));
            if (st.behaviour.empty()) continue;
            const int tree = treeOf(v.shown, StateId(i));
            gui::pushId(int(i));
            gui::textColored(colourVec(tree ? treeColour(scriptBehaviors(), tree) : ui::Colour::Muted), "%s", st.name.c_str());
            gui::sameLine();
            ai::BehaviorTree* t = tree && scriptBehaviors() ? scriptBehaviors()->tree(tree) : nullptr;
            if (t) {
                gui::text("runs %s: %s", st.behaviour.c_str(), ai::btStatusName(t->lastStatus()));
                gui::sameLine();
                if (ui::button(tb::ExternalLink, "Open", "Shows this tree live in the Behaviour panel (pause, step, blackboard).")) {
                    m_btId = tree;
                    m_btFitted = false;
                    showBehaviour();
                }
            } else {
                gui::textDisabled("%s, when it is active", st.behaviour.c_str());
            }
            gui::popId();
        }
    }
}



// ---- Editing a saved machine (task 158-36) -------------------------------------------------------------------------

// KHY_EDITOR_MACHINE_DOC=<file.fsm.json> and KHY_EDITOR_MACHINE_STEP=new,add,kid,transition,arrow,arrow:A>event>B,rename,anim,pick,save (quote the value: > is a shell
// redirection; open loads the file as it is instead of new, show:<name> picks a running machine, layer:<state>:<index>:<bone>,
// behaviour:<state>:<tree> and pick:<state> are G158's): opens the State Machine panel on a new saved machine and does those edits, one every 10 frames, for the pictures of task 158-36.
// 158-36b adds guard (a health < 30 condition on the second arrow), tag (Patrol ui=hud), drag and drop (an arrow from Rest
// to Defend, drawn mid-drag, then made) and arrow (picks the second arrow).
void EditorModule::machineDocStep(MachineViewState& v) {
    const char* file = dev::env("KHY_EDITOR_MACHINE_DOC");
    const char* steps = dev::env("KHY_EDITOR_MACHINE_STEP");
    if (!file || !*file || !steps || m_openFrames < 3) return;
    static std::string left;
    static bool started = false;
    static int wait = 0;
    if (!started) {
        started = true;
        left = steps;
        showStateMachine();
    }
    if (left.empty() || ++wait < 10) return;
    wait = 0;
    const size_t comma = left.find(',');
    const std::string step = left.substr(0, comma);
    left = comma == std::string::npos ? std::string() : left.substr(comma + 1);
    if (step == "open") { // the file itself, as picking it under "Saved machines" does
        auto d = std::make_unique<editor::MachineDoc>();
        std::string error;
        if (!editor::MachineDoc::load(file, *d, error)) {
            log::get(name())->warn("State machine step open: {}", error);
            return;
        }
        v.doc = std::move(d);
        v.docPath = file;
        v.docMachine.reset();
        v.picked = "f:" + v.docPath;
        v.fitPending = true;
        return;
    }
    if (step.rfind("show:", 0) == 0) { // a running machine by (part of) its name
        if (!showStateMachine(step.substr(5))) log::get(name())->warn("State machine step {}: no such running machine", step);
        return;
    }
    if (step == "new") {
        const std::string stem = std::filesystem::path(file).filename().string().substr(0, std::filesystem::path(file).filename().string().size() - 9);
        v.doc = std::make_unique<editor::MachineDoc>(editor::MachineDoc::blank(stem));
        v.doc->setName(stem);
        v.docPath = file;
        v.docMachine.reset();
        v.picked = "f:" + v.docPath;
        v.fitPending = true;
        return;
    }
    if (!v.doc) return;
    std::string error;
    if (step == "add") error = v.doc->addState("", "Patrol") + v.doc->addState("", "Combat");
    else if (step == "kid") error = v.doc->addState("Combat", "Attack") + v.doc->addState("Combat", "Defend");
    else if (step == "transition") error = v.doc->addTransition("Idle", "seePlayer", "Patrol") + v.doc->addTransition("Patrol", "attack", "Combat") + v.doc->addTransition("*", "reset", "Idle");
    else if (step == "arrow") error = v.doc->addTransition("Rest", "attack", "Patrol");
    else if (step.rfind("arrow:", 0) == 0) { // arrow:From>event>To
        const std::string rest = step.substr(6);
        const size_t a1 = rest.find('>'), a2 = rest.find('>', a1 == std::string::npos ? 0 : a1 + 1);
        if (a1 != std::string::npos && a2 != std::string::npos) error = v.doc->addTransition(rest.substr(0, a1), rest.substr(a1 + 1, a2 - a1 - 1), rest.substr(a2 + 1));
        else error = "arrow:From>event>To";
    } else if (step == "rename") error = v.doc->renameState("Idle", "Rest");
    else if (step == "anim") error = v.doc->setAnim("Patrol", "Walk");
    else if (step == "guard") {
        editor::ArrowGuard g;
        g.key = "health";
        g.op = "<";
        g.value = "30";
        g.after = 0.5f;
        error = v.doc->setTransitionGuard(1, g);
    } else if (step == "tag") error = v.doc->setTag("Patrol", "ui", "hud");
    else if (step.rfind("layer:", 0) == 0) { // layer:<state>:<index>:<bone>  (G158)
        const std::vector<std::string> p = splitOn(step.substr(6), ':');
        fsm::AnimLayerSpec l;
        if (p.size() >= 2) l.index = khy::toInt(p[1].c_str());
        if (p.size() >= 3 && !p[2].empty()) l.mask.push_back(p[2]);
        error = p.empty() ? std::string("layer:<state>:<index>:<bone>") : v.doc->setLayer(p[0], l);
    } else if (step.rfind("behaviour:", 0) == 0) { // behaviour:<state>:<tree>  (G158)
        const std::vector<std::string> p = splitOn(step.substr(10), ':');
        error = p.size() < 2 ? std::string("behaviour:<state>:<tree>") : v.doc->setBehaviour(p[0], p[1]);
    }
    else if (step == "drag" && v.docMachine) {
        // Draws a drag from Rest onto Defend, as the mouse would.
        focusWindow(kMachine);
        v.linkFrom = v.docMachine->definition().find("Rest");
        v.linkShowTo = v.docMachine->definition().find("Defend");
        return;
    } else if (step == "drop") {
        size_t at = 0;
        error = v.doc->link("Rest", "Defend", &at);
        v.linkFrom = v.linkShowTo = fsm::kNoState;
        if (error.empty()) {
            focusWindow(kMachine);
            v.transition = int(at);
            v.state = fsm::kNoState;
            m_inspectorFor = InspectorFor::Machine;
            m_inspectorSceneLabel = selectedLabel();
        }
    } else if (step == "arrow") {
        focusWindow(kMachine);
        v.transition = 1;
        v.state = fsm::kNoState;
        m_inspectorFor = InspectorFor::Machine;
        m_inspectorSceneLabel = selectedLabel();
    } else if ((step == "pick" || step.rfind("pick:", 0) == 0) && v.docMachine) { // pick:<state> (G158), else Patrol
        focusWindow(kMachine);
        v.state = v.docMachine->definition().find(step.size() > 5 ? step.substr(5) : std::string("Patrol"));
        v.transition = -1;
        m_inspectorFor = InspectorFor::Machine;
        m_inspectorSceneLabel = selectedLabel();
    } else if (step == "save") {
        std::error_code ec;
        khy::isolation::makeFolders(std::filesystem::path(v.docPath).parent_path(), ec);
        if (!v.doc->save(v.docPath, error) && error.empty()) error = "could not save " + v.docPath;
    }
    if (!error.empty()) log::get(name())->warn("State machine step {}: {}", step, error);
    v.fitPending = true;
}

bool EditorModule::machineUnsaved() const { return m_machineView && m_machineView->doc && m_machineView->doc->dirty(); }

bool EditorModule::machineSave(std::string* message) {
    MachineViewState& v = machineView();
    std::string error;
    bool ok = false;
    if (v.doc) {
        std::error_code ec;
        khy::isolation::makeFolders(std::filesystem::path(v.docPath).parent_path(), ec);
        ok = v.doc->save(v.docPath, error);
        if (!ok && error.empty()) error = "could not save " + v.docPath;
    } else {
        error = "no saved machine is open";
    }
    v.docError = error;
    const std::string said = ok ? "Saved the state machine to " + v.docPath : "State machine not saved: " + error;
    log::get(name())->info("{}", said);
    if (message) *message = said;
    return ok;
}

void EditorModule::machineDocTick() { machineDocStep(machineView()); }

void EditorModule::machineDocSide() {
    MachineViewState& v = machineView();
    editor::MachineDoc& doc = *v.doc;
    const fsm::Definition& def = v.docMachine->definition();
    const std::string file = std::filesystem::path(v.docPath).filename().string();
    ui::heading(tb::Pencil, ("Editing " + file).c_str());
    ui::hintf("A saved machine: it does not run here. Save it, then a game or script loads it with fsm.create.");
    auto report = [&](const std::string& error) {
        v.docError = error;
        if (!error.empty()) log::get(name())->warn("State machine {}: {}", file, error);
    };
    if (ui::button(tb::DeviceFloppy, "Save", "Writes the machine to its file (animation/<name>.fsm.json in the game's folder). Ctrl+S while the panel has focus.")) {
        machineSave(nullptr);
    }
    gui::sameLine();
    if (ui::button(tb::ArrowBackUp, "Revert", "Throws the changes away and reads the file again.")) {
        auto d = std::make_unique<editor::MachineDoc>();
        std::string error;
        if (editor::MachineDoc::load(v.docPath, *d, error)) {
            v.doc = std::move(d);
            v.docMachine.reset();
            v.docError.clear();
            v.state = fsm::kNoState;
            v.transition = -1;
            v.fitPending = true;
        } else {
            report("Nothing saved to go back to: " + error);
        }
        return;
    }
    gui::beginDisabled(!doc.canUndo());
    if (ui::button(tb::ArrowBack, "Undo", "Takes back the last change (Ctrl+Z while the panel has focus).")) doc.undo();
    gui::endDisabled();
    gui::sameLine();
    gui::beginDisabled(!doc.canRedo());
    if (ui::button(tb::ArrowForwardUp, "Redo", "Does the change you took back again (Ctrl+Y or Ctrl+Shift+Z).")) doc.redo();
    gui::endDisabled();
    if (!v.docError.empty()) {
        gui::pushTextWrapPos(0.0f);
        gui::textColored(colourVec(ui::Colour::Bad), "%s", v.docError.c_str());
        gui::popTextWrapPos();
    }
    gui::dummy(glm::vec2(0, gui::fontSize() * 0.3f));

    // Add a state: inside the picked state, or at the top level when none is picked.
    const bool pickedState = v.state > fsm::kRoot && size_t(v.state) < def.stateCount();
    ui::heading(tb::Plus, "Add a state");
    gui::setNextItemWidth(gui::contentRegionAvail().x * 0.55f);
    gui::inputText("##addstate", v.addState, sizeof v.addState);
    gui::sameLine();
    if (ui::button(tb::Plus, "Add", pickedState ? "Adds this state inside the picked one." : "Adds this state at the top level (pick a state first to put it inside).") && *v.addState) {
        report(doc.addState(pickedState ? def.state(v.state).name : std::string(), v.addState));
        if (v.docError.empty()) {
            v.addState[0] = 0;
            v.fitPending = true;
        }
    }
    gui::textDisabled("%s", pickedState ? ("inside " + def.state(v.state).name).c_str() : "at the top level");

    // Add a transition from the picked state (or from anywhere) to another.
    gui::dummy(glm::vec2(0, gui::fontSize() * 0.3f));
    ui::heading(tb::ArrowRight, "Add a transition");
    std::vector<std::string> names;
    for (size_t i = 1; i < def.stateCount(); ++i) names.push_back(def.state(StateId(i)).name);
    if (v.toState >= int(names.size())) v.toState = 0;
    gui::pushStyleColor(gui::StyleColor::Text, gui::colorU32(gui::StyleColor::TextDisabled));
    gui::textWrapped("from %s", pickedState ? def.state(v.state).name.c_str() : "any state (pick a state to start from it)");
    gui::popStyleColor();
    gui::setNextItemWidth(gui::contentRegionAvail().x * 0.5f);
    gui::inputText("##addevent", v.addEvent, sizeof v.addEvent);
    ui::itemTip("%s", "The event that makes it fire (a name your game or script sends). Empty: it fires on its own after 1 second.");
    gui::sameLine();
    gui::setNextItemWidth(gui::contentRegionAvail().x);
    if (gui::beginCombo("##addto", names.empty() ? "" : names[size_t(v.toState)].c_str())) {
        for (size_t i = 0; i < names.size(); ++i)
            if (gui::selectable(names[i].c_str(), int(i) == v.toState)) v.toState = int(i);
        gui::endCombo();
    }
    ui::itemTip("%s", "The state it goes to.");
    if (ui::button(tb::Plus, "Add transition", "Adds the arrow.") && !names.empty()) {
        report(doc.addTransition(pickedState ? def.state(v.state).name : std::string("*"), v.addEvent, names[size_t(v.toState)], *v.addEvent ? 0.0f : 1.0f));
        if (v.docError.empty()) v.addEvent[0] = 0;
    }
}

void EditorModule::machineDocInspect() {
    MachineViewState& v = machineView();
    editor::MachineDoc& doc = *v.doc;
    const fsm::Definition& def = v.docMachine->definition();
    auto report = [&](const std::string& error) {
        v.docError = error;
        if (!error.empty()) log::get(name())->warn("State machine {}: {}", std::filesystem::path(v.docPath).filename().string(), error);
    };
    gui::separator();
    if (v.transition >= 0 && size_t(v.transition) < def.transitions().size()) {
        const size_t i = size_t(v.transition);
        const fsm::Transition& t = def.transitions()[i];
        if (v.guardFor != v.transition || v.guardRevision != doc.revision()) {
            // Fill the boxes from the file's form of this arrow.
            v.guardFor = v.transition;
            v.guardRevision = doc.revision();
            v.eventFor = v.transition;
            v.fillRevision = doc.revision();
            v.renameFor = fsm::kNoState;
            const editor::ArrowGuard g = doc.transitionGuard(i);
            std::snprintf(v.rename, sizeof v.rename, "%s", t.event >= 0 ? def.eventName(t.event).c_str() : "");
            std::snprintf(v.gKey, sizeof v.gKey, "%s", g.key.c_str());
            std::snprintf(v.gValue, sizeof v.gValue, "%s", g.value.c_str());
            std::snprintf(v.gWhen, sizeof v.gWhen, "%s", g.when.c_str());
            v.gOp = g.expected ? 0 : 1;
            for (int k = 2; k < int(std::size(kGuardOps)); ++k)
                if (g.op == kGuardOps[k]) v.gOp = k;
            v.gAfter = g.after;
            v.gInternal = g.internal;
        }
        const float labelW = gui::fontSize() * 5.0f;
        auto label = [&](const char* text, const char* tip) {
            gui::alignTextToFramePadding();
            gui::textUnformatted(text);
            ui::itemTip("%s", tip);
            gui::sameLine(labelW);
        };
        if (t.op != fsm::Op::Pop) {
            label("Event", "The event that makes it fire (a name the game or a script sends with fsm.send). Empty: it fires by itself as soon as its condition holds.");
            gui::setNextItemWidth(gui::contentRegionAvail().x * 0.6f);
            gui::inputTextWithHint("##evname", "fires by itself", v.rename, sizeof v.rename);
            gui::sameLine();
            if (ui::button(tb::Check, "Set event", "Sets the event this arrow waits for.")) report(doc.setTransitionEvent(i, v.rename));
        }
        gui::dummy(glm::vec2(0, gui::fontSize() * 0.2f));
        ui::heading(tb::Filter, "Only when");
        label("Value", "The name of a value the machine holds (fsm.set in a script, or the game's C++). Empty: no compare.");
        gui::setNextItemWidth(-1.0f);
        gui::inputTextWithHint("##gkey", "health", v.gKey, sizeof v.gKey);
        label("Test", "Is true / is false look at the value alone; the others compare it with what you type below.");
        gui::setNextItemWidth(-1.0f);
        gui::combo("##gop", &v.gOp, kGuardOps, int(std::size(kGuardOps)));
        if (v.gOp >= 2) {
            label("Compare", "A number (30, 0.5), true or false, [x, y, z], or text.");
            gui::setNextItemWidth(-1.0f);
            gui::inputTextWithHint("##gvalue", "30", v.gValue, sizeof v.gValue);
        }
        label("Condition", "A named yes/no test a script gives with fsm.condition(\"name\", fn). Empty: none.");
        gui::setNextItemWidth(-1.0f);
        gui::inputTextWithHint("##gwhen", "lowHealth", v.gWhen, sizeof v.gWhen);
        label("After", "Seconds in the state it leaves from before it may fire (0: at once).");
        gui::setNextItemWidth(-1.0f);
        gui::dragFloat("##gafter", &v.gAfter, 0.05f, 0.0f, 600.0f, "%.2f s");
        gui::checkbox("Internal (stay in the state)", &v.gInternal);
        ui::itemTip("%s", "To a state inside the one it leaves from: only the inner state changes; the outer one is not left and entered again.");
        if (ui::button(tb::Check, "Set condition", "Saves these into the arrow (every part that is filled in has to hold).")) {
            editor::ArrowGuard g;
            g.key = v.gKey;
            if (!g.key.empty()) {
                g.expected = v.gOp != 1;
                if (v.gOp >= 2) {
                    g.op = kGuardOps[v.gOp];
                    g.value = v.gValue;
                }
            }
            g.when = v.gWhen;
            g.after = std::max(0.0f, v.gAfter);
            g.internal = v.gInternal;
            report(doc.setTransitionGuard(i, g));
        }
        gui::sameLine();
        if (ui::button(tb::Trash, "Delete transition", "Removes this arrow.")) {
            report(doc.removeTransition(i));
            v.transition = -1;
        }
        return;
    }
    if (v.state <= fsm::kRoot || size_t(v.state) >= def.stateCount()) return;
    const fsm::State& st = def.state(v.state);
    if (v.renameFor != v.state || v.eventFor != -2 || v.fillRevision != doc.revision()) {
        v.renameFor = v.state;
        v.eventFor = -2;
        v.guardFor = -2; // the rename box is shared with the arrow's event box
        v.fillRevision = doc.revision();
        std::snprintf(v.rename, sizeof v.rename, "%s", st.name.c_str());
        std::snprintf(v.anim, sizeof v.anim, "%s", st.anim.c_str());
        v.layerIndex = st.layer.index;
        std::string mask;
        for (const std::string& m : st.layer.mask) mask += (mask.empty() ? "" : ", ") + m;
        std::snprintf(v.layerMask, sizeof v.layerMask, "%s", mask.c_str());
        v.layerWeight = st.layer.weight;
        v.layerAdditive = st.layer.additive;
        std::snprintf(v.behaviour, sizeof v.behaviour, "%s", st.behaviour.c_str());
    }
    gui::setNextItemWidth(gui::contentRegionAvail().x * 0.6f);
    gui::inputText("##rename", v.rename, sizeof v.rename);
    gui::sameLine();
    if (ui::button(tb::Check, "Rename", "Renames the state everywhere it is named.") && *v.rename && st.name != v.rename) {
        const std::string was = st.name;
        report(doc.renameState(was, v.rename));
    }
    gui::setNextItemWidth(gui::contentRegionAvail().x * 0.6f);
    gui::inputText("##anim", v.anim, sizeof v.anim);
    ui::itemTip("%s", "The clip it plays on entering (an Animator state or a model's clip name). Empty: none.");
    gui::sameLine();
    if (ui::button(tb::Check, "Set clip", "Sets the animation this state plays.")) report(doc.setAnim(st.name, v.anim, st.fade, st.speed, st.loop));
    if (st.parent > fsm::kRoot || st.parent == fsm::kRoot) {
        const fsm::State& parent = def.state(st.parent);
        if (parent.kind == fsm::Kind::Compound && parent.initial != v.state) {
            if (ui::button(tb::PlayerPlay, "Start here", "Makes this the state its parent enters first.")) report(doc.setInitial(st.parent == fsm::kRoot ? std::string() : parent.name, st.name));
        }
    }
    bool parallel = st.kind == fsm::Kind::Parallel;
    if (gui::checkbox("Runs its children at once", &parallel)) report(doc.setParallel(st.name, parallel));
    // G158: the animation layer it and the states inside it play on (Unity Animator's layers), and the behaviour
    // tree it runs while active (Unreal State Tree's tasks).
    gui::dummy(glm::vec2(0, gui::fontSize() * 0.2f));
    ui::heading(tb::Stack2, "Animation layer");
    {
        const float labelW = gui::fontSize() * 5.0f;
        auto label = [&](const char* text, const char* tip) {
            gui::alignTextToFramePadding();
            gui::textUnformatted(text);
            ui::itemTip("%s", tip);
            gui::sameLine(labelW);
        };
        bool own = v.layerIndex >= 0;
        if (gui::checkbox("Its own layer", &own)) v.layerIndex = own ? std::max(v.layerIndex, 1) : -1;
        ui::itemTip("%s", "Off: it plays on its parent's layer (layer 0 when none sets one). On: it and the states inside it play on this layer, "
                          "usually a parallel region (Arms over Legs).");
        if (v.layerIndex >= 0) {
            label("Layer", "0 is the base layer; 1 and up are laid over the ones below.");
            gui::setNextItemWidth(-1.0f);
            gui::inputInt("##lindex", &v.layerIndex);
            v.layerIndex = std::clamp(v.layerIndex, 0, fsm::AnimLayerSpec::kMaxLayers - 1);
            label("Bones", "The bones it moves: these and the ones under them, by name, comma between (spine_01). Empty: every bone.");
            gui::setNextItemWidth(-1.0f);
            gui::inputTextWithHint("##lmask", "all bones (or spine_01, ...)", v.layerMask, sizeof v.layerMask);
            label("Weight", "How much of it shows over the layers below.");
            gui::setNextItemWidth(-1.0f);
            gui::sliderFloat("##lweight", &v.layerWeight, 0.0f, 1.0f, "%.2f");
            gui::checkbox("Additive (adds to what is below)", &v.layerAdditive);
            ui::itemTip("%s", "Adds its motion on top (a lean, breathing, a flinch) instead of replacing the bones it moves.");
        }
        if (ui::button(tb::Check, "Set layer", "Saves the layer into the state (refused when another state has that layer).")) {
            fsm::AnimLayerSpec l;
            l.index = v.layerIndex;
            if (l.index >= 0) {
                std::string part;
                for (const char* c = v.layerMask;; ++c) {
                    if (*c == ',' || *c == '\0') {
                        const size_t a = part.find_first_not_of(' '), b = part.find_last_not_of(' ');
                        if (a != std::string::npos) l.mask.push_back(part.substr(a, b - a + 1));
                        part.clear();
                        if (*c == '\0') break;
                    } else {
                        part += *c;
                    }
                }
                l.weight = v.layerWeight;
                l.additive = v.layerAdditive;
            }
            report(doc.setLayer(st.name, l));
        }
        gui::dummy(glm::vec2(0, gui::fontSize() * 0.2f));
        ui::heading(tb::BinaryTree, "Behaviour");
        gui::setNextItemWidth(gui::contentRegionAvail().x * 0.6f);
        gui::inputTextWithHint("##behaviour", "none (a bt.define name)", v.behaviour, sizeof v.behaviour);
        ui::itemTip("%s", "A behaviour tree a script made with bt.define(name, ...): it runs while this state is active "
                          "(made on entering, ticked every step, dropped on leaving). Empty: none.");
        gui::sameLine();
        if (ui::button(tb::Check, "Set behaviour", "Saves the behaviour tree this state runs.")) report(doc.setBehaviour(st.name, v.behaviour));
    }
    // Tags: free text for the game and tools ("ui": "menu"); the machine does not read them.
    gui::dummy(glm::vec2(0, gui::fontSize() * 0.2f));
    ui::heading(tb::Tag, "Tags");
    if (st.tags.empty()) gui::textDisabled("None. A tag is a name and a text the game reads (\"ui\": \"menu\").");
    for (const auto& [key, value] : st.tags) {
        gui::pushId(key.c_str());
        if (ui::iconButton(tb::X, "##untag", "Remove", "Removes this tag.")) {
            report(doc.setTag(st.name, key, std::string()));
            gui::popId();
            break; // the map changed
        }
        gui::sameLine();
        gui::textColored(colourVec(ui::Colour::Cyan), "%s", key.c_str());
        gui::sameLine();
        gui::textUnformatted(value.c_str());
        gui::popId();
    }
    gui::setNextItemWidth(gui::contentRegionAvail().x * 0.35f);
    gui::inputTextWithHint("##tagkey", "name", v.tagKey, sizeof v.tagKey);
    gui::sameLine();
    gui::setNextItemWidth(gui::contentRegionAvail().x * 0.5f);
    gui::inputTextWithHint("##tagvalue", "text", v.tagValue, sizeof v.tagValue);
    gui::sameLine();
    if (ui::button(tb::Plus, "Tag", "Adds the tag, or changes its text when the state has one with that name.") && *v.tagKey && *v.tagValue) {
        report(doc.setTag(st.name, v.tagKey, v.tagValue));
        if (v.docError.empty()) v.tagKey[0] = v.tagValue[0] = 0;
    }
    if (ui::button(tb::Trash, "Delete state", "Removes this state, what is inside it and every arrow that touches them.")) {
        report(doc.removeState(st.name));
        v.state = fsm::kNoState;
        v.renameFor = fsm::kNoState;
    }
}

bool EditorModule::machineInspector() {
    if (m_inspectorFor != InspectorFor::Machine) return false;
    if (selectedLabel() != m_inspectorSceneLabel) {
        m_inspectorFor = InspectorFor::Scene;
        return false;
    }
    MachineViewState& v = machineView();
    if (!v.shown) return false;
    const fsm::StateMachine& sm = *v.shown->machine;
    const fsm::Definition& def = sm.definition();
    const float fs = gui::fontSize();
    auto row = [&](const char* name, const char* tip) {
        gui::tableNextRow();
        gui::tableSetColumnIndex(0);
        gui::alignTextToFramePadding();
        gui::textUnformatted(name);
        if (tip) ui::itemTip("%s", tip);
        gui::tableSetColumnIndex(1);
    };
    auto table = [&](const char* id) {
        if (!gui::beginTable(id, 2, gui::TableFlags::SizingStretchProp)) return false;
        gui::tableSetupColumn("name", gui::TableColumnFlags::WidthStretch, 0.4f);
        gui::tableSetupColumn("value", gui::TableColumnFlags::WidthStretch, 0.6f);
        return true;
    };
    if (v.transition >= 0 && size_t(v.transition) < def.transitions().size()) {
        const fsm::Transition& t = def.transitions()[size_t(v.transition)];
        ui::pushIconTint(ui::colour(arrowColour(t)));
        ui::heading(tb::ArrowRight, editor::transitionLabel(def, t).c_str());
        ui::popIconTint();
        if (table("##transition")) {
            row("From", "Where it leaves from (any state: it is checked whatever the machine is in).");
            gui::textUnformatted(t.from == fsm::kRoot ? "any state" : def.state(t.from).path.c_str());
            row("To", nullptr);
            gui::textUnformatted(t.op == fsm::Op::Pop || t.to == fsm::kNoState ? "where it was (Go back)" : def.state(t.to).path.c_str());
            row("Waits for", "What makes it fire.");
            gui::textWrapped("%s", editor::transitionLabel(def, t).c_str());
            row("Kind", nullptr);
            gui::textUnformatted(t.op == fsm::Op::Push ? "push (remembers where it was)" : t.op == fsm::Op::Pop ? "go back" : t.internal ? "internal (the source is not left)" : "change");
            row("Ready now", "Its source is active, so it can fire.");
            gui::textColored(colourVec(t.from == fsm::kRoot || sm.isActive(t.from) ? ui::Colour::Good : ui::Colour::Muted), "%s",
                               t.from == fsm::kRoot || sm.isActive(t.from) ? "yes" : "no");
            gui::endTable();
        }
        gui::pushTextWrapPos(0.0f);
        gui::textDisabled("%s", arrowWhy(t));
        gui::popTextWrapPos();
        if (v.shown->doc && v.doc) machineDocInspect();
        return true;
    }
    if (v.state <= fsm::kRoot || size_t(v.state) >= def.stateCount()) return false;
    const fsm::State& st = def.state(v.state);
    const bool on = sm.isActive(v.state);
    ui::pushIconTint(ui::colour(on ? ui::Colour::Good : ui::Colour::Lilac));
    ui::heading(st.children.empty() ? tbf::Point : tb::Hierarchy, st.name.c_str());
    ui::popIconTint();
    gui::textColored(colourVec(ui::Colour::Muted), "%s in %s", fsm::kindName(st.kind), v.shown->label.c_str());
    gui::separator();
    if (table("##fsmstate")) {
        row("Path", "Its full name, outer states first.");
        gui::textWrapped("%s", st.path.c_str());
        row("Active", nullptr);
        if (on)
            gui::textColored(colourVec(ui::Colour::Good), "yes, %.1f s", double(sm.timeIn(v.state)));
        else
            gui::textDisabled("no");
        if (st.kind == fsm::Kind::Compound && st.initial != fsm::kNoState) {
            row("Starts in", "The child it enters by default.");
            gui::textUnformatted(def.state(st.initial).name.c_str());
        }
        if (st.history != fsm::History::None) {
            row("History", "Shallow: coming back, it goes to the child it left. Deep: to the whole branch it left.");
            gui::textUnformatted(fsm::historyName(st.history));
        }
        if (!st.anim.empty()) {
            row("Plays", "The clip a machine with a model plays on entering (fade, speed, loop).");
            gui::textWrapped("%s (fade %.2f s, x%.2f%s)", st.anim.c_str(), double(st.fade), double(st.speed), st.loop ? ", loops" : "");
        }
        for (const auto& [k, val] : st.tags) {
            row(k.c_str(), "A tag (data the game reads).");
            gui::textUnformatted(val.c_str());
        }
        gui::endTable();
    }
    gui::dummy(glm::vec2(0, fs * 0.3f));
    ui::heading(tb::ArrowRight, "Transitions out");
    bool any = false;
    for (size_t i = 0; i < def.transitions().size(); ++i) {
        const fsm::Transition& t = def.transitions()[i];
        if (t.from != v.state) continue;
        any = true;
        const std::string to = t.op == fsm::Op::Pop || t.to == fsm::kNoState ? std::string("back") : def.state(t.to).name;
        gui::pushId(int(i));
        if (gui::selectable(("##t" + std::to_string(i)).c_str(), false, gui::SelectableFlags::AllowOverlap)) v.transition = int(i);
        gui::sameLine(0, 0);
        gui::textColored(colourVec(arrowColour(t)), "%s", editor::transitionLabel(def, t).c_str());
        gui::sameLine();
        gui::textDisabled("to %s", to.c_str());
        gui::popId();
    }
    if (!any) gui::textDisabled("None of its own (its parents' still apply).");
    gui::dummy(glm::vec2(0, fs * 0.3f));
    if (v.shown->doc && v.doc) {
        machineDocInspect();
        return true;
    }
    if (ui::button(tb::ArrowDownToArc, "Go to this state", "Puts the machine in this state now (fsm.go): its enter and exit functions run.")) {
        std::string error;
        if (v.shown->scriptId) {
            if (auto* scripts = m_app->getModule<ScriptModule>()) scripts->stateMachines().go(v.shown->scriptId, st.name, &error);
        } else if (v.shown->own) {
            v.shown->own->go(v.state);
        }
        if (!error.empty()) log::get(name())->warn("State machine {}: {}", v.shown->label, error);
    }
    return true;
}

} // namespace khy
