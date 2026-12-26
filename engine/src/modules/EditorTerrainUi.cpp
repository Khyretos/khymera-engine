// The editor's Terrain panel (task 63, docs/EDITOR.md "The Terrain panel"): a brush for the land a game's
// scripts made with terrain.create. Raise, Lower, Smooth, Flatten, Paint (a ground layer), Cut hole and
// Fill hole, with a ring in the scene view where the brush would land. Hold the left mouse button over the
// scene to work; Ctrl swaps Raise and Lower; [ and ] change the radius. Every stroke is one undo step.
// Save keeps the work in terrain_editor.kkterrain in the game's folder, and terrain.create puts it back
// on the land it makes the next run (when the size and place match).
//
// Test hook: KHY_EDITOR_TERRAIN=mode:x:z:radius[:strength[:layer]],... makes those strokes by itself once the
// terrain exists (one a frame), opens the panel and leaves the ring where the last stroke was, for pictures.
// The word closeup (or closeup:top) puts the free camera close on the land the strokes touched. The words undo, redo and save may stand among the strokes (raise:...,undo shows the stroke taken back).
#include "khy/modules/EditorModule.h"
#include "khy/Parse.h"

#include "EditorWindows.h"
#include "khy/Application.h"
#include "khy/DevTools.h"
#include "khy/EditorIcons.h"
#include "khy/EditorUi.h"
#include "khy/EditorView.h"
#include "khy/GameData.h"
#include "khy/Log.h"
#include "khy/Picking.h"
#include "khy/ProjectHistory.h"
#include "khy/GrassField.h"
#include "khy/ScriptTerrain.h"
#include "khy/TerrainBrush.h"
#include "khy/Text.h"
#include "khy/modules/ScriptModule.h"

#include "khy/Gui.h"


#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <string>

namespace khy {

namespace tb = ui::icons::tb;

namespace {

// The part of a whole-land copy that lies inside `r`.
Terrain::Patch cropPatch(const Terrain::Patch& whole, const Terrain::Rect& r) {
    Terrain::Patch p;
    p.rect = r;
    const int w = whole.rect.x1 - whole.rect.x0 + 1;
    for (int z = r.z0; z <= r.z1; ++z)
        for (int x = r.x0; x <= r.x1; ++x) {
            const size_t i = size_t(z - whole.rect.z0) * size_t(w) + size_t(x - whole.rect.x0);
            p.heights.push_back(whole.heights[i]);
            p.weights.push_back(whole.weights[i]);
            p.holes.push_back(whole.holes[i]);
        }
    return p;
}

uint32_t modeColour(TerrainBrushMode m) {
    switch (m) {
    case TerrainBrushMode::Raise: return ui::colour(ui::Colour::Orange);
    case TerrainBrushMode::Lower: return ui::colour(ui::Colour::Lilac);
    case TerrainBrushMode::Paint: return ui::colour(ui::Colour::Warn);
    default: return ui::colour(ui::Colour::Orange, 0.9f);
    }
}

} // namespace

bool EditorModule::showTerrain() {
    m_showTerrain = true;
    focusWindow(editor_windows::kTerrain);
    return true;
}

ScriptTerrain* EditorModule::scriptTerrain() const {
    auto* scripts = m_app ? m_app->getModule<ScriptModule>() : nullptr;
    ScriptTerrain* st = scripts ? scripts->terrain() : nullptr;
    return st && st->terrain() ? st : nullptr;
}

void EditorModule::terrainBegin(ScriptTerrain& st, float flattenHeight) {
    Terrain& t = *st.terrain();
    Terrain::Rect all;
    all.x1 = all.z1 = t.samples() - 1;
    st.beginStrokes(); // so a changed setting can make other hills under them (ScriptTerrain::remake)
    m_terrainBefore = t.copyPatch(all);
    m_terrainRect = Terrain::Rect{};
    m_terrainStroking = true;
    if (!m_brush.flattenKeepsLevel) m_brush.flattenHeight = flattenHeight; // a typed level stays (G961)
}

void EditorModule::terrainDab(ScriptTerrain& st, const glm::vec3& at, float seconds) {
    const Terrain::Rect r = applyBrush(*st.terrain(), m_brush, at, seconds);
    if (r.empty()) return;
    m_terrainRect.add(r);
    st.edited(r);
}

void EditorModule::terrainEnd(ScriptTerrain& st, const std::string& label) {
    m_terrainStroking = false;
    if (m_terrainRect.empty()) return;
    Terrain& t = *st.terrain();
    const Terrain::Patch before = cropPatch(m_terrainBefore, m_terrainRect), after = t.copyPatch(m_terrainRect);
    m_terrainBefore = Terrain::Patch{};
    ScriptModule* scripts = m_app->getModule<ScriptModule>();
    // As a difference: a stroke taken back after the land was made again takes only itself back, not the old hills.
    auto put = [scripts](const Terrain::Patch& from, const Terrain::Patch& to) {
        ScriptTerrain* now = scripts ? scripts->terrain() : nullptr;
        if (!now || !now->terrain()) return;
        now->beginStrokes();
        now->edited(now->terrain()->putDifference(from, to));
    };
    m_undo.push({ label.empty() ? std::string("Terrain: ") + terrainBrushName(m_brush.mode) : label, [put, before, after] { put(after, before); },
                  [put, before, after] { put(before, after); } });
    m_terrainEdited = true;
    m_terrainRect = Terrain::Rect{};
}

bool EditorModule::terrainSave(std::string* message) {
    ScriptTerrain* st = scriptTerrain();
    std::string where, err;
    if (!st) {
        if (message) *message = "No terrain to save.";
        return false;
    }
    if (!st->saveEdits(&where, &err)) {
        if (message) *message = "Terrain not saved: " + err;
        return false;
    }
    m_terrainEdited = false;
    if (message) *message = "Saved the terrain to " + where;
    return true;
}

void EditorModule::terrainOverlay(gui::DrawList dl, const glm::mat4& viewProj, const glm::vec4& rect) {
    ScriptTerrain* st = scriptTerrain();
    // Only while its panel shows (editor usability log 19 Dec row 4: with the Terrain tab behind another, a plain
    // click to pick something raised the land). Escape over the scene view puts the brush down.
    if (st && m_showTerrain && m_brushOn && m_terrainTabShown && !m_terrainStroking && gui::isKeyPressed(khy::Key::Escape, false) &&
        gui::mousePos().x >= rect.x && gui::mousePos().y >= rect.y && gui::mousePos().x < rect.x + rect.z && gui::mousePos().y < rect.y + rect.w) {
        m_brushOn = false;
        m_status = "Terrain brush off: clicks pick again. Brush on in the Terrain panel turns it back on.";
        m_statusUntil = float(gui::time()) + 5.0f;
    }
    if (!st || !m_showTerrain || !m_brushOn || !m_terrainTabShown) {
        m_terrainRing = false;
        if (m_terrainStroking && st) terrainEnd(*st);
        return;
    }
    Terrain& t = *st->terrain();
    const bool mouseIn = gui::mousePos().x >= rect.x && gui::mousePos().y >= rect.y && gui::mousePos().x < rect.x + rect.z && gui::mousePos().y < rect.y + rect.w;
    const bool canWork = mouseIn && !m_flying && !m_gameInput && !gui::wantCaptureMouse();
    glm::mat4 view, proj;
    if (canWork && viewMatrices(view, proj)) {
        const glm::vec2 local((gui::mousePos().x - m_sceneUi.x) / std::max(m_sceneUi.z, 1.0f), (gui::mousePos().y - m_sceneUi.y) / std::max(m_sceneUi.w, 1.0f));
        const Ray ray = screenToRay(local, glm::vec2(1.0f), view, proj);
        glm::vec3 hit;
        m_terrainRing = rayTerrain(t, ray.origin, ray.direction, 2000.0f, hit);
        if (m_terrainRing) m_terrainAt = hit;
    } else if (!m_terrainScripted) {
        m_terrainRing = false;
    }
    // Radius keys.
    if (canWork) {
        if (gui::isKeyPressed(khy::Key::LeftBracket)) m_brush.radius = std::max(1.0f, m_brush.radius * 0.8f);
        if (gui::isKeyPressed(khy::Key::RightBracket)) m_brush.radius = std::min(128.0f, m_brush.radius * 1.25f);
    }
    // The stroke.
    const bool down = canWork && m_terrainRing && gui::isMouseDown(khy::MouseButton::Left) && !gui::gizmo::isUsing();
    if (down) {
        const TerrainBrushMode shown = m_brush.mode;
        if (gui::keyCtrl() && (shown == TerrainBrushMode::Raise || shown == TerrainBrushMode::Lower))
            m_brush.mode = shown == TerrainBrushMode::Raise ? TerrainBrushMode::Lower : TerrainBrushMode::Raise;
        if (!m_terrainStroking) terrainBegin(*st, m_brush.flattenKeepsLevel ? m_brush.flattenHeight : m_terrainAt.y);
        terrainDab(*st, m_terrainAt, gui::deltaTime());
        m_brush.mode = shown;
        m_click.reset(); // this press worked the land, it doesn't pick
    } else if (m_terrainStroking) {
        terrainEnd(*st);
    }
    if (!m_terrainRing) return;
    // The ring: the brush's reach, and the half-strength core.
    auto ring = [&](float radius, uint32_t col, float thick) {
        glm::vec2 prev{};
        bool havePrev = false;
        constexpr int kSegments = 64;
        for (int i = 0; i <= kSegments; ++i) {
            const float a = float(i) / float(kSegments) * 6.2831853f;
            glm::vec3 p(m_terrainAt.x + std::cos(a) * radius, 0.0f, m_terrainAt.z + std::sin(a) * radius);
            p.y = t.contains(p.x, p.z) ? t.heightAt(p.x, p.z) + 0.15f : m_terrainAt.y;
            glm::vec2 at;
            const bool ok = editor::projectPoint(viewProj, rect, p, at);
            if (ok && havePrev) dl.addLine(glm::vec2(prev.x, prev.y), glm::vec2(at.x, at.y), col, thick);
            prev = at;
            havePrev = ok;
        }
    };
    const uint32_t col = modeColour(m_brush.mode);
    ring(m_brush.radius, col, 2.0f);
    ring(m_brush.radius * 0.5f, ui::colour(ui::Colour::Orange, 0.35f), 1.0f);
}

void EditorModule::terrainPanel() {
    ScriptTerrain* st = scriptTerrain();
    // The hook: strokes made by themselves, one a frame once the land exists.
    if (!m_terrainHookRead) {
        m_terrainHookRead = true;
        if (const char* h = dev::env("KHY_EDITOR_TERRAIN"); h && *h) {
            std::stringstream all(h);
            std::string one;
            while (std::getline(all, one, ',')) m_terrainScript.push_back(one);
            m_showTerrain = true;
            m_brushOn = true;
            m_terrainScripted = true;
        }
    }
    if (st && !m_terrainScript.empty() && m_open && ++m_terrainFrames > 20) {
        std::vector<std::string> f;
        std::stringstream ss(m_terrainScript.front());
        std::string part;
        while (std::getline(ss, part, ':')) f.push_back(part);
        m_terrainScript.erase(m_terrainScript.begin());
        focusWindow(editor_windows::kTerrain);
        TerrainBrushMode mode;
        if (f.size() == 1 && f[0] == "undo") {
            undo();
        } else if (f.size() == 1 && f[0] == "redo") {
            redo();
        } else if (f.size() == 1 && f[0] == "save") {
            terrainSave(&m_terrainMsg);
        } else if (!f.empty() && f[0] == "closeup") {
            // The free camera close on the land the strokes touched: a slanted view (closeup:top looks straight down).
            if (m_terrainBoxLo.x <= m_terrainBoxHi.x) {
                if (!m_freeCam) setFreeCamera(true);
                const float aspect = m_sceneRect.h > 0.0f ? m_sceneRect.w / m_sceneRect.h : 16.0f / 9.0f;
                if (f.size() > 1 && f[1] == "top") m_fly.lookDown(m_terrainBoxLo, m_terrainBoxHi, m_app->gameCamera().fovDegrees, aspect);
                else m_fly.frameTight(m_terrainBoxLo, m_terrainBoxHi, m_app->gameCamera().fovDegrees, aspect, 0.85f);
            }
        } else if (f.size() >= 4 && terrainBrushFromName(f[0], mode)) {
            m_brush.mode = mode;
            const float x = float(khy::toDouble(f[1].c_str())), z = float(khy::toDouble(f[2].c_str()));
            m_brush.radius = float(khy::toDouble(f[3].c_str()));
            if (f.size() > 4) m_brush.strength = float(khy::toDouble(f[4].c_str()));
            if (f.size() > 5) m_brush.layer = std::clamp(khy::toInt(f[5].c_str()), 0, Terrain::kLayers - 1);
            const glm::vec3 at(x, st->terrain()->heightAt(x, z), z);
            m_terrainBoxLo = glm::min(m_terrainBoxLo, glm::vec3(x - m_brush.radius, at.y - 2.0f, z - m_brush.radius));
            m_terrainBoxHi = glm::max(m_terrainBoxHi, glm::vec3(x + m_brush.radius, at.y + 8.0f, z + m_brush.radius));
            terrainBegin(*st, m_brush.flattenKeepsLevel ? m_brush.flattenHeight : at.y);
            for (int i = 0; i < 20; ++i) terrainDab(*st, at, 0.1f); // two seconds of holding the button
            terrainEnd(*st);
            m_terrainAt = at;
            m_terrainRing = true;
        } else {
            log::get(name())->warn("KHY_EDITOR_TERRAIN: '{}' is not mode:x:z:radius[:strength[:layer]]", m_terrainScript.empty() ? part : f.empty() ? part : f[0]);
        }
    }
    m_terrainTabShown = false;
    if (!m_showTerrain) return;
    const std::string title = std::string(ui::utf8(tb::World).s) + "  Terrain" + editor_windows::kTerrain;
    if (!gui::begin(title.c_str(), &m_showTerrain)) {
        gui::end();
        return;
    }
    m_terrainTabShown = true; // drawn: the brush works in the scene view (terrainOverlay)
    if (!st) {
        ui::emptyState(tb::World, "No terrain yet",
                       "Terrain is the ground of a big outdoor world: hills, valleys and painted grass, rock and sand. A script makes it "
                       "with terrain.create; then you shape and paint it here with the mouse.");
        showMeHow("terrain.create");
        gui::end();
        return;
    }
    Terrain& t = *st->terrain();
    gui::checkbox("Brush on", &m_brushOn);
    ui::itemTip("While it is on, the left mouse button in the scene view works the land and does not pick. Off: the scene view picks again.");
    gui::sameLine();
    ui::tip("Hold the left button over the land. Ctrl swaps Raise and Lower. [ and ] make the brush smaller and bigger.");
    ui::hintf("Hold the left button over the land. Ctrl: Raise <-> Lower. [ ]: radius.");
    const TerrainBrushMode modes[] = { TerrainBrushMode::Raise,  TerrainBrushMode::Lower,   TerrainBrushMode::Smooth, TerrainBrushMode::Flatten,
                                       TerrainBrushMode::Paint, TerrainBrushMode::CutHole, TerrainBrushMode::FillHole };
    for (size_t i = 0; i < std::size(modes); ++i) {
        if (i) gui::sameLine();
        if (gui::radioButton(terrainBrushName(modes[i]), m_brush.mode == modes[i])) m_brush.mode = modes[i];
    }
    ui::tip("Raise and Lower move the ground; Smooth evens it out; Flatten levels it to the height where the stroke began; "
            "Paint puts down a ground layer; Cut hole and Fill hole make a gap (a cave mouth) or close it.");
    ui::fieldLabel("Radius (m)");
    gui::sliderFloat("##radius (m)", &m_brush.radius, 1.0f, 128.0f, "%.1f");
    ui::itemTip("How far the brush reaches. It fades to nothing at the rim.");
    ui::fieldLabel("Strength");
    gui::sliderFloat("##strength", &m_brush.strength, 0.0f, 1.0f, "%.2f");
    ui::itemTip("How hard it works. Raise and Lower: strength x the speed below, every second the button is held.");
    ui::fieldLabel("Raise speed (m/s)");
    gui::sliderFloat("##raise speed (m/s)", &m_brush.metresPerSecond, 0.5f, 30.0f, "%.1f");
    ui::itemTip("Metres a second Raise and Lower move the middle of the brush at full strength.");
    if (m_brush.mode == TerrainBrushMode::Paint) {
        for (int i = 0; i < Terrain::kLayers; ++i) {
            if (i) gui::sameLine();
            const std::string label = (t.layers[size_t(i)].name.empty() ? "layer " + std::to_string(i) : t.layers[size_t(i)].name) + "##l" + std::to_string(i);
            if (gui::radioButton(label.c_str(), m_brush.layer == i)) m_brush.layer = i;
        }
        ui::tip("The ground layer Paint puts down (the terrain's four layers, set by terrain.create{layers = ...}).");
    }
    if (m_brush.mode == TerrainBrushMode::Flatten) {
        // G961: the level is typed (a text box with - and + steps; the drag field took only drags), and a typed level is
        // kept: every stroke levels to it until "From the first spot" is on again.
        ui::fieldLabel("Level (m)");
        double level = double(m_brush.flattenHeight);
        if (gui::inputDouble("##level (m)", &level, 0.1, 1.0, "%.2f")) {
            m_brush.flattenHeight = float(level);
            m_brush.flattenKeepsLevel = true;
        }
        ui::itemTip(m_brush.flattenKeepsLevel ? "The world height Flatten levels to: every stroke goes to this level."
                                              : "The world height Flatten levels to. Each stroke takes the height under its first spot; type a level to keep it.");
        bool fromSpot = !m_brush.flattenKeepsLevel;
        if (gui::checkbox("From the first spot##flattenSpot", &fromSpot)) m_brush.flattenKeepsLevel = !fromSpot;
        ui::itemTip("On: each stroke levels to the height under its first spot. Off: to the level typed above.");
    }
    gui::separator();
    // Only the land's own steps (G925: this Undo took back a move made elsewhere, as it shared Ctrl+Z's list): greyed when
    // the next step is something else, and its tip says what that is.
    auto landStep = [](const std::string& label) { return label.rfind("Terrain", 0) == 0; };
    const std::string undoNext = m_undo.undoLabel(), redoNext = m_undo.redoLabel();
    const bool canUndoLand = m_undo.canUndo() && landStep(undoNext), canRedoLand = m_undo.canRedo() && landStep(redoNext);
    const std::string undoTip = canUndoLand          ? "Takes back " + undoNext + " (Ctrl+Z does the same)."
                                : m_undo.canUndo() ? "Greyed: the last change was \"" + undoNext + "\", not the land. Edit > Undo (Ctrl+Z) takes that back."
                                                   : std::string("Greyed: no change to take back yet.");
    const std::string redoTip = canRedoLand          ? "Does " + redoNext + " again (Ctrl+Y does the same)."
                                : m_undo.canRedo() ? "Greyed: the next step to redo is \"" + redoNext + "\", not the land. Edit > Redo (Ctrl+Y) does it."
                                                   : std::string("Greyed: Undo has taken nothing back to put back.");
    gui::beginDisabled(!canUndoLand); // greyed with nothing of the land's to take back (U3 sweep b54)
    if (ui::button(tb::ArrowBackUp, "Undo", undoTip.c_str())) undo();
    gui::endDisabled();
    gui::sameLine();
    gui::beginDisabled(!canRedoLand);
    if (ui::button(tb::ArrowForwardUp, "Redo", redoTip.c_str())) redo();
    gui::endDisabled();
    gui::sameLine();
    if (ui::button(tb::DeviceFloppy, "Save terrain", "Keeps the heights, paint and holes in terrain_editor.kkterrain in the game's folder. terrain.create puts them back next run.")) {
        std::string msg;
        terrainSave(&msg);
        m_terrainMsg = msg;
    }
    if (!m_terrainMsg.empty()) gui::textWrapped("%s", m_terrainMsg.c_str());
    if (GrassField* grass = st->blades(); grass && gui::collapsingHeader("Grass blades")) {
        // The look of terrain.blades{...} (khy::GrassField), changed live; the game's script sets it again next run.
        GrassSettings g = grass->settings();
        bool changed = false;
        auto slider = [&](const char* label, float* v, float lo, float hi, const char* tipText) {
            ui::fieldLabel(label);
            changed |= gui::sliderFloat((std::string("##grass ") + label).c_str(), v, lo, hi, "%.3f");
            ui::itemTip("%s", tipText);
        };
        slider("Density (blades/m2)", &g.density, 1.0f, 120.0f, "Blades on a square metre near the camera.");
        slider("Height (m)", &g.height, 0.05f, 2.0f, "A blade's height where the grass layer is fully painted.");
        slider("Height spread", &g.heightSpread, 0.0f, 0.9f, "How much one blade's height differs from the next (share).");
        slider("Width (m)", &g.width, 0.005f, 0.2f, "A blade's width at its root.");
        slider("Bend", &g.bend, 0.0f, 2.0f, "How much a blade curves over.");
        slider("Tilt", &g.tilt, 0.0f, 2.0f, "How far a tip leans from upright.");
        slider("Clump size (m)", &g.clumpSize, 0.2f, 10.0f, "One clump's size: its blades share a height and colour and lean together.");
        slider("Clump pull", &g.clumpPull, 0.0f, 1.0f, "How much a clump's blades face its middle.");
        slider("Clump height", &g.clumpHeight, 0.0f, 0.9f, "How much clumps differ in height.");
        slider("Dry clumps", &g.dry, 0.0f, 1.0f, "Share of clumps that lean to the dry colour.");
        slider("Translucency", &g.translucency, 0.0f, 2.0f, "Sun through the blades, seen against it.");
        slider("Wind", &g.wind, 0.0f, 4.0f, "How much the wind moves them (0 still).");
        slider("Reach (m)", &g.radius, 5.0f, 200.0f, "Drawn this far from the camera.");
        slider("All blades to (m)", &g.fullDensityTo, 0.0f, 100.0f, "Every blade out to here; fewer, wider ones from there to the reach.");
        ui::fieldLabel("Root colour");
        changed |= gui::colorEdit3("##grass root", &g.rootColor.x);
        ui::fieldLabel("Tip colour");
        changed |= gui::colorEdit3("##grass tip", &g.tipColor.x);
        ui::fieldLabel("Dry colour");
        changed |= gui::colorEdit3("##grass dry", &g.dryColor.x);
        if (changed) grass->setSettings(g);
            gui::textDisabled("%zu chunks, %zu blades, %zu drawn", grass->chunks(), grass->blades(), grass->drawnBlades());
        ui::hintf("Copy these into the game's terrain.blades{...} to keep them.");
    }
    gui::separator();
    gui::textDisabled("%d x %d samples, %.0f m, %.2f m apart%s", t.samples(), t.samples(), double(t.size()), double(t.spacing()),
                        m_terrainEdited ? ", changed since saved" : "");
    gui::textDisabled("work file: %s", st->editsFile().string().c_str());
    gui::end();
}

// ---- The Terrain row (19 Dec, Kees: "if terrain is generated ... a script icon that says terrain, so one can know that
// the terrain has been generated from a script ... adjust some parameters, the position, the size, the mountains") ----

std::string EditorModule::terrainOwnerOf(uint32_t body) const {
    const ScriptTerrain* st = scriptTerrain();
    return st && body != 0xffffffffu && st->collisionBody() == body ? st->owner() : std::string();
}

namespace {

// The script file a terrain owner names, as a path the Code view opens ("" when it is not there).
std::string terrainScriptPath(const ScriptModule& scripts, const std::string& owner) {
    if (owner.empty()) return {};
    std::error_code ec;
    if (std::filesystem::exists(owner, ec)) return owner; // (the path the script was run from)
    std::filesystem::path p(owner);
    if (p.is_relative()) p = std::filesystem::path(scripts.scriptsDir()) / p;
    return std::filesystem::exists(p, ec) ? p.string() : std::string();
}

// The line of terrain.create in a script (1 when it is not found): where Open script puts the view.
int terrainCreateLine(const std::string& file) {
    std::ifstream in(file);
    std::string line;
    for (int n = 1; std::getline(in, line); ++n)
        if (line.find("terrain.create") != std::string::npos) return n;
    return 1;
}

// terrain.create's from = "data/land.json#/town1" as the data name ("land") and the JSON pointer in it ("/town1").
bool terrainFrom(const std::string& from, std::string& name, std::string& pointer) {
    const size_t hash = from.find('#');
    std::string file = from.substr(0, hash);
    pointer = hash == std::string::npos ? std::string() : from.substr(hash + 1);
    if (file.rfind("data/", 0) == 0) file = file.substr(5);
    if (const size_t dot = file.rfind('.'); dot != std::string::npos && file.find('/', dot) == std::string::npos) file = file.substr(0, dot);
    name = file;
    return GameData::validName(name) && (pointer.empty() || pointer[0] == '/');
}

} // namespace

bool EditorModule::terrainRemake(std::string* message) {
    auto* scripts = m_app ? m_app->getModule<ScriptModule>() : nullptr;
    const ScriptTerrain* st = scriptTerrain();
    m_terrainRemakeAt = -1.0;
    if (!scripts || !st) {
        if (message) *message = "There is no land made by a script to make again.";
        return false;
    }
    const uint32_t before = st->collisionBody();
    const bool picked = m_hasSelection && m_selected.kind == Item::Kind::Body &&
                        (m_selected.id == before || m_selected.label.rfind("Terrain (", 0) == 0);
    std::string why;
    const bool ok = scripts->remakeTerrain(&why);
    // The land is a new body now: its row stays picked.
    if (const ScriptTerrain* now = scriptTerrain(); ok && picked && now) m_selected.id = now->collisionBody();
    if (message) *message = ok ? "The land was made again with its settings as they are now." : "Could not make the land again: " + why;
    return ok;
}

void EditorModule::terrainRemakeWhenDue() {
    if (m_terrainRemakeAt < 0.0 || gui::time() < m_terrainRemakeAt) return;
    if (gui::isMouseDown(khy::MouseButton::Left)) return; // still dragging: once it is let go
    std::string msg;
    terrainRemake(&msg);
    m_status = msg;
    m_statusUntil = float(gui::time()) + 4.0f;
}

void EditorModule::terrainInspector() {
    auto* scripts = m_app ? m_app->getModule<ScriptModule>() : nullptr;
    ScriptTerrain* st = scriptTerrain();
    if (!scripts || !st) return;
    const std::string file = std::filesystem::path(st->owner()).filename().string();
    const std::string summary = "made by " + file;
    if (!ui::section(tb::Mountain, "Terrain generator", true,
                     "How the script made this land (terrain.create): change a setting and the land is made again at once, with "
                     "that change. It is kept with the scene (Save), or in the game's own data file when the script reads its "
                     "settings from one.",
                     summary.c_str()))
        return;
    const std::string path = terrainScriptPath(*scripts, st->owner());
    ui::pushIconTint(ui::colour(ui::Colour::Orange)); // the tree's script mark, the same colour
    gui::beginDisabled(path.empty());
    if (ui::button(tb::FileCode, ("Made by " + file).c_str(),
                   "Opens the script that makes this land in the Code view, at its terrain.create line: the place to change "
                   "anything these rows don't show (its textures, grass, what is scattered on it)."))
        showCodeAt(path, terrainCreateLine(path), 1);
    gui::endDisabled();
    ui::popIconTint();
    gui::sameLine();
    if (ui::button(tb::Refresh, "Make again", "Makes the land again now, from its script, with the settings below. Hand brush work "
                                              "(the Terrain panel) stays when the land keeps its place, size and detail.")) {
        std::string msg;
        terrainRemake(&msg);
        m_status = msg;
        m_statusUntil = float(gui::time()) + 4.0f;
    }
    std::string dataName, pointer;
    if (!st->from().empty() && terrainFrom(st->from(), dataName, pointer)) {
        // The game keeps these settings in its own data (KD's data/land.json): the rows edit that file, and the game
        // makes its land again when it reads the change.
        GameData* store = scripts->gameData();
        if (store && m_terrainDataFrom != st->from()) {
            m_terrainDataFrom = st->from();
            m_terrainDataProps.clear();
            const std::filesystem::path folder = scripts->projectFolder();
            m_terrainData.beforeFirstWrite = [folder](const std::filesystem::path& f) {
                std::error_code ec;
                const std::string rel = std::filesystem::relative(f, folder, ec).generic_string();
                if (!ec && !rel.empty() && rel.rfind("..", 0) != 0) project::snapshots::keep(folder, rel, "before a Terrain change");
            };
            std::string why;
            if (m_terrainData.open(*store, dataName, &why)) m_terrainDataProps = m_terrainData.props(pointer);
            else m_status = "Terrain data: " + why;
        } else if (store && m_terrainData.refresh()) {
            m_terrainDataProps = m_terrainData.props(pointer);
        }
        gui::textDisabled("Its settings are in data/%s.json at %s.", dataName.c_str(), pointer.empty() ? "the top" : pointer.c_str());
        if (m_terrainDataProps.empty()) ui::hint("No values there yet (or the file could not be read): the script's own numbers are used.");
        else propertyGrid(m_terrainDataProps, "Terrain");
        if (const std::string error = m_terrainData.lastError(); !error.empty()) m_status = "Terrain data not saved: " + error;
        if (!scripts->terrainSettings().empty()) {
            ui::hint("Older editor changes from the scene still win over that file.");
            if (ui::button(tb::Eraser, "Drop the scene's changes", "Takes the scene's own changes to the land away, so the data file alone says how it is made."))
                terrainStep("terrain.clear=all"); // (one undo step, made again a moment later)
        }
        ui::endSection();
        return;
    }
    // Any other game: the settings terrain.create was given, each changed here and kept with the scene ("terrain" in
    // editor_placed.json); the reset arrow goes back to the script's own number.
    std::vector<editor::Prop> rows;
    const auto& made = st->madeWith();
    const auto& given = st->given();
    for (const ScriptTerrain::Setting& set : ScriptTerrain::settings()) {
        const auto m = made.find(set.key);
        if (m == made.end() || m->second.size() != size_t(set.count)) continue; // (a picture's or saved land has fewer)
        editor::Prop p;
        p.section = "Made with";
        p.name = set.label;
        p.tip = std::string(set.tip) + " (terrain.create " + set.key + ")";
        p.unit = set.unit;
        p.min = set.min;
        p.max = set.max;
        p.kind = set.flag ? editor::PropKind::Bool : set.count == 3 ? editor::PropKind::Vec3 : set.whole ? editor::PropKind::Int : editor::PropKind::Float;
        p.speed = set.whole ? 0.2f : std::max(0.01f, (set.max - set.min) / 500.0f);
        p.kept = "Kept with the scene (Save); the land is made again a moment after the change.";
        const std::string key = set.key;
        const int count = set.count;
        auto toValue = [kind = p.kind](const std::vector<float>& v) -> editor::PropValue {
            if (kind == editor::PropKind::Bool) return v[0] != 0.0f;
            if (kind == editor::PropKind::Vec3) return glm::vec3(v[0], v[1], v[2]);
            if (kind == editor::PropKind::Int) return int(std::lround(v[0]));
            return v[0];
        };
        p.get = [scripts, key, count, toValue, fallback = m->second] {
            const auto& changed = scripts->terrainSettings();
            const auto it = changed.find(key);
            return toValue(it != changed.end() && it->second.size() == size_t(count) ? it->second : fallback);
        };
        std::vector<float> own = m->second;
        if (const auto g = given.find(set.key); g != given.end() && g->second.size() == size_t(count)) own = g->second;
        p.reset = toValue(own);
        p.set = [this, scripts, key, own](const editor::PropValue& v) {
            std::vector<float> values;
            if (const bool* b = std::get_if<bool>(&v)) values = { *b ? 1.0f : 0.0f };
            else if (const int* i = std::get_if<int>(&v)) values = { float(*i) };
            else if (const float* f = std::get_if<float>(&v)) values = { *f };
            else if (const glm::vec3* g = std::get_if<glm::vec3>(&v)) values = { g->x, g->y, g->z };
            if (values.empty()) return;
            scripts->setTerrainSetting(key, values == own ? std::vector<float>() : values); // back to the script's own: no change kept
            m_terrainRemakeAt = gui::time() + 0.6;
        };
        rows.push_back(std::move(p));
    }
    if (rows.empty()) ui::hint("This land came from a picture or a saved terrain: the script's terrain.create line says how.");
    else propertyGrid(rows, "Terrain");
    ui::hint("A new place, size or detail makes a new land: brush work from the Terrain panel is left out of it.");
    ui::endSection();
}

bool EditorModule::terrainStep(const std::string& step) {
    auto* scripts = m_app ? m_app->getModule<ScriptModule>() : nullptr;
    if (!scripts || !scriptTerrain()) return false;
    const size_t eq = step.find('=');
    const std::string what = step.substr(0, eq), arg = eq == std::string::npos ? std::string() : step.substr(eq + 1);
    auto known = [](const std::string& key) -> const ScriptTerrain::Setting* {
        for (const ScriptTerrain::Setting& s : ScriptTerrain::settings())
            if (key == s.key) return &s;
        return nullptr;
    };
    if (what == "terrain.set") { // terrain.set=size:300, terrain.set=pos:-150,0,-150
        const size_t colon = arg.find(':');
        const ScriptTerrain::Setting* s = colon == std::string::npos ? nullptr : known(arg.substr(0, colon));
        if (!s) return false;
        std::vector<float> values;
        std::stringstream in(arg.substr(colon + 1));
        for (std::string part; std::getline(in, part, ',');) values.push_back(float(khy::toDouble(part.c_str())));
        if (values.size() != size_t(s->count)) return false;
        const std::string key = s->key;
        const auto& had = scripts->terrainSettings();
        const auto was = had.find(key);
        const std::vector<float> before = was == had.end() ? std::vector<float>() : was->second;
        auto put = [this, key](const std::vector<float>& v) {
            if (auto* sm = m_app->getModule<ScriptModule>()) sm->setTerrainSetting(key, v);
            m_terrainRemakeAt = gui::time() + 0.6;
        };
        put(values);
        m_undo.push({ std::string("Terrain: ") + s->label, [put, before] { put(before); }, [put, values] { put(values); } });
        return true;
    }
    if (what == "terrain.clear") {
        const std::map<std::string, std::vector<float>> before = scripts->terrainSettings();
        auto put = [this](const std::map<std::string, std::vector<float>>& all) {
            auto* sm = m_app->getModule<ScriptModule>();
            if (!sm) return;
            for (const ScriptTerrain::Setting& s : ScriptTerrain::settings()) {
                const auto it = all.find(s.key);
                sm->setTerrainSetting(s.key, it == all.end() ? std::vector<float>() : it->second);
            }
            m_terrainRemakeAt = gui::time() + 0.6;
        };
        std::map<std::string, std::vector<float>> after = before;
        if (arg == "all") after.clear();
        else if (known(arg)) after.erase(arg);
        else return false;
        put(after);
        m_undo.push({ "Terrain: back to the script's settings", [put, before] { put(before); }, [put, after] { put(after); } });
        return true;
    }
    if (what == "terrain.remake") return terrainRemake(&m_terrainMsg);
    if (what == "terrain.save") return terrainSave(&m_terrainMsg);
    if (what == "terrain.brush") { // the KHY_EDITOR_TERRAIN stroke, on the next frame (terrainPanel makes it)
        TerrainBrushMode mode;
        if (!terrainBrushFromName(arg.substr(0, arg.find(':')), mode) || std::count(arg.begin(), arg.end(), ':') < 3) return false;
        m_terrainScript.push_back(arg);
        m_terrainFrames = 21; // no wait for the land: it is there
        m_showTerrain = true; // (the panel makes it, in the Scene view)
        return true;
    }
    return false;
}

} // namespace khy
