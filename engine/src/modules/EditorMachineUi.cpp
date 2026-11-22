// The editor's State Machine panel (phase 3, docs/EDITOR.md "The State
// Machine panel"): a live kke::fsm machine drawn as nested boxes (a
// compound state holds its children, a parallel one its regions side by
// side) with its transitions as labelled arrows, the active states lit, a
// transition flashing as it fires. Buttons send its events; double-click a
// state to go there. Scripts' machines (fsm.*) and the ones games name
// (kke/LiveWatch.h) are listed. The layout and sums are in
// kke/EditorMachine.h (tested); this file draws.
#include "kke/modules/EditorModule.h"
#include "kke/Steps.h"

#include "EditorWindows.h"
#include "kke/Application.h"
#include "kke/EditorGraph.h"
#include "kke/EditorIconsNerd.h"
#include "kke/EditorMachine.h"
#include "kke/EditorUi.h"
#include "kke/LiveWatch.h"
#include "kke/Log.h"
#include "kke/modules/ScriptModule.h"

#include <glm/glm.hpp>
#include <imgui.h>

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <filesystem>
#include <map>
#include <memory>
#include <string>
#include <vector>

namespace kke {

namespace nf = ui::icons::nf;
using namespace editor_windows;
using fsm::StateId;

struct MachineSource {
    std::string key;    // "s:3" (a script's, by id) or "w:Brain" (a game's, by name)
    std::string label;
    const fsm::StateMachine* machine = nullptr;
    fsm::StateMachine* own = nullptr; // a game's: driven straight
    int scriptId = 0;                 // a script's: driven through ScriptStateMachine (its Lua runs)
    std::string source;               // the script that made it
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
};

namespace {

ImVec2 iv(const glm::vec2& v) { return ImVec2(v.x, v.y); }
glm::vec2 gv(const ImVec2& v) { return glm::vec2(v.x, v.y); }
ImVec4 colourVec(ui::Colour c, float alpha = 1.0f) { return ImGui::ColorConvertU32ToFloat4(ui::colour(c, alpha)); }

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

void arrowHead(ImDrawList* dl, glm::vec2 tip, glm::vec2 dir, float size, uint32_t col) {
    const float len = glm::length(dir);
    if (len < 1e-4f) return;
    dir /= len;
    const glm::vec2 side(-dir.y, dir.x);
    dl->AddTriangleFilled(iv(tip), iv(tip - dir * size + side * size * 0.5f), iv(tip - dir * size - side * size * 0.5f), col);
}

void dashed(ImDrawList* dl, glm::vec2 a, glm::vec2 b, uint32_t col, float thick, float dash) {
    const float len = glm::length(b - a);
    if (len < 1e-3f) return;
    const glm::vec2 d = (b - a) / len;
    for (const float t : kke::stepsBelow<float>(0.0f, len, dash * 2.0f)) ui::line(dl, iv(a + d * t), iv(a + d * std::min(t + dash, len)), col, thick);
}

} // namespace

MachineViewState& EditorModule::machineView() const {
    if (!m_machineView) m_machineView = std::make_shared<MachineViewState>();
    return *m_machineView;
}

static std::vector<MachineSource> machineSources(Application* app) {
    std::vector<MachineSource> out;
    for (const watch::Machine& w : watch::machines())
        if (w.machine) out.push_back(MachineSource{ "w:" + w.name, w.name, w.machine, w.machine, 0, std::string() });
    if (auto* scripts = app ? app->getModule<ScriptModule>() : nullptr) {
        for (const ScriptStateMachine::MachineInfo& m : scripts->stateMachines().machines()) {
            std::string label = m.definition.empty() ? std::string("machine") : m.definition;
            label += " #" + std::to_string(m.id);
            if (!m.source.empty()) label += " (" + std::filesystem::path(m.source).filename().string() + ")";
            out.push_back(MachineSource{ "s:" + std::to_string(m.id), label, m.machine, nullptr, m.id, m.source });
        }
    }
    return out;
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
    openView(Workspace::Animation);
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
            for (int t : editor::transitionsTaken(def, v.active, now)) v.flash[t] = ImGui::GetTime();
        if (v.def != &def) v.flash.clear();
        v.active = std::move(now);
    }

    if (!m_showMachine) return;
    const std::string title = std::string(ui::utf8(nf::CodTypeHierarchySub).s) + "  State Machine" + kMachine;
    if (!ImGui::Begin(title.c_str(), &m_showMachine)) {
        ImGui::End();
        return;
    }
    const float fs = ImGui::GetFontSize();
    ui::icon(nf::CodTypeHierarchySub, ui::colour(ui::Colour::Orange));
    ImGui::SameLine();
    ImGui::SetNextItemWidth(fs * 15.0f);
    if (ImGui::BeginCombo("##machine", v.shown ? v.shown->label.c_str() : "No state machine")) {
        for (const MachineSource& s : v.sources) {
            if (ImGui::Selectable(s.label.c_str(), s.key == v.picked)) {
                v.picked = s.key;
                v.state = fsm::kNoState;
                v.transition = -1;
                v.fitPending = true;
            }
            ui::itemTip("%s", s.scriptId ? ("Made by " + s.source + " (fsm.create).").c_str() : "Named by the game (kke/LiveWatch.h).");
        }
        if (v.sources.empty()) ImGui::TextDisabled("No state machines run now.");
        ImGui::EndCombo();
    }
    ui::explain("Machine", "Which state machine to show: one a script made with fsm.create, or one the game named.");
    if (v.shown) {
        const fsm::StateMachine& sm = *v.shown->machine;
        ImGui::SameLine();
        ui::icon(nf::CodDebugStackframeActive, ui::colour(ui::Colour::Good));
        ImGui::SameLine();
        const std::string path = sm.activePath();
        ImGui::TextColored(colourVec(ui::Colour::Good), "%s", path.empty() ? "(not started)" : path.c_str());
        ui::explain("Where it is", "The active state(s), outer first; parallel regions are joined with a comma.");
        ImGui::SameLine();
        const std::vector<StateId> leaves = sm.activeLeaves();
        ImGui::TextColored(colourVec(ui::Colour::Muted), "%.1f s, %llu changes%s", leaves.empty() ? 0.0 : double(sm.timeIn(leaves.front())),
                           static_cast<unsigned long long>(sm.transitionsTaken()), sm.stackDepth() ? ", pushed" : "");
        ui::explain("Time and changes", "Seconds in the (first) active state, and how many transitions it has taken since it started.");
    }
    ImGui::SameLine(ui::contentRight() - ImGui::GetFrameHeight() * 2.0f - ImGui::GetStyle().ItemSpacing.x);
    if (ui::iconButton(nf::CodScreenNormal, "##fit", "Fit", "Fits the whole machine in the view.", "F")) v.fitPending = true;
    ImGui::SameLine();
    bool tall = m_tallPanel;
    if (ui::toggle(tall ? nf::CodScreenNormal : nf::CodScreenFull, "##tall", &tall, "Taller panel",
                   "Makes the bottom panel about half the window (the scene view shrinks above it); again to put it back.")) setTallPanel(tall);
    if (!v.shown) {
        ImGui::Dummy(ImVec2(0, fs * 0.5f));
        ImGui::PushTextWrapPos(0.0f);
        ImGui::TextDisabled("No state machine runs now. A script's fsm.create shows here (try the cookbook's guard_states.lua); a game's own C++ "
                            "machine shows once it adds it with kke::watch::add (kke/LiveWatch.h).");
        ImGui::PopTextWrapPos();
        ImGui::End();
        return;
    }
    const float sideW = std::max(fs * 15.0f, ImGui::GetContentRegionAvail().x * 0.22f);
    const float h = ImGui::GetContentRegionAvail().y;
    ImGui::BeginChild("##fsmcanvas", ImVec2(ImGui::GetContentRegionAvail().x - sideW - ImGui::GetStyle().ItemSpacing.x, h), ImGuiChildFlags_None,
                      ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse);
    machineCanvas(ImGui::GetContentRegionAvail().x);
    ImGui::EndChild();
    ImGui::SameLine();
    ImGui::BeginChild("##fsmside", ImVec2(0, h));
    machineSide();
    ImGui::EndChild();
    ImGui::End();
}

void EditorModule::machineCanvas(float) {
    MachineViewState& v = machineView();
    const fsm::StateMachine& sm = *v.shown->machine;
    const fsm::Definition& def = sm.definition();
    ImGuiIO& io = ImGui::GetIO();
    ImDrawList* dl = ImGui::GetWindowDrawList();
    const float fs = ImGui::GetFontSize();
    const glm::vec2 origin = gv(ImGui::GetCursorScreenPos());
    const glm::vec2 size = gv(ImGui::GetContentRegionAvail());
    if (size.x < 8.0f || size.y < 8.0f) return;
    if (v.def != &def || v.layoutLine != fs) {
        v.layout = editor::layoutMachine(def, [](const std::string& s) { return ImGui::CalcTextSize(s.c_str()).x; }, fs);
        v.arrows = editor::machineArrows(def, v.layout);
        v.def = &def;
        v.layoutLine = fs;
        v.fitPending = true;
    }
    ImGui::InvisibleButton("##area", iv(size), ImGuiButtonFlags_MouseButtonLeft | ImGuiButtonFlags_MouseButtonRight | ImGuiButtonFlags_MouseButtonMiddle);
    const bool hovered = ImGui::IsItemHovered();
    const bool focused = ImGui::IsWindowFocused(ImGuiFocusedFlags_ChildWindows);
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
                right = std::max(right, a.label.x + ImGui::CalcTextSize(editor::transitionLabel(def, def.transitions()[size_t(a.transition)]).c_str()).x + fs * 3.5f);
        cv.fit(glm::vec2(-fs * 1.2f), glm::vec2(std::max(v.layout.size.x, right), v.layout.size.y) + glm::vec2(fs * 0.8f), size);
        cv.zoom = std::min(cv.zoom, 1.25f);
    }
    const glm::vec2 mouse = gv(io.MousePos);
    const glm::vec2 mc = cv.toCanvas(mouse, origin);
    const float z = cv.zoom;
    if (hovered && io.MouseWheel != 0.0f) cv.zoomAround(io.MouseWheel, mouse, origin);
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
    if (hovered && ImGui::IsMouseClicked(ImGuiMouseButton_Left)) {
        if (hoverArrow >= 0) {
            v.transition = v.arrows[size_t(hoverArrow)].transition;
            v.state = fsm::kNoState;
        } else {
            v.state = hoverState > fsm::kRoot ? hoverState : fsm::kNoState;
            v.transition = -1;
            if (v.state != fsm::kNoState && ImGui::IsMouseDoubleClicked(ImGuiMouseButton_Left)) goTo(v.state);
        }
        if (v.state != fsm::kNoState || v.transition >= 0) {
            m_inspectorFor = InspectorFor::Machine;
            m_inspectorSceneLabel = selectedLabel();
        }
    }
    for (int b : { 1, 2 })
        if (hovered && ImGui::IsMouseClicked(b)) {
            v.panning = true;
            v.pressAt = mouse;
        }
    if (v.panning) {
        if (ImGui::IsMouseDown(ImGuiMouseButton_Right) || ImGui::IsMouseDown(ImGuiMouseButton_Middle))
            cv.pan += gv(io.MouseDelta) / z;
        else {
            if (glm::length(mouse - v.pressAt) < 4.0f && hoverState > fsm::kRoot) {
                v.state = hoverState;
                v.transition = -1;
                ImGui::OpenPopup("##statemenu");
            }
            v.panning = false;
        }
    }
    if ((hovered || focused) && !io.WantTextInput && ImGui::IsKeyPressed(ImGuiKey_F, false)) v.fitPending = true;
    if (ImGui::BeginPopup("##statemenu")) {
        if (v.state > fsm::kRoot) {
            ImGui::TextColored(colourVec(ui::Colour::Mist), "%s", def.state(v.state).path.c_str());
            ImGui::Separator();
            if (ui::menuItem(nf::CodDebugStepInto, "Go to this state", "double-click", false,
                             "Puts the machine in this state now, from wherever it is (fsm.go). Its enter and exit functions run.")) goTo(v.state);
            if (v.shown->own && ui::menuItem(nf::CodArrowCircleUp, "Push this state", nullptr, false, "Goes there and remembers where it was, for Go back."))
                v.shown->own->pushState(v.state);
        }
        ImGui::EndPopup();
    }

    // ---- drawing
    dl->PushClipRect(iv(origin), iv(origin + size), true);
    dl->AddRectFilled(iv(origin), iv(origin + size), ui::colour(ui::Colour::Night));
    // A dot grid, so panning shows.
    {
        const float step = fs * 2.0f * z;
        if (step > 6.0f) {
            const glm::vec2 first = cv.toScreen(glm::floor(cv.toCanvas(origin, origin) / (fs * 2.0f)) * (fs * 2.0f), origin);
            for (const float x : kke::stepsBelow<float>(first.x, origin.x + size.x, step))
                for (const float y : kke::stepsBelow<float>(first.y, origin.y + size.y, step)) dl->AddRectFilled(ImVec2(x, y), ImVec2(x + 1.5f, y + 1.5f), ui::colour(ui::Colour::Slate, 0.35f));
        }
    }
    auto S = [&](glm::vec2 p) { return cv.toScreen(p, origin); };
    const double now = ImGui::GetTime();
    const float thin = std::max(1.0f, 1.4f * z);
    auto initialMark = [&](const editor::StateBox& ib) {
        const glm::vec2 tip = S(ib.pos + glm::vec2(fs * 0.15f, fs * 0.15f));
        const glm::vec2 dot = S(ib.pos - glm::vec2(fs * 0.75f, fs * 0.75f));
        dl->AddCircleFilled(iv(dot), std::max(2.5f, fs * 0.25f * z), ui::colour(ui::Colour::Mist));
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
        dl->AddRectFilled(iv(lo), iv(hi), fill, r);
        if (!leaf) {
            const glm::vec2 bandHi = S(b.pos + glm::vec2(b.size.x, b.header));
            dl->AddRectFilled(iv(lo), ImVec2(hi.x, bandHi.y), ui::colour(on ? ui::Colour::Good : ui::Colour::Violet, on ? 0.28f : 0.7f), r,
                              ImDrawFlags_RoundTop);
        }
        ui::Colour border = on ? ui::Colour::Good : ui::Colour::Slate;
        float bw = on ? 2.0f * std::max(1.0f, z) : thin;
        if (s == hoverState) border = ui::Colour::Lilac;
        if (s == v.state) {
            border = ui::Colour::Orange;
            bw = 2.5f * std::max(1.0f, z);
        }
        dl->AddRect(iv(lo), iv(hi), ui::colour(border), r, bw);
        // Its title (in the band for a compound or parallel state), with what kind it is.
        if (z > 0.3f) {
            const ui::Icon icon = st.kind == fsm::Kind::Parallel ? nf::CodSplitHorizontal : leaf ? nf::CodCircleSmallFilled : nf::CodTypeHierarchySub;
            const glm::vec2 at = lo + glm::vec2(fs * 0.45f, fs * 0.25f) * z;
            const float textScale = std::min(z, 1.6f);
            ImFont* font = ImGui::GetFont();
            const uint32_t iconCol = ui::colour(on ? ui::Colour::Good : leaf ? ui::Colour::Slate : ui::Colour::Lilac);
            dl->AddText(font, fs * textScale, iv(at), iconCol, ui::utf8(icon).s);
            dl->AddText(font, fs * textScale, iv(at + glm::vec2(fs * 1.25f * textScale, 0.0f)), ui::colour(on ? ui::Colour::Mist : ui::Colour::Lilac), st.name.c_str());
            // History: H (shallow) or H* (deep) on the band's right.
            if (st.history != fsm::History::None) {
                const char* hs = st.history == fsm::History::Deep ? "H*" : "H";
                dl->AddText(font, fs * textScale, ImVec2(hi.x - fs * 1.6f * textScale, at.y), ui::colour(ui::Colour::Cyan), hs);
            }
            if (leaf) {
                // The second line: its clip, or how long it has been active.
                const glm::vec2 l2 = at + glm::vec2(0.0f, fs * 1.15f * textScale);
                if (on) {
                    char t[32];
                    std::snprintf(t, sizeof t, "%.1f s", double(sm.timeIn(s)));
                    dl->AddText(font, fs * 0.85f * textScale, iv(l2), ui::colour(ui::Colour::Good), t);
                    if (!st.anim.empty()) {
                        const float tw = ImGui::CalcTextSize(t).x * 0.85f * textScale;
                        dl->AddText(font, fs * 0.85f * textScale, iv(l2 + glm::vec2(tw + fs * 0.6f * textScale, 0.0f)), ui::colour(ui::Colour::Muted),
                                    (std::string(ui::utf8(nf::CodPlayCircle).s) + " " + st.anim).c_str());
                    }
                } else if (!st.anim.empty()) {
                    dl->AddText(font, fs * 0.85f * textScale, iv(l2), ui::colour(ui::Colour::Muted), (std::string(ui::utf8(nf::CodPlayCircle).s) + " " + st.anim).c_str());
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
            dl->AddBezierCubic(iv(A), iv(S(c1)), iv(S(c2)), iv(B), col, w);
            arrowHead(dl, B, B - S(c2), head, col);
        } else if (a.shape == editor::MachineArrow::Shape::Pop) {
            dashed(dl, A, B - glm::vec2(head * 0.6f, 0.0f), col, w, fs * 0.3f * z);
            arrowHead(dl, B, B - A, head, col);
        } else if (glm::length(a.bend) > 0.0f) {
            const glm::vec2 C = S(editor::bendControl(a));
            dl->AddBezierQuadratic(iv(A), iv(C), iv(B), col, w);
            arrowHead(dl, B, B - C, head, col);
        } else {
            ui::line(dl, iv(A), iv(B - glm::normalize(B - A + glm::vec2(1e-5f)) * head * 0.6f), col, w);
            arrowHead(dl, B, B - A, head, col);
            if (a.shape == editor::MachineArrow::Shape::Anywhere) dl->AddText(iv(A - glm::vec2(fs * 0.3f, fs * 1.0f) ), col, "*");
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
        const ImVec2 full = ImGui::CalcTextSize(l.text.c_str());
        const ImVec2 ts(full.x * labelScale, full.y * labelScale);
        const glm::vec2 at = l.centre ? l.at - glm::vec2(ts.x, ts.y) * 0.5f : l.at - glm::vec2(0.0f, ts.y * 0.5f);
        dl->AddRectFilled(iv(at - glm::vec2(4.0f, 1.0f)), iv(at + glm::vec2(ts.x + 4.0f, ts.y + 1.0f)), ui::colour(ui::Colour::Night, 0.88f), 4.0f);
        dl->AddText(ImGui::GetFont(), fs * labelScale, iv(at), l.col, l.text.c_str());
    }
    // A legend in the corner.
    {
        const char* keys[] = { "event", "condition", "time", "push / back" };
        const ui::Colour cols[] = { ui::Colour::Info, ui::Colour::Orange, ui::Colour::Teal, ui::Colour::Magenta };
        glm::vec2 at = origin + glm::vec2(fs * 0.6f, size.y - fs * 1.5f);
        for (int i = 0; i < 4; ++i) {
            ui::line(dl, iv(at + glm::vec2(0.0f, fs * 0.5f)), iv(at + glm::vec2(fs * 1.2f, fs * 0.5f)), ui::colour(cols[i]), 2.0f);
            dl->AddText(iv(at + glm::vec2(fs * 1.5f, 0.0f)), ui::colour(ui::Colour::Muted), keys[i]);
            at.x += fs * 1.9f + ImGui::CalcTextSize(keys[i]).x;
        }
    }
    dl->PopClipRect();
    // Tooltips.
    if (hoverArrow >= 0 && !v.panning) {
        const fsm::Transition& t = def.transitions()[size_t(v.arrows[size_t(hoverArrow)].transition)];
        const std::string from = t.from == fsm::kRoot ? std::string("any state") : def.state(t.from).path;
        const std::string to = t.op == fsm::Op::Pop || t.to == fsm::kNoState ? std::string("where it was") : def.state(t.to).path;
        ImGui::BeginTooltip();
        ImGui::TextColored(colourVec(arrowColour(t)), "%s", editor::transitionLabel(def, t).c_str());
        ImGui::Text("%s  to  %s", from.c_str(), to.c_str());
        ImGui::PushTextWrapPos(fs * 22.0f);
        ImGui::TextDisabled("%s Click to see it in the inspector.", arrowWhy(t));
        ImGui::PopTextWrapPos();
        ImGui::EndTooltip();
    } else if (hoverState > fsm::kRoot && !v.panning && ImGui::IsItemHovered(ImGuiHoveredFlags_DelayShort)) {
        const fsm::State& st = def.state(hoverState);
        ImGui::BeginTooltip();
        ImGui::TextColored(colourVec(sm.isActive(hoverState) ? ui::Colour::Good : ui::Colour::Mist), "%s", st.path.c_str());
        ImGui::TextDisabled("%s%s", fsm::kindName(st.kind), sm.isActive(hoverState) ? ", active" : "");
        if (sm.isActive(hoverState)) ImGui::Text("Active for %.1f s", double(sm.timeIn(hoverState)));
        if (!st.anim.empty()) ImGui::Text("Plays %s", st.anim.c_str());
        ImGui::TextDisabled("Click: the inspector. Double-click: go there.");
        ImGui::EndTooltip();
    }
}

void EditorModule::machineSide() {
    MachineViewState& v = machineView();
    const fsm::StateMachine& sm = *v.shown->machine;
    const fsm::Definition& def = sm.definition();
    ui::heading(nf::CodSend, "Send an event");
    if (def.eventCount() == 0) ImGui::TextDisabled("It listens to no events.");
    // One button per event; the ones an active state listens to are lit.
    for (size_t e = 0; e < def.eventCount(); ++e) {
        bool listened = false;
        for (const fsm::Transition& t : def.transitions())
            if (t.event == int(e) && (t.from == fsm::kRoot || sm.isActive(t.from))) listened = true;
        const std::string& ev = def.eventName(int(e));
        ui::pushIconTint(ui::colour(listened ? ui::Colour::Info : ui::Colour::Slate));
        ImGui::PushID(int(e));
        const float w = ImGui::CalcTextSize(ev.c_str()).x + ImGui::GetFontSize() * 2.6f;
        if (ImGui::GetContentRegionAvail().x < w && e > 0) ImGui::NewLine();
        if (ui::button(nf::CodSend, ev.c_str(), listened ? "Sends this event: an active state listens to it, so the machine changes state."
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
        ImGui::PopID();
        ui::popIconTint();
        ImGui::SameLine();
    }
    ImGui::NewLine();
    ImGui::Dummy(ImVec2(0, ImGui::GetFontSize() * 0.3f));
    ui::heading(nf::CodSymbolVariable, "Blackboard");
    const std::vector<std::string> keys = sm.blackboard().keys();
    if (keys.empty()) ImGui::TextDisabled("Empty: no values set (fsm.set).");
    if (!keys.empty() && ImGui::BeginTable("##board", 2, ImGuiTableFlags_SizingStretchProp | ImGuiTableFlags_RowBg)) {
        for (const std::string& k : keys) {
            ImGui::TableNextRow();
            ImGui::TableSetColumnIndex(0);
            ImGui::TextUnformatted(k.c_str());
            ImGui::TableSetColumnIndex(1);
            if (const auto* val = sm.blackboard().find(k)) ImGui::TextColored(colourVec(ui::Colour::Lime), "%s", ai::Blackboard::text(*val).c_str());
        }
        ImGui::EndTable();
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
    const float fs = ImGui::GetFontSize();
    auto row = [&](const char* name, const char* tip) {
        ImGui::TableNextRow();
        ImGui::TableSetColumnIndex(0);
        ImGui::AlignTextToFramePadding();
        ImGui::TextUnformatted(name);
        if (tip) ui::itemTip("%s", tip);
        ImGui::TableSetColumnIndex(1);
    };
    auto table = [&](const char* id) {
        if (!ImGui::BeginTable(id, 2, ImGuiTableFlags_SizingStretchProp)) return false;
        ImGui::TableSetupColumn("name", ImGuiTableColumnFlags_WidthStretch, 0.4f);
        ImGui::TableSetupColumn("value", ImGuiTableColumnFlags_WidthStretch, 0.6f);
        return true;
    };
    if (v.transition >= 0 && size_t(v.transition) < def.transitions().size()) {
        const fsm::Transition& t = def.transitions()[size_t(v.transition)];
        ui::pushIconTint(ui::colour(arrowColour(t)));
        ui::heading(nf::CodArrowRight, editor::transitionLabel(def, t).c_str());
        ui::popIconTint();
        ImGui::Separator();
        if (table("##transition")) {
            row("From", "Where it leaves from (any state: it is checked whatever the machine is in).");
            ImGui::TextUnformatted(t.from == fsm::kRoot ? "any state" : def.state(t.from).path.c_str());
            row("To", nullptr);
            ImGui::TextUnformatted(t.op == fsm::Op::Pop || t.to == fsm::kNoState ? "where it was (Go back)" : def.state(t.to).path.c_str());
            row("Waits for", "What makes it fire.");
            ImGui::TextWrapped("%s", editor::transitionLabel(def, t).c_str());
            row("Kind", nullptr);
            ImGui::TextUnformatted(t.op == fsm::Op::Push ? "push (remembers where it was)" : t.op == fsm::Op::Pop ? "go back" : t.internal ? "internal (the source is not left)" : "change");
            row("Ready now", "Its source is active, so it can fire.");
            ImGui::TextColored(colourVec(t.from == fsm::kRoot || sm.isActive(t.from) ? ui::Colour::Good : ui::Colour::Muted), "%s",
                               t.from == fsm::kRoot || sm.isActive(t.from) ? "yes" : "no");
            ImGui::EndTable();
        }
        ImGui::PushTextWrapPos(0.0f);
        ImGui::TextDisabled("%s", arrowWhy(t));
        ImGui::PopTextWrapPos();
        return true;
    }
    if (v.state <= fsm::kRoot || size_t(v.state) >= def.stateCount()) return false;
    const fsm::State& st = def.state(v.state);
    const bool on = sm.isActive(v.state);
    ui::pushIconTint(ui::colour(on ? ui::Colour::Good : ui::Colour::Lilac));
    ui::heading(st.children.empty() ? nf::CodCircleSmallFilled : nf::CodTypeHierarchySub, st.name.c_str());
    ui::popIconTint();
    ImGui::TextColored(colourVec(ui::Colour::Muted), "%s in %s", fsm::kindName(st.kind), v.shown->label.c_str());
    ImGui::Separator();
    if (table("##fsmstate")) {
        row("Path", "Its full name, outer states first.");
        ImGui::TextWrapped("%s", st.path.c_str());
        row("Active", nullptr);
        if (on)
            ImGui::TextColored(colourVec(ui::Colour::Good), "yes, %.1f s", double(sm.timeIn(v.state)));
        else
            ImGui::TextDisabled("no");
        if (st.kind == fsm::Kind::Compound && st.initial != fsm::kNoState) {
            row("Starts in", "The child it enters by default.");
            ImGui::TextUnformatted(def.state(st.initial).name.c_str());
        }
        if (st.history != fsm::History::None) {
            row("History", "Shallow: coming back, it goes to the child it left. Deep: to the whole branch it left.");
            ImGui::TextUnformatted(fsm::historyName(st.history));
        }
        if (!st.anim.empty()) {
            row("Plays", "The clip a machine with a model plays on entering (fade, speed, loop).");
            ImGui::TextWrapped("%s (fade %.2f s, x%.2f%s)", st.anim.c_str(), double(st.fade), double(st.speed), st.loop ? ", loops" : "");
        }
        for (const auto& [k, val] : st.tags) {
            row(k.c_str(), "A tag (data the game reads).");
            ImGui::TextUnformatted(val.c_str());
        }
        ImGui::EndTable();
    }
    ImGui::Dummy(ImVec2(0, fs * 0.3f));
    ui::heading(nf::CodArrowRight, "Transitions out");
    bool any = false;
    for (size_t i = 0; i < def.transitions().size(); ++i) {
        const fsm::Transition& t = def.transitions()[i];
        if (t.from != v.state) continue;
        any = true;
        const std::string to = t.op == fsm::Op::Pop || t.to == fsm::kNoState ? std::string("back") : def.state(t.to).name;
        ImGui::PushID(int(i));
        if (ImGui::Selectable(("##t" + std::to_string(i)).c_str(), false, ImGuiSelectableFlags_AllowOverlap)) v.transition = int(i);
        ImGui::SameLine(0, 0);
        ImGui::TextColored(colourVec(arrowColour(t)), "%s", editor::transitionLabel(def, t).c_str());
        ImGui::SameLine();
        ImGui::TextDisabled("to %s", to.c_str());
        ImGui::PopID();
    }
    if (!any) ImGui::TextDisabled("None of its own (its parents' still apply).");
    ImGui::Dummy(ImVec2(0, fs * 0.3f));
    if (ui::button(nf::CodDebugStepInto, "Go to this state", "Puts the machine in this state now (fsm.go): its enter and exit functions run.")) {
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

} // namespace kke
