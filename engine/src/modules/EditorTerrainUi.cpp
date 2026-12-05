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
#include "khy/Log.h"
#include "khy/Picking.h"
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
    m_terrainBefore = t.copyPatch(all);
    m_terrainRect = Terrain::Rect{};
    m_terrainStroking = true;
    m_brush.flattenHeight = flattenHeight;
}

void EditorModule::terrainDab(ScriptTerrain& st, const glm::vec3& at, float seconds) {
    const Terrain::Rect r = applyBrush(*st.terrain(), m_brush, at, seconds);
    if (r.empty()) return;
    m_terrainRect.add(r);
    st.edited(r);
}

void EditorModule::terrainEnd(ScriptTerrain& st) {
    m_terrainStroking = false;
    if (m_terrainRect.empty()) return;
    Terrain& t = *st.terrain();
    const Terrain::Patch before = cropPatch(m_terrainBefore, m_terrainRect), after = t.copyPatch(m_terrainRect);
    m_terrainBefore = Terrain::Patch{};
    ScriptModule* scripts = m_app->getModule<ScriptModule>();
    auto put = [scripts](const Terrain::Patch& p) {
        ScriptTerrain* now = scripts ? scripts->terrain() : nullptr;
        if (!now || !now->terrain()) return;
        now->edited(now->terrain()->putPatch(p));
    };
    m_undo.push({ std::string("Terrain: ") + terrainBrushName(m_brush.mode), [put, before] { put(before); }, [put, after] { put(after); } });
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
    if (!st || !m_showTerrain || !m_brushOn) {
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
        if (!m_terrainStroking) terrainBegin(*st, m_terrainAt.y);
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
            terrainBegin(*st, at.y);
            for (int i = 0; i < 20; ++i) terrainDab(*st, at, 0.1f); // two seconds of holding the button
            terrainEnd(*st);
            m_terrainAt = at;
            m_terrainRing = true;
        } else {
            log::get(name())->warn("KHY_EDITOR_TERRAIN: '{}' is not mode:x:z:radius[:strength[:layer]]", m_terrainScript.empty() ? part : f.empty() ? part : f[0]);
        }
    }
    if (!m_showTerrain) return;
    const std::string title = std::string(ui::utf8(tb::World).s) + "  Terrain" + editor_windows::kTerrain;
    if (!gui::begin(title.c_str(), &m_showTerrain)) {
        gui::end();
        return;
    }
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
        ui::fieldLabel("Level (m)");
        gui::dragFloat("##level (m)", &m_brush.flattenHeight, 0.1f);
        ui::itemTip("The world height Flatten levels to. Each stroke takes the height under its first spot.");
    }
    gui::separator();
    gui::beginDisabled(!m_undo.canUndo()); // greyed with nothing to take back (U3 sweep b54)
    if (ui::button(tb::ArrowBackUp, "Undo", m_undo.canUndo() ? "Undoes the last change (Ctrl+Z)." : "Greyed: no change to take back yet.")) undo();
    gui::endDisabled();
    gui::sameLine();
    gui::beginDisabled(!m_undo.canRedo());
    if (ui::button(tb::ArrowForwardUp, "Redo", m_undo.canRedo() ? "Does the undone change again (Ctrl+Y)." : "Greyed: Undo has taken nothing back to put back.")) redo();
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

} // namespace khy
