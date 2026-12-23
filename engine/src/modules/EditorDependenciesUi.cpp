// The editor's Dependencies window (task 214, docs/EDITOR.md "Dependencies"): a game's
// dependency graph (khy/DepGraph.h: what the player must do, get and reach before the end) laid
// out by itself (khy/DepLayout.h: layers left to right, crossings swept out, swimlanes per room,
// player or act), with a matrix view and a time view beside it. Every change is checked at once:
// the bar turns green when the game can be finished and red when it can't, each node is ringed
// red or amber for the problems it is in, and each problem says in plain words what goes wrong
// (a soft lock: "use the only Small key on the Bone gate first and the Iron door can't be
// opened") with buttons that fix it. Kids mode: big nodes, few words, and a new need that would
// make a loop is refused with the reason. The graph is the truth; positions are only a view.
#include "khy/modules/EditorModule.h"
#include "khy/Steps.h"

#include "EditorWindows.h"
#include "khy/AssetCatalog.h"
#include "khy/DepGraph.h"
#include "khy/DepLayout.h"
#include "khy/DevTools.h"
#include "khy/EditorIcons.h"
#include "khy/EditorUi.h"
#include "khy/Gen.h"
#include "khy/DepScene.h"
#include "khy/Interactables.h"
#include "khy/Isolation.h"
#include "khy/modules/InteractionModule.h"
#include "khy/modules/ScriptModule.h"
#include "khy/Log.h"
#include "khy/RuntimeFolder.h"

#include "khy/Gui.h"
#include <nlohmann/json.hpp>

#include <algorithm>
#include <cfloat>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <functional>
#include <string>
#include <set>
#include <vector>
#include <utility>

namespace khy {

namespace tb = ui::icons::tb;
namespace tbf = ui::icons::tbf;
namespace fs = std::filesystem;

namespace {

enum class View : int { Graph, Matrix, Time };

// The window's own state (one editor a program).
struct DepView {
    dep::Graph graph;
    dep::Report report;
    dep::Drawing drawing;
    dep::Matrix matrix;
    dep::Timeline time;
    std::vector<dep::Fix> fixes;
    bool loaded = false, dirty = true, fit = true, changed = false;
    std::string source;              // the file it came from, or "dungeon 7"
    char path[512] = {};             // Save writes here
    std::vector<std::string> undo, redo;
    View view = View::Graph;
    dep::Lanes lanes = dep::Lanes::Room;
    bool kids = false;
    dep::EdgeKind newKind = dep::EdgeKind::Needs;
    dep::NodeKind addKind = dep::NodeKind::Task;
    int selected = -1;
    int hoverProblem = -1;
    int dragFrom = -1;               // a link being drawn from this node
    glm::vec2 pan{ 0.0f, 0.0f };
    float zoom = 1.0f;
    glm::vec2 fitSize{ 0.0f, 0.0f }; // the canvas size the last fit was made for
    glm::vec2 fitContent{ 0.0f, 0.0f }; // and the graph's size in layers and rows (a graph that grew after the fit needs a new one)
    bool moved = false;              // the person zoomed or panned: a resized panel then leaves the view alone
    float stretch = 1.0f;            // rows spread out to fill a tall view (a wide graph leaves room)
    std::string refused;             // kids mode: why the last link was refused
    std::vector<int> refusedLoop;    // the nodes of the loop it would have made
    int refusedFrames = 0;
    std::string note;                // the last action, for the status line
    int dungeonSeed = 7;
    // Game to graph (task 215): the graph read from the running scene, and what has happened in it since.
    bool fromScene = false;
    std::set<std::string> done;      // things that fired an output since the last reset
    dep::PlayOrder order;            // the same, in the order it happened
    std::vector<dep::Token> tokens;  // per node, when fromScene
    bool wantScene = false;          // asked for before the scene had scripts: read it as soon as it has
    int sceneWait = 0;               // frames since the scene was read again
    WireBus* watched = nullptr;      // the bus the observer is on
    std::string project;             // the open project's folder: Save writes only inside it (R7)
    std::string kept;                // the graph as opened or last saved: `changed` says whether it differs from this
    std::string sceneRead;           // the graph as last read from the scene: read again only when the scene gives another one
    std::function<void()> next;      // another graph to open, asked for while this one had unsaved changes (askFirst)
};
DepView& state() {
    static DepView v;
    return v;
}

std::string samplesDir() {
    const char* base = runtimeBasePath();
    return findAssetFolder("samples", { "KHY_DEP_SAMPLES" }, base ? base : "");
}

std::vector<std::string> sampleFiles() {
    std::vector<std::string> out;
    const std::string dir = samplesDir();
    if (dir.empty()) return out;
    std::error_code ec;
    for (const auto& e : fs::directory_iterator(dir, ec))
        if (e.path().extension() == ".json") out.push_back(e.path().string());
    std::sort(out.begin(), out.end());
    return out;
}

void recheck(DepView& v) {
    v.report = dep::check(v.graph);
    v.drawing = dep::layOut(v.graph, { v.lanes, 12 }, &v.report);
    v.matrix = dep::dsm(v.graph, v.report);
    v.time = dep::timeline(v.graph, v.report);
    v.fixes = dep::fixesFor(v.graph, v.report);
    if (v.selected >= static_cast<int>(v.graph.size())) v.selected = -1;
    v.dirty = false;
}

// Opens another graph in this one's place: at once, or, with changes that aren't saved, after the question askNext() shows.
void askFirst(DepView& v, std::function<void()> open) {
    if (v.changed) v.next = std::move(open);
    else open();
}

void take(DepView& v, dep::Graph g, std::string source) {
    v.graph = std::move(g);
    v.kept = dep::toJson(v.graph).dump();
    v.next = nullptr;
    v.source = std::move(source);
    v.loaded = true;
    v.dirty = true;
    v.fit = true;
    v.changed = false;
    v.selected = -1;
    v.undo.clear();
    v.redo.clear();
    v.refused.clear();
    v.fromScene = false;
}

// The open project's folder, kept on the view so Save knows where it may write.
void knowProject(DepView& v, Application* app) {
    auto* scripts = app ? app->getModule<ScriptModule>() : nullptr;
    v.project = scripts ? scripts->projectFolder() : std::string();
}

// A path from the path box: relative ones are in the project (not in the folder the program runs in).
std::string inProject(const DepView& v, const std::string& file) {
    const fs::path p(file);
    if (p.is_absolute() || v.project.empty()) return file;
    return (fs::path(v.project) / p).string();
}

bool openFile(DepView& v, const std::string& file) {
    dep::Graph g;
    std::string error;
    if (!dep::loadFile(file, g, &error)) {
        v.note = "Could not open " + file + ": " + error;
        log::get("editor")->warn("Dependencies: {}", v.note);
        return false;
    }
    take(v, std::move(g), fs::path(file).filename().string());
    // Save never writes back into a file outside the project (a shipped sample): it keeps a copy in <project>/dependencies/.
    const fs::path keep = isolation::saveCopyIn(v.project, "dependencies", file);
    const bool copy = !keep.empty() && !isolation::inside(file, { v.project });
    const std::string shown = keep.empty() ? file : fs::path(keep).lexically_relative(v.project).generic_string();
    std::snprintf(v.path, sizeof v.path, "%s", shown.c_str());
    v.note = copy ? "Opened " + file + ". It stays as it is: Save keeps your copy in the project, " + shown + "." : "Opened " + file;
    return true;
}

bool openSample(DepView& v, const char* name) {
    const std::string dir = samplesDir();
    if (dir.empty()) {
        v.note = "No samples folder next to the program (bin/samples).";
        return false;
    }
    return openFile(v, (fs::path(dir) / name).string());
}

dep::SceneFacts sceneFacts(Application* app, WireBus** busOut) {
    dep::SceneFacts facts;
    facts.name = "scene";
    auto* scripts = app ? app->getModule<ScriptModule>() : nullptr;
    if (!scripts) return facts;
    WireBus& bus = scripts->wires().bus();
    if (busOut) *busOut = &bus;
    facts.wires = bus.wires();
    for (const std::string& name : bus.thingNames()) {
        dep::SceneThing t;
        t.name = name;
        if (const WireThing* w = bus.thing(name); w && w->source.empty()) t.tags.push_back("zone");
        facts.things.push_back(std::move(t));
    }
    if (auto* im = app->getModule<InteractionModule>()) {
        for (const Interactable& it : im->things().all()) {
            auto found = std::find_if(facts.things.begin(), facts.things.end(), [&](const dep::SceneThing& t) { return t.name == it.name; });
            if (found == facts.things.end()) facts.things.push_back({ it.name, it.tags, {} });
            else found->tags.insert(found->tags.end(), it.tags.begin(), it.tags.end());
        }
    }
    return facts;
}

// Reads the graph out of what the scene has: the wire things (zones, buttons, a script's doors), the interactables
// and the wires between them (khy/DepScene.h). While the window shows it, it is read again whenever the scene changes
// (a wire added, a thing made) with what has happened so far kept.
bool openScene(DepView& v, Application* app, bool refresh = false) {
    WireBus* bus = nullptr;
    dep::SceneFacts facts = sceneFacts(app, &bus);
    if (!bus) {
        v.note = "No scene is open: open a project first.";
        return false;
    }
    dep::Extracted x = dep::fromScene(facts);
    // Compared with what the scene gave last time, not with the graph on screen: a step added by hand is no change of the scene.
    std::string read = dep::toJson(x.graph).dump();
    if (refresh && read == v.sceneRead) return true;
    v.sceneRead = std::move(read);
    if (refresh && v.changed) {
        v.note = "The scene changed. Your changes here stay as they are; From this scene reads it again.";
        return true;
    }
    const bool wasTiny = v.graph.size() <= 2;
    const std::set<std::string> keepDone = v.done;
    const dep::PlayOrder keepOrder = v.order;
    take(v, std::move(x.graph), "this scene");
    v.fromScene = true;
    v.done.clear();
    v.order = {};
    v.order.name = "this play";
    if (refresh) {
        v.done = keepDone;
        v.order = keepOrder;
        v.fit = wasTiny;
    } else {
        std::snprintf(v.path, sizeof v.path, "dependencies/scene.json"); // not the file that was open before
    }
    v.note = "Read " + std::to_string(v.graph.size()) + " steps from the scene's wires and tags.";
    for (const std::string& n : x.notes) v.note += " " + n;
    if (v.watched != bus) {
        v.watched = bus;
        bus->observer = [](const std::string& thing, const std::string&) {
            DepView& d = state();
            if (!d.fromScene || d.graph.find(thing) < 0) return;
            if (d.done.insert(thing).second) d.order.steps.push_back(thing);
        };
    }
    return true;
}

bool openDungeon(DepView& v) {
    const gen::Generator* g = gen::registry().find("dungeon");
    if (!g) return false;
    const gen::Result r = gen::run(*g, { { "seed", std::to_string(v.dungeonSeed) }, { "rules", "zelda" } });
    if (!r.ok) {
        v.note = "The dungeon generator failed: " + r.error;
        return false;
    }
    take(v, dep::fromLayout(r.layout), "dungeon seed " + std::to_string(v.dungeonSeed));
    std::snprintf(v.path, sizeof v.path, "dependencies/dungeon-%d.json", v.dungeonSeed);
    v.note = "Made from ./khy gen dungeon --seed " + std::to_string(v.dungeonSeed) + " --rules zelda";
    return true;
}

// Before a change: keep the graph for Ctrl+Z.
void remember(DepView& v) {
    v.undo.push_back(dep::toJson(v.graph).dump());
    if (v.undo.size() > 200) v.undo.erase(v.undo.begin());
    v.redo.clear();
    v.changed = true;
    v.dirty = true;
}

bool restore(DepView& v, std::vector<std::string>& from, std::vector<std::string>& to) {
    if (from.empty()) return false;
    to.push_back(dep::toJson(v.graph).dump());
    dep::Graph g;
    const bool read = dep::fromJson(nlohmann::json::parse(from.back()), g);
    from.pop_back();
    if (!read) log::get("Editor")->warn("the kept dependency graph does not read back: the graph stays as it is"); // it was written by toJson just above
    else v.graph = std::move(g);
    v.changed = dep::toJson(v.graph).dump() != v.kept;
    v.dirty = true;
    return true;
}

bool depSaveFile(DepView& v) {
    std::string why;
    const fs::path p = isolation::saveTarget(v.project, v.path, &why);
    if (p.empty()) {
        v.note = "Not saved. " + why;
        log::get("editor")->info("Dependencies: {}", v.note);
        return false;
    }
    std::error_code ec;
    if (p.has_parent_path()) khy::isolation::makeFolders(p.parent_path(), ec);
    khy::isolation::ofstream out(p);
    out << dep::toJson(v.graph).dump(2) << "\n";
    v.note = out ? "Saved " + p.string() : "Could not write " + p.string();
    if (out) {
        v.changed = false;
        v.kept = dep::toJson(v.graph).dump();
    }
    return static_cast<bool>(out);
}

// The question of askFirst: save this graph, drop its changes, or keep it.
void askNext(DepView& v) {
    static constexpr const char* kAsk = "Open another graph?##depNext";
    if (v.next && !gui::isPopupOpen(kAsk)) gui::openPopup(kAsk);
    if (!gui::beginPopupModal(kAsk, nullptr, gui::WindowFlags::AlwaysAutoResize)) return;
    gui::text("%s has changes that aren't saved.", v.source.empty() ? "This graph" : v.source.c_str());
    const auto go = [&] {
        const std::function<void()> open = std::move(v.next);
        v.next = nullptr;
        if (open) open();
        gui::closeCurrentPopup();
    };
    if (ui::button(tb::DeviceFloppy, "Save and open", "Saves this graph to the path box's file, then opens the other.") && depSaveFile(v)) go();
    gui::sameLine();
    if (ui::button(tb::Trash, "Open without saving", "Opens the other graph. The changes to this one are lost.")) go();
    gui::sameLine();
    if (ui::button(tb::ArrowBack, "Cancel", "Keeps this graph open.")) {
        v.next = nullptr;
        gui::closeCurrentPopup();
    }
    if (!v.note.empty() && v.changed && v.note.rfind("Not saved", 0) == 0) gui::textWrapped("%s", v.note.c_str());
    gui::endPopup();
}

bool applyFix(DepView& v, const dep::Fix& f) {
    dep::Graph next = v.graph;
    std::string error;
    if (!dep::apply(next, f, &error)) {
        v.note = "That fix no longer fits: " + error;
        return false;
    }
    remember(v);
    v.graph = std::move(next);
    v.note = "Fixed: " + f.label;
    return true;
}

// A new link from -> to; kids mode refuses one that would make a loop, and says why.
bool link(DepView& v, int from, int to) {
    if (from == to) return false;
    std::vector<int> loop;
    if (dep::wouldMakeCycle(v.graph, from, to, v.newKind, &loop)) {
        const std::string a = v.graph.node(from).name(), b = v.graph.node(to).name();
        if (v.kids) {
            v.refused = "No loops! \"" + a + "\" already needs \"" + b + "\" (" + std::to_string(loop.size()) +
                        " steps), so \"" + b + "\" can't need \"" + a + "\". Nobody could ever do either.";
            v.refusedLoop = std::move(loop);
            v.refusedFrames = 240;
            v.note = "Refused a loop";
            return false;
        }
    }
    remember(v);
    std::string error;
    if (!v.graph.addEdge(v.graph.node(from).id, v.graph.node(to).id, v.newKind, &error)) {
        v.undo.pop_back();
        v.note = error;
        return false;
    }
    v.note = "Linked " + v.graph.node(from).name() + " -> " + v.graph.node(to).name();
    return true;
}

int addNode(DepView& v) {
    remember(v);
    dep::Node n;
    n.kind = v.addKind;
    n.id = dep::freeId(v.graph, dep::toString(v.addKind));
    n.label = "New " + std::string(dep::toString(v.addKind));
    if (v.selected >= 0) n.room = v.graph.node(v.selected).kind == dep::NodeKind::Area ? v.graph.node(v.selected).id : v.graph.node(v.selected).room;
    const int at = v.graph.addNode(n);
    if (at >= 0 && v.selected >= 0) v.graph.addEdge(v.graph.node(v.selected).id, n.id, v.newKind);
    v.selected = at;
    v.note = "Added " + n.id;
    return at;
}

void removeNode(DepView& v, int node) {
    if (node < 0) return;
    remember(v);
    v.note = "Removed " + v.graph.node(node).name();
    v.graph = dep::without(v.graph, node, -1);
    v.selected = -1;
}

// ---------------------------------------------------------------- colours

uint32_t kindColour(dep::NodeKind k) {
    using K = dep::NodeKind;
    switch (k) {
    case K::Start: case K::Goal: return ui::colour(ui::Colour::Violet);
    case K::Key: case K::Item: return ui::colour(ui::Colour::Teal);
    case K::Lock: return ui::colour(ui::Colour::Orange);
    case K::Area: return ui::colour(ui::Colour::Slate);
    case K::Slay: case K::Button: return ui::colour(ui::Colour::Magenta);
    case K::Puzzle: case K::Task: return ui::colour(ui::Colour::Periwinkle);
    default: return ui::colour(ui::Colour::Plum);
    }
}

uint32_t edgeColour(dep::EdgeKind k, float a = 1.0f) {
    switch (k) {
    case dep::EdgeKind::Needs: return ui::colour(ui::Colour::Mist, 0.75f * a);
    case dep::EdgeKind::Uses: return ui::colour(ui::Colour::Orange, a);
    case dep::EdgeKind::Unlocks: return ui::colour(ui::Colour::Lime, a);
    case dep::EdgeKind::LeadsTo: return ui::colour(ui::Colour::Cyan, 0.7f * a);
    }
    return ui::colour(ui::Colour::Mist, a);
}

const char* edgeWord(dep::EdgeKind k, bool kids) {
    switch (k) {
    case dep::EdgeKind::Needs: return "needs";
    case dep::EdgeKind::Uses: return kids ? "uses up" : "uses";
    case dep::EdgeKind::Unlocks: return kids ? "opens" : "unlocks";
    case dep::EdgeKind::LeadsTo: return kids ? "walk to" : "leads to";
    }
    return "";
}

// Per node: 2 an error is about it, 1 a warning, 0 fine.
std::vector<int> trouble(const DepView& v) {
    std::vector<int> t(v.graph.size(), 0);
    for (const dep::Problem& p : v.report.problems) {
        const int level = p.severity == dep::Severity::Error ? 2 : p.severity == dep::Severity::Warning ? 1 : 0;
        for (int n : p.nodes)
            if (n >= 0 && static_cast<size_t>(n) < t.size()) t[static_cast<size_t>(n)] = std::max(t[static_cast<size_t>(n)], level);
    }
    return t;
}

bool inList(const std::vector<int>& list, int v) { return std::find(list.begin(), list.end(), v) != list.end(); }

// ---------------------------------------------------------------- the graph view

void depGraphView(DepView& v, glm::vec2 size) {
    gui::DrawList dl = gui::windowDrawList();
    const glm::vec2 o = gui::cursorScreenPos();
    gui::invisibleButton("##depCanvas", size, gui::ButtonFlags::MouseButtonLeft | gui::ButtonFlags::MouseButtonRight);
    ui::tip("The dependency graph, laid out by itself: what comes first is on the left. Click a node to pick it; drag from one node to "
            "another to link them (the link kind is set above); right-drag pans, the wheel zooms, Delete removes the picked node.");
    const bool hovered = gui::isItemHovered();
    dl.pushClipRect(o, glm::vec2(o.x + size.x, o.y + size.y), true);
    dl.addRectFilled(o, glm::vec2(o.x + size.x, o.y + size.y), ui::colour(ui::Colour::Night));

    const float big = v.kids ? 1.7f : 1.0f;
    const float fs = gui::fontSize();
    const float nodeW = fs * 8.0f * big, nodeH = fs * 2.6f * big;
    const float colW = nodeW * 1.32f;
    float rowH = nodeH * 1.05f;
    const dep::Drawing& d = v.drawing;
    const float contentW = static_cast<float>(std::max(1, d.layers)) * colW, contentH = std::max(1.0f, d.rows) * rowH;
    const float laneLabel = d.lanes.empty() ? 0.0f : fs * 6.5f;
    // The panel grew or shrank (the taller bottom panel, a dock drag) and nobody has moved the view: fit again.
    if (!v.fit && !v.moved &&
        (std::fabs(size.x - v.fitSize.x) > 2.0f || std::fabs(size.y - v.fitSize.y) > 2.0f || v.fitContent != glm::vec2(contentW, contentH)))
        v.fit = true;
    if (v.fit) {
        v.fitSize = size;
        v.fitContent = glm::vec2(contentW, contentH);
        v.moved = false;
        const float fitX = (size.x - laneLabel - fs * 2.0f) / contentW, fitY = (size.y - fs * 2.0f) / contentH;
        v.zoom = std::clamp(std::min(fitX, fitY), 0.05f, 1.5f);
        // Fit on both axes, Kids mode too: a graph wider or taller than the canvas shrinks its nodes (down to 0.05) so no node or lane is cut off.
        v.stretch = std::clamp((size.y - fs * 2.0f) / (contentH * v.zoom), 1.0f, 2.2f);
        v.pan = glm::vec2(laneLabel + (size.x - laneLabel - contentW * v.zoom) * 0.5f, (size.y - contentH * v.zoom * v.stretch) * 0.5f);
        v.fit = false;
    }
    if (hovered && gui::mouseWheel() != 0.0f) {
        const glm::vec2 m(gui::mousePos().x - o.x, gui::mousePos().y - o.y);
        const float z = std::clamp(v.zoom * std::pow(1.15f, gui::mouseWheel()), 0.05f, 3.0f);
        v.pan = glm::vec2(m.x - (m.x - v.pan.x) * z / v.zoom, m.y - (m.y - v.pan.y) * z / v.zoom);
        v.zoom = z;
        v.moved = true;
    }
    if (gui::isItemActive() && gui::isMouseDragging(khy::MouseButton::Right)) {
        v.moved = true;
        v.pan.x += gui::mouseDelta().x;
        v.pan.y += gui::mouseDelta().y;
    }
    const float z = v.zoom;
    rowH *= v.stretch;
    auto at = [&](glm::vec2 p) { return glm::vec2(o.x + v.pan.x + (p.x * colW + nodeW * 0.5f) * z, o.y + v.pan.y + p.y * rowH * z); };
    const float hw = nodeW * 0.5f * z, hh = nodeH * 0.42f * z * std::min(v.stretch, 1.8f);

    // Lanes: bands with their names on the left.
    for (size_t k = 0; k < d.lanes.size(); ++k) {
        const float y0 = o.y + v.pan.y + d.laneTop[k] * rowH * z, y1 = o.y + v.pan.y + d.laneBottom[k] * rowH * z;
        dl.addRectFilled(glm::vec2(o.x, y0), glm::vec2(o.x + size.x, y1), ui::colour(k % 2 ? ui::Colour::Panel : ui::Colour::Plum, 0.55f));
        dl.addLine(glm::vec2(o.x, y1), glm::vec2(o.x + size.x, y1), ui::colour(ui::Colour::Muted, 0.35f));
        dl.addText(glm::vec2(o.x + fs * 0.4f, y0 + fs * 0.2f), ui::colour(ui::Colour::Muted), d.lanes[k].c_str());
    }

    const std::vector<int> bad = trouble(v);
    const dep::Problem* lit = v.hoverProblem >= 0 && static_cast<size_t>(v.hoverProblem) < v.report.problems.size()
                                  ? &v.report.problems[static_cast<size_t>(v.hoverProblem)] : nullptr;
    // Wires: through their waypoints, a curve between neighbouring layers, an arrow at the end.
    for (const dep::Wire& w : d.wires) {
        if (w.points.size() < 2) continue;
        const dep::Edge& e = v.graph.edges()[static_cast<size_t>(w.edge)];
        const bool crit = inList(v.report.critical, e.from) && inList(v.report.critical, e.to);
        const bool pick = v.selected == e.from || v.selected == e.to;
        const float th = (crit ? 3.0f : 1.6f) * std::max(0.6f, z) * big;
        const uint32_t col = w.reversed ? ui::colour(ui::Colour::Bad) : edgeColour(e.kind, pick ? 1.0f : 0.85f);
        for (size_t i = 0; i + 1 < w.points.size(); ++i) {
            glm::vec2 a = at(w.points[i]), b = at(w.points[i + 1]);
            const bool fwd = b.x >= a.x;
            if (i == 0) a.x += fwd ? hw : -hw;
            if (i + 2 == w.points.size()) b.x -= fwd ? hw : -hw;
            const float dx = (b.x - a.x) * 0.5f;
            if (e.kind == dep::EdgeKind::LeadsTo) {
                // Walking: dotted.
                const int steps = 18;
                for (int s = 0; s < steps; s += 2) {
                    auto bez = [&](float t) {
                        const float u = 1.0f - t;
                        return glm::vec2(u * u * u * a.x + 3 * u * u * t * (a.x + dx) + 3 * u * t * t * (b.x - dx) + t * t * t * b.x,
                                      u * u * u * a.y + 3 * u * u * t * a.y + 3 * u * t * t * b.y + t * t * t * b.y);
                    };
                    dl.addLine(bez(static_cast<float>(s) / steps), bez(static_cast<float>(s + 1) / steps), col, th);
                }
            } else {
                dl.addBezierCubic(a, glm::vec2(a.x + dx, a.y), glm::vec2(b.x - dx, b.y), b, col, th);
            }
            if (i + 2 == w.points.size()) {
                const float s = 6.0f * std::max(0.7f, z) * big, dir = fwd ? 1.0f : -1.0f;
                dl.addTriangleFilled(b, glm::vec2(b.x - s * dir, b.y - s * 0.6f), glm::vec2(b.x - s * dir, b.y + s * 0.6f), col);
            }
        }
    }

    // Nodes.
    int hoverNode = -1;
    const glm::vec2 mouse = gui::mousePos();
    gui::Font* font = gui::font();
    for (size_t i = 0; i < v.graph.size(); ++i) {
        const int n = static_cast<int>(i);
        const dep::Node& node = v.graph.node(n);
        const glm::vec2 c = at(glm::vec2(static_cast<float>(d.layer[i]), d.row[i]));
        const glm::vec2 a(c.x - hw, c.y - hh), b(c.x + hw, c.y + hh);
        if (hovered && mouse.x >= a.x && mouse.x <= b.x && mouse.y >= a.y && mouse.y <= b.y) hoverNode = n;
        const bool reached = i < v.report.reached.size() && v.report.reached[i];
        const bool round = node.kind == dep::NodeKind::Start || node.kind == dep::NodeKind::Goal;
        const float rounding = round ? hh : 4.0f * z;
        const uint32_t fill = reached ? kindColour(node.kind) : ui::colour(ui::Colour::Panel);
        dl.addRectFilled(a, b, fill, rounding);
        // The live check: red for an error, amber for a warning, green when it is fine and reached.
        const uint32_t ring = bad[i] == 2 ? ui::colour(ui::Colour::Bad) : bad[i] == 1 ? ui::colour(ui::Colour::Warn)
                              : reached ? ui::colour(ui::Colour::Good, 0.8f) : ui::colour(ui::Colour::Muted);
        float th = (bad[i] ? 3.0f : 1.5f) * std::max(0.7f, z) * big;
        if (lit && inList(lit->nodes, n)) th *= 2.0f;
        dl.addRect(a, b, ring, rounding, th);
        if (v.fromScene && i < v.tokens.size()) {
            // The token view: green once done, amber when it can be done now, a dim dot when it waits.
            const dep::Token tk = v.tokens[i];
            if (tk == dep::Token::Done) dl.addRectFilled(glm::vec2(a.x + 3, a.y + 3), glm::vec2(a.x + 3 + 8 * z, a.y + 3 + 8 * z), ui::colour(ui::Colour::Good), 4.0f * z);
            else if (tk == dep::Token::Available) dl.addRect(glm::vec2(a.x - 4, a.y - 4), glm::vec2(b.x + 4, b.y + 4), ui::colour(ui::Colour::Warn), rounding + 4, 2.5f);
        }
        if (inList(v.report.critical, n)) dl.addRect(glm::vec2(a.x - 3, a.y - 3), glm::vec2(b.x + 3, b.y + 3), ui::colour(ui::Colour::Neon, 0.6f), rounding + 3, 1.0f);
        if (v.selected == n) dl.addRect(glm::vec2(a.x - 5, a.y - 5), glm::vec2(b.x + 5, b.y + 5), ui::colour(ui::Colour::Cyan), rounding + 5, 2.0f);
        if (v.refusedFrames > 0 && inList(v.refusedLoop, n))
            dl.addRect(glm::vec2(a.x - 7, a.y - 7), glm::vec2(b.x + 7, b.y + 7), ui::colour(ui::Colour::Bad, std::min(1.0f, static_cast<float>(v.refusedFrames) / 60.0f)), rounding + 7, 4.0f);
        // The words: its name, and under it its kind (and count, minutes) when there is room.
        // The words: its name in up to three lines, and under it its kind when there is room.
        const float textSize = fs * std::clamp(z * 1.25f, 0.85f, 1.4f) * (v.kids ? 1.35f : 1.0f);
        const float maxW = hw * 2.0f - 6.0f;
        const int maxLines = std::max(1, std::min(3, static_cast<int>(hh * 2.0f / (textSize * 1.05f))));
        std::vector<std::string> lines;
        {
            std::string rest = node.name(), cur;
            size_t atHere = 0;
            while (atHere <= rest.size()) {
                size_t sp = rest.find(' ', atHere);
                if (sp == std::string::npos) sp = rest.size();
                const std::string word = rest.substr(atHere, sp - atHere);
                const std::string tryLine = cur.empty() ? word : cur + " " + word;
                if (!cur.empty() && gui::fontTextSize(font, textSize, tryLine.c_str()).x > maxW) {
                    lines.push_back(cur);
                    cur = word;
                } else {
                    cur = tryLine;
                }
                atHere = sp + 1;
            }
            if (!cur.empty()) lines.push_back(cur);
            if (static_cast<int>(lines.size()) > maxLines) {
                lines.resize(static_cast<size_t>(maxLines));
                lines.back() += "..";
            }
            for (std::string& l : lines)
                while (l.size() > 3 && gui::fontTextSize(font, textSize, l.c_str()).x > maxW) l = l.substr(0, l.size() - 3) + "..";
        }
        const bool sub = static_cast<int>(lines.size()) < maxLines;
        const float lineH = textSize * 1.02f;
        const float block = lineH * static_cast<float>(lines.size()) + (sub ? textSize * 0.85f : 0.0f);
        float ty = c.y - block * 0.5f;
        // Words that read on their box (task 214b): dark on a light box, light on a dark one, never grey on grey.
        const float luma = (0.299f * static_cast<float>(fill & 0xFF) + 0.587f * static_cast<float>((fill >> 8) & 0xFF) + 0.114f * static_cast<float>((fill >> 16) & 0xFF)) / 255.0f;
        const uint32_t ink = luma > 0.55f ? ui::colour(ui::Colour::Night) : 0xFFF2F2F2u;
        for (const std::string& l : lines) {
            const glm::vec2 ts = gui::fontTextSize(font, textSize, l.c_str());
            dl.addText(font, textSize, glm::vec2(c.x - ts.x * 0.5f, ty), ink, l.c_str());
            ty += lineH;
        }
        if (sub) {
            char line[96];
            std::snprintf(line, sizeof line, "%s%s%s", dep::toString(node.kind),
                          node.count > 1 ? (" x" + std::to_string(node.count)).c_str() : "",
                          bad[i] == 2 ? "  !" : node.optional ? "  (side)" : "");
            const float ss = textSize * 0.8f;
            const glm::vec2 s2 = gui::fontTextSize(font, ss, line);
            dl.addText(font, ss, glm::vec2(c.x - s2.x * 0.5f, ty), (ink & 0x00FFFFFFu) | 0xD0000000u, line);
        }
    }

    // Picking and linking.
    if (hovered && gui::isMouseClicked(khy::MouseButton::Left)) {
        v.dragFrom = hoverNode;
        v.selected = hoverNode;
    }
    if (v.dragFrom >= 0 && static_cast<size_t>(v.dragFrom) < v.graph.size()) {
        if (gui::isMouseDown(khy::MouseButton::Left)) {
            if (gui::isMouseDragging(khy::MouseButton::Left)) {
                const size_t f = static_cast<size_t>(v.dragFrom);
                const glm::vec2 c = at(glm::vec2(static_cast<float>(d.layer[f]), d.row[f]));
                dl.addLine(glm::vec2(c.x + hw, c.y), mouse, edgeColour(v.newKind), 2.5f * big);
            }
        } else {
            if (hoverNode >= 0 && hoverNode != v.dragFrom) link(v, v.dragFrom, hoverNode);
            v.dragFrom = -1;
        }
    }
    if (hoverNode >= 0) {
        const dep::Node& node = v.graph.node(hoverNode);
        gui::setTooltip("%s (%s)%s%s", node.name().c_str(), dep::toString(node.kind), node.room.empty() ? "" : ", in ", node.room.c_str());
    }
    if (v.refusedFrames > 0) {
        --v.refusedFrames;
        const float a = std::min(1.0f, static_cast<float>(v.refusedFrames) / 60.0f);
        const glm::vec2 p(o.x + fs, o.y + size.y - fs * 4.2f);
        dl.addRectFilled(p, glm::vec2(o.x + size.x - fs, p.y + fs * 3.4f), ui::colour(ui::Colour::Bad, 0.85f * a), 6.0f);
        dl.addText(font, fs * (v.kids ? 1.4f : 1.0f), glm::vec2(p.x + fs * 0.6f, p.y + fs * 0.4f), ui::colour(ui::Colour::Mist, a), v.refused.c_str(), nullptr,
                    size.x - fs * 3.2f);
    }
    dl.popClipRect();
}

// ---------------------------------------------------------------- the matrix view

void matrixView(DepView& v, glm::vec2 size) {
    gui::DrawList dl = gui::windowDrawList();
    const glm::vec2 o = gui::cursorScreenPos();
    gui::invisibleButton("##depMatrix", size);
    ui::tip("The dependency matrix: a row and a column per node, in play order. A mark in a row says that node needs the column's node. "
            "In a good order every mark is under the diagonal; a red cell above it is a loop or a need on a later step. Click a row to pick it.");
    const dep::Matrix& m = v.matrix;
    const size_t n = m.order.size();
    dl.addRectFilled(o, glm::vec2(o.x + size.x, o.y + size.y), ui::colour(ui::Colour::Night));
    if (n == 0) return;
    const float fs = gui::fontSize();
    const float label = fs * 11.0f;
    const float cell = std::clamp(std::min((size.x - label - fs) / static_cast<float>(n), (size.y - fs * 4.0f) / static_cast<float>(n)), 6.0f, fs * 2.2f);
    const glm::vec2 g0(o.x + label, o.y + fs * 2.0f);
    const glm::vec2 mouse = gui::mousePos();
    int hoverRow = -1;
    for (size_t r = 0; r < n; ++r) {
        const int node = m.order[r];
        const float y = g0.y + static_cast<float>(r) * cell;
        if (mouse.y >= y && mouse.y < y + cell && mouse.x >= o.x && mouse.x < g0.x + cell * static_cast<float>(n)) hoverRow = node;
        const bool pick = v.selected == node;
        std::string name = v.graph.node(node).name();
        if (name.size() > 22) name = name.substr(0, 20) + "..";
        if (cell >= fs * 0.75f) dl.addText(glm::vec2(o.x + 4, y + (cell - fs) * 0.5f), pick ? ui::colour(ui::Colour::Cyan) : ui::colour(ui::Colour::Mist), name.c_str());
        char num[24];
        std::snprintf(num, sizeof num, "%zu", r + 1);
        if (cell >= fs * 0.9f) dl.addText(glm::vec2(g0.x + static_cast<float>(r) * cell + 2, o.y + 2), ui::colour(ui::Colour::Muted), num);
        for (size_t c = 0; c < n; ++c) {
            const glm::vec2 a(g0.x + static_cast<float>(c) * cell, y), b(a.x + cell - 1, a.y + cell - 1);
            const uint8_t k = m.cell[r][c];
            uint32_t col = r == c ? ui::colour(ui::Colour::Muted, 0.5f) : (pick || v.selected == m.order[c]) ? ui::colour(ui::Colour::Panel) : ui::colour(ui::Colour::Plum, 0.6f);
            if (k) col = c > r ? ui::colour(ui::Colour::Bad) : edgeColour(static_cast<dep::EdgeKind>(k - 1));
            dl.addRectFilled(a, b, col);
        }
    }
    if (gui::isItemClicked() && hoverRow >= 0) v.selected = hoverRow;
    char line[128];
    std::snprintf(line, sizeof line, "%zu nodes, %d marks above the diagonal", n, m.above);
    dl.addText(glm::vec2(o.x + 4, g0.y + cell * static_cast<float>(n) + fs * 0.4f), m.above ? ui::colour(ui::Colour::Bad) : ui::colour(ui::Colour::Good), line);
}

// ---------------------------------------------------------------- the time view

void timeView(DepView& v, glm::vec2 size) {
    gui::DrawList dl = gui::windowDrawList();
    const glm::vec2 o = gui::cursorScreenPos();
    gui::invisibleButton("##depTime", size);
    ui::tip("The time view: each step starts when its needs are done, at the earliest, and lasts its minutes (striped: no minutes given, "
            "a quarter minute guessed). The bright bars are the critical path: the chain that sets the shortest play time.");
    dl.addRectFilled(o, glm::vec2(o.x + size.x, o.y + size.y), ui::colour(ui::Colour::Night));
    const float fs = gui::fontSize();
    const float label = fs * 11.0f;
    std::vector<int> rows;
    for (int nIdx : v.report.order)
        if (static_cast<size_t>(nIdx) < v.time.bars.size() && v.time.bars[static_cast<size_t>(nIdx)].shown) rows.push_back(nIdx);
    std::stable_sort(rows.begin(), rows.end(), [&](int a, int b) { return v.time.bars[static_cast<size_t>(a)].start < v.time.bars[static_cast<size_t>(b)].start; });
    if (rows.empty() || v.time.total <= 0.0f) {
        dl.addText(glm::vec2(o.x + 6, o.y + 6), ui::colour(ui::Colour::Muted), "Nothing can be played yet: the start reaches nothing.");
        return;
    }
    const float rowH = std::clamp((size.y - fs * 3.0f) / static_cast<float>(rows.size()), 4.0f, fs * 1.6f);
    const float perMin = (size.x - label - fs * 2.0f) / v.time.total;
    const glm::vec2 g0(o.x + label, o.y + fs * 1.8f);
    // Minute ticks.
    const float step = v.time.total > 30.0f ? 5.0f : v.time.total > 8.0f ? 1.0f : 0.5f;
    for (const float t : khy::steps<float>(0.0f, v.time.total + 1e-3f, step)) {
        const float x = g0.x + t * perMin;
        dl.addLine(glm::vec2(x, g0.y), glm::vec2(x, g0.y + rowH * static_cast<float>(rows.size())), ui::colour(ui::Colour::Muted, 0.25f));
        char tick[16];
        std::snprintf(tick, sizeof tick, "%g", static_cast<double>(t));
        dl.addText(glm::vec2(x - 4, o.y + 2), ui::colour(ui::Colour::Muted), tick);
    }
    const glm::vec2 mouse = gui::mousePos();
    for (size_t r = 0; r < rows.size(); ++r) {
        const int node = rows[r];
        const dep::Bar& b = v.time.bars[static_cast<size_t>(node)];
        const float y = g0.y + static_cast<float>(r) * rowH;
        if (rowH >= fs * 0.7f) {
            std::string name = v.graph.node(node).name();
            if (name.size() > 22) name = name.substr(0, 20) + "..";
            dl.addText(glm::vec2(o.x + 4, y + (rowH - fs) * 0.5f), v.selected == node ? ui::colour(ui::Colour::Cyan) : ui::colour(ui::Colour::Mist), name.c_str());
        }
        const glm::vec2 a(g0.x + b.start * perMin, y + 1), e(g0.x + (b.start + std::max(b.length, 0.02f)) * perMin, y + rowH - 2);
        const uint32_t col = b.critical ? ui::colour(ui::Colour::Neon) : ui::colour(ui::Colour::Slate);
        dl.addRectFilled(a, e, b.guessed ? (col & 0x00ffffffu) | 0x70000000u : col, 2.0f);
        if (b.guessed)
            for (const float x : khy::stepsBelow<float>(a.x, e.x, 6.0f)) dl.addLine(glm::vec2(x, e.y), glm::vec2(std::min(x + 4.0f, e.x), a.y), ui::colour(ui::Colour::Night, 0.6f));
        if (v.selected == node) dl.addRect(glm::vec2(a.x - 2, a.y - 2), glm::vec2(e.x + 2, e.y + 2), ui::colour(ui::Colour::Cyan), 2.0f, 2.0f);
        if (gui::isItemClicked() && mouse.y >= y && mouse.y < y + rowH) v.selected = node;
    }
    char line[160];
    std::snprintf(line, sizeof line, "%.1f min at the quickest; the critical path has %d steps", static_cast<double>(v.time.total), v.report.criticalSteps);
    dl.addText(glm::vec2(o.x + 4, o.y + size.y - fs * 1.2f), ui::colour(ui::Colour::Mist), line);
}

// ---------------------------------------------------------------- the side: problems, the picked node

void problemsList(DepView& v) {
    v.hoverProblem = -1;
    if (v.report.problems.empty()) {
        gui::textColored(gui::toVec4(ui::colour(ui::Colour::Good)), "%s", v.kids ? "All good: it can be finished!" : "No problems.");
        return;
    }
    for (size_t i = 0; i < v.report.problems.size(); ++i) {
        const dep::Problem& p = v.report.problems[i];
        if (v.kids && p.severity == dep::Severity::Note) continue;
        gui::pushId(static_cast<int>(i));
        const ui::Colour c = p.severity == dep::Severity::Error ? ui::Colour::Bad : p.severity == dep::Severity::Warning ? ui::Colour::Warn : ui::Colour::Info;
        ui::icon(p.severity == dep::Severity::Error ? tb::CircleX : p.severity == dep::Severity::Warning ? tb::AlertTriangle : tb::Bulb, ui::colour(c));
        gui::sameLine();
        gui::beginGroup();
        gui::pushTextWrapPos(0.0f);
        gui::textUnformatted(p.message.c_str());
        if (!v.kids && !p.fix.empty()) gui::textDisabled("%s", p.fix.c_str());
        gui::popTextWrapPos();
        for (const dep::Fix& f : v.fixes) {
            if (f.problem != static_cast<int>(i)) continue;
            gui::pushId(&f);
            const bool clicked = ui::button(tb::Bulb, f.label.c_str(), "Change the graph this way (Ctrl+Z takes it back); the check runs again at once.");
            gui::popId();
            if (clicked) {
                applyFix(v, f);
                gui::endGroup();
                gui::popId();
                return; // the fixes list changed
            }
        }
        gui::endGroup();
        if (gui::isItemHovered()) v.hoverProblem = static_cast<int>(i);
        gui::separator();
        gui::popId();
    }
}

bool kindCombo(const char* label, dep::NodeKind& kind, const char* tip) {
    bool changed = false;
    const bool open = gui::beginCombo(label, dep::toString(kind));
    ui::tip(tip);
    if (open) {
        for (int k = 0; k <= static_cast<int>(dep::NodeKind::Button); ++k) {
            const auto nk = static_cast<dep::NodeKind>(k);
            if (gui::selectable(dep::toString(nk), nk == kind)) {
                kind = nk;
                changed = true;
            }
        }
        gui::endCombo();
    }
    return changed;
}

void pickedNode(DepView& v) {
    if (v.selected < 0 || static_cast<size_t>(v.selected) >= v.graph.size()) {
        gui::textDisabled("Click a node to change it.");
        return;
    }
    dep::Node& n = v.graph.node(v.selected);
    gui::text("%s", n.id.c_str());
    ui::itemTip("Its id: what links name. Change the label for people instead.");
    // Edits: remember first, so each field's change is one undo step.
    auto edited = [&](bool changed) {
        if (gui::isItemActivated()) remember(v);
        if (changed) v.dirty = true;
    };
    char buf[128];
    std::snprintf(buf, sizeof buf, "%s", n.label.c_str());
    gui::setNextItemWidth(-1);
    const bool lab = gui::inputText("##label", buf, sizeof buf);
    ui::tip("Its name for people.");
    edited(lab);
    if (lab) n.label = buf;
    dep::NodeKind k = n.kind;
    if (kindCombo("Kind", k, "What it is: start, goal, task, puzzle, item, key, lock, area, event, beat, and/or gates, slay N, a weighted button.")) {
        remember(v);
        v.graph.node(v.selected).kind = k;
    }
    if (v.kids) {
        bool opt = n.optional;
        if (gui::checkbox("Just for fun (not needed)", &opt)) {
            remember(v);
            v.graph.node(v.selected).optional = opt;
        }
        ui::tip("A side quest: the end doesn't need it.");
    } else {
        int count = n.count;
        ui::fieldLabel("Count");
        gui::setNextItemWidth(gui::fontSize() * 6.0f);
        const bool cnt = gui::inputInt("##Count", &count);
        ui::tip("Items and keys: how many copies the game has (a used-up item runs out).");
        edited(cnt);
        if (cnt) v.graph.node(v.selected).count = std::max(1, count);
        float minutes = n.minutes;
        ui::fieldLabel("Minutes");
        gui::setNextItemWidth(gui::fontSize() * 6.0f);
        const bool mins = gui::dragFloat("##Minutes", &minutes, 0.05f, 0.0f, 120.0f, "%.2f");
        ui::tip("How long it takes to do: the time view and the critical path add these up.");
        edited(mins);
        if (mins) v.graph.node(v.selected).minutes = std::max(0.0f, minutes);
        std::snprintf(buf, sizeof buf, "%s", n.room.c_str());
        ui::fieldLabel("Room");
        gui::setNextItemWidth(gui::fontSize() * 8.0f);
        const bool room = gui::inputText("##Room", buf, sizeof buf);
        ui::tip("The room or area it stands in (an area's id): the room swimlanes group by this.");
        edited(room);
        if (room) v.graph.node(v.selected).room = buf;
        std::snprintf(buf, sizeof buf, "%s", n.lane.c_str());
        ui::fieldLabel("Player");
        gui::setNextItemWidth(gui::fontSize() * 8.0f);
        const bool lane = gui::inputText("##Player", buf, sizeof buf);
        ui::tip("Which player or character does it (free text): the player swimlanes group by this.");
        edited(lane);
        if (lane) v.graph.node(v.selected).lane = buf;
        int players = n.minPlayers;
        ui::fieldLabel("Players");
        gui::setNextItemWidth(gui::fontSize() * 6.0f);
        const bool pl = gui::inputInt("##Players", &players);
        ui::tip("A co-op step needs this many players. The check proves one player can still finish: co-op is a bonus.");
        edited(pl);
        if (pl) v.graph.node(v.selected).minPlayers = std::clamp(players, 1, 8);
        bool opt = n.optional, refill = n.refill, any = n.any;
        if (gui::checkbox("Optional", &opt)) { remember(v); v.graph.node(v.selected).optional = opt; }
        ui::tip("A side quest: no warning when it helps nothing towards the goal.");
        gui::sameLine();
        if (gui::checkbox("Comes back", &refill)) { remember(v); v.graph.node(v.selected).refill = refill; }
        ui::tip("An item that never runs out (a bomb flower, a shop): using it up is fine.");
        gui::sameLine();
        if (gui::checkbox("Any need", &any)) { remember(v); v.graph.node(v.selected).any = any; }
        ui::tip("One of its needs is enough (an or), instead of all of them.");
    }
    // Its links, each with a button to take it away.
    const dep::Graph& g = v.graph;
    for (int pass = 0; pass < 2; ++pass)
        for (int e : pass == 0 ? g.in(v.selected) : g.out(v.selected)) {
            const dep::Edge& ed = g.edges()[static_cast<size_t>(e)];
            gui::pushId(e);
            const bool x = ui::iconButton(tb::Trash, "##unlink", "Take this link away.");
            gui::popId();
            gui::sameLine();
            if (pass == 0) gui::text("%s %s it", g.node(ed.from).name().c_str(), edgeWord(ed.kind, v.kids));
            else gui::text("it %s %s", edgeWord(ed.kind, v.kids), g.node(ed.to).name().c_str());
            if (x) {
                remember(v);
                v.graph = dep::without(v.graph, -1, e);
                return;
            }
        }
    if (ui::button(tb::Trash, "Remove node", "Take this node and its links out (Ctrl+Z puts it back).")) removeNode(v, v.selected);
}

} // namespace

bool EditorModule::showDependencies() {
    openView(Workspace::Graph, editor_windows::kDependencies);
    m_showDependencies = true;
    m_dependenciesPlace = true;
    focusWindow(editor_windows::kDependencies);
    DepView& v = state();
    knowProject(v, m_app);
    if (!v.loaded) {
        if (const char* file = dev::env("KHY_DEP_FILE"); file && *file) openFile(v, file);
        else openSample(v, "dungeon-broken.json");
    }
    return true;
}

bool EditorModule::dependenciesAction(const char* action) {
    DepView& v = state();
    knowProject(v, m_app);
    const std::string a = action;
    if (a != "kids" && a != "tryLoop") showDependencies();
    // Another graph: with unsaved changes here the panel asks first, and the action counts as done.
    const auto other = [&v](std::function<bool()> open) {
        if (!v.changed) return open();
        askFirst(v, [later = std::move(open)] { later(); });
        return true;
    };
    if (a == "openBroken") return other([&v] { return openSample(v, "dungeon-broken.json"); });
    if (a == "openGood") return other([&v] { return openSample(v, "dungeon-good.json"); });
    if (a == "openDungeon") return other([&v] { return openDungeon(v); });
    if (a == "graph") { v.view = View::Graph; return true; }
    if (a == "matrix") { v.view = View::Matrix; return true; }
    if (a == "time") { v.view = View::Time; return true; }
    if (a == "lanes") {
        v.lanes = static_cast<dep::Lanes>((static_cast<int>(v.lanes) + 1) % 4);
        v.dirty = v.fit = true;
        return true;
    }
    if (a == "kids") {
        showDependencies();
        v.kids = !v.kids;
        v.fit = true;
        if (v.kids) v.view = View::Graph;
        return true;
    }
    if (a == "fromScene")
        return other([&v, app = m_app] {
            v.wantScene = !openScene(v, app); // no scene yet: read as soon as there is one
            return !v.wantScene;
        });
    if (a == "fixFirst") {
        if (v.dirty) recheck(v);
        return !v.fixes.empty() && applyFix(v, v.fixes.front());
    }
    if (a == "undo") return restore(v, v.undo, v.redo);
    if (a == "tryLoop") {
        // Kids mode's guard, shown: the goal asked to come before the start.
        showDependencies();
        if (v.dirty) recheck(v);
        const int s = v.graph.start(), g = v.graph.goal();
        if (s < 0 || g < 0) return false;
        const dep::EdgeKind keep = v.newKind;
        v.newKind = dep::EdgeKind::Needs;
        link(v, g, s);
        v.newKind = keep;
        return true;
    }
    return false;
}

void EditorModule::dependenciesPanel() {
    if (!m_showDependencies) return;
    DepView& v = state();
    if (m_dependenciesPlace) {
        // Big and in the middle: a graph needs room, so it floats over the scene instead of docking in the bottom panel.
        const gui::Viewport* vp = gui::mainViewport();
        gui::setNextWindowPos(glm::vec2(vp->workPos.x + vp->workSize.x * 0.5f, vp->workPos.y + vp->workSize.y * 0.5f), gui::Cond::Always, glm::vec2(0.5f, 0.5f));
        gui::setNextWindowSize(glm::vec2(vp->workSize.x * 0.86f, vp->workSize.y * 0.84f), gui::Cond::Always);
        m_dependenciesPlace = false;
    }
    const std::string title = std::string(ui::utf8(tb::Hierarchy2).s) + "  Dependencies" + (v.source.empty() ? "" : ": " + v.source) +
                              (v.changed ? " *" : "") + editor_windows::kDependencies;
    if (!gui::begin(title.c_str(), &m_showDependencies)) {
        gui::end();
        return;
    }
    knowProject(v, m_app);
    if (v.wantScene && openScene(v, m_app)) v.wantScene = false;
    if (!v.loaded && !v.wantScene) openSample(v, "dungeon-broken.json");
    if (v.dirty) recheck(v);
    // KHY_EDITOR_WIRES_STEP (zones, wire, win) also runs from here, so a picture can make a puzzle with this window open instead of the Wires panel.
    if (!m_showWires && dev::env("KHY_EDITOR_WIRES_STEP"))
        if (auto* scripts = m_app ? m_app->getModule<ScriptModule>() : nullptr) wiresStep(wiresView(), *scripts);
    if (v.fromScene && ++v.sceneWait >= 20) {
        v.sceneWait = 0;
        openScene(v, m_app, true);
    }
    if (v.dirty) recheck(v);
    if (v.fromScene) v.tokens = dep::tokenView(v.graph, v.done);
    const bool bigFont = v.kids;
    if (bigFont) gui::pushFont(nullptr, gui::style().fontSizeBase * 1.3f);
    const float fs = gui::fontSize();

    // ---- game to graph: what has happened in the scene so far, and whether that order was possible
    if (v.fromScene) {
        std::string played;
        for (const std::string& st : v.order.steps) played += (played.empty() ? "" : ", ") + st;
        const std::string verdict = v.order.steps.empty() ? std::string() : dep::replay(v.graph, v.order);
        gui::textDisabled("Played so far: %s%s", played.empty() ? "nothing yet" : played.c_str(),
                          v.order.steps.empty() ? "" : (verdict.empty() ? "  (the level is finished)" : ("  (" + verdict + ")").c_str()));
    }

    // ---- the bar: open, save, undo; the view, lanes, link kind, kids mode
    {
        const std::vector<std::string> samples = sampleFiles();
        gui::setNextItemWidth(fs * 13.0f);
        const bool open = gui::beginCombo("##depOpen", v.source.empty() ? "Open..." : v.source.c_str());
        ui::tip("Open a dependency graph: the samples next to the program (bin/samples: dungeon-good, dungeon-broken) or the file in the path box.");
        if (open) {
            for (const std::string& f : samples)
                if (gui::selectable(fs::path(f).filename().string().c_str(), false)) askFirst(v, [&v, f] { openFile(v, f); });
            gui::endCombo();
        }
        ui::sameLineIfFits(fs * 11.5f);
        if (ui::button(tb::Brackets, "Generated dungeon", "Make a dungeon with the dungeon generator (rule book zelda) and open its rooms, locked doors and keys here."))
            askFirst(v, [&v] { openDungeon(v); });
        ui::sameLineIfFits(fs * 10.0f);
        if (ui::button(tb::ChartBar, "From this scene", "Read the graph out of the open scene: its wires, its zones, its pickups, locks and goals (tags key, lock, goal, needs:name). The check runs on it, and while the game plays the steps colour in: green done, amber can be done now."))
            askFirst(v, [&v, app = m_app] { openScene(v, app); });
        if (v.fromScene) {
            ui::sameLineIfFits(fs * 7.5f);
            if (ui::button(tb::RotateClockwise, "Reset play", "Forget what has happened in the scene so far.")) {
                v.done.clear();
                v.order.steps.clear();
            }
        }
        ui::sameLineIfFits(fs * 4.0f);
        gui::setNextItemWidth(fs * 4.0f);
        gui::inputInt("##depSeed", &v.dungeonSeed, 0);
        ui::tip("The dungeon's seed: the same seed gives the same dungeon.");
        if (!v.kids) {
            ui::sameLineIfFits(fs * 14.0f);
            gui::setNextItemWidth(fs * 14.0f);
            gui::inputText("##depPath", v.path, sizeof v.path);
            ui::tip("The file Save writes (and Open file reads): a path inside the project (dependencies/name.json), or a full path. Save only writes inside the open project; a sample stays as it is.");
            ui::sameLineIfFits(fs * 2.0f);
            // U3 G92: in a fresh project the default path has no file yet; grey Open and say so instead of failing.
            std::error_code there;
            const std::string want = inProject(v, v.path);
            const bool exists = !want.empty() && fs::is_regular_file(want, there);
            // G782: an empty path box read "no file at  yet": say what is missing instead.
            const std::string why = v.path[0] == '\0' ? std::string("Greyed: the path box is empty. Type a path (dependencies/name.json), then Save writes it and Open reads it back.")
                                                     : "Greyed: no file at " + std::string(v.path) + " yet. Save writes it there; then Open reads it back.";
            gui::beginDisabled(!exists);
            if (ui::iconButton(tb::FolderOpen, "##depOpenFile", exists ? "Open the file in the path box." : why.c_str())) askFirst(v, [&v, want] { openFile(v, want); });
            gui::endDisabled();
        }
        ui::sameLineIfFits(fs * 2.0f);
        if (ui::iconButton(tb::DeviceFloppy, "##depSave", "Save the graph as JSON to the path box (khy::dep's format: ./khy dep check reads it).")) depSaveFile(v);
        ui::sameLineIfFits(fs * 2.0f);
        gui::beginDisabled(v.undo.empty());
        if (ui::iconButton(tb::ArrowBackUp, "##depUndo", "Undo the last change (Ctrl+Z).")) restore(v, v.undo, v.redo);
        gui::endDisabled();
        ui::sameLineIfFits(fs * 2.0f);
        gui::beginDisabled(v.redo.empty());
        if (ui::iconButton(tb::Reload, "##depRedo", "Redo (Ctrl+Y).")) restore(v, v.redo, v.undo);
        gui::endDisabled();

        // The views, lanes and kids mode on a second row: on one row the bar was wider than a docked panel and the
        // lanes drop-down was cut off at the right edge (U3 b47), where it could not be clicked.
        if (bool on = v.view == View::Graph; ui::toggle(tb::Hierarchy2, "Graph", &on, "The graph, laid out by itself: layers left to right, crossings swept out, lanes as bands.")) v.view = View::Graph;
        if (!v.kids) {
            ui::sameLineIfFits(fs * 5.5f);
            if (bool on = v.view == View::Matrix; ui::toggle(tb::Table, "Matrix", &on, "The dependency matrix (DSM): who needs whom, in play order.")) v.view = View::Matrix;
            ui::sameLineIfFits(fs * 4.5f);
            if (bool on = v.view == View::Time; ui::toggle(tb::ChartBar, "Time", &on, "The time view: when each step can start at the earliest, and the critical path.")) v.view = View::Time;
            ui::sameLineIfFits(fs * 7.0f);
            gui::setNextItemWidth(fs * 7.0f);
            int lanes = static_cast<int>(v.lanes);
            static const char* laneNames[] = { "No lanes", "Rooms", "Players", "Acts" };
            if (gui::combo("##depLanes", &lanes, laneNames, 4)) {
                v.lanes = static_cast<dep::Lanes>(lanes);
                v.dirty = v.fit = true;
            }
            ui::tip("Swimlanes: a band per room (or area), per player or character, or per act (the choke points cut the game into acts).");
        }
        ui::sameLineIfFits(fs * 4.5f);
        if (ui::toggle(tb::MoodSmile, "Kids", &v.kids, "Kids mode: big nodes, few words, and a need that would make a loop is refused (with the reason).")) v.fit = true;
        ui::sameLineIfFits(fs * 2.0f);
        if (ui::iconButton(tb::Maximize, "##depFit", "Fit the whole graph in the view.")) v.fit = true;
    }

    askNext(v);

    // The bar above can swap the graph (a sample, the dungeon, From this scene): lay the new one out before anything
    // draws it, or the views read the old drawing's nodes and wires in the new graph (the b47 crash).
    if (v.dirty || !dep::fits(v.graph, v.drawing)) recheck(v);
    if (v.fromScene) v.tokens = dep::tokenView(v.graph, v.done);

    // ---- the check: one line, green or red
    {
        const int errors = v.report.errors(), warnings = v.report.warnings();
        const bool ok = v.report.ok;
        const glm::vec2 p = gui::cursorScreenPos();
        const float w = gui::contentRegionAvail().x, h = fs * 1.9f;
        gui::windowDrawList().addRectFilled(p, glm::vec2(p.x + w, p.y + h), ui::colour(ok ? ui::Colour::Good : ui::Colour::Bad, 0.85f), 5.0f);
        char line[256];
        if (v.kids)
            std::snprintf(line, sizeof line, "%s", ok ? "It can be finished!" : "Stuck! Look at the red boxes.");
        else if (ok)
            std::snprintf(line, sizeof line, "Can be finished. %d warning(s). Critical path %d steps%s; %d acts; %d crossings (%d before sweeping)", warnings,
                          v.report.criticalSteps, v.report.criticalMinutes > 0.0f ? (", " + std::to_string(static_cast<int>(std::lround(v.report.criticalMinutes))) + " min").c_str() : "",
                          static_cast<int>(v.report.acts.size()), v.drawing.crossings, v.drawing.crossingsBefore);
        else
            std::snprintf(line, sizeof line, "Can't be finished: %d error(s), %d warning(s). The red nodes are in them; the fixes are on the right.", errors, warnings);
        gui::setCursorScreenPos(glm::vec2(p.x + fs * 0.6f, p.y + (h - fs) * 0.5f));
        ui::icon(ok ? tbf::CircleCheck : tb::CircleX, ui::colour(ui::Colour::Mist));
        gui::sameLine();
        gui::textUnformatted(line);
        gui::setCursorScreenPos(glm::vec2(p.x, p.y + h + fs * 0.3f));
        gui::dummy(glm::vec2(w, 1.0f));
        ui::itemTip("The live check (khy::dep): it runs on every change. Green: some order of play reaches the goal and nothing gets stuck.");
    }

    // ---- the body: the view on the left, the problems and the picked node on the right
    const glm::vec2 avail = gui::contentRegionAvail();
    const float side = std::max(fs * 18.0f, avail.x * (v.kids ? 0.28f : 0.23f));
    const glm::vec2 viewSize(std::max(100.0f, avail.x - side - fs * 0.5f), std::max(100.0f, avail.y - (v.note.empty() ? 0.0f : fs * 1.4f)));
    gui::beginChild("##depView", viewSize, false, gui::WindowFlags::NoScrollbar | gui::WindowFlags::NoScrollWithMouse);
    if (v.view == View::Graph || v.kids) depGraphView(v, gui::contentRegionAvail());
    else if (v.view == View::Matrix) matrixView(v, gui::contentRegionAvail());
    else timeView(v, gui::contentRegionAvail());
    gui::endChild();
    gui::sameLine();
    gui::beginChild("##depSide", glm::vec2(0.0f, viewSize.y), true);
    ui::heading(tb::Bug, v.kids ? "What's wrong" : "Problems");
    problemsList(v);
    gui::spacing();
    ui::heading(tb::Plus, v.kids ? "Make" : "Add and link");
    {
        gui::setNextItemWidth(fs * 8.0f);
        kindCombo("##addKind", v.addKind, "The kind of node Add makes.");
        gui::sameLine();
        if (ui::button(tb::Plus, "Add", "Add a node of this kind; with a node picked, the new one is linked after it with the link kind below.")) addNode(v);
        gui::setNextItemWidth(fs * 8.0f);
        int kind = static_cast<int>(v.newKind);
        const char* words[] = { edgeWord(dep::EdgeKind::Needs, v.kids), edgeWord(dep::EdgeKind::Uses, v.kids), edgeWord(dep::EdgeKind::Unlocks, v.kids),
                                edgeWord(dep::EdgeKind::LeadsTo, v.kids) };
        ui::fieldLabel("New links");
        if (gui::combo("##New links", &kind, words, 4)) v.newKind = static_cast<dep::EdgeKind>(kind);
        ui::tip("What a link drawn from node A to node B means: B needs A, B uses A up, key A unlocks lock B, area A leads to area B.");
    }
    gui::spacing();
    ui::heading(tb::AdjustmentsHorizontal, v.kids ? "This one" : "Picked node");
    pickedNode(v);
    gui::endChild();
    if (!v.note.empty()) gui::textDisabled("%s", v.note.c_str());

    // Keys while the window has focus.
    if (gui::isWindowFocused(gui::FocusedFlags::RootAndChildWindows) && !gui::wantTextInput()) {
        claimEditKeys(EditKeys::All);
        const bool ctrl = gui::keyCtrl();
        if (ctrl && gui::isKeyPressed(khy::Key::Z)) restore(v, v.undo, v.redo);
        if (ctrl && gui::isKeyPressed(khy::Key::Y)) restore(v, v.redo, v.undo);
        if (ctrl && gui::isKeyPressed(khy::Key::S)) depSaveFile(v);
        if (gui::isKeyPressed(khy::Key::Delete) && v.selected >= 0) removeNode(v, v.selected);
    }
    if (bigFont) gui::popFont();
    gui::end();
}

} // namespace khy
