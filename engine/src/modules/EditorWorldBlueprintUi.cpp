// Credit: see kke/Wfc.h.
// The World Blueprint view (task 174, docs/EDITOR.md "World Blueprint").
//
// Kees: "the blueprint editing of worlds ... where you can see the buildings and the collisions and
// everything together, working together and generating as well". One generated world (the dungeon or
// the WFC generator) three ways side by side, all from one layout and its blueprint (kke/Blueprint.h,
// task 158-9; kke/WorldBlueprint.h):
//   graph  its rooms by depth and the links between them (locks, loops, links a hand edit opened);
//          kke::dep (task 211) can supply its own through worldview::setGraphSource,
//   grid   its cells, walls, doors, items and the rule book's route,
//   3D     floors and walls, the colliders and the navmesh built from them, orbiting.
// A pick in one pane rings the same room, cell or wall in the others; Alt+click on a wall (grid or 3D)
// takes it out or puts it back, Alt+Shift+click makes a door: the same hand edits as the scene's top
// plan, so a world that stands in the scene follows too. The stage slider runs the generator only up to
// a stage (task 170's stopAfter) on a worker thread, so the editor keeps its frame rate while it builds.
#include "kke/modules/EditorModule.h"

#include "kke/Application.h"
#include "kke/Blueprint.h"
#include "kke/EditorIconsNerd.h"
#include "kke/EditorUi.h"
#include "kke/Gen.h"
#include "kke/WorldBlueprint.h"
#include "kke/ai/NavMesh.h"
#include "kke/modules/ScriptModule.h"

#include "EditorWindows.h"

#include <cfloat>
#include <glm/gtc/matrix_transform.hpp>
#include "kke/Gui.h"

#include <algorithm>
#include <chrono>
#include <cinttypes>
#include <cmath>
#include <cstdio>
#include <future>
#include <map>
#include <memory>
#include <string>
#include <vector>

namespace kke {

namespace nf = ui::icons::nf;
using Kind = EditorModule::Item::Kind;
using worldview::Box;

namespace {

// What a run of the generator gives the view: the layout (up to the slider's stage) and its navmesh.
struct Built {
    gen::Result result;
    std::string fingerprint;  // the layout's (only meaningful for a run of every stage)
    bool complete = false;    // every stage ran
    int stage = -1;           // the slider's stage it was made for
    std::vector<Box> boxes;   // the 3D pane's boxes, with the edits laid over
    std::vector<glm::vec3> nav; // navmesh triangles, three points each
    size_t navPolygons = 0;
    double navMs = 0.0;
    std::string navNote;      // why there is none
    worldview::Graph graph;
};

struct WorldViewState {
    std::string generator = "wfc";
    std::map<std::string, std::string> given{ { "seed", "7" } };
    int stage = -1; // -1: the last
    std::shared_ptr<const Built> built;
    std::future<std::shared_ptr<const Built>> job;
    bool again = false; // run again once the running job ends (the slider moved, an edit)
    blueprint::Edits local; // hand edits of a world not placed in the scene (saved to the same file)
    std::string localFor;   // "<generator>-<seed>" they were read for
    // The pick, shared by the three panes.
    int node = -1;
    glm::ivec2 cell{ -1 };
    std::string key; // a wall's or an item's blueprint key
    // The 3D pane's orbit.
    float yaw = glm::radians(35.0f), pitch = glm::radians(55.0f), zoom = 1.0f;
    // The 3D pane's painter's order, kept while the eye and the boxes stay as they were (sorting thousands of boxes every frame cost frames).
    struct SortCache {
        float yaw = -1000.0f, pitch = 0.0f, zoom = 0.0f;
        const void* data = nullptr;
        size_t count = 0;
        std::vector<const worldview::Box*> order;
    } sortCache;
    bool colliders = true, navmesh = true;
    int playing = -1;      // Play the stages: the frame of the next step (-1: not playing); frames, so a recording is the same every run
    std::string fullFingerprint; // the last whole world's (its edits count while the slider shows an earlier stage)
    std::string note;
    bool openedOnce = false;
};

std::unique_ptr<WorldViewState> g_view;
constexpr int kStepFrames = 48; // Play the stages: 0.8 s a stage at 60 frames a second

WorldViewState& view() {
    if (!g_view) g_view = std::make_unique<WorldViewState>();
    return *g_view;
}

bool supported(const std::string& generator) { return generator == "dungeon" || generator == "wfc"; }

uint64_t seedOf(const WorldViewState& v) {
    const auto it = v.given.find("seed");
    return it == v.given.end() ? 0 : std::strtoull(it->second.c_str(), nullptr, 10);
}

// The navmesh and boxes for a layout with these edits (worker thread or main).
void dress(Built& b, const blueprint::Edits& edits) {
    const gen::Layout& l = b.result.layout;
    b.boxes = worldview::worldBoxes(l, &edits);
    b.graph = worldview::graphOf(l, &edits);
    worldview::layOut(b.graph);
    b.nav.clear();
    b.navPolygons = 0;
    std::vector<glm::vec3> v;
    std::vector<uint32_t> idx;
    worldview::navInput(b.boxes, v, idx);
    bool floors = false;
    for (const Box& box : b.boxes) floors = floors || box.kind == Box::Kind::Floor;
    if (!floors) {
        b.navNote = "no floors yet (a later stage lays them)";
        return;
    }
    const auto t0 = std::chrono::steady_clock::now();
    ai::NavMesh nav;
    ai::NavMeshSettings settings;
    settings.cellSize = std::max(0.2f, l.cell / 12.0f); // a few cells a wall's thickness: walls stay walls
    std::string why;
    if (nav.build(v, idx, settings, &why)) {
        nav.debugTriangles(b.nav, 0.05f);
        b.navPolygons = nav.polygonCount();
    } else {
        b.navNote = why.empty() ? std::string("the navmesh would not build") : why;
    }
    b.navMs = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count();
}

uint32_t kindColour(const std::string& kind, float alpha = 1.0f) {
    if (kind == "entrance" || kind == "start") return ui::colour(ui::Colour::Good, alpha);
    if (kind == "boss" || kind == "end" || kind == "goal") return ui::colour(ui::Colour::Bad, alpha);
    if (kind == "corridor" || kind == "hall") return ui::colour(ui::Colour::Slate, alpha);
    return ui::colour(ui::Colour::Violet, alpha);
}

void dashed(gui::DrawList dl, glm::vec2 a, glm::vec2 b, uint32_t col, float thick) {
    const float len = std::hypot(b.x - a.x, b.y - a.y);
    const int n = std::max(1, int(len / 6.0f));
    for (int i = 0; i < n; i += 2) {
        const float t0 = float(i) / float(n), t1 = std::min(1.0f, float(i + 1) / float(n));
        dl.addLine(glm::vec2(a.x + (b.x - a.x) * t0, a.y + (b.y - a.y) * t0), glm::vec2(a.x + (b.x - a.x) * t1, a.y + (b.y - a.y) * t1), col, thick);
    }
}

void paneTitle(gui::DrawList dl, glm::vec2 lo, glm::vec2 hi, const char* text) {
    const float fs = gui::fontSize();
    dl.addRectFilled(lo, glm::vec2(hi.x, lo.y + fs * 1.5f), ui::srgb(0.03f, 0.06f, 0.13f, 0.85f));
    dl.addText(glm::vec2(lo.x + fs * 0.5f, lo.y + fs * 0.25f), ui::colour(ui::Colour::Mist), text);
}

} // namespace

bool EditorModule::showWorldBlueprint() {
    openView(Workspace::Graph, editor_windows::kWorldBlueprint);
    m_showWorldBlueprint = true;
    focusWindow(editor_windows::kWorldBlueprint);
    return true;
}

void EditorModule::worldBlueprintPlayStages() {
    showWorldBlueprint();
    WorldViewState& v = view();
    v.stage = 0;
    v.again = true;
    v.playing = gui::frameCount() + kStepFrames;
}

bool EditorModule::worldBlueprintPickWall() {
    showWorldBlueprint();
    WorldViewState& v = view();
    auto* scripts = m_app ? m_app->getModule<ScriptModule>() : nullptr;
    if (scripts && m_hasSelection && m_selected.kind == Kind::Model)
        if (const ScriptModule::GenOrigin* o = scripts->generatedBy(m_selected.id); o && !o->blueprint.empty()) {
            v.key = o->blueprint;
            blueprint::Edge e;
            if (blueprint::parseEdgeKey(v.key, e)) v.cell = e.cell;
            v.node = v.built ? worldview::nodeOfCell(v.built->graph, v.cell) : -1;
            return true;
        }
    if (!v.built || v.built->result.layout.blueprint.edges.empty()) return false;
    const blueprint::Document& d = v.built->result.layout.blueprint;
    const blueprint::Edge& e = d.edges[d.edges.size() / 2];
    v.key = e.key();
    v.cell = e.cell;
    v.node = worldview::nodeOfCell(v.built->graph, v.cell);
    return true;
}

bool EditorModule::worldBlueprintRemovePicked() {
    WorldViewState& v = view();
    if (v.key.empty() || !v.built || !v.built->complete) {
        v.note = "Pick a wall first (click one in the grid or the 3D pane).";
        return false;
    }
    auto* scripts = m_app ? m_app->getModule<ScriptModule>() : nullptr;
    if (!scripts) return false;
    const std::string key = v.key;
    bool ok;
    if (scripts->blueprintWorld(v.built->fingerprint)) {
        ok = blueprintChange(v.built->fingerprint, key, blueprint::Change::Remove);
    } else {
        blueprint::Edits before = v.local;
        std::string why;
        ok = blueprint::edit(v.built->result.layout.blueprint, v.local, key, blueprint::Change::Remove, &why);
        if (ok) {
            const std::string gen = v.generator;
            const uint64_t seed = seedOf(v);
            scripts->saveBlueprintEditsOnDisk(gen, seed, v.local);
            const blueprint::Edits after = v.local;
            m_undo.push({ "world blueprint: remove " + key,
                          [scripts, gen, seed, before] {
                              view().local = before;
                              view().again = true;
                              scripts->saveBlueprintEditsOnDisk(gen, seed, before);
                          },
                          [scripts, gen, seed, after] {
                              view().local = after;
                              view().again = true;
                              scripts->saveBlueprintEditsOnDisk(gen, seed, after);
                          } });
        } else {
            v.note = why;
        }
    }
    if (ok) v.again = true;
    return ok;
}

bool EditorModule::worldBlueprintPlaytest() {
    WorldViewState& v = view();
    auto* scripts = m_app ? m_app->getModule<ScriptModule>() : nullptr;
    if (!scripts || !v.built || !v.built->complete || !v.built->result.ok) {
        v.note = "Playtest needs the whole world: move the stage slider to the last stage.";
        return false;
    }
    const gen::Layout& l = v.built->result.layout;
    const ScriptModule::BlueprintWorld* w = scripts->blueprintWorld(v.built->fingerprint);
    if (!w || !scripts->generatedCount(v.built->fingerprint)) {
        // Not in the scene: put it down 12 m ahead of the camera, as a script would (gen.place).
        const Camera& cam = m_app->camera();
        glm::vec3 f = cam.target - cam.position;
        f.y = 0.0f;
        f = glm::length(f) > 1e-4f ? glm::normalize(f) : glm::vec3(0.0f, 0.0f, -1.0f);
        const glm::vec3 at = cam.position + f * (12.0f + float(std::max(l.width, l.height)) * l.cell * 0.5f);
        std::string params;
        for (const auto& [k, value] : v.given) params += (params.empty() ? "" : ", ") + k + " = " + value;
        char code[1024];
        std::snprintf(code, sizeof code, "gen.place(gen.run(\"%s\", { %s }), { origin = Vec(%.3f, 0, %.3f), group = \"World Blueprint\" })", v.generator.c_str(),
                      params.c_str(), double(at.x), double(at.z));
        if (!scripts->vm().runString(code, "world_blueprint")) {
            v.note = "Could not put the world in the scene (see Output).";
            return false;
        }
        w = scripts->blueprintWorld(v.built->fingerprint);
        if (!w) {
            v.note = "The world was made but is not in the scene (its pieces are not installed?).";
            return false;
        }
    }
    const glm::vec3 spawn = w->origin + (l.hasSpawn ? l.spawn : l.cellPos(l.width / 2, l.height / 2, 0.1f));
    char code[512];
    std::snprintf(code, sizeof code,
                  "if player and player.teleport then player.teleport(Vec(%.3f, %.3f, %.3f)) end hook.Run(\"Playtest\", Vec(%.3f, %.3f, %.3f), %.1f)",
                  double(spawn.x), double(spawn.y + 0.1f), double(spawn.z), double(spawn.x), double(spawn.y), double(spawn.z), double(l.spawnYaw));
    scripts->vm().runString(code, "world_blueprint");
    playGame();
    return true;
}

void EditorModule::worldBlueprintPanel() {
    if (!m_showWorldBlueprint || !m_app) return;
    WorldViewState& v = view();
    auto* scripts = m_app->getModule<ScriptModule>();
    const float fs = gui::fontSize();

    // First open: the world the scene's pick belongs to, else the last dungeon or WFC run a script made.
    if (!v.openedOnce && scripts) {
        v.openedOnce = true;
        const std::vector<ScriptGen::Kept>& runs = scripts->gen().recent();
        std::string want;
        if (m_hasSelection && m_selected.kind == Kind::Model)
            if (const ScriptModule::GenOrigin* o = scripts->generatedBy(m_selected.id)) want = o->fingerprint;
        const ScriptGen::Kept* pick = nullptr;
        for (const ScriptGen::Kept& k : runs) {
            if (!k.generator || !k.result || !k.result->ok || !supported(k.generator->name)) continue;
            if (want.empty() || gen::fingerprintHex(k.result->layout) == want) pick = &k;
        }
        if (pick) {
            v.generator = pick->generator->name;
            v.given.clear();
            for (const auto& [k, value] : pick->params.written()) v.given[k] = value;
        }
        v.again = true;
    }

    // The worker: one run at a time; the slider or an edit asks again.
    if (v.job.valid() && v.job.wait_for(std::chrono::seconds(0)) == std::future_status::ready) {
        v.built = v.job.get();
        if (v.built && v.node >= int(v.built->graph.nodes.size())) v.node = -1;
        if (v.built && v.built->complete && v.built->result.ok) v.fullFingerprint = v.built->fingerprint;
    }
    const gen::Generator* g = gen::registry().find(v.generator);
    // The edits that count: the placed world's (live), else the file's.
    const std::string localFor = v.generator + "-" + std::to_string(seedOf(v));
    if (scripts && v.localFor != localFor) {
        v.localFor = localFor;
        v.local = scripts->blueprintEditsOnDisk(v.generator, seedOf(v));
        v.fullFingerprint.clear(); // another world: known again once its last stage has run
    }
    const ScriptModule::BlueprintWorld* placed = scripts && !v.fullFingerprint.empty() ? scripts->blueprintWorld(v.fullFingerprint) : nullptr;
    const blueprint::Edits& edits = placed ? placed->edits : v.local;
    if (v.again && !v.job.valid() && g) {
        v.again = false;
        gen::Params params;
        std::string error;
        if (!gen::resolve(*g, v.given, params, error)) {
            v.note = error;
        } else {
            const int stages = int(g->stages.size());
            const int stage = v.stage < 0 || v.stage >= stages ? stages - 1 : v.stage;
            gen::RunOptions options;
            options.stopAfter = worldview::stopAfterFor(*g, stage);
            const blueprint::Edits copy = edits;
            v.job = std::async(std::launch::async, [g, params, options, copy, stage, stages]() -> std::shared_ptr<const Built> {
                auto b = std::make_shared<Built>();
                b->result = gen::run(*g, params, options);
                b->stage = stage;
                b->complete = stage == stages - 1;
                if (b->result.ok) {
                    b->fingerprint = gen::fingerprintHex(b->result.layout);
                    dress(*b, copy);
                }
                return b;
            });
        }
    }
    // Play the stages: one step every kStepFrames frames (a step still building waits).
    if (v.playing >= 0 && g && gui::frameCount() >= v.playing && !v.job.valid() && !v.again) {
        const int stages = int(g->stages.size());
        const int at = v.stage < 0 ? stages - 1 : v.stage;
        if (at >= stages - 1) {
            v.playing = -1;
            v.stage = -1;
        } else {
            v.stage = at + 1;
            v.again = true;
            v.playing = gui::frameCount() + kStepFrames;
        }
    }

    // Opened from the palette or a script: big, over the scene view, so all three panes read. Only the first time:
    // after that the window keeps the size and place you gave it (this run and, through imgui.ini, the next; task 174b).
    // Without a scene view to cover (another tab is showing, or it is still being laid out) it takes most of the
    // window instead of ImGui's ~300 px default, which left the three panes unreadable (task 174's PC pictures).
    if (m_sceneRect.w > 100.0f && m_sceneRect.h > 100.0f) {
        gui::setNextWindowPos(glm::vec2(m_sceneRect.x + 8.0f, m_sceneRect.y + 8.0f), gui::Cond::FirstUseEver);
        gui::setNextWindowSize(glm::vec2(m_sceneRect.w - 16.0f, m_sceneRect.h - 16.0f), gui::Cond::FirstUseEver);
    } else {
        const gui::Viewport* vp = gui::mainViewport();
        gui::setNextWindowPos(glm::vec2(vp->pos.x + vp->size.x * 0.1f, vp->pos.y + vp->size.y * 0.1f), gui::Cond::FirstUseEver);
        gui::setNextWindowSize(glm::vec2(vp->size.x * 0.8f, vp->size.y * 0.8f), gui::Cond::FirstUseEver);
    }
    gui::setNextWindowSizeConstraints(glm::vec2(fs * 40.0f, fs * 24.0f), glm::vec2(FLT_MAX, FLT_MAX));
    const std::string title = std::string(ui::utf8(nf::CodMap).s) + "  World Blueprint" + editor_windows::kWorldBlueprint;
    if (!gui::begin(title.c_str(), &m_showWorldBlueprint)) {
        gui::end();
        return;
    }

    // ---- the bar: which world, its seed, the stage, the buttons.
    gui::setNextItemWidth(fs * 8.0f);
    if (gui::beginCombo("##generator", v.generator.c_str())) {
        for (const char* name : { "dungeon", "wfc" })
            if (gui::selectable(name, v.generator == name)) {
                v.generator = name;
                v.again = true;
                v.key.clear();
                v.node = -1;
            }
        gui::endCombo();
    }
    ui::tip("Which generator makes the world: the rooms-and-corridors dungeon or the Wave Function Collapse one.");
    gui::sameLine();
    char seedText[32];
    std::snprintf(seedText, sizeof seedText, "%" PRIu64, seedOf(v));
    ui::fieldLabel("Seed");
    gui::setNextItemWidth(fs * 6.0f);
    if (gui::inputText("##Seed", seedText, sizeof seedText, gui::InputTextFlags::CharsDecimal | gui::InputTextFlags::EnterReturnsTrue)) {
        v.given["seed"] = seedText;
        v.again = true;
    }
    ui::explain("Seed", "The generator's seed: the same seed always makes the same world. Type one and press Enter.");
    gui::sameLine();
    if (ui::button(nf::CodRefresh, "New seed", "The next seed: another world from the same generator and settings.")) {
        v.given["seed"] = std::to_string(seedOf(v) + 1);
        v.again = true;
        v.key.clear();
    }
    gui::sameLine();
    const int stages = g ? int(g->stages.size()) : 1;
    int stage = v.stage < 0 ? stages - 1 : v.stage;
    const std::string stageName = g && stage < stages ? g->stages[size_t(stage)].name : std::string("-");
    char stageLabel[96];
    std::snprintf(stageLabel, sizeof stageLabel, "%d of %d: %s", stage + 1, stages, stageName.c_str());
    ui::fieldLabel("Stage");
    gui::setNextItemWidth(fs * 13.0f);
    if (gui::sliderInt("##Stage", &stage, 0, std::max(0, stages - 1), stageLabel)) {
        v.stage = stage;
        v.again = true;
        v.playing = -1;
    }
    ui::explain("Stage", "Runs the generator only up to this stage (./kke gen ... --stopAfter): slide it to watch the world being built, "
                         "rooms first, then their links, corridors, the rule book's check, the pieces. Hand edits and Playtest need the last stage.");
    gui::sameLine();
    if (ui::button(nf::CodPlay, "Play stages", "Runs the stage slider from the first stage to the last, one step every 0.8 s (48 frames).")) worldBlueprintPlayStages();
    gui::sameLine();
    if (ui::button(nf::CodSync, "Rebuild", "Runs the generator again (with the hand edits laid over). A world standing in the scene is made again too.")) {
        v.again = true;
        if (scripts && placed) scripts->regenerate(placed->fingerprint);
    }
    gui::sameLine();
    if (ui::button(nf::CodDebugStart, "Playtest", "Puts this world in the scene (unless it is there already), the player at its spawn, and plays. F2 brings the editor back."))
        worldBlueprintPlaytest();
    gen::Params params;
    std::string paramError;
    const bool paramsOk = g && gen::resolve(*g, v.given, params, paramError);
    if (ui::button(nf::CodTerminal, "Copy as command", "Copies the ./kke gen command that makes this world: run it in the play folder for the map.") && paramsOk)
        gui::setClipboardText(gen::toCommand(*g, params).c_str());
    gui::sameLine();
    if (ui::button(nf::CodCode, "Copy as Lua", "Copies the gen.run(...) call that makes this world, for a script (gen.place puts it down).") && paramsOk)
        gui::setClipboardText(gen::toLua(*g, params).c_str());
    gui::sameLine();
    ui::toggle(nf::CodSymbolStructure, "Colliders", &v.colliders, "Draws the colliders in the 3D pane (cyan): what the player bumps into; gates in orange.");
    gui::sameLine();
    ui::toggle(nf::CodGitMerge, "Navmesh", &v.navmesh, "Draws the navmesh in the 3D pane (green): where walkers can go, built from the floors, walls and colliders.");

    // ---- the status line.
    {
        const Built* b = v.built.get();
        std::string line;
        if (!g) line = "No generator '" + v.generator + "'.";
        else if (!b) line = "Building...";
        else if (!b->result.ok) line = "The generator stopped: " + b->result.error;
        else {
            char t[512];
            const gen::Layout& l = b->result.layout;
            std::snprintf(t, sizeof t, "%s v%d seed %" PRIu64 ": %d x %d cells of %.0f m, %zu rooms, %zu walls, %zu items. Made in %.0f ms. ", l.generator.c_str(), l.version, l.seed,
                          l.width, l.height, double(l.cell), b->graph.nodes.size(), l.blueprint.edges.size(), l.blueprint.items.size(), b->result.ms);
            line = t;
            if (b->navPolygons) {
                std::snprintf(t, sizeof t, "Navmesh %zu polygons (%.0f ms). ", b->navPolygons, b->navMs);
                line += t;
            } else if (!b->navNote.empty()) {
                line += "Navmesh: " + b->navNote + ". ";
            }
            const size_t handEdits = edits.removed.size() + edits.edges.size() + edits.items.size();
            if (handEdits) line += std::to_string(handEdits) + " hand edit(s), " + blueprint::editsFile(v.generator, seedOf(v)) + ". ";
            if (placed) line += "Stands in the scene (" + std::to_string(scripts->generatedCount(placed->fingerprint)) + " pieces). ";
            if (b->graph.source != "generator") line += "Graph from " + b->graph.source + ". ";
        }
        if (v.job.valid()) line = "Building (the editor keeps running)... " + line;
        if (!v.note.empty()) line += v.note;
        gui::pushStyleColor(gui::StyleColor::Text, gui::styleColorVec4(gui::StyleColor::TextDisabled));
        gui::textWrapped("%s", line.c_str());
        gui::popStyleColor();
        ui::tip("The world in numbers: its size, rooms, walls and items, how long the generator and the navmesh took, the hand edits and whether it stands in the scene.");
    }

    // ---- the three panes.
    const glm::vec2 origin = gui::cursorScreenPos();
    const glm::vec2 avail = gui::contentRegionAvail();
    if (avail.x < 60.0f || avail.y < 60.0f || !v.built || !v.built->result.ok) {
        gui::end();
        return;
    }
    const Built& b = *v.built;
    const gen::Layout& l = b.result.layout;
    const blueprint::Document now = blueprint::apply(l.blueprint, edits);
    const float gap = fs * 0.4f;
    const float paneW = (avail.x - gap * 2.0f) / 3.0f, paneH = avail.y;
    gui::DrawList dl = gui::windowDrawList();
    // An edit from any pane: the placed world through the scene's hand edits (undo, the 3D scene follows), else the file.
    auto editKey = [&](const std::string& key, bool door) {
        if (key.empty() || !b.complete) {
            v.note = b.complete ? "" : "Hand edits need the last stage.";
            return;
        }
        blueprint::Change change;
        if (const blueprint::Edge* e = now.edge(key)) change = door ? (e->kind == blueprint::EdgeKind::Door ? blueprint::Change::Wall : blueprint::Change::Door) : blueprint::Change::Remove;
        else if (edits.removed.count(key)) change = door ? blueprint::Change::Door : blueprint::Change::Restore;
        else change = door ? blueprint::Change::Door : blueprint::Change::Wall;
        v.key = key;
        if (change == blueprint::Change::Remove) {
            worldBlueprintRemovePicked();
            return;
        }
        if (placed) {
            if (blueprintChange(placed->fingerprint, key, change)) v.again = true;
            return;
        }
        std::string why;
        if (blueprint::edit(l.blueprint, v.local, key, change, &why)) {
            if (scripts) scripts->saveBlueprintEditsOnDisk(v.generator, seedOf(v), v.local);
            v.again = true;
        } else {
            v.note = why;
        }
    };
    auto pickCell = [&](glm::ivec2 c) {
        v.cell = c;
        v.node = worldview::nodeOfCell(b.graph, c);
        v.key.clear();
    };

    // 1. The graph.
    {
        const glm::vec2 lo = origin, hi(origin.x + paneW, origin.y + paneH);
        gui::setCursorScreenPos(lo);
        gui::invisibleButton("##wbGraph", glm::vec2(paneW, paneH));
        const bool hovered = gui::isItemHovered();
        ui::tip("The world's rooms by depth from the entrance (left to right) and the links between them: orange needs a key, dim is a second "
                "way round, yellow dashed was opened by a hand edit. A yellow ring: rooms with hand edits. Click a room to pick it in all three panes.");
        dl.pushClipRect(lo, hi, true);
        dl.addRectFilled(lo, hi, ui::srgb(0.06f, 0.07f, 0.14f));
        int columns = 1;
        {
            std::vector<float> xs;
            for (const worldview::GraphNode& n : b.graph.nodes)
                if (std::find(xs.begin(), xs.end(), n.at.x) == xs.end()) xs.push_back(n.at.x);
            columns = std::max<int>(1, int(xs.size()));
        }
        const float nodeW = std::clamp((paneW - fs) / float(columns) * 0.85f, fs * 2.5f, fs * 8.0f), nodeH = fs * 1.7f;
        const float pad = nodeW * 0.5f + fs * 0.5f;
        auto at = [&](const worldview::GraphNode& n) {
            return glm::vec2(lo.x + pad + n.at.x * (paneW - pad * 2.0f), lo.y + fs * 2.5f + n.at.y * (paneH - fs * 2.5f - pad));
        };
        for (const worldview::GraphLink& k : b.graph.links) {
            const glm::vec2 a = at(b.graph.nodes[size_t(k.a)]), c = at(b.graph.nodes[size_t(k.b)]);
            if (k.byHand) dashed(dl, a, c, ui::colour(ui::Colour::Warn), 2.5f);
            else dl.addLine(a, c, k.lock > 0 ? ui::colour(ui::Colour::Orange) : k.loop ? ui::srgb(0.6f, 0.65f, 0.8f, 0.4f) : ui::srgb(0.8f, 0.85f, 1.0f, 0.75f), k.lock > 0 ? 2.5f : 1.5f);
            if (!k.label.empty()) dl.addText(glm::vec2((a.x + c.x) * 0.5f + 3.0f, (a.y + c.y) * 0.5f - fs), k.byHand ? ui::colour(ui::Colour::Warn) : ui::colour(ui::Colour::Orange), k.label.c_str());
        }
        int hoveredNode = -1;
        for (size_t i = 0; i < b.graph.nodes.size(); ++i) {
            const worldview::GraphNode& n = b.graph.nodes[i];
            const glm::vec2 c = at(n), p(c.x - nodeW * 0.5f, c.y - nodeH * 0.5f), q(c.x + nodeW * 0.5f, c.y + nodeH * 0.5f);
            dl.addRectFilled(p, q, kindColour(n.kind, 0.85f), fs * 0.3f);
            if (n.handEdits > 0) dl.addRect(glm::vec2(p.x - 3, p.y - 3), glm::vec2(q.x + 3, q.y + 3), ui::colour(ui::Colour::Warn), fs * 0.4f, 2.5f);
            if (int(i) == v.node) dl.addRect(glm::vec2(p.x - 6, p.y - 6), glm::vec2(q.x + 6, q.y + 6), ui::colour(ui::Colour::Cyan), fs * 0.5f, 2.5f);
            const std::string label = nodeW < fs * 5.0f ? n.label.substr(0, n.label.find(' ')) : n.label; // narrow: the number alone
            dl.addText(glm::vec2(p.x + fs * 0.3f, p.y + fs * 0.3f), ui::srgb(1, 1, 1), label.c_str());
            if (hovered && gui::mousePos().x >= p.x && gui::mousePos().x <= q.x && gui::mousePos().y >= p.y && gui::mousePos().y <= q.y) {
                char t[160];
                std::snprintf(t, sizeof t, "%s: depth %d, key level %d, %d x %d cells at %d, %d", n.label.c_str(), n.depth, n.keyLevel, n.size.x, n.size.y, n.cell.x, n.cell.y);
                dl.addText(glm::vec2(gui::mousePos().x + 12.0f, gui::mousePos().y + 12.0f), ui::colour(ui::Colour::Cyan), t);
            }
            if (n.handEdits > 0) {
                const std::string e = std::to_string(n.handEdits) + " hand edit" + (n.handEdits > 1 ? "s" : "");
                dl.addText(glm::vec2(p.x, q.y + 2.0f), ui::colour(ui::Colour::Warn), e.c_str());
            }
            if (hovered && gui::mousePos().x >= p.x && gui::mousePos().x <= q.x && gui::mousePos().y >= p.y && gui::mousePos().y <= q.y) hoveredNode = int(i);
        }
        if (hoveredNode >= 0 && gui::isMouseClicked(kke::MouseButton::Left)) {
            const worldview::GraphNode& n = b.graph.nodes[size_t(hoveredNode)];
            v.node = hoveredNode;
            v.cell = n.cell + n.size / 2;
            v.key.clear();
        }
        char t[128];
        std::snprintf(t, sizeof t, "Graph   %zu rooms, %zu links   (%s)", b.graph.nodes.size(), b.graph.links.size(), b.graph.source.c_str());
        paneTitle(dl, lo, hi, t);
        dl.popClipRect();
    }

    // 2. The grid plan.
    {
        const glm::vec2 lo(origin.x + paneW + gap, origin.y), hi(lo.x + paneW, origin.y + paneH);
        gui::setCursorScreenPos(lo);
        gui::invisibleButton("##wbGrid", glm::vec2(paneW, paneH));
        const bool hovered = gui::isItemHovered();
        ui::tip("The world's grid from above: floors, rock, walls (white as made, yellow added, orange doors, red dashed taken out), items (teal) and "
                "the rule book's route (gold). Click a cell to pick it; hold Alt over a wall: Alt+click takes it out or puts it back, Alt+Shift+click makes a door.");
        dl.pushClipRect(lo, hi, true);
        dl.addRectFilled(lo, hi, ui::srgb(0.06f, 0.11f, 0.21f));
        const float top = fs * 1.8f;
        const float px = std::max(1.0f, std::min((paneW - fs) / float(std::max(1, l.width)), (paneH - top - fs * 0.5f) / float(std::max(1, l.height))));
        const glm::vec2 g0(lo.x + (paneW - px * float(l.width)) * 0.5f, lo.y + top + (paneH - top - px * float(l.height)) * 0.5f);
        auto cellLo = [&](int x, int y) { return glm::vec2(g0.x + float(x) * px, g0.y + float(y) * px); };
        auto toGrid = [&](const glm::vec2& xz) { // layout metres -> pane pixels
            return glm::vec2(g0.x + (xz.x / l.cell + float(l.width) * 0.5f) * px, g0.y + (xz.y / l.cell + float(l.height) * 0.5f) * px);
        };
        const worldview::GraphNode* pickedNode = v.node >= 0 && v.node < int(b.graph.nodes.size()) ? &b.graph.nodes[size_t(v.node)] : nullptr;
        // One rectangle per run of equal cells in a row (a 200 x 200 world was 40,000 rectangles a frame).
        for (int y = 0; y < l.height; ++y) {
            int x = 0;
            while (x < l.width) {
                const char c = l.at(x, y);
                uint32_t col = ui::srgb(0.10f, 0.12f, 0.18f);
                if (c == ',') col = ui::srgb(0.30f, 0.34f, 0.44f);
                else if (c == '+') col = ui::srgb(0.55f, 0.45f, 0.30f);
                else if (c != '#') col = ui::srgb(0.38f, 0.42f, 0.55f);
                int run = x + 1;
                while (run < l.width) {
                    const char d = l.at(run, y);
                    const uint32_t k = d == ',' ? 1u : d == '+' ? 2u : d != '#' ? 3u : 0u;
                    const uint32_t k0 = c == ',' ? 1u : c == '+' ? 2u : c != '#' ? 3u : 0u;
                    if (k != k0) break;
                    ++run;
                }
                dl.addRectFilled(cellLo(x, y), glm::vec2(g0.x + float(run) * px, g0.y + float(y + 1) * px), col);
                x = run;
            }
        }
        if (pickedNode)
            dl.addRectFilled(cellLo(pickedNode->cell.x, pickedNode->cell.y),
                              glm::vec2(g0.x + float(pickedNode->cell.x + pickedNode->size.x) * px, g0.y + float(pickedNode->cell.y + pickedNode->size.y) * px),
                              ui::colour(ui::Colour::Cyan, 0.22f));
        if (v.cell.x >= 0) {
            const glm::vec2 p = cellLo(v.cell.x, v.cell.y);
            dl.addRect(glm::vec2(p.x - 1, p.y - 1), glm::vec2(p.x + px + 1, p.y + px + 1), ui::colour(ui::Colour::Cyan), 0.0f, 2.0f);
        }
        // The rule book's route.
        for (size_t i = 1; i < l.route.size(); ++i) {
            const glm::vec2 a = cellLo(l.route[i - 1].x, l.route[i - 1].y), c = cellLo(l.route[i].x, l.route[i].y);
            dl.addLine(glm::vec2(a.x + px * 0.5f, a.y + px * 0.5f), glm::vec2(c.x + px * 0.5f, c.y + px * 0.5f), ui::colour(ui::Colour::Warn, 0.55f), std::max(1.0f, px * 0.15f));
        }
        const float thick = std::clamp(px * 0.22f, 1.5f, 5.0f);
        for (const blueprint::Edge& e : now.edges) {
            glm::vec2 a, c;
            blueprint::edgeLine(now, e, a, c);
            const bool edited = blueprint::stateOf(l.blueprint, edits, e.key()) == 2;
            uint32_t col = edited ? ui::colour(ui::Colour::Warn) : ui::srgb(0.96f, 0.97f, 1.0f, 0.95f);
            if (e.kind == blueprint::EdgeKind::Door) col = ui::colour(ui::Colour::Orange);
            if (e.key() == v.key) col = ui::colour(ui::Colour::Cyan);
            if (e.kind == blueprint::EdgeKind::Open) dashed(dl, toGrid(a), toGrid(c), ui::srgb(0.7f, 0.75f, 0.85f, 0.6f), 1.0f);
            else dl.addLine(toGrid(a), toGrid(c), col, e.key() == v.key ? thick + 2.0f : thick);
        }
        for (const std::string& key : edits.removed)
            if (const blueprint::Edge* e = l.blueprint.edge(key)) {
                glm::vec2 a, c;
                blueprint::edgeLine(l.blueprint, *e, a, c);
                const glm::vec2 pa = toGrid(a), pc = toGrid(c);
                dashed(dl, pa, pc, ui::colour(ui::Colour::Bad), thick + 1.0f);
                dl.addCircle(glm::vec2((pa.x + pc.x) * 0.5f, (pa.y + pc.y) * 0.5f), std::max(7.0f, px * 0.8f), key == v.key ? ui::colour(ui::Colour::Cyan) : ui::colour(ui::Colour::Bad), 0, 2.0f);
            }
        for (const blueprint::Item& it : now.items) {
            const glm::vec2 c = toGrid({ it.pos.x, it.pos.z });
            const float r = std::max(2.5f, px * 0.25f);
            dl.addQuadFilled(glm::vec2(c.x, c.y - r), glm::vec2(c.x + r, c.y), glm::vec2(c.x, c.y + r), glm::vec2(c.x - r, c.y), ui::colour(ui::Colour::Teal));
        }
        if (l.startCell.x >= 0) dl.addCircleFilled(glm::vec2(cellLo(l.startCell.x, l.startCell.y).x + px * 0.5f, cellLo(l.startCell.x, l.startCell.y).y + px * 0.5f), std::max(3.0f, px * 0.3f), ui::colour(ui::Colour::Good));
        if (l.endCell.x >= 0) dl.addCircleFilled(glm::vec2(cellLo(l.endCell.x, l.endCell.y).x + px * 0.5f, cellLo(l.endCell.x, l.endCell.y).y + px * 0.5f), std::max(3.0f, px * 0.3f), ui::colour(ui::Colour::Bad));
        if (hovered) {
            const glm::vec2 xz(((gui::mousePos().x - g0.x) / px - float(l.width) * 0.5f) * l.cell, ((gui::mousePos().y - g0.y) / px - float(l.height) * 0.5f) * l.cell);
            if (gui::keyAlt()) {
                const std::string key = blueprint::edgeKeyAt(now, xz);
                blueprint::Edge e;
                if (!key.empty() && blueprint::parseEdgeKey(key, e)) {
                    glm::vec2 a, c;
                    blueprint::edgeLine(now, e, a, c);
                    dl.addLine(toGrid(a), toGrid(c), ui::colour(ui::Colour::Cyan), thick + 3.0f);
                    dl.addText(glm::vec2(gui::mousePos().x + 12.0f, gui::mousePos().y - fs), ui::colour(ui::Colour::Cyan), key.c_str());
                    if (gui::isMouseClicked(kke::MouseButton::Left)) editKey(key, gui::keyShift());
                }
            } else if (gui::isMouseClicked(kke::MouseButton::Left)) {
                const glm::ivec2 c = worldview::cellAt(l, xz);
                if (c.x >= 0) {
                    pickCell(c);
                    const std::string key = blueprint::edgeKeyAt(now, xz, 0, 0.2f); // right on a wall: pick the wall too
                    if (!key.empty() && (now.edge(key) || edits.removed.count(key))) v.key = key;
                }
            }
        }
        char t[160];
        std::snprintf(t, sizeof t, "Grid   %d x %d cells of %.0f m   Alt+click a wall: out / back, Alt+Shift: door", l.width, l.height, double(l.cell));
        paneTitle(dl, lo, hi, t);
        dl.popClipRect();
    }

    // 3. The 3D world.
    {
        const glm::vec2 lo(origin.x + (paneW + gap) * 2.0f, origin.y), hi(lo.x + paneW, origin.y + paneH);
        gui::setCursorScreenPos(lo);
        gui::invisibleButton("##wb3d", glm::vec2(paneW, paneH), gui::ButtonFlags::MouseButtonLeft | gui::ButtonFlags::MouseButtonRight);
        const bool hovered = gui::isItemHovered();
        ui::tip("The world in 3D: floors, walls and doors, items, the colliders (cyan, gates orange) and the navmesh (green). Right-drag turns it, the wheel zooms. "
                "Click picks the cell under the mouse; Alt+click a wall takes it out or puts it back, Alt+Shift+click makes a door.");
        if (hovered && gui::isMouseDragging(kke::MouseButton::Right)) {
            v.yaw += gui::mouseDelta().x * 0.01f;
            v.pitch = std::clamp(v.pitch + gui::mouseDelta().y * 0.01f, glm::radians(10.0f), glm::radians(85.0f));
        }
        if (hovered && gui::mouseWheel() != 0.0f) v.zoom = std::clamp(v.zoom * std::pow(0.85f, gui::mouseWheel()), 0.2f, 3.0f);
        dl.pushClipRect(lo, hi, true);
        dl.addRectFilled(lo, hi, ui::srgb(0.04f, 0.05f, 0.09f));
        const float extent = std::max(float(std::max(l.width, l.height)) * l.cell, 4.0f);
        const float aspect0 = paneW / std::max(1.0f, paneH - fs * 1.5f);
        const float dist = extent * 0.5f / (std::tan(glm::radians(22.5f)) * std::clamp(aspect0, 0.4f, 1.0f)) * v.zoom; // the whole world in view
        const glm::vec3 target(0.0f);
        const glm::vec3 eye = target + glm::vec3(std::cos(v.pitch) * std::sin(v.yaw), std::sin(v.pitch), std::cos(v.pitch) * std::cos(v.yaw)) * dist;
        const float aspect = paneW / std::max(1.0f, paneH - fs * 1.5f);
        const glm::mat4 vp = glm::perspective(glm::radians(45.0f), aspect, dist * 0.02f, dist * 4.0f) * glm::lookAt(eye, target, glm::vec3(0, 1, 0));
        const float top = fs * 1.5f, h3 = paneH - top;
        auto project = [&](const glm::vec3& p, glm::vec2& out) {
            const glm::vec4 c = vp * glm::vec4(p, 1.0f);
            if (c.w <= 1e-4f) return false;
            out = glm::vec2(lo.x + (c.x / c.w * 0.5f + 0.5f) * paneW, lo.y + top + (0.5f - c.y / c.w * 0.5f) * h3);
            return true;
        };
        auto face = [&](const glm::vec3* q, uint32_t fill, uint32_t line) {
            glm::vec2 s[4];
            for (int i = 0; i < 4; ++i)
                if (!project(q[i], s[i])) return;
            if (fill) dl.addQuadFilled(s[0], s[1], s[2], s[3], fill);
            if (line) dl.addQuad(s[0], s[1], s[2], s[3], line);
        };
        auto wire = [&](const glm::vec3& a, const glm::vec3& c, uint32_t col) {
            const glm::vec3 p[8] = { { a.x, a.y, a.z }, { c.x, a.y, a.z }, { c.x, a.y, c.z }, { a.x, a.y, c.z }, { a.x, c.y, a.z }, { c.x, c.y, a.z }, { c.x, c.y, c.z }, { a.x, c.y, c.z } };
            glm::vec2 s[8];
            for (int i = 0; i < 8; ++i)
                if (!project(p[i], s[i])) return;
            static constexpr int e[24] = { 0, 1, 1, 2, 2, 3, 3, 0, 4, 5, 5, 6, 6, 7, 7, 4, 0, 4, 1, 5, 2, 6, 3, 7 };
            for (int i = 0; i < 24; i += 2) dl.addLine(s[e[i]], s[e[i + 1]], col, 1.0f);
        };
        const worldview::GraphNode* pickedNode = v.node >= 0 && v.node < int(b.graph.nodes.size()) ? &b.graph.nodes[size_t(v.node)] : nullptr;
        // Floors first, then the navmesh on them, then walls far to near (a painter's order).
        for (const Box& box : b.boxes) {
            if (box.kind != Box::Kind::Floor) continue;
            const glm::vec3 q[4] = { { box.lo.x, box.hi.y, box.lo.z }, { box.hi.x, box.hi.y, box.lo.z }, { box.hi.x, box.hi.y, box.hi.z }, { box.lo.x, box.hi.y, box.hi.z } };
            const bool inNode = pickedNode && box.cell.x >= pickedNode->cell.x && box.cell.y >= pickedNode->cell.y && box.cell.x < pickedNode->cell.x + pickedNode->size.x &&
                                box.cell.y < pickedNode->cell.y + pickedNode->size.y;
            const bool isCell = box.cell == v.cell;
            face(q, isCell ? ui::colour(ui::Colour::Cyan, 0.7f) : inNode ? ui::colour(ui::Colour::Cyan, 0.3f) : ui::srgb(0.30f, 0.33f, 0.42f), ui::srgb(0.2f, 0.22f, 0.3f, 0.6f));
        }
        if (v.navmesh)
            for (size_t i = 0; i + 2 < b.nav.size(); i += 3) {
                glm::vec2 s[3];
                if (project(b.nav[i], s[0]) && project(b.nav[i + 1], s[1]) && project(b.nav[i + 2], s[2])) {
                    dl.addTriangleFilled(s[0], s[1], s[2], ui::colour(ui::Colour::Good, 0.22f));
                    dl.addTriangle(s[0], s[1], s[2], ui::colour(ui::Colour::Good, 0.45f));
                }
            }
        std::vector<const Box*>& solid = v.sortCache.order;
        if (v.sortCache.yaw != v.yaw || v.sortCache.pitch != v.pitch || v.sortCache.zoom != v.zoom || v.sortCache.data != b.boxes.data() || v.sortCache.count != b.boxes.size()) {
            v.sortCache.yaw = v.yaw;
            v.sortCache.pitch = v.pitch;
            v.sortCache.zoom = v.zoom;
            v.sortCache.data = b.boxes.data();
            v.sortCache.count = b.boxes.size();
            solid.clear();
            for (const Box& box : b.boxes)
                if (box.kind == Box::Kind::Wall || box.kind == Box::Kind::Door || box.kind == Box::Kind::Window || box.kind == Box::Kind::Item) solid.push_back(&box);
            std::sort(solid.begin(), solid.end(), [&](const Box* a, const Box* c) {
                const glm::vec3 da = eye - (a->lo + a->hi) * 0.5f, dc = eye - (c->lo + c->hi) * 0.5f;
                return glm::dot(da, da) > glm::dot(dc, dc);
            });
        }
        for (const Box* box : solid) {
            uint32_t fill = ui::srgb(0.80f, 0.82f, 0.88f, 0.92f);
            if (box->kind == Box::Kind::Door) fill = ui::colour(ui::Colour::Orange, 0.9f);
            else if (box->kind == Box::Kind::Item) fill = ui::colour(ui::Colour::Teal, 0.95f);
            else if (blueprint::stateOf(l.blueprint, edits, box->key) == 2) fill = ui::colour(ui::Colour::Warn, 0.9f);
            if (box->key == v.key && !v.key.empty()) fill = ui::colour(ui::Colour::Cyan, 0.95f);
            const glm::vec3 a = box->lo, c = box->hi;
            const glm::vec3 faces[5][4] = {
                { { a.x, a.y, a.z }, { c.x, a.y, a.z }, { c.x, c.y, a.z }, { a.x, c.y, a.z } },
                { { a.x, a.y, c.z }, { c.x, a.y, c.z }, { c.x, c.y, c.z }, { a.x, c.y, c.z } },
                { { a.x, a.y, a.z }, { a.x, a.y, c.z }, { a.x, c.y, c.z }, { a.x, c.y, a.z } },
                { { c.x, a.y, a.z }, { c.x, a.y, c.z }, { c.x, c.y, c.z }, { c.x, c.y, a.z } },
                { { a.x, c.y, a.z }, { c.x, c.y, a.z }, { c.x, c.y, c.z }, { a.x, c.y, c.z } },
            };
            // Only the faces turned to the eye (outward normals of -z, +z, -x, +x, +y): half the polygons of a box.
            const glm::vec3 mid = (a + c) * 0.5f;
            static constexpr glm::vec3 kNormal[5] = { { 0, 0, -1 }, { 0, 0, 1 }, { -1, 0, 0 }, { 1, 0, 0 }, { 0, 1, 0 } };
            for (int f = 0; f < 5; ++f) {
                const glm::vec3 at = mid + kNormal[f] * (glm::abs(c - a) * 0.5f);
                if (glm::dot(kNormal[f], eye - at) <= 0.0f) continue;
                face(faces[f], f == 4 ? fill : (fill & 0x00FFFFFFu) | 0xC0000000u, ui::srgb(0.15f, 0.17f, 0.25f, 0.8f));
            }
        }
        // What was taken out by hand: a red frame where the wall stood.
        for (const std::string& key : edits.removed)
            if (const blueprint::Edge* e = l.blueprint.edge(key)) {
                glm::vec2 a2, c2;
                blueprint::edgeLine(l.blueprint, *e, a2, c2);
                const float tall = l.blueprint.storeyHeight > 0.0f ? l.blueprint.storeyHeight : 3.0f;
                wire(glm::vec3(std::min(a2.x, c2.x) - 0.1f, 0.0f, std::min(a2.y, c2.y) - 0.1f), glm::vec3(std::max(a2.x, c2.x) + 0.1f, tall, std::max(a2.y, c2.y) + 0.1f),
                     key == v.key ? ui::colour(ui::Colour::Cyan) : ui::colour(ui::Colour::Bad));
            }
        if (v.colliders)
            for (const Box& box : b.boxes)
                if (box.kind == Box::Kind::Collider || box.kind == Box::Kind::Gate)
                    wire(box.lo, box.hi, box.kind == Box::Kind::Gate ? ui::colour(ui::Colour::Orange, 0.9f) : ui::colour(ui::Colour::Cyan, 0.55f));
        if (l.hasSpawn) {
            glm::vec2 s{ 0.0f };
            if (project(l.spawn, s)) {
                dl.addCircleFilled(s, fs * 0.35f, ui::colour(ui::Colour::Good));
                dl.addText(glm::vec2(s.x + fs * 0.4f, s.y - fs * 0.5f), ui::colour(ui::Colour::Good), "spawn");
            }
        }
        // Mouse on the floor: the ray from the eye through it, met with y = 0.
        if (hovered) {
            const glm::mat4 inv = glm::inverse(vp);
            const float nx = (gui::mousePos().x - lo.x) / paneW * 2.0f - 1.0f, ny = 1.0f - (gui::mousePos().y - lo.y - top) / h3 * 2.0f;
            glm::vec4 n0 = inv * glm::vec4(nx, ny, -1.0f, 1.0f), n1 = inv * glm::vec4(nx, ny, 1.0f, 1.0f);
            const glm::vec3 p0 = glm::vec3(n0) / n0.w, p1 = glm::vec3(n1) / n1.w;
            if (std::abs(p1.y - p0.y) > 1e-5f) {
                const float t = -p0.y / (p1.y - p0.y);
                const glm::vec3 hit = p0 + (p1 - p0) * t;
                const glm::vec2 xz(hit.x, hit.z);
                if (gui::keyAlt()) {
                    const std::string key = blueprint::edgeKeyAt(now, xz);
                    if (!key.empty()) {
                        dl.addText(glm::vec2(gui::mousePos().x + 12.0f, gui::mousePos().y - fs), ui::colour(ui::Colour::Cyan), key.c_str());
                        if (gui::isMouseClicked(kke::MouseButton::Left)) editKey(key, gui::keyShift());
                    }
                } else if (gui::isMouseClicked(kke::MouseButton::Left)) {
                    const glm::ivec2 c = worldview::cellAt(l, xz);
                    if (c.x >= 0) pickCell(c);
                }
            }
        }
        char t[160];
        std::snprintf(t, sizeof t, "3D   %zu boxes%s%s   right-drag turns, wheel zooms", b.boxes.size(), v.colliders ? ", colliders" : "", v.navmesh ? ", navmesh" : "");
        paneTitle(dl, lo, hi, t);
        dl.popClipRect();
    }
    gui::setCursorScreenPos(glm::vec2(origin.x, origin.y + paneH));
    gui::dummy(glm::vec2(0.0f, 0.0f));
    gui::end();
}

} // namespace kke
