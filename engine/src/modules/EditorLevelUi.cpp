// The editor's Level panel (task 78, docs/EDITOR.md "The Level panel", docs/LEVEL.md): a blockout level (kke/Level.h)
// in four views (top, front, side and a 3D one), with grid snapping, shapes to place, a problems list that finds leaks
// and missing things, .map import and save to <game>/levels/<name>.level.json. Cuts (158-39) carve a brush's shape out
// of the ones before it; the 3D view shows the baked solid and Bake mesh writes it as <game>/levels/<name>.obj.
#include "kke/modules/EditorModule.h"
#include "kke/Steps.h"
#include "kke/ProjectHistory.h"

#include "EditorWindows.h"
#include "kke/Application.h"
#include "kke/DevTools.h"
#include "kke/EditorIcons.h"
#include "kke/EditorUi.h"
#include "kke/Hlod.h"
#include "kke/Level.h"
#include "kke/Log.h"
#include "kke/ModelAsset.h"
#include "kke/ScriptLevel.h"
#include "kke/modules/ScriptModule.h"

#include <glm/glm.hpp>
#include "kke/Gui.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <memory>
#include <sstream>
#include <string>
#include <vector>

namespace kke {

namespace tb = ui::icons::tb;
using namespace editor_windows;

struct LevelViewState {
    Level level;
    std::string name = "blockout";
    int tool = 0;            // 0 box, 1 wedge, 2 cylinder, 3 stairs, 4 player start, 5 light
    bool cut = false;        // the next shape placed is a cut (subtract)
    bool solid = true;       // the 3D view shows the baked solid, not only edges
    bool big = false;        // picture step "big": the panel floats over most of the window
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
    int handle = -1;         // a face of the picked brush being pulled: axis * 2 + (0 minus side, 1 plus side)
    bool dragChanged = false; // the drag moved or resized something (one undo step when it ends)
    Level dragBefore;        // the level when the drag began
    struct Cam { glm::vec2 centre{ 0.0f }; float ppm = 24.0f; } cam[3];
    std::vector<LevelProblem> problems;
    bool problemsStale = true;
    bool fit = true;         // zoom the views to the level on the next frame
    char mapPath[256] = "";
    std::string note;        // the last thing that happened (loaded, imported ...)
    int focusFrames = 0;
    std::vector<std::string> steps; // KKE_EDITOR_LEVEL_STEP: room, leak, post, fix, problems, save, import:<file>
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

std::string gameFolderOf(const EditorModule& e, Application* app) {
    (void)e;
    auto* scripts = app ? app->getModule<ScriptModule>() : nullptr;
    return scripts ? scripts->gameFolder() : std::string(".");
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
    // The two world coordinates a screen point means in an orthographic view (a = u axis value, b = v axis value).
    glm::vec2 toWorld(glm::vec2 s) const {
        const glm::vec2 mid((min.x + max.x) * 0.5f, (min.y + max.y) * 0.5f);
        glm::vec2 p(centre.x + (s.x - mid.x) / ppm, centre.y + (s.y - mid.y) / ppm);
        if (view != 0) p.y = -p.y;
        return p;
    }
};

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

// KKE_EDITOR_LEVEL_STEP=room,leak,post,door,window,open,fix,problems,save,bake,edges,big,import:<file>: one every 60
// frames once the game's scripts are up.
void EditorModule::levelStep(LevelViewState& v) {
    if (!v.stepsRead) {
        v.stepsRead = true;
        if (const char* e = dev::env("KKE_EDITOR_LEVEL_STEP")) {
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
    } else if (s.rfind("import:", 0) == 0) {
        importLevelMap(s.substr(7));
    } else if (s != "problems") {
        log::get(name())->warn("KKE_EDITOR_LEVEL_STEP: unknown step '{}' (room, leak, post, door, window, open, fix, problems, save, bake, edges, big, import:<file>)", s);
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
        gui::setNextWindowFocus();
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
    auto edit = [&](const char* label, auto&& change) {
        const Level before = level;
        change();
        const Level after = level;
        v.dirty = v.problemsStale = true;
        m_undo.push({ label, [this, before] { levelView().level = before; levelView().dirty = levelView().problemsStale = true; }, [this, after] { levelView().level = after; levelView().dirty = levelView().problemsStale = true; } });
    };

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
    if (ui::button(tb::FilePlus, "New##level", "Starts an empty level (undo brings the old one back).")) {
        edit("New level", [&] { level = Level(); });
        v.sel = v.selEntity = -1;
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
            if (ui::menuItem(tb::LayoutDashboard, n.c_str(), nullptr, n == v.name, ("Open " + n + ".level.json (undo brings the level open now back).").c_str())) {
                std::string why;
                Level read;
                if (read.load(levelFile(gameFolderOf(*this, m_app), n), &why)) {
                    v.name = n;
                    edit("Open level", [&] { level = std::move(read); });
                    v.dirty = false;
                    v.sel = v.selEntity = -1;
                    v.note = "Opened " + n;
                    v.fit = true;
                } else {
                    v.note = "Not opened: " + why;
                }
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
    for (int vi = 0; vi < 4; ++vi) {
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
        gui::popId();
        dl.pushClipRect(c.min, c.max, true);
        dl.addRectFilled(c.min, c.max, ui::colour(ui::Colour::Night, 0.9f));
        // grid lines of an orthographic view
        if (vi < 3) {
            const float g = level.grid > 0.0f ? level.grid : 1.0f;
            const float step = g * c.ppm < 6.0f ? g * std::ceil(6.0f / (g * c.ppm)) : g;
            const glm::vec2 lo = c.toWorld(c.min), hi = c.toWorld(c.max);
            const float x0 = std::min(lo.x, hi.x), x1 = std::max(lo.x, hi.x), y0 = std::min(lo.y, hi.y), y1 = std::max(lo.y, hi.y);
            for (const float x : kke::steps<float>(std::floor(x0 / step) * step, x1, step)) {
                glm::vec3 a = vi == 2 ? glm::vec3(0, 0, x) : glm::vec3(x, 0, 0);
                const glm::vec2 sa = vi == 0 ? c.toScreen({ x, 0, y0 }) : c.toScreen(vi == 1 ? glm::vec3(x, y0, 0) : glm::vec3(0, y0, x));
                (void)a;
                const glm::vec2 sb = vi == 0 ? c.toScreen({ x, 0, y1 }) : c.toScreen(vi == 1 ? glm::vec3(x, y1, 0) : glm::vec3(0, y1, x));
                dl.addLine(sa, sb, std::abs(x) < 1e-4f ? ui::colour(ui::Colour::Muted, 0.7f) : line);
            }
            for (const float y : kke::steps<float>(std::floor(y0 / step) * step, y1, step)) {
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
            const uint32_t col = int(i) == v.selEntity ? picked : ui::colour(ui::Colour::Good);
            dl.addCircleFilled(p, 5.0f, col);
            dl.addText(glm::vec2(p.x + 7.0f, p.y - 8.0f), col, e.classname == "info_player_start" ? "start" : e.classname.c_str());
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
        if (gui::isMouseDragging(kke::MouseButton::Middle)) {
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
                const float area = vi == 0 ? b.size.x * b.size.z : vi == 1 ? b.size.x * b.size.y : b.size.z * b.size.y;
                if (best < 0 || area < bestArea) {
                    best = i;
                    bestArea = area;
                }
            }
            return best;
        };
        auto hitEntity = [&]() {
            for (int i = int(level.entities.size()) - 1; i >= 0; --i) {
                const glm::vec2 p = c.toScreen(level.entities[size_t(i)].position);
                if (std::abs(p.x - gui::mousePos().x) < 8.0f && std::abs(p.y - gui::mousePos().y) < 8.0f) return i;
            }
            return -1;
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
        if (gui::isMouseClicked(kke::MouseButton::Left) && hitHandle() >= 0) {
            v.handle = hitHandle();
            v.dragging = -1;
            v.dragBefore = level;
            v.dragChanged = false;
        } else if (gui::isMouseClicked(kke::MouseButton::Left)) {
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
        if (v.handle >= 0 && gui::isMouseDragging(kke::MouseButton::Left, 1.0f) && v.sel >= 0 && size_t(v.sel) < level.brushes.size()) {
            // Pull one face: the opposite face stays where it is, the size snaps to the grid.
            LevelBrush& b = level.brushes[size_t(v.sel)];
            const int axis = v.handle / 2;
            const float sign = (v.handle & 1) ? 1.0f : -1.0f;
            const glm::vec3 m = worldAt(vi == 0 ? b.position.y : vi == 1 ? b.position.z : b.position.x);
            const float t = glm::dot(m - b.position, axisDir(b, axis)) * sign; // how far out the mouse is on that side
            if (resizeBrushFace(b, axis, sign, t, level.grid)) v.dirty = v.problemsStale = v.dragChanged = true;
        } else if (v.dragging >= 0 && gui::isMouseDragging(kke::MouseButton::Left, 3.0f) && size_t(v.dragging) < level.brushes.size()) {
            LevelBrush& b = level.brushes[size_t(v.dragging)];
            glm::vec3 np = b.position;
            const glm::vec3 g = snapToGrid(worldAt(0.0f), level.grid);
            if (vi == 0) { np.x = g.x; np.z = g.z; }
            else if (vi == 1) { np.x = g.x; np.y = g.y; }
            else { np.z = g.z; np.y = g.y; }
            if (np != b.position) {
                b.position = np;
                v.dirty = v.problemsStale = v.dragChanged = true;
            }
        }
        if (gui::isMouseClicked(kke::MouseButton::Right)) {
            const int e = hitEntity(), b = e < 0 ? hit() : -1;
            if (b >= 0) edit("Delete brush", [&] { level.brushes.erase(level.brushes.begin() + b); v.sel = -1; });
            else if (e >= 0) edit("Delete entity", [&] { level.entities.erase(level.entities.begin() + e); v.selEntity = -1; });
        }
    }
    if (gui::isMouseReleased(kke::MouseButton::Left)) {
        if (v.dragChanged) { // the whole drag is one undo step
            const Level before = v.dragBefore, after = level;
            m_undo.push({ v.handle >= 0 ? "Resize brush" : "Move brush", [this, before] { levelView().level = before; levelView().dirty = levelView().problemsStale = true; },
                          [this, after] { levelView().level = after; levelView().dirty = levelView().problemsStale = true; } });
        }
        v.dragChanged = false;
        v.dragging = -1;
        v.handle = -1;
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

} // namespace kke
