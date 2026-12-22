// The editor's Town layout panel (G899 follow-up, coordinator 19 Dec: "Move into Scene should also take breakable houses
// (plan, seed and place)"). A town's houses are level data already: a layout file (levels/<name>.layout.json, read by
// house.layout, khy/StreetPlan.h) lists each lot's building, units, seed, place and turn, and the game builds every house
// from it (KD's town1.lua: breakable houses, gardens, medals, sleeping houses). So the houses are edited where they live:
// here each lot is a row to pick, change, copy or delete, its ground is drawn in the scene view, a click there picks it
// and the scene's gizmo moves and turns it. Save writes the file (the game's own keys kept); Save and rebuild runs the
// game's scripts again, so it builds the town from the new file.
#include "khy/modules/EditorModule.h"
#include "EditorWindows.h"
#include "khy/EditorIcons.h"
#include "khy/EditorUi.h"
#include "khy/Gui.h"
#include "khy/Isolation.h"
#include "khy/Log.h"
#include "khy/Picking.h"
#include "khy/ProjectHistory.h"
#include "khy/StreetPlan.h"
#include "khy/modules/ScriptModule.h"

#include <glm/glm.hpp>
#include <nlohmann/json.hpp>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <memory>
#include <string>
#include <system_error>
#include <vector>

namespace khy {

namespace tb = ui::icons::tb;
using namespace editor_windows;

struct TownViewState {
    std::vector<std::string> files; // the project's layout files, relative ("levels/town1.layout.json")
    std::string file;               // the one open ("" none)
    nlohmann::ordered_json doc;     // the file as read: the game's own keys stay as they are
    std::string savedLots;          // "lots" as last read or saved (unsaved changes: differs)
    streetplan::Town town;          // its lots' grounds (made from the houses; a move only shifts them)
    glm::vec3 origin{ 0.0f };       // "origin": where the game puts the town's (0, 0)
    int picked = -1;
    std::string note;
    bool listed = false;
};

TownViewState& EditorModule::townView() const {
    if (!m_townView) m_townView = std::make_shared<TownViewState>();
    return *m_townView;
}

namespace {

constexpr const char* kTypes[] = { "row", "semi", "villa" };

std::string lotsText(const TownViewState& v) {
    return v.doc.is_object() && v.doc.contains("lots") ? v.doc["lots"].dump() : std::string("[]");
}

// The grounds again from the file (the houses generated: building, units or seed changed, or a lot came or went).
void regrow(TownViewState& v) {
    std::string why;
    streetplan::Town t;
    if (streetplan::parseLayout(v.doc.dump(), &t, &why)) {
        v.town = std::move(t);
    } else {
        v.town = streetplan::Town{};
        v.note = "The layout does not read: " + why;
    }
    if (v.picked >= int(v.town.lots.size())) v.picked = -1;
}

glm::vec2 lotPos(const nlohmann::ordered_json& lot) {
    if (!lot.contains("pos") || !lot["pos"].is_array() || lot["pos"].size() < 2) return glm::vec2(0.0f);
    return { lot["pos"][0].get<float>(), lot["pos"][1].get<float>() };
}

float lotYaw(const nlohmann::ordered_json& lot) { return lot.value("yaw", 0.0f); }

bool readFile(TownViewState& v, const std::filesystem::path& game, const std::string& rel) {
    std::ifstream in(game / rel, std::ios::binary);
    const std::string text((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
    nlohmann::ordered_json j = nlohmann::ordered_json::parse(text, nullptr, false);
    if (!j.is_object() || !j.contains("lots") || !j["lots"].is_array()) {
        v.note = rel + " is not a layout file (an object with a \"lots\" list)";
        return false;
    }
    glm::vec3 origin(0.0f);
    // The panel reads these values every frame: a file with one of the wrong kind (a hand edit, a merge) is not opened.
    try {
        if (j.contains("origin") && j["origin"].is_array() && j["origin"].size() >= 3)
            origin = glm::vec3(j["origin"][0].get<float>(), j["origin"][1].get<float>(), j["origin"][2].get<float>());
        for (const nlohmann::ordered_json& lot : j["lots"]) {
            (void)lotPos(lot);
            (void)lotYaw(lot);
            (void)lot.value("building", std::string());
            (void)lot.value("units", 1);
            (void)lot.value("seed", 0u);
            if (lot.contains("street")) (void)lot["street"].get<std::string>();
        }
    } catch (const nlohmann::json::exception& e) {
        v.note = rel + " has a value of the wrong kind, so it is not opened: " + e.what();
        return false;
    }
    v.file = rel;
    v.doc = std::move(j);
    v.origin = origin;
    v.savedLots = lotsText(v);
    v.picked = -1;
    v.note.clear();
    regrow(v);
    return true;
}

uint32_t freshSeed() {
    const auto t = uint64_t(std::chrono::steady_clock::now().time_since_epoch().count()); // determinism: ok (the editor's New seed button; the town keeps the seed it got)
    const uint32_t s = uint32_t(t ^ (t >> 29)) % 100000u;
    return s ? s : 1u;
}

} // namespace

bool EditorModule::townUnsaved() const { return m_townView && !m_townView->file.empty() && lotsText(*m_townView) != m_townView->savedLots; }

bool EditorModule::townSave(std::string* message) {
    TownViewState& v = townView();
    auto* scripts = m_app ? m_app->getModule<ScriptModule>() : nullptr;
    const std::filesystem::path game = scripts ? std::filesystem::path(scripts->projectFolder()) : std::filesystem::path();
    bool ok = false;
    if (game.empty() || v.file.empty() || !v.doc.is_object()) {
        v.note = "No town layout is open to save";
    } else {
        const std::filesystem::path path = game / v.file;
        std::error_code ec;
        if (std::filesystem::exists(path, ec)) project::snapshots::keep(game, v.file, "before save");
        khy::isolation::ofstream out(path, std::ios::binary | std::ios::trunc); // the guard keeps the editor writing only into the open game
        out << v.doc.dump(2) << "\n";
        ok = bool(out);
        if (ok) v.savedLots = lotsText(v);
        v.note = ok ? "Saved " + v.file : "Could not write " + path.string();
        log::get(name())->info("town layout: {}", v.note);
    }
    if (message) *message = v.note;
    return ok;
}

// One undo step for a change to the lots: the list before and after, as text.
void EditorModule::townStep(const std::string& label, const std::string& before) {
    TownViewState& v = townView();
    const std::string after = lotsText(v), file = v.file;
    if (after == before) return;
    auto put = [this, file](const std::string& lots, bool grow) {
        TownViewState& t = townView();
        if (t.file != file) return; // another file is open now
        t.doc["lots"] = nlohmann::ordered_json::parse(lots);
        if (grow) regrow(t);
    };
    m_undo.push({ label, [put, before] { put(before, true); }, [put, after] { put(after, true); } });
}

void EditorModule::townPanel() {
    if (!m_showTown) return;
    TownViewState& v = townView();
    const std::string title = std::string(ui::utf8(tb::Home).s) + "  Town layout" + kTown;
    if (!gui::begin(title.c_str(), &m_showTown)) {
        gui::end();
        return;
    }
    auto* scripts = m_app ? m_app->getModule<ScriptModule>() : nullptr;
    const std::filesystem::path game = scripts ? std::filesystem::path(scripts->projectFolder()) : std::filesystem::path();
    if (game.empty()) {
        gui::textWrapped("Open a game first (File > Open Project): its towns are layout files in its levels/ folder.");
        gui::end();
        return;
    }
    if (!v.listed) {
        v.files.clear();
        std::error_code ec;
        for (const auto& e : std::filesystem::directory_iterator(game / "levels", ec)) {
            const std::string name = e.path().filename().string();
            if (name.size() > 12 && name.compare(name.size() - 12, 12, ".layout.json") == 0) v.files.push_back("levels/" + name);
        }
        std::sort(v.files.begin(), v.files.end());
        v.listed = true;
        if (v.file.empty() && !v.files.empty()) readFile(v, game, v.files.front());
    }
    if (v.files.empty()) {
        gui::textWrapped("This game has no town layout (levels/<name>.layout.json, read by house.layout). A layout lists each house "
                         "as a lot: building (row, semi, villa), units, seed, pos [x, z] and yaw.");
        gui::end();
        return;
    }
    ui::fieldLabel("File");
    gui::setNextItemWidth(-1.0f);
    if (gui::beginCombo("##townfile", v.file.empty() ? "(pick one)" : v.file.c_str())) {
        for (const std::string& f : v.files)
            if (gui::selectable(f.c_str(), f == v.file) && f != v.file) {
                if (townUnsaved()) v.note = "Save or revert " + v.file + " before opening another.";
                else readFile(v, game, f);
            }
        gui::endCombo();
    }
    if (!v.doc.is_object()) {
        if (!v.note.empty()) gui::textWrapped("%s", v.note.c_str());
        gui::end();
        return;
    }
    nlohmann::ordered_json& lots = v.doc["lots"];
    const bool dirty = townUnsaved();
    // Save, Save and rebuild, Revert
    auto save = [&](bool rebuild) {
        std::string said;
        if (!townSave(&said)) return;
        v.note += rebuild ? ": the game's scripts run again and build the town from it." : ". Save and rebuild builds the houses again.";
        if (rebuild && scripts) scripts->reloadAll();
    };
    gui::beginDisabled(!dirty);
    if (ui::iconButton(tb::DeviceFloppy, "townsave", "Save", "Writes the lots to the file (the game's own keys stay as they are)."))
        save(false);
    gui::sameLine();
    if (ui::iconButton(tb::RotateClockwise, "townrebuild", "Save and rebuild", "Saves, then runs the game's scripts again: the level restarts and "
                                                                                 "the town is built from the file, every house at its new place."))
        save(true);
    gui::sameLine();
    if (ui::iconButton(tb::ArrowBackUp, "townrevert", "Revert", "Reads the file again: the changes since the last save go.")) readFile(v, game, v.file);
    gui::endDisabled();
    gui::sameLine();
    gui::textDisabled("%zu lots%s, town at (%.0f, %.0f, %.0f)", lots.size(), dirty ? ", not saved" : "", double(v.origin.x), double(v.origin.y), double(v.origin.z));
    if (!v.note.empty()) gui::textWrapped("%s", v.note.c_str());
    gui::separator();
    // The lots
    const float fs = gui::fontSize();
    if (gui::beginChild("##townlots", gui::Vec2(0.0f, fs * 9.0f), gui::ChildFlags::Borders)) {
        for (size_t i = 0; i < lots.size(); ++i) {
            const nlohmann::ordered_json& lot = lots[i];
            char row[160];
            const glm::vec2 at = lotPos(lot);
            std::snprintf(row, sizeof row, "%zu  %s x%d  seed %u  at %.1f, %.1f  %.0f deg##lot%zu", i + 1, lot.value("building", std::string("?")).c_str(),
                          lot.value("units", 1), lot.value("seed", 0u), double(at.x), double(at.y), double(lotYaw(lot)), i);
            if (gui::selectable(row, v.picked == int(i))) {
                v.picked = int(i);
                m_hasSelection = false; // the scene's gizmo goes on the lot
                m_alsoPicked.clear();
                m_inspectGroup.clear();
            }
        }
    }
    gui::endChild();
    // Add a lot: a row of three with a new seed, beside the picked one (or at the town's corner)
    if (ui::iconButton(tb::Plus, "townadd", "Add lot", "A new lot: a row of three with a new seed, 20 m beside the picked one. Move it with the gizmo.")) {
        const std::string before = lotsText(v);
        nlohmann::ordered_json lot = nlohmann::ordered_json::object();
        const glm::vec2 near = v.picked >= 0 ? lotPos(lots[size_t(v.picked)]) + glm::vec2(20.0f, 0.0f) : glm::vec2(0.0f);
        lot["building"] = "row";
        lot["units"] = 3;
        lot["seed"] = freshSeed();
        lot["pos"] = { near.x, near.y };
        lot["yaw"] = v.picked >= 0 ? lotYaw(lots[size_t(v.picked)]) : 0.0f;
        lots.push_back(lot);
        v.picked = int(lots.size()) - 1;
        regrow(v);
        townStep("Add a lot", before);
    }
    if (v.picked < 0 || v.picked >= int(lots.size())) {
        gui::textDisabled("Pick a lot in the list or click its ground in the scene view.");
        gui::end();
        return;
    }
    // The picked lot
    nlohmann::ordered_json& lot = lots[size_t(v.picked)];
    gui::sameLine();
    if (ui::iconButton(tb::Copy, "towncopy", "Copy lot", "A copy of the picked lot 20 m on, with a new seed (another house of the same kind).")) {
        const std::string before = lotsText(v);
        nlohmann::ordered_json copy = lot;
        const glm::vec2 at = lotPos(lot) + glm::vec2(20.0f, 0.0f);
        copy["pos"] = { at.x, at.y };
        copy["seed"] = freshSeed();
        copy.erase("first");
        lots.push_back(copy);
        v.picked = int(lots.size()) - 1;
        regrow(v);
        townStep("Copy a lot", before);
        gui::end();
        return;
    }
    gui::sameLine();
    if (ui::iconButton(tb::Trash, "towndelete", "Delete lot", "Takes the lot out of the town: no house is built there after Save and rebuild.")) {
        const std::string before = lotsText(v);
        lots.erase(size_t(v.picked));
        v.picked = -1;
        regrow(v);
        townStep("Delete a lot", before);
        gui::end();
        return;
    }
    gui::text("Lot %d", v.picked + 1);
    const std::string before = lotsText(v);
    static std::string dragBefore; // the lots when a drag of Place or Turn began: the drag is one undo step when it ends
    bool grow = false, moved = false;
    int type = 0;
    for (int t = 0; t < 3; ++t)
        if (lot.value("building", std::string()) == kTypes[t]) type = t;
    ui::fieldLabel("Building");
    gui::setNextItemWidth(fs * 8.0f);
    if (gui::combo("##towntype", &type, kTypes, 3)) {
        lot["building"] = kTypes[type];
        if (type != 0) lot.erase("units");
        else if (!lot.contains("units")) lot["units"] = 3;
        grow = true;
    }
    if (type == 0) {
        int units = lot.value("units", 3);
        ui::fieldLabel("Homes in the row");
        gui::setNextItemWidth(fs * 8.0f);
        if (gui::inputInt("##townunits", &units)) {
            lot["units"] = std::clamp(units, 1, 12);
            grow = true;
        }
    }
    int seed = int(lot.value("seed", 0u));
    ui::fieldLabel("Seed");
    gui::setNextItemWidth(fs * 8.0f);
    if (gui::inputInt("##townseed", &seed)) {
        lot["seed"] = uint32_t(std::max(seed, 0));
        grow = true;
    }
    gui::sameLine();
    if (ui::iconButton(tb::Dice, "townreseed", "New seed", "Another house of the same kind: sizes and which way its first home faces come from the seed.")) {
        lot["seed"] = freshSeed();
        grow = true;
    }
    float pos[2] = { lotPos(lot).x, lotPos(lot).y };
    ui::fieldLabel("Place (x, z)");
    gui::setNextItemWidth(fs * 12.0f);
    if (gui::dragFloat2("##townpos", pos, 0.1f, 0.0f, 0.0f, "%.2f m")) {
        lot["pos"] = { pos[0], pos[1] };
        moved = true;
    }
    if (gui::isItemActivated()) dragBefore = before;
    const bool posDone = gui::isItemDeactivatedAfterEdit();
    float yaw = lotYaw(lot);
    ui::fieldLabel("Turn");
    gui::setNextItemWidth(fs * 8.0f);
    if (gui::dragFloat("##townyaw", &yaw, 1.0f, 0.0f, 360.0f, "%.0f deg")) {
        lot["yaw"] = yaw;
        moved = true;
    }
    if (gui::isItemActivated()) dragBefore = before;
    const bool yawDone = gui::isItemDeactivatedAfterEdit();
    gui::sameLine();
    if (ui::iconButton(tb::RotateClockwise2, "townturn", "Turn 180", "Faces the house the other way (0: its front toward -z, 180: toward +z).")) {
        lot["yaw"] = std::fmod(lotYaw(lot) + 180.0f, 360.0f);
        moved = true;
    }
    if (lot.contains("street")) gui::textDisabled("On the street %s", lot["street"].get<std::string>().c_str());
    if (moved && v.picked < int(v.town.lots.size())) { // only the ground moves: no house to generate again
        streetplan::Placement& p = v.town.lots[size_t(v.picked)];
        p.origin = lotPos(lot);
        p.yaw = glm::radians(lotYaw(lot));
    }
    if (grow) regrow(v);
    // A drag is one undo step when it ends; a typed number, a pick or a button at once.
    if (grow) townStep("Change lot " + std::to_string(v.picked + 1), before);
    else if ((posDone || yawDone) && !dragBefore.empty()) {
        townStep("Move lot " + std::to_string(v.picked + 1), dragBefore);
        dragBefore.clear();
    } else if (moved && dragBefore.empty()) { // Turn 180
        townStep("Turn lot " + std::to_string(v.picked + 1), before);
        dragBefore.clear();
    }
    gui::end();
}

bool EditorModule::townOverlay(gui::DrawList dl, const glm::mat4& viewProj, const glm::vec4& rect) {
    if (!m_showTown || !m_townView || !m_townView->doc.is_object()) return false;
    TownViewState& v = *m_townView;
    const float y = v.origin.y + 0.05f;
    int clicked = -1;
    glm::vec3 hit(0.0f);
    bool hasHit = false;
    if (m_click && !m_flying && !m_gameInput && !m_overHandle) { // a click on the gizmo moves the lot, it picks nothing
        glm::mat4 view, proj;
        if (viewMatrices(view, proj)) {
            const glm::vec2 local((m_click->x - m_sceneUi.x) / std::max(m_sceneUi.z, 1.0f), (m_click->y - m_sceneUi.y) / std::max(m_sceneUi.w, 1.0f));
            const Ray ray = screenToRay(local, glm::vec2(1.0f), view, proj);
            if (std::abs(ray.direction.y) > 1e-4f) {
                const float t = (y - ray.origin.y) / ray.direction.y;
                if (t > 0.0f) {
                    hit = ray.origin + ray.direction * t;
                    hasHit = true;
                }
            }
        }
    }
    for (size_t i = 0; i < v.town.lots.size(); ++i) {
        const streetplan::Placement& p = v.town.lots[i];
        glm::vec2 c[4];
        streetplan::groundCorners(p, c);
        const bool picked = int(i) == v.picked;
        const uint32_t col = ui::colour(picked ? ui::Colour::Orange : ui::Colour::Info, picked ? 1.0f : 0.7f);
        for (int k = 0; k < 4; ++k) {
            const glm::vec3 a = v.origin + glm::vec3(c[k].x, 0.05f, c[k].y), b = v.origin + glm::vec3(c[(k + 1) % 4].x, 0.05f, c[(k + 1) % 4].y);
            glm::vec2 pa, pb;
            if (editor::projectSegment(viewProj, rect, a, b, pa, pb)) dl.addLine(pa, pb, col, picked ? 3.0f : 1.5f);
        }
        // its front corner (the house kit's origin): where pos is
        glm::vec2 at;
        if (editor::projectPoint(viewProj, rect, v.origin + glm::vec3(p.origin.x, 0.05f, p.origin.y), at)) {
            dl.addCircleFilled(at, picked ? 5.0f : 3.5f, col, 12);
            char label[48];
            std::snprintf(label, sizeof label, "Lot %zu", i + 1);
            dl.addText(at + glm::vec2(6.0f, -8.0f), col, label);
        }
        // a click inside its ground picks it
        if (hasHit) {
            const glm::vec2 q(hit.x - v.origin.x, hit.z - v.origin.z);
            bool inside = true;
            for (int k = 0; k < 4 && inside; ++k) {
                const glm::vec2 e = c[(k + 1) % 4] - c[k], w = q - c[k];
                const float cross = e.x * w.y - e.y * w.x;
                const glm::vec2 e2 = c[(k + 2) % 4] - c[(k + 1) % 4];
                const float side = e.x * e2.y - e.y * e2.x; // which way the corners go round
                inside = cross * side >= 0.0f;
            }
            if (inside) clicked = int(i);
        }
    }
    if (clicked < 0) return false;
    v.picked = clicked;
    m_hasSelection = false;
    m_alsoPicked.clear();
    m_inspectGroup.clear();
    return true;
}

bool EditorModule::townLotGizmo(GizmoTarget& out) {
    if (!m_showTown || !m_townView || !m_townView->doc.is_object()) return false;
    TownViewState& v = *m_townView;
    nlohmann::ordered_json& lots = v.doc["lots"];
    if (v.picked < 0 || v.picked >= int(lots.size())) return false;
    const size_t i = size_t(v.picked);
    const std::string file = v.file;
    out.matrix = streetplan::lotFrame(v.origin, lotPos(lots[i]), lotYaw(lots[i]));
    out.allowed = gui::gizmo::Translate | gui::gizmo::RotateY;
    out.fallback = gui::gizmo::Translate;
    out.label = "Lot " + std::to_string(i + 1);
    auto lotNow = [this, file, i]() -> nlohmann::ordered_json* {
        TownViewState& t = townView();
        if (t.file != file || !t.doc.is_object() || i >= t.doc["lots"].size()) return nullptr;
        return &t.doc["lots"][i];
    };
    auto shift = [this, i](const nlohmann::ordered_json& lot) { // the ground follows; the house is built again on Save and rebuild
        TownViewState& t = townView();
        if (i < t.town.lots.size()) {
            t.town.lots[i].origin = lotPos(lot);
            t.town.lots[i].yaw = glm::radians(lotYaw(lot));
        }
    };
    out.set = [this, lotNow, shift](const glm::mat4& to) {
        nlohmann::ordered_json* lot = lotNow();
        if (!lot) return;
        glm::vec2 pos;
        float yaw = 0.0f;
        streetplan::lotFromFrame(to, townView().origin, pos, yaw);
        (*lot)["pos"] = { pos.x, pos.y };
        (*lot)["yaw"] = yaw;
        shift(*lot);
    };
    out.save = [lotNow]() { const nlohmann::ordered_json* lot = lotNow(); return lot ? lot->dump() : std::string(); };
    out.load = [lotNow, shift](const std::string& text) {
        nlohmann::ordered_json* lot = lotNow();
        if (!lot || text.empty()) return;
        *lot = nlohmann::ordered_json::parse(text);
        shift(*lot);
    };
    return true;
}

} // namespace khy
