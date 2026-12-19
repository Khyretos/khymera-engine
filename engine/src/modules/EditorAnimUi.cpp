// The editor's Animation panel (phase 3, docs/EDITOR.md "The Animation
// panel"): a live AnimPlayer's layers and states in the bottom panel, the
// character still moving in the scene view above. Each state's weight (and
// where its fade is going), its time with its events on it, a mixer's
// children under it and its axis or plane with the parameter on it, the
// player's parameters, the events it fires, and its clips. Freeze holds
// the pose (the player's speed to 0) so a state's time can be scrubbed;
// the speed slider plays it slower or faster. The rows and sums are in
// khy/EditorAnim.h (tested); this file draws.
#include "khy/modules/EditorModule.h"

#include "EditorAnimSources.h"
#include "EditorWindows.h"
#include "khy/Application.h"
#include "khy/EditorAnim.h"
#include "khy/EditorIcons.h"
#include "khy/EditorUi.h"
#include "khy/LiveWatch.h"
#include "khy/Log.h"
#include "khy/Profiler.h"
#include "khy/modules/ModelModule.h"

#include <glm/glm.hpp>
#include "khy/Gui.h"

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

namespace khy {

namespace tb = ui::icons::tb;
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

glm::vec2 iv(const glm::vec2& v) { return glm::vec2(v.x, v.y); }
glm::vec2 gv(const glm::vec2& v) { return glm::vec2(v.x, v.y); }
glm::vec4 colourVec(ui::Colour c, float alpha = 1.0f) { return gui::toVec4(ui::colour(c, alpha)); }

std::string lower(std::string s) {
    for (char& c : s) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    return s;
}

ui::Icon kindIcon(AnimState::Kind k) {
    switch (k) {
    case AnimState::Kind::Clip: return tb::PlayerPlay;
    case AnimState::Kind::LinearMixer: return tb::RulerMeasure;
    case AnimState::Kind::Mixer2D: return tb::ChartDots;
    case AnimState::Kind::ManualMixer: return tb::Brackets;
    case AnimState::Kind::Custom: return tb::MathFunction;
    }
    return tb::CircleDot;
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
void bar(gui::DrawList dl, glm::vec2 lo, glm::vec2 hi, float fill, uint32_t tint, const char* text, float mark = -1.0f, uint32_t markTint = 0) {
    const float r = 3.0f;
    dl.addRectFilled(iv(lo), iv(hi), ui::colour(ui::Colour::Night, 0.95f), r);
    fill = std::clamp(fill, 0.0f, 1.0f);
    if (fill > 0.0f) dl.addRectFilled(iv(lo), glm::vec2(lo.x + (hi.x - lo.x) * fill, hi.y), tint, r);
    if (mark >= 0.0f) {
        const float x = lo.x + (hi.x - lo.x) * std::clamp(mark, 0.0f, 1.0f);
        ui::line(dl, glm::vec2(x, lo.y - 1.0f), glm::vec2(x, hi.y + 1.0f), markTint ? markTint : ui::colour(ui::Colour::Mist), 2.0f);
    }
    dl.addRect(iv(lo), iv(hi), ui::colour(ui::Colour::Slate, 0.6f), r);
    if (text && *text) {
        const glm::vec2 ts = gui::calcTextSize(text);
        const glm::vec2 at(lo.x + 5.0f, (lo.y + hi.y - ts.y) * 0.5f);
        dl.addText(glm::vec2(at.x + 1.0f, at.y + 1.0f), ui::colour(ui::Colour::Night, 0.9f), text);
        dl.addText(iv(at), ui::colour(ui::Colour::Mist), text);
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

// Every player there is now: the ones games named (khy/LiveWatch.h), then the
// models scripts placed that have one (anim.*), by instance.
// Asked by several panels each frame; worked out once per frame (a crowd has
// tens of thousands of models to look through).
const std::vector<AnimSource>& animSources(Application* app) {
    static Application* s_app = nullptr;
    static int s_frame = -1;
    static std::vector<AnimSource> s_out;
    const int frame = gui::hasContext() ? gui::frameCount() : -1;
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
    // Problems and Output first: they are always in the bottom panel; a tool docked in the middle (the Clip Viewer, Windows 5d4b9a34d)
    // would otherwise have its own node resized.
    for (const char* id : { kProblems, kOutput, kAnimation, kMachine, kClips, kLook, kCloth }) {
        gui::dock::Window w;
        bool found = false;
        for (int i = 0; !found && gui::dock::windowAt(i, w); ++i)
            found = std::strstr(w.name, id) && !((w.flags & gui::WindowFlags::ChildWindow) && !w.dockNode);
        gui::dock::Node node;
        if (!found || !gui::dock::node(w.dockNode, node)) continue;
        const float viewH = gui::mainViewport()->workSize.y;
        gui::dock::setSize(node.id, glm::vec2(node.size.x, std::round(viewH * (tall ? 0.52f : 0.28f))));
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
    { KHY_PROFILE_SCOPE("Editor.p.anim.sources"); a.sources = animSources(m_app); }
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
        a.log.feed(a.player->events(), double(gui::deltaTime()));
        a.seenUpdates = a.player->updates();
    }

    if (!m_showAnimation) return;
    const std::string title = std::string(ui::utf8(tb::User).s) + "  Animation" + kAnimation;
    if (!gui::begin(title.c_str(), &m_showAnimation)) {
        gui::end();
        return;
    }
    const float fs = gui::fontSize();
    // The toolbar: which player, freeze, speed, taller.
    ui::icon(tb::User, ui::colour(ui::Colour::Orange));
    gui::sameLine();
    gui::setNextItemWidth(fs * 13.0f);
    if (gui::beginCombo("##player", a.player ? a.label.c_str() : "No animation player")) {
        for (const AnimSource& s : a.sources) {
            const bool sel = s.key == a.picked;
            if (gui::selectable(s.label.c_str(), sel)) {
                a.picked = s.key;
                a.state = -1;
            }
            ui::itemTip("%s", s.key[0] == 'w' ? "Named by the game (khy/LiveWatch.h)." : "A model a script placed and animates (anim.*).");
        }
        if (a.sources.empty()) gui::textDisabled("Nothing is animated now.");
        gui::endCombo();
    }
    ui::explain("Player", "Which animation player to show: the game's own (the starter game's \"Player\") or a model a script animates. Picking a model "
                          "in the scene shows its player.");
    if (a.player) {
        AnimPlayer& p = *a.player;
        ui::sameLineIfFits(ui::buttonWidth(tb::PlayerPause, "Freeze"));
        bool frozen = a.frozen;
        ui::pushIconTint(ui::colour(frozen ? ui::Colour::Warn : ui::Colour::Info));
        if (ui::toggle(tb::PlayerPause, "Freeze", &frozen, "Freeze",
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
        gui::sameLine();
        gui::beginDisabled(a.frozen);
        gui::setNextItemWidth(fs * 7.0f);
        float speed = p.speed;
        if (gui::sliderFloat("##speed", &speed, 0.0f, 2.0f, "speed x%.2f")) p.speed = speed;
        ui::explain("Speed", "The whole player's speed: 0.25 to watch a blend or a fade slowly, 1 as the game plays it. Live only: not saved. "
                             "Ctrl+click to type a value.");
        gui::sameLine();
        if (ui::iconButton(tb::RotateClockwise, "##speed1", "Speed 1", "Back to normal speed.")) p.speed = 1.0f;
        gui::endDisabled();
        // The body's motion check (khy/MotionVerifier.h), when the game gives one (the starter player does).
        if (const watch::MotionCheck* check = watch::motionCheck(p)) {
            ui::sameLineIfFits(ui::buttonWidth(tb::Flask, "Check motion")); // PC 1280 x 720: it was cut at the panel's edge
            bool on = check->on();
            ui::pushIconTint(ui::colour(on ? ui::Colour::Warn : ui::Colour::Info));
            if (ui::toggle(tb::Flask, "Check motion", &on, "Check motion",
                           "Checks the body every frame while you play: a joint past a person's range, an arm or what a hand holds inside "
                           "the body, a hand off its grip, the balance (the body over its feet), both feet up without a jump, twitches. "
                           "The report below names the body part, how often, how far past the limit and the setting to tune. Off logs "
                           "the report; on again starts a fresh one."))
                check->set(on);
            ui::popIconTint();
        }
        gui::sameLine();
        gui::textDisabled("|");
        gui::sameLine();
        const std::vector<editor::AnimLayerRow> layers = editor::animLayers(p);
        const size_t states = p.stateCount();
        gui::textColored(colourVec(ui::Colour::Muted), "%d layer%s, %zu state%s, %zu clips", int(layers.size()), layers.size() == 1 ? "" : "s", states,
                           states == 1 ? "" : "s", p.set().clipCount());
    }
    gui::sameLine(ui::contentRight() - gui::frameHeight());
    bool tall = m_tallPanel;
    if (ui::toggle(tall ? tb::Minimize : tb::Maximize, "##tall", &tall, "Taller panel",
                   "Makes the bottom panel about half the window (the scene view shrinks above it); again to put it back.")) setTallPanel(tall);

    if (a.player)
        if (const watch::MotionCheck* check = watch::motionCheck(*a.player); check && check->on()) {
            const std::string report = check->report();
            const bool pass = report.rfind("PASS", 0) == 0;
            const int lines = 1 + int(std::count(report.begin(), report.end(), '\n'));
            const float boxH = std::min(4.6f, 0.4f + 1.35f * float(lines)) * fs + gui::style().windowPadding.y * 2.0f;
            gui::beginChild("##motioncheck", glm::vec2(0, boxH), gui::ChildFlags::Borders);
            ui::icon(pass ? tb::CircleCheck : tb::AlertTriangle, ui::colour(pass ? ui::Colour::Good : ui::Colour::Warn));
            gui::sameLine();
            gui::pushTextWrapPos(0.0f);
            gui::textUnformatted(report.c_str());
            gui::popTextWrapPos();
            gui::endChild();
        }
    if (!a.player) {
        gui::dummy(glm::vec2(0, fs * 0.5f));
        gui::pushTextWrapPos(0.0f);
        gui::textDisabled("Nothing is animated now. The starter game's body shows as \"Player\"; models a script animates with anim.play show by name. "
                            "A game's own player shows once it adds it with khy::watch::add (khy/LiveWatch.h).");
        gui::popTextWrapPos();
        gui::end();
        return;
    }
    // The states on the left, the picked mixer, parameters, events and clips on the right.
    const float h = gui::contentRegionAvail().y;
    const float sideW = std::max(fs * 18.0f, gui::contentRegionAvail().x * 0.36f);
    gui::beginChild("##animrows", glm::vec2(gui::contentRegionAvail().x - sideW - gui::style().itemSpacing.x, h), gui::ChildFlags::None);
    animList(h);
    gui::endChild();
    gui::sameLine();
    gui::beginChild("##animside", glm::vec2(0, h), gui::ChildFlags::None);
    animSide();
    gui::endChild();
    gui::end();
}

void EditorModule::animList(float height) {
    AnimViewState& a = animView();
    AnimPlayer& p = *a.player;
    const float fs = gui::fontSize();
    const std::vector<editor::AnimLayerRow> layers = editor::animLayers(p);
    const std::vector<editor::AnimRow> rows = editor::animRows(p);
    const int tf = gui::TableFlags::RowBg | gui::TableFlags::BordersInnerV | gui::TableFlags::ScrollY | gui::TableFlags::Resizable |
                               gui::TableFlags::SizingStretchProp;
    if (!gui::beginTable("##states", 4, tf, glm::vec2(0, height))) return;
    gui::tableSetupScrollFreeze(0, 1);
    gui::tableSetupColumn("State", gui::TableColumnFlags::WidthStretch, 0.34f);
    gui::tableSetupColumn("Weight", gui::TableColumnFlags::WidthStretch, 0.22f);
    gui::tableSetupColumn("Time", gui::TableColumnFlags::WidthStretch, 0.34f);
    gui::tableSetupColumn("Speed", gui::TableColumnFlags::WidthStretch, 0.10f);
    gui::tableHeadersRow();
    gui::DrawList dl = gui::windowDrawList();
    const float barH = gui::frameHeight() - 6.0f;
    auto cellBar = [&](float width) {
        const glm::vec2 at = gv(gui::cursorScreenPos());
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
            gui::tableNextRow(gui::TableRowFlags::None, gui::frameHeight());
            gui::tableSetBgColor(gui::TableBgTarget::RowBg0, ui::colour(ui::Colour::Slate, 0.35f));
            gui::tableSetColumnIndex(0);
            gui::alignTextToFramePadding();
            ui::icon(tb::History, ui::colour(ui::Colour::Muted));
            gui::sameLine();
            gui::textUnformatted("Ready, not played yet");
            ui::explain("Ready", "States the game made that no layer has played yet: what it can switch to (a jump, a fall, a vault). Double-click "
                                 "one to play it on the base layer.");
        }
        // The layer's own row: its weight can be dragged.
        if (l.index >= 0) {
        gui::tableNextRow(gui::TableRowFlags::None, gui::frameHeight());
        gui::tableSetBgColor(gui::TableBgTarget::RowBg0, ui::colour(ui::Colour::Violet, 0.35f));
        gui::tableSetColumnIndex(0);
        gui::alignTextToFramePadding();
        ui::icon(tb::Stack2, ui::colour(ui::Colour::Lilac));
        gui::sameLine();
        gui::text("Layer %d", l.index);
        gui::sameLine();
        gui::textColored(colourVec(ui::Colour::Muted), "%s%s", l.index == 0 ? "base" : l.additive ? "additive" : "over the ones below",
                           l.masked ? ", masked" : "");
        ui::explain("Layer", l.index == 0 ? "The base layer: the whole body's pose."
                                          : l.additive ? "An additive layer: its clips add to the pose below (a flinch on top of a walk)."
                                                       : "A layer over the ones below: where its mask lets it, it takes over the pose by its weight.");
        gui::tableSetColumnIndex(1);
        {
            const float w = gui::contentRegionAvail().x;
            auto [lo, hi] = cellBar(w);
            gui::pushId(l.index);
            gui::invisibleButton("##lw", glm::vec2(w, gui::frameHeight()));
            if (gui::isItemActive()) {
                const float v = std::clamp((gui::mousePos().x - lo.x) / std::max(1.0f, hi.x - lo.x), 0.0f, 1.0f);
                p.layer(l.index).setWeight(v);
            }
            gui::popId();
            ui::explain("Layer weight", "How much of this layer is in the pose (0 to 1). Drag to change it, live; the game may set it again.");
            char t[32];
            std::snprintf(t, sizeof t, "%.0f%%", double(l.weight * 100.0f));
            bar(dl, lo, hi, l.weight, ui::colour(ui::Colour::Lilac, 0.75f), t);
        }
        gui::tableSetColumnIndex(3);
        gui::alignTextToFramePadding();
        if (l.speed != 1.0f) gui::textColored(colourVec(ui::Colour::Warn), "x%.2f", double(l.speed));
        }
        // The layer's states as a tree, with the shared guide lines (ui::treeGuide) from a blend to its parts.
        std::vector<int> layerDepth;
        for (const editor::AnimRow& r : rows)
            if (r.layer == l.index) layerDepth.push_back(r.depth);
        const std::vector<gui::edges::TreeRow> guides = gui::edges::treeRows(layerDepth);
        size_t guideAt = 0;
        for (const editor::AnimRow& r : rows) {
            if (r.layer != l.index) continue;
            const gui::edges::TreeRow& guide = guides[guideAt++];
            gui::tableNextRow(gui::TableRowFlags::None, gui::frameHeight());
            gui::pushId(r.state);
            gui::tableSetColumnIndex(0);
            gui::alignTextToFramePadding();
            const bool picked = a.state == r.state;
            const float indent = fs * (0.6f + 1.1f * float(r.depth));
            const float cellX = gui::cursorScreenPos().x;
            gui::setCursorPosX(gui::cursorPosX() + indent);
            const glm::vec2 rowStart = gui::cursorScreenPos();
            if (gui::selectable("##row", picked, gui::SelectableFlags::SpanAllColumns | gui::SelectableFlags::AllowOverlap | gui::SelectableFlags::AllowDoubleClick,
                                  glm::vec2(0, gui::frameHeight()))) {
                a.state = r.state;
                m_inspectorFor = InspectorFor::Animation;
                m_inspectorSceneLabel = selectedLabel();
                if (gui::isMouseDoubleClicked(khy::MouseButton::Left) && r.depth == 0) {
                    if (AnimState* s = p.get(r.state)) {
                        AnimPlay how;
                        how.fade = 0.25f;
                        how.layer = std::max(r.layer, 0);
                        p.play(*s, how);
                        log::get(name())->info("Animation: {} plays {} (fade 0.25 s)", a.label, r.label);
                    }
                }
            }
            if (gui::beginPopupContextItem("##rowmenu")) {
                AnimState* s = p.get(r.state);
                if (s && r.depth == 0 && ui::menuItem(tb::PlayerPlay, "Play (fade 0.25 s)", nullptr, false, "Fades this state in on its layer.")) {
                    AnimPlay how;
                    how.fade = 0.25f;
                    how.layer = std::max(r.layer, 0);
                    p.play(*s, how);
                }
                if (s && r.depth == 0 && ui::menuItem(tb::ArrowDownToArc, "Play now", nullptr, false, "Switches to it at once, no fade.")) {
                    AnimPlay how;
                    how.fade = 0.0f;
                    how.layer = std::max(r.layer, 0);
                    p.play(*s, how);
                }
                if (s && ui::menuItem(tb::RotateClockwise, "Restart", nullptr, false, "Puts its time back to the start.")) s->setNormalizedTime(0.0f);
                if (s && ui::menuItem(s->isPlaying() ? tb::PlayerPause : tb::PlayerSkipForward, s->isPlaying() ? "Pause it" : "Resume it", nullptr, false,
                                      "Stops (or starts again) this state's own time; the others run on."))
                    s->isPlaying() ? s->pause() : s->resume();
                gui::endPopup();
            }
            {
                std::string why = std::string(editor::animKindName(r.kind)) + ". " + kindWhy(r.kind);
                if (!r.clip.empty() && shortClip(r.clip) != r.label) why += "\nClip: " + shortClip(r.clip);
                if (r.current) why += "\nThe layer's current state: what it fades to.";
                if (r.copy) why += "\nA copy of a state played again from the start while it still showed: it fades out, then goes.";
                why += "\nClick to see it in the inspector; double-click (or right-click) to play it.";
                ui::explain(r.label.c_str(), why.c_str());
            }
            {
                // The line hangs under the parent's icon middle; the dash stops a small gap before this row's icon.
                const float cellPadY = gui::style().cellPadding.y;
                ui::treeGuide(gui::windowDrawList(), guide, cellX + fs * (0.6f + 0.5f), fs * 1.1f, rowStart.y - cellPadY,
                              rowStart.y + gui::frameHeight() + cellPadY, rowStart.y + gui::frameHeight() * 0.5f,
                              rowStart.x - std::max(2.0f, std::round(fs * 0.15f)));
            }
            gui::setCursorScreenPos(rowStart);
            ui::icon(kindIcon(r.kind), ui::colour(kindColour(r.kind), r.shows > 0.001f ? 1.0f : 0.5f));
            gui::sameLine();
            gui::textColored(colourVec(r.shows > 0.001f ? ui::Colour::Mist : ui::Colour::Muted), "%s", r.label.c_str());
            if (r.current) {
                gui::sameLine();
                ui::icon(tb::PlayerTrackNext, ui::colour(ui::Colour::Good));
            }
            if (r.copy) {
                gui::sameLine();
                gui::textColored(colourVec(ui::Colour::Muted), "(copy)");
            }
            // Weight: how much shows (filled), with its own weight's target as a tick while it fades.
            gui::tableSetColumnIndex(1);
            {
                const float w = gui::contentRegionAvail().x;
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
                gui::dummy(glm::vec2(w, gui::frameHeight()));
                ui::explain("Weight", r.depth == 0 ? "Its weight on the layer (0 to 1). While it fades the tick is where it is going: blue going up, yellow "
                                                     "going down."
                                                   : "Its share in the mixer this frame, from where the mixer's parameter is.");
            }
            // Time: where it is through the clip, its events as ticks.
            gui::tableSetColumnIndex(2);
            {
                const float w = gui::contentRegionAvail().x;
                auto [lo, hi] = cellBar(w);
                const float n = r.loop ? r.normalized - std::floor(r.normalized) : std::clamp(r.normalized, 0.0f, 1.0f);
                char t[64];
                std::snprintf(t, sizeof t, "%.2f / %.2f s%s", double(r.loop ? n * r.length : r.time), double(r.length), r.loop ? "  loop" : "");
                bar(dl, lo, hi, n, ui::colour(kindColour(r.kind), 0.45f), t);
                for (size_t e = 0; e < r.events.size(); ++e) {
                    const float x = lo.x + (hi.x - lo.x) * std::clamp(r.events[e], 0.0f, 1.0f);
                    dl.addTriangleFilled(glm::vec2(x - 3.5f, lo.y - 1.0f), glm::vec2(x + 3.5f, lo.y - 1.0f), glm::vec2(x, lo.y + 5.0f), ui::colour(ui::Colour::Magenta));
                }
                if (r.endTime < 1.0f) {
                    const float x = lo.x + (hi.x - lo.x) * r.endTime;
                    ui::line(dl, glm::vec2(x, lo.y), glm::vec2(x, hi.y), ui::colour(ui::Colour::Muted), 1.5f);
                }
                gui::invisibleButton("##time", glm::vec2(w, gui::frameHeight()));
                if (gui::isItemActive() && a.frozen && r.depth == 0)
                    if (AnimState* s = p.get(r.state)) s->setNormalizedTime(std::clamp((gui::mousePos().x - lo.x) / std::max(1.0f, hi.x - lo.x), 0.0f, 0.999f));
                if (gui::isItemHovered() && !r.events.empty()) {
                    // Which event is under the mouse.
                    const float mx = gui::mousePos().x;
                    for (size_t e = 0; e < r.events.size(); ++e)
                        if (std::abs(lo.x + (hi.x - lo.x) * r.events[e] - mx) < 6.0f) gui::setTooltip("Event \"%s\" at %.0f%%", r.eventNames[e].c_str(), double(r.events[e] * 100.0f));
                }
                ui::explain("Time", a.frozen ? "Where it is through its clip. Frozen: drag across the bar to scrub it (its layer's own states)."
                                             : "Where it is through its clip; the pink marks are its events (rest the mouse on one for its name). Freeze, then drag "
                                               "here, to scrub.");
            }
            gui::tableSetColumnIndex(3);
            gui::alignTextToFramePadding();
            if (!r.playing)
                gui::textColored(colourVec(ui::Colour::Muted), "paused");
            else if (r.speed == 0.0f)
                gui::textColored(colourVec(ui::Colour::Muted), "held");
            else
                gui::textColored(colourVec(r.speed == 1.0f ? ui::Colour::Muted : ui::Colour::Warn), "x%.2f", double(r.speed));
            if (r.speed == 0.0f) ui::explain("Held", "Its own speed is 0: the game sets its time itself (a vault or climb follows the move's progress).");
            gui::popId();
        }
    }
    gui::endTable();
}

void EditorModule::animSide() {
    AnimViewState& a = animView();
    AnimPlayer& p = *a.player;
    const float fs = gui::fontSize();
    const std::vector<editor::AnimRow> rows = editor::animRows(p);
    // The mixer to show: the picked state's (or its mixer's), else the base layer's current state if it is one.
    const editor::AnimRow* mixRow = nullptr;
    if (const editor::AnimRow* r = findRow(rows, a.state)) mixRow = r->children > 0 ? r : findRow(rows, r->parent);
    if (!mixRow && p.layerCount() > 0)
        if (AnimState* cur = p.layer(0).current(); cur && cur->isMixer()) mixRow = findRow(rows, cur->id());
    if (!gui::beginTabBar("##animside")) return;
    auto tab = [&](int i, const char* label, const char* tip) {
        const int f = a.sideTabWanted && a.sideTab == i ? gui::TabItemFlags::SetSelected : 0;
        const bool open = gui::beginTabItem(label, nullptr, f);
        ui::tip(tip);
        return open;
    };
    const std::string mixLabel = std::string(ui::utf8(tb::RulerMeasure).s) + " Mixer###mixer";
    if (tab(0, mixLabel.c_str(), "The picked blend state: how much of each clip plays for its parameter's value.")) {
        gui::DrawList dl = gui::windowDrawList();
        AnimState* m = mixRow ? p.get(mixRow->state) : nullptr;
        if (!m || !m->isMixer()) {
            gui::pushTextWrapPos(0.0f);
            gui::textDisabled("Pick a mixer (or one of its children) on the left to see where its parameter sits among its clips.");
            gui::popTextWrapPos();
        } else {
            std::vector<const editor::AnimRow*> kids;
            for (const auto& r : rows)
                if (r.parent == m->id()) kids.push_back(&r);
            const std::string& bound = m->boundParameter();
            gui::textColored(colourVec(kindColour(m->kind())), "%s", mixRow->label.c_str());
            gui::sameLine();
            gui::textColored(colourVec(ui::Colour::Muted), "%s%s%s", editor::animKindName(m->kind()), bound.empty() ? "" : ", follows ", mixRow->parameter.c_str());
            const glm::vec2 avail = gv(gui::contentRegionAvail());
            if (m->kind() == AnimState::Kind::LinearMixer) {
                const float param = m->parameter();
                const editor::AxisRange axis = editor::mixerAxis(m->thresholds(), param);
                const float plotH = std::min(avail.y - fs * 0.5f, fs * 6.5f);
                const glm::vec2 lo = gv(gui::cursorScreenPos()) + glm::vec2(fs * 0.6f, 0.0f);
                const float w = avail.x - fs * 1.2f;
                gui::invisibleButton("##axis", glm::vec2(avail.x, plotH));
                const bool active = gui::isItemActive();
                const float axisY = lo.y + plotH * 0.55f;
                dl.addRectFilled(iv(lo - glm::vec2(fs * 0.6f, 0.0f)), glm::vec2(lo.x + w + fs * 0.6f, lo.y + plotH), ui::colour(ui::Colour::Night, 0.8f), 4.0f);
                ui::line(dl, glm::vec2(lo.x, axisY), glm::vec2(lo.x + w, axisY), ui::colour(ui::Colour::Slate), 2.0f);
                const float barMax = plotH * 0.42f;
                for (size_t i = 0; i < kids.size(); ++i) {
                    const float x = lo.x + w * axis.at(kids[i]->threshold);
                    const float bh = barMax * kids[i]->mix;
                    dl.addRectFilled(glm::vec2(x - fs * 0.35f, axisY - bh), glm::vec2(x + fs * 0.35f, axisY), ui::colour(ui::Colour::Lime, 0.75f), 2.0f);
                    ui::line(dl, glm::vec2(x, axisY - 3.0f), glm::vec2(x, axisY + 4.0f), ui::colour(ui::Colour::Mist), 2.0f);
                    const std::string name = shortClip(kids[i]->clip.empty() ? kids[i]->label : kids[i]->clip);
                    char t[96];
                    std::snprintf(t, sizeof t, "%s %g", name.c_str(), double(kids[i]->threshold));
                    const glm::vec2 ts = gui::calcTextSize(t);
                    const float tx = std::clamp(x - ts.x * 0.5f, lo.x - fs * 0.5f, lo.x + w + fs * 0.5f - ts.x);
                    dl.addText(glm::vec2(tx, axisY + 6.0f + float(i % 2) * ts.y), ui::colour(kids[i]->mix > 0.01f ? ui::Colour::Mist : ui::Colour::Muted), t);
                }
                const float px = lo.x + w * axis.at(param);
                ui::line(dl, glm::vec2(px, lo.y + 4.0f), glm::vec2(px, axisY + 2.0f), ui::colour(ui::Colour::Orange), 2.0f);
                dl.addTriangleFilled(glm::vec2(px - 6.0f, lo.y + 2.0f), glm::vec2(px + 6.0f, lo.y + 2.0f), glm::vec2(px, lo.y + 11.0f), ui::colour(ui::Colour::Orange));
                char pt[48];
                std::snprintf(pt, sizeof pt, "%.2f", double(param));
                dl.addText(glm::vec2(px + 8.0f, lo.y + 1.0f), ui::colour(ui::Colour::Orange), pt);
                if (active) {
                    const float v = axis.value(std::clamp((gui::mousePos().x - lo.x) / std::max(1.0f, w), 0.0f, 1.0f));
                    bound.empty() ? m->setParameter(v) : p.setParameter(bound, v);
                }
                ui::explain("Mixer axis", "Each clip sits at its threshold (the lime bar is its share now); the orange mark is the parameter. Drag to move "
                                          "it. A game that sets the parameter every frame (the starter game's ground speed) takes it back when you let go.");
            } else if (m->kind() == AnimState::Kind::Mixer2D) {
                const glm::vec2 param = m->parameter2();
                const editor::PlaneRange plane = editor::mixerPlane(m->points(), param, m->polar);
                const float side = std::max(fs * 4.0f, std::min(avail.x, avail.y - fs * 0.5f));
                const glm::vec2 lo = gv(gui::cursorScreenPos()) + glm::vec2((avail.x - side) * 0.5f, 0.0f);
                gui::setCursorScreenPos(iv(lo));
                gui::invisibleButton("##plane", glm::vec2(side, side));
                const bool active = gui::isItemActive();
                dl.addRectFilled(iv(lo), iv(lo + glm::vec2(side)), ui::colour(ui::Colour::Night, 0.8f), 4.0f);
                auto toScreen = [&](glm::vec2 v) {
                    const glm::vec2 t = plane.at(v);
                    return lo + glm::vec2(t.x, 1.0f - t.y) * side;
                };
                const glm::vec2 o = toScreen(glm::vec2(0.0f));
                ui::line(dl, glm::vec2(lo.x, o.y), glm::vec2(lo.x + side, o.y), ui::colour(ui::Colour::Slate, 0.7f));
                ui::line(dl, glm::vec2(o.x, lo.y), glm::vec2(o.x, lo.y + side), ui::colour(ui::Colour::Slate, 0.7f));
                for (const editor::AnimRow* k : kids) {
                    const glm::vec2 s = toScreen(k->at);
                    dl.addCircleFilled(iv(s), 3.0f + fs * 0.6f * std::sqrt(k->mix), ui::colour(ui::Colour::Cyan, 0.35f + 0.6f * k->mix));
                    dl.addCircle(iv(s), 3.0f, ui::colour(ui::Colour::Mist));
                    dl.addText(glm::vec2(s.x + 5.0f, s.y - fs * 0.5f), ui::colour(k->mix > 0.01f ? ui::Colour::Mist : ui::Colour::Muted),
                                shortClip(k->clip.empty() ? k->label : k->clip).c_str());
                }
                const glm::vec2 ps = toScreen(param);
                dl.addCircleFilled(iv(ps), 5.0f, ui::colour(ui::Colour::Orange));
                if (active) {
                    const glm::vec2 m01 = (gv(gui::mousePos()) - lo) / side;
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
                    gui::pushId(k->state);
                    float w = k->mix;
                    gui::setNextItemWidth(-FLT_MIN);
                    if (gui::sliderFloat("##w", &w, 0.0f, 1.0f, (shortClip(k->label) + " %.2f").c_str())) {
                        for (int i = 0; i < m->childCount(); ++i)
                            if (m->child(i) && m->child(i)->id() == k->state) m->setChildWeight(i, w);
                    }
                    ui::explain("Child weight", "A manual mixer's child: the game sets these itself. Drag to try a mix (live; the game may set it again).");
                    gui::popId();
                }
            }
        }
        gui::endTabItem();
    }
    const std::string parLabel = std::string(ui::utf8(tb::Parentheses).s) + " Parameters###params";
    if (tab(1, parLabel.c_str(), "The machine's parameters (speed, grounded, aim...): see them change live, or set them by hand.")) {
        const auto& params = p.parameters();
        if (params.empty()) {
            gui::pushTextWrapPos(0.0f);
            gui::textDisabled("No named parameters: its mixers are given their numbers straight (the starter game's \"move\" gets the ground speed).");
            gui::popTextWrapPos();
        }
        std::vector<std::string> names;
        names.reserve(params.size());
        for (const auto& [n, v] : params) names.push_back(n);
        std::sort(names.begin(), names.end());
        if (!names.empty() && gui::beginTable("##params", 2, gui::TableFlags::SizingStretchProp | gui::TableFlags::RowBg)) {
            gui::tableSetupColumn("name", gui::TableColumnFlags::WidthStretch, 0.4f);
            gui::tableSetupColumn("value", gui::TableColumnFlags::WidthStretch, 0.6f);
            for (const std::string& n : names) {
                gui::tableNextRow();
                gui::tableSetColumnIndex(0);
                gui::alignTextToFramePadding();
                ui::icon(tb::Number, ui::colour(ui::Colour::Lime));
                gui::sameLine();
                gui::textUnformatted(n.c_str());
                gui::tableSetColumnIndex(1);
                float v = p.parameter(n);
                gui::setNextItemWidth(-FLT_MIN);
                gui::pushId(n.c_str());
                if (gui::dragFloat("##v", &v, 0.02f)) p.setParameter(n, v);
                gui::popId();
                ui::explain(n.c_str(), "A player parameter mixers follow (anim.set in Lua). Drag to change it, live; a game that sets it every frame takes it back.");
            }
            gui::endTable();
        }
        gui::endTabItem();
    }
    char evLabel[64];
    std::snprintf(evLabel, sizeof evLabel, "%s Events (%zu)###events", ui::utf8(tb::Bolt).s, a.log.entries().size());
    if (tab(2, evLabel, "The clip events fired so far (footsteps, hits, sounds), newest first.")) {
        if (ui::button(tb::ClearAll, "Clear##events", "Forget the events listed so far.")) a.log.clear();
        gui::sameLine();
        gui::textColored(colourVec(ui::Colour::Muted), "newest first, seconds ago");
        if (gui::beginTable("##events", 3, gui::TableFlags::SizingStretchProp | gui::TableFlags::RowBg | gui::TableFlags::ScrollY,
                              glm::vec2(0, gui::contentRegionAvail().y))) {
            gui::tableSetupColumn("ago", gui::TableColumnFlags::WidthFixed, fs * 3.5f);
            gui::tableSetupColumn("state", gui::TableColumnFlags::WidthStretch, 0.5f);
            gui::tableSetupColumn("event", gui::TableColumnFlags::WidthStretch, 0.5f);
            const auto& es = a.log.entries();
            for (auto it = es.rbegin(); it != es.rend(); ++it) {
                gui::tableNextRow();
                gui::tableSetColumnIndex(0);
                gui::textColored(colourVec(ui::Colour::Muted), "%.1f", a.log.now() - it->time);
                gui::tableSetColumnIndex(1);
                gui::textUnformatted(it->key.empty() ? ("state " + std::to_string(it->state)).c_str() : it->key.c_str());
                gui::tableSetColumnIndex(2);
                gui::textColored(colourVec(it->end ? ui::Colour::Muted : ui::Colour::Magenta), "%s", it->end ? "end" : it->name.c_str());
            }
            gui::endTable();
        }
        if (a.log.entries().empty()) ui::hintf("No events yet: they come from states' events (anim.event) and their ends.");
        gui::endTabItem();
    }
    const std::string clipLabel = std::string(ui::utf8(tb::PlayerPlay).s) + " Clips###clips";
    if (tab(3, clipLabel.c_str(), "Every clip the model has: length, loop, and which states play it.")) {
        gui::setNextItemWidth(-FLT_MIN);
        gui::inputTextWithHint("##clipfilter", "Filter clips (words, any case)", a.clipFilter, sizeof a.clipFilter);
        ui::explain("Filter", "Show the clips whose names have every word in them.");
        const std::vector<int> clips = editor::findClips(p.set(), a.clipFilter);
        if (gui::beginTable("##clips", 3, gui::TableFlags::SizingStretchProp | gui::TableFlags::RowBg | gui::TableFlags::ScrollY,
                              glm::vec2(0, gui::contentRegionAvail().y))) {
            gui::tableSetupColumn("play", gui::TableColumnFlags::WidthFixed, gui::frameHeight());
            gui::tableSetupColumn("name", gui::TableColumnFlags::WidthStretch, 0.8f);
            gui::tableSetupColumn("length", gui::TableColumnFlags::WidthFixed, fs * 3.5f);
            gui::ListClipper clipper;
            clipper.begin(int(clips.size()));
            while (clipper.step())
                for (int i = clipper.displayStart; i < clipper.displayEnd; ++i) {
                    const int c = clips[size_t(i)];
                    gui::tableNextRow();
                    gui::pushId(c);
                    gui::tableSetColumnIndex(0);
                    ui::pushIconTint(ui::colour(ui::Colour::Good));
                    if (ui::iconButton(tb::PlayerPlay, "##play", "Play it",
                                       "Fades this clip in on the base layer (0.25 s). A game that picks its clip every frame (the starter game's body) "
                                       "plays its own back at once; models a script animates keep it until the script plays another.")) {
                        AnimPlay how;
                        how.fade = 0.25f;
                        p.play(c, how);
                        log::get(name())->info("Animation: {} plays clip {}", a.label, shortClip(p.set().clipName(c)));
                    }
                    ui::popIconTint();
                    gui::tableSetColumnIndex(1);
                    gui::alignTextToFramePadding();
                    gui::textUnformatted(shortClip(p.set().clipName(c)).c_str());
                    gui::tableSetColumnIndex(2);
                    gui::textColored(colourVec(ui::Colour::Muted), "%.2f s", double(p.set().duration(c)));
                    gui::popId();
                }
            gui::endTable();
        }
        gui::endTabItem();
    }
    a.sideTabWanted = false;
    gui::endTabBar();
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
    const float fs = gui::fontSize();
    ui::pushIconTint(ui::colour(kindColour(r->kind)));
    ui::heading(kindIcon(r->kind), r->label.c_str());
    ui::popIconTint();
    if (r->layer >= 0)
        gui::textColored(colourVec(ui::Colour::Muted), "%s on layer %d of %s", editor::animKindName(r->kind), r->layer, a.label.c_str());
    else
        gui::textColored(colourVec(ui::Colour::Muted), "%s of %s, not played yet", editor::animKindName(r->kind), a.label.c_str());
    gui::separator();
    auto row = [&](const char* name, const char* tip) {
        gui::tableNextRow();
        gui::tableSetColumnIndex(0);
        gui::alignTextToFramePadding();
        gui::textUnformatted(name);
        if (tip) ui::itemTip("%s", tip);
        gui::tableSetColumnIndex(1);
    };
    if (gui::beginTable("##animstate", 2, gui::TableFlags::SizingStretchProp)) {
        gui::tableSetupColumn("name", gui::TableColumnFlags::WidthStretch, 0.4f);
        gui::tableSetupColumn("value", gui::TableColumnFlags::WidthStretch, 0.6f);
        if (!r->clip.empty()) {
            row("Clip", "The clip it plays (its name in the file).");
            gui::textWrapped("%s", r->clip.c_str());
        }
        row("Weight", "Its weight on the layer, and where a fade is taking it.");
        if (r->depth > 0)
            gui::text("mix %.0f%%", double(r->mix * 100.0f));
        else if (r->fading)
            gui::textColored(colourVec(r->target > r->weight ? ui::Colour::Info : ui::Colour::Warn), "%.0f%% to %.0f%%", double(r->weight * 100.0f), double(r->target * 100.0f));
        else
            gui::text("%.0f%%", double(r->weight * 100.0f));
        row("Shows", "How much of it is in the pose now: its weight, its share in the mixers above it, and its layer's weight.");
        gui::text("%.0f%%", double(r->shows * 100.0f));
        row("Time", "Seconds into it, and how long one time through is.");
        if (r->loop && r->normalized >= 1.0f) {
            const float n = r->normalized - std::floor(r->normalized);
            gui::text("%.2f of %.2f s (%.0f%%), time %d", double(n * r->length), double(r->length), double(n * 100.0f), int(r->normalized) + 1);
        } else {
            gui::text("%.2f of %.2f s (%.0f%%)", double(r->time), double(r->length), double(r->normalized * 100.0f));
        }
        row("Speed", "Its own speed: 1 as made, 0 holds it (the game sets its time), negative plays it backwards. Live only.");
        gui::setNextItemWidth(-FLT_MIN);
        gui::dragFloat("##speed", &s->speed, 0.01f, -3.0f, 3.0f, "x%.2f");
        row("Loop", "Starts again at the end; off, it stops on its last frame.");
        gui::checkbox("##loop", &s->loop);
        row("Playing", "Its own time runs (Pause stops it alone).");
        if (ui::button(s->isPlaying() ? tb::PlayerPause : tb::PlayerSkipForward, s->isPlaying() ? "Pause" : "Resume",
                       "Stops or starts this state's own time; the others run on."))
            s->isPlaying() ? s->pause() : s->resume();
        if (r->children > 0) {
            row("Follows", "The player parameter(s) this mixer reads every update (anim.set); none: the game gives it the number.");
            gui::textUnformatted(r->parameter.empty() ? "(given by the game)" : r->parameter.c_str());
            row("Children", nullptr);
            gui::text("%d", r->children);
        }
        gui::endTable();
    }
    if (!r->events.empty()) {
        gui::dummy(glm::vec2(0, fs * 0.3f));
        ui::heading(tb::Bolt, "Events");
        for (size_t e = 0; e < r->events.size(); ++e) {
            gui::textColored(colourVec(ui::Colour::Magenta), "%s", r->eventNames[e].c_str());
            gui::sameLine();
            gui::textColored(colourVec(ui::Colour::Muted), "at %.0f%%", double(r->events[e] * 100.0f));
        }
    }
    gui::dummy(glm::vec2(0, fs * 0.3f));
    if (r->depth == 0) {
        if (ui::button(tb::PlayerPlay, "Play it (fade 0.25 s)", "Fades it in on its layer.")) {
            AnimPlay how;
            how.fade = 0.25f;
            how.layer = std::max(r->layer, 0);
            p.play(*s, how);
        }
        gui::sameLine();
    }
    if (ui::button(tb::RotateClockwise, "Restart", "Puts its time back to the start.")) s->setNormalizedTime(0.0f);
    return true;
}

} // namespace khy
