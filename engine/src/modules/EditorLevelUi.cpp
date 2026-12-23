// The editor's Level panel (task 78, docs/EDITOR.md "The Level panel", docs/LEVEL.md): a blockout level (khy/Level.h)
// in four views (top, front, side and a 3D one), with grid snapping, shapes to place, a problems list that finds leaks
// and missing things, .map import and save to <game>/levels/<name>.level.json. Cuts (158-39) carve a brush's shape out
// of the ones before it; the 3D view shows the baked solid and Bake mesh writes it as <game>/levels/<name>.obj.
#include "khy/Parse.h"
#include "khy/modules/EditorModule.h"
#include "khy/Steps.h"
#include "khy/ProjectHistory.h"

#include "EditorWindows.h"
#include "khy/Application.h"
#include "khy/AssetCatalog.h"
#include "khy/DevTools.h"
#include "khy/EditorEdits.h"
#include "khy/EditorIcons.h"
#include "khy/EditorUi.h"
#include "khy/Hlod.h"
#include "khy/Interactions.h"
#include "khy/Level.h"
#include "khy/Log.h"
#include "khy/ModelAsset.h"
#include "khy/ScriptLevel.h"
#include "EditorJointsUi.h"
#include "khy/ScriptBreakables.h"
#include "khy/modules/ModelModule.h"
#include "khy/modules/ScriptModule.h"

#include <glm/glm.hpp>
#include "khy/Gui.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <future>
#include <map>
#include <memory>
#include <sstream>
#include <string>
#include <utility>
#include <vector>

namespace khy {

namespace tb = ui::icons::tb;
using namespace editor_windows;

struct LevelViewState {
    Level level;
    std::string name = "blockout";
    std::string openRequest; // EditorModule::openLevel: the level to open on the panel's next frame
    std::string leaveFor;    // the level to open once the question about this one's changes is answered ("" a new one)
    int tool = 0;            // 0 box, 1 wedge, 2 cylinder, 3 stairs, 4 player start, 5 light
    bool cut = false;        // the next shape placed is a cut (subtract)
    bool solid = true;       // the 3D view shows the baked solid, not only edges
    bool big = false;        // picture step "big": the panel floats over most of the window
    bool bigFocused = false; // "big" brought it to the front once (every frame took the focus from its own combo lists)
    ModelData baked;         // the level baked (joins and cuts), redone when it changes
    bool bakedStale = true;
    std::string bakeReport;
    glm::vec3 size{ 2.0f, 2.0f, 2.0f };
    float baseY = 0.0f;      // where a brush placed in the top view stands
    float depth = 0.0f;      // where a brush placed in the front or side view sits along the view
    int sel = -1;            // the picked brush
    int selEntity = -1;
    bool dirty = false;
    bool visible = false;
    bool loaded = false;
    int dragging = -1;       // a brush being moved by the mouse
    int dragEntity = -1;     // an entity being moved by the mouse
    std::string dragPoint;   // the picked entity's point value being pulled ("to" of a fence_line), "" none
    int handle = -1;         // a face of the picked brush being pulled: axis * 2 + (0 minus side, 1 plus side)
    bool dragChanged = false; // the drag moved or resized something (one undo step when it ends)
    // G934: Shift on a face's square pulls a new brush out of that face (extrude) instead of resizing: the brush it comes
    // from, and the new one once the drag has made it (-1 none yet).
    int extrudeFrom = -1;
    int extruded = -1;
    bool snapPieces = true;  // moving and resizing also snap onto the edges of placed models and prop entities near it
    glm::vec3 grabOffset{ 0.0f }; // from the mouse to the centre of what it grabbed (a shape grabbed off its centre keeps that offset)
    // G934: what the snap saw during this drag (for the log when it ends): pieces near, and the nearest side's gap (m).
    int snapNear = -1;
    float snapGap = 0.0f;
    Level dragBefore;        // the level when the drag began
    struct Cam { glm::vec2 centre{ 0.0f }; float ppm = 24.0f; } cam[3];
    std::vector<LevelProblem> problems;
    bool problemsStale = true;
    bool fit = true;         // zoom the views to the level on the next frame
    char mapPath[256] = "";
    std::string note;        // the last thing that happened (loaded, imported ...)
    int focusFrames = 0;
    std::vector<std::string> steps; // KHY_EDITOR_LEVEL_STEP: room, leak, post, fix, problems, save, import:<file>
    size_t stepNext = 0;
    int stepWait = 0;
    bool stepsRead = false;
};

LevelViewState& EditorModule::levelView() const {
    if (!m_levelView) m_levelView = std::make_shared<LevelViewState>();
    return *m_levelView;
}

bool EditorModule::levelDirty() const { return m_levelView && m_levelView->dirty; }

void EditorModule::showLevel() {
    openView(Workspace::Scene);
    m_showLevel = true;
    levelView().focusFrames = 30;
    focusWindow(kLevel);
}

namespace {

// What a level's func_instance entities place (khy::expandLevelInstances), read again only when a placed file changes, so
// the views can draw a base placed four times without reading its file every frame.
std::vector<LevelBrush> instanceBrushes(const Level& level, const std::string& game) {
    struct Cached { std::filesystem::file_time_type when; Level level; };
    static std::map<std::string, Cached> cache;
    std::vector<LevelBrush> out;
    Level only;
    for (const LevelEntity& e : level.entities)
        if (e.classname == "func_instance") only.entities.push_back(e);
    if (only.entities.empty()) return out;
    auto load = [&](const std::string& name, Level& inner, std::string* error) {
        const std::string file = levelFile(game, name);
        std::error_code ec;
        const auto when = std::filesystem::last_write_time(file, ec);
        if (ec) {
            if (error) *error = file + ": missing";
            return false;
        }
        auto it = cache.find(file);
        if (it == cache.end() || it->second.when != when) {
            Cached c{ when, {} };
            if (!c.level.load(file, error)) return false;
            it = cache.insert_or_assign(file, std::move(c)).first;
        }
        inner = it->second.level;
        return true;
    };
    std::string why;
    if (expandLevelInstances(only, load, &why)) out = std::move(only.brushes);
    return out;
}

std::string gameFolderOf(const EditorModule& e, Application* app) {
    (void)e;
    auto* scripts = app ? app->getModule<ScriptModule>() : nullptr;
    return scripts ? scripts->projectFolder() : std::string(".");
}

const char* kTools[] = { "Box", "Wedge", "Cylinder", "Stairs", "Player start", "Light" };
const char* kGrids[] = { "0.25 m", "0.5 m", "1 m", "2 m", "Off" };
const float kGridSizes[] = { 0.25f, 0.5f, 1.0f, 2.0f, 0.0f };

LevelBrush defaultBrush(const LevelViewState& v, const glm::vec3& at) {
    LevelBrush b;
    b.shape = LevelShape(std::min(v.tool, 3));
    b.size = v.size;
    b.position = at;
    b.subtract = v.cut;
    b.name = std::string(v.cut ? "cut " : "") + levelShapeName(b.shape) + " " + std::to_string(v.level.brushes.size() + 1);
    return b;
}

// The 8 corners of a brush.
void corners(const LevelBrush& b, glm::vec3 out[8]) {
    const float rad = b.yaw * 0.017453292f, cs = std::cos(rad), sn = std::sin(rad);
    const glm::vec3 h = b.size * 0.5f;
    for (int i = 0; i < 8; ++i) {
        const glm::vec3 l((i & 1) ? h.x : -h.x, (i & 2) ? h.y : -h.y, (i & 4) ? h.z : -h.z);
        out[i] = b.position + glm::vec3(l.x * cs + l.z * sn, l.y, -l.x * sn + l.z * cs);
    }
}

// The direction of a brush's local axis (0 width, 1 height, 2 depth) in the world.
glm::vec3 axisDir(const LevelBrush& b, int axis) {
    const float rad = b.yaw * 0.017453292f, cs = std::cos(rad), sn = std::sin(rad);
    return axis == 0 ? glm::vec3(cs, 0, -sn) : axis == 1 ? glm::vec3(0, 1, 0) : glm::vec3(sn, 0, cs);
}
// The two axes a view can resize: top x and z, front x and y, side z and y.
void viewAxes(int view, int out[2]) {
    out[0] = view == 2 ? 2 : 0;
    out[1] = view == 0 ? 2 : 1;
}
// Where the handle of one face of a brush sits.
glm::vec3 handlePoint(const LevelBrush& b, int axis, int side) {
    return b.position + axisDir(b, axis) * (b.size[axis] * 0.5f * (side ? 1.0f : -1.0f));
}

struct Canvas {
    glm::vec2 min, max;
    int view = 0;                 // 0 top (x, z), 1 front (x, y), 2 side (z, y), 3 3D
    glm::vec2 centre{ 0.0f };
    float ppm = 24.0f;
    glm::vec2 toScreen(const glm::vec3& w) const {
        const glm::vec2 mid((min.x + max.x) * 0.5f, (min.y + max.y) * 0.5f);
        glm::vec2 p;
        switch (view) {
        case 0: p = { w.x, w.z }; break;
        case 1: p = { w.x, -w.y }; break;
        case 2: p = { w.z, -w.y }; break;
        default: p = { (w.x - w.z) * 0.866f, -w.y + (w.x + w.z) * 0.5f }; break;
        }
        return glm::vec2(mid.x + (p.x - centre.x) * ppm, mid.y + (p.y - centre.y) * ppm);
    }
    // Where a world point lands on this view's plane (metres, before the zoom and pan).
    glm::vec2 plane(const glm::vec3& w) const {
        switch (view) {
        case 0: return { w.x, w.z };
        case 1: return { w.x, -w.y };
        case 2: return { w.z, -w.y };
        default: return { (w.x - w.z) * 0.866f, -w.y + (w.x + w.z) * 0.5f };
        }
    }
    glm::vec2 planeToScreen(glm::vec2 p) const {
        const glm::vec2 mid((min.x + max.x) * 0.5f, (min.y + max.y) * 0.5f);
        return glm::vec2(mid.x + (p.x - centre.x) * ppm, mid.y + (p.y - centre.y) * ppm);
    }
    // The two world coordinates a screen point means in an orthographic view (a = u axis value, b = v axis value).
    glm::vec2 toWorld(glm::vec2 s) const {
        const glm::vec2 mid((min.x + max.x) * 0.5f, (min.y + max.y) * 0.5f);
        glm::vec2 p(centre.x + (s.x - mid.x) / ppm, centre.y + (s.y - mid.y) / ppm);
        if (view != 0) p.y = -p.y;
        return p;
    }
};

// ---- entities that stand for a model (Kreative Destruction 2026-11-25: "you can't see the skip or the office where it
// stands"). An entity with a `model` value (an asset name such as SM_Prop_Skip_Large_01, a pack-qualified one, or a file
// in the game's folder) draws that model's outline in every view: the convex outline of its corners as seen from that
// side, filled faintly, turned and scaled as the entity is. The model loads in the background the first time it shows.
struct PropShape {
    std::future<std::vector<glm::vec3>> job;
    std::vector<glm::vec3> points; // the model's corners (every vertex, thinned to at most 20000)
    bool ready = false;
    std::string why;               // why it can't show ("" while loading or when it shows)
    std::map<std::string, std::vector<glm::vec2>> outlines; // yaw|scale|view -> the outline on that view's plane
    bool boxed = false;            // lo/hi worked out (G934: brushes snap onto the prop's box)
    glm::vec3 lo{ 0.0f }, hi{ 0.0f }; // the model's own box, before the entity's turn and scale
};

std::map<std::string, std::shared_ptr<PropShape>>& propShapes() {
    static std::map<std::string, std::shared_ptr<PropShape>> shapes;
    return shapes;
}

// The file a `model` value names: a file in the game's folder, else an asset pack's model by name.
std::string propModelFile(const std::string& model, const std::string& gameFolder, const AssetCatalog* catalog, std::string* why) {
    std::error_code ec;
    if (!gameFolder.empty() && std::filesystem::is_regular_file(std::filesystem::path(gameFolder) / model, ec))
        return (std::filesystem::path(gameFolder) / model).string();
    if (!catalog) {
        *why = "the asset list is still being read";
        return {};
    }
    std::string w;
    if (const CatalogAsset* a = catalog->findQualified(model, &w)) return a->path;
    *why = w.empty() ? "no model called " + model + " in the game's models/ or the installed packs" : w;
    return {};
}

// The model's shape for an entity: null while it loads or when it can't (then `why` says it).
const PropShape* propShape(const std::string& model, const std::string& gameFolder, const AssetCatalog* catalog, std::string* why) {
    auto& all = propShapes();
    auto it = all.find(model);
    if (it == all.end()) {
        std::string file = propModelFile(model, gameFolder, catalog, why);
        if (file.empty()) return nullptr; // asked again next frame: the packs may still be scanning
        auto shape = std::make_shared<PropShape>();
        shape->job = std::async(std::launch::async, [file] {
            std::vector<glm::vec3> out;
            try {
                ModelLoadOptions options;
                options.loadAnimations = false;
                options.clipList = false;
                const ModelData m = loadModel(file, options);
                size_t count = 0;
                for (const ModelMesh& mesh : m.meshes) count += mesh.vertices.size();
                const size_t step = std::max<size_t>(1, count / 20000);
                size_t i = 0;
                for (const ModelMesh& mesh : m.meshes)
                    for (const ModelVertex& vx : mesh.vertices)
                        if (i++ % step == 0) out.push_back(vx.position);
            } catch (const std::exception&) {
                out.clear();
            }
            return out;
        });
        it = all.emplace(model, shape).first;
    }
    PropShape& p = *it->second;
    if (!p.ready && p.job.valid() && p.job.wait_for(std::chrono::seconds(0)) == std::future_status::ready) {
        p.points = p.job.get();
        p.ready = true;
        if (p.points.empty()) p.why = "the model file " + model + " has no shape to show (or did not load)";
    }
    if (!p.ready) {
        *why = "loading " + model + "...";
        return nullptr;
    }
    if (p.points.empty()) {
        *why = p.why;
        return nullptr;
    }
    return &p;
}

// The name to keep in a `model` value for an asset the Assets view hands over ("POLYGON_Construction/SM_Prop_Skip_01"):
// the plain name when that finds the same model (as the game's scripts write it), else the pack-qualified one.
std::string levelModelName(const std::string& asset, const AssetCatalog* catalog) {
    const size_t slash = asset.rfind('/');
    if (slash == std::string::npos || !catalog) return asset;
    const std::string plain = asset.substr(slash + 1);
    const CatalogAsset* a = catalog->findQualified(asset);
    const CatalogAsset* b = catalog->find(plain);
    return a && b && a->path == b->path ? plain : asset;
}

float entityScale(const LevelEntity& e) {
    const auto it = e.props.find("scale");
    if (it == e.props.end()) return 1.0f;
    const float f = std::strtof(it->second.c_str(), nullptr);
    return f > 0.0f ? f : 1.0f;
}

// The convex outline (counter-clockwise) of points: Andrew's monotone chain (A. M. Andrew, "Another efficient algorithm for
// convex hulls in two dimensions", Information Processing Letters 9(5), 1979), written from the description.
std::vector<glm::vec2> convexOutline(std::vector<glm::vec2> pts) {
    std::sort(pts.begin(), pts.end(), [](glm::vec2 a, glm::vec2 b) { return a.x < b.x || (a.x == b.x && a.y < b.y); });
    pts.erase(std::unique(pts.begin(), pts.end()), pts.end());
    if (pts.size() < 3) return pts;
    auto cross = [](glm::vec2 o, glm::vec2 a, glm::vec2 b) { return (a.x - o.x) * (b.y - o.y) - (a.y - o.y) * (b.x - o.x); };
    std::vector<glm::vec2> h(pts.size() * 2);
    size_t k = 0;
    for (size_t i = 0; i < pts.size(); ++i) {
        while (k >= 2 && cross(h[k - 2], h[k - 1], pts[i]) <= 0.0f) --k;
        h[k++] = pts[i];
    }
    for (size_t i = pts.size() - 1, t = k + 1; i > 0; --i) {
        while (k >= t && cross(h[k - 2], h[k - 1], pts[i - 1]) <= 0.0f) --k;
        h[k++] = pts[i - 1];
    }
    h.resize(k - 1);
    return h;
}

// The entity's model outline on a view's plane, around the entity's own place (add c.plane(e.position)).
const std::vector<glm::vec2>* propOutline(PropShape& shape, const LevelEntity& e, const Canvas& c) {
    const float scale = entityScale(e);
    char key[64];
    std::snprintf(key, sizeof key, "%.2f|%.3f|%d", double(e.yaw), double(scale), c.view);
    auto it = shape.outlines.find(key);
    if (it == shape.outlines.end()) {
        const float rad = e.yaw * 0.017453292f, cs = std::cos(rad), sn = std::sin(rad);
        std::vector<glm::vec2> flat;
        flat.reserve(shape.points.size());
        for (const glm::vec3& p : shape.points) {
            const glm::vec3 l = p * scale;
            flat.push_back(c.plane(glm::vec3(l.x * cs + l.z * sn, l.y, -l.x * sn + l.z * cs)));
        }
        it = shape.outlines.emplace(key, convexOutline(std::move(flat))).first;
    }
    return &it->second;
}

bool insideOutline(const std::vector<glm::vec2>& h, glm::vec2 p) {
    if (h.size() < 3) return false;
    for (size_t i = 0; i < h.size(); ++i) {
        const glm::vec2 a = h[i], b = h[(i + 1) % h.size()];
        if ((b.x - a.x) * (p.y - a.y) - (b.y - a.y) * (p.x - a.x) < 0.0f) return false;
    }
    return true;
}

// Values of an entity that are a second point (Kreative Destruction: a fence_line's `to`): "x y z" in metres. The
// Level views draw a line to it with a handle to drag.
bool isPointProp(const std::string& key) {
    static const char* kKeys[] = { "to", "end", "target", "aim", "look_at" };
    for (const char* k : kKeys)
        if (key == k) return true;
    return false;
}
bool parsePoint(const std::string& text, glm::vec3& out) {
    std::string t = text;
    std::replace(t.begin(), t.end(), ',', ' ');
    std::istringstream in(t);
    return bool(in >> out.x >> out.y >> out.z);
}
std::string pointText(const glm::vec3& p) {
    char b[96];
    std::snprintf(b, sizeof b, "%g %g %g", double(p.x), double(p.y), double(p.z));
    return b;
}

} // namespace

bool EditorModule::saveLevel(std::string* message) {
    LevelViewState& v = levelView();
    const std::string file = levelFile(gameFolderOf(*this, m_app), v.name);
    std::string why;
    v.level.ensureIds(); // every brush and entity keeps one id for good (task 234)
    // History (task 233): the level as it was is kept before the save, and the save is noted.
    const std::filesystem::path game = gameFolderOf(*this, m_app);
    std::error_code relErr;
    const std::string rel = std::filesystem::relative(file, game, relErr).generic_string();
    if (!relErr) project::snapshots::keep(game, rel, "before save");
    const bool ok = v.level.save(file, &why);
    if (ok && !relErr) {
        project::snapshots::keep(game, rel, "saved");
        project::logEvent(game, "level.saved", { { "file", rel }, { "brushes", v.level.brushes.size() }, { "entities", v.level.entities.size() } });
    }
    const std::string msg = ok ? "Saved level " + v.name + " (" + std::to_string(v.level.brushes.size()) + " brushes) to " + file : "Level not saved: " + why;
    if (ok) v.dirty = false;
    v.note = msg;
    log::get(name())->info("{}", msg);
    if (message) *message = msg;
    return ok;
}

bool EditorModule::bakeLevelMesh(std::string* message) {
    LevelViewState& v = levelView();
    std::string report, why;
    const ModelData model = bakeLevel(v.level, &report);
    std::filesystem::path file = levelFile(gameFolderOf(*this, m_app), v.name);
    file.replace_extension(); // .level.json -> .level
    file.replace_extension(".obj");
    const bool ok = !model.meshes.empty() && hlodWriteObj(model, file, &why);
    const std::string msg = ok ? report + ", saved to " + file.string() : model.meshes.empty() ? "Nothing to bake: the level has no solid brushes" : "Mesh not saved: " + why;
    v.note = msg;
    log::get(name())->info("{}", msg);
    if (message) *message = msg;
    return ok;
}

bool EditorModule::bakeLevelIntoScene(std::string* message) {
    LevelViewState& v = levelView();
    auto* scripts = m_app ? m_app->getModule<ScriptModule>() : nullptr;
    auto* models = m_app ? m_app->getModule<ModelModule>() : nullptr;
    auto say = [&](const std::string& msg, bool ok) {
        v.note = msg;
        m_status = msg;
        m_statusUntil = float(gui::time()) + 8.0f;
        if (ok) log::get(name())->info("{}", msg);
        else log::get(name())->warn("{}", msg);
        if (message) *message = msg;
        return ok;
    };
    if (!scripts || !models) return say("Not baked into the scene: this game has no scripts or models module to keep it.", false);
    std::string baked;
    if (!bakeLevelMesh(&baked)) return say(baked, false);
    const std::string asset = "levels/" + v.name + ".obj"; // where bakeLevelMesh wrote it, in the game's folder
    // An earlier bake's copies (kept by their keys and places), and the old mesh let go so the new file is read.
    struct Copy {
        std::string key;
        PlacedOverride at;
    };
    std::vector<Copy> before;
    for (const ModelModule::InstanceId inst : models->instanceIds())
        if (scripts->assetOf(inst) == asset) before.push_back({ scripts->placedKey(inst), decomposePlacement(models->transform(inst)) });
    for (const Copy& c : before) scripts->removeEditorModel(c.key);
    const std::string tail = "levels/" + v.name + ".obj";
    bool oldMeshKept = false; // the old mesh is still in use somewhere (a script's copy): it can't be let go yet
    for (const std::string& k : models->modelKeys())
        if (k.size() >= tail.size() && k.compare(k.size() - tail.size(), tail.size(), tail) == 0)
            if (const ModelModule::ModelId old = models->find(k); old && !models->unload(old)) oldMeshKept = true;
    // Solid with its own triangles (walk its floors, through its cut doors): an Exact body unless one is set already.
    const interact::Entry* had = scripts->interactions().get(asset);
    const interact::Entry entryBefore = had ? *had : interact::Entry();
    interact::Entry entryAfter = entryBefore;
    const bool solid = std::any_of(entryAfter.shapes.begin(), entryAfter.shapes.end(), [](const interact::Shape& sh) { return sh.kind == interact::ShapeKind::Body; });
    if (!solid) {
        const ModelData model = bakeLevel(v.level);
        interact::Shape body;
        body.kind = interact::ShapeKind::Body;
        body.name = entryAfter.uniqueName(interact::defaultName(body.kind));
        interact::placeDefault(body, model.boundsMin, model.boundsMax, false);
        body.halfSize = glm::max((model.boundsMax - model.boundsMin) * 0.5f, glm::vec3(0.01f));
        body.bodyForm = interact::BodyForm::Exact;
        entryAfter.shapes.push_back(body);
        scripts->interactions().put(asset, entryAfter);
        m_interactDirty = true;
    }
    // In the scene where its brushes stand (or where the earlier copy was moved to), under the earlier copy's key.
    const std::string key = before.empty() ? scripts->newEditorKey() : before.front().key;
    const PlacedOverride at = before.empty() ? PlacedOverride() : before.front().at;
    const std::string label = "Level " + v.name;
    scripts->setPlacedName(key, label);
    std::string why;
    const uint32_t inst = scripts->addEditorModel(key, asset, at, &why);
    if (!inst) return say("Baked, but not put in the scene: " + (why.empty() ? std::string("the model did not load") : why), false);
    for (size_t i = 1; i < before.size(); ++i) // more than one copy: the others come back as they were
        scripts->addEditorModel(before[i].key, asset, before[i].at);
    m_undo.push({ "Bake level " + v.name + " into the scene",
                  [this, key, asset, before, entryBefore, solid] {
                      auto* s = m_app->getModule<ScriptModule>();
                      if (!s) return;
                      s->removeEditorModel(key);
                      for (size_t i = 1; i < before.size(); ++i) s->removeEditorModel(before[i].key);
                      if (!solid) {
                          s->interactions().put(asset, entryBefore);
                          m_interactDirty = true;
                      }
                      for (const auto& c : before) s->addEditorModel(c.key, asset, c.at);
                  },
                  [this, key, asset, at, before, entryAfter, solid] {
                      auto* s = m_app->getModule<ScriptModule>();
                      if (!s) return;
                      for (const auto& c : before) s->removeEditorModel(c.key);
                      if (!solid) {
                          s->interactions().put(asset, entryAfter);
                          m_interactDirty = true;
                      }
                      s->addEditorModel(key, asset, at);
                      for (size_t i = 1; i < before.size(); ++i) s->addEditorModel(before[i].key, asset, before[i].at);
                  } });
    pickModelItem(inst);
    return say(std::string(before.empty() ? "Baked into the scene: " : "Baked again, the scene's copy swapped: ") + label + " (" + asset +
                   ", solid with its exact shape; Save Scene keeps it). " + baked +
                   (oldMeshKept ? " The old mesh is still drawn by another copy of it: the new one shows after the scene is opened again." : ""),
               true);
}

// KHY_EDITOR_LEVEL_STEP=room,leak,post,door,window,open,fix,problems,save,bake,scene,extrude,edges,big,entity:<n>,import:<file>,level:<name>,
// pick:<words>,move:<dx dy dz>: one every 60 frames once the game's scripts are up.
void EditorModule::levelStep(LevelViewState& v) {
    if (!v.stepsRead) {
        v.stepsRead = true;
        if (const char* e = dev::env("KHY_EDITOR_LEVEL_STEP")) {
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
    auto brush = [&](const char* n, glm::vec3 pos, glm::vec3 size) {
        LevelBrush b;
        b.name = n;
        b.position = pos;
        b.size = size;
        v.level.brushes.push_back(b);
    };
    if (s == "room" || s == "leak") { // a closed room; "leak" leaves the roof off
        v.level = Level();
        brush("floor", { 0, -0.25f, 0 }, { 7, 0.5f, 7 });
        brush("wall +x", { 3.25f, 1.5f, 0 }, { 0.5f, 4, 7 });
        brush("wall -x", { -3.25f, 1.5f, 0 }, { 0.5f, 4, 7 });
        brush("wall +z", { 0, 1.5f, 3.25f }, { 7, 4, 0.5f });
        brush("wall -z", { 0, 1.5f, -3.25f }, { 7, 4, 0.5f });
        if (s == "room") brush("roof", { 0, 3.75f, 0 }, { 7, 0.5f, 7 });
        LevelEntity e;
        e.classname = "info_player_start";
        v.level.entities.push_back(e);
        v.dirty = v.problemsStale = v.fit = true;
    } else if (s == "post") { // a round post in the room (the top view draws it as an ellipse)
        brush("post", { 1.5f, 1.5f, -1.0f }, { 0.8f, 3, 0.5f });
        v.level.brushes.back().shape = LevelShape::Cylinder;
        v.dirty = v.problemsStale = true;
    } else if (s == "door" || s == "window") { // cuts in the +z wall, the one the 3D view looks at
        if (s == "door") brush("door", { -1.0f, 1.0f, 3.25f }, { 1.0f, 2.0f, 1.0f });
        else brush("window", { 1.5f, 2.0f, 3.25f }, { 1.5f, 1.0f, 1.0f });
        v.level.brushes.back().subtract = true;
        v.level.brushes.back().material = "wood";
        v.dirty = v.problemsStale = v.bakedStale = true;
    } else if (s == "bake") {
        bakeLevelMesh();
    } else if (s == "scene") { // G934: Bake into scene (the room stands in the open scene, solid)
        bakeLevelIntoScene();
    } else if (s == "extrude") { // G934: the floor pulled 3 m out past the door (+z), as Shift on its side's square would
        for (size_t i = 0; i < v.level.brushes.size(); ++i)
            if (v.level.brushes[i].name == "floor") {
                v.level.brushes.push_back(extrudeBrushFace(v.level.brushes[i], 2, 1.0f, 3.0f, v.level.grid));
                v.sel = int(v.level.brushes.size()) - 1;
                v.dirty = v.problemsStale = true;
                break;
            }
    } else if (s == "edges") {
        v.solid = false;
    } else if (s == "big") {
        v.big = true;
        v.fit = true;
    } else if (s == "open") { // the roof off, so the 3D view looks into the room
        std::erase_if(v.level.brushes, [](const LevelBrush& b) { return b.name == "roof"; });
        v.dirty = v.problemsStale = true;
    } else if (s == "fix") {
        brush("roof", { 0, 3.75f, 0 }, { 7, 0.5f, 7 });
        v.dirty = v.problemsStale = true;
    } else if (s == "save") {
        saveLevel();
    } else if (s.rfind("entity:", 0) == 0) { // pick entity N (0-based), as a click would
        const int n = khy::toInt(s.c_str() + 7);
        if (n >= 0 && size_t(n) < v.level.entities.size()) {
            v.selEntity = n;
            v.sel = -1;
        }
    } else if (s.rfind("import:", 0) == 0) {
        importLevelMap(s.substr(7));
    } else if (s.rfind("level:", 0) == 0) { // open that level, as the Project panel's Open does (G552 proof: "level:base")
        openLevel(s.substr(6));
        log::get(name())->info("KHY_EDITOR_LEVEL_STEP: opening level '{}'", s.substr(6));
    } else if (s.rfind("pick:", 0) == 0) { // pick the first entity whose class or props hold those letters ("pick:pallet")
        auto lower = [](std::string t) {
            std::transform(t.begin(), t.end(), t.begin(), [](unsigned char c) { return char(std::tolower(c)); });
            return t;
        };
        const std::string want = lower(s.substr(5));
        v.selEntity = -1;
        for (size_t i = 0; i < v.level.entities.size() && v.selEntity < 0; ++i) {
            const LevelEntity& e = v.level.entities[i];
            bool found = lower(e.classname).find(want) != std::string::npos;
            for (const auto& kv : e.props) found = found || lower(kv.second).find(want) != std::string::npos;
            if (found) v.selEntity = int(i);
        }
        if (v.selEntity >= 0) v.sel = -1;
        log::get(name())->info("KHY_EDITOR_LEVEL_STEP: pick '{}': {}", want,
                               v.selEntity >= 0 ? "entity " + std::to_string(v.selEntity) + " (" + v.level.entities[size_t(v.selEntity)].classname + ")" : std::string("none"));
    } else if (s.rfind("move:", 0) == 0) { // move the picked entity by "dx dy dz" metres, as a drag of its handle would
        glm::vec3 d(0.0f);
        std::istringstream in(s.substr(5));
        in >> d.x >> d.y >> d.z;
        if (v.selEntity >= 0 && size_t(v.selEntity) < v.level.entities.size()) {
            LevelEntity& e = v.level.entities[size_t(v.selEntity)];
            e.position += d;
            v.dirty = v.problemsStale = true;
            log::get(name())->info("KHY_EDITOR_LEVEL_STEP: entity {} moved by {} to {}", v.selEntity, pointText(d), pointText(e.position));
        } else {
            log::get(name())->warn("KHY_EDITOR_LEVEL_STEP: move: no entity picked");
        }
    } else if (s != "problems") {
        log::get(name())->warn("KHY_EDITOR_LEVEL_STEP: unknown step '{}' (room, leak, post, door, window, open, fix, problems, save, bake, edges, big, entity:<n>, import:<file>, level:<name>, pick:<words>, move:<dx dy dz>)", s);
    }
}

bool EditorModule::importLevelMap(const std::string& path) {
    LevelViewState& v = levelView();
    std::ifstream f(path, std::ios::binary);
    if (!f) {
        v.note = "Can't open " + path;
        return false;
    }
    std::stringstream ss;
    ss << f.rdbuf();
    Level level;
    std::string why;
    std::vector<std::string> notes;
    if (!importMap(ss.str(), level, &why, &notes)) {
        v.note = "Not imported: " + why;
        log::get(name())->warn("{}", v.note);
        return false;
    }
    v.level = std::move(level);
    v.sel = v.selEntity = -1;
    v.dirty = v.problemsStale = v.fit = true;
    v.note = "Imported " + std::to_string(v.level.brushes.size()) + " brushes and " + std::to_string(v.level.entities.size()) + " entities";
    for (const std::string& n : notes) v.note += "; " + n;
    log::get(name())->info("{}", v.note);
    return true;
}

void EditorModule::openLevel(const std::string& name) {
    LevelViewState& v = levelView();
    v.openRequest = name;
    v.loaded = true; // the request is what opens, not the last name
    if (m_view != Workspace::Scene) openView(Workspace::Scene); // the Level panel lives in the Scene view
    m_showLevel = true;
    v.focusFrames = 3;
}

void EditorModule::levelPanel() {
    LevelViewState& v = levelView();
    if (v.focusFrames > 0 && m_showLevel) {
        --v.focusFrames;
        focusWindow(kLevel);
    }
    if (!m_showLevel) {
        v.visible = false;
        return;
    }
    if (!v.loaded) {
        v.loaded = true;
        const std::string file = levelFile(gameFolderOf(*this, m_app), v.name);
        if (std::string why; std::ifstream(file).good() && !v.level.load(file, &why)) v.note = "Not loaded: " + why;
        v.fit = true;
    }
    levelStep(v);
    const std::string title = std::string(ui::utf8(tb::LayoutDashboard).s) + "  Level" + kLevel;
    if (v.big) {
        const gui::Viewport* vp = gui::mainViewport();
        gui::setNextWindowDockId(0);
        gui::setNextWindowPos(vp->workPos + vp->workSize * 0.03f);
        gui::setNextWindowSize(vp->workSize * 0.94f);
        if (!v.bigFocused) gui::setNextWindowFocus();
        v.bigFocused = true;
    }
    v.visible = gui::begin(title.c_str(), &m_showLevel);
    if (!v.visible) {
        gui::end();
        return;
    }
    const float fs = gui::fontSize();
    Level& level = v.level;
    if (v.problemsStale) {
        v.problems = levelProblems(level);
        v.problemsStale = false;
        v.bakedStale = true;
    }
    if (v.bakedStale && v.solid) { // a blockout bakes in a few milliseconds, so the 3D view keeps up with every edit
        v.baked = bakeLevel(level, &v.bakeReport);
        v.bakedStale = false;
    }
    // Every edit goes through here: the whole level before and after is one undo step (a level is small).
    auto edit = [&](const std::string& label, auto&& change) {
        const Level before = level;
        change();
        const Level after = level;
        v.dirty = v.problemsStale = true;
        m_undo.push({ label, [this, before] { levelView().level = before; levelView().dirty = levelView().problemsStale = true; }, [this, after] { levelView().level = after; levelView().dirty = levelView().problemsStale = true; } });
    };
    // Another level in place of this one. The name goes with the level, in undo and redo too: with the name left behind,
    // Undo and then Save wrote the one level into the other's file (code review R29).
    auto swapLevel = [&](const std::string& label, const std::string& toName, Level to) {
        auto put = [this](const std::string& levelName, const Level& data) {
            LevelViewState& now = levelView();
            now.name = levelName;
            now.level = data;
            now.dirty = data.differsFrom(levelFile(gameFolderOf(*this, m_app), levelName));
            now.problemsStale = now.fit = true;
            now.sel = now.selEntity = -1;
        };
        const std::string fromName = v.name;
        const Level from = level;
        put(toName, to);
        m_undo.pushOpened({ label, [put, fromName, from] { put(fromName, from); }, [put, toName, opened = std::move(to)] { put(toName, opened); } }); // opening is no unsaved change (G602)
    };
    // Opens the game's levels/<n>.level.json; undo brings the level open before back.
    auto openNamed = [&](const std::string& n) {
        std::string why;
        Level read;
        if (read.load(levelFile(gameFolderOf(*this, m_app), n), &why)) {
            swapLevel("Open level " + n, n, std::move(read));
            v.note = "Opened " + n;
        } else {
            v.note = "Not opened: " + why;
        }
    };
    auto startNew = [&] {
        const std::string n = freeLevelName((std::filesystem::path(gameFolderOf(*this, m_app)) / "levels").string(), "new_level");
        swapLevel("New level " + n, n, Level());
        v.note = "New level " + n + ": Save makes levels/" + n + ".level.json";
    };
    // Opening or starting another level with changes in this one asks first; Save would only write the other from then on.
    static constexpr const char* kAskLevel = "Save this level?##levelAsk";
    bool ask = false;
    auto leaveFor = [&](const std::string& n) { // "" a new one
        if (v.dirty) {
            v.leaveFor = n;
            ask = true;
        } else if (n.empty()) {
            startNew();
        } else {
            openNamed(n);
        }
    };
    if (!v.openRequest.empty()) { // a level picked in the Project panel or the scene tree's Open (G549)
        const std::string n = std::move(v.openRequest);
        v.openRequest.clear();
        leaveFor(n);
    }

    // --- toolbar
    gui::setNextItemWidth(fs * 9.0f);
    gui::combo("##tool", &v.tool, kTools, 6);
    ui::tip("What a click in a view places: a shape, the player start or a light.");
    gui::sameLine();
    gui::checkbox("Cut##new", &v.cut); // a checkbox's name sits after its box, as everywhere
    ui::tip("The next shape is a cut: it carves its shape out of the brushes placed before it (a door, a window, a tunnel).");
    int gridIx = 4;
    for (int i = 0; i < 5; ++i)
        if (std::abs(level.grid - kGridSizes[i]) < 1e-4f) gridIx = i;
    ui::sameLineIfFits(fs * 8.5f);
    ui::inlineLabel("Grid");
    gui::setNextItemWidth(fs * 6.0f);
    if (gui::combo("##grid", &gridIx, kGrids, 5)) level.grid = kGridSizes[gridIx];
    ui::tip("Placing and moving snap to this grid.");
    ui::sameLineIfFits(fs * 17.0f);
    ui::inlineLabel("Size");
    gui::setNextItemWidth(fs * 14.0f);
    gui::dragFloat3("##size", &v.size.x, 0.25f, 0.25f, 200.0f, "%.2f");
    ui::tip("The size of the next shape you place.");
    ui::sameLineIfFits(fs * 8.0f);
    ui::inlineLabel("Floor");
    gui::setNextItemWidth(fs * 5.0f);
    gui::dragFloat("##floor", &v.baseY, 0.25f, -100.0f, 100.0f, "%.2f");
    ui::tip("In the top view a new shape stands on this height.");
    ui::sameLineIfFits(fs * 8.0f);
    ui::inlineLabel("Depth");
    gui::setNextItemWidth(fs * 5.0f);
    gui::dragFloat("##depth", &v.depth, 0.25f, -200.0f, 200.0f, "%.2f");
    ui::tip("In the front and side views a new shape is put this far along the view.");

    char nm[64];
    std::snprintf(nm, sizeof nm, "%s", v.name.c_str());
    ui::inlineLabel("Name");
    gui::setNextItemWidth(fs * 9.0f);
    if (gui::inputText("##levelName", nm, sizeof nm)) v.name = nm;
    ui::tip("The level's name: Save writes <game>/levels/<name>.level.json (type a new name to save a copy).");
    ui::sameLineIfFits(fs * 6.0f);
    if (ui::button(tb::FilePlus, "New##level", "Starts an empty level under a name of its own (undo brings the old one back). Asks first when this one has unsaved changes.")) {
        leaveFor("");
    }
    ui::sameLineIfFits(fs * 7.0f);
    // Open: a list of the game's levels to click (Chaos Buddies gap 3: you had to know the name and type it).
    if (ui::button(tb::FolderOpen, "Open##level", "Pick one of the game's levels (<game>/levels/) to open.")) gui::openPopup("openLevel");
    if (gui::beginPopup("openLevel")) {
        const std::filesystem::path folder = std::filesystem::path(gameFolderOf(*this, m_app)) / "levels";
        std::vector<std::string> names;
        std::error_code ec;
        for (std::filesystem::directory_iterator it(folder, ec), end; !ec && it != end; it.increment(ec)) {
            const std::string f = it->path().filename().string();
            const std::string ext = ".level.json";
            if (f.size() > ext.size() && f.compare(f.size() - ext.size(), ext.size(), ext) == 0) names.push_back(f.substr(0, f.size() - ext.size()));
        }
        std::sort(names.begin(), names.end());
        if (names.empty()) gui::textDisabled("No levels yet: draw one and press Save.");
        for (const std::string& n : names)
            if (ui::menuItem(tb::LayoutDashboard, n.c_str(), nullptr, n == v.name, ("Open " + n + ".level.json (undo brings the level open now back).").c_str()))
                leaveFor(n);
        gui::endPopup();
    }
    if (ask) gui::openPopup(kAskLevel);
    if (gui::beginPopupModal(kAskLevel, nullptr, gui::WindowFlags::AlwaysAutoResize)) {
        gui::text("Save the changes to level %s first?", v.name.c_str());
        gui::separator();
        const bool keep = ui::button(tb::DeviceFloppy, "Save##levelAsk", "Writes this level, then goes on.");
        gui::sameLine();
        const bool drop = ui::button(tb::X, "Don't Save##levelAsk", "Goes on without writing it. Undo brings this level back with its changes.");
        gui::sameLine();
        if (ui::button(tb::ArrowBack, "Cancel##levelAsk", "Stays in this level.") || gui::isKeyPressed(khy::Key::Escape, false)) gui::closeCurrentPopup();
        if ((keep && saveLevel()) || drop) {
            gui::closeCurrentPopup();
            if (v.leaveFor.empty()) startNew();
            else openNamed(v.leaveFor);
        }
        gui::endPopup();
    }
    ui::sameLineIfFits(fs * 6.0f);
    gui::beginDisabled(!v.dirty);
    if (ui::button(tb::DeviceFloppy, "Save##level", "Writes the level to <game>/levels/<name>.level.json (Ctrl+S too).")) saveLevel();
    gui::endDisabled();
    ui::sameLineIfFits(fs * 5.0f);
    if (ui::button(tb::LayoutDashboard, "Fit##level", "Zooms the views to the whole level.")) v.fit = true;
    ui::sameLineIfFits(fs * 6.0f);
    if (gui::checkbox("Solid##level", &v.solid)) v.bakedStale = true;
    ui::tip("The 3D view shows the level baked: brushes joined and cuts carved out. Off shows only the edges.");
    ui::sameLineIfFits(fs * 10.0f);
    if (ui::button(tb::Package, "Bake mesh##level", "Joins the brushes, carves the cuts and writes the model to <game>/levels/<name>.obj (one part per material) for a game to load.")) bakeLevelMesh();
    ui::sameLineIfFits(fs * 12.0f);
    if (ui::button(tb::Box, "Bake into scene##level",
                   "Bakes the level (as Bake mesh) and puts it in the open scene where its brushes stand, solid with its exact "
                   "shape: you walk on its floors and through its cut doors in Play. Baking again swaps the scene's copy for the "
                   "new one. One undo step."))
        bakeLevelIntoScene();
    ui::sameLineIfFits(fs * 10.0f);
    gui::checkbox("Snap to pieces##level", &v.snapPieces);
    ui::tip("Moving or resizing a shape also snaps its sides onto the sides of the models placed in the scene and the "
            "props in the level near it (a Synty wall, a kerb), as onto the grid. Shift on a side's square pulls a new "
            "shape out of that side (extrude).");
    ui::sameLineIfFits(fs * 16.0f);
    gui::setNextItemWidth(fs * 16.0f);
    gui::inputTextWithHint("##map", "a TrenchBroom .map file", v.mapPath, sizeof v.mapPath);
    ui::sameLineIfFits(fs * 11.0f);
    if (ui::button(tb::ArrowsJoin, "Import .map##level", "Replaces this level with a TrenchBroom map: each brush becomes the box that holds it.")) {
        const Level before = level;
        if (importLevelMap(v.mapPath)) {
            const Level after = level;
            m_undo.push({ "Import .map", [this, before] { levelView().level = before; levelView().dirty = levelView().problemsStale = true; }, [this, after] { levelView().level = after; levelView().dirty = levelView().problemsStale = true; } });
        }
    }
    if (!v.note.empty()) {
        gui::sameLine();
        gui::textDisabled("%s", v.note.c_str());
    }

    // --- the four views and the side panel
    const glm::vec2 avail = gui::contentRegionAvail();
    const float sideW = std::max(fs * 22.0f, avail.x * 0.28f);
    const float viewsW = avail.x - sideW - gui::style().itemSpacing.x;
    gui::beginChild("##levelviews", glm::vec2(viewsW, 0.0f), gui::ChildFlags::None, gui::WindowFlags::NoScrollbar | gui::WindowFlags::NoScrollWithMouse);
    const glm::vec2 origin = gui::cursorScreenPos();
    const glm::vec2 area = gui::contentRegionAvail();
    const glm::vec2 cell((area.x - 4.0f) * 0.5f, (area.y - 4.0f) * 0.5f);
    static const char* kViewNames[4] = { "Top", "Front", "Side", "3D" };
    gui::DrawList dl = gui::windowDrawList();
    const uint32_t line = ui::colour(ui::Colour::Muted, 0.35f), solid = ui::colour(ui::Colour::Lilac), picked = ui::colour(ui::Colour::Orange), busy = ui::colour(ui::Colour::Bad);
    // Problems that name a brush draw it red.
    std::vector<char> bad(level.brushes.size(), 0);
    for (const LevelProblem& p : v.problems)
        if (p.kind == LevelProblem::Kind::Error && p.brush >= 0 && size_t(p.brush) < bad.size()) bad[size_t(p.brush)] = 1;
    if (v.fit && !level.brushes.empty() && cell.x > 20.0f) {
        v.fit = false;
        glm::vec3 lo(1e9f), hi(-1e9f);
        for (const LevelBrush& b : level.brushes) {
            glm::vec3 k[8];
            corners(b, k);
            for (const glm::vec3& p : k) {
                lo = glm::min(lo, p);
                hi = glm::max(hi, p);
            }
        }
        for (const LevelEntity& e : level.entities) {
            lo = glm::min(lo, e.position);
            hi = glm::max(hi, e.position);
        }
        const glm::vec3 mid = (lo + hi) * 0.5f, ext = glm::max(hi - lo, glm::vec3(1.0f));
        const glm::vec2 us[3] = { { ext.x, ext.z }, { ext.x, ext.y }, { ext.z, ext.y } };
        const glm::vec2 cs[3] = { { mid.x, mid.z }, { mid.x, -mid.y }, { mid.z, -mid.y } };
        for (int i = 0; i < 3; ++i) {
            v.cam[i].ppm = std::clamp(std::min(cell.x / us[i].x, cell.y / us[i].y) * 0.8f, 4.0f, 400.0f);
            v.cam[i].centre = cs[i];
        }
    }
    // Entities with a `model` value draw that model (the outlines are worked out once per turn and size).
    auto* levelScripts = m_app ? m_app->getModule<ScriptModule>() : nullptr;
    const AssetCatalog* catalog = levelScripts ? levelScripts->catalogIfReady() : nullptr;
    const std::string levelGame = gameFolderOf(*this, m_app);
    // Worked out again when a click in one view adds or removes an entity before the next view draws (it read past the end).
    std::vector<PropShape*> shapeOf;
    auto lookShapes = [&] {
        shapeOf.assign(level.entities.size(), nullptr);
        for (size_t i = 0; i < level.entities.size(); ++i) {
            const auto m = level.entities[i].props.find("model");
            if (m == level.entities[i].props.end() || m->second.empty()) continue;
            std::string why;
            shapeOf[i] = const_cast<PropShape*>(propShape(m->second, levelGame, catalog, &why));
        }
    };
    lookShapes();
    const std::vector<LevelBrush> placed = instanceBrushes(level, levelGame);
    // G934: the boxes a shape snaps onto: the scene's models near it (not this level's own baked copy) and the level's
    // prop entities, each the box around it in the world.
    auto pieceBoxes = [&](const LevelBrush& b) {
        std::vector<LevelSnapBox> out;
        glm::vec3 blo, bhi;
        brushBounds(b, blo, bhi);
        const glm::vec3 pad(3.0f);
        auto nearIt = [&](const glm::vec3& lo, const glm::vec3& hi) { return glm::all(glm::lessThanEqual(lo, bhi + pad)) && glm::all(glm::greaterThanEqual(hi, blo - pad)); };
        if (auto* models = m_app ? m_app->getModule<ModelModule>() : nullptr)
            for (const ModelModule::InstanceId inst : models->instanceIds()) {
                LevelSnapBox box;
                if (!models->instanceVisible(inst) || !models->instanceBounds(inst, box.lo, box.hi) || !nearIt(box.lo, box.hi)) continue;
                if (levelScripts && levelScripts->assetOf(inst).rfind("levels/", 0) == 0) continue; // a level baked into the scene
                out.push_back(box);
            }
        for (size_t i = 0; i < level.entities.size() && i < shapeOf.size(); ++i) {
            PropShape* shape = shapeOf[i];
            if (!shape) continue;
            if (!shape->boxed) {
                shape->lo = glm::vec3(1e30f);
                shape->hi = glm::vec3(-1e30f);
                for (const glm::vec3& p : shape->points) {
                    shape->lo = glm::min(shape->lo, p);
                    shape->hi = glm::max(shape->hi, p);
                }
                shape->boxed = true;
            }
            const LevelEntity& e = level.entities[i];
            const float sc = entityScale(e), rad = e.yaw * 0.017453292f, cs = std::cos(rad), sn = std::sin(rad);
            LevelSnapBox box{ glm::vec3(1e30f), glm::vec3(-1e30f) };
            for (int k = 0; k < 8; ++k) {
                const glm::vec3 l = glm::vec3((k & 1) ? shape->hi.x : shape->lo.x, (k & 2) ? shape->hi.y : shape->lo.y, (k & 4) ? shape->hi.z : shape->lo.z) * sc;
                const glm::vec3 w = e.position + glm::vec3(l.x * cs + l.z * sn, l.y, -l.x * sn + l.z * cs);
                box.lo = glm::min(box.lo, w);
                box.hi = glm::max(box.hi, w);
            }
            if (nearIt(box.lo, box.hi)) out.push_back(box);
        }
        return out;
    };
    const float pieceReach = std::max(0.05f, level.grid > 0.0f ? level.grid * 0.4f : 0.2f); // m: within this a side snaps onto a piece
    // G934-a: the scene's models drawn in the flat views (their boxes), so a shape can be pulled up to a Synty wall that is seen.
    // Not this level's own baked copy, nor anything huge (a sky dome, a ground to the horizon).
    std::vector<LevelSnapBox> sceneBoxes;
    if (auto* models = m_app ? m_app->getModule<ModelModule>() : nullptr)
        for (const ModelModule::InstanceId inst : models->instanceIds()) {
            LevelSnapBox box;
            if (!models->instanceVisible(inst) || !models->instanceBounds(inst, box.lo, box.hi)) continue;
            if (levelScripts && levelScripts->assetOf(inst).rfind("levels/", 0) == 0) continue;
            const glm::vec3 size = box.hi - box.lo;
            if (!(size.x < 200.0f && size.y < 200.0f && size.z < 200.0f) || sceneBoxes.size() >= 4000) continue;
            sceneBoxes.push_back(box);
        }
    for (int vi = 0; vi < 4; ++vi) {
        if (shapeOf.size() != level.entities.size()) lookShapes();
        Canvas c;
        c.view = vi;
        c.min = glm::vec2(origin.x + float(vi % 2) * (cell.x + 4.0f), origin.y + float(vi / 2) * (cell.y + 4.0f));
        c.max = glm::vec2(c.min.x + cell.x, c.min.y + cell.y);
        if (vi < 3) {
            c.centre = v.cam[vi].centre;
            c.ppm = v.cam[vi].ppm;
        } else {
            c.centre = { 0.0f, 0.0f };
            c.ppm = v.cam[0].ppm * 0.6f;
            if (v.big) c.ppm = v.cam[0].ppm * 0.7f;
            if (!level.brushes.empty()) { // the corner view looks at the middle of the level
                glm::vec3 lo(1e9f), hi(-1e9f);
                for (const LevelBrush& b : level.brushes) {
                    lo = glm::min(lo, b.position - b.size * 0.5f);
                    hi = glm::max(hi, b.position + b.size * 0.5f);
                }
                const glm::vec3 m = (lo + hi) * 0.5f;
                c.centre = { (m.x - m.z) * 0.866f, -m.y + (m.x + m.z) * 0.5f };
            }
        }
        gui::setCursorScreenPos(c.min);
        gui::pushId(vi);
        gui::invisibleButton("##canvas", glm::vec2(cell.x, cell.y), gui::ButtonFlags::MouseButtonLeft | gui::ButtonFlags::MouseButtonRight | gui::ButtonFlags::MouseButtonMiddle);
        const bool hovered = gui::isItemHovered();
        // A model dragged from the Assets view and let go here: a `prop` entity that draws it, where it was let go.
        if (vi < 3 && gui::beginDragDropTarget()) {
            gui::Payload pl;
            if (gui::acceptDragDropPayload("KHY_ASSET", pl) && pl.data && pl.size > 0) {
                const std::string asset = levelModelName(std::string(static_cast<const char*>(pl.data), size_t(pl.size)), catalog);
                const glm::vec2 w = c.toWorld(gui::mousePos());
                glm::vec3 at = vi == 0 ? glm::vec3(w.x, v.baseY, w.y) : vi == 1 ? glm::vec3(w.x, w.y, v.depth) : glm::vec3(v.depth, w.y, w.x);
                at = snapToGrid(at, level.grid);
                if (vi == 0) at.y = v.baseY;
                edit("Place " + asset, [&] {
                    LevelEntity ent;
                    ent.classname = "prop";
                    ent.position = at;
                    ent.props["model"] = asset;
                    level.entities.push_back(ent);
                    v.selEntity = int(level.entities.size()) - 1;
                    v.sel = -1;
                });
                lookShapes(); // this view draws the new entity below (R33: with the first one it read past an empty list)
                v.note = "Placed " + asset + " as a prop entity (its model value; scripts read it with blockout.read)";
            }
            gui::endDragDropTarget();
        }
        gui::popId();
        dl.pushClipRect(c.min, c.max, true);
        dl.addRectFilled(c.min, c.max, ui::colour(ui::Colour::Night, 0.9f));
        // grid lines of an orthographic view
        if (vi < 3) {
            const float g = level.grid > 0.0f ? level.grid : 1.0f;
            const float step = g * c.ppm < 6.0f ? g * std::ceil(6.0f / (g * c.ppm)) : g;
            const glm::vec2 lo = c.toWorld(c.min), hi = c.toWorld(c.max);
            const float x0 = std::min(lo.x, hi.x), x1 = std::max(lo.x, hi.x), y0 = std::min(lo.y, hi.y), y1 = std::max(lo.y, hi.y);
            for (const float x : khy::steps<float>(std::floor(x0 / step) * step, x1, step)) {
                glm::vec3 a = vi == 2 ? glm::vec3(0, 0, x) : glm::vec3(x, 0, 0);
                const glm::vec2 sa = vi == 0 ? c.toScreen({ x, 0, y0 }) : c.toScreen(vi == 1 ? glm::vec3(x, y0, 0) : glm::vec3(0, y0, x));
                (void)a;
                const glm::vec2 sb = vi == 0 ? c.toScreen({ x, 0, y1 }) : c.toScreen(vi == 1 ? glm::vec3(x, y1, 0) : glm::vec3(0, y1, x));
                dl.addLine(sa, sb, std::abs(x) < 1e-4f ? ui::colour(ui::Colour::Muted, 0.7f) : line);
            }
            for (const float y : khy::steps<float>(std::floor(y0 / step) * step, y1, step)) {
                const glm::vec2 sa = vi == 0 ? c.toScreen({ x0, 0, y }) : c.toScreen(vi == 1 ? glm::vec3(x0, y, 0) : glm::vec3(0, y, x0));
                const glm::vec2 sb = vi == 0 ? c.toScreen({ x1, 0, y }) : c.toScreen(vi == 1 ? glm::vec3(x1, y, 0) : glm::vec3(0, y, x1));
                dl.addLine(sa, sb, std::abs(y) < 1e-4f ? ui::colour(ui::Colour::Muted, 0.7f) : line);
            }
        }
        // the 3D view: the baked solid, far faces first, shaded by a light from above
        if (vi == 3 && v.solid) {
            struct Tri { glm::vec2 a, b, c; float depth; uint32_t colour; };
            std::vector<Tri> tris;
            const glm::vec3 eye = glm::normalize(glm::vec3(1.0f)), sun = glm::normalize(glm::vec3(0.35f, 1.0f, 0.6f));
            for (const ModelMesh& mesh : v.baked.meshes) {
                const glm::vec3 base = mesh.material < v.baked.materials.size() ? v.baked.materials[mesh.material].baseColor : glm::vec3(0.72f);
                for (size_t t = 0; t + 2 < mesh.indices.size(); t += 3) {
                    const ModelVertex& a = mesh.vertices[mesh.indices[t]];
                    if (glm::dot(a.normal, eye) <= 0.0f) continue; // facing away
                    const ModelVertex& b = mesh.vertices[mesh.indices[t + 1]];
                    const ModelVertex& cc = mesh.vertices[mesh.indices[t + 2]];
                    const glm::vec3 lit = base * (0.42f + 0.58f * std::max(glm::dot(a.normal, sun), 0.0f));
                    const uint32_t col = 0xFF000000u | (uint32_t(std::clamp(lit.z, 0.0f, 1.0f) * 255.0f) << 16) | (uint32_t(std::clamp(lit.y, 0.0f, 1.0f) * 255.0f) << 8) | uint32_t(std::clamp(lit.x, 0.0f, 1.0f) * 255.0f);
                    tris.push_back({ c.toScreen(a.position), c.toScreen(b.position), c.toScreen(cc.position), glm::dot(a.position + b.position + cc.position, eye), col });
                }
            }
            std::sort(tris.begin(), tris.end(), [](const Tri& x, const Tri& y) { return x.depth < y.depth; });
            for (const Tri& t : tris) dl.addTriangleFilled(t.a, t.b, t.c, t.colour);
        }
        // the scene's models (G934-a): dim boxes under the shapes
        if (vi < 3) {
            const uint32_t fill = ui::colour(ui::Colour::Mist, 0.10f), edge = ui::colour(ui::Colour::Mist, 0.45f);
            for (const LevelSnapBox& box : sceneBoxes) {
                const glm::vec2 a = c.toScreen(box.lo), b = c.toScreen(box.hi);
                const glm::vec2 lo = glm::min(a, b), hi = glm::max(a, b);
                if (hi.x < c.min.x || lo.x > c.max.x || hi.y < c.min.y || lo.y > c.max.y) continue;
                dl.addRectFilled(lo, hi, fill);
                dl.addRect(lo, hi, edge, 0.0f, 1.0f);
            }
        }
        // brushes: their 12 edges (a round post in the top view is a circle); cuts in their own colour
        const uint32_t cutColour = ui::colour(ui::Colour::Cyan);
        for (size_t i = 0; i < level.brushes.size(); ++i) {
            const LevelBrush& b = level.brushes[i];
            const uint32_t col = i < bad.size() && bad[i] ? busy : int(i) == v.sel ? picked : b.subtract ? cutColour : solid;
            const float w = int(i) == v.sel ? 2.5f : vi == 3 && v.solid ? 1.0f : 1.5f;
            if (vi == 0 && b.shape == LevelShape::Cylinder) {
                const glm::vec2 ctr = c.toScreen(b.position);
                const glm::vec2 rad(b.size.x * 0.5f * c.ppm, b.size.z * 0.5f * c.ppm);
                dl.addEllipse(ctr, rad, col, 0.0f, 32, w);
                continue;
            }
            glm::vec3 k[8];
            corners(b, k);
            for (int a = 0; a < 8; ++a)
                for (int bit : { 1, 2, 4 })
                    if (!(a & bit)) dl.addLine(c.toScreen(k[a]), c.toScreen(k[a | bit]), col, w);
        }
        // what instances place (a base level placed per team): thin and dim, picked and moved by their entity
        for (const LevelBrush& b : placed) {
            const uint32_t col = ui::colour(b.subtract ? ui::Colour::Info : ui::Colour::Mist, 0.55f);
            glm::vec3 k[8];
            corners(b, k);
            for (int a = 0; a < 8; ++a)
                for (int bit : { 1, 2, 4 })
                    if (!(a & bit)) dl.addLine(c.toScreen(k[a]), c.toScreen(k[a | bit]), col, 1.0f);
        }
        if (vi < 3 && v.sel >= 0 && size_t(v.sel) < level.brushes.size()) { // the picked brush's face handles
            int axes[2];
            viewAxes(vi, axes);
            for (int a : axes)
                for (int sd = 0; sd < 2; ++sd) {
                    const glm::vec2 hp = c.toScreen(handlePoint(level.brushes[size_t(v.sel)], a, sd));
                    const bool active = v.handle == a * 2 + sd;
                    dl.addRectFilled(glm::vec2(hp.x - 4.0f, hp.y - 4.0f), glm::vec2(hp.x + 4.0f, hp.y + 4.0f), active ? picked : ui::colour(ui::Colour::Mist));
                }
        }
        for (size_t i = 0; i < level.entities.size(); ++i) {
            const LevelEntity& e = level.entities[i];
            const glm::vec2 p = c.toScreen(e.position);
            const bool sel = int(i) == v.selEntity;
            const uint32_t col = sel ? picked : ui::colour(ui::Colour::Good);
            if (shapeOf[i]) { // the model, seen from this side
                const std::vector<glm::vec2>& outline = *propOutline(*shapeOf[i], e, c);
                const glm::vec2 at = c.plane(e.position);
                std::vector<glm::vec2> pts;
                pts.reserve(outline.size());
                for (const glm::vec2& o : outline) pts.push_back(c.planeToScreen(at + o));
                if (pts.size() >= 3) {
                    dl.addConvexPolyFilled(pts.data(), int(pts.size()), sel ? ui::colour(ui::Colour::Orange, 0.30f) : ui::colour(ui::Colour::Good, 0.18f));
                    dl.addPolyline(pts.data(), int(pts.size()), col, sel ? 2.0f : 1.2f, gui::DrawFlags::Closed);
                }
            }
            // A second point (a fence_line's `to`): a line to it, and a square to drag on the picked one.
            for (const auto& [key, value] : e.props) {
                glm::vec3 to;
                if (!isPointProp(key) || !parsePoint(value, to)) continue;
                const glm::vec2 q = c.toScreen(to);
                dl.addLine(p, q, col, sel ? 2.0f : 1.2f);
                if (sel && vi < 3) {
                    const bool active = v.dragPoint == key;
                    dl.addRectFilled(glm::vec2(q.x - 4.5f, q.y - 4.5f), glm::vec2(q.x + 4.5f, q.y + 4.5f), active ? picked : ui::colour(ui::Colour::Mist));
                    dl.addText(glm::vec2(q.x + 7.0f, q.y - 8.0f), col, key.c_str());
                }
            }
            dl.addCircleFilled(p, 5.0f, col);
            const auto m = e.props.find("model");
            const std::string label = e.classname == "info_player_start" ? std::string("start")
                                      : m != e.props.end() && !m->second.empty() ? e.classname + ": " + m->second
                                                                                 : e.classname;
            dl.addText(glm::vec2(p.x + 7.0f, p.y - 8.0f), col, label.c_str());
        }
        dl.addText(glm::vec2(c.min.x + 6.0f, c.min.y + 4.0f), ui::colour(ui::Colour::Mist), kViewNames[vi]);
        dl.popClipRect();
        dl.addRect(c.min, c.max, ui::colour(ui::Colour::Slate), 0.0f, 1.0f);
        if (vi == 3 || !hovered) continue;
        // --- mouse in an orthographic view
        LevelViewState::Cam& cam = v.cam[vi];
        if (gui::mouseWheel() != 0.0f) { // zoom on the mouse: the spot under it stays under it (Chaos Buddies gap 6)
            const glm::vec2 under = c.toWorld(gui::mousePos());
            const float before = cam.ppm;
            cam.ppm = std::clamp(cam.ppm * std::pow(1.15f, gui::mouseWheel()), 4.0f, 400.0f);
            cam.centre = under + (cam.centre - under) * (before / cam.ppm);
        }
        if (gui::isMouseDragging(khy::MouseButton::Middle)) {
            cam.centre -= glm::vec2(gui::mouseDelta().x, gui::mouseDelta().y) / cam.ppm;
        }
        const glm::vec2 w = c.toWorld(gui::mousePos());
        auto worldAt = [&](float third) { // the point in the world the mouse means, with `third` along the view
            return vi == 0 ? glm::vec3(w.x, third, w.y) : vi == 1 ? glm::vec3(w.x, w.y, third) : glm::vec3(third, w.y, w.x);
        };
        // The smallest shape under the mouse (as seen in this view): a box on a big floor, a thin wall beside it, not the
        // floor (Chaos Buddies gap 4: the last shape that held the point was the 120 m field under everything).
        auto hit = [&]() {
            int best = -1;
            float bestArea = 0.0f;
            for (int i = int(level.brushes.size()) - 1; i >= 0; --i) {
                const LevelBrush& b = level.brushes[size_t(i)];
                const glm::vec3 p = vi == 0 ? glm::vec3(w.x, b.position.y, w.y) : vi == 1 ? glm::vec3(w.x, w.y, b.position.z) : glm::vec3(b.position.x, w.y, w.x);
                LevelBrush box = b;
                box.shape = LevelShape::Box;
                if (!brushContains(box, p)) continue;
                const float areaHere = vi == 0 ? b.size.x * b.size.z : vi == 1 ? b.size.x * b.size.y : b.size.z * b.size.y;
                if (best < 0 || areaHere < bestArea) {
                    best = i;
                    bestArea = areaHere;
                }
            }
            return best;
        };
        auto hitEntity = [&]() {
            for (int i = int(level.entities.size()) - 1; i >= 0; --i) {
                const glm::vec2 p = c.toScreen(level.entities[size_t(i)].position);
                if (std::abs(p.x - gui::mousePos().x) < 8.0f && std::abs(p.y - gui::mousePos().y) < 8.0f) return i;
            }
            // Inside a model's outline: the smallest one under the mouse (a skip in front of the office).
            int best = -1;
            float bestArea = 0.0f;
            const glm::vec2 mouse = gui::mousePos();
            for (int i = int(level.entities.size()) - 1; i >= 0; --i) {
                if (!shapeOf[size_t(i)]) continue;
                const LevelEntity& e = level.entities[size_t(i)];
                const std::vector<glm::vec2>& outline = *propOutline(*shapeOf[size_t(i)], e, c);
                const glm::vec2 at = c.plane(e.position);
                const glm::vec2 local((mouse.x - c.planeToScreen(at).x) / c.ppm, (mouse.y - c.planeToScreen(at).y) / c.ppm);
                if (!insideOutline(outline, local)) continue;
                float areaHere = 0.0f;
                for (size_t k = 0; k < outline.size(); ++k) {
                    const glm::vec2 a = outline[k], b = outline[(k + 1) % outline.size()];
                    areaHere += a.x * b.y - b.x * a.y;
                }
                areaHere = std::abs(areaHere) * 0.5f;
                if (best < 0 || areaHere < bestArea) {
                    best = i;
                    bestArea = areaHere;
                }
            }
            return best;
        };
        // The picked entity's point values: which one is under the mouse ("" none).
        auto hitPoint = [&]() -> std::string {
            if (v.selEntity < 0 || size_t(v.selEntity) >= level.entities.size()) return {};
            for (const auto& [key, value] : level.entities[size_t(v.selEntity)].props) {
                glm::vec3 to;
                if (!isPointProp(key) || !parsePoint(value, to)) continue;
                const glm::vec2 q = c.toScreen(to);
                if (std::abs(q.x - gui::mousePos().x) < 7.0f && std::abs(q.y - gui::mousePos().y) < 7.0f) return key;
            }
            return {};
        };
        auto hitHandle = [&]() {
            if (v.sel < 0 || size_t(v.sel) >= level.brushes.size()) return -1;
            int axes[2];
            viewAxes(vi, axes);
            for (int a : axes)
                for (int sd = 0; sd < 2; ++sd) {
                    const glm::vec2 hp = c.toScreen(handlePoint(level.brushes[size_t(v.sel)], a, sd));
                    if (std::abs(hp.x - gui::mousePos().x) < 7.0f && std::abs(hp.y - gui::mousePos().y) < 7.0f) return a * 2 + sd;
                }
            return -1;
        };
        if (gui::isMouseClicked(khy::MouseButton::Left) && !hitPoint().empty()) {
            v.dragPoint = hitPoint();
            v.dragging = v.dragEntity = v.handle = -1;
            v.dragBefore = level;
            v.dragChanged = false;
        } else if (gui::isMouseClicked(khy::MouseButton::Left) && hitHandle() >= 0) {
            v.handle = hitHandle();
            v.dragging = -1;
            v.dragBefore = level;
            v.dragChanged = false;
            v.extrudeFrom = gui::keyShift() ? v.sel : -1; // G934: Shift pulls a new shape out of the side
            v.extruded = -1;
        } else if (gui::isMouseClicked(khy::MouseButton::Left)) {
            // Ctrl+click always places, on top of the shape under the mouse in the Top view (a box on the floor).
            const bool place = gui::keyCtrl();
            const int under = place && vi == 0 ? hit() : -1;
            const int e = place ? -1 : hitEntity(), b = place || e >= 0 ? -1 : hit();
            if (e >= 0 || b >= 0) {
                v.dragBefore = level;
                v.dragChanged = false;
                v.selEntity = e;
                v.sel = b;
                v.dragging = b;
                v.dragEntity = e;
                // G934-b: grabbed off its centre, it keeps that offset (its centre jumped to the mouse: z 0 -> -1).
                const glm::vec3 centre = e >= 0 ? level.entities[size_t(e)].position : level.brushes[size_t(b)].position;
                v.grabOffset = centre - worldAt(0.0f);
            } else if (v.tool >= 4) { // an entity
                edit("Place entity", [&] {
                    LevelEntity ent;
                    ent.classname = v.tool == 4 ? "info_player_start" : "light";
                    glm::vec3 at = worldAt(vi == 0 ? v.baseY + 0.0f : v.depth);
                    if (vi == 0) at.y = v.baseY;
                    ent.position = snapToGrid(at, level.grid);
                    level.entities.push_back(ent);
                    v.selEntity = int(level.entities.size()) - 1;
                    v.sel = -1;
                });
            } else {
                edit("Place brush", [&] {
                    glm::vec3 at = worldAt(vi == 0 ? 0.0f : v.depth);
                    at = snapToGrid(at, level.grid);
                    if (vi == 0) at.y = v.baseY + v.size.y * 0.5f;
                    if (under >= 0 && size_t(under) < level.brushes.size()) { // on top of it
                        const LevelBrush& base = level.brushes[size_t(under)];
                        at.y = base.position.y + base.size.y * 0.5f + v.size.y * 0.5f;
                    }
                    level.brushes.push_back(defaultBrush(v, at));
                    v.sel = int(level.brushes.size()) - 1;
                    v.selEntity = -1;
                });
            }
        }
        if (v.handle >= 0 && gui::isMouseDragging(khy::MouseButton::Left, 1.0f) && v.sel >= 0 && size_t(v.sel) < level.brushes.size()) {
            // Pull one face: the opposite face stays where it is, the size snaps to the grid.
            LevelBrush& b = level.brushes[size_t(v.sel)];
            const int axis = v.handle / 2;
            const float sign = (v.handle & 1) ? 1.0f : -1.0f;
            const glm::vec3 m = worldAt(vi == 0 ? b.position.y : vi == 1 ? b.position.z : b.position.x);
            const float t = glm::dot(m - b.position, axisDir(b, axis)) * sign; // how far out the mouse is on that side
            if (v.extrudeFrom == v.sel) {
                // G934 extrude: a new shape from that side, as deep as the mouse is past it (made at the first step out).
                const float out = t - b.size[axis] * 0.5f;
                const float step = level.grid > 0.0f ? level.grid : 0.25f;
                if (v.extruded < 0 && out >= step * 0.5f) {
                    level.brushes.push_back(extrudeBrushFace(b, axis, sign, out, level.grid));
                    v.extruded = int(level.brushes.size()) - 1;
                    v.dirty = v.problemsStale = v.dragChanged = true;
                } else if (v.extruded >= 0 && size_t(v.extruded) < level.brushes.size()) {
                    const LevelBrush made = extrudeBrushFace(b, axis, sign, out, level.grid);
                    LevelBrush& e = level.brushes[size_t(v.extruded)];
                    if (made.size != e.size || made.position != e.position) {
                        e.size = made.size;
                        e.position = made.position;
                        v.dirty = v.problemsStale = v.dragChanged = true;
                    }
                }
            } else {
                // Onto a piece's side when one is within reach (a turned shape only along its own square axes).
                bool onPiece = false;
                float reachTo = t;
                const glm::vec3 dir = axisDir(b, axis) * sign;
                const int wa = std::abs(dir.x) > 0.999f ? 0 : std::abs(dir.y) > 0.999f ? 1 : std::abs(dir.z) > 0.999f ? 2 : -1;
                if (v.snapPieces && wa >= 0) {
                    std::vector<float> reaches;
                    const std::vector<LevelSnapBox> near = pieceBoxes(b);
                    for (const LevelSnapBox& box : near)
                        for (float edge : { box.lo[wa], box.hi[wa] }) reaches.push_back((edge - b.position[wa]) * dir[wa]);
                    reachTo = snapToEdges(t, reaches, pieceReach, &onPiece);
                    v.snapNear = int(near.size());
                    for (float r : reaches)
                        if (v.snapGap <= 0.0f || std::abs(r - t) < v.snapGap) v.snapGap = std::abs(r - t);
                }
                const float minSize = level.grid > 0.0f ? level.grid : 0.25f;
                if (onPiece ? resizeBrushFaceTo(b, axis, sign, reachTo, minSize) : resizeBrushFace(b, axis, sign, t, level.grid))
                    v.dirty = v.problemsStale = v.dragChanged = true;
            }
        } else if (!v.dragPoint.empty() && gui::isMouseDragging(khy::MouseButton::Left, 1.0f) && v.selEntity >= 0 && size_t(v.selEntity) < level.entities.size()) {
            // Pull a second point (a fence's end): the two coordinates this view shows, snapped; the third stays.
            LevelEntity& e = level.entities[size_t(v.selEntity)];
            glm::vec3 to;
            if (parsePoint(e.props[v.dragPoint], to)) {
                const glm::vec3 g = snapToGrid(worldAt(0.0f), level.grid);
                glm::vec3 np = to;
                if (vi == 0) { np.x = g.x; np.z = g.z; }
                else if (vi == 1) { np.x = g.x; np.y = g.y; }
                else { np.z = g.z; np.y = g.y; }
                if (np != to) {
                    e.props[v.dragPoint] = pointText(np);
                    v.dirty = v.problemsStale = v.dragChanged = true;
                }
            }
        } else if (v.dragEntity >= 0 && gui::isMouseDragging(khy::MouseButton::Left, 3.0f) && size_t(v.dragEntity) < level.entities.size()) {
            LevelEntity& e = level.entities[size_t(v.dragEntity)];
            glm::vec3 np = e.position;
            const glm::vec3 g = snapToGrid(worldAt(0.0f) + v.grabOffset, level.grid);
            if (vi == 0) { np.x = g.x; np.z = g.z; }
            else if (vi == 1) { np.x = g.x; np.y = g.y; }
            else { np.z = g.z; np.y = g.y; }
            if (np != e.position) {
                // Its second points move with it (a whole fence line moves, not only its start).
                const glm::vec3 d = np - e.position;
                for (auto& [key, value] : e.props) {
                    glm::vec3 to;
                    if (isPointProp(key) && parsePoint(value, to)) value = pointText(to + d);
                }
                e.position = np;
                v.dirty = v.problemsStale = v.dragChanged = true;
            }
        } else if (v.dragging >= 0 && gui::isMouseDragging(khy::MouseButton::Left, 3.0f) && size_t(v.dragging) < level.brushes.size()) {
            LevelBrush& b = level.brushes[size_t(v.dragging)];
            glm::vec3 np = b.position;
            const glm::vec3 g = snapToGrid(worldAt(0.0f) + v.grabOffset, level.grid);
            if (vi == 0) { np.x = g.x; np.z = g.z; }
            else if (vi == 1) { np.x = g.x; np.y = g.y; }
            else { np.z = g.z; np.y = g.y; }
            if (v.snapPieces) { // G934: a side onto a nearby piece's side, on the two axes this view moves
                LevelBrush at = b;
                at.position = np;
                const glm::bvec3 axes(vi != 2, vi != 0, vi != 1);
                const std::vector<LevelSnapBox> near = pieceBoxes(at);
                const glm::vec3 snapped = snapBrushToBoxes(at, near, pieceReach, axes);
                np += snapped;
                v.snapNear = int(near.size());
                if (snapped != glm::vec3(0.0f)) v.snapGap = glm::length(snapped);
            }
            if (np != b.position) {
                b.position = np;
                v.dirty = v.problemsStale = v.dragChanged = true;
            }
        }
        if (gui::isMouseClicked(khy::MouseButton::Right)) {
            const int e = hitEntity(), b = e < 0 ? hit() : -1;
            if (b >= 0) edit("Delete brush", [&] { level.brushes.erase(level.brushes.begin() + b); v.sel = -1; });
            else if (e >= 0) edit("Delete entity", [&] { level.entities.erase(level.entities.begin() + e); v.selEntity = -1; });
        }
    }
    if (gui::isMouseReleased(khy::MouseButton::Left)) {
        if (v.snapNear >= 0) // G934: what Snap to pieces had to work with, for a drag that did not stick to a piece
            log::get(name())->info("level snap: {} piece(s) within 3 m of the shape, the nearest side {:.3f} m from it (reach {:.2f} m, {} scene models)",
                                   v.snapNear, v.snapGap, pieceReach, sceneBoxes.size());
        v.snapNear = -1;
        v.snapGap = 0.0f;
        if (v.dragChanged) { // the whole drag is one undo step
            const Level before = v.dragBefore, after = level;
            m_undo.push({ !v.dragPoint.empty() ? "Move " + v.dragPoint + " point" : v.extruded >= 0 ? "Extrude face" : v.handle >= 0 ? "Resize brush" : v.dragEntity >= 0 ? "Move entity" : "Move brush", [this, before] { levelView().level = before; levelView().dirty = levelView().problemsStale = true; },
                          [this, after] { levelView().level = after; levelView().dirty = levelView().problemsStale = true; } });
        }
        v.dragChanged = false;
        v.dragging = -1;
        v.dragEntity = -1;
        v.dragPoint.clear();
        v.handle = -1;
        if (v.extruded >= 0) v.sel = v.extruded; // the new shape is the picked one, to pull on
        v.extrudeFrom = v.extruded = -1;
    }
    gui::endChild();
    gui::sameLine();

    // --- the side: the problems first (the only thing that needs action), then the picked brush
    gui::beginChild("##levelside", glm::vec2(0.0f, 0.0f));
    // Problems as wrapped messages (docs/editor-ui-guidelines.md rule 7): a long one is never cut at the edge.
    int errors = 0, warnings = 0;
    for (const LevelProblem& p : v.problems) (p.kind == LevelProblem::Kind::Error ? errors : p.kind == LevelProblem::Kind::Warning ? warnings : errors) += (p.kind == LevelProblem::Kind::Info ? 0 : 1);
    char summary[48];
    std::snprintf(summary, sizeof summary, "%d %s, %d %s", errors, errors == 1 ? "error" : "errors", warnings, warnings == 1 ? "warning" : "warnings");
    if (ui::section(tb::AlertTriangle, "Problems", !v.problems.empty(), "What the level check found: leaks, a missing player start, things off the grid. Click one to pick it.",
                    v.problems.empty() ? "none" : summary)) {
        if (v.problems.empty()) ui::message(ui::Colour::Good, "None: the level is closed and has a player start.");
        for (size_t i = 0; i < v.problems.size(); ++i) {
            const LevelProblem& p = v.problems[i];
            const ui::Colour col = p.kind == LevelProblem::Kind::Error ? ui::Colour::Bad : p.kind == LevelProblem::Kind::Warning ? ui::Colour::Warn : ui::Colour::Info;
            gui::pushId(int(i));
            const bool canGo = p.brush >= 0 || p.entity >= 0;
            if (ui::message(col, p.text.c_str(), canGo)) {
                v.sel = p.brush;
                v.selEntity = p.brush < 0 ? p.entity : -1;
            }
            if (canGo) ui::tip("Pick the shape this problem is about.");
            gui::popId();
        }
        ui::endSection();
    }
    // Joint types (khy/JointLibrary.h): the game's list of nails, screws, plaster..., editable here, saved to joints.json.
    if (auto* scripts = m_app ? m_app->getModule<ScriptModule>() : nullptr;
        scripts && ui::section(tb::ArrowsJoin, "Joint types", false, "The ways two pieces of a structure are tied (nail, screw, bracket, rebar, plaster, glue, mortar): strength, undo motion and tool. Saved to the game's joints.json.", "")) {
        static std::string jointNote;
        if (drawJointTypes(scripts->jointTypes(), (std::filesystem::path(gameFolderOf(*this, m_app)) / "joints.json").string(), jointNote))
            if (auto* breakables = scripts->rigidBreakables()) breakables->rigid().jointTypesChanged();
        ui::endSection();
    }
    if (v.sel >= 0 && size_t(v.sel) < level.brushes.size()) {
        LevelBrush b = level.brushes[size_t(v.sel)];
        bool changed = false;
        ui::heading(tb::LayoutDashboard, b.name.empty() ? "brush" : b.name.c_str());
        char text[96];
        std::snprintf(text, sizeof text, "%s", b.name.c_str());
        if (ui::beginProps("##brushProps")) {
            ui::prop("Name", "What the brush is called in the level.");
            if (gui::inputText("##bname", text, sizeof text)) {
                b.name = text;
                changed = true;
            }
            int shape = int(b.shape);
            ui::prop("Shape", "Box, wedge, cylinder or stairs.");
            if (gui::combo("##bshape", &shape, "box\0wedge\0cylinder\0stairs\0")) {
                b.shape = LevelShape(shape);
                changed = true;
            }
            ui::prop("Cut", "A cut carves its shape out of the brushes above it in the list (placed before it) instead of adding.");
            changed |= gui::checkbox("##bcut", &b.subtract);
            ui::prop("Position", "The centre, in metres.");
            changed |= gui::dragFloat3("##bpos", &b.position.x, 0.05f);
            ui::prop("Size", "Width, height and depth in metres.");
            changed |= gui::dragFloat3("##bsize", &b.size.x, 0.05f, 0.0f, 500.0f);
            ui::prop("Turn", "Turned about the up axis.");
            changed |= gui::dragFloat("##bturn", &b.yaw, 0.5f, -360.0f, 360.0f, "%.1f deg");
            std::snprintf(text, sizeof text, "%s", b.material.c_str());
            ui::prop("Material", "steel, brick ...");
            if (gui::inputTextWithHint("##bmat", "steel, brick ...", text, sizeof text)) {
                b.material = text;
                changed = true;
            }
            ui::endProps();
        }
        // G43: which collision layers it is on and touches (blockout.boxes passes them to physics.box).
        if (!b.subtract)
            if (auto* layerScripts = m_app ? m_app->getModule<ScriptModule>() : nullptr) {
                gui::textUnformatted("Collision layers");
                ui::explain("Collision layers", "Two things touch only when each is on a layer the other collides with: a wall only the "
                                                "enemies pass, a floor the pieces fall through. Name the layers on the game's own page "
                                                "(click the game's name at the top of the scene tree).");
                changed |= editor::collisionLayersPicker(layerScripts->collisionLayerNames(), b.layers, b.collidesWith);
            }
        if (changed) {
            const size_t ix = size_t(v.sel);
            edit("Edit brush", [&] { level.brushes[ix] = b; });
        }
        if (ui::button(tb::Copy, "Duplicate##b", "A copy one grid step along.")) {
            LevelBrush d = b;
            d.position.x += level.grid > 0.0f ? level.grid * 2.0f : 1.0f;
            d.name = b.name + " copy";
            edit("Duplicate brush", [&] { level.brushes.push_back(d); v.sel = int(level.brushes.size()) - 1; });
        }
        gui::sameLine();
        if (ui::button(tb::Trash, "Delete##b", "Takes this brush away (right-click on a brush in a view does too).")) edit("Delete brush", [&] { level.brushes.erase(level.brushes.begin() + v.sel); v.sel = -1; });
    } else if (v.selEntity >= 0 && size_t(v.selEntity) < level.entities.size()) {
        LevelEntity e = level.entities[size_t(v.selEntity)];
        ui::heading(tb::Category, e.classname.c_str());
        bool changed = false;
        if (ui::beginProps("##entProps")) {
            ui::prop("Position", "The place, in metres.");
            changed |= gui::dragFloat3("##epos", &e.position.x, 0.05f);
            ui::prop("Turn", "Turned about the up axis.");
            changed |= gui::dragFloat("##eturn", &e.yaw, 0.5f, -360.0f, 360.0f, "%.1f deg");
            // What it is to the game (Chaos Buddies gap 10): any word a script looks for, with its own values.
            ui::prop("Kind", "What the game takes it for: info_player_start, light, or your own word (team_spawn, drop_zone). Scripts read it as "
                             "class in blockout.read. Enter applies.");
            char cls[64];
            std::snprintf(cls, sizeof cls, "%s", e.classname.c_str());
            gui::setNextItemWidth(-1.0f);
            if (gui::inputText("##eclass", cls, sizeof cls, gui::InputTextFlags::EnterReturnsTrue) && *cls) {
                e.classname = cls;
                changed = true;
            }
            for (auto it = e.props.begin(); it != e.props.end();) {
                gui::pushId(it->first.c_str());
                ui::prop(it->first.c_str(), "A value of this entity for the game's scripts (props in blockout.read). Enter applies; the bin removes it.");
                char val[128];
                std::snprintf(val, sizeof val, "%s", it->second.c_str());
                gui::setNextItemWidth(-gui::frameHeight() - gui::style().itemSpacing.x);
                if (gui::inputText("##val", val, sizeof val, gui::InputTextFlags::EnterReturnsTrue)) {
                    it->second = val;
                    changed = true;
                }
                gui::sameLine();
                const bool drop = ui::iconButton(tb::Trash, "drop", "Remove this value.");
                gui::popId();
                if (drop) {
                    it = e.props.erase(it);
                    changed = true;
                } else {
                    ++it;
                }
            }
            // The model it draws (Kreative Destruction 2026-11-25): from the Assets view's picked row, or dragged onto the views.
            {
                const auto m = e.props.find("model");
                const std::string have = m == e.props.end() ? std::string() : m->second;
                ui::prop("Model", "The model this entity stands for: the views draw its outline, and the game's script places it (a prop's "
                                  "`model` value). Pick a model in the Assets view and press Use, or drag one from there onto a view to "
                                  "place a new prop.");
                const std::string pickedName = m_assetPicked.empty() ? std::string() : levelModelName(m_assetPicked, catalog);
                gui::beginDisabled(pickedName.empty() || pickedName == have);
                const std::string useLabel = pickedName.empty() ? std::string("Use the picked asset") : "Use " + pickedName;
                if (ui::button(tb::Package, useLabel.c_str(), pickedName.empty() ? "Pick a model in the Assets view first (click its row)."
                                                                                  : "Sets this entity's model value to the model picked in the Assets view.")) {
                    e.props["model"] = pickedName;
                    changed = true;
                }
                gui::endDisabled();
                gui::sameLine();
                if (ui::iconButton(tb::Search, "showAssets", "Open the Assets view to pick a model.")) runCommand("view.assets");
                if (!have.empty()) {
                    std::string why;
                    if (!propShape(have, levelGame, catalog, &why)) ui::message(why.rfind("loading", 0) == 0 ? ui::Colour::Info : ui::Colour::Warn, why.c_str());
                }
            }
            ui::prop("Add value", "A new value: type its name (team, radius...) and press Enter, then fill it in.");
            gui::setNextItemWidth(-1.0f);
            if (gui::inputTextWithHint("##newprop", "name, then Enter", m_levelNewProp, sizeof m_levelNewProp, gui::InputTextFlags::EnterReturnsTrue) &&
                *m_levelNewProp) {
                e.props[m_levelNewProp] = "";
                m_levelNewProp[0] = 0;
                changed = true;
            }
            ui::endProps();
        }
        if (changed) {
            const size_t ix = size_t(v.selEntity);
            edit("Edit entity", [&] { level.entities[ix] = e; });
        }
        if (ui::button(tb::Copy, "Duplicate##e", "A copy one grid step to the side, picked.")) {
            LevelEntity d = level.entities[size_t(v.selEntity)];
            d.position.x += level.grid;
            edit("Duplicate entity", [&] { level.entities.push_back(d); v.selEntity = int(level.entities.size()) - 1; });
        }
        gui::sameLine();
        if (ui::button(tb::Trash, "Delete##e", "Takes this entity away.")) edit("Delete entity", [&] { level.entities.erase(level.entities.begin() + v.selEntity); v.selEntity = -1; });
    } else {
        ui::hint("Click in a view to place the shape chosen above; click a shape to pick it (the smallest under the mouse), drag to move it, pull a square on its side to resize it, right-click to delete. Ctrl+click places even on a shape (in Top, on top of it). The mouse wheel zooms on the mouse, middle drag pans.");
    }
    gui::endChild();
    gui::end();
}

} // namespace khy
