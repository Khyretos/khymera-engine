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

#include <algorithm>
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
    int shownFrame = -1;      // the frame the section last showed the picked item (the viewport's gizmo is on it then)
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
        // The fingers (Kees 2026-11-30: the lantern's fingers sit wrong): they close on their own round a handle of this
        // size along the grip's up axis; the kind says which close. Until set here the game's own values hold.
        gui::text("Fingers");
        gui::sameLine(fs * 7.0f);
        const char* kinds[] = { "Whole hand", "Pinch", "Trigger finger out" };
        gui::setNextItemWidth(fs * 9.0f);
        if (gui::beginCombo("##itemgripkind", next.hold.hasKind ? kinds[int(next.hold.kind)] : "Game's own")) {
            for (int k = 0; k < 3; ++k)
                if (gui::selectable(kinds[k], next.hold.hasKind && int(next.hold.kind) == k)) {
                    next.hold.kind = ItemGrip::Kind(k);
                    next.hold.hasKind = true;
                    changed = true;
                }
            gui::endCombo();
        }
        ui::tip("Which fingers close: all of them round a handle, the thumb with two fingers (a ball, an apple), or all but the "
                "index finger (a gun's trigger).");
        gui::text("Handle");
        gui::sameLine(fs * 7.0f);
        glm::vec2 handle(next.hold.radius * 1000.0f, next.hold.length * 1000.0f);
        gui::setNextItemWidth(-fs * 2.2f);
        if (gui::dragFloat2("##itemhandle", &handle.x, 0.2f, 1.0f, 300.0f, "%.1f mm")) {
            next.hold.radius = handle.x / 1000.0f;
            next.hold.length = handle.y / 1000.0f;
            next.hold.hasRadius = next.hold.hasLength = true;
            changed = true;
        }
        ui::tip(next.hold.hasRadius ? "The handle the fingers close round: its radius, and how far it runs either side of the palm (mm)."
                                    : "The handle the fingers close round: its radius, and how far it runs either side of the palm (mm). "
                                      "Not set yet: the game uses its own size until you drag this.");
        gui::textDisabled("Turn in hand lays the handle along another axis (a lantern's bail across the top).");
    } else {
        ItemPlace& p = next.worn[size_t(t.slot)];
        row("Move", "##wornmove", p.move, 0.002f, -1.0f, 1.0f, "%.3f m", "Moved from where the game puts it, in the slot's own axes (metres).");
        row("Turn", "##wornturn", p.turn, 0.5f, -180.0f, 180.0f, "%.1f deg", "Turned from where the game puts it: pitch, yaw, roll in degrees.");
        if (changed) p.set = true;
    }
    if (ui::button(tb::Refresh, "Reset", "Back to how the game places it on its own (this place only).")) {
        if (t.slot < 0) {
            const ItemHold fresh;
            next.hold.point = fresh.point, next.hold.turn = fresh.turn;
            next.hold.radius = fresh.radius, next.hold.length = fresh.length, next.hold.kind = fresh.kind;
            next.hold.hasRadius = next.hold.hasLength = next.hold.hasKind = false;
        }
        else next.worn[size_t(t.slot)] = ItemPlace{};
        changed = true;
        t.dragBefore = t.text;
        t.dragging = true; // ends below: one undo step
    }
    // A game that came with the engine and is not in Git asks first ("Make your own copy?"): nothing is written to the
    // engine's files before that is answered (BUILD 2026-11-30: the file was changed while the question was still open).
    if (changed && askOwnCopyFirst(nullptr)) changed = false;
    if (changed) {
        if (!t.dragging) {
            t.dragging = true;
            t.dragBefore = t.text;
        }
        studioWriteItem(next);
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
    ShownEquip shown;
    const EquipSlot place = t.slot < 0 ? EquipSlot::RightHand : static_cast<EquipSlot>(t.slot);
    const bool onShow = shownEquip(def->id, place, shown) || (t.slot < 0 && shownEquip(def->id, EquipSlot::LeftHand, shown));
    t.shownFrame = onShow ? gui::frameCount() : -1;
    if (onShow) gui::textDisabled("The gizmo in the scene moves and turns it too (W move, E turn).");
    else gui::textDisabled("Equip it in the game (%s) to move it with a gizmo in the scene.", placeName(t.slot).c_str());
    gui::textDisabled("Saved in %s", t.file.filename().string().c_str());
    ui::endSection();
}

bool EditorModule::studioWriteItem(const ItemDef& next) {
    ItemsTab& t = itemsTab();
    if (t.file.empty() || askOwnCopyFirst(nullptr)) return false;
    std::string text = t.text;
    std::string why;
    if (writeItemPlacement(text, next, &why) && writeText(t.file, text)) {
        t.text = text;
        t.time = {}; // read again next frame (refreshItems), with its catalog
        return true;
    }
    if (!why.empty()) {
        m_status = "items.json: " + why;
        m_statusUntil = float(gui::time()) + 5.0f;
    }
    return false;
}

// The gizmo on the item the Holding tab has picked, where the game shows it (khy::ShownEquip): dragging it writes the same
// move and turn (worn) or grip point and turn (in the hand) as the number fields, one undo step per drag.
bool EditorModule::studioItemGizmo(GizmoTarget& out) {
    ItemsTab& t = itemsTab();
    if (t.shownFrame < 0 || gui::frameCount() - t.shownFrame > 2) return false; // the section is not showing it
    const ItemDef* def = t.catalog.find(t.item);
    if (!def) return false;
    ShownEquip shown;
    const bool hand = t.slot < 0;
    const EquipSlot place = hand ? EquipSlot::RightHand : static_cast<EquipSlot>(t.slot);
    if (!shownEquip(def->id, place, shown) && !(hand && shownEquip(def->id, EquipSlot::LeftHand, shown))) return false;
    out.label = def->name + (hand ? " in the hand" : std::string(" on the ") + equipSlotName(place));
    out.matrix = hand ? shown.parent * glm::inverse(def->hold.frame()) : shown.parent * def->worn[size_t(t.slot)].matrix() * shown.own;
    out.allowed = gui::gizmo::Translate | gui::gizmo::Rotate;
    out.fallback = gui::gizmo::Translate;
    const std::string id = def->id;
    const int slot = t.slot;
    const glm::mat3 startTurn(out.matrix);
    out.set = [this, id, slot, shown, hand, startTurn](const glm::mat4& m) {
        ItemsTab& tab = itemsTab();
        const ItemDef* d = tab.catalog.find(id);
        if (!d) return;
        ItemDef next = *d;
        // A move only (the gizmo's arrows): the turn stays exactly as written, not read back through the matrices.
        float turned = 0.0f;
        for (int c = 0; c < 3; ++c) turned = std::max(turned, glm::length(glm::vec3(m[c]) - startTurn[c]));
        const bool moveOnly = turned < 1e-4f;
        if (hand) {
            const glm::vec3 keep = next.hold.turn;
            holdForWorld(next.hold, shown.parent, m);
            if (moveOnly) next.hold.turn = keep;
        } else {
            const glm::vec3 keep = next.worn[size_t(slot)].turn;
            next.worn[size_t(slot)] = placeForWorld(shown.parent, shown.own, m);
            if (moveOnly) next.worn[size_t(slot)].turn = keep;
        }
        if (studioWriteItem(next)) {
            // The catalog follows at once, so the next frame's gizmo starts from what was just written.
            const nlohmann::json data = nlohmann::json::parse(tab.text, nullptr, false, true);
            ItemCatalog fresh;
            if (!data.is_discarded() && fresh.load(data, nullptr)) tab.catalog = std::move(fresh);
        }
    };
    return true;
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
