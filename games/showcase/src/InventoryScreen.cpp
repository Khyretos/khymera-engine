// khy_demo's bag (Kees, 2026-09-28: "a grid like escape from tarkof or
// resident evil where you see a description of each item weight and
// etc."): Tab, I or View opens it over the game, which keeps
// running (View on a controller: the pause menu is Start). On the left what you wear and hold, in the middle the grid
// where every item takes its cells, on the right the details of the one
// under the cursor, below the weight you carry.
//
// The arrows, WASD, the d-pad, the left stick or the mouse move the
// cursor; A, Space, Enter or a click takes the item there and places it
// again (on a cell, or on an equipment slot to equip it); R or Y turns
// what you're moving; E, X or a right-click equips or takes off; Q or RB
// drops it in front of you; T or the right stick sorts the bag; B, View,
// Tab, Backspace or Esc closes it (or first puts back what you're moving).

#include "ShowcaseModule.h"
#include "khy/RuntimeFolder.h"

#include "khy/Application.h"
#include "khy/Index.h"
#include "khy/Log.h"
#include "khy/Timers.h"
#include "khy/modules/GameShellModule.h"
#include "khy/modules/InputModule.h"
#include "khy/modules/RigidBodyModule.h"
#include "khy/modules/UiModule.h"


#include <algorithm>
#include <cmath>
#include <cstdio>
#include <string>
#include <vector>

namespace khy_showcase {

namespace {

constexpr int kCell = 46; // dp per cell, the 1 dp gap included
// The equipment column, top to bottom.
constexpr khy::EquipSlot kSlotOrder[] = { khy::EquipSlot::Head,      khy::EquipSlot::Back,   khy::EquipSlot::LeftHand,
                                          khy::EquipSlot::RightHand, khy::EquipSlot::HipLeft, khy::EquipSlot::HipRight };
constexpr int kSlotRows = static_cast<int>(std::size(kSlotOrder));
const char* const kSlotTitles[] = { "Head", "Back", "Left hand", "Right hand", "Left hip", "Right hip" };

std::string hexColor(const glm::vec3& c) {
    char buf[16];
    const auto u = [](float f) { return static_cast<unsigned>(std::lround(std::clamp(f, 0.0f, 1.0f) * 255.0f)); };
    std::snprintf(buf, sizeof(buf), "#%02x%02x%02x", u(c.r), u(c.g), u(c.b));
    return buf;
}

std::string kg(float v) {
    char buf[32];
    std::snprintf(buf, sizeof(buf), v < 0.1f ? "%.3f kg" : "%.1f kg", static_cast<double>(v));
    return buf;
}

} // namespace

void ShowcaseModule::buildInventoryScreen() {
    khy::InputMap& in = m_input->map(0);
    using IM = khy::InputModule;
    in.defineAction({ "inv.open", "Open the bag", "Showcase", "invclosed" });
    in.addBinding(IM::bind("inv.open", IM::key(khy::Key::Tab)));
    in.addBinding(IM::bind("inv.open", IM::key(khy::Key::I)));
    in.addBinding(IM::bind("inv.open", IM::pad(khy::PadButton::Back))); // View: the pause menu is Start (Hud.cpp)
    struct A { const char* id; const char* label; };
    for (A a : { A{ "inv.close", "Bag: close" }, A{ "inv.up", "Bag: up" }, A{ "inv.down", "Bag: down" }, A{ "inv.left", "Bag: left" },
                 A{ "inv.right", "Bag: right" }, A{ "inv.pick", "Bag: take / place" }, A{ "inv.rotate", "Bag: turn" },
                 A{ "inv.equip", "Bag: equip / take off" }, A{ "inv.drop", "Bag: drop" }, A{ "inv.sort", "Bag: sort" } })
        in.defineAction({ a.id, a.label, "Showcase", "invlist" });
    for (khy::Key k : { khy::Key::Tab, khy::Key::I, khy::Key::Backspace }) in.addBinding(IM::bind("inv.close", IM::key(k)));
    in.addBinding(IM::bind("inv.close", IM::pad(khy::PadButton::East)));
    in.addBinding(IM::bind("inv.close", IM::pad(khy::PadButton::Back)));
    struct Dir { const char* id; khy::Key a, b; khy::PadButton pad; khy::PadAxis axis; int sign; };
    for (Dir d : { Dir{ "inv.up", khy::Key::W, khy::Key::Up, khy::PadButton::DpadUp, khy::PadAxis::LeftY, -1 },
                   Dir{ "inv.down", khy::Key::S, khy::Key::Down, khy::PadButton::DpadDown, khy::PadAxis::LeftY, 1 },
                   Dir{ "inv.left", khy::Key::A, khy::Key::Left, khy::PadButton::DpadLeft, khy::PadAxis::LeftX, -1 },
                   Dir{ "inv.right", khy::Key::D, khy::Key::Right, khy::PadButton::DpadRight, khy::PadAxis::LeftX, 1 } }) {
        in.addBinding(IM::bind(d.id, IM::key(d.a)));
        in.addBinding(IM::bind(d.id, IM::key(d.b)));
        in.addBinding(IM::bind(d.id, IM::pad(d.pad)));
        in.addBinding(IM::bind(d.id, IM::padAxis(d.axis, static_cast<int8_t>(d.sign))));
    }
    for (khy::Key k : { khy::Key::Space, khy::Key::Return, khy::Key::KeypadEnter }) in.addBinding(IM::bind("inv.pick", IM::key(k)));
    in.addBinding(IM::bind("inv.pick", IM::pad(khy::PadButton::South)));
    in.addBinding(IM::bind("inv.rotate", IM::key(khy::Key::R)));
    in.addBinding(IM::bind("inv.rotate", IM::pad(khy::PadButton::North)));
    in.addBinding(IM::bind("inv.equip", IM::key(khy::Key::E)));
    in.addBinding(IM::bind("inv.equip", IM::pad(khy::PadButton::West)));
    in.addBinding(IM::bind("inv.drop", IM::key(khy::Key::Q)));
    in.addBinding(IM::bind("inv.drop", IM::pad(khy::PadButton::RightShoulder)));
    in.addBinding(IM::bind("inv.sort", IM::key(khy::Key::T)));
    in.addBinding(IM::bind("inv.sort", IM::pad(khy::PadButton::RightStick)));
    in.setContextEnabled("invlist", false);

    if (!m_ui) return;
    m_invPage = std::make_unique<khy::ui::Page>(*m_app, "inv");
    for (const char* list : { "cells", "tiles", "slots" }) m_invPage->declare(list, khy::ui::Value::list());
    for (const char* flag : { "open", "info_any", "heavy" }) m_invPage->declare(flag, false);
    for (const char* text : { "info_name", "info_category", "info_desc", "info_weight", "info_size", "info_equip", "weight", "weight_bar", "note", "keys" })
        m_invPage->declare(text, "");
    // A press on a cell or a slot is only noted here: which mouse button made it comes with the input event (invMouseDown).
    m_invPage->on("cellhover", [this](const khy::ui::Args& args) {
        if (args.empty()) return;
        const int x = args[0].asInt() % m_inv.columns(), y = args[0].asInt() / m_inv.columns();
        if (x == m_invX && y == m_invY) return;
        m_invX = x;
        m_invY = y;
        m_invDirty = true;
    });
    m_invPage->on("celldown", [this](const khy::ui::Args& args) {
        if (args.empty()) return;
        m_invPressed = { args[0].asInt() % m_inv.columns(), args[0].asInt() / m_inv.columns() };
    });
    m_invPage->on("slothover", [this](const khy::ui::Args& args) {
        if (args.empty() || (m_invX == -1 && m_invY == args[0].asInt())) return;
        m_invX = -1;
        m_invY = args[0].asInt();
        m_invDirty = true;
    });
    m_invPage->on("slotdown", [this](const khy::ui::Args& args) {
        if (!args.empty()) m_invPressed = { -1, args[0].asInt() };
    });
    m_invPage->on("sort", [this](const khy::ui::Args&) {
        m_invNote = m_inv.sort(m_items) ? "Sorted" : "Not enough room to sort";
        m_invDirty = true;
    });
    m_invPage->on("close", [this](const khy::ui::Args&) { openInventory(false); });
    if (!m_invPage->load("ui/showcase_inventory.rml")) {
        khy::log::get(name())->warn("bag: could not load ui/showcase_inventory.rml");
        m_invPage.reset();
        return;
    }
    m_invPage->show();
}

// The mouse button that went with a press on a cell or a slot (Page handlers don't know it): right equips or takes off, left takes or places.
void ShowcaseModule::invMouseDown(khy::MouseButton button) {
    if (m_invPressed.y < 0) return;
    m_invX = m_invPressed.x;
    m_invY = m_invPressed.y;
    m_invPressed = glm::ivec2(0, -1);
    if (button == khy::MouseButton::Right) invEquipToggle();
    else if (button == khy::MouseButton::Left) invPress();
}

void ShowcaseModule::openInventory(bool open) {
    if (open == m_invOpen) return;
    if (open) {
        openSpawnMenu(false);
        openMap(false);
    }
    m_invOpen = open;
    khy::InputMap& in = m_input->map(0);
    in.setContextEnabled("invlist", open);
    in.setContextEnabled("invclosed", !open);
    if (open) {
        m_invRecapture = m_captured;
        if (m_captured) setCaptured(false);
        m_invNote.clear();
        if (m_invX >= m_inv.columns() || m_invY >= m_inv.rows()) m_invX = m_invY = 0;
    } else {
        m_invMoving = 0; // whatever was being moved stays where it was
        if (m_invRecapture) {
            setCaptured(true);
            m_swallowFire = true;
        }
    }
    m_invHeldDir = glm::ivec2(0);
    m_invRepeat = 0.0f;
    m_invDirty = true;
    if (!open) refreshInventory(); // a closed bag is not updated any more: hide its page now
}

const khy::InventoryItem* ShowcaseModule::invUnderCursor() const {
    if (m_invX < 0) return m_invY >= 0 && m_invY < kSlotRows ? m_inv.equipped(kSlotOrder[m_invY]) : nullptr;
    return m_inv.at(m_invX, m_invY);
}

void ShowcaseModule::invPress() {
    m_invDirty = true;
    if (!m_invMoving) {
        if (const khy::InventoryItem* it = invUnderCursor()) {
            m_invMoving = it->uid;
            m_invMovingRotated = it->rotated;
            m_invNote.clear();
            // Grab it by its corner: the cursor goes there, so the ghost starts where the item is.
            if (m_invX >= 0) {
                m_invX = it->x;
                m_invY = it->y;
            }
        }
        return;
    }
    const khy::InventoryItem* it = m_inv.find(m_invMoving);
    const khy::ItemDef* def = it ? m_items.find(it->id) : nullptr;
    if (!def) {
        m_invMoving = 0;
        return;
    }
    bool done = false;
    if (m_invX < 0) {
        const khy::EquipSlot slot = kSlotOrder[std::clamp(m_invY, 0, kSlotRows - 1)];
        if (!(def->equipSlots & khy::slotBit(slot))) m_invNote = def->name + " doesn't go there";
        else {
            done = m_inv.equip(m_items, m_invMoving, slot);
            if (!done) m_invNote = "No room in the bag for what's there";
        }
    } else {
        done = m_inv.move(m_items, m_invMoving, m_invX, m_invY, m_invMovingRotated);
        if (!done) m_invNote = "It doesn't fit there";
    }
    khy::log::get(name())->info("bag: {} {} to {}", done ? "placed" : "could not place", def->id,
                                m_invX < 0 ? std::string(kSlotTitles[std::clamp(m_invY, 0, kSlotRows - 1)]) : fmt::format("{},{}{}", m_invX, m_invY, m_invMovingRotated ? " turned" : ""));
    if (done) {
        m_invMoving = 0;
        m_invNote.clear();
        syncEquipment();
    }
}

void ShowcaseModule::invEquipToggle() {
    m_invDirty = true;
    const khy::InventoryItem* it = m_invMoving ? m_inv.find(m_invMoving) : invUnderCursor();
    const khy::ItemDef* def = it ? m_items.find(it->id) : nullptr;
    if (!def) return;
    const uint32_t uid = it->uid;
    if (it->slot >= 0) {
        if (!m_inv.unequip(m_items, static_cast<khy::EquipSlot>(it->slot))) m_invNote = "No room in the bag to take it off";
    } else if (def->equipSlots == 0) {
        m_invNote = def->name + " can't be equipped";
    } else {
        // The first slot it fits that's empty, else the first it fits (a swap).
        int pick = -1;
        for (size_t s = 0; s < khy::kEquipSlots && pick < 0; ++s)
            if ((def->equipSlots & khy::slotBit(static_cast<khy::EquipSlot>(s))) && !m_inv.equipped(static_cast<khy::EquipSlot>(s))) pick = static_cast<int>(s);
        for (size_t s = 0; s < khy::kEquipSlots && pick < 0; ++s)
            if (def->equipSlots & khy::slotBit(static_cast<khy::EquipSlot>(s))) pick = static_cast<int>(s);
        if (!m_inv.equip(m_items, uid, static_cast<khy::EquipSlot>(pick))) m_invNote = "No room in the bag for what's there";
        else m_invNote = def->name + ": " + khy::equipSlotName(static_cast<khy::EquipSlot>(pick));
    }
    m_invMoving = 0;
    syncEquipment();
}

void ShowcaseModule::invDrop() {
    m_invDirty = true;
    const khy::InventoryItem* it = m_invMoving ? m_inv.find(m_invMoving) : invUnderCursor();
    if (!it) return;
    const std::string id = it->id;
    const int count = it->count;
    m_inv.remove(it->uid);
    m_invMoving = 0;
    dropItem(id, count, spawnSpot(0.9f) + glm::vec3(0.0f, 0.3f, 0.0f));
    khy::log::get(name())->info("bag: dropped {} x{}", id, count);
    if (const khy::ItemDef* def = m_items.find(id)) m_invNote = "Dropped " + (count > 1 ? std::to_string(count) + " x " : std::string()) + def->name;
    syncEquipment();
}

void ShowcaseModule::updateInventory(float dt) {
    khy::InputMap& in = m_input->map(0);
    if (m_menuOpen) {
        openInventory(false);
        in.setContextEnabled("invclosed", false);
        return;
    }
    if (!m_invOpen) {
        in.setContextEnabled("invclosed", !m_spawnOpen && !m_mapOpen);
        if (in.pressed("inv.open")) openInventory(true);
        return; // opened this frame: the key that opened it isn't also a close
    }
    if (in.pressed("inv.close")) {
        if (m_invMoving) { // put back first
            m_invMoving = 0;
            m_invDirty = true;
        } else {
            openInventory(false);
            return;
        }
    }
    // The cursor: one step on press, then repeating while held.
    const glm::ivec2 dir(in.held("inv.right") ? 1 : in.held("inv.left") ? -1 : 0, in.held("inv.down") ? 1 : in.held("inv.up") ? -1 : 0);
    glm::ivec2 step(0);
    if (dir != m_invHeldDir) {
        m_invHeldDir = dir;
        m_invRepeat = 0.35f;
        step = dir;
    } else if (dir != glm::ivec2(0) && khy::tickDown(m_invRepeat, dt)) {
        m_invRepeat = 0.1f;
        step = dir;
    }
    if (step != glm::ivec2(0)) {
        m_invX = std::clamp(m_invX + step.x, -1, m_inv.columns() - 1);
        m_invY = std::clamp(m_invY + step.y, 0, (m_invX < 0 ? kSlotRows : m_inv.rows()) - 1);
        m_invDirty = true;
    }
    if (in.pressed("inv.pick")) invPress();
    if (in.pressed("inv.rotate") && m_invMoving) {
        m_invMovingRotated = !m_invMovingRotated;
        m_invDirty = true;
    }
    if (in.pressed("inv.equip")) invEquipToggle();
    if (in.pressed("inv.drop")) invDrop();
    if (in.pressed("inv.sort")) {
        m_invNote = m_inv.sort(m_items) ? "Sorted" : "Not enough room to sort";
        m_invDirty = true;
    }
    if (m_invDirty) refreshInventory();
}

// Everything the screen shows, from m_inv and the cursor.
void ShowcaseModule::refreshInventory() {
    m_invDirty = false;
    if (!m_invPage) return;
    const int cols = m_inv.columns(), rows = m_inv.rows();
    const khy::InventoryItem* moving = m_invMoving ? m_inv.find(m_invMoving) : nullptr;
    const khy::ItemDef* movingDef = moving ? m_items.find(moving->id) : nullptr;
    if (!movingDef) m_invMoving = 0;
    // Cells: the cursor, or where what's being moved would land.
    m_invCells.assign(khy::toIndex(cols * rows), InvCell{});
    if (movingDef && m_invX >= 0) {
        const int w = m_invMovingRotated ? movingDef->height : movingDef->width, h = m_invMovingRotated ? movingDef->width : movingDef->height;
        const khy::InventoryItem* there = m_inv.at(m_invX, m_invY);
        const bool merge = there && there->uid != moving->uid && there->id == moving->id && movingDef->maxStack > 1;
        const bool fits = merge || m_inv.fits(*movingDef, m_invX, m_invY, m_invMovingRotated, moving->uid);
        for (int y = m_invY; y < std::min(rows, m_invY + h); ++y)
            for (int x = m_invX; x < std::min(cols, m_invX + w); ++x) (fits ? m_invCells[khy::toIndex(y * cols + x)].ok : m_invCells[khy::toIndex(y * cols + x)].bad) = true;
    } else if (m_invX >= 0) {
        // The whole item under the cursor lights up, or the one cell.
        if (const khy::InventoryItem* it = m_inv.at(m_invX, m_invY)) {
            for (int y = it->y; y < it->y + it->h; ++y)
                for (int x = it->x; x < it->x + it->w; ++x) m_invCells[khy::toIndex(y * cols + x)].cursor = true;
        } else {
            m_invCells[khy::toIndex(m_invY * cols + m_invX)].cursor = true;
        }
    }
    // Tiles: one per item in the grid.
    m_invTiles.clear();
    for (const khy::InventoryItem& it : m_inv.items()) {
        if (it.slot >= 0) continue;
        const khy::ItemDef* def = m_items.find(it.id);
        if (!def) continue;
        char style[160];
        std::snprintf(style, sizeof(style), "left: %ddp; top: %ddp; width: %ddp; height: %ddp; background-color: %s;", it.x * kCell + 1, it.y * kCell + 1,
                      it.w * kCell - 2, it.h * kCell - 2, hexColor(def->color * 0.75f).c_str());
        InvTile t;
        t.style = style;
        t.label = def->name;
        t.count = it.count > 1 ? std::to_string(it.count) : std::string();
        t.moving = it.uid == m_invMoving;
        m_invTiles.push_back(std::move(t));
    }
    // The equipment column.
    m_invSlots.clear();
    for (int k = 0; k < kSlotRows; ++k) {
        InvSlot s;
        s.name = kSlotTitles[k];
        const khy::InventoryItem* it = m_inv.equipped(kSlotOrder[k]);
        const khy::ItemDef* def = it ? m_items.find(it->id) : nullptr;
        s.item = def ? def->name : std::string();
        s.style = def ? "background-color: " + hexColor(def->color * 0.75f) + ";" : std::string();
        s.cursor = m_invX < 0 && m_invY == k;
        s.fits = movingDef && (movingDef->equipSlots & khy::slotBit(kSlotOrder[k]));
        m_invSlots.push_back(std::move(s));
    }
    // Details of what's being moved, else what's under the cursor.
    const khy::InventoryItem* shown = moving ? moving : invUnderCursor();
    const khy::ItemDef* def = shown ? m_items.find(shown->id) : nullptr;
    m_invInfo = InvDetails{};
    if (def) {
        m_invInfo.any = true;
        m_invInfo.name = shown->count > 1 ? def->name + " (" + std::to_string(shown->count) + ")" : def->name;
        m_invInfo.category = def->category;
        m_invInfo.description = def->description;
        m_invInfo.weight = shown->count > 1 ? kg(def->weight * static_cast<float>(shown->count)) + " (" + kg(def->weight) + " each)" : kg(def->weight);
        m_invInfo.size = std::to_string(def->width) + " x " + std::to_string(def->height) + " cells" +
                         (def->maxStack > 1 ? ", " + std::to_string(def->maxStack) + " to a cell" : std::string());
        std::string slots;
        for (size_t s = 0; s < khy::kEquipSlots; ++s)
            if (def->equipSlots & khy::slotBit(static_cast<khy::EquipSlot>(s))) slots += (slots.empty() ? "" : ", ") + std::string(khy::equipSlotName(static_cast<khy::EquipSlot>(s)));
        if (shown->slot >= 0) m_invInfo.equip = std::string("Equipped: ") + khy::equipSlotName(static_cast<khy::EquipSlot>(shown->slot));
        else if (!slots.empty()) m_invInfo.equip = "Equips to: " + slots;
    }
    // Weight.
    const float w = m_inv.weight(m_items), max = m_inv.maxWeight();
    char buf[96];
    std::snprintf(buf, sizeof(buf), "%.1f / %.0f kg", static_cast<double>(w), static_cast<double>(max));
    m_invWeight = buf;
    std::snprintf(buf, sizeof(buf), "width: %.0f%%;", static_cast<double>(std::min(100.0f, w / std::max(max, 0.1f) * 100.0f)));
    m_invWeightBar = buf;
    const float f = loadFactor();
    m_invHeavy = f < 1.0f;
    if (m_invNote.empty() && f < 1.0f) m_invNote = f < 0.5f ? "Overloaded: you can barely move" : "Heavy: you move slower";
    // The keys for the device in use.
    const khy::InputModule* input = m_app->getModule<khy::InputModule>();
    const std::string keys = moving ? "{inv.pick} place   {inv.rotate} turn   {inv.equip} equip   {inv.drop} drop   {inv.close} put back"
                                    : "{inv.pick} take   {inv.equip} equip or take off   {inv.drop} drop   {inv.sort} sort   {inv.close} close";
    m_invKeys = input ? input->promptText(keys) : keys;
    namespace ui = khy::ui;
    ui::Value cells = ui::Value::list(), tiles = ui::Value::list(), slots = ui::Value::list();
    for (const InvCell& c : m_invCells) {
        ui::Value v = ui::Value::object();
        v["cursor"] = c.cursor;
        v["ok"] = c.ok;
        v["bad"] = c.bad;
        cells.push(std::move(v));
    }
    for (const InvTile& tile : m_invTiles) {
        ui::Value v = ui::Value::object();
        v["style"] = tile.style;
        v["label"] = tile.label;
        v["count"] = tile.count;
        v["moving"] = tile.moving;
        tiles.push(std::move(v));
    }
    for (const InvSlot& slot : m_invSlots) {
        ui::Value v = ui::Value::object();
        v["name"] = slot.name;
        v["item"] = slot.item;
        v["style"] = slot.style;
        v["cursor"] = slot.cursor;
        v["fits"] = slot.fits;
        slots.push(std::move(v));
    }
    m_invPage->set("open", m_invOpen);
    m_invPage->set("cells", std::move(cells));
    m_invPage->set("tiles", std::move(tiles));
    m_invPage->set("slots", std::move(slots));
    m_invPage->set("info_any", m_invInfo.any);
    m_invPage->set("info_name", m_invInfo.name);
    m_invPage->set("info_category", m_invInfo.category);
    m_invPage->set("info_desc", m_invInfo.description);
    m_invPage->set("info_weight", m_invInfo.weight);
    m_invPage->set("info_size", m_invInfo.size);
    m_invPage->set("info_equip", m_invInfo.equip);
    m_invPage->set("weight", m_invWeight);
    m_invPage->set("weight_bar", m_invWeightBar);
    m_invPage->set("heavy", m_invHeavy);
    m_invPage->set("note", m_invNote);
    m_invPage->set("keys", m_invKeys);
}

} // namespace khy_showcase
