// The editor's World panel (task 72, docs/EDITOR.md "The World panel"): the streamed world a game's scripts made with
// world.stream, seen from above. Every cell is a square coloured by its state (grey unloaded, amber loading, green
// loaded, red failed) with the load and unload rings of every focus drawn over it. Left button picks a cell, drag picks a
// box of cells (Shift adds); right button puts the editor's own focus there, to watch the cells load and unload around it.
//
// With cells picked: Force loads them from anywhere (a load region), Release lets distance decide again, Pin keeps them
// once loaded, Unpin lets go, and Layer puts them in a data layer. A data layer switched off keeps all its cells
// unloaded. Regions are named sets of cells you load together. Every change is one undo step. Save keeps the layers,
// their on/off state, the pins, forces and regions in world_editor.json in the game's scripts folder; Load (and the
// first time a world shows) puts them back. HLOD baking is not part of this panel yet.
//
// Test steps (nobody has to click): KHY_EDITOR_WORLD_STEPS=step,step,... runs one step every 10 frames through the
// same calls the mouse uses: focus:x:z, unfocus, pick:x0:z0:x1:z1 (metres: every cell the box touches), none, force,
// release, pin, unpin, budget:N (the most cells loaded at once), loadradius:m, streamopen (opens the Stream budget list), layer:name (the picked cells join it), layeroff:name, layeron:name, region:name (the picked cells
// become a region), regionload:name, regionrelease:name, save, load, undo, redo, controls:on|off, fit.
#include "khy/Isolation.h"
#include "khy/modules/EditorModule.h"
#include "khy/Parse.h"

#include "EditorWindows.h"
#include "khy/Application.h"
#include "khy/DevTools.h"
#include "khy/EditorIcons.h"
#include "khy/EditorUi.h"
#include "khy/Log.h"
#include "khy/Hlod.h"
#include "khy/ScriptWorld.h"
#include "khy/modules/ModelModule.h"
#include "khy/modules/ScriptModule.h"

#include <glm/gtc/matrix_transform.hpp>
#include "khy/Gui.h"
#include <nlohmann/json.hpp>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <map>
#include <fstream>
#include <sstream>
#include <string>
#include <vector>

namespace khy {

namespace tb = ui::icons::tb;

namespace {

// What the streamer knows about one cell that this panel can change.
struct CellFlags {
    std::string name, layer;
    bool pinned = false, forced = false;
};
struct WorldSnap {
    std::vector<CellFlags> cells;
    std::vector<std::string> disabled; // data layers switched off
};

WorldSnap snapOf(const WorldStreamer& s) {
    WorldSnap w;
    for (const StreamCell* c : s.cells()) w.cells.push_back({ c->name, c->layer, s.pinned(c->name), s.forced(c->name) });
    for (const std::string& l : s.layers())
        if (!s.layerEnabled(l)) w.disabled.push_back(l);
    return w;
}

void restore(WorldStreamer& s, const WorldSnap& w) {
    for (const CellFlags& c : w.cells) {
        s.setCellLayer(c.name, c.layer);
        s.pin(c.name, c.pinned);
        s.force(c.name, c.forced);
    }
    for (const std::string& l : s.layers()) s.setLayerEnabled(l, true);
    for (const std::string& l : w.disabled) s.setLayerEnabled(l, false);
}

uint32_t stateColour(CellState st) {
    switch (st) {
    case CellState::Loaded: return khy::ui::rgba(70, 190, 115, 255);
    case CellState::Loading: return khy::ui::rgba(235, 170, 60, 255);
    case CellState::Failed: return khy::ui::rgba(220, 70, 70, 255);
    default: return khy::ui::rgba(52, 56, 70, 255);
    }
}

} // namespace

bool EditorModule::showWorld() {
    m_showWorld = true;
    openView(Workspace::Scene, editor_windows::kWorldCells);
    focusWindow(editor_windows::kWorldCells); // a bottom tab: bring it to the front
    return true;
}

ScriptWorld* EditorModule::scriptWorld() const {
    auto* scripts = m_app ? m_app->getModule<ScriptModule>() : nullptr;
    ScriptWorld* w = scripts ? scripts->world() : nullptr;
    return w && w->active() && w->streamer().cellCount() > 0 ? w : nullptr;
}

void EditorModule::worldEdit(const char* label, const std::function<void()>& change) {
    ScriptWorld* w = scriptWorld();
    if (!w) return;
    if (!m_worldApplied) { // a step in a fresh run sees what was saved, as the panel does
        m_worldApplied = true;
        worldLoad(nullptr);
    }
    auto before = std::make_shared<WorldSnap>(snapOf(w->streamer()));
    change();
    auto after = std::make_shared<WorldSnap>(snapOf(w->streamer()));
    auto same = [](const WorldSnap& a, const WorldSnap& b) {
        if (a.disabled != b.disabled || a.cells.size() != b.cells.size()) return false;
        for (size_t i = 0; i < a.cells.size(); ++i)
            if (a.cells[i].layer != b.cells[i].layer || a.cells[i].pinned != b.cells[i].pinned || a.cells[i].forced != b.cells[i].forced) return false;
        return true;
    };
    if (same(*before, *after)) return;
    auto put = [this](const std::shared_ptr<WorldSnap>& snap) {
        return [this, snap] {
            if (ScriptWorld* sw = scriptWorld()) restore(sw->streamer(), *snap);
        };
    };
    m_undo.push({ std::string("World: ") + label, put(before), put(after) });
}

namespace {

std::filesystem::path editsPath(ScriptModule* scripts) {
    return std::filesystem::path(scripts ? scripts->scriptsDir() : ".") / "world_editor.json";
}

} // namespace

bool EditorModule::worldBake(const std::string& name, float ratio) {
    ScriptWorld* w = scriptWorld();
    auto* scripts = m_app ? m_app->getModule<ScriptModule>() : nullptr;
    if (!w || !scripts) return false;
    // Every item the picked cells hold, each distinct asset loaded once.
    std::map<std::string, ModelData> loaded;
    std::map<std::string, std::string> why;
    std::vector<HlodItem> items;
    std::vector<std::string> cells(m_worldSel.begin(), m_worldSel.end());
    for (const std::string& cell : cells) {
        const auto* held = w->contents(cell);
        if (!held) continue;
        for (const ScriptWorld::CellItem& it : *held) {
            auto found = loaded.find(it.asset);
            if (found == loaded.end() && !why.count(it.asset)) {
                ModelData data;
                std::string reason;
                if (scripts->loadAssetData(it.asset, data, &reason)) found = loaded.emplace(it.asset, std::move(data)).first;
                else why[it.asset] = reason;
            }
            if (found == loaded.end()) continue;
            glm::mat4 m = glm::translate(glm::mat4(1.0f), it.position);
            m = glm::rotate(m, glm::radians(it.yaw), glm::vec3(0.0f, 1.0f, 0.0f));
            m = glm::scale(m, it.scale);
            items.push_back({ &found->second, m });
        }
    }
    if (items.empty()) {
        m_worldMsg = "HLOD: the picked cells hold nothing to bake (a script says what a cell holds with world.contents)";
        for (const auto& [asset, reason] : why) m_worldMsg += "; " + reason;
        return false;
    }
    HlodOptions o;
    o.ratio = std::clamp(ratio, 0.01f, 1.0f);
    o.flatColours = m_worldHlodFlat && !m_worldHlodAtlas;
    o.atlas = m_worldHlodAtlas;
    HlodResult r = hlodBake(items, o);
    const std::filesystem::path file = std::filesystem::path(scripts->scriptsDir()) / "hlod" / (name + ".obj");
    std::string err;
    if (!hlodWriteAtlas(r, std::filesystem::path(scripts->scriptsDir()) / "hlod" / (name + "_atlas.png"), &err)) {
        m_worldMsg = "HLOD atlas not written: " + err;
        return false;
    }
    if (!hlodWriteObj(r.model, file, &err)) {
        m_worldMsg = "HLOD not written: " + err;
        return false;
    }
    worldShowHlod(name, false);
    std::erase_if(m_worldHlods, [&](const WorldHlod& h) { return h.name == name; });
    WorldHlod h;
    h.name = name;
    h.file = file.string();
    h.cells = std::move(cells);
    h.ratio = o.ratio;
    h.items = r.items;
    h.before = r.trianglesBefore;
    h.after = r.trianglesAfter;
    h.lo = r.model.boundsMin;
    h.hi = r.model.boundsMax;
    m_worldHlods.push_back(h);
    ModelData keep = std::move(r.model); // for the preview
    if (auto* models = m_app->getModule<ModelModule>()) {
        const ModelModule::ModelId id = models->add(std::move(keep), "hlod:" + name, true);
        if (id) m_worldHlods.back().instance = models->spawn(id, glm::mat4(1.0f));
    }
    worldSave(nullptr); // a fresh run finds the stand-in again (hlodshow, hlodframe)
    m_worldMsg = "HLOD '" + name + "': " + std::to_string(h.items) + " models, " + std::to_string(h.before) + " triangles down to " + std::to_string(h.after) + ", written to " + file.string();
    return true;
}

void EditorModule::worldShowHlod(const std::string& name, bool show) {
    auto* models = m_app ? m_app->getModule<ModelModule>() : nullptr;
    auto* scripts = m_app ? m_app->getModule<ScriptModule>() : nullptr;
    for (WorldHlod& h : m_worldHlods) {
        if (h.name != name) continue;
        if (!show && h.instance && models) {
            models->remove(h.instance);
            h.instance = 0;
        } else if (show && !h.instance && models && scripts) {
            const ModelModule::ModelId id = models->load(h.file);
            if (id) h.instance = models->spawn(id, glm::mat4(1.0f));
        }
    }
}

bool EditorModule::worldSave(std::string* message) {
    ScriptWorld* w = scriptWorld();
    auto* scripts = m_app ? m_app->getModule<ScriptModule>() : nullptr;
    if (!w) {
        if (message) *message = "World not saved: there is no streamed world";
        return false;
    }
    nlohmann::json j;
    j["format"] = "khy-world-editor-1";
    nlohmann::json cells = nlohmann::json::object();
    for (const StreamCell* c : w->streamer().cells()) {
        const bool pinned = w->streamer().pinned(c->name), forced = w->streamer().forced(c->name);
        if (c->layer.empty() && !pinned && !forced) continue;
        cells[c->name] = { { "layer", c->layer }, { "pinned", pinned }, { "forced", forced } };
    }
    j["cells"] = cells;
    nlohmann::json off = nlohmann::json::array();
    for (const std::string& l : w->streamer().layers())
        if (!w->streamer().layerEnabled(l)) off.push_back(l);
    j["layersOff"] = off;
    nlohmann::json regions = nlohmann::json::array();
    for (const auto& [name, names] : m_worldRegions) regions.push_back({ { "name", name }, { "cells", names } });
    j["regions"] = regions;
    nlohmann::json hlods = nlohmann::json::array();
    for (const WorldHlod& h : m_worldHlods) hlods.push_back({ { "name", h.name }, { "file", h.file }, { "cells", h.cells }, { "ratio", h.ratio }, { "items", h.items }, { "before", h.before }, { "after", h.after },
                                   { "lo", { h.lo.x, h.lo.y, h.lo.z } }, { "hi", { h.hi.x, h.hi.y, h.hi.z } } });
    j["hlod"] = hlods;
    {
        const StreamConfig& c = w->streamer().config();
        j["stream"] = { { "loadRadius", c.loadRadius }, { "unloadRadius", c.unloadRadius }, { "requiredRadius", c.requiredRadius }, { "maxLoaded", c.maxLoaded }, { "maxLoading", c.maxLoading }, { "maxStartsPerUpdate", c.maxStartsPerUpdate } };
    }
    const std::filesystem::path file = editsPath(scripts);
    khy::isolation::ofstream out(file);
    if (!out) {
        if (message) *message = "World not saved: cannot write " + file.string();
        return false;
    }
    out << j.dump(1);
    if (message) *message = "Saved the world's layers and regions to " + file.string();
    return true;
}

bool EditorModule::worldLoad(std::string* message) {
    ScriptWorld* w = scriptWorld();
    auto* scripts = m_app ? m_app->getModule<ScriptModule>() : nullptr;
    const std::filesystem::path file = editsPath(scripts);
    std::error_code ec;
    if (!w || !std::filesystem::is_regular_file(file, ec)) {
        if (message) *message = "No saved world edits yet";
        return false;
    }
    try {
        std::ifstream in(file);
        const nlohmann::json j = nlohmann::json::parse(in);
        WorldStreamer& s = w->streamer();
        const nlohmann::json saved = j.value("cells", nlohmann::json::object()); // kept in a variable: items() of a temporary would dangle
        for (const auto& [name, c] : saved.items()) {
            if (!s.hasCell(name)) continue;
            s.setCellLayer(name, c.value("layer", ""));
            s.pin(name, c.value("pinned", false));
            s.force(name, c.value("forced", false));
        }
        for (const std::string& l : s.layers()) s.setLayerEnabled(l, true);
        for (const auto& l : j.value("layersOff", nlohmann::json::array())) s.setLayerEnabled(l.get<std::string>(), false);
        if (j.contains("stream")) {
            StreamConfig& c = s.config();
            const nlohmann::json& g = j["stream"];
            c.loadRadius = g.value("loadRadius", c.loadRadius);
            c.unloadRadius = std::max(g.value("unloadRadius", c.unloadRadius), c.loadRadius);
            c.requiredRadius = g.value("requiredRadius", c.requiredRadius);
            c.maxLoaded = g.value("maxLoaded", c.maxLoaded);
            c.maxLoading = g.value("maxLoading", c.maxLoading);
            c.maxStartsPerUpdate = g.value("maxStartsPerUpdate", c.maxStartsPerUpdate);
        }
        m_worldRegions.clear();
        for (const auto& r : j.value("regions", nlohmann::json::array())) m_worldRegions.emplace_back(r.value("name", ""), r.value("cells", std::vector<std::string>{}));
        m_worldHlods.clear();
        for (const auto& h : j.value("hlod", nlohmann::json::array())) {
            WorldHlod x;
            x.name = h.value("name", "");
            x.file = h.value("file", "");
            x.cells = h.value("cells", std::vector<std::string>{});
            x.ratio = h.value("ratio", 0.1f);
            x.items = h.value("items", size_t(0));
            x.before = h.value("before", size_t(0));
            x.after = h.value("after", size_t(0));
            const auto lo = h.value("lo", std::vector<float>{}), hi = h.value("hi", std::vector<float>{});
            if (lo.size() == 3 && hi.size() == 3) {
                x.lo = { lo[0], lo[1], lo[2] };
                x.hi = { hi[0], hi[1], hi[2] };
            } else if (ModelData data; std::filesystem::is_regular_file(x.file, ec) && !(data = loadModel(x.file)).meshes.empty()) { // an older file: the bounds come from the OBJ
                x.lo = data.boundsMin;
                x.hi = data.boundsMax;
            }
            m_worldHlods.push_back(std::move(x));
        }
    } catch (const std::exception& e) {
        if (message) *message = std::string("World edits not loaded: ") + e.what();
        return false;
    }
    if (message) *message = "Loaded " + file.string();
    return true;
}

void EditorModule::worldStep(const std::string& step) {
    std::vector<std::string> f;
    {
        std::stringstream ss(step);
        std::string part;
        while (std::getline(ss, part, ':')) f.push_back(part);
    }
    if (f.empty()) return;
    ScriptWorld* w = scriptWorld();
    if (!w) return;
    WorldStreamer& s = w->streamer();
    auto num = [&](size_t i) { return i < f.size() ? khy::toFloat(f[i].c_str()) : 0.0f; };
    const std::string& cmd = f[0];
    auto each = [&](const std::function<void(const std::string&)>& fn) {
        for (const std::string& n : m_worldSel) fn(n);
    };
    if (cmd == "focus") {
        s.setFocus("editor", glm::vec3(num(1), 0.0f, num(2)));
    } else if (cmd == "unfocus") {
        s.removeFocus("editor");
    } else if (cmd == "pick") {
        const float x0 = std::min(num(1), num(3)), x1 = std::max(num(1), num(3)), z0 = std::min(num(2), num(4)), z1 = std::max(num(2), num(4));
        m_worldSel.clear();
        for (const StreamCell* c : s.cells())
            if (c->max.x > x0 && c->min.x < x1 && c->max.y > z0 && c->min.y < z1) m_worldSel.insert(c->name);
    } else if (cmd == "none") {
        m_worldSel.clear();
    } else if (cmd == "force") {
        worldEdit("load region", [&] { each([&](const std::string& n) { s.force(n, true); }); });
    } else if (cmd == "release") {
        worldEdit("release cells", [&] { each([&](const std::string& n) { s.force(n, false); }); });
    } else if (cmd == "pin") {
        worldEdit("pin cells", [&] { each([&](const std::string& n) { s.pin(n, true); }); });
    } else if (cmd == "unpin") {
        worldEdit("unpin cells", [&] { each([&](const std::string& n) { s.pin(n, false); }); });
    } else if (cmd == "layer" && f.size() > 1) {
        worldEdit("data layer", [&] { each([&](const std::string& n) { s.setCellLayer(n, f[1]); }); });
    } else if (cmd == "layeroff" && f.size() > 1) {
        worldEdit("layer off", [&] { s.setLayerEnabled(f[1], false); });
    } else if (cmd == "layeron" && f.size() > 1) {
        worldEdit("layer on", [&] { s.setLayerEnabled(f[1], true); });
    } else if (cmd == "region" && f.size() > 1) {
        m_worldRegions.erase(std::remove_if(m_worldRegions.begin(), m_worldRegions.end(), [&](const auto& r) { return r.first == f[1]; }), m_worldRegions.end());
        m_worldRegions.emplace_back(f[1], std::vector<std::string>(m_worldSel.begin(), m_worldSel.end()));
    } else if ((cmd == "regionload" || cmd == "regionrelease") && f.size() > 1) {
        for (const auto& r : m_worldRegions)
            if (r.first == f[1]) worldEdit(cmd == "regionload" ? "load region" : "release region", [&] { for (const std::string& n : r.second) s.force(n, cmd == "regionload"); });
    } else if (cmd == "hlod" && f.size() > 1) {
        if (f.size() > 3) m_worldHlodAtlas = f[3] == "atlas";
        worldBake(f[1], f.size() > 2 ? num(2) : m_worldHlodRatio);
    } else if (cmd == "budget" && f.size() > 1) {
        s.config().maxLoaded = std::max(0, int(num(1)));
    } else if (cmd == "loadradius" && f.size() > 1) {
        s.config().loadRadius = std::max(1.0f, num(1));
        s.config().unloadRadius = std::max(s.config().unloadRadius, s.config().loadRadius);
    } else if (cmd == "streamopen") {
        m_worldBudgetOpen = true;
    } else if (cmd == "hlodsolo" && f.size() > 1) {
        // Only the stand-in: the editor's focus goes, so the cells unload and the game's own swap (or the saved bake) is what shows.
        s.removeFocus("editor");
        for (const StreamCell* c : s.cells()) s.force(c->name, false);
        worldShowHlod(f[1], true);
        worldStep("hlodframe:" + f[1]);
    } else if (cmd == "hlodshow" && f.size() > 1) {
        worldShowHlod(f[1], true);
    } else if (cmd == "hlodframe" && f.size() > 1) {
        // A stand-in the game's world.hlod shows (no bake in this session): the free camera on the cells' box, the ground 0 to 60 m high.
        if (std::none_of(m_worldHlods.begin(), m_worldHlods.end(), [&](const WorldHlod& h) { return h.name == f[1]; }))
            for (const ScriptWorld::HlodSwap& h : w->hlods())
                if (h.name == f[1]) {
                    if (!m_freeCam) setFreeCamera(true);
                    const float aspect = m_sceneRect.h > 0.0f ? m_sceneRect.w / m_sceneRect.h : 16.0f / 9.0f;
                    m_fly.frameTight(glm::vec3(h.lo.x, 0.0f, h.lo.y), glm::vec3(h.hi.x, 60.0f, h.hi.y), m_app->gameCamera().fovDegrees, aspect, 0.85f);
                }
        for (const WorldHlod& h : m_worldHlods)
            if (h.name == f[1]) {
                if (!m_freeCam) setFreeCamera(true);
                const float aspect = m_sceneRect.h > 0.0f ? m_sceneRect.w / m_sceneRect.h : 16.0f / 9.0f;
                m_fly.frameTight(h.lo, h.hi, m_app->gameCamera().fovDegrees, aspect, 0.85f);
            }
    } else if (cmd == "hlodlua" && f.size() > 1) {
        for (const WorldHlod& h : m_worldHlods)
            if (h.name == f[1]) {
                std::string cellList;
                for (const std::string& c : h.cells) cellList += (cellList.empty() ? "\"" : ", \"") + c + "\"";
                const std::string line = "world.hlod { name = \"" + h.name + "\", cells = { " + cellList + " }, model = \"scripts/hlod/" + h.name + ".obj\", distance = 400 }";
                gui::setClipboardText(line.c_str());
                m_worldMsg = "Copied: " + line;
            }
    } else if (cmd == "hlodhide" && f.size() > 1) {
        worldShowHlod(f[1], false);
    } else if (cmd == "save") {
        worldSave(&m_worldMsg);
    } else if (cmd == "load") {
        worldLoad(&m_worldMsg);
    } else if (cmd == "undo") {
        undo();
    } else if (cmd == "redo") {
        redo();
    } else if (cmd == "controls") {
        m_worldControls = f.size() < 2 || f[1] != "off";
    } else if (cmd == "fit") {
        m_worldFitted = false;
    } else {
        log::get(name())->warn("KHY_EDITOR_WORLD_STEPS: unknown step '{}'", cmd);
    }
}

void EditorModule::worldTick() {
    if (!m_worldHookRead) {
        m_worldHookRead = true;
        if (const char* h = dev::env("KHY_EDITOR_WORLD_STEPS"); h && *h) {
            const std::string all = h;
            size_t from = 0;
            while (from <= all.size()) {
                const size_t comma = all.find(',', from);
                const std::string one = all.substr(from, comma == std::string::npos ? std::string::npos : comma - from);
                if (!one.empty()) m_worldSteps.push_back(one);
                if (comma == std::string::npos) break;
                from = comma + 1;
            }
            m_showWorld = true;
            m_worldStepWait = 30;
        }
    }
    if (!m_worldSteps.empty() && m_open && scriptWorld() && m_worldStepWait-- <= 0) {
        m_worldStepWait = 10;
        openView(Workspace::Scene, editor_windows::kWorldCells);
        focusWindow(editor_windows::kWorldCells);
        const std::string step = m_worldSteps.front();
        m_worldSteps.erase(m_worldSteps.begin());
        worldStep(step);
    }
}

void EditorModule::worldPanel() {
    if (!m_showWorld) return;
    const std::string title = std::string(ui::utf8(tb::Map).s) + "  World" + editor_windows::kWorldCells;
    if (!gui::begin(title.c_str(), &m_showWorld)) {
        gui::end();
        return;
    }
    ScriptWorld* w = scriptWorld();
    if (!w) {
        ui::emptyState(tb::Map, "No streamed world yet", "A script makes one with world.stream{...}; it shows here.");
        gui::end();
        return;
    }
    WorldStreamer& s = w->streamer();
    if (!m_worldApplied) { // the first time: what was saved last time
        m_worldApplied = true;
        worldLoad(nullptr);
    }
    const std::vector<const StreamCell*> cells = s.cells();
    if (m_worldControls) {
        const std::string sel = std::to_string(m_worldSel.size()) + " picked";
        gui::textDisabled("%zu cells, %zu loaded, %zu foci, %s", cells.size(), s.loaded().size(), s.focusCount(), sel.c_str());
        gui::sameLine();
        if (gui::smallButton("Pick all")) {
            m_worldSel.clear();
            for (const StreamCell* c : cells) m_worldSel.insert(c->name);
        }
        gui::sameLine();
        if (gui::smallButton("None")) m_worldSel.clear();
        gui::sameLine();
        if (gui::smallButton("Remove my focus")) s.removeFocus("editor");
        ui::itemTip("The editor's own focus (right-click the map to put it somewhere) streams cells like the player does; this takes it away.");
        const bool any = !m_worldSel.empty();
        gui::beginDisabled(!any);
        if (ui::button(tb::Download, "Force load", "Loads the picked cells from anywhere: a load region.")) worldStep("force");
        gui::sameLine();
        if (ui::button(tb::Upload, "Release", "Takes the force off: distance decides again.")) worldStep("release");
        gui::sameLine();
        if (ui::button(tb::Pin, "Pin", "Keeps the picked cells loaded once they are in.")) worldStep("pin");
        gui::sameLine();
        if (ui::button(tb::Pinned, "Unpin", "Lets the picked cells unload again when the player is far away.")) worldStep("unpin");
        gui::sameLine();
        gui::setNextItemWidth(gui::fontSize() * 6.0f);
        gui::inputText("##worldlayer", m_worldLayerName, sizeof(m_worldLayerName));
        ui::itemTip("A data layer's name.");
        gui::sameLine();
        if (ui::button(tb::Stack2, "Put in layer", "The picked cells join this data layer. A layer switched off keeps its cells unloaded.")) worldStep(std::string("layer:") + m_worldLayerName);
        gui::sameLine();
        gui::setNextItemWidth(gui::fontSize() * 6.0f);
        gui::inputText("##worldregion", m_worldRegionName, sizeof(m_worldRegionName));
        gui::sameLine();
        if (ui::button(tb::Map, "Make region", "Keeps the picked cells as a named region you can load and release together.")) worldStep(std::string("region:") + m_worldRegionName);
        gui::endDisabled();
        gui::sameLine();
        if (ui::button(tb::ArrowBackUp, "Undo", "Undoes the last change (Ctrl+Z).")) undo();
        gui::sameLine();
        if (ui::button(tb::ArrowForwardUp, "Redo", "Does the undone change again (Ctrl+Y).")) redo();
        gui::sameLine();
        if (ui::button(tb::Maximize, "Fit", "Fits the whole map in the view.")) m_worldFitted = false;
        gui::sameLine();
        if (ui::button(tb::DeviceFloppy, "Save", "Writes the layers, their on/off state, pins, forces and regions to world_editor.json in the game's scripts folder; they come back when the panel opens.")) worldSave(&m_worldMsg);
        // Data layers and regions.
        for (const std::string& l : s.layers()) {
            bool on = s.layerEnabled(l);
            size_t n = 0;
            for (const StreamCell* c : cells) n += c->layer == l;
            gui::pushId(l.c_str());
            if (gui::checkbox(l.c_str(), &on)) worldStep(std::string(on ? "layeron:" : "layeroff:") + l);
            ui::itemTip("A data layer: switched off, none of its cells load.");
            gui::sameLine();
            gui::textDisabled("(%zu)", n);
            gui::sameLine();
            gui::popId();
        }
        for (const auto& r : m_worldRegions) {
            bool all = !r.second.empty();
            for (const std::string& n : r.second) all = all && s.forced(n);
            gui::pushId(r.first.c_str());
            bool on = all;
            if (gui::checkbox(("region " + r.first).c_str(), &on)) worldStep(std::string(on ? "regionload:" : "regionrelease:") + r.first);
            ui::itemTip("A region: all its cells loaded together (forced).");
            gui::sameLine();
            gui::popId();
        }
        gui::newLine();
        // HLOD: one cheap stand-in for what the picked cells hold.
        {
            size_t held = 0;
            for (const std::string& n : m_worldSel)
                if (const auto* items = w->contents(n)) held += items->size();
            gui::textDisabled("HLOD: the picked cells hold %zu models", held);
            gui::sameLine();
            gui::setNextItemWidth(gui::fontSize() * 5.5f);
            gui::inputText("##hlodname", m_worldHlodName, sizeof(m_worldHlodName));
            gui::sameLine();
            ui::inlineLabel("Keep");
            gui::setNextItemWidth(gui::fontSize() * 7.5f);
            gui::sliderFloat("##keep##hlod", &m_worldHlodRatio, 0.02f, 1.0f, "%.2f", gui::SliderFlags::Logarithmic);
            ui::itemTip("About this share of the triangles stays in the stand-in.");
            gui::sameLine();
            gui::checkbox("Colours##hlod", &m_worldHlodFlat);
            ui::itemTip("Bake each texture to its average colour: the stand-in then needs no texture at all.");
            gui::sameLine();
            gui::checkbox("Atlas##hlod", &m_worldHlodAtlas);
            ui::itemTip("Bake the textures into one small atlas picture (hlod/<name>_atlas.png) instead of colours: the stand-in keeps the look of its textures and costs one texture. Wins over colours.");
            gui::sameLine();
            gui::beginDisabled(held == 0);
            if (ui::button(tb::Package, "Bake HLOD", "Merges every model the picked cells hold, where they stand, into one mesh (same material, one part), simplifies it and writes hlod/<name>.obj in the game's scripts folder. The stand-in shows in the scene.")) worldBake(m_worldHlodName, m_worldHlodRatio);
            gui::endDisabled();
            for (const WorldHlod& h : m_worldHlods) {
                gui::pushId(h.name.c_str());
                bool shown = h.instance != 0;
                gui::sameLine();
                if (gui::checkbox(("HLOD " + h.name + " (" + std::to_string(h.before) + " > " + std::to_string(h.after) + ")").c_str(), &shown)) worldShowHlod(h.name, shown);
                ui::itemTip("Show or hide the baked stand-in in the scene.");
                gui::sameLine();
                if (gui::smallButton("Frame")) worldStep("hlodframe:" + h.name);
                gui::sameLine();
                if (gui::smallButton("Copy Lua")) worldStep("hlodlua:" + h.name);
                ui::itemTip("Copies the world.hlod line that draws this stand-in in the game while its cells are not loaded.");
                gui::popId();
            }
        }
        // The stream budget: how far and how many cells load, live, and what it costs.
        m_worldBudgetOpen = false; // the section is open by default; the streamopen step needs nothing more
        char budgetSummary[96];
        std::snprintf(budgetSummary, sizeof budgetSummary, "%d loaded%s, %d loading, %d held back", s.stats().loadedNow, s.config().maxLoaded > 0 ? (" of " + std::to_string(s.config().maxLoaded)).c_str() : "", s.stats().loadingNow, s.stats().heldBack);
        if (ui::section(tb::Database, "Stream budget", true, "How far and how many cells load, live, and what it costs.", budgetSummary)) {
            StreamConfig& cfg = s.config();
            if (ui::beginProps("##worldbudgetProps")) {
                ui::prop("Load radius", "A cell loads when a focus is this close to its edge.");
                gui::sliderFloat("##loadRadius", &cfg.loadRadius, 10.0f, 1000.0f, "%.0f m", gui::SliderFlags::Logarithmic);
                ui::prop("Unload radius", "A loaded cell goes when every focus is farther than this (at least the load radius).");
                gui::sliderFloat("##unloadRadius", &cfg.unloadRadius, 10.0f, 1200.0f, "%.0f m", gui::SliderFlags::Logarithmic);
                cfg.unloadRadius = std::max(cfg.unloadRadius, cfg.loadRadius);
                ui::prop("Budget", "The most cells loaded or loading at once. The nearest ones load first; the others wait (orange frame on the map) until one goes. Forced and persistent cells ignore it.");
                gui::sliderInt("##budget", &cfg.maxLoaded, 0, 64, cfg.maxLoaded == 0 ? "no limit" : "%d cells");
                ui::prop("Loads at once", "How many cells may be loading at the same moment.");
                gui::sliderInt("##loadsAtOnce", &cfg.maxLoading, 1, 16);
                ui::prop("Starts per update", "How many loads may start in one update.");
                gui::sliderInt("##startsPerUpdate", &cfg.maxStartsPerUpdate, 1, 16);
                ui::endProps();
            }
            size_t models = 0;
            for (const std::string& n : s.loaded())
                if (const auto* items = w->contents(n)) models += items->size();
            const StreamStats& st = s.stats();
            ui::hintf("%zu models in the loaded cells; last load %.0f ms, slowest %.0f ms; %llu loads, %llu unloads, %llu failures", models, st.lastLoadSeconds * 1000.0, st.slowestLoadSeconds * 1000.0, static_cast<unsigned long long>(st.loads), static_cast<unsigned long long>(st.unloads), static_cast<unsigned long long>(st.failures));
            ui::hintf("Save keeps these settings in world_editor.json; the game's world.stream{...} gives the starting ones.");
            ui::endSection();
        }
        if (!m_worldMsg.empty()) gui::textDisabled("%s", m_worldMsg.c_str());
    }
    // The map.
    gui::beginChild("##worldmap", glm::vec2(0, std::max(100.0f, gui::contentRegionAvail().y - 4.0f)), true, gui::WindowFlags::NoScrollbar | gui::WindowFlags::NoScrollWithMouse);
    {
        gui::DrawList dl = gui::windowDrawList();
        const glm::vec2 p0 = gui::cursorScreenPos(), size = gui::contentRegionAvail();
        glm::vec2 lo(1e30f), hi(-1e30f);
        for (const StreamCell* c : cells) {
            lo = glm::min(lo, c->min);
            hi = glm::max(hi, c->max);
        }
        if (!m_worldFitted || m_worldFitFrames < 10) {
            m_worldZoom = std::max(0.01f, std::min(size.x / std::max(hi.x - lo.x, 1.0f), size.y / std::max(hi.y - lo.y, 1.0f)) * 0.96f);
            m_worldView = (lo + hi) * 0.5f;
            m_worldFitted = true;
            ++m_worldFitFrames;
        }
        const glm::vec2 mid(p0.x + size.x * 0.5f, p0.y + size.y * 0.5f);
        auto toScreen = [&](const glm::vec2& g) { return glm::vec2(mid.x + (g.x - m_worldView.x) * m_worldZoom, mid.y + (g.y - m_worldView.y) * m_worldZoom); };
        auto toGround = [&](const glm::vec2& sp) { return glm::vec2((sp.x - mid.x) / m_worldZoom + m_worldView.x, (sp.y - mid.y) / m_worldZoom + m_worldView.y); };
        gui::invisibleButton("##worldcanvas", size, gui::ButtonFlags::MouseButtonLeft | gui::ButtonFlags::MouseButtonMiddle | gui::ButtonFlags::MouseButtonRight);
        const bool hovered = gui::isItemHovered();
        const glm::vec2 at = toGround(gui::mousePos());
        if (hovered && gui::mouseWheel() != 0.0f) {
            const glm::vec2 before = toGround(gui::mousePos());
            m_worldZoom = std::clamp(m_worldZoom * (gui::mouseWheel() > 0 ? 1.15f : 1.0f / 1.15f), 0.01f, 200.0f);
            m_worldView += before - toGround(gui::mousePos());
        }
        if (hovered && gui::isMouseDragging(khy::MouseButton::Middle)) m_worldView -= glm::vec2(gui::mouseDelta().x, gui::mouseDelta().y) / m_worldZoom;
        dl.pushClipRect(p0, glm::vec2(p0.x + size.x, p0.y + size.y), true);
        for (const StreamCell* c : cells) {
            const glm::vec2 a = toScreen(c->min), b = toScreen(c->max);
            const CellState st = s.state(c->name);
            const bool off = !s.layerEnabled(c->layer);
            dl.addRectFilled(a, b, stateColour(st));
            if (off) {
                dl.addRectFilled(a, b, khy::ui::rgba(15, 15, 25, 170));
                dl.addLine(a, b, khy::ui::rgba(255, 255, 255, 90), 1.0f);
            }
            dl.addRect(a, b, khy::ui::rgba(255, 255, 255, 40));
            if (s.heldBack(c->name)) dl.addRect(glm::vec2(a.x + 1, a.y + 1), glm::vec2(b.x - 1, b.y - 1), khy::ui::rgba(255, 140, 40, 255), 0.0f, 2.0f);
            if (s.forced(c->name)) dl.addRect(glm::vec2(a.x + 2, a.y + 2), glm::vec2(b.x - 2, b.y - 2), khy::ui::rgba(120, 200, 255, 255), 0.0f, 2.0f);
            if (s.pinned(c->name)) dl.addCircleFilled(glm::vec2(a.x + 8, a.y + 8), 4.0f, khy::ui::rgba(255, 255, 255, 255));
            if (c->persistent) dl.addRectFilled(glm::vec2(b.x - 10, a.y + 3), glm::vec2(b.x - 3, a.y + 10), khy::ui::rgba(255, 230, 140, 255));
            if (m_worldSel.count(c->name)) dl.addRect(a, b, khy::ui::rgba(255, 230, 140, 255), 0.0f, 3.0f);
            if ((b.x - a.x) > 46.0f && !c->layer.empty()) dl.addText(glm::vec2(a.x + 4, b.y - 16), khy::ui::rgba(20, 20, 30, 255), c->layer.c_str());
        }
        // The foci with their rings: load (blue) and unload (orange).
        const StreamConfig& cfg = s.config();
        for (const auto& [id, p] : s.foci()) {
            const glm::vec2 c = toScreen({ p.x, p.z });
            dl.addCircle(c, cfg.loadRadius * m_worldZoom, khy::ui::rgba(110, 200, 255, 200), 64, 2.0f);
            dl.addCircle(c, cfg.unloadRadius * m_worldZoom, khy::ui::rgba(255, 170, 80, 160), 64, 1.5f);
            dl.addCircleFilled(c, 6.0f, khy::ui::rgba(255, 255, 255, 255));
            dl.addText(glm::vec2(c.x + 9, c.y - 7), khy::ui::rgba(255, 255, 255, 255), id.c_str());
        }
        if (m_worldDrag) dl.addRect(toScreen(glm::min(m_worldDragFrom, at)), toScreen(glm::max(m_worldDragFrom, at)), khy::ui::rgba(255, 230, 140, 255), 0.0f, 2.0f);
        dl.popClipRect();
        // The mouse.
        if (hovered && gui::isMouseClicked(khy::MouseButton::Left)) {
            m_worldDrag = true;
            m_worldDragFrom = at;
        }
        if (hovered && gui::isMouseClicked(khy::MouseButton::Right)) s.setFocus("editor", glm::vec3(at.x, 0.0f, at.y));
        if (m_worldDrag && !gui::isMouseDown(khy::MouseButton::Left)) {
            m_worldDrag = false;
            const bool click = glm::length(at - m_worldDragFrom) * m_worldZoom < 4.0f;
            if (!gui::keyShift()) m_worldSel.clear();
            const glm::vec2 a = glm::min(m_worldDragFrom, at), b = glm::max(m_worldDragFrom, at);
            for (const StreamCell* c : cells) {
                const bool hit = click ? (at.x >= c->min.x && at.x < c->max.x && at.y >= c->min.y && at.y < c->max.y) : (c->max.x > a.x && c->min.x < b.x && c->max.y > a.y && c->min.y < b.y);
                if (hit) m_worldSel.insert(c->name);
            }
        }
        if (hovered)
            for (const StreamCell* c : cells)
                if (at.x >= c->min.x && at.x < c->max.x && at.y >= c->min.y && at.y < c->max.y) {
                    gui::setTooltip("%s: %s%s%s%s%s, %.0f m away", c->name.c_str(), cellStateName(s.state(c->name)), s.forced(c->name) ? ", forced" : "", s.pinned(c->name) ? ", pinned" : "",
                                      c->layer.empty() ? "" : ", layer ", c->layer.c_str(), double(s.distance(c->name)));
                    break;
                }
    }
    gui::endChild();
    gui::end();
}

} // namespace khy
