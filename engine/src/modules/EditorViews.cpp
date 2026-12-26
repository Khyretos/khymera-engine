// Credit: see khy/Wfc.h.
// The editor's views (docs/manual/editor.md "Views: one place per job"): the left icon bar picks one, and the
// view decides what the side bar lists, what the strip over the middle holds, what the middle shows and which
// windows sit in the bottom panel. A window belongs to views through kWindows below: a tool that fills the
// middle (the Graph and Procedural views) is drawn docked into the middle by toolPage(), a bottom window only
// while its view is up. Game modules' own panels (a demo's Scripts window, the stats) show in the scene views.
#include "khy/modules/EditorModule.h"

#include "DebugUi.h"
#include "EditorWindows.h"
#include "khy/Application.h"
#include "khy/Log.h"
#include "khy/EditorIcons.h"
#include "khy/EditorIconsNerd.h"
#include "khy/DevTools.h"
#include "khy/EditorUi.h"
#include "khy/modules/ScriptModule.h"
#include "khy/modules/UiModule.h"

#include "khy/Gui.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <set>
#include <string>
#include <string_view>

namespace khy {

namespace tb = ui::icons::tb;
namespace nf = ui::icons::nf;

namespace {
constexpr uint8_t bit(EditorModule::Workspace v) { return uint8_t(1u << unsigned(v)); }
using V = EditorModule::Workspace;
constexpr uint8_t kSceneViews = bit(V::Scene) | bit(V::Assets);

// The views that show the running game in the middle: the game's own panels stay with them. The Animation view shows it
// beside its tool, as the stage, without them.
bool sceneLike(V v) { return v == V::Scene || v == V::Assets; }

// The dock node in the middle that a Graph or Procedural tool is drawn in: no tab bar, so no box in a box.
gui::Id middleDock() { return gui::hash("khy.editor.middle"); }
// The dock Problems is in (Output's when Problems floats), as EditorModule.cpp's problemsDock(); 0: neither is docked.
gui::Id bottomDock() {
    gui::dock::Window w;
    if (gui::dock::window(gui::hash(editor_windows::kProblems), w) && w.dockId != 0) return w.dockId;
    if (gui::dock::window(gui::hash(editor_windows::kOutput), w) && w.dockId != 0) return w.dockId;
    return 0;
}
} // namespace

struct EditorModule::ViewWindow {
    const char* id;    // editor_windows id ("###Wfc")
    uint8_t views;     // bit(View) for each view it shows in
    bool middle;       // fills the middle (a tool) instead of sitting in the bottom panel
    ui::Icon icon;
    const char* name;
    const char* tip;
    void (EditorModule::*draw)();
    bool EditorModule::*shown; // its open flag (a tool picked in the strip is opened)
};

// G348 (Windows PC, e9955afe5): a layout saved earlier had a bottom panel (the Animation panel; the Asset panel the same way)
// tabbed in the game's own node, so opening its view drew it over the middle, until View > Reset Layout. Each bottom panel
// of a view (viewWindows(), middle false) is looked at the first frame it exists: one in the middle node goes in with
// Problems (or a new bottom panel under the middle). The tools that fill the middle are left where toolPage() docks them.
void EditorModule::bottomPanelsOutOfTheMiddle() {
    static std::set<gui::Id> looked; // one editor per program
    const unsigned space = m_app->debugUi().dockSpaceId();
    gui::dock::Node central;
    if (space == 0 || !gui::dock::centralNode(space, central)) return;
    for (const ViewWindow& v : viewWindows()) {
        if (v.middle || v.id == editor_windows::kDocs) continue; // G169: Docs may dock beside the Scene view on purpose
        const gui::Id key = gui::hash(v.id);
        gui::dock::Window w;
        if (looked.count(key) || !gui::dock::window(key, w)) continue;
        looked.insert(key);
        if (w.dockId != central.id && w.dockNode != central.id) continue;
        gui::Id to = bottomDock();
        const bool split = to == 0 || to == central.id;
        if (split) {
            gui::Id middle = central.id;
            to = gui::dock::split(middle, gui::Dir::Down, 0.3f, &middle);
        }
        gui::dock::put(w.name, to);
        if (split) gui::dock::finish(space);
        log::get(name())->info("editor: '{}' was a tab in the game's own place: back in the bottom panel", w.name);
    }
}

void EditorModule::viewTabTips() {
    for (const ViewWindow& w : viewWindows()) ui::tabTip(w.id, w.name, w.tip);
}

std::span<const EditorModule::ViewWindow> EditorModule::viewWindows() {
    using namespace editor_windows;
    using E = EditorModule;
    static const ViewWindow kWindows[] = {
        // Bottom, in the scene views.
        { kLook, bit(V::Scene), false, nf::WeatherDaySunny, "Lighting", "Moods, sky, sun, fog and the colour look.", &E::lookPanel, &E::m_showLook },
        { kEffects, bit(V::Scene), false, tb::Sparkles, "Effects", "A particle effect edited as data: layers, rates, colours, curves, forces; played live, saved to editor_effects.json.", &E::effectsPanel, &E::m_showEffects },
        { kLod, bit(V::Scene), false, tb::Stack2, "Levels of Detail", "The level of detail switches and what they save.", &E::lodPanel, &E::m_showLod },
        { kPathTrace, bit(V::Scene), false, tb::Sparkles, "Path traced", "The path-traced reference view: on and off, how far the picture is, the trace's settings.", &E::pathTracePanel, &E::m_showPathTrace },
        { kRagdoll, bit(V::Scene), false, tb::User, "Ragdolls", "Powered ragdolls: hit rules, muscle tone, joints.", &E::ragdollPanel, &E::m_showRagdolls },
        { kCloth, bit(V::Scene), false, tb::Stack2, "Cloth", "Every cloth live: how it is doing, its fabric tuned while it moves, pins, seams, clipping.", &E::clothPanel, &E::m_showCloth },
        { kThings, bit(V::Scene), false, tb::Box, "Things", "Every thing and its parts (model, light, trigger area, body, state), edited from their descriptions; find things by their parts.", &E::thingsPanel, &E::m_showThings },
        { kHealth, bit(V::Scene), false, tb::HeartRateMonitor, "Project Health", "What the Project Analyzer found: ids, broken data files, level leaks, scripts reaching outside the project. Click a finding to open it.", &E::healthPanel, &E::m_showHealth },
        { kHistory, bit(V::Scene), false, tb::History, "History", "Time travel for one file: the versions kept when you saved, with Restore. Git stays the real backup.", &E::historyPanel, &E::m_showHistory },
        { kLevel, bit(V::Scene), false, tb::LayoutDashboard, "Level", "A blockout level in four views: shapes on a grid, a problems list that finds leaks, TrenchBroom .map import.", &E::levelPanel, &E::m_showLevel },
        { kWires, bit(V::Scene), false, tb::Hierarchy2, "Wires", "Scene wires: when one thing fires an output, another is sent an input (a button opens a door), drawn as lines in the scene.", &E::wiresPanel, &E::m_showWires },
        { kSurf, bit(V::Scene), false, tb::Ripple, "Surf spot", "A surf spot's swell and breaking waves (sets, peel, whitewater), edited live in the running game with a side and top preview; saved to surf/<name>.surf.json.", &E::surfPanel, &E::m_showSurf },
        { kHouse, bit(V::Scene), false, tb::Home, "House kit", "The engine's house generator: a row of rijtjeshuizen, a twee-onder-een-kap or a villa, its plan per storey and the livable check; saved to houses/<name>.house.json for house.plan.", &E::housePanel, &E::m_showHouse },
        { kTown, bit(V::Scene), false, tb::Map, "Town layout", "A town's houses as its layout file lists them (levels/<name>.layout.json): each lot's building, homes, seed, place and turn; pick a lot's ground in the scene and move or turn it with the gizmo, copy or delete it, Save and rebuild.", &E::townPanel, &E::m_showTown },
        { kPaths, bit(V::Scene), false, tb::Route, "Paths", "Roads, tracks and pavements drawn as curves: + New path, click the ground point by point, drag points, curve handles and width knobs; Bake road makes a solid road model in the scene, Level the ground flattens the land under it. Kept beside the scene; scripts read them with spline.path.", &E::pathsPanel, &E::m_showPaths },
        { kZones, bit(V::Scene), false, tb::RulerMeasure, "Zones", "Every trigger area live: where it is, what is inside, size and place edited while it runs.", &E::zonesPanel, &E::m_showZones },
        { kDocs, kSceneViews | bit(V::Animation) | bit(V::Code) | bit(V::Graph) | bit(V::Procedural), false, tb::Book, "Docs", "The engine's Lua API and the cookbook recipes: F1 on a name opens it here.", &E::docsPanel, &E::m_showDocs },
        { kCrowd, bit(V::Scene), false, tb::Sitemap, "Crowd", "Every AI world and navmesh crowd live: agents, paths, places, and the picked agent's needs and moods as graphs.", &E::crowdPanel, &E::m_showCrowd },
        { kHair, bit(V::Scene), false, tb::Feather, "Hair", "Every hair live: stiffness, damping, wind and volume tuned while it moves; strands in the scene.", &E::hairPanel, &E::m_showHair },
        { kWorldCells, bit(V::Scene), false, tb::Map, "World", "The streamed world: cell map, load regions, data layers, pin and force cells.", &E::worldPanel, &E::m_showWorld },
        { kTwoD, bit(V::Scene), false, tb::LayoutGrid, "2D", "Tile maps: paint, erase, fill, rectangle, solid tiles; lights, sprites and occluders shown on top.", &E::twodPanel, &E::m_showTwoD },
        { kTerrain, bit(V::Scene), false, tb::World, "Terrain", "A brush for terrain.create land: raise, lower, smooth, flatten, paint, holes; one stroke, one undo.", &E::terrainPanel, &E::m_showTerrain },
        { kDemo, kSceneViews, false, tb::Settings, "Demo settings", "The demo's own settings.", &E::demoSettingsPanel, &E::m_showDemo },
        // Bottom, in the scene and Assets views.
        { kMaterials, bit(V::Scene) | bit(V::Assets), false, tb::Palette, "Materials",
          "The Material Editor: every material (a model's own, what things are made of) with every value, a preview ball, Save and Revert; "
          "and the Shaders tab: every shader with what it takes and its source.",
          &E::materialsPanel, &E::m_showMaterials },
        // The Assets view's middle: the browser and the picked model, the stage beside (Kees 2026-12-06: its own purpose).
        { kAssetStudio, bit(V::Assets), true, tb::Package, "Asset studio",
          "Every model the game can place, and the picked one big, turned with the mouse: how it loads, what is in the file, its materials, Place.",
          &E::assetStudioPanel, &E::m_showAssetStudio },
        // Bottom, in the Assets view.
        { kAsset, bit(V::Assets), false, tb::Package, "Asset", "The picked model: its file, definition, forward, up and grips.", &E::assetPanel, &E::m_showAsset },
        // The Animation view's tools (Kees 2026-12-06: the studio, the state machine and the clip viewer in the middle, not the
        // scene again): the picked one fills the middle beside the stage, where the character moves (toolPage).
        { kStudio, bit(V::Animation), true, tb::Movie, "Animation Studio",
          "Look at any clip safely: a copy of a character on a stage, the library of every animation file, play, scrub, loop, retarget, clipping shown.",
          &E::studioPanel, &E::m_showStudio },
        { kMachine, bit(V::Animation), true, tb::Hierarchy, "State Machine", "A machine's states and transitions, the live one lit.", &E::machinePanel, &E::m_showMachine },
        { kClips, bit(V::Animation), true, tb::Photo, "Clip Viewer", "A character's clips frame by frame: notes, trims, limits.", &E::clipPanel, &E::m_showClips },
        { kWeaponStyles, bit(V::Animation), true, tb::HandGrab, "Weapon Styles", "A fighter held in a key of its weapon style: the key, where the hands hold and the fingers' pose, set live.", &E::weaponStylePanel, &E::m_showWeaponStyles },
        { kProceduralAnim, bit(V::Animation), true, tb::Walk, "Procedural animation",
          "The layers that move a body over its clip (feet on the ground, balance, stairs, held items), in their order, with their settings live and their code.",
          &E::proceduralAnimPanel, &E::m_showProceduralAnim },
        // Bottom, in the Animation view: the graphs of what plays (task 64).
        { kAnimation, bit(V::Animation), false, tb::User, "Animation", "A character's layers, clips, blends and events, live.", &E::animationPanel, &E::m_showAnimation },
        { kFaceCapture, bit(V::Animation), false, tb::MoodSmile, "Face capture",
          "A face capture take (webcam or video, 68 OpenXR face shapes) moved onto a character's blend shapes: the table edited here, played on it, saved as a clip.",
          &E::faceCapturePanel, &E::m_showFaceCapture },
        { kTimeline, bit(V::Animation), false, tb::Bolt, "Timeline",
          "The timelines the scripts made: tracks, keys, events, markers, spans and clips; scrub, edit, record the camera, render to video.", &E::timelinePanel, &E::m_showTimeline },
        // The Graph view's tools (its own page is the Node Graph).
        { kEvents, bit(V::Graph), true, tb::Bolt, "Events",
          "What runs each hook event, which scripts listen and how often. Double-click a listener to open its script.", &E::eventsPanel, &E::m_showEvents },
        { kDependencies, bit(V::Graph), true, tb::Hierarchy2, "Dependencies",
          "A game's puzzle dependency chart: what must be done, got and reached before the end, checked live.", &E::dependenciesPanel, &E::m_showDependencies },
        { kProcess, bit(V::Graph), true, tb::Bolt, "Game process",
          "A game as a diagram of what happens: events, steps and gateways in our own shapes, checked live, the path shown while it plays.", &E::processPanel, &E::m_showProcess },
        { kWorldBlueprint, bit(V::Graph), true, tb::Map, "World Blueprint",
          "One generated world three ways: its room graph, its grid plan and its 3D world.", &E::worldBlueprintPanel, &E::m_showWorldBlueprint },
        { kCityPlans, bit(V::Graph), true, tb::BoxModel2, "Building floor plans",
          "The rooms inside the town's buildings (its streets are City streets). The inside walls of the town's buildings from above, each plan turned where it stands: click a wall to take it out, Shift+click for a doorway, Rebuild.", &E::cityPlansPanel, &E::m_showCityPlans },
        { kBehaviour, bit(V::Graph), true, tb::Hierarchy2, "Behaviour",
          "The behaviour trees the scripts made (bt.create) as nodes with their last answers; pause, step, rename, blackboard.", &E::behaviourPanel, &E::m_showBehaviour },
        // The Procedural view's tools.
        { kCity, bit(V::Procedural), true, tb::Forms, "City streets",
          "A city's streets and blocks, before any building stands (the rooms inside are Building floor plans): paint population and street directions, grow roads, drag them, style blocks, see the walking score.", &E::cityPanel, &E::m_showCity },
        { kWfc, bit(V::Procedural), true, tb::Brackets, "Wave Function Collapse",
          "The grids the game's scripts filled (wfc.solve), run again choice by choice.", &E::wfcPanel, &E::m_showWfc },
        { kVoxels, bit(V::Procedural), true, tb::Package, "Voxels", "The voxel worlds the scripts made and every setting.", &E::voxelsPanel, &E::m_showVoxels },
        { kSound, bit(V::Procedural), true, tb::Volume, "Sound Graph", "A sound built from nodes (tone, envelope, filter, echo): change it, press Play, save it as sounds/<name>.sound.json.", &E::soundGraphPanel, &E::m_showSound },
        { kKit, bit(V::Procedural), true, tb::Tag, "Kit", "A pack's pieces as the generators see them: roles, tags, cells, sockets, grips.", &E::kitPanel, &E::m_showKit },
    };
    return kWindows;
}

// The workspace comes back as it was left (Kees 2026-11-23: panels appear only when opened, the layout kept):
// each view window's open flag in prefs.json. A picture or test run (KHY_SHOTS, KHY_EDITOR_* hooks open panels)
// neither reads nor writes it, so the person's own workspace is never changed by one.
namespace {
bool scriptedRun() {
    return dev::env("KHY_SHOTS") || dev::env("KHY_EDITOR_RUN") || dev::env("KHY_QUIT_AT_FRAME");
}
} // namespace

void EditorModule::rememberPanels() {
    if (scriptedRun()) return;
    for (const ViewWindow& w : viewWindows()) m_prefs.panels[w.id] = this->*w.shown;
}

void EditorModule::restorePanels() {
    if (scriptedRun()) return;
    for (const ViewWindow& w : viewWindows())
        if (auto it = m_prefs.panels.find(w.id); it != m_prefs.panels.end()) this->*w.shown = it->second;
}

void EditorModule::openView(Workspace v, const char* tool) {
    if (v >= Workspace::Count) return;
    m_view = v;
    std::string& middle = m_middle[size_t(v)];
    if (tool) middle = tool;
    if (v == Workspace::Procedural && middle.empty()) middle = editor_windows::kWfc;
    if (v == Workspace::Animation && middle.empty()) middle = editor_windows::kStudio;
    if (v == Workspace::Assets && middle.empty()) middle = editor_windows::kAssetStudio;
    switch (v) {
    case Workspace::Code: m_tab = Tab::Code; break;
    case Workspace::Ui: m_tab = Tab::Ui; break;
    case Workspace::Graph:
    case Workspace::Procedural:
    case Workspace::Animation:
    case Workspace::Assets:
        m_tab = middle.empty() ? Tab::Graph : Tab::Tool;
        for (const ViewWindow& w : viewWindows())
            if (w.middle && middle == w.id) this->*w.shown = true;
        break;
    default: m_tab = Tab::Scene; break;
    }
    m_lastTab = m_tab;
}

void EditorModule::syncView() {
    if (m_tab != m_lastTab) { // openCode, openGraph, a command: the view follows the page
        switch (m_tab) {
        case Tab::Code: openView(Workspace::Code); break;
        case Tab::Graph: openView(Workspace::Graph, ""); break;
        case Tab::Ui: openView(Workspace::Ui); break;
        case Tab::Scene:
            if (!sceneLike(m_view)) openView(Workspace::Scene);
            break;
        default: break; // Welcome and Settings sit over the view
        }
        m_lastTab = m_tab;
    }
    // The game modules' panels: in the scene views (the Lua console in the Code view too), hidden in the others. The UI
    // view keeps the game's own pages (UiModule): hidden, they were never laid out or drawn, so its screen frame showed
    // the game without its UI and the element boxes stayed where the last view had left them (Kees 7 Dec, tennis).
    if (!m_app) return;
    auto allowed = [this](Module* m) {
        return sceneLike(m_view) || (m_view == Workspace::Code && dynamic_cast<ScriptModule*>(m) != nullptr) ||
               (m_view == Workspace::Ui && dynamic_cast<UiModule*>(m) != nullptr);
    };
    for (auto it = m_viewHidden.begin(); it != m_viewHidden.end();) {
        if (allowed(*it)) {
            (*it)->setUiVisible(true);
            it = m_viewHidden.erase(it);
        } else {
            ++it;
        }
    }
    for (Module* m : m_app->modules())
        if (m != this && m->uiVisible() && !allowed(m)) {
            m->setUiVisible(false);
            m_viewHidden.push_back(m);
        }
}

bool EditorModule::docsInTheMiddle() const {
    const unsigned space = m_app ? m_app->debugUi().dockSpaceId() : 0;
    gui::dock::Node central;
    gui::dock::Window w;
    if (space == 0 || !gui::dock::centralNode(space, central) || !gui::dock::window(gui::hash(editor_windows::kDocs), w)) return false;
    return w.dockId == central.id || w.dockNode == central.id;
}

void EditorModule::docsToTheBottom() {
    const unsigned space = m_app ? m_app->debugUi().dockSpaceId() : 0;
    gui::dock::Node central;
    gui::dock::Window w;
    if (space == 0 || !gui::dock::centralNode(space, central) || !gui::dock::window(gui::hash(editor_windows::kDocs), w)) return;
    gui::Id to = bottomDock();
    const bool split = to == 0 || to == central.id;
    if (split) {
        gui::Id middle = central.id;
        to = gui::dock::split(middle, gui::Dir::Down, 0.3f, &middle);
    }
    gui::dock::put(w.name, to);
    if (split) gui::dock::finish(space);
}

void EditorModule::viewPanels() {
    for (const ViewWindow& w : viewWindows())
        if (!w.middle && (w.views & bit(m_view)) && windowWanted(w.id)) {
            // G169 (PC b302d76a4): Docs docked beside the Scene view sits in the game's own node; drawn in the Animation (or
            // Code, Graph) view it covered the tool and the stage. There it stays for the scene views; showDocs() moves it
            // down when it is asked for in another view.
            if (w.id == editor_windows::kDocs && !sceneLike(m_view) && docsInTheMiddle()) continue;
            drawPart(w.name, [&] { (this->*w.draw)(); }, &(this->*w.shown));
        }
    clipLeftView();
    if (sceneLike(m_view)) gamePanels(); // the project's own panels (G497, EditorGamePanelsUi.cpp)
}

void EditorModule::viewTools() {
    // Tiles, not headings with a paragraph under each (docs/editor-ui-guidelines.md rules 3, 4 and 8): every tool
    // is a tile you can see is a button, the open one lit with an accent bar; the long explanation is its tooltip.
    const std::string& middle = m_middle[size_t(m_view)];
    // The tile's line: the tool's tip up to its first clause end (": ", "; ", ". " or a bracket), so it reads at a
    // glance; a dot inside a name (wfc.solve) does not end it.
    auto shortWhat = [](const char* tip) {
        std::string_view t(tip);
        size_t cut = t.size();
        for (const char* end : { ": ", "; ", ". ", " (" })
            cut = std::min(cut, t.find(end) == std::string_view::npos ? t.size() : t.find(end));
        if (cut == t.size() && !t.empty() && (t.back() == '.' || t.back() == ':')) cut = t.size() - 1;
        return std::string(t.substr(0, cut));
    };
    int count = m_view == Workspace::Graph ? 1 : 0;
    for (const ViewWindow& w : viewWindows())
        if (w.middle && (w.views & bit(m_view)) && windowWanted(w.id)) ++count;
    char summary[32];
    const bool graph = m_view == Workspace::Graph;
    const bool animation = m_view == Workspace::Animation;
    std::snprintf(summary, sizeof summary, "%d %s", count,
                  graph ? (count == 1 ? "diagram" : "diagrams") : animation ? (count == 1 ? "tool" : "tools") : (count == 1 ? "generator" : "generators"));
    if (ui::section(graph ? tb::Hierarchy2 : animation ? tb::Movie : tb::Forms, graph ? "Diagrams" : animation ? "Animation tools" : "Generators", true,
                    graph       ? "Diagrams of the game: scripts as blocks, events, puzzles, worlds. Pick one to fill the middle."
                    : animation ? "How characters move: clips on a stage, the state machine, frames, weapon styles and the procedural layers. "
                                  "Pick one to fill the middle; the stage stays beside it."
                                : "The generators: what they made and how. Pick one to fill the middle.",
                    summary)) {
        auto row = [&](ui::Icon icon, const char* name, const char* tip, const char* id) {
            gui::pushId(name);
            if (ui::tile(icon, name, shortWhat(tip).c_str(), middle == id, tip)) openView(m_view, id);
            gui::popId();
        };
        if (graph) row(tb::GitFork, "Node Graph", "Scripts as blocks and wires, checked as you edit; Show Lua has what the game runs.", "");
        for (const ViewWindow& w : viewWindows())
            if (w.middle && (w.views & bit(m_view)) && windowWanted(w.id)) row(w.icon, w.name, w.tip, w.id);
        ui::endSection();
    }
    if (graph && ui::section(tb::FilePlus, "Start", true, "A new graph, or an example to look at and learn from.")) {
        if (ui::tile(tb::FilePlus, "New graph", "An empty node graph", false, "An empty node graph.")) runCommand("graph.new");
        if (ui::tile(tb::Book, "Example: bat", "A play-to-make block as a graph", false, "A play-to-make block as a graph, to look at and learn from."))
            runCommand("graph.example.bat");
        if (ui::tile(tb::Hierarchy2, "Broken puzzle sample", "The dependency check goes red", false,
                     "A crypt whose keys don't add up: the dependency check goes red."))
            runCommand("dependencies.openBroken");
        ui::endSection();
    }
}

bool EditorModule::viewStrip() {
    if (m_view == Workspace::Code) {
        codeTabs();
        return true;
    }
    if (m_view != Workspace::Graph && m_view != Workspace::Procedural && m_view != Workspace::Animation && m_view != Workspace::Assets) return false;
    if (gui::beginTabBar("##viewTools", gui::TabBarFlags::FittingPolicyScroll)) {
        const std::string middle = m_middle[size_t(m_view)];
        auto tab = [&](ui::Icon icon, const char* name, const char* tip, const char* id) {
            const std::string label = std::string(ui::utf8(icon).s) + "  " + name + "###" + id + name;
            if (gui::beginTabItem(label.c_str(), nullptr, middle == id ? gui::TabItemFlags::SetSelected : 0)) gui::endTabItem();
            if (gui::isItemClicked()) openView(m_view, id);
            ui::explain(name, tip);
        };
        if (m_view == Workspace::Graph) tab(tb::GitFork, "Node Graph", "Scripts as blocks and wires, checked as you edit.", "");
        for (const ViewWindow& w : viewWindows())
            if (w.middle && (w.views & bit(m_view)) && windowWanted(w.id)) tab(w.icon, w.name, w.tip, w.id);
        gui::endTabBar();
    }
    return true;
}

void EditorModule::toolPage(const glm::vec4& area) {
    const ViewWindow* tool = nullptr;
    for (const ViewWindow& w : viewWindows())
        if (w.middle && m_middle[size_t(m_view)] == w.id && windowWanted(w.id)) tool = &w;
    if (!tool) return;
    // A host window over the middle holding a dock space without a tab bar; the tool docks into it, so it
    // fills the middle edge to edge as one surface.
    gui::setNextWindowPos(glm::vec2(area.x, area.y));
    gui::setNextWindowSize(glm::vec2(area.z, area.w));
    gui::pushStyleVar(gui::StyleVar::WindowPadding, glm::vec2(0.0f, 0.0f));
    gui::pushStyleVar(gui::StyleVar::WindowRounding, 0.0f);
    gui::pushStyleVar(gui::StyleVar::WindowBorderSize, 0.0f);
    const int host = gui::WindowFlags::NoDecoration | gui::WindowFlags::NoDocking | gui::WindowFlags::NoSavedSettings | gui::WindowFlags::NoMove |
                                  gui::WindowFlags::NoBringToFrontOnFocus | gui::WindowFlags::NoFocusOnAppearing | gui::WindowFlags::NoNavFocus;
    if (gui::begin("##EditorToolHost", nullptr, host))
        gui::dockSpace(middleDock(), glm::vec2(0.0f, 0.0f),
                         int(gui::DockNodeFlags::NoTabBar) | gui::DockNodeFlags::NoDockingSplit | gui::DockNodeFlags::NoUndocking);
    gui::end();
    gui::popStyleVar(3);
    this->*tool->shown = true;
    gui::setNextWindowDockId(middleDock(), gui::Cond::Always);
    // A tool that fails leaves the middle to the scene: it is drawn every frame whatever its open flag says.
    if (!drawPart(tool->name, [&] { (this->*tool->draw)(); }, &(this->*tool->shown))) openView(Workspace::Scene);
}

bool EditorModule::stageView() const {
    return m_tab == Tab::Tool && (m_view == Workspace::Animation || m_view == Workspace::Assets);
}

void EditorModule::stageLine(const glm::vec4& page, float toolWidth) {
    const float grip = std::max(4.0f, std::round(gui::fontSize() * 0.35f));
    gui::setNextWindowPos(glm::vec2(page.x + toolWidth - grip * 0.5f, page.y));
    gui::setNextWindowSize(glm::vec2(grip, page.w));
    gui::pushStyleVar(gui::StyleVar::WindowPadding, glm::vec2(0.0f, 0.0f));
    gui::pushStyleVar(gui::StyleVar::WindowBorderSize, 0.0f);
    const int flags = gui::WindowFlags::NoDecoration | gui::WindowFlags::NoDocking | gui::WindowFlags::NoSavedSettings | gui::WindowFlags::NoMove |
                      gui::WindowFlags::NoBackground | gui::WindowFlags::NoFocusOnAppearing | gui::WindowFlags::NoNavFocus;
    if (gui::begin("##StageLine", nullptr, flags)) {
        gui::invisibleButton("##line", glm::vec2(grip, page.w));
        const bool hot = gui::isItemHovered() || gui::isItemActive();
        if (hot) gui::setMouseCursor(gui::Cursor::ResizeEW);
        ui::tip("Drag to give the tool or the stage more room. The stage is the game: the Studio's copy and a placed asset stand there.");
        if (gui::isItemActive() && page.z > 1.0f)
            m_prefs.stageToolShare = std::clamp((gui::mousePos().x - page.x) / page.z, 0.25f, 0.85f);
        if (gui::isItemDeactivated()) keepPrefs();
        gui::windowDrawList().addLineV(page.x + toolWidth, page.y, page.y + page.w, ui::colour(hot ? ui::Colour::Orange : ui::Colour::Violet, hot ? 1.0f : 0.8f), hot ? 2.0f : 1.0f);
    }
    gui::end();
    gui::popStyleVar(2);
}

} // namespace khy
