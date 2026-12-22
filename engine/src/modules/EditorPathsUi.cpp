// The editor's Paths panel (G781, docs/PATHS.md): roads, tracks and pavements drawn as curves over the scene. Click the
// ground to add points, drag a point, its curve handles or its width knob, and Bake road: the path becomes a road mesh
// lying on the ground, a scene model with its own exact collider, saved with the scene like anything placed by hand
// (Kees 19 Dec: only terrain comes from scripts; roads are editor scene content). Level the ground under it is a terrain
// edit (one undo step, kept by Save). The paths themselves are kept beside the scene (paths/<scene>.paths.json, khy/Spline.h)
// and scripts read them (spline.path): a car can follow the road that was drawn.
#include "khy/Parse.h"
#include "khy/modules/EditorModule.h"

#include "EditorWindows.h"
#include "khy/Application.h"
#include "khy/DevTools.h"
#include "khy/EditorEdits.h"
#include "khy/EditorIcons.h"
#include "khy/EditorUi.h"
#include "khy/EditorView.h"
#include "khy/Gui.h"
#include "khy/Hlod.h"
#include "khy/Interactions.h"
#include "khy/Isolation.h"
#include "khy/Log.h"
#include "khy/ModelAsset.h"
#include "khy/Picking.h"
#include "khy/ProjectHistory.h"
#include "khy/RigidWorld.h"
#include "khy/ScriptTerrain.h"
#include "khy/Spline.h"
#include "khy/Terrain.h"
#include "khy/modules/ModelModule.h"
#include "khy/modules/RigidBodyModule.h"
#include "khy/modules/ScriptModule.h"

#include <glm/glm.hpp>

#include <algorithm>
#include <sstream>
#include <cctype>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <filesystem>
#include <memory>
#include <string>
#include <system_error>
#include <utility>
#include <vector>

namespace khy {

namespace tb = ui::icons::tb;
using namespace editor_windows;

// What a drag in the scene view holds: a point, one of its handles or its width knob.
enum class PathGrab : uint8_t { None, Point, HandleOut, HandleIn, Width };

struct PathsViewState {
    std::string scene;              // the scene these paths belong to ("" the game's own world)
    bool read = false;              // read for `scene`
    bool unreadable = false;        // the file is there but does not read: kept, and Save refuses to write over it
    std::vector<NamedSpline> paths; // as drawn now
    std::string saved;              // splinesToJson(paths) as last read or saved: unsaved changes differ
    int picked = -1;                // the path
    int point = -1;                 // its point (-1 none)
    bool drawing = false;           // a click on the ground adds a point to the picked path
    std::string note;
    PathGrab grab = PathGrab::None;
    std::string grabBefore;  // the paths as the drag began: the drag is one undo step when it ends
    glm::vec2 grabFrom{ 0.0f }; // where the press was: a click with no move only picks (nothing shifts)
    bool grabMoved = false;
    std::string fieldBefore; // the same for a field dragged in the panel
    std::string waterText;   // the stream paths as the scene's water was last made from them (G781 step 4)
    int waterWait = 0;       // frames until they are compared again
    // KHY_EDITOR_PATHS_STEP (proof runs, docs/PATHS.md): one step every 60 frames.
    std::vector<std::string> steps;
    size_t stepNext = 0;
    int stepWait = 0;
    bool stepsRead = false;
};

PathsViewState& EditorModule::pathsView() const {
    if (!m_pathsView) m_pathsView = std::make_shared<PathsViewState>();
    return *m_pathsView;
}

namespace {

std::string pathsText(const PathsViewState& v) { return splinesToJson(v.paths); }

NamedSpline* pickedPath(PathsViewState& v) { return v.picked >= 0 && v.picked < int(v.paths.size()) ? &v.paths[size_t(v.picked)] : nullptr; }

// A name no other path has: "Path 3".
std::string freshPathName(const PathsViewState& v, const std::string& base) {
    for (int k = 1;; ++k) {
        const std::string name = k == 1 && base != "Path" ? base : base + " " + std::to_string(k);
        if (std::none_of(v.paths.begin(), v.paths.end(), [&](const NamedSpline& p) { return p.name == name; })) return name;
    }
}

// A file name made of a path's name: letters, digits, - and _ (others become _).
std::string pathFileName(const std::string& s) {
    std::string out;
    for (const char c : s) out += std::isalnum(static_cast<unsigned char>(c)) || c == '-' || c == '_' ? c : '_';
    return out.empty() ? std::string("path") : out;
}

const char* const kPathPresets[] = { "road", "street", "path", "pavement", "stream", "wall" };
constexpr int kPathPresetCount = int(sizeof kPathPresets / sizeof kPathPresets[0]);
const char* const kPropSides[] = { "both", "left", "right" };

// A wall is as thick as the path is wide: a road's 4 m becomes a wall's half metre when the kind changes to wall.
void pathWallWidth(Spline& s) {
    for (SplinePoint& pt : s.points)
        if (pt.width > 1.5f) pt.width = 0.5f;
}

int pathPresetIndex(const std::string& name) {
    for (int i = 0; i < kPathPresetCount; ++i)
        if (name == kPathPresets[i]) return i;
    return 0;
}

} // namespace

std::string EditorModule::pathsSceneName() const {
    auto* scripts = m_app ? m_app->getModule<ScriptModule>() : nullptr;
    return scripts ? scripts->placedOverrides().scene : std::string();
}

// The open scene's paths, read when the scene changes (a scene opened, or the first look).
void EditorModule::pathsSync() {
    auto* scripts = m_app ? m_app->getModule<ScriptModule>() : nullptr;
    if (!scripts) return;
    PathsViewState& v = pathsView();
    const std::string scene = pathsSceneName();
    if (v.read && v.scene == scene) return;
    // A fresh start for this scene (a proof run's steps go on where they were).
    v.scene = scene;
    v.read = true;
    v.unreadable = false;
    v.paths.clear();
    v.picked = v.point = -1;
    v.drawing = false;
    v.note.clear();
    v.grab = PathGrab::None;
    const std::filesystem::path file = scenePathsFile(scripts->projectFolder(), scene);
    std::string why;
    if (!loadScenePaths(file, v.paths, &why)) {
        v.unreadable = true;
        v.paths.clear();
        v.note = "The paths file does not read, so it is left as it is (Save will not write over it): " + why;
        khy::log::get(name())->warn("paths: {}", v.note);
    }
    v.saved = pathsText(v);
    if (!v.paths.empty()) v.picked = 0;
}

bool EditorModule::pathsDirty() const { return m_pathsView && m_pathsView->read && pathsText(*m_pathsView) != m_pathsView->saved; }

bool EditorModule::savePaths(std::string* message) {
    auto* scripts = m_app ? m_app->getModule<ScriptModule>() : nullptr;
    PathsViewState& v = pathsView();
    auto say = [&](const std::string& msg, bool ok) {
        v.note = msg;
        if (ok) khy::log::get(name())->info("{}", msg);
        else khy::log::get(name())->warn("{}", msg);
        if (message) *message = msg;
        return ok;
    };
    if (!scripts) return say("Paths not saved: this game runs no scripts.", false);
    if (v.unreadable) return say("Paths not saved: the paths file there does not read, and saving would lose it. Fix or move it first.", false);
    const std::filesystem::path game = scripts->projectFolder(), file = scenePathsFile(game, v.scene);
    std::error_code ec;
    const std::string rel = std::filesystem::relative(file, game, ec).generic_string();
    if (v.paths.empty() && !std::filesystem::exists(file, ec)) { // nothing drawn, nothing written
        v.saved = pathsText(v);
        return say("No paths to save.", true);
    }
    if (std::filesystem::exists(file, ec)) project::snapshots::keep(game, rel, "before save");
    isolation::makeFolders(file.parent_path(), ec);
    {
        isolation::ofstream out(file, std::ios::binary | std::ios::trunc); // the guard keeps the editor writing only into the open game
        out << splinesToJson(v.paths);
        if (!out) return say("Paths not saved: can't write " + file.string(), false);
    }
    project::snapshots::keep(game, rel, "saved");
    v.saved = pathsText(v);
    return say("Saved " + std::to_string(v.paths.size()) + " path(s) to " + rel, true);
}

void EditorModule::pathsSceneSavedAs(const std::string& scene) {
    if (!m_pathsView || !m_pathsView->read) return;
    PathsViewState& v = pathsView();
    v.scene = scene; // the new scene takes the paths along, as it takes the placed things
    v.unreadable = false;
    std::string msg;
    if (!v.paths.empty()) savePaths(&msg);
}

// One undo step for a change to the paths: all of them before (as text) and now.
void EditorModule::pathsStep(const std::string& label, const std::string& before) {
    PathsViewState& v = pathsView();
    const std::string after = pathsText(v), scene = v.scene;
    if (after == before) return;
    auto put = [this, scene](const std::string& text) {
        PathsViewState& now = pathsView();
        if (now.scene != scene) return; // another scene is open now
        std::vector<NamedSpline> paths;
        if (!splinesFromJson(text, paths)) return;
        now.paths = std::move(paths);
        if (now.picked >= int(now.paths.size())) now.picked = int(now.paths.size()) - 1;
        const NamedSpline* p = pickedPath(now);
        if (!p || now.point >= int(p->spline.points.size())) now.point = -1;
        now.grab = PathGrab::None;
    };
    m_undo.push({ label, [put, before] { put(before); }, [put, after] { put(after); } });
}

bool EditorModule::pathPointPicked() const {
    if (!m_showPaths || !m_pathsView) return false;
    const PathsViewState& v = *m_pathsView;
    return v.picked >= 0 && v.picked < int(v.paths.size()) && v.point >= 0 && v.point < int(v.paths[size_t(v.picked)].spline.points.size());
}

bool EditorModule::deletePathPoint() {
    if (!pathPointPicked()) return false;
    PathsViewState& v = pathsView();
    NamedSpline& p = v.paths[size_t(v.picked)];
    const std::string before = pathsText(v);
    p.spline.points.erase(p.spline.points.begin() + v.point);
    if (p.spline.points.size() < 3) p.spline.closed = false;
    const int was = v.point;
    v.point = p.spline.points.empty() ? -1 : std::min(was, int(p.spline.points.size()) - 1);
    pathsStep("Delete point " + std::to_string(was + 1) + " of " + p.name, before);
    m_status = "Deleted point " + std::to_string(was + 1) + " of " + p.name + " (Ctrl+Z brings it back)";
    m_statusUntil = float(gui::time()) + 5.0f;
    return true;
}

void EditorModule::showPaths() {
    openView(Workspace::Scene);
    m_showPaths = true;
    focusWindow(kPaths);
}

void EditorModule::startPathAt(const glm::vec3& at) {
    showPaths();
    pathsSync();
    PathsViewState& v = pathsView();
    const std::string before = pathsText(v);
    NamedSpline p;
    p.name = freshPathName(v, "Path");
    SplinePoint first;
    first.at = at;
    p.spline.points.push_back(first);
    v.paths.push_back(std::move(p));
    v.picked = int(v.paths.size()) - 1;
    v.point = 0;
    v.drawing = true;
    m_hasSelection = false; // the scene's gizmo goes on the path's point
    m_alsoPicked.clear();
    m_inspectGroup.clear();
    pathsStep("Start " + v.paths.back().name, before);
    m_status = "New path: click the ground to add points (Esc stops adding)";
    m_statusUntil = float(gui::time()) + 8.0f;
}

bool EditorModule::pathPointGizmo(GizmoTarget& out) {
    if (!pathPointPicked() || pathsView().scene != pathsSceneName()) return false;
    PathsViewState& v = pathsView();
    const size_t path = size_t(v.picked), point = size_t(v.point);
    const std::string scene = v.scene;
    out.matrix = glm::mat4(1.0f);
    out.matrix[3] = glm::vec4(v.paths[path].spline.points[point].at, 1.0f);
    out.allowed = gui::gizmo::Translate;
    out.fallback = gui::gizmo::Translate;
    out.label = "Move point " + std::to_string(point + 1) + " of " + v.paths[path].name;
    auto pointNow = [this, scene, path, point]() -> SplinePoint* {
        PathsViewState& now = pathsView();
        if (now.scene != scene || path >= now.paths.size() || point >= now.paths[path].spline.points.size()) return nullptr;
        return &now.paths[path].spline.points[point];
    };
    out.set = [pointNow](const glm::mat4& to) {
        if (SplinePoint* p = pointNow()) p->at = glm::vec3(to[3]);
    };
    out.save = [this]() { return pathsText(pathsView()); };
    out.load = [this, scene](const std::string& text) {
        PathsViewState& now = pathsView();
        std::vector<NamedSpline> paths;
        if (now.scene == scene && splinesFromJson(text, paths)) now.paths = std::move(paths);
    };
    return true;
}

// What stands still under (x, z), looked for from just above the curve (the ground, a box road, a floor): the road bake's and
// the props' ground.
GroundHeight EditorModule::pathGround() const {
    auto* rb = m_app ? m_app->getModule<RigidBodyModule>() : nullptr;
    if (!rb) return {};
    const RigidWorld* world = &rb->world();
    return [world](float x, float z, float& y) {
        const RigidWorld::RayHit h = world->raycast(glm::vec3(x, y + 2.5f, z), glm::vec3(0.0f, -1.0f, 0.0f), 8.0f,
                                                    [](RigidWorld::BodyId, RigidWorld::Motion m) { return m == RigidWorld::Motion::Static; });
        if (!h.hit) return false;
        y = h.point.y;
        return true;
    };
}

bool EditorModule::bakePathRoad(size_t index, std::string* message) { return bakePathRoads({ index }, message); }

bool EditorModule::bakePathRoads(const std::vector<size_t>& which, std::string* message) {
    PathsViewState& v = pathsView();
    auto* scripts = m_app ? m_app->getModule<ScriptModule>() : nullptr;
    auto* models = m_app ? m_app->getModule<ModelModule>() : nullptr;
    auto say = [&](const std::string& msg, bool ok) {
        v.note = msg;
        m_status = msg;
        m_statusUntil = float(gui::time()) + 8.0f;
        if (ok) khy::log::get(name())->info("{}", msg);
        else khy::log::get(name())->warn("{}", msg);
        if (message) *message = msg;
        return ok;
    };
    if (!scripts || !models) return say("Not baked: this game has no scripts or models module to keep the road.", false);
    std::vector<size_t> todo;
    for (const size_t i : which) // a stream is water, not a mesh: it follows its path by itself (pathsTick)
        if (i < v.paths.size() && v.paths[i].spline.segments() > 0 && !v.paths[i].spline.isStream()) todo.push_back(i);
    if (todo.empty()) {
        if (which.size() == 1 && which[0] < v.paths.size() && v.paths[which[0]].spline.isStream())
            return say(v.paths[which[0]].name + " is a stream: its water follows the path by itself (nothing to bake). Dig the bed to sink it in.", false);
        return say(which.size() == 1 && which[0] < v.paths.size() ? "Not baked: " + v.paths[which[0]].name + " needs two points or more."
                                                                  : std::string("Not baked: no path with two points or more."),
                   false);
    }
    const std::string before = pathsText(v);
    const std::filesystem::path game = scripts->projectFolder();
    // One road each: what it was (its earlier copy) and what it becomes.
    struct Road {
        size_t path = 0;
        std::string key, asset, label, oldAsset;
        bool hadCopy = false, solid = false;
        interact::Entry entryBefore, entryAfter;
        ModelData model;
    };
    std::vector<Road> roads;
    // Every earlier copy goes first: a new road lies on the ground, not on the old roads it is baked with.
    for (const size_t i : todo) {
        Road r;
        r.path = i;
        r.asset = "paths/" + pathFileName(v.scene.empty() ? std::string("_world") : v.scene) + "_" + pathFileName(v.paths[i].name) + ".obj";
        r.label = (v.paths[i].spline.isWall() ? "Wall " : "Road ") + v.paths[i].name;
        const std::string oldKey = v.paths[i].spline.baked;
        const auto placed = scripts->placedOverrides().added.find(oldKey);
        r.hadCopy = !oldKey.empty() && placed != scripts->placedOverrides().added.end();
        if (r.hadCopy) {
            r.oldAsset = placed->second;
            scripts->removeEditorModel(oldKey);
        }
        r.key = r.hadCopy ? oldKey : std::string();
        roads.push_back(std::move(r));
    }
    const GroundHeight ground = pathGround();
    for (Road& r : roads) {
        // The roads it meets: the narrower one gives way, of two as wide the later in the list.
        const float mine = v.paths[r.path].spline.widest();
        std::vector<SplineCrossing> crossings;
        for (size_t j = 0; j < v.paths.size(); ++j) { // walls and streams are not roads to give way to
            if (j == r.path || v.paths[j].spline.segments() == 0 || v.paths[j].spline.isStream() || v.paths[j].spline.isWall()) continue;
            const float theirs = v.paths[j].spline.widest();
            crossings.push_back({ &v.paths[j].spline, theirs > mine || (theirs == mine && j < r.path) });
        }
        Spline spline = v.paths[r.path].spline;
        if (!spline.look.texture.empty() && std::filesystem::path(spline.look.texture).is_relative())
            spline.look.texture = (game / spline.look.texture).string(); // the writer copies it beside the mesh
        r.model = spline.isWall() ? splineWallMesh(spline, ground) : splineRoadMesh(spline, ground, crossings);
    }
    std::string why;
    std::error_code ec;
    size_t made = 0, triangles = 0;
    for (Road& r : roads) {
        isolation::makeFolders((game / r.asset).parent_path(), ec);
        if (r.model.meshes.empty() || !hlodWriteObj(r.model, game / r.asset, &why)) {
            if (r.hadCopy) { // this one stays as it was
                scripts->setPlacedName(r.key, r.label);
                scripts->addEditorModel(r.key, r.oldAsset, PlacedOverride());
            }
            r.key.clear();
            say("Road not written for " + v.paths[r.path].name + ": " + (why.empty() ? std::string("no mesh") : why), false);
            continue;
        }
        // The old mesh let go, so the new file is read (one still drawn elsewhere shows the new one after a reopen).
        for (const std::string& k : models->modelKeys())
            if (k.size() >= r.asset.size() && k.compare(k.size() - r.asset.size(), r.asset.size(), r.asset) == 0)
                if (const ModelModule::ModelId old = models->find(k); old) (void)models->unload(old);
        // Solid with its own triangles (walk and drive on it), unless it has a body already.
        const interact::Entry* had = scripts->interactions().get(r.asset);
        r.entryBefore = had ? *had : interact::Entry();
        r.entryAfter = r.entryBefore;
        r.solid = std::any_of(r.entryAfter.shapes.begin(), r.entryAfter.shapes.end(), [](const interact::Shape& sh) { return sh.kind == interact::ShapeKind::Body; });
        if (!r.solid) {
            interact::Shape body;
            body.kind = interact::ShapeKind::Body;
            body.name = r.entryAfter.uniqueName(interact::defaultName(body.kind));
            interact::placeDefault(body, r.model.boundsMin, r.model.boundsMax, false);
            body.halfSize = glm::max((r.model.boundsMax - r.model.boundsMin) * 0.5f, glm::vec3(0.01f));
            body.bodyForm = interact::BodyForm::Exact;
            r.entryAfter.shapes.push_back(body);
            scripts->interactions().put(r.asset, r.entryAfter);
            m_interactDirty = true;
        }
        if (r.key.empty()) r.key = scripts->newEditorKey();
        scripts->setPlacedName(r.key, r.label);
        if (!scripts->addEditorModel(r.key, r.asset, PlacedOverride(), &why)) { // its points are where they are in the world
            say(r.label + " written to " + r.asset + ", but not put in the scene: " + (why.empty() ? std::string("the model did not load") : why), false);
            r.key.clear();
            continue;
        }
        v.paths[r.path].spline.baked = r.key;
        triangles += r.model.triangleCount();
        ++made;
    }
    roads.erase(std::remove_if(roads.begin(), roads.end(), [](const Road& r) { return r.key.empty(); }), roads.end());
    for (Road& r : roads) r.model = ModelData{}; // the undo step keeps only what it puts back
    if (roads.empty()) return false;
    const std::string after = pathsText(v), scene = v.scene;
    auto putPaths = [this, scene](const std::string& text) {
        PathsViewState& now = pathsView();
        std::vector<NamedSpline> paths;
        if (now.scene == scene && splinesFromJson(text, paths)) now.paths = std::move(paths);
    };
    const std::string stepLabel = roads.size() == 1 ? "Bake " + roads.front().label : "Bake " + std::to_string(roads.size()) + " roads";
    m_undo.push({ stepLabel,
                  [this, roads, putPaths, before] {
                      auto* s = m_app->getModule<ScriptModule>();
                      if (!s) return;
                      for (const Road& r : roads) {
                          s->removeEditorModel(r.key);
                          if (!r.solid) {
                              s->interactions().put(r.asset, r.entryBefore);
                              m_interactDirty = true;
                          }
                          if (r.hadCopy) { // the earlier road back (its mesh file is the new one now: baked over)
                              s->setPlacedName(r.key, r.label);
                              s->addEditorModel(r.key, r.oldAsset, PlacedOverride());
                          }
                      }
                      putPaths(before);
                  },
                  [this, roads, putPaths, after] {
                      auto* s = m_app->getModule<ScriptModule>();
                      if (!s) return;
                      for (const Road& r : roads) {
                          s->removeEditorModel(r.key);
                          if (!r.solid) {
                              s->interactions().put(r.asset, r.entryAfter);
                              m_interactDirty = true;
                          }
                          s->setPlacedName(r.key, r.label);
                          s->addEditorModel(r.key, r.asset, PlacedOverride());
                      }
                      putPaths(after);
                  } });
    char size[96];
    std::snprintf(size, sizeof size, "%zu triangles", triangles);
    const bool again = std::any_of(roads.begin(), roads.end(), [](const Road& r) { return r.hadCopy; });
    const std::string what = roads.size() == 1 ? roads.front().label + " (" + roads.front().asset : std::to_string(made) + " roads (in paths/";
    return say(std::string(again ? "Baked again, the scene's roads swapped: " : "Baked into the scene: ") + what + ", " + size +
                   ", solid with their exact shape; where roads meet, the narrower gives way). Save (Ctrl+S) keeps it.",
               made == todo.size());
}

bool EditorModule::placePathProps(size_t path, size_t row, bool remove, std::string* message) {
    PathsViewState& v = pathsView();
    auto* scripts = m_app ? m_app->getModule<ScriptModule>() : nullptr;
    auto say = [&](const std::string& msg, bool ok) {
        v.note = msg;
        m_status = msg;
        m_statusUntil = float(gui::time()) + 8.0f;
        if (message) *message = msg;
        return ok;
    };
    if (!scripts) return say("Nothing placed: this game has no scripts module to keep scene models.", false);
    auto* models = m_app->getModule<ModelModule>();
    if (path >= v.paths.size() || row >= v.paths[path].spline.props.size()) return say("Pick a path and a row of props first.", false);
    NamedSpline& p = v.paths[path];
    SplineProps& r = p.spline.props[row];
    if (!remove && r.asset.empty()) return say("Pick a model in Assets first, then Use the picked asset.", false);
    if (!remove && p.spline.segments() == 0) return say(p.name + " needs two points or more.", false);
    const std::string before = pathsText(v);
    // A copy as the scene keeps it: put back by undo, or by redo.
    struct Copy {
        std::string key, asset, name;
        PlacedOverride at;
    };
    const EditorOverrides& o = scripts->placedOverrides();
    std::vector<Copy> gone;
    for (const std::string& key : r.placed) { // the row's earlier copies still in the scene (one deleted by hand stays gone)
        const auto a = o.added.find(key);
        if (a == o.added.end()) continue;
        Copy c;
        c.key = key;
        c.asset = a->second;
        if (const auto m = o.models.find(key); m != o.models.end()) c.at = m->second;
        if (const auto nm = o.names.find(key); nm != o.names.end()) c.name = nm->second;
        gone.push_back(std::move(c));
    }
    for (const Copy& c : gone) scripts->removeEditorModel(c.key);
    std::vector<Copy> made;
    std::string why;
    if (!remove) {
        const std::string stem = std::filesystem::path(r.asset).stem().string();
        for (const SplinePlace& at : splinePropPlaces(p.spline, r, pathGround())) {
            Copy c;
            c.key = scripts->newEditorKey();
            c.asset = r.asset;
            c.name = stem + " " + std::to_string(made.size() + 1) + " (" + p.name + ")";
            c.at.position = at.at;
            c.at.yawDegrees = at.yawDegrees;
            scripts->setPlacedName(c.key, c.name);
            const uint32_t inst = scripts->addEditorModel(c.key, c.asset, c.at, &why);
            if (!inst) {
                for (const Copy& m : made) scripts->removeEditorModel(m.key);
                for (const Copy& g : gone) {
                    if (!g.name.empty()) scripts->setPlacedName(g.key, g.name);
                    scripts->addEditorModel(g.key, g.asset, g.at);
                }
                return say("Could not place " + r.asset + ": " + (why.empty() ? std::string("it could not be loaded") : why), false);
            }
            // Its bottom on the ground, not its origin (as Place does: a lamp's origin may be its middle).
            if (glm::vec3 lo, hi; models && models->instanceBounds(inst, lo, hi)) {
                c.at.position.y += at.at.y - lo.y;
                applyPlacement(c.key, c.at);
            }
            made.push_back(std::move(c));
        }
    }
    r.placed.clear();
    for (const Copy& c : made) r.placed.push_back(c.key);
    const std::string after = pathsText(v), scene = v.scene;
    auto putPaths = [this, scene](const std::string& text) {
        PathsViewState& now = pathsView();
        std::vector<NamedSpline> paths;
        if (now.scene == scene && splinesFromJson(text, paths)) now.paths = std::move(paths);
    };
    auto swap = [this](const std::vector<Copy>& out, const std::vector<Copy>& in) {
        auto* s = m_app->getModule<ScriptModule>();
        if (!s) return;
        for (const Copy& c : out) s->removeEditorModel(c.key);
        for (const Copy& c : in) {
            if (!c.name.empty()) s->setPlacedName(c.key, c.name);
            s->addEditorModel(c.key, c.asset, c.at);
        }
    };
    const std::string label = (remove ? "Remove " : "Place ") + std::to_string(remove ? gone.size() : made.size()) + " props along " + p.name;
    m_undo.push({ label, [swap, putPaths, gone, made, before] { swap(made, gone); putPaths(before); },
                  [swap, putPaths, gone, made, after] { swap(gone, made); putPaths(after); } });
    return say(remove ? "Removed " + std::to_string(gone.size()) + " props from along " + p.name + "."
                      : "Placed " + std::to_string(made.size()) + " copies of " + r.asset + " along " + p.name +
                            " (each an ordinary scene model: pick, move or delete any one). Placing again swaps them; Save keeps them.",
               true);
}

bool EditorModule::levelGroundUnderPath(size_t index, std::string* message) {
    PathsViewState& v = pathsView();
    auto say = [&](const std::string& msg, bool ok) {
        v.note = msg;
        m_status = msg;
        m_statusUntil = float(gui::time()) + 8.0f;
        if (message) *message = msg;
        return ok;
    };
    ScriptTerrain* st = scriptTerrain();
    if (!st) return say("No terrain here to level (this level's ground is not terrain.create land).", false);
    if (index >= v.paths.size() || v.paths[index].spline.segments() == 0) return say("Pick a path with two points or more first.", false);
    const NamedSpline& p = v.paths[index];
    terrainBegin(*st, 0.0f);
    Terrain& t = *st->terrain();
    const bool stream = p.spline.isStream();
    for (const SplineSample& s : p.spline.sample(1.0f)) {
        // Flat out to half the width and half a metre more (the brush is flat to 60% of its reach), then easing off. A
        // stream's bed: dug its depth under the points, only as wide as the water, so the banks rise round it.
        const float reach = stream ? s.width * 0.5f / 0.6f : (s.width * 0.5f + 0.5f) / 0.6f;
        const Terrain::Rect r = t.flatten(s.at, reach, s.at.y - (stream ? p.spline.look.depth : 0.0f), 1.0f);
        if (r.empty()) continue;
        m_terrainRect.add(r);
        st->edited(r);
    }
    const bool any = !m_terrainRect.empty();
    terrainEnd(*st, (stream ? "Dig the bed of " : "Level the ground under ") + p.name);
    if (!any) return say(p.name + " is not over the terrain: nothing " + (stream ? "dug." : "levelled."), false);
    return stream ? say("Dug the bed of " + p.name + " under its points (one undo step; Save keeps the terrain): the water lies in it.", true)
                  : say("Levelled the ground under " + p.name + " to its points' heights (one undo step; Save keeps the terrain). Bake road again to lie on it.", true);
}

// KHY_EDITOR_PATHS_STEP=show,new,add:<x> <y> <z>,width:<m>,loop,bake,level,save,pick:<n>: one every 60 frames once the game's scripts
// are up (proof runs; docs/PATHS.md). add puts the point on the ground under x z when there is some.
void EditorModule::pathsStepRun(PathsViewState& v) {
    if (!v.stepsRead) {
        v.stepsRead = true;
        if (const char* e = dev::env("KHY_EDITOR_PATHS_STEP")) {
            const std::string all = e;
            for (size_t a = 0, b; a < all.size(); a = b + 1) {
                b = all.find(',', a);
                if (b == std::string::npos) b = all.size();
                if (b > a) v.steps.push_back(all.substr(a, b - a));
            }
        }
    }
    if (v.stepNext >= v.steps.size() || m_openFrames < 3 || ++v.stepWait < 60) return;
    v.stepWait = 0;
    const std::string s = v.steps[v.stepNext++];
    std::string msg;
    NamedSpline* p = pickedPath(v);
    if (s == "show") {
        showPaths();
    } else if (s == "new") {
        const std::string before = pathsText(v);
        NamedSpline n;
        n.name = freshPathName(v, "Path");
        v.paths.push_back(std::move(n));
        v.picked = int(v.paths.size()) - 1;
        v.point = -1;
        v.drawing = true;
        pathsStep("New path", before);
    } else if (s.rfind("add:", 0) == 0 && p) {
        glm::vec3 at(0.0f);
        if (readNumbers(std::string_view(s).substr(4), ' ', at.x, at.y, at.z) == 3) {
            if (auto* rb = m_app->getModule<RigidBodyModule>())
                if (const RigidWorld::RayHit h = rb->world().raycast(at + glm::vec3(0.0f, 50.0f, 0.0f), glm::vec3(0.0f, -1.0f, 0.0f), 200.0f); h.hit) at = h.point;
            const std::string before = pathsText(v);
            SplinePoint pt;
            pt.at = at;
            if (!p->spline.points.empty()) pt.width = p->spline.points.back().width;
            p->spline.points.push_back(pt);
            v.point = int(p->spline.points.size()) - 1;
            pathsStep("Add a point to " + p->name, before);
        }
    } else if (s.rfind("width:", 0) == 0 && p) {
        const std::string before = pathsText(v);
        const float w = std::clamp(khy::toFloat(s.c_str() + 6), 0.2f, 200.0f);
        for (SplinePoint& pt : p->spline.points) pt.width = w;
        pathsStep("Width of " + p->name, before);
    } else if (s == "loop" && p) {
        const std::string before = pathsText(v);
        p->spline.closed = p->spline.points.size() >= 3;
        pathsStep("Loop " + p->name, before);
    } else if (s.rfind("pick:", 0) == 0) {
        const int n = khy::toInt(s.c_str() + 5) - 1;
        if (n >= 0 && n < int(v.paths.size())) v.picked = n;
    } else if (s == "bake" && v.picked >= 0) {
        bakePathRoad(size_t(v.picked), &msg);
    } else if (s == "bakeall") {
        std::vector<size_t> all(v.paths.size());
        for (size_t i = 0; i < all.size(); ++i) all[i] = i;
        bakePathRoads(all, &msg);
    } else if (s.rfind("look:", 0) == 0 && p) { // a preset by name: road, street, path, pavement, stream, wall
        const std::string before = pathsText(v);
        p->spline.look = splineLookPreset(s.substr(5));
        if (p->spline.isWall()) pathWallWidth(p->spline);
        pathsStep("Kind of " + p->name, before);
    } else if (s.rfind("tags:", 0) == 0 && p) { // tags:ai_road patrol
        const std::string before = pathsText(v);
        p->spline.tags = splineTagsFromText(s.substr(5));
        pathsStep("Tags of " + p->name, before);
    } else if (s.rfind("props:", 0) == 0 && p) { // props:<asset>[ <spacing>[ <side>]]: a row placed along the picked path
        std::istringstream words(s.substr(6));
        std::string asset, side = "both";
        float spacing = 12.0f;
        if (words >> asset) {
            if (float metres = 0.0f; words >> metres) {
                spacing = metres;
                if (std::string way; words >> way) side = way;
            }
            const std::string before = pathsText(v);
            SplineProps row;
            row.asset = asset;
            row.spacing = std::max(spacing, 0.5f);
            row.side = side;
            p->spline.props.push_back(row);
            pathsStep("Props along " + p->name, before);
            placePathProps(size_t(v.picked), p->spline.props.size() - 1, false, &msg);
        }
    } else if (s == "level" && v.picked >= 0) {
        levelGroundUnderPath(size_t(v.picked), &msg);
    } else if (s == "save") {
        save(&msg); // as Ctrl+S: the scene, the road and the paths
    }
    khy::log::get(name())->info("paths step {}: {}", s, msg.empty() ? std::string("done") : msg);
}

void EditorModule::pathsTick() {
    pathsSync();
    PathsViewState& v = pathsView();
    pathsStepRun(v);
    // The streams' water follows their paths (drawn, undone, read with another scene), a few times a second and not
    // while a point is being dragged.
    if (v.unreadable || v.grab != PathGrab::None || ++v.waterWait < 15) return;
    v.waterWait = 0;
    std::vector<NamedSpline> streams;
    for (const NamedSpline& p : v.paths)
        if (p.spline.isStream()) streams.push_back(p);
    const std::string text = splinesToJson(streams);
    if (text == v.waterText) return;
    v.waterText = text;
    if (auto* scripts = m_app ? m_app->getModule<ScriptModule>() : nullptr) scripts->setPathWater(streams);
}

void EditorModule::pathsPanel() {
    if (!m_showPaths) return;
    pathsSync();
    PathsViewState& v = pathsView();
    const std::string title = std::string(ui::utf8(tb::Route).s) + "  Paths" + kPaths;
    if (!gui::begin(title.c_str(), &m_showPaths)) {
        gui::end();
        return;
    }
    auto* scripts = m_app ? m_app->getModule<ScriptModule>() : nullptr;
    if (!scripts) {
        gui::textWrapped("Open a game first (File > Open Project): paths are drawn in its scenes.");
        gui::end();
        return;
    }
    const float fs = gui::fontSize();
    const bool dirty = pathsDirty();
    gui::textDisabled("%s, %zu path(s)%s", v.scene.empty() ? "The game's own world" : ("Scene " + v.scene).c_str(), v.paths.size(), dirty ? ", not saved" : "");
    if (ui::iconButton(tb::Plus, "pathnew", "New path", "A new path: then click the ground in the scene view, point by point (Esc stops adding). "
                                                        "Right-click the ground > Start a path here does the same.")) {
        const std::string before = pathsText(v);
        NamedSpline p;
        p.name = freshPathName(v, "Path");
        v.paths.push_back(std::move(p));
        v.picked = int(v.paths.size()) - 1;
        v.point = -1;
        v.drawing = true;
        m_hasSelection = false;
        pathsStep("New path", before);
        v.note = "Click the ground in the scene view to add points.";
    }
    gui::sameLine();
    gui::beginDisabled(!dirty);
    if (ui::iconButton(tb::DeviceFloppy, "pathsave", "Save paths", "Writes the paths beside the scene (paths/<scene>.paths.json). Save (Ctrl+S) does "
                                                                   "it too, with the scene and its roads."))
        savePaths();
    gui::endDisabled();
    if (!v.note.empty()) gui::textWrapped("%s", v.note.c_str());
    if (gui::beginChild("##pathlist", gui::Vec2(0.0f, fs * 6.5f), gui::ChildFlags::Borders)) {
        for (size_t i = 0; i < v.paths.size(); ++i) {
            const NamedSpline& p = v.paths[i];
            char row[200];
            std::snprintf(row, sizeof row, "%s  %zu points  %.0f m%s%s##path%zu", p.name.c_str(), p.spline.points.size(), double(p.spline.length()),
                          p.spline.closed ? "  loop" : "", p.spline.baked.empty() ? "" : "  baked", i);
            if (gui::selectable(row, v.picked == int(i))) {
                v.picked = int(i);
                v.point = -1;
                m_hasSelection = false; // the scene's gizmo goes on the path's points
                m_alsoPicked.clear();
                m_inspectGroup.clear();
            }
        }
        if (v.paths.empty()) gui::textDisabled("No paths yet: + New path, then click the ground.");
    }
    gui::endChild();
    NamedSpline* p = pickedPath(v);
    if (!p) {
        gui::end();
        return;
    }
    Spline& s = p->spline;
    const std::string before = pathsText(v);
    bool changed = false; // at once: one undo step now
    // The path
    const std::string drawLabel = std::string(v.drawing ? "Stop adding points" : "Add points") + "###pathdraw";
    if (ui::button(v.drawing ? tb::PlayerStop : tb::Pencil, drawLabel.c_str(),
                   "On: a click on the ground in the scene view adds a point (near the curve: in between, else at the end). Esc stops."))
        v.drawing = !v.drawing;
    gui::sameLine();
    if (ui::iconButton(tb::Trash, "pathdelete", "Delete path", "Takes the path away (its baked road stays in the scene: delete that as any model)."))
    {
        v.paths.erase(v.paths.begin() + v.picked);
        v.picked = -1;
        v.point = -1;
        v.drawing = false;
        pathsStep("Delete a path", before);
        gui::end();
        return;
    }
    std::string nameNow = p->name;
    ui::fieldLabel("Name");
    ui::fillNext();
    if (gui::inputText("##pathname", nameNow, gui::InputTextFlags::EnterReturnsTrue) && !nameNow.empty() && nameNow != p->name) {
        p->name = freshPathName(v, nameNow);
        changed = true;
    }
    bool loop = s.closed;
    gui::beginDisabled(s.points.size() < 3);
    if (gui::checkbox("Loop##pathloop", &loop)) {
        s.closed = loop;
        changed = true;
    }
    ui::tip("Closes the path back to its first point (three points or more): a ring road, a race track.");
    gui::endDisabled();
    float allWidth = s.points.empty() ? 4.0f : s.points.front().width;
    ui::fieldLabel("Width (every point)");
    gui::setNextItemWidth(fs * 8.0f);
    if (gui::dragFloat("##pathallwidth", &allWidth, 0.05f, 0.2f, 200.0f, "%.2f m")) {
        for (SplinePoint& pt : s.points) pt.width = allWidth;
    }
    if (gui::isItemActivated()) v.fieldBefore = before;
    if (gui::isItemDeactivatedAfterEdit()) pathsStep("Width of " + p->name, v.fieldBefore);
    gui::textDisabled("%zu points, %.1f m long", s.points.size(), double(s.length()));
    // The picked point
    if (v.point >= 0 && v.point < int(s.points.size())) {
        SplinePoint& pt = s.points[size_t(v.point)];
        if (ui::section(tb::Point, "Point", true, "The point picked in the scene view: drag it there, or its handles (the curve) and its width knob.")) {
            gui::text("Point %d of %zu", v.point + 1, s.points.size());
            float at[3] = { pt.at.x, pt.at.y, pt.at.z };
            ui::fieldLabel("Place");
            ui::fillNext();
            if (gui::dragFloat3("##pathpointat", at, 0.05f, 0.0f, 0.0f, "%.2f")) {
                pt.at = glm::vec3(at[0], at[1], at[2]);
            }
            if (gui::isItemActivated()) v.fieldBefore = before;
            if (gui::isItemDeactivatedAfterEdit()) pathsStep("Move point " + std::to_string(v.point + 1), v.fieldBefore);
            ui::fieldLabel("Width");
            gui::setNextItemWidth(fs * 8.0f);
            gui::dragFloat("##pathpointwidth", &pt.width, 0.05f, 0.2f, 200.0f, "%.2f m"); // its step when the drag lets go (below)
            if (gui::isItemActivated()) v.fieldBefore = before;
            if (gui::isItemDeactivatedAfterEdit()) pathsStep("Width at point " + std::to_string(v.point + 1), v.fieldBefore);
            bool smooth = pt.smooth;
            if (gui::checkbox("Smooth##pathsmooth", &smooth)) {
                if (!smooth) pt.handle = s.handleOut(size_t(v.point)); // its handles stay as they were, now its own
                pt.smooth = smooth;
                changed = true;
            }
            ui::tip("On: the curve runs smoothly through the point by itself. Dragging a handle turns it off; on again puts the handles back.");
            gui::sameLine();
            const bool gone = ui::iconButton(tb::Trash, "pathpointdelete", "Delete point", "Takes the picked point out of the path (Del in the scene view).", "Del");
            ui::endSection();
            if (gone) {
                deletePathPoint();
                gui::end();
                return;
            }
        }
    } else {
        gui::textDisabled("Click a point in the scene view to move it or change its width.");
    }
    // Tags for scripts: spline.paths("ai_road") lists the paths tagged so.
    std::string tagsText = splineTagsText(s.tags);
    ui::fieldLabel("Tags");
    ui::fillNext();
    if (gui::inputTextWithHint("##pathtags", "words for scripts: ai_road, patrol", tagsText, gui::InputTextFlags::EnterReturnsTrue)) {
        s.tags = splineTagsFromText(tagsText);
        changed = true;
    }
    ui::tip("Words scripts look paths up by (comma between them): spline.paths(\"ai_road\") gives the roads cars may drive, "
            "spline.path(name).tags a path's own. Enter keeps them.");
    // What it bakes into: a road, a wall, or a stream's water
    const bool stream = s.isStream(), wall = s.isWall();
    const char* sectionTitle = stream ? "Stream###pathlook" : wall ? "Wall###pathlook" : "Road###pathlook";
    if (ui::section(stream ? tb::Ripple : wall ? tb::Wall : tb::Road, sectionTitle, true,
                    "What the path makes: a road mesh lying on the ground, a retaining wall, or a stream's flowing water.")) {
        int preset = pathPresetIndex(s.look.preset);
        ui::fieldLabel("Kind");
        gui::setNextItemWidth(fs * 8.0f);
        if (gui::combo("##pathpreset", &preset, kPathPresets, kPathPresetCount)) {
            const std::string texture = s.look.texture;
            s.look = splineLookPreset(kPathPresets[preset]);
            s.look.texture = texture;
            if (s.isWall()) pathWallWidth(s);
            changed = true;
        }
        ui::tip("road: dark asphalt. street: the road with a pavement and kerb each side. path: a narrow dirt track. pavement: light slabs a "
                "kerb's height up. stream: flowing water along the path (Dig the bed sinks it in). wall: a stone retaining wall, as thick "
                "as the path is wide.");
        auto metres = [&](const char* label, const char* id, float* value, float speed, float lo, float hi, const char* format, const char* step,
                          const char* tip) {
            ui::fieldLabel(label);
            gui::setNextItemWidth(fs * 8.0f);
            gui::dragFloat(id, value, speed, lo, hi, format); // its step when the drag lets go (below)
            if (gui::isItemActivated()) v.fieldBefore = before;
            if (gui::isItemDeactivatedAfterEdit()) pathsStep(std::string(step) + " of " + p->name, v.fieldBefore);
            ui::tip(tip);
        };
        if (stream) {
            metres("Water below the points", "##pathwater", &s.look.lift, 0.01f, -5.0f, 2.0f, "%.2f m", "Water level",
                   "The water's surface against the points' heights (negative: lower). Its width is the path's width.");
            metres("Bed depth", "##pathdepth", &s.look.depth, 0.01f, 0.0f, 20.0f, "%.2f m", "Bed",
                   "How deep Dig the bed digs the land under the points.");
            gui::textDisabled("The water follows the path as you draw; Save keeps it with the scene.");
            gui::beginDisabled(!scriptTerrain());
            if (ui::button(tb::Shovel, "Dig the bed##pathdig", "A terrain edit: the land under the stream dug its bed depth below the points, "
                                                              "as wide as the water, so banks rise round it (one undo step; Save keeps the terrain)."))
                levelGroundUnderPath(size_t(v.picked));
            gui::endDisabled();
        } else {
            float colour[3] = { s.look.colour.x, s.look.colour.y, s.look.colour.z };
            ui::fieldLabel("Colour");
            if (gui::colorEdit3("##pathcolour", colour)) s.look.colour = glm::vec3(colour[0], colour[1], colour[2]);
            if (gui::isItemActivated()) v.fieldBefore = before;
            if (gui::isItemDeactivatedAfterEdit()) pathsStep("Colour of " + p->name, v.fieldBefore);
            std::string texture = s.look.texture;
            ui::fieldLabel("Picture");
            ui::fillNext();
            if (gui::inputTextWithHint("##pathtexture", "none: the colour (a .png in the game's folder)", texture, gui::InputTextFlags::EnterReturnsTrue)) {
                s.look.texture = texture;
                changed = true;
            }
            ui::tip("A picture laid along it (repeating along it), relative to the game's folder: textures/road.png.");
            metres("Repeat every", "##pathuv", &s.look.uvMetres, 0.05f, 0.05f, 1000.0f, "%.2f m", "Picture", "The picture repeats every this many metres.");
            if (wall) {
                metres("Height", "##pathheight", &s.look.height, 0.02f, 0.05f, 100.0f, "%.2f m", "Height",
                       "How far the wall's top stands above the curve (above the ground with Lie on the ground). Its thickness is the path's width.");
                metres("Footing", "##paththick", &s.look.thickness, 0.01f, 0.0f, 10.0f, "%.2f m", "Footing",
                       "How far the wall reaches under the ground, so it meets sloping land with no gap.");
            } else {
                metres("Above the ground", "##pathlift", &s.look.lift, 0.005f, -1.0f, 5.0f, "%.3f m", "Lift", "No flicker with the ground under it.");
                metres("Edge depth", "##paththick", &s.look.thickness, 0.01f, 0.0f, 10.0f, "%.2f m", "Edges",
                       "Its sides reach down this far, so it meets sloping ground with no gap.");
                // The pavement each side (street): its width, the kerb's height and its own colour.
                metres("Pavement each side", "##pathpavement", &s.look.pavement, 0.05f, 0.0f, 20.0f, s.look.pavement > 0.0f ? "%.2f m" : "none",
                       "Pavement", "A raised pavement along both sides of the road, this wide (0: none). Where another road joins, its pavement opens for it.");
                if (s.look.pavement > 0.0f) {
                    metres("Kerb height", "##pathkerb", &s.look.kerb, 0.005f, 0.0f, 1.0f, "%.3f m", "Kerb", "The pavement's top above the road.");
                    float pave[3] = { s.look.pavementColour.x, s.look.pavementColour.y, s.look.pavementColour.z };
                    ui::fieldLabel("Pavement colour");
                    if (gui::colorEdit3("##pathpavecolour", pave)) s.look.pavementColour = glm::vec3(pave[0], pave[1], pave[2]);
                    if (gui::isItemActivated()) v.fieldBefore = before;
                    if (gui::isItemDeactivatedAfterEdit()) pathsStep("Pavement colour of " + p->name, v.fieldBefore);
                }
            }
            bool follow = s.look.followGround;
            if (gui::checkbox("Lie on the ground##pathfollow", &follow)) {
                s.look.followGround = follow;
                changed = true;
            }
            ui::tip(wall ? "On: the wall's top follows the ground under it. Off: the top follows the curve between the points (a level wall)."
                         : "On: every bit of the road lies on what stands still under it (the land, a floor). Off: on the straight curve between the points.");
            if (ui::button(wall ? tb::Wall : tb::Road, wall ? "Bake wall###pathbake" : "Bake road###pathbake",
                           "Makes it: a mesh in paths/ with an exact collider, placed in the scene (baking again swaps it). Save (Ctrl+S) keeps it."))
                bakePathRoad(size_t(v.picked));
            ui::sameLineIfFits(fs * 11.0f);
            gui::beginDisabled(v.paths.size() < 2);
            if (ui::button(tb::Road, "Bake all roads##pathbakeall", "Every path's road and wall at once. Where two roads meet or cross, the narrower "
                                                                    "one gives way: it stops at the wider road's edge and lies a little lower, "
                                                                    "so nothing overlaps or flickers; the wider road's pavement opens for it.")) {
                std::vector<size_t> all(v.paths.size());
                for (size_t i = 0; i < all.size(); ++i) all[i] = i;
                bakePathRoads(all);
            }
            gui::endDisabled();
            if (!wall) {
                ui::sameLineIfFits(fs * 12.0f);
                gui::beginDisabled(!scriptTerrain());
                if (ui::button(tb::Bulldozer, "Level the ground##pathlevel", "A terrain edit: the land under the path is made flat across, at its "
                                                                             "points' heights (one undo step; Save keeps the terrain). Then Bake road again."))
                    levelGroundUnderPath(size_t(v.picked));
                gui::endDisabled();
            }
            if (!s.baked.empty()) gui::textDisabled("Baked: it is %s in the scene.", s.baked.c_str());
            if (!wall && v.paths.size() > 1) gui::textDisabled("Roads that meet: Bake all roads joins them cleanly.");
        }
        ui::endSection();
    }
    // Props along it: rows of any model from Assets (lamps, fence posts, bollards), placed as ordinary scene models.
    if (ui::section(tb::Lamp, "Along it", true, "Rows of a model along the path: street lamps, fence posts, bollards, trees. Each copy is an "
                                                "ordinary scene model: pick, move or delete it on its own.")) {
        int dropRow = -1, placeRow = -1, removeRow = -1;
        for (size_t r = 0; r < s.props.size(); ++r) {
            SplineProps& row = s.props[r];
            gui::pushId(int(r));
            gui::separator();
            std::string asset = row.asset;
            ui::fieldLabel("Model");
            ui::fillNext();
            if (gui::inputTextWithHint("##propasset", "pick one in Assets, then Use the picked asset", asset, gui::InputTextFlags::EnterReturnsTrue)) {
                row.asset = asset;
                changed = true;
            }
            gui::beginDisabled(m_assetPicked.empty() || m_assetPicked == row.asset);
            if (ui::button(tb::Package, "Use the picked asset", m_assetPicked.empty() ? "Pick a model in the Assets panel first."
                                                                                      : ("Takes " + m_assetPicked + " from Assets.").c_str())) {
                row.asset = m_assetPicked;
                changed = true;
            }
            gui::endDisabled();
            auto number = [&](const char* label, const char* id, float* value, float speed, float lo, float hi, const char* format, const char* tip) {
                ui::fieldLabel(label);
                gui::setNextItemWidth(fs * 8.0f);
                gui::dragFloat(id, value, speed, lo, hi, format); // its step when the drag lets go (below)
                if (gui::isItemActivated()) v.fieldBefore = before;
                if (gui::isItemDeactivatedAfterEdit()) pathsStep("Props along " + p->name, v.fieldBefore);
                ui::tip(tip);
            };
            number("Every", "##propspacing", &row.spacing, 0.1f, 0.5f, 1000.0f, "%.1f m", "Metres between copies along the path.");
            number("Out from the edge", "##propoffset", &row.offset, 0.05f, -50.0f, 50.0f, "%.2f m",
                   "Metres out from the road's edge, past its pavement (negative: in over the road).");
            number("First after", "##propstart", &row.startAt, 0.1f, 0.0f, 10000.0f, "%.1f m", "Metres along the path before the first copy.");
            int side = 0;
            for (int i = 0; i < 3; ++i)
                if (row.side == kPropSides[i]) side = i;
            ui::fieldLabel("Side");
            gui::setNextItemWidth(fs * 8.0f);
            if (gui::combo("##propside", &side, kPropSides, 3)) {
                row.side = kPropSides[side];
                changed = true;
            }
            ui::tip("Left is on your left walking from the path's first point.");
            number("Turn", "##propturn", &row.turn, 0.5f, -360.0f, 360.0f, "%.0f deg", "Degrees about up from facing along the path (90: facing the road).");
            number("Random turn", "##proprandom", &row.randomTurn, 0.5f, 0.0f, 180.0f, "%.0f deg",
                   "Up to this many degrees either way, the same every time you place them.");
            if (ui::button(tb::Refresh, row.placed.empty() ? "Place###propplace" : "Place again###propplace",
                           "Places the row in the scene (placing again swaps the earlier copies). Save (Ctrl+S) keeps them."))
                placeRow = int(r);
            ui::sameLineIfFits(fs * 8.0f);
            gui::beginDisabled(row.placed.empty());
            if (ui::button(tb::Eraser, "Remove##propremove", "Takes this row's copies out of the scene (one undo step)."))
                removeRow = int(r);
            gui::endDisabled();
            ui::sameLineIfFits(fs * 8.0f);
            if (ui::iconButton(tb::Trash, "propdrop", "Delete row", "Takes the row away; copies already placed stay in the scene."))
                dropRow = int(r);
            if (!row.placed.empty()) gui::textDisabled("%zu copies in the scene.", row.placed.size());
            gui::popId();
        }
        if (ui::button(tb::Plus, "Add a row of props##propadd", "A new row: pick a model in Assets, Use the picked asset, then Place.")) {
            SplineProps row;
            row.asset = m_assetPicked;
            s.props.push_back(row);
            changed = true;
        }
        ui::endSection();
        if (changed) { // the row's settings first, then its copies (their own undo step)
            pathsStep("Change " + p->name, before);
            changed = false;
        }
        if (dropRow >= 0) {
            const std::string was = pathsText(v);
            s.props.erase(s.props.begin() + dropRow);
            pathsStep("Delete a row of props", was);
        }
        if (placeRow >= 0) placePathProps(size_t(v.picked), size_t(placeRow), false);
        if (removeRow >= 0) placePathProps(size_t(v.picked), size_t(removeRow), true);
    }
    if (changed) pathsStep("Change " + p->name, before);
    gui::end();
}

bool EditorModule::pathsOverlay(gui::DrawList dl, const glm::mat4& viewProj, const glm::vec4& rect) {
    if (!m_showPaths || !m_pathsView) return false;
    PathsViewState& v = *m_pathsView;
    if (v.scene != pathsSceneName()) return false; // the scene changed this frame: the panel reads its paths next
    glm::mat4 view, proj;
    if (!viewMatrices(view, proj)) return false;
    const glm::vec2 mouse(gui::mousePos().x, gui::mousePos().y);
    const bool mouseIn = mouse.x >= rect.x && mouse.y >= rect.y && mouse.x < rect.x + rect.z && mouse.y < rect.y + rect.w;
    const bool canEdit = !m_flying && !m_gameInput;
    auto rayAt = [&](const glm::vec2& m) {
        const glm::vec2 local((m.x - rect.x) / std::max(rect.z, 1.0f), (m.y - rect.y) / std::max(rect.w, 1.0f));
        return screenToRay(local, glm::vec2(1.0f), view, proj);
    };
    auto onPlane = [&](const glm::vec2& m, float y, glm::vec3& out) { // where the mouse meets the flat at height y
        const Ray r = rayAt(m);
        if (std::abs(r.direction.y) < 1e-5f) return false;
        const float t = (y - r.origin.y) / r.direction.y;
        if (t <= 0.0f) return false;
        out = r.origin + r.direction * t;
        return true;
    };
    const float grabR = gui::fontSize() * 0.5f;
    bool taken = false;
    // Esc stops adding points.
    if (v.drawing && mouseIn && !gui::wantTextInput() && gui::isKeyPressed(khy::Key::Escape, false)) {
        v.drawing = false;
        claimFrameKey();
    }
    // The drag going on: the point follows the ground, a handle or the width the flat at the point's height.
    if (v.grab != PathGrab::None) {
        NamedSpline* p = pickedPath(v);
        if (!p || v.point < 0 || v.point >= int(p->spline.points.size())) {
            v.grab = PathGrab::None;
        } else {
            SplinePoint& pt = p->spline.points[size_t(v.point)];
            glm::vec3 hit(0.0f);
            v.grabMoved = v.grabMoved || glm::length(mouse - v.grabFrom) > 3.0f;
            if (!v.grabMoved) {
                // held still: a pick, not a drag
            } else if (v.grab == PathGrab::Point) {
                if (groundAt(mouse.x, mouse.y, hit) || onPlane(mouse, pt.at.y, hit)) pt.at = hit;
            } else if (onPlane(mouse, pt.at.y, hit)) {
                if (v.grab == PathGrab::Width) {
                    pt.width = std::clamp(2.0f * glm::length(glm::vec2(hit.x - pt.at.x, hit.z - pt.at.z)), 0.2f, 200.0f);
                } else {
                    const glm::vec3 h = hit - pt.at;
                    pt.handle = v.grab == PathGrab::HandleOut ? h : -h;
                    pt.smooth = false;
                }
            }
            if (!gui::isMouseDown(khy::MouseButton::Left)) { // let go: one step
                const char* what = v.grab == PathGrab::Point ? "Move" : v.grab == PathGrab::Width ? "Width at" : "Curve at";
                v.grab = PathGrab::None;
                pathsStep(std::string(what) + " point " + std::to_string(v.point + 1) + " of " + p->name, v.grabBefore);
            }
            taken = true;
        }
    }
    // Every path: its line; the picked one also its edges, points and the picked point's knobs.
    int hoverPath = -1, hoverPoint = -1;
    PathGrab hoverKnob = PathGrab::None;
    SplineSample hoverOn;
    float hoverDist = grabR * 1.6f;
    for (size_t i = 0; i < v.paths.size(); ++i) {
        const Spline& s = v.paths[i].spline;
        const bool picked = int(i) == v.picked;
        const uint32_t col = ui::colour(picked ? ui::Colour::Orange : ui::Colour::Info, picked ? 1.0f : 0.7f);
        const float len = s.length();
        const std::vector<SplineSample> samples = s.sample(std::max(0.25f, len / 600.0f));
        for (size_t k = 0; k + 1 < samples.size(); ++k) {
            glm::vec2 a, b;
            if (editor::projectSegment(viewProj, rect, samples[k].at, samples[k + 1].at, a, b)) {
                dl.addLine(a, b, col, picked ? 2.5f : 1.5f);
                // the mouse near the line (for a click: pick this path, or put a point in between)
                const glm::vec2 ab = b - a;
                const float t = glm::dot(ab, ab) > 1e-6f ? std::clamp(glm::dot(mouse - a, ab) / glm::dot(ab, ab), 0.0f, 1.0f) : 0.0f;
                const float d = glm::length(mouse - (a + ab * t));
                if (d < hoverDist) {
                    hoverDist = d;
                    hoverPath = int(i);
                    hoverOn = samples[k];
                    const SplineSample& nx = samples[k + 1];
                    hoverOn.at = glm::mix(samples[k].at, nx.at, t);
                    hoverOn.t = glm::mix(samples[k].t, nx.segment == hoverOn.segment ? nx.t : 1.0f, t);
                }
            }
            if (picked) { // its edges, faint
                const glm::vec3 acrossA = glm::normalize(glm::vec3(samples[k].along.z, 0.0f, -samples[k].along.x) + glm::vec3(1e-6f, 0.0f, 0.0f));
                const glm::vec3 acrossB = glm::normalize(glm::vec3(samples[k + 1].along.z, 0.0f, -samples[k + 1].along.x) + glm::vec3(1e-6f, 0.0f, 0.0f));
                for (const float side : { -0.5f, 0.5f })
                    if (editor::projectSegment(viewProj, rect, samples[k].at + acrossA * samples[k].width * side, samples[k + 1].at + acrossB * samples[k + 1].width * side, a, b))
                        dl.addLine(a, b, ui::colour(ui::Colour::Orange, 0.45f), 1.0f);
            }
        }
        glm::vec2 label;
        if (!s.points.empty() && editor::projectPoint(viewProj, rect, s.points.front().at, label))
            dl.addText(label + glm::vec2(8.0f, -gui::fontSize() * 1.2f), col, v.paths[i].name.c_str());
        if (!picked) continue;
        for (size_t k = 0; k < s.points.size(); ++k) {
            glm::vec2 at;
            if (!editor::projectPoint(viewProj, rect, s.points[k].at, at)) continue;
            const bool isPicked = int(k) == v.point;
            const bool over = glm::length(mouse - at) <= grabR;
            if (over) hoverPoint = int(k);
            dl.addCircleFilled(at, isPicked ? grabR * 0.9f : grabR * 0.65f, ui::colour(ui::Colour::Night, 0.8f), 16);
            dl.addCircleFilled(at, isPicked ? grabR * 0.7f : grabR * 0.45f, ui::colour(isPicked || over ? ui::Colour::Neon : ui::Colour::Orange), 16);
        }
        // The picked point's knobs: its two handles and its width.
        if (v.point >= 0 && v.point < int(s.points.size())) {
            const size_t k = size_t(v.point);
            const glm::vec3 at = s.points[k].at;
            // The way the path runs at the point: leaving it, or (the last point of an open path) arriving.
            const glm::vec3 along = k < s.segments() ? s.alongOn(k, 0.0f) : s.alongOn(k > 0 ? k - 1 : 0, 1.0f);
            const glm::vec3 across = glm::normalize(glm::vec3(along.z, 0.0f, -along.x) + glm::vec3(1e-6f, 0.0f, 0.0f));
            struct Knob {
                glm::vec3 where;
                PathGrab kind;
                ui::Colour colour;
                const char* tip;
            };
            const Knob knobs[] = {
                { at + s.handleOut(k), PathGrab::HandleOut, ui::Colour::Cyan, "Drag to bend the curve leaving this point" },
                { at + s.handleIn(k), PathGrab::HandleIn, ui::Colour::Cyan, "Drag to bend the curve coming into this point" },
                { at + across * s.points[k].width * 0.5f, PathGrab::Width, ui::Colour::Warn, "Drag to make the path wider or narrower here" },
            };
            glm::vec2 a;
            const bool pointShown = editor::projectPoint(viewProj, rect, at, a);
            for (const Knob& kn : knobs) {
                if (glm::length(kn.where - at) < 1e-3f) continue; // an end with no handle that way
                glm::vec2 b;
                if (!pointShown || !editor::projectPoint(viewProj, rect, kn.where, b)) continue;
                dl.addLine(a, b, ui::colour(kn.colour, 0.8f), 1.5f);
                const bool over = glm::length(mouse - b) <= grabR;
                if (over) {
                    hoverKnob = kn.kind;
                    gui::setTooltip("%s", kn.tip);
                }
                dl.addCircleFilled(b, grabR * (over ? 0.7f : 0.5f), ui::colour(over ? ui::Colour::Neon : kn.colour), 12);
            }
        }
    }
    if (v.drawing && mouseIn && canEdit) {
        const char* note = "Adding points: click the ground (near the line: a point in between). Esc stops.";
        const glm::vec2 sz = gui::calcTextSize(note);
        const glm::vec2 at(rect.x + (rect.z - sz.x) * 0.5f, rect.y + rect.w - sz.y - gui::fontSize() * 1.2f);
        dl.addRectFilled(glm::vec2(at.x - 6.0f, at.y - 3.0f), glm::vec2(at.x + sz.x + 6.0f, at.y + sz.y + 3.0f), ui::colour(ui::Colour::Night, 0.75f), 4.0f);
        dl.addText(at, ui::colour(ui::Colour::Orange), note);
    }
    if (hoverKnob != PathGrab::None || hoverPoint >= 0) m_overHandle = true; // a press there drags it, it picks nothing
    // A press in the view: one the scene view took (m_click), not one on a menu, popup or panel over it (f6489df32 check:
    // picking a right-click menu item also added a point to the path being drawn, 41 m -> 81 m).
    if (!taken && mouseIn && canEdit && m_click && !gui::gizmo::isOver()) {
        NamedSpline* p = pickedPath(v);
        if (p && hoverKnob != PathGrab::None) { // a handle or the width knob
            v.grab = hoverKnob;
            v.grabBefore = pathsText(v);
            v.grabFrom = mouse;
            v.grabMoved = false;
            taken = true;
        } else if (p && hoverPoint >= 0) { // a point: picked, and dragged while held
            v.point = hoverPoint;
            v.grab = PathGrab::Point;
            v.grabBefore = pathsText(v);
            v.grabFrom = mouse;
            v.grabMoved = false;
            m_hasSelection = false;
            m_alsoPicked.clear();
            taken = true;
        } else if (p && v.drawing) { // a new point: on the line (in between) or at the end
            const std::string before = pathsText(v);
            Spline& s = p->spline;
            if (hoverPath == v.picked && s.segments() > 0) {
                v.point = int(s.insert(hoverOn.segment, hoverOn.t));
            } else {
                glm::vec3 hit(0.0f);
                if (groundAt(mouse.x, mouse.y, hit)) {
                    SplinePoint pt;
                    pt.at = hit;
                    if (!s.points.empty()) pt.width = s.points[v.point == 0 && s.points.size() > 1 ? 0 : s.points.size() - 1].width;
                    if (v.point == 0 && s.points.size() > 1 && !s.closed) { // the first point picked: the path grows from that end
                        s.points.insert(s.points.begin(), pt);
                        v.point = 0;
                    } else {
                        s.points.push_back(pt);
                        v.point = int(s.points.size()) - 1;
                    }
                }
            }
            pathsStep("Add a point to " + p->name, before);
            m_hasSelection = false;
            m_alsoPicked.clear();
            taken = true;
        } else if (hoverPath >= 0) { // on a path's line: that path
            v.picked = hoverPath;
            v.point = -1;
            m_hasSelection = false;
            m_alsoPicked.clear();
            m_inspectGroup.clear();
            taken = true;
        } else {
            v.point = -1; // a click elsewhere picks what is there, and the point lets go (Del is for that now)
        }
    }
    return taken;
}

} // namespace khy
