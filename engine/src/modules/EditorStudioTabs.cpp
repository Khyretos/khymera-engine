// The Animation editor's Holding (items), Object and Interactions tabs (Kees 2026-11-30: "one editor, four tabs", like
// Unreal's animation editor). The Clips tab and Hold in hand are in EditorStudioUi.cpp; the object animations' page is
// EditorObjectUi.cpp and the interactions page EditorInteractUi.cpp, shown here instead of in a window of their own.
//
// Items: a game whose items are data (khy::ItemCatalog, <project>/data/items.json: the Showcase) says here how a hand
// turns each item and where it sits when worn (back, hips, head). Each change is written to the file at once (one undo
// step per drag), so a running game that reads the file again (the Showcase does, twice a second) shows it while you
// drag, the same in every game that uses the catalog.
#include "khy/modules/EditorModule.h"

#include "khy/Application.h"
#include "khy/EditorIcons.h"
#include "khy/EditorUi.h"
#include "khy/Gui.h"
#include "khy/Inventory.h"
#include "khy/Isolation.h"
#include "khy/modules/ModelModule.h"
#include "khy/modules/ScriptModule.h"

#include <nlohmann/json.hpp>

#include <filesystem>
#include <fstream>
#include <sstream>
#include <string>

namespace khy {

namespace fs = std::filesystem;
namespace tb = ui::icons::tb;

namespace {

struct ItemsTab {
    fs::path file;            // <project>/data/items.json ("" when the game has none)
    fs::file_time_type time{};
    std::string text;         // the file as read (written back by writeItemPlacement)
    ItemCatalog catalog;
    std::string problem;
    std::string item;         // the picked item's id
    int slot = -1;            // the picked place (EquipSlot), -1: the hand
    bool dragging = false;
    std::string dragBefore;   // the file's text when a drag started (its undo)
};

ItemsTab& itemsTab() {
    static ItemsTab t;
    return t;
}

std::string readText(const fs::path& p) {
    std::ifstream in(p, std::ios::binary);
    std::stringstream ss;
    ss << in.rdbuf();
    return ss.str();
}

bool writeText(const fs::path& p, const std::string& text) {
    isolation::ofstream out(p, std::ios::binary | std::ios::trunc); // only into the open project (R7)
    out << text;
    return bool(out);
}

// The catalog from the file, read again when it changed on disk (or was written here).
void refreshItems(ItemsTab& t, const std::string& project) {
    const fs::path file = project.empty() ? fs::path() : fs::path(project) / "data" / "items.json";
    std::error_code ec;
    if (file.empty() || !fs::is_regular_file(file, ec)) {
        t = ItemsTab{};
        return;
    }
    const auto time = fs::last_write_time(file, ec);
    if (file == t.file && time == t.time && !t.text.empty()) return;
    t.file = file;
    t.time = time;
    t.text = readText(file);
    t.catalog = ItemCatalog{};
    t.problem.clear();
    const nlohmann::json data = nlohmann::json::parse(t.text, nullptr, false, true);
    if (data.is_discarded() || !t.catalog.load(data, &t.problem)) {
        if (t.problem.empty()) t.problem = "not JSON";
    }
}

} // namespace

void EditorModule::studioItemsSection() {
    auto* scripts = m_app ? m_app->getModule<ScriptModule>() : nullptr;
    if (!scripts) return;
    ItemsTab& t = itemsTab();
    refreshItems(t, scripts->projectFolder());
    if (t.file.empty()) return; // a game without data items: nothing to show
    const float fs = gui::fontSize();
    if (!ui::section(tb::Backpack, "Items", true,
                     "The game's items (data/items.json): how a hand turns each one, and where it sits when worn on the back, a hip or the head. "
                     "Each change is written to the file at once; a running game that reads the file again shows it while you drag.",
                     t.catalog.all().empty() ? nullptr : std::to_string(t.catalog.all().size()).c_str()))
        return;
    if (!t.problem.empty()) {
        gui::textColored(gui::toVec4(ui::colour(ui::Colour::Bad)), "items.json: %s", t.problem.c_str());
        ui::endSection();
        return;
    }
    const ItemDef* def = t.catalog.find(t.item);
    gui::setNextItemWidth(fs * 12.0f);
    if (gui::beginCombo("##studioitem", def ? def->name.c_str() : "Pick an item")) {
        for (const ItemDef& d : t.catalog.all()) {
            if (!d.equipSlots) continue; // not something a body holds or wears
            if (gui::selectable((d.name + "##" + d.id).c_str(), d.id == t.item)) {
                t.item = d.id;
                t.slot = -1;
            }
        }
        gui::endCombo();
    }
    ui::explain("Item", "An item the body can hold or wear (items.json \"equip\").");
    def = t.catalog.find(t.item);
    if (!def) {
        gui::textDisabled("Pick an item to set how it is held and worn.");
        ui::endSection();
        return;
    }
    // Its places: the hand, then each slot it may be worn in.
    gui::sameLine();
    const bool handOk = def->equipSlots & (slotBit(EquipSlot::LeftHand) | slotBit(EquipSlot::RightHand));
    if (t.slot < 0 && !handOk) t.slot = -2;
    if (t.slot == -2)
        for (size_t s = 0; s < kEquipSlots; ++s)
            if (def->equipSlots & slotBit(static_cast<EquipSlot>(s))) {
                t.slot = int(s);
                break;
            }
    auto placeName = [](int slot) { return slot < 0 ? std::string("In the hand") : std::string("Worn: ") + equipSlotName(static_cast<EquipSlot>(slot)); };
    gui::setNextItemWidth(fs * 10.0f);
    if (gui::beginCombo("##studioitemslot", placeName(t.slot).c_str())) {
        if (handOk && gui::selectable("In the hand", t.slot < 0)) t.slot = -1;
        for (size_t s = 0; s < kEquipSlots; ++s) {
            const EquipSlot slot = static_cast<EquipSlot>(s);
            if (slot == EquipSlot::LeftHand || slot == EquipSlot::RightHand || !(def->equipSlots & slotBit(slot))) continue;
            if (gui::selectable(placeName(int(s)).c_str(), t.slot == int(s))) t.slot = int(s);
        }
        gui::endCombo();
    }
    ui::explain("Where", "In the hand: the grip point and a turn of the item in the hand. Worn: moved and turned from where the game puts it.");

    ItemDef next = *def;
    bool changed = false;
    auto row = [&](const char* label, const char* id, glm::vec3& v, float speed, float lo, float hi, const char* fmt, const char* tip) {
        gui::text("%s", label);
        gui::sameLine(fs * 7.0f);
        gui::setNextItemWidth(-fs * 2.2f);
        if (gui::dragFloat3(id, &v.x, speed, lo, hi, fmt)) changed = true;
        ui::tip(tip);
    };
    if (t.slot < 0) {
        row("Grip point", "##itempoint", next.hold.point, 0.002f, -1.0f, 1.0f, "%.3f m",
            "Where the middle of the palm goes, in the item's own space (metres): slide it along the handle.");
        row("Turn in hand", "##itemturn", next.hold.turn, 0.5f, -180.0f, 180.0f, "%.1f deg",
            "The item turned in the hand: pitch, yaw, roll in degrees about the grip's own axes.");
    } else {
        ItemPlace& p = next.worn[size_t(t.slot)];
        row("Move", "##wornmove", p.move, 0.002f, -1.0f, 1.0f, "%.3f m", "Moved from where the game puts it, in the slot's own axes (metres).");
        row("Turn", "##wornturn", p.turn, 0.5f, -180.0f, 180.0f, "%.1f deg", "Turned from where the game puts it: pitch, yaw, roll in degrees.");
        if (changed) p.set = true;
    }
    if (ui::button(tb::Refresh, "Reset", "Back to how the game places it on its own (this place only).")) {
        if (t.slot < 0) next.hold.point = glm::vec3(0.0f), next.hold.turn = glm::vec3(0.0f);
        else next.worn[size_t(t.slot)] = ItemPlace{};
        changed = true;
        t.dragBefore = t.text;
        t.dragging = true; // ends below: one undo step
    }
    if (changed) {
        if (!t.dragging) {
            t.dragging = true;
            t.dragBefore = t.text;
        }
        std::string text = t.text;
        std::string why;
        if (writeItemPlacement(text, next, &why) && writeText(t.file, text)) {
            t.text = text;
            t.time = {}; // read again next frame (refreshItems), with its catalog
        } else if (!why.empty()) {
            m_status = "items.json: " + why;
            m_statusUntil = float(gui::time()) + 5.0f;
        }
    }
    if (t.dragging && !gui::isAnyItemActive()) {
        t.dragging = false;
        const fs::path file = t.file;
        const std::string before = t.dragBefore, after = t.text;
        if (before != after) {
            auto put = [file](const std::string& text) { writeText(file, text); }; // the tab reads it again (its time changed)
            m_undo.push({ "items.json: " + def->id, [put, before] { put(before); }, [put, after] { put(after); } });
        }
    }
    gui::textDisabled("Saved in %s", t.file.filename().string().c_str());
    ui::endSection();
}

void EditorModule::studioObjectTab() {
    auto* models = m_app ? m_app->getModule<ModelModule>() : nullptr;
    // The thing the tab works on: the one picked in the scene (a model that is not the stage's copy).
    if (m_hasSelection && m_selected.kind == Item::Kind::Model && models && models->instanceModel(m_selected.id) != 0 &&
        models->modelPath(models->instanceModel(m_selected.id)).rfind("studio:", 0) != 0 && m_selected.id != m_objAnimOf) {
        objectAnimStopPreview();
        m_objAnimOf = m_selected.id;
    }
    if (!m_objAnimOf || !models || models->instanceModel(m_objAnimOf) == 0) {
        ui::hintf("Pick a thing in the scene (a bike, a door, a wheelbarrow) to give it parts, seats and animations of its own.");
        return;
    }
    m_objAnimOpen = true; // the preview keeps running while this tab shows
    objectAnimBody();
}

void EditorModule::studioInteractTab() {
    auto* models = m_app ? m_app->getModule<ModelModule>() : nullptr;
    if (!m_hasSelection || m_selected.kind != Item::Kind::Model || !models || models->instanceModel(m_selected.id) == 0) {
        ui::hintf("Pick a thing in the scene: its tags (what it is to the game), where a body meets it (grab points, a seat) and its "
                  "grip are set here and saved in interactions.json.");
        return;
    }
    interactInspector(m_selected);
}

} // namespace khy
