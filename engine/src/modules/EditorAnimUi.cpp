// The editor's Animation panel (phase 3, docs/EDITOR.md "The Animation
// panel"): a live AnimPlayer's layers and states in the bottom panel, the
// character still moving in the scene view above. Each state's weight (and
// where its fade is going), its time with its events on it, a mixer's
// children under it and its axis or plane with the parameter on it, the
// player's parameters, the events it fires, and its clips. Freeze holds
// the pose (the player's speed to 0) so a state's time can be scrubbed;
// the speed slider plays it slower or faster. The rows and sums are in
// kke/EditorAnim.h (tested); this file draws.
#include "kke/modules/EditorModule.h"

#include "EditorAnimSources.h"
#include "EditorWindows.h"
#include "kke/Application.h"
#include "kke/EditorAnim.h"
#include "kke/EditorIconsNerd.h"
#include "kke/EditorUi.h"
#include "kke/LiveWatch.h"
#include "kke/Log.h"
#include "kke/Profiler.h"
#include "kke/modules/ModelModule.h"

#include <glm/glm.hpp>
#include <imgui.h>
#include <imgui_internal.h>

#include <algorithm>
#include <cctype>
#include <cfloat>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <memory>
#include <string>
#include <unordered_map>
#include <vector>

namespace kke {

namespace nf = ui::icons::nf;
using namespace editor_windows;

struct AnimViewState {
    std::string picked;       // AnimSource::key
    std::vector<AnimSource> sources; // this frame's
    AnimPlayer* player = nullptr;    // the picked one this frame (null: none)
    std::string label;
    int state = -1;           // the picked state's id (-1: none)
    bool frozen = false;
    float speedBefore = 1.0f; // the player's speed before Freeze
    AnimPlayer* frozenPlayer = nullptr;
    editor::AnimEventLog log{ 200 };
    uint64_t seenUpdates = 0;
    AnimPlayer* logged = nullptr;
    char clipFilter[64] = {};
    uint32_t lastSceneId = 0; // follows the scene's selection when it is a model with a player
    bool lastSceneModel = false;
    int sideTab = 0;          // 0 mixer, 1 parameters, 2 events, 3 clips (a wish from show*)
    bool sideTabWanted = false;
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

ui::Icon kindIcon(AnimState::Kind k) {
    switch (k) {
    case AnimState::Kind::Clip: return nf::CodPlayCircle;
    case AnimState::Kind::LinearMixer: return nf::CodSymbolRuler;
    case AnimState::Kind::Mixer2D: return nf::CodGraphScatter;
    case AnimState::Kind::ManualMixer: return nf::CodSymbolArray;
    case AnimState::Kind::Custom: return nf::CodSymbolMethod;
    }
    return nf::CodCircle;
}

ui::Colour kindColour(AnimState::Kind k) {
    switch (k) {
    case AnimState::Kind::Clip: return ui::Colour::Info;
    case AnimState::Kind::LinearMixer: return ui::Colour::Lime;
    case AnimState::Kind::Mixer2D: return ui::Colour::Cyan;
    case AnimState::Kind::ManualMixer: return ui::Colour::Teal;
    case AnimState::Kind::Custom: return ui::Colour::Periwinkle;
    }
    return ui::Colour::Slate;
}

const char* kindWhy(AnimState::Kind k) {
    switch (k) {
    case AnimState::Kind::Clip: return "One clip.";
    case AnimState::Kind::LinearMixer: return "A 1D mixer: its children blend by where one number (its parameter) sits between their thresholds.";
    case AnimState::Kind::Mixer2D: return "A 2D mixer: its children blend by where a point (two parameters) sits among theirs.";
    case AnimState::Kind::ManualMixer: return "A manual mixer: the game sets each child's weight itself.";
    case AnimState::Kind::Custom: return "A custom state: the game's own code makes its pose.";
    }
    return "";
}

// "Walk_Loop" from "Armature|Walk_Loop".
std::string shortClip(const std::string& name) {
    const size_t bar = name.rfind('|');
    return bar == std::string::npos ? name : name.substr(bar + 1);
}

// A bar across [lo, hi]: `fill` (0..1) in `tint`, a tick at `mark` (0..1, < 0 for none), text on top.
void bar(ImDrawList* dl, glm::vec2 lo, glm::vec2 hi, float fill, uint32_t tint, const char* text, float mark = -1.0f, uint32_t markTint = 0) {
    const float r = 3.0f;
    dl->AddRectFilled(iv(lo), iv(hi), ui::colour(ui::Colour::Night, 0.95f), r);
    fill = std::clamp(fill, 0.0f, 1.0f);
    if (fill > 0.0f) dl->AddRectFilled(iv(lo), ImVec2(lo.x + (hi.x - lo.x) * fill, hi.y), tint, r);
    if (mark >= 0.0f) {
        const float x = lo.x + (hi.x - lo.x) * std::clamp(mark, 0.0f, 1.0f);
        ui::line(dl, ImVec2(x, lo.y - 1.0f), ImVec2(x, hi.y + 1.0f), markTint ? markTint : ui::colour(ui::Colour::Mist), 2.0f);
    }
    dl->AddRect(iv(lo), iv(hi), ui::colour(ui::Colour::Slate, 0.6f), r);
    if (text && *text) {
        const ImVec2 ts = ImGui::CalcTextSize(text);
        const glm::vec2 at(lo.x + 5.0f, (lo.y + hi.y - ts.y) * 0.5f);
        dl->AddText(ImVec2(at.x + 1.0f, at.y + 1.0f), ui::colour(ui::Colour::Night, 0.9f), text);
        dl->AddText(iv(at), ui::colour(ui::Colour::Mist), text);
    }
}

// The rows of a player that are in the picked state's family: the state and its mixer children.
const editor::AnimRow* findRow(const std::vector<editor::AnimRow>& rows, int state) {
    for (const auto& r : rows)
        if (r.state == state) return &r;
    return nullptr;
}

} // namespace

AnimViewState& EditorModule::animView() const {
    if (!m_animView) m_animView = std::make_shared<AnimViewState>();
    return *m_animView;
}

// Every player there is now: the ones games named (kke/LiveWatch.h), then the
// models scripts placed that have one (anim.*), by instance.
// Asked by several panels each frame; worked out once per frame (a crowd has
// tens of thousands of models to look through).
const std::vector<AnimSource>& animSources(Application* app) {
    static Application* s_app = nullptr;
    static int s_frame = -1;
    static std::vector<AnimSource> s_out;
    const int frame = ImGui::GetCurrentContext() ? ImGui::GetFrameCount() : -1;
    if (frame >= 0 && frame == s_frame && app == s_app) return s_out;
    std::vector<AnimSource>& out = s_out;
    out.clear();
    std::vector<uint64_t> named;
    for (const watch::Player& w : watch::players()) {
        if (!w.player) continue;
        out.push_back(AnimSource{ "w:" + w.name, w.name, w.player, w.instance, w.clips, w.rig });
        if (w.instance) named.push_back(w.instance);
    }
    if (auto* models = app ? app->getModule<ModelModule>() : nullptr) {
        // A crowd shares a few models: name, clips and rig once per model.
        struct PerModel {
            std::string stem;
            AnimationSet* clips = nullptr;
            const ModelData* rig = nullptr;
        };
        std::unordered_map<ModelModule::ModelId, PerModel> perModel;
        // Walking every instance is the cost in a big scene (tens of thousands,
        // spread over memory): do that twice a second, and in between ask
        // only the ones that had a player whether they still do.
        static std::vector<std::pair<ModelModule::InstanceId, AnimPlayer*>> s_animated;
        static int s_scanned = -1000;
        if (frame < 0 || app != s_app || frame - s_scanned >= 30 || frame < s_scanned) {
            s_animated = models->animatedInstances();
            s_scanned = frame;
        } else {
            for (auto& [id, p] : s_animated) p = models->findAnimPlayer(id);
        }
        out.reserve(out.size() + s_animated.size());
        for (const auto& [id, p] : s_animated) {
            if (!p) continue;
            if (std::find(named.begin(), named.end(), uint64_t(id)) != named.end()) continue;
            const auto model = models->instanceModel(id);
            auto [it, fresh] = perModel.try_emplace(model);
            if (fresh) {
                const std::string path = models->modelPath(model);
                it->second.stem = path.empty() ? std::string("model") : std::filesystem::path(path).stem().string();
                it->second.clips = models->animationSet(model).get();
                it->second.rig = models->model(model);
            }
            const std::string num = std::to_string(id);
            out.push_back(AnimSource{ "m:" + num, it->second.stem + " #" + num, p, uint64_t(id), it->second.clips, it->second.rig });
        }
    }
    s_app = app;
    s_frame = frame;
    return out;
}

bool EditorModule::showAnimation(const std::string& name) {
    openView(Workspace::Animation);
    AnimViewState& a = animView();
    a.sources = animSources(m_app);
    m_showAnimation = true;
    m_prefs.showPanel = true;
    focusWindow(kAnimation);
    if (name.empty()) return !a.sources.empty();
    const std::string want = lower(name);
    // The same name first ("crate #12" is not "crate #123"), then a part of one.
    for (int pass = 0; pass < 2; ++pass)
        for (const AnimSource& s : a.sources)
            if (pass == 0 ? lower(s.label) == want : lower(s.label).find(want) != std::string::npos) {
                a.picked = s.key;
                a.state = -1;
                return true;
            }
    return false;
}

std::string EditorModule::animationShown() const {
    if (!m_animView || !m_animView->player) return std::string();
    AnimPlayer& p = *m_animView->player;
    std::string s = m_animView->label;
    if (p.layerCount() > 0)
        if (AnimState* cur = p.layer(0).current()) s += ": " + (cur->key().empty() ? shortClip(cur->clip() >= 0 ? p.set().clipName(cur->clip()) : "") : cur->key());
    return s;
}

void EditorModule::watchForAnimation(const std::string& name) {
    animView().want = name;
    animView().wantFrames = 0;
}

void EditorModule::setTallPanel(bool tall) {
    m_tallPanel = tall;
    m_tallFrames = 3; // applied again for a few frames: a layout loaded from imgui.ini can set the size back once
    applyTallPanel();
}

void EditorModule::applyTallPanel() {
    const bool tall = m_tallPanel;
    // The bottom panel is the dock node the Problems window sits in (any of
    // its tabs would do): its height is kept in SizeRef, the middle takes the rest.
    for (const char* id : { kAnimation, kMachine, kClips, kLook, kCloth, kProblems, kOutput }) {
        ImGuiWindow* w = nullptr;
        for (ImGuiWindow* win : GImGui->Windows)
            if (std::strstr(win->Name, id) && !(win->Flags & ImGuiWindowFlags_ChildWindow && !win->DockNode)) {
                w = win;
                break;
            }
        if (!w || !w->DockNode) continue;
        ImGuiDockNode* node = w->DockNode;
        const float viewH = ImGui::GetMainViewport()->WorkSize.y;
        ImGui::DockBuilderSetNodeSize(node->ID, ImVec2(node->Size.x, std::round(viewH * (tall ? 0.52f : 0.28f))));
        return;
    }
}

void EditorModule::animationPanel() {
    AnimViewState& a = animView();
    if (!a.want.empty() && m_openFrames >= 3) { // once the layout has its panels docked
        if (showAnimation(a.want))
            a.want.clear();
        else if (++a.wantFrames > 600) {
            log::get(name())->warn("Animation panel: no player named like '{}' turned up", a.want);
            a.want.clear();
        }
    }
    // Every frame, shown or not: the list, the pick, and the events (so the log has them when it is opened).
    { KKE_PROFILE_SCOPE("Editor.p.anim.sources"); a.sources = animSources(m_app); }
    // A model picked in the scene that has a player: show it.
    const bool sceneModel = m_hasSelection && m_selected.kind == Item::Kind::Model;
    if (sceneModel && (!a.lastSceneModel || a.lastSceneId != m_selected.id)) {
        for (const AnimSource& s : a.sources)
            if (s.instance == m_selected.id) {
                a.picked = s.key;
                a.state = -1;
            }
    }
    a.lastSceneModel = sceneModel;
    a.lastSceneId = sceneModel ? m_selected.id : 0;
    a.player = nullptr;
    for (const AnimSource& s : a.sources)
        if (s.key == a.picked) {
            a.player = s.player;
            a.label = s.label;
        }
    if (!a.player && !a.sources.empty()) {
        a.picked = a.sources.front().key;
        a.player = a.sources.front().player;
        a.label = a.sources.front().label;
        a.state = -1;
    }
    // Freeze belongs to one player: let go of it when that one is gone or another is shown.
    if (a.frozen && a.frozenPlayer != a.player) {
        bool alive = false;
        for (const AnimSource& s : a.sources) alive = alive || s.player == a.frozenPlayer;
        if (alive && a.frozenPlayer) a.frozenPlayer->speed = a.speedBefore;
        a.frozen = false;
        a.frozenPlayer = nullptr;
    }
    if (a.logged != a.player) {
        a.log.clear();
        a.logged = a.player;
        a.seenUpdates = a.player ? a.player->updates() : 0;
    }
    if (a.player && a.player->updates() != a.seenUpdates) {
        a.log.feed(a.player->events(), double(ImGui::GetIO().DeltaTime));
        a.seenUpdates = a.player->updates();
    }

    if (!m_showAnimation) return;
    const std::string title = std::string(ui::utf8(nf::CodPerson).s) + "  Animation" + kAnimation;
    if (!ImGui::Begin(title.c_str(), &m_showAnimation)) {
        ImGui::End();
        return;
    }
    const float fs = ImGui::GetFontSize();
    // The toolbar: which player, freeze, speed, taller.
    ui::icon(nf::CodPerson, ui::colour(ui::Colour::Orange));
    ImGui::SameLine();
    ImGui::SetNextItemWidth(fs * 13.0f);
    if (ImGui::BeginCombo("##player", a.player ? a.label.c_str() : "No animation player")) {
        for (const AnimSource& s : a.sources) {
            const bool sel = s.key == a.picked;
            if (ImGui::Selectable(s.label.c_str(), sel)) {
                a.picked = s.key;
                a.state = -1;
            }
            ui::itemTip("%s", s.key[0] == 'w' ? "Named by the game (kke/LiveWatch.h)." : "A model a script placed and animates (anim.*).");
        }
        if (a.sources.empty()) ImGui::TextDisabled("Nothing is animated now.");
        ImGui::EndCombo();
    }
    ui::explain("Player", "Which animation player to show: the game's own (the starter game's \"Player\") or a model a script animates. Picking a model "
                          "in the scene shows its player.");
    if (a.player) {
        AnimPlayer& p = *a.player;
        ImGui::SameLine();
        bool frozen = a.frozen;
        ui::pushIconTint(ui::colour(frozen ? ui::Colour::Warn : ui::Colour::Info));
        if (ui::toggle(nf::CodDebugPause, "Freeze", &frozen, "Freeze",
                       "Holds the pose: the player's speed goes to 0 while the game runs on. Drag a state's time bar to scrub it then. Off gives its "
                       "speed back.")) {
            if (frozen) {
                a.speedBefore = p.speed;
                p.speed = 0.0f;
                a.frozenPlayer = &p;
            } else if (a.frozenPlayer == &p) {
                p.speed = a.speedBefore;
                a.frozenPlayer = nullptr;
            }
            a.frozen = frozen;
        }
        ui::popIconTint();
        ImGui::SameLine();
        ImGui::BeginDisabled(a.frozen);
        ImGui::SetNextItemWidth(fs * 7.0f);
        float speed = p.speed;
        if (ImGui::SliderFloat("##speed", &speed, 0.0f, 2.0f, "speed x%.2f")) p.speed = speed;
        ui::explain("Speed", "The whole player's speed: 0.25 to watch a blend or a fade slowly, 1 as the game plays it. Live only: not saved. "
                             "Ctrl+click to type a value.");
        ImGui::SameLine();
        if (ui::iconButton(nf::CodDebugRestart, "##speed1", "Speed 1", "Back to normal speed.")) p.speed = 1.0f;
        ImGui::EndDisabled();
        ImGui::SameLine();
        ImGui::TextDisabled("|");
        ImGui::SameLine();
        const std::vector<editor::AnimLayerRow> layers = editor::animLayers(p);
        const size_t states = p.stateCount();
        ImGui::TextColored(colourVec(ui::Colour::Muted), "%d layer%s, %zu state%s, %zu clips", int(layers.size()), layers.size() == 1 ? "" : "s", states,
                           states == 1 ? "" : "s", p.set().clipCount());
    }
    ImGui::SameLine(ui::contentRight() - ImGui::GetFrameHeight());
    bool tall = m_tallPanel;
    if (ui::toggle(tall ? nf::CodScreenNormal : nf::CodScreenFull, "##tall", &tall, "Taller panel",
                   "Makes the bottom panel about half the window (the scene view shrinks above it); again to put it back.")) setTallPanel(tall);

    if (!a.player) {
        ImGui::Dummy(ImVec2(0, fs * 0.5f));
        ImGui::PushTextWrapPos(0.0f);
        ImGui::TextDisabled("Nothing is animated now. The starter game's body shows as \"Player\"; models a script animates with anim.play show by name. "
                            "A game's own player shows once it adds it with kke::watch::add (kke/LiveWatch.h).");
        ImGui::PopTextWrapPos();
        ImGui::End();
        return;
    }
    // The states on the left, the picked mixer, parameters, events and clips on the right.
    const float h = ImGui::GetContentRegionAvail().y;
    const float sideW = std::max(fs * 18.0f, ImGui::GetContentRegionAvail().x * 0.36f);
    ImGui::BeginChild("##animrows", ImVec2(ImGui::GetContentRegionAvail().x - sideW - ImGui::GetStyle().ItemSpacing.x, h), ImGuiChildFlags_None);
    animList(h);
    ImGui::EndChild();
    ImGui::SameLine();
    ImGui::BeginChild("##animside", ImVec2(0, h), ImGuiChildFlags_None);
    animSide();
    ImGui::EndChild();
    ImGui::End();
}

void EditorModule::animList(float height) {
    AnimViewState& a = animView();
    AnimPlayer& p = *a.player;
    const float fs = ImGui::GetFontSize();
    const std::vector<editor::AnimLayerRow> layers = editor::animLayers(p);
    const std::vector<editor::AnimRow> rows = editor::animRows(p);
    const ImGuiTableFlags tf = ImGuiTableFlags_RowBg | ImGuiTableFlags_BordersInnerV | ImGuiTableFlags_ScrollY | ImGuiTableFlags_Resizable |
                               ImGuiTableFlags_SizingStretchProp;
    if (!ImGui::BeginTable("##states", 4, tf, ImVec2(0, height))) return;
    ImGui::TableSetupScrollFreeze(0, 1);
    ImGui::TableSetupColumn("State", ImGuiTableColumnFlags_WidthStretch, 0.34f);
    ImGui::TableSetupColumn("Weight", ImGuiTableColumnFlags_WidthStretch, 0.22f);
    ImGui::TableSetupColumn("Time", ImGuiTableColumnFlags_WidthStretch, 0.34f);
    ImGui::TableSetupColumn("Speed", ImGuiTableColumnFlags_WidthStretch, 0.10f);
    ImGui::TableHeadersRow();
    ImDrawList* dl = ImGui::GetWindowDrawList();
    const float barH = ImGui::GetFrameHeight() - 6.0f;
    auto cellBar = [&](float width) {
        const glm::vec2 at = gv(ImGui::GetCursorScreenPos());
        return std::pair<glm::vec2, glm::vec2>(at + glm::vec2(0.0f, 3.0f), at + glm::vec2(width, 3.0f + barH));
    };
    std::vector<editor::AnimLayerRow> groups = layers;
    if (std::any_of(rows.begin(), rows.end(), [](const editor::AnimRow& r) { return r.layer < 0; })) {
        editor::AnimLayerRow ready;
        ready.index = -1;
        groups.push_back(ready);
    }
    for (const editor::AnimLayerRow& l : groups) {
        if (l.index < 0) {
            // The states made but not played yet.
            ImGui::TableNextRow(ImGuiTableRowFlags_None, ImGui::GetFrameHeight());
            ImGui::TableSetBgColor(ImGuiTableBgTarget_RowBg0, ui::colour(ui::Colour::Slate, 0.35f));
            ImGui::TableSetColumnIndex(0);
            ImGui::AlignTextToFramePadding();
            ui::icon(nf::CodHistory, ui::colour(ui::Colour::Muted));
            ImGui::SameLine();
            ImGui::TextUnformatted("Ready, not played yet");
            ui::explain("Ready", "States the game made that no layer has played yet: what it can switch to (a jump, a fall, a vault). Double-click "
                                 "one to play it on the base layer.");
        }
        // The layer's own row: its weight can be dragged.
        if (l.index >= 0) {
        ImGui::TableNextRow(ImGuiTableRowFlags_None, ImGui::GetFrameHeight());
        ImGui::TableSetBgColor(ImGuiTableBgTarget_RowBg0, ui::colour(ui::Colour::Violet, 0.35f));
        ImGui::TableSetColumnIndex(0);
        ImGui::AlignTextToFramePadding();
        ui::icon(nf::CodLayers, ui::colour(ui::Colour::Lilac));
        ImGui::SameLine();
        ImGui::Text("Layer %d", l.index);
        ImGui::SameLine();
        ImGui::TextColored(colourVec(ui::Colour::Muted), "%s%s", l.index == 0 ? "base" : l.additive ? "additive" : "over the ones below",
                           l.masked ? ", masked" : "");
        ui::explain("Layer", l.index == 0 ? "The base layer: the whole body's pose."
                                          : l.additive ? "An additive layer: its clips add to the pose below (a flinch on top of a walk)."
                                                       : "A layer over the ones below: where its mask lets it, it takes over the pose by its weight.");
        ImGui::TableSetColumnIndex(1);
        {
            const float w = ImGui::GetContentRegionAvail().x;
            auto [lo, hi] = cellBar(w);
            ImGui::PushID(l.index);
            ImGui::InvisibleButton("##lw", ImVec2(w, ImGui::GetFrameHeight()));
            if (ImGui::IsItemActive()) {
                const float v = std::clamp((ImGui::GetIO().MousePos.x - lo.x) / std::max(1.0f, hi.x - lo.x), 0.0f, 1.0f);
                p.layer(l.index).setWeight(v);
            }
            ImGui::PopID();
            ui::explain("Layer weight", "How much of this layer is in the pose (0 to 1). Drag to change it, live; the game may set it again.");
            char t[32];
            std::snprintf(t, sizeof t, "%.0f%%", double(l.weight * 100.0f));
            bar(dl, lo, hi, l.weight, ui::colour(ui::Colour::Lilac, 0.75f), t);
        }
        ImGui::TableSetColumnIndex(3);
        ImGui::AlignTextToFramePadding();
        if (l.speed != 1.0f) ImGui::TextColored(colourVec(ui::Colour::Warn), "x%.2f", double(l.speed));
        }
        for (const editor::AnimRow& r : rows) {
            if (r.layer != l.index) continue;
            ImGui::TableNextRow(ImGuiTableRowFlags_None, ImGui::GetFrameHeight());
            ImGui::PushID(r.state);
            ImGui::TableSetColumnIndex(0);
            ImGui::AlignTextToFramePadding();
            const bool picked = a.state == r.state;
            const float indent = fs * (0.6f + 1.1f * float(r.depth));
            ImGui::SetCursorPosX(ImGui::GetCursorPosX() + indent);
            const ImVec2 rowStart = ImGui::GetCursorScreenPos();
            if (ImGui::Selectable("##row", picked, ImGuiSelectableFlags_SpanAllColumns | ImGuiSelectableFlags_AllowOverlap | ImGuiSelectableFlags_AllowDoubleClick,
                                  ImVec2(0, ImGui::GetFrameHeight()))) {
                a.state = r.state;
                m_inspectorFor = InspectorFor::Animation;
                m_inspectorSceneLabel = selectedLabel();
                if (ImGui::IsMouseDoubleClicked(ImGuiMouseButton_Left) && r.depth == 0) {
                    if (AnimState* s = p.get(r.state)) {
                        AnimPlay how;
                        how.fade = 0.25f;
                        how.layer = std::max(r.layer, 0);
                        p.play(*s, how);
                        log::get(name())->info("Animation: {} plays {} (fade 0.25 s)", a.label, r.label);
                    }
                }
            }
            if (ImGui::BeginPopupContextItem("##rowmenu")) {
                AnimState* s = p.get(r.state);
                if (s && r.depth == 0 && ui::menuItem(nf::CodPlay, "Play (fade 0.25 s)", nullptr, false, "Fades this state in on its layer.")) {
                    AnimPlay how;
                    how.fade = 0.25f;
                    how.layer = std::max(r.layer, 0);
                    p.play(*s, how);
                }
                if (s && r.depth == 0 && ui::menuItem(nf::CodDebugStepInto, "Play now", nullptr, false, "Switches to it at once, no fade.")) {
                    AnimPlay how;
                    how.fade = 0.0f;
                    how.layer = std::max(r.layer, 0);
                    p.play(*s, how);
                }
                if (s && ui::menuItem(nf::CodDebugRestart, "Restart", nullptr, false, "Puts its time back to the start.")) s->setNormalizedTime(0.0f);
                if (s && ui::menuItem(s->isPlaying() ? nf::CodDebugPause : nf::CodDebugContinue, s->isPlaying() ? "Pause it" : "Resume it", nullptr, false,
                                      "Stops (or starts again) this state's own time; the others run on."))
                    s->isPlaying() ? s->pause() : s->resume();
                ImGui::EndPopup();
            }
            {
                std::string why = std::string(editor::animKindName(r.kind)) + ". " + kindWhy(r.kind);
                if (!r.clip.empty() && shortClip(r.clip) != r.label) why += "\nClip: " + shortClip(r.clip);
                if (r.current) why += "\nThe layer's current state: what it fades to.";
                if (r.copy) why += "\nA copy of a state played again from the start while it still showed: it fades out, then goes.";
                why += "\nClick to see it in the inspector; double-click (or right-click) to play it.";
                ui::explain(r.label.c_str(), why.c_str());
            }
            ImGui::SetCursorScreenPos(rowStart);
            ui::icon(kindIcon(r.kind), ui::colour(kindColour(r.kind), r.shows > 0.001f ? 1.0f : 0.5f));
            ImGui::SameLine();
            ImGui::TextColored(colourVec(r.shows > 0.001f ? ui::Colour::Mist : ui::Colour::Muted), "%s", r.label.c_str());
            if (r.current) {
                ImGui::SameLine();
                ui::icon(nf::CodDebugStackframeActive, ui::colour(ui::Colour::Good));
            }
            if (r.copy) {
                ImGui::SameLine();
                ImGui::TextColored(colourVec(ui::Colour::Muted), "(copy)");
            }
            // Weight: how much shows (filled), with its own weight's target as a tick while it fades.
            ImGui::TableSetColumnIndex(1);
            {
                const float w = ImGui::GetContentRegionAvail().x;
                auto [lo, hi] = cellBar(w);
                char t[48];
                if (r.depth == 0 && r.fading)
                    std::snprintf(t, sizeof t, "%.0f%% %s %.0f%%", double(r.weight * 100.0f), r.target > r.weight ? ">" : "<", double(r.target * 100.0f));
                else if (r.depth == 0)
                    std::snprintf(t, sizeof t, "%.0f%%", double(r.weight * 100.0f));
                else
                    std::snprintf(t, sizeof t, "mix %.0f%%", double(r.mix * 100.0f));
                const ui::Colour tint = r.depth > 0 ? ui::Colour::Lime : r.fading ? (r.target > r.weight ? ui::Colour::Info : ui::Colour::Warn) : r.current ? ui::Colour::Good : ui::Colour::Slate;
                bar(dl, lo, hi, r.depth == 0 ? r.weight : r.mix, ui::colour(tint, 0.7f), t, r.depth == 0 && r.fading ? r.target : -1.0f);
                ImGui::Dummy(ImVec2(w, ImGui::GetFrameHeight()));
                ui::explain("Weight", r.depth == 0 ? "Its weight on the layer (0 to 1). While it fades the tick is where it is going: blue going up, yellow "
                                                     "going down."
                                                   : "Its share in the mixer this frame, from where the mixer's parameter is.");
            }
            // Time: where it is through the clip, its events as ticks.
            ImGui::TableSetColumnIndex(2);
            {
                const float w = ImGui::GetContentRegionAvail().x;
                auto [lo, hi] = cellBar(w);
                const float n = r.loop ? r.normalized - std::floor(r.normalized) : std::clamp(r.normalized, 0.0f, 1.0f);
                char t[64];
                std::snprintf(t, sizeof t, "%.2f / %.2f s%s", double(r.loop ? n * r.length : r.time), double(r.length), r.loop ? "  loop" : "");
                bar(dl, lo, hi, n, ui::colour(kindColour(r.kind), 0.45f), t);
                for (size_t e = 0; e < r.events.size(); ++e) {
                    const float x = lo.x + (hi.x - lo.x) * std::clamp(r.events[e], 0.0f, 1.0f);
                    dl->AddTriangleFilled(ImVec2(x - 3.5f, lo.y - 1.0f), ImVec2(x + 3.5f, lo.y - 1.0f), ImVec2(x, lo.y + 5.0f), ui::colour(ui::Colour::Magenta));
                }
                if (r.endTime < 1.0f) {
                    const float x = lo.x + (hi.x - lo.x) * r.endTime;
                    ui::line(dl, ImVec2(x, lo.y), ImVec2(x, hi.y), ui::colour(ui::Colour::Muted), 1.5f);
                }
                ImGui::InvisibleButton("##time", ImVec2(w, ImGui::GetFrameHeight()));
                if (ImGui::IsItemActive() && a.frozen && r.depth == 0)
                    if (AnimState* s = p.get(r.state)) s->setNormalizedTime(std::clamp((ImGui::GetIO().MousePos.x - lo.x) / std::max(1.0f, hi.x - lo.x), 0.0f, 0.999f));
                if (ImGui::IsItemHovered() && !r.events.empty()) {
                    // Which event is under the mouse.
                    const float mx = ImGui::GetIO().MousePos.x;
                    for (size_t e = 0; e < r.events.size(); ++e)
                        if (std::abs(lo.x + (hi.x - lo.x) * r.events[e] - mx) < 6.0f) ImGui::SetTooltip("Event \"%s\" at %.0f%%", r.eventNames[e].c_str(), double(r.events[e] * 100.0f));
                }
                ui::explain("Time", a.frozen ? "Where it is through its clip. Frozen: drag across the bar to scrub it (its layer's own states)."
                                             : "Where it is through its clip; the pink marks are its events (rest the mouse on one for its name). Freeze, then drag "
                                               "here, to scrub.");
            }
            ImGui::TableSetColumnIndex(3);
            ImGui::AlignTextToFramePadding();
            if (!r.playing)
                ImGui::TextColored(colourVec(ui::Colour::Muted), "paused");
            else if (r.speed == 0.0f)
                ImGui::TextColored(colourVec(ui::Colour::Muted), "held");
            else
                ImGui::TextColored(colourVec(r.speed == 1.0f ? ui::Colour::Muted : ui::Colour::Warn), "x%.2f", double(r.speed));
            if (r.speed == 0.0f) ui::explain("Held", "Its own speed is 0: the game sets its time itself (a vault or climb follows the move's progress).");
            ImGui::PopID();
        }
    }
    ImGui::EndTable();
}

void EditorModule::animSide() {
    AnimViewState& a = animView();
    AnimPlayer& p = *a.player;
    const float fs = ImGui::GetFontSize();
    const std::vector<editor::AnimRow> rows = editor::animRows(p);
    // The mixer to show: the picked state's (or its mixer's), else the base layer's current state if it is one.
    const editor::AnimRow* mixRow = nullptr;
    if (const editor::AnimRow* r = findRow(rows, a.state)) mixRow = r->children > 0 ? r : findRow(rows, r->parent);
    if (!mixRow && p.layerCount() > 0)
        if (AnimState* cur = p.layer(0).current(); cur && cur->isMixer()) mixRow = findRow(rows, cur->id());
    if (!ImGui::BeginTabBar("##animside")) return;
    auto tab = [&](int i, const char* label, const char* tip) {
        const ImGuiTabItemFlags f = a.sideTabWanted && a.sideTab == i ? ImGuiTabItemFlags_SetSelected : 0;
        const bool open = ImGui::BeginTabItem(label, nullptr, f);
        ui::tip(tip);
        return open;
    };
    const std::string mixLabel = std::string(ui::utf8(nf::CodSymbolRuler).s) + " Mixer###mixer";
    if (tab(0, mixLabel.c_str(), "The picked blend state: how much of each clip plays for its parameter's value.")) {
        ImDrawList* dl = ImGui::GetWindowDrawList();
        AnimState* m = mixRow ? p.get(mixRow->state) : nullptr;
        if (!m || !m->isMixer()) {
            ImGui::PushTextWrapPos(0.0f);
            ImGui::TextDisabled("Pick a mixer (or one of its children) on the left to see where its parameter sits among its clips.");
            ImGui::PopTextWrapPos();
        } else {
            std::vector<const editor::AnimRow*> kids;
            for (const auto& r : rows)
                if (r.parent == m->id()) kids.push_back(&r);
            const std::string& bound = m->boundParameter();
            ImGui::TextColored(colourVec(kindColour(m->kind())), "%s", mixRow->label.c_str());
            ImGui::SameLine();
            ImGui::TextColored(colourVec(ui::Colour::Muted), "%s%s%s", editor::animKindName(m->kind()), bound.empty() ? "" : ", follows ", mixRow->parameter.c_str());
            const glm::vec2 avail = gv(ImGui::GetContentRegionAvail());
            if (m->kind() == AnimState::Kind::LinearMixer) {
                const float param = m->parameter();
                const editor::AxisRange axis = editor::mixerAxis(m->thresholds(), param);
                const float plotH = std::min(avail.y - fs * 0.5f, fs * 6.5f);
                const glm::vec2 lo = gv(ImGui::GetCursorScreenPos()) + glm::vec2(fs * 0.6f, 0.0f);
                const float w = avail.x - fs * 1.2f;
                ImGui::InvisibleButton("##axis", ImVec2(avail.x, plotH));
                const bool active = ImGui::IsItemActive();
                const float axisY = lo.y + plotH * 0.55f;
                dl->AddRectFilled(iv(lo - glm::vec2(fs * 0.6f, 0.0f)), ImVec2(lo.x + w + fs * 0.6f, lo.y + plotH), ui::colour(ui::Colour::Night, 0.8f), 4.0f);
                ui::line(dl, ImVec2(lo.x, axisY), ImVec2(lo.x + w, axisY), ui::colour(ui::Colour::Slate), 2.0f);
                const float barMax = plotH * 0.42f;
                for (size_t i = 0; i < kids.size(); ++i) {
                    const float x = lo.x + w * axis.at(kids[i]->threshold);
                    const float bh = barMax * kids[i]->mix;
                    dl->AddRectFilled(ImVec2(x - fs * 0.35f, axisY - bh), ImVec2(x + fs * 0.35f, axisY), ui::colour(ui::Colour::Lime, 0.75f), 2.0f);
                    ui::line(dl, ImVec2(x, axisY - 3.0f), ImVec2(x, axisY + 4.0f), ui::colour(ui::Colour::Mist), 2.0f);
                    const std::string name = shortClip(kids[i]->clip.empty() ? kids[i]->label : kids[i]->clip);
                    char t[96];
                    std::snprintf(t, sizeof t, "%s %g", name.c_str(), double(kids[i]->threshold));
                    const ImVec2 ts = ImGui::CalcTextSize(t);
                    const float tx = std::clamp(x - ts.x * 0.5f, lo.x - fs * 0.5f, lo.x + w + fs * 0.5f - ts.x);
                    dl->AddText(ImVec2(tx, axisY + 6.0f + float(i % 2) * ts.y), ui::colour(kids[i]->mix > 0.01f ? ui::Colour::Mist : ui::Colour::Muted), t);
                }
                const float px = lo.x + w * axis.at(param);
                ui::line(dl, ImVec2(px, lo.y + 4.0f), ImVec2(px, axisY + 2.0f), ui::colour(ui::Colour::Orange), 2.0f);
                dl->AddTriangleFilled(ImVec2(px - 6.0f, lo.y + 2.0f), ImVec2(px + 6.0f, lo.y + 2.0f), ImVec2(px, lo.y + 11.0f), ui::colour(ui::Colour::Orange));
                char pt[48];
                std::snprintf(pt, sizeof pt, "%.2f", double(param));
                dl->AddText(ImVec2(px + 8.0f, lo.y + 1.0f), ui::colour(ui::Colour::Orange), pt);
                if (active) {
                    const float v = axis.value(std::clamp((ImGui::GetIO().MousePos.x - lo.x) / std::max(1.0f, w), 0.0f, 1.0f));
                    bound.empty() ? m->setParameter(v) : p.setParameter(bound, v);
                }
                ui::explain("Mixer axis", "Each clip sits at its threshold (the lime bar is its share now); the orange mark is the parameter. Drag to move "
                                          "it. A game that sets the parameter every frame (the starter game's ground speed) takes it back when you let go.");
            } else if (m->kind() == AnimState::Kind::Mixer2D) {
                const glm::vec2 param = m->parameter2();
                const editor::PlaneRange plane = editor::mixerPlane(m->points(), param, m->polar);
                const float side = std::max(fs * 4.0f, std::min(avail.x, avail.y - fs * 0.5f));
                const glm::vec2 lo = gv(ImGui::GetCursorScreenPos()) + glm::vec2((avail.x - side) * 0.5f, 0.0f);
                ImGui::SetCursorScreenPos(iv(lo));
                ImGui::InvisibleButton("##plane", ImVec2(side, side));
                const bool active = ImGui::IsItemActive();
                dl->AddRectFilled(iv(lo), iv(lo + glm::vec2(side)), ui::colour(ui::Colour::Night, 0.8f), 4.0f);
                auto toScreen = [&](glm::vec2 v) {
                    const glm::vec2 t = plane.at(v);
                    return lo + glm::vec2(t.x, 1.0f - t.y) * side;
                };
                const glm::vec2 o = toScreen(glm::vec2(0.0f));
                ui::line(dl, ImVec2(lo.x, o.y), ImVec2(lo.x + side, o.y), ui::colour(ui::Colour::Slate, 0.7f));
                ui::line(dl, ImVec2(o.x, lo.y), ImVec2(o.x, lo.y + side), ui::colour(ui::Colour::Slate, 0.7f));
                for (const editor::AnimRow* k : kids) {
                    const glm::vec2 s = toScreen(k->at);
                    dl->AddCircleFilled(iv(s), 3.0f + fs * 0.6f * std::sqrt(k->mix), ui::colour(ui::Colour::Cyan, 0.35f + 0.6f * k->mix));
                    dl->AddCircle(iv(s), 3.0f, ui::colour(ui::Colour::Mist));
                    dl->AddText(ImVec2(s.x + 5.0f, s.y - fs * 0.5f), ui::colour(k->mix > 0.01f ? ui::Colour::Mist : ui::Colour::Muted),
                                shortClip(k->clip.empty() ? k->label : k->clip).c_str());
                }
                const glm::vec2 ps = toScreen(param);
                dl->AddCircleFilled(iv(ps), 5.0f, ui::colour(ui::Colour::Orange));
                if (active) {
                    const glm::vec2 m01 = (gv(ImGui::GetIO().MousePos) - lo) / side;
                    const glm::vec2 v = plane.value(glm::vec2(std::clamp(m01.x, 0.0f, 1.0f), 1.0f - std::clamp(m01.y, 0.0f, 1.0f)));
                    if (m->boundParameter().empty())
                        m->setParameter2(v);
                    else {
                        p.setParameter(m->boundParameter(), v.x);
                        if (!m->boundParameterY().empty()) p.setParameter(m->boundParameterY(), v.y);
                    }
                }
                ui::explain("Mixer plane", "Each clip at its point (the bigger the dot, the more it shows); the orange dot is the parameter. Drag to move it.");
            } else {
                for (const editor::AnimRow* k : kids) {
                    ImGui::PushID(k->state);
                    float w = k->mix;
                    ImGui::SetNextItemWidth(-FLT_MIN);
                    if (ImGui::SliderFloat("##w", &w, 0.0f, 1.0f, (shortClip(k->label) + " %.2f").c_str())) {
                        for (int i = 0; i < m->childCount(); ++i)
                            if (m->child(i) && m->child(i)->id() == k->state) m->setChildWeight(i, w);
                    }
                    ui::explain("Child weight", "A manual mixer's child: the game sets these itself. Drag to try a mix (live; the game may set it again).");
                    ImGui::PopID();
                }
            }
        }
        ImGui::EndTabItem();
    }
    const std::string parLabel = std::string(ui::utf8(nf::CodSymbolParameter).s) + " Parameters###params";
    if (tab(1, parLabel.c_str(), "The machine's parameters (speed, grounded, aim...): see them change live, or set them by hand.")) {
        const auto& params = p.parameters();
        if (params.empty()) {
            ImGui::PushTextWrapPos(0.0f);
            ImGui::TextDisabled("No named parameters: its mixers are given their numbers straight (the starter game's \"move\" gets the ground speed).");
            ImGui::PopTextWrapPos();
        }
        std::vector<std::string> names;
        names.reserve(params.size());
        for (const auto& [n, v] : params) names.push_back(n);
        std::sort(names.begin(), names.end());
        if (!names.empty() && ImGui::BeginTable("##params", 2, ImGuiTableFlags_SizingStretchProp | ImGuiTableFlags_RowBg)) {
            ImGui::TableSetupColumn("name", ImGuiTableColumnFlags_WidthStretch, 0.4f);
            ImGui::TableSetupColumn("value", ImGuiTableColumnFlags_WidthStretch, 0.6f);
            for (const std::string& n : names) {
                ImGui::TableNextRow();
                ImGui::TableSetColumnIndex(0);
                ImGui::AlignTextToFramePadding();
                ui::icon(nf::CodSymbolNumeric, ui::colour(ui::Colour::Lime));
                ImGui::SameLine();
                ImGui::TextUnformatted(n.c_str());
                ImGui::TableSetColumnIndex(1);
                float v = p.parameter(n);
                ImGui::SetNextItemWidth(-FLT_MIN);
                ImGui::PushID(n.c_str());
                if (ImGui::DragFloat("##v", &v, 0.02f)) p.setParameter(n, v);
                ImGui::PopID();
                ui::explain(n.c_str(), "A player parameter mixers follow (anim.set in Lua). Drag to change it, live; a game that sets it every frame takes it back.");
            }
            ImGui::EndTable();
        }
        ImGui::EndTabItem();
    }
    char evLabel[64];
    std::snprintf(evLabel, sizeof evLabel, "%s Events (%zu)###events", ui::utf8(nf::CodSymbolEvent).s, a.log.entries().size());
    if (tab(2, evLabel, "The clip events fired so far (footsteps, hits, sounds), newest first.")) {
        if (ui::button(nf::CodClearAll, "Clear##events", "Forget the events listed so far.")) a.log.clear();
        ImGui::SameLine();
        ImGui::TextColored(colourVec(ui::Colour::Muted), "newest first, seconds ago");
        if (ImGui::BeginTable("##events", 3, ImGuiTableFlags_SizingStretchProp | ImGuiTableFlags_RowBg | ImGuiTableFlags_ScrollY,
                              ImVec2(0, ImGui::GetContentRegionAvail().y))) {
            ImGui::TableSetupColumn("ago", ImGuiTableColumnFlags_WidthFixed, fs * 3.5f);
            ImGui::TableSetupColumn("state", ImGuiTableColumnFlags_WidthStretch, 0.5f);
            ImGui::TableSetupColumn("event", ImGuiTableColumnFlags_WidthStretch, 0.5f);
            const auto& es = a.log.entries();
            for (auto it = es.rbegin(); it != es.rend(); ++it) {
                ImGui::TableNextRow();
                ImGui::TableSetColumnIndex(0);
                ImGui::TextColored(colourVec(ui::Colour::Muted), "%.1f", a.log.now() - it->time);
                ImGui::TableSetColumnIndex(1);
                ImGui::TextUnformatted(it->key.empty() ? ("state " + std::to_string(it->state)).c_str() : it->key.c_str());
                ImGui::TableSetColumnIndex(2);
                ImGui::TextColored(colourVec(it->end ? ui::Colour::Muted : ui::Colour::Magenta), "%s", it->end ? "end" : it->name.c_str());
            }
            ImGui::EndTable();
        }
        if (a.log.entries().empty()) ImGui::TextDisabled("No events yet: they come from states' events (anim.event) and their ends.");
        ImGui::EndTabItem();
    }
    const std::string clipLabel = std::string(ui::utf8(nf::CodPlayCircle).s) + " Clips###clips";
    if (tab(3, clipLabel.c_str(), "Every clip the model has: length, loop, and which states play it.")) {
        ImGui::SetNextItemWidth(-FLT_MIN);
        ImGui::InputTextWithHint("##clipfilter", "Filter clips (words, any case)", a.clipFilter, sizeof a.clipFilter);
        ui::explain("Filter", "Show the clips whose names have every word in them.");
        const std::vector<int> clips = editor::findClips(p.set(), a.clipFilter);
        if (ImGui::BeginTable("##clips", 3, ImGuiTableFlags_SizingStretchProp | ImGuiTableFlags_RowBg | ImGuiTableFlags_ScrollY,
                              ImVec2(0, ImGui::GetContentRegionAvail().y))) {
            ImGui::TableSetupColumn("play", ImGuiTableColumnFlags_WidthFixed, ImGui::GetFrameHeight());
            ImGui::TableSetupColumn("name", ImGuiTableColumnFlags_WidthStretch, 0.8f);
            ImGui::TableSetupColumn("length", ImGuiTableColumnFlags_WidthFixed, fs * 3.5f);
            ImGuiListClipper clipper;
            clipper.Begin(int(clips.size()));
            while (clipper.Step())
                for (int i = clipper.DisplayStart; i < clipper.DisplayEnd; ++i) {
                    const int c = clips[size_t(i)];
                    ImGui::TableNextRow();
                    ImGui::PushID(c);
                    ImGui::TableSetColumnIndex(0);
                    ui::pushIconTint(ui::colour(ui::Colour::Good));
                    if (ui::iconButton(nf::CodPlay, "##play", "Play it",
                                       "Fades this clip in on the base layer (0.25 s). A game that picks its clip every frame (the starter game's body) "
                                       "plays its own back at once; models a script animates keep it until the script plays another.")) {
                        AnimPlay how;
                        how.fade = 0.25f;
                        p.play(c, how);
                        log::get(name())->info("Animation: {} plays clip {}", a.label, shortClip(p.set().clipName(c)));
                    }
                    ui::popIconTint();
                    ImGui::TableSetColumnIndex(1);
                    ImGui::AlignTextToFramePadding();
                    ImGui::TextUnformatted(shortClip(p.set().clipName(c)).c_str());
                    ImGui::TableSetColumnIndex(2);
                    ImGui::TextColored(colourVec(ui::Colour::Muted), "%.2f s", double(p.set().duration(c)));
                    ImGui::PopID();
                }
            ImGui::EndTable();
        }
        ImGui::EndTabItem();
    }
    a.sideTabWanted = false;
    ImGui::EndTabBar();
}

bool EditorModule::animInspector() {
    if (m_inspectorFor != InspectorFor::Animation) return false;
    if (selectedLabel() != m_inspectorSceneLabel) {
        m_inspectorFor = InspectorFor::Scene;
        return false;
    }
    AnimViewState& a = animView();
    if (!a.player) return false;
    AnimPlayer& p = *a.player;
    AnimState* s = p.get(a.state);
    if (!s) return false;
    const std::vector<editor::AnimRow> rows = editor::animRows(p);
    const editor::AnimRow* r = findRow(rows, a.state);
    if (!r) return false;
    const float fs = ImGui::GetFontSize();
    ui::pushIconTint(ui::colour(kindColour(r->kind)));
    ui::heading(kindIcon(r->kind), r->label.c_str());
    ui::popIconTint();
    if (r->layer >= 0)
        ImGui::TextColored(colourVec(ui::Colour::Muted), "%s on layer %d of %s", editor::animKindName(r->kind), r->layer, a.label.c_str());
    else
        ImGui::TextColored(colourVec(ui::Colour::Muted), "%s of %s, not played yet", editor::animKindName(r->kind), a.label.c_str());
    ImGui::Separator();
    auto row = [&](const char* name, const char* tip) {
        ImGui::TableNextRow();
        ImGui::TableSetColumnIndex(0);
        ImGui::AlignTextToFramePadding();
        ImGui::TextUnformatted(name);
        if (tip) ui::itemTip("%s", tip);
        ImGui::TableSetColumnIndex(1);
    };
    if (ImGui::BeginTable("##animstate", 2, ImGuiTableFlags_SizingStretchProp)) {
        ImGui::TableSetupColumn("name", ImGuiTableColumnFlags_WidthStretch, 0.4f);
        ImGui::TableSetupColumn("value", ImGuiTableColumnFlags_WidthStretch, 0.6f);
        if (!r->clip.empty()) {
            row("Clip", "The clip it plays (its name in the file).");
            ImGui::TextWrapped("%s", r->clip.c_str());
        }
        row("Weight", "Its weight on the layer, and where a fade is taking it.");
        if (r->depth > 0)
            ImGui::Text("mix %.0f%%", double(r->mix * 100.0f));
        else if (r->fading)
            ImGui::TextColored(colourVec(r->target > r->weight ? ui::Colour::Info : ui::Colour::Warn), "%.0f%% to %.0f%%", double(r->weight * 100.0f), double(r->target * 100.0f));
        else
            ImGui::Text("%.0f%%", double(r->weight * 100.0f));
        row("Shows", "How much of it is in the pose now: its weight, its share in the mixers above it, and its layer's weight.");
        ImGui::Text("%.0f%%", double(r->shows * 100.0f));
        row("Time", "Seconds into it, and how long one time through is.");
        if (r->loop && r->normalized >= 1.0f) {
            const float n = r->normalized - std::floor(r->normalized);
            ImGui::Text("%.2f of %.2f s (%.0f%%), time %d", double(n * r->length), double(r->length), double(n * 100.0f), int(r->normalized) + 1);
        } else {
            ImGui::Text("%.2f of %.2f s (%.0f%%)", double(r->time), double(r->length), double(r->normalized * 100.0f));
        }
        row("Speed", "Its own speed: 1 as made, 0 holds it (the game sets its time), negative plays it backwards. Live only.");
        ImGui::SetNextItemWidth(-FLT_MIN);
        ImGui::DragFloat("##speed", &s->speed, 0.01f, -3.0f, 3.0f, "x%.2f");
        row("Loop", "Starts again at the end; off, it stops on its last frame.");
        ImGui::Checkbox("##loop", &s->loop);
        row("Playing", "Its own time runs (Pause stops it alone).");
        if (ui::button(s->isPlaying() ? nf::CodDebugPause : nf::CodDebugContinue, s->isPlaying() ? "Pause" : "Resume",
                       "Stops or starts this state's own time; the others run on."))
            s->isPlaying() ? s->pause() : s->resume();
        if (r->children > 0) {
            row("Follows", "The player parameter(s) this mixer reads every update (anim.set); none: the game gives it the number.");
            ImGui::TextUnformatted(r->parameter.empty() ? "(given by the game)" : r->parameter.c_str());
            row("Children", nullptr);
            ImGui::Text("%d", r->children);
        }
        ImGui::EndTable();
    }
    if (!r->events.empty()) {
        ImGui::Dummy(ImVec2(0, fs * 0.3f));
        ui::heading(nf::CodSymbolEvent, "Events");
        for (size_t e = 0; e < r->events.size(); ++e) {
            ImGui::TextColored(colourVec(ui::Colour::Magenta), "%s", r->eventNames[e].c_str());
            ImGui::SameLine();
            ImGui::TextColored(colourVec(ui::Colour::Muted), "at %.0f%%", double(r->events[e] * 100.0f));
        }
    }
    ImGui::Dummy(ImVec2(0, fs * 0.3f));
    if (r->depth == 0) {
        if (ui::button(nf::CodPlay, "Play it (fade 0.25 s)", "Fades it in on its layer.")) {
            AnimPlay how;
            how.fade = 0.25f;
            how.layer = std::max(r->layer, 0);
            p.play(*s, how);
        }
        ImGui::SameLine();
    }
    if (ui::button(nf::CodDebugRestart, "Restart", "Puts its time back to the start.")) s->setNormalizedTime(0.0f);
    return true;
}

} // namespace kke
