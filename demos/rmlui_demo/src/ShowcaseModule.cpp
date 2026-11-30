#include "ShowcaseModule.h"
#include "khy/Parse.h"

#include "khy/Application.h"
#include "khy/DevTools.h"
#include "khy/Log.h"
#include "khy/Timers.h"
#include "khy/modules/SettingsModule.h"
#include "khy/modules/UiModule.h"
#include "khy/ui/Page.h"
#include "khy/modules/InputModule.h"
#include "khy/modules/GameShellModule.h"
#include "khy/ButtonPrompts.h"
#include "InputScreen.h"

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <typeindex>

namespace khy_demo {

namespace {

const char* kScreens[] = { "menu", "settings", "input", "inventory", "hud", "dialog", "loading" };
const char* kDocumentFiles[] = { "main_menu.rml", "settings.rml", "input.rml", "inventory.rml", "hud.rml", "dialog.rml", "loading.rml" };

int rarityRank(const std::string& r) {
    if (r == "legendary") return 5;
    if (r == "epic") return 4;
    if (r == "rare") return 3;
    if (r == "uncommon") return 2;
    if (r == "common") return 1;
    return 0;
}

using khy::ui::Args;
using khy::ui::Value;

std::string argString(const Args& args, size_t i) { return i < args.size() ? args[i].asText() : std::string(); }

int argInt(const Args& args, size_t i) { return i < args.size() ? args[i].asInt() : -1; }

Value itemValue(const ShowcaseModule::Item& it) {
    Value v = Value::object();
    v["icon"] = it.icon; v["name"] = it.name; v["rarity"] = it.rarity; v["category"] = it.category; v["description"] = it.description;
    v["count"] = it.count; v["power"] = it.power; v["armor"] = it.armor; v["weight"] = it.weight; v["value"] = it.value;
    v["slot_label"] = it.slotLabel;
    return v;
}

template <typename T, typename F>
Value listOf(const std::vector<T>& items, F toValue) {
    Value list = Value::list();
    for (const T& item : items) list.push(toValue(item));
    return list;
}

Value stringList(const std::vector<std::string>& items) {
    return listOf(items, [](const std::string& s) { return Value(s); });
}

ShowcaseModule::Item makeItem(const char* icon, const char* name, const char* rarity, const char* category,
                              const char* equipType, int power, int armor, float weight, int value, int count,
                              const char* description) {
    ShowcaseModule::Item it;
    it.icon = icon; it.name = name; it.rarity = rarity; it.category = category; it.equipType = equipType;
    it.power = power; it.armor = armor; it.weight = weight; it.value = value; it.count = count;
    it.description = description;
    return it;
}

} // namespace

std::vector<khy::ModuleDependency> ShowcaseModule::dependencies() const {
    return {
        { std::type_index(typeid(khy::UiModule)), true, "shows the screens as pages" },
        { std::type_index(typeid(khy::SettingsModule)), true, "the settings screen edits and applies EngineSettings" },
        { std::type_index(typeid(InputScreen)), true, "the input screen is a page of its own (input.rml)" },
    };
}

float ShowcaseModule::random01() {
    m_rng = m_rng * 1664525u + 1013904223u;
    return static_cast<float>((m_rng >> 8) & 0xFFFFFF) / static_cast<float>(0xFFFFFF);
}

// ------------------------------------------------------------------ init

void ShowcaseModule::init(khy::Application& app) {
    m_app = &app;
    m_ui = app.getModule<khy::UiModule>();
    m_settings = app.getModule<khy::SettingsModule>();
    // The menu screens are tapped: the touch stick and buttons show only on the game-like ones.
    if (khy::InputModule* input = app.getModule<khy::InputModule>()) input->addTouchHider([this] { return m_screen != "hud" && m_screen != "input"; });

    buildNavModel();
    buildMenuModel();
    buildSettingsModel();
    buildInventoryModel();
    buildHudModel();
    buildDialogModel();
    buildLoadingModel();

    for (size_t i = 0; i < std::size(kScreens); ++i) {
        const std::string screen = kScreens[i];
        if (screen == "input") continue; // InputScreen loads its own page
        auto& page = m_pages[screen];
        if (!page || !page->load(uiPath(kDocumentFiles[i])))
            khy::log::get(name())->error("could not load 'ui/{}' -- the build copies ui/ into the runtime folder (bin/runtime/ui/)", kDocumentFiles[i]);
    }
    if (!m_nav->load(uiPath("nav.rml"))) m_nav.reset();
    // KHY_SHOWCASE_START=<screen> opens straight on one screen: handy
    // while iterating on a single .rml file, and for screenshots.
    const char* start = khy::dev::env("KHY_SHOWCASE_START");
    const auto known = [this](const std::string& s) { return s == "input" || (m_pages.count(s) && m_pages[s]->loaded()); };
    setScreen(start && known(start) ? start : "menu");
}

void ShowcaseModule::setScreen(const std::string& screen) {
    khy::ui::Page* input = nullptr;
    if (auto* is = m_app->getModule<InputScreen>()) input = is->page();
    if (screen == "input" ? !(input && input->loaded()) : !(m_pages.count(screen) && m_pages[screen]->loaded())) return;
    m_screen = screen;
    for (auto& [id, page] : m_pages) {
        if (!page->loaded()) continue;
        if (id == screen) page->show();
        else page->hide();
    }
    if (input && input->loaded()) {
        if (screen == "input") input->show();
        else input->hide();
    }
    // The nav bar is drawn on top but doesn't take the focus: the screen
    // keeps it, so a controller's first press lands on the screen's first
    // control, not on the "Main menu" tab.
    if (m_nav) m_nav->show();
    if (screen == "loading") {
        m_progress = 0.0f;
        m_stepIndex = 0;
        syncLoading();
    }
    if (screen == "dialog" && m_node < 0) startDialogNode(0);
    if (screen == "settings") refreshKeyRows(); // the Input screen may have changed them
    syncNav();
}

void ShowcaseModule::buildNavModel() {
    m_nav = std::make_unique<khy::ui::Page>(*m_app, "nav");
    m_nav->declare("screen", m_screen);
    m_nav->declare("ui_scale", 1.0f);
    m_nav->declare("width", 0);
    m_nav->declare("height", 0);
    m_nav->on("go", [this](const Args& a) { setScreen(argString(a, 0)); });
}

void ShowcaseModule::syncNav() {
    if (!m_nav) return;
    m_nav->set("screen", m_screen);
    m_nav->set("ui_scale", m_uiScaleShown);
    m_nav->set("width", m_width);
    m_nav->set("height", m_height);
}

static khy::ui::Page& pageOf(std::map<std::string, std::unique_ptr<khy::ui::Page>>& pages, const char* screen, khy::Application& app, const char* model) {
    auto& p = pages[screen];
    if (!p) p = std::make_unique<khy::ui::Page>(app, model);
    return *p;
}

void ShowcaseModule::buildMenuModel() {
    khy::ui::Page& p = pageOf(m_pages, "menu", *m_app, "menu");
    p.declare("version", m_version);
    p.declare("fps", 0);
    p.declare("show_credits", false);
    p.declare("show_quit", false);
    p.on("go", [this](const Args& a) { setScreen(argString(a, 0)); });
    p.on("quit", [this](const Args&) { m_app->window().requestClose(); });
    p.onChange("show_credits", [this](const Value& v) { m_showCredits = v.asBool(); });
    p.onChange("show_quit", [this](const Value& v) { m_showQuit = v.asBool(); });
}

void ShowcaseModule::syncMenu() {
    khy::ui::Page& p = *m_pages["menu"];
    p.set("fps", m_fps);
    p.set("show_credits", m_showCredits);
    p.set("show_quit", m_showQuit);
}

// ------------------------------------------------------------------ settings

// The screen's controls and where each one lands in the engine's settings: a control the player moves writes the setting
// (update() then applies it live); every frame the page is given the settings' values back.
void ShowcaseModule::buildSettingsModel() {
    khy::ui::Page& p = pageOf(m_pages, "settings", *m_app, "settings");
    khy::EngineSettings& s = m_settings->settings();
    m_settingsPath = m_settings->path();
    const auto flag = [&](const char* name, bool& field) {
        p.declare(name, field);
        p.onChange(name, [&field](const Value& v) { field = v.asBool(); });
    };
    const auto number = [&](const char* name, float& field) {
        p.declare(name, field);
        p.onChange(name, [&field](const Value& v) { field = static_cast<float>(v.asNumber()); });
    };
    const auto whole = [&](const char* name, int& field) {
        p.declare(name, field);
        p.onChange(name, [&field](const Value& v) { field = v.asInt(); });
    };
    flag("fullscreen", s.graphics.fullscreen);
    flag("vsync", s.graphics.vsync);
    number("fps_limit", s.graphics.frameRateLimit);
    number("fov", s.graphics.fieldOfView);
    flag("shadows", s.graphics.shadows);
    number("brightness", s.graphics.brightness);
    number("ui_scale", s.graphics.uiScale);
    flag("debug_overlay", s.graphics.showDebugOverlay);
    whole("master", s.audio.master);
    whole("music", s.audio.music);
    whole("effects", s.audio.effects);
    flag("mute_unfocused", s.audio.muteWhenUnfocused);
    number("sensitivity", s.controls.mouseSensitivity);
    flag("invert_y", s.controls.invertY);
    p.declare("difficulty", s.gameplay.difficulty);
    p.onChange("difficulty", [&s](const Value& v) { s.gameplay.difficulty = v.asText(); });
    flag("damage_numbers", s.gameplay.showDamageNumbers);
    whole("max_steps", s.gameplay.maxPhysicsStepsPerFrame);
    p.declare("path", m_settingsPath);
    p.declare("dirty", false);
    p.on("save", [this](const Args&) {
        m_settings->apply();
        m_settings->save();
    });
    p.on("revert", [this](const Args&) { m_settings->revert(); });
    p.on("reset_defaults", [this](const Args&) { m_settings->resetToDefaults(); });
    p.on("go", [this](const Args& a) { setScreen(argString(a, 0)); });

    // The simple key list: one row per action a player would change, its
    // key and its controller button; pick one and press the new one.
    p.declare("keys", Value::list());
    p.declare("key_status", std::string());
    p.declare("key_waiting", false);
    p.on("bind_key", [this](const Args& a) { startKeyCapture(argInt(a, 0), false); });
    p.on("bind_pad", [this](const Args& a) { startKeyCapture(argInt(a, 0), true); });
    p.on("keys_default", [this](const Args&) {
        auto* input = m_app->getModule<khy::InputModule>();
        if (!input) return;
        for (int pl = 0; pl < input->players(); ++pl) input->map(pl).restoreDefaults();
        m_keyStatus = input->save() ? "Back to the default keys and buttons" : "Could not write " + input->path();
        refreshKeyRows();
    });
    // (refreshKeyRows() runs once the page is loaded: init() calls it from setScreen.)
}

void ShowcaseModule::syncSettings() {
    khy::ui::Page& p = *m_pages["settings"];
    const khy::EngineSettings& s = m_settings->settings();
    p.set("fullscreen", s.graphics.fullscreen);
    p.set("vsync", s.graphics.vsync);
    p.set("fps_limit", s.graphics.frameRateLimit);
    p.set("fov", s.graphics.fieldOfView);
    p.set("shadows", s.graphics.shadows);
    p.set("brightness", s.graphics.brightness);
    p.set("ui_scale", s.graphics.uiScale);
    p.set("debug_overlay", s.graphics.showDebugOverlay);
    p.set("master", s.audio.master);
    p.set("music", s.audio.music);
    p.set("effects", s.audio.effects);
    p.set("mute_unfocused", s.audio.muteWhenUnfocused);
    p.set("sensitivity", s.controls.mouseSensitivity);
    p.set("invert_y", s.controls.invertY);
    p.set("difficulty", s.gameplay.difficulty);
    p.set("damage_numbers", s.gameplay.showDamageNumbers);
    p.set("max_steps", s.gameplay.maxPhysicsStepsPerFrame);
    p.set("dirty", m_settings->hasUnsavedChanges());
    p.set("key_status", m_keyStatus);
    p.set("key_waiting", !m_keyCapture.empty());
    Value keys = Value::list();
    for (const KeyRow& r : m_keyRows) {
        Value v = Value::object();
        v["id"] = r.id; v["label"] = r.label; v["key"] = r.key; v["pad"] = r.pad; v["wait_key"] = r.waitKey; v["wait_pad"] = r.waitPad;
        keys.push(std::move(v));
    }
    p.set("keys", std::move(keys));
}

void ShowcaseModule::refreshKeyRows() {
    auto* input = m_app->getModule<khy::InputModule>();
    m_keyRows.clear();
    if (input) {
        const khy::InputMap& map = input->map(0);
        const khy::ButtonPrompts& prompts = input->prompts();
        khy::PromptStyle pad = input->promptStyle(0);
        if (!khy::isPadStyle(pad)) pad = khy::PromptStyle::Xbox;
        auto glyphs = [&](khy::PromptStyle style, const std::string& id) {
            const auto g = prompts.actionGlyphs(style, map, id);
            return g.empty() ? std::string("not set") : prompts.rml(g);
        };
        for (const std::string& id : khy::GameShellModule::remappable(map)) {
            const khy::ActionDef* a = map.action(id);
            KeyRow r;
            r.id = id;
            r.label = a && !a->label.empty() ? a->label : id;
            r.key = glyphs(khy::PromptStyle::Keyboard, id);
            r.pad = glyphs(pad, id);
            r.waitKey = id == m_keyCapture && !m_keyCapturePad;
            r.waitPad = id == m_keyCapture && m_keyCapturePad;
            m_keyRows.push_back(std::move(r));
        }
    }
    if (m_pages.count("settings") && m_pages["settings"]->loaded()) syncSettings();
}

void ShowcaseModule::startKeyCapture(int row, bool pad) {
    if (row < 0 || row >= static_cast<int>(m_keyRows.size())) return;
    m_keyCapture = m_keyRows[static_cast<size_t>(row)].id;
    m_keyCapturePad = pad;
    m_keyCaptureArmed = false; // the A press that clicked the row isn't the new button
    m_keyStatus = pad ? "Press the new controller button for " + m_keyRows[static_cast<size_t>(row)].label + " (Start: cancel)"
                      : "Press the new key or mouse button for " + m_keyRows[static_cast<size_t>(row)].label + " (Esc: cancel)";
    refreshKeyRows();
}

void ShowcaseModule::finishKeyCapture(const khy::InputSource* source) {
    auto* input = m_app->getModule<khy::InputModule>();
    if (source && input) {
        const auto cls = m_keyCapturePad ? khy::GameShellModule::DeviceClass::Controller : khy::GameShellModule::DeviceClass::KeyboardMouse;
        bool any = false;
        for (int p = 0; p < input->players(); ++p) any |= khy::GameShellModule::rebind(input->map(p), m_keyCapture, cls, *source);
        m_keyStatus = !any ? "That can't be used here" : input->save() ? "Saved" : "Could not write " + input->path();
    } else {
        m_keyStatus.clear();
    }
    m_keyCapture.clear();
    for (int p = 0; input && p < input->players(); ++p) input->map(p).resetStates(); // the press isn't also an action
    refreshKeyRows();
}

// While a row waits: the next key, mouse button or controller button (a
// trigger pulled past halfway counts too) becomes the binding.
void ShowcaseModule::keyCaptureEvent(const khy::InputEvent& e) {
    if (e.type == khy::EventType::KeyDown && !e.repeat) {
        if (e.key == khy::Key::Escape) {
            finishKeyCapture(nullptr);
        } else if (!m_keyCapturePad) {
            const khy::InputSource s = khy::InputModule::key(e.key);
            finishKeyCapture(&s);
        }
    } else if (e.type == khy::EventType::MouseDown && !m_keyCapturePad) {
        const khy::InputSource s = khy::InputModule::mouse(e.button);
        finishKeyCapture(&s);
    } else if (e.type == khy::EventType::PadButtonDown && m_keyCapturePad) {
        if (e.padButton == khy::PadButton::Start) {
            finishKeyCapture(nullptr);
        } else {
            const khy::InputSource s = khy::InputModule::pad(e.padButton);
            finishKeyCapture(&s);
        }
    } else if (e.type == khy::EventType::PadAxisMove && m_keyCapturePad &&
               (e.padAxis == khy::PadAxis::LeftTrigger || e.padAxis == khy::PadAxis::RightTrigger) && e.value > 0.6f) {
        const khy::InputSource s = khy::InputModule::padAxis(e.padAxis, 1);
        finishKeyCapture(&s);
    }
}

// ------------------------------------------------------------------ inventory

void ShowcaseModule::buildInventoryModel() {
    khy::ui::Page& p = pageOf(m_pages, "inventory", *m_app, "inv");
    p.declare("bag", Value::list());
    p.declare("equipment", Value::list());
    p.declare("filters", Value::list());
    p.declare("filter", m_filter);
    p.declare("selected", std::string());
    p.declare("detail", itemValue(Item{}));
    p.declare("weight", 0.0f);
    p.declare("max_weight", m_maxWeight);
    p.declare("gold", m_gold);
    p.declare("toast", std::string());
    p.onChange("filter", [this](const Value& v) { m_filter = v.asText(); });

    // Emoji icons (Noto Color Emoji is the UI's fallback font) — no image
    // assets needed, and they render in color at any UI scale.
    m_bag.assign(30, Item{});
    std::vector<Item> start = {
        makeItem("⚔", "Knight's Longsword", "rare", "Weapon", "weapon", 34, 0, 4.5f, 420, 1, "Balanced for both cutting and thrusting."),
        makeItem("🏹", "Elmwood Bow", "uncommon", "Weapon", "weapon", 22, 0, 1.8f, 160, 1, "Light, quick, and quietly deadly."),
        makeItem("🪓", "Woodsman's Axe", "common", "Weapon", "weapon", 18, 0, 3.2f, 45, 1, "Chops trees. Also other things."),
        makeItem("🔱", "Tide-Caller Trident", "legendary", "Weapon", "weapon", 61, 0, 5.0f, 5200, 1, "The sea remembers who carried it."),
        makeItem("🛡", "Oak Kite Shield", "uncommon", "Armor", "offhand", 0, 18, 5.5f, 140, 1, "Scorched on one side. Nobody asks why."),
        makeItem("⛑", "Iron Helm", "common", "Armor", "head", 0, 9, 2.4f, 60, 1, "Dented, but honest."),
        makeItem("🥋", "Padded Gambeson", "common", "Armor", "chest", 0, 12, 3.8f, 75, 1, "Warm in winter. Too warm in summer."),
        makeItem("👖", "Leather Greaves", "uncommon", "Armor", "legs", 0, 8, 2.1f, 90, 1, "Supple and quiet."),
        makeItem("💍", "Ring of the Magpie", "epic", "Armor", "ring", 5, 5, 0.1f, 1800, 1, "Shinies find you."),
        makeItem("🧪", "Health Potion", "common", "Consumable", "", 0, 0, 0.3f, 25, 5, "Restores 40 health. Tastes of cherries and regret."),
        makeItem("🫙", "Mana Draught", "uncommon", "Consumable", "", 0, 0, 0.3f, 40, 3, "Restores 30 mana."),
        makeItem("🍎", "Crisp Apple", "common", "Consumable", "", 0, 0, 0.2f, 2, 8, "An apple a day."),
        makeItem("🍖", "Roast Haunch", "common", "Consumable", "", 0, 0, 1.0f, 12, 2, "Restores stamina over time."),
        makeItem("💎", "Flawless Sapphire", "epic", "Material", "", 0, 0, 0.1f, 950, 2, "Cut by someone who knew what they were doing."),
        makeItem("🪵", "Oak Plank", "common", "Material", "", 0, 0, 1.5f, 3, 12, "Building material."),
        makeItem("🔩", "Iron Bolt", "common", "Material", "", 0, 0, 0.1f, 1, 40, "Holds things together."),
        makeItem("📜", "Scroll of Recall", "rare", "Consumable", "", 0, 0, 0.1f, 300, 1, "Returns you to the last shrine."),
        makeItem("🗝", "Rusty Key", "uncommon", "Material", "", 0, 0, 0.1f, 0, 1, "Opens something. Somewhere."),
    };
    for (size_t i = 0; i < start.size(); ++i) m_bag[i] = start[i];

    const std::pair<const char*, const char*> kEquipSlots[] = {
        {"head", "Head"}, {"chest", "Chest"}, {"legs", "Legs"}, {"weapon", "Main hand"}, {"offhand", "Off hand"}, {"ring", "Ring"},
    };
    for (auto& [type, label] : kEquipSlots) {
        Item slot;
        slot.slotType = type;
        slot.slotLabel = label;
        m_equipment.push_back(slot);
    }
    recomputeWeight();

    // hover follows the mouse and the focus (a controller or the arrow
    // keys), so the details panel works without a mouse too.
    p.on("hover", [this](const Args& args) {
        m_hovered = argString(args, 0);
        if (Item* item = slotById(m_hovered); item && !item->empty()) {
            m_detail = *item;
            syncInventory();
        }
    });
    // Click (or pad A) an item to pick it up, then another slot to put it
    // there: the same move as dragging, for a controller or the keyboard.
    // Pressing the picked slot again puts it back.
    p.on("select", [this](const Args& args) {
        const std::string id = argString(args, 0);
        const Item* picked = slotById(m_selected);
        if (id == m_selected) {
            m_selected.clear();
        } else if (picked && !picked->empty()) {
            const std::string from = m_selected;
            m_selected.clear();
            moveItem(from, id);
        } else {
            m_selected = id;
            if (const Item* item = slotById(id); item && !item->empty()) showInventoryToast(item->name + ": pick a slot to move it to");
        }
        syncInventory();
    });
    p.on("use", [this](const Args& args) { useItem(argString(args, 0)); });
    p.on("sort", [this](const Args&) {
        std::stable_sort(m_bag.begin(), m_bag.end(), [](const Item& a, const Item& b) {
            if (a.empty() != b.empty()) return !a.empty();
            return rarityRank(a.rarity) > rarityRank(b.rarity);
        });
        syncInventory();
        showInventoryToast("Sorted by rarity");
    });
    p.on("go", [this](const Args& a) { setScreen(argString(a, 0)); });
    // Dragging one item onto another slot (the .item inside a slot carries the slot's id too).
    p.listen(".slot", "dragdrop", [this](const khy::ui::ElementEvent& ev) {
        const std::string from = ev.draggedAttr("slot"), to = ev.dropTargetAttr("slot");
        if (!from.empty() && !to.empty()) moveItem(from, to);
    });
    syncInventory();
}

void ShowcaseModule::syncInventory() {
    auto it = m_pages.find("inventory");
    if (it == m_pages.end()) return;
    khy::ui::Page& p = *it->second;
    p.set("bag", listOf(m_bag, itemValue));
    p.set("equipment", listOf(m_equipment, itemValue));
    p.set("filters", stringList(m_filters));
    p.set("selected", m_selected);
    p.set("detail", itemValue(m_detail));
    p.set("weight", m_weight);
    p.set("gold", m_gold);
    p.set("toast", m_invToast);
}

ShowcaseModule::Item* ShowcaseModule::slotById(const std::string& id) {
    if (id.size() < 2) return nullptr;
    int index = khy::toInt(id.c_str() + 1);
    std::vector<Item>& list = (id[0] == 'e') ? m_equipment : m_bag;
    if (index < 0 || index >= static_cast<int>(list.size())) return nullptr;
    return &list[static_cast<size_t>(index)];
}

void ShowcaseModule::moveItem(const std::string& from, const std::string& to) {
    Item* src = slotById(from);
    Item* dst = slotById(to);
    if (!src || !dst || src == dst || src->empty()) return;

    // Equipment slots only take the matching item type, in both directions
    // of a swap.
    auto fits = [](const Item& item, const Item& slot, bool slotIsEquipment) {
        return !slotIsEquipment || item.empty() || item.equipType == slot.slotType;
    };
    bool srcIsEquip = from[0] == 'e', dstIsEquip = to[0] == 'e';
    if (!fits(*src, *dst, dstIsEquip) || !fits(*dst, *src, srcIsEquip)) {
        showInventoryToast("✖ " + src->name + " doesn't go in " + (dstIsEquip ? dst->slotLabel : std::string("that slot")));
        return;
    }
    // Same item type stacks instead of swapping.
    if (!dstIsEquip && !dst->empty() && dst->name == src->name && src->count > 0 && src->category != "Weapon" && src->category != "Armor") {
        dst->count += src->count;
        *src = Item{};
        if (srcIsEquip) { /* unreachable: equipment never stacks */ }
    } else {
        std::swap(src->icon, dst->icon); std::swap(src->name, dst->name); std::swap(src->rarity, dst->rarity);
        std::swap(src->category, dst->category); std::swap(src->equipType, dst->equipType);
        std::swap(src->description, dst->description); std::swap(src->count, dst->count);
        std::swap(src->power, dst->power); std::swap(src->armor, dst->armor);
        std::swap(src->weight, dst->weight); std::swap(src->value, dst->value);
        // slotLabel/slotType stay with the slot, not the item.
    }
    if (dstIsEquip && !dst->empty()) showInventoryToast("Equipped " + dst->name);
    recomputeWeight();
    syncInventory();
}

void ShowcaseModule::useItem(const std::string& id) {
    Item* item = slotById(id);
    if (!item || item->category != "Consumable") return;
    showInventoryToast("Used " + item->name + (item->name == "Health Potion" ? " — +40 health" : (item->name == "Mana Draught" ? " — +30 mana" : "")));
    if (item->name == "Health Potion") m_hp = std::min<float>(static_cast<float>(m_maxHp), m_hp + 40.0f);
    if (item->name == "Mana Draught") m_mp = std::min(static_cast<float>(m_maxMp), m_mp + 30.0f);
    if (--item->count <= 0) *item = Item{};
    if (id == m_selected) m_selected.clear();
    recomputeWeight();
    syncInventory();
}

void ShowcaseModule::recomputeWeight() {
    m_weight = 0.0f;
    for (auto* list : { &m_bag, &m_equipment }) {
        for (const Item& it : *list) m_weight += it.weight * static_cast<float>(std::max(it.count, it.empty() ? 0 : 1));
    }
}

void ShowcaseModule::showInventoryToast(const std::string& text) {
    m_invToast = text;
    m_invToastTtl = 2.5f;
    syncInventory();
}

void ShowcaseModule::updateInventoryToast(float dt) {
    if (m_invToastTtl > 0.0f && khy::tickDown(m_invToastTtl, dt)) {
        m_invToast.clear();
        syncInventory();
    }
}

// ------------------------------------------------------------------ HUD

void ShowcaseModule::buildHudModel() {
    khy::ui::Page& p = pageOf(m_pages, "hud", *m_app, "hud");
    for (const char* name : { "abilities", "blips", "quests", "toasts", "damage" }) p.declare(name, Value::list());
    for (const char* name : { "hp", "ghost_hp", "mp", "sp", "xp" }) p.declare(name, 0.0f);
    for (const char* name : { "max_hp", "max_mp", "xp_next", "level" }) p.declare(name, 0);
    p.declare("player_name", m_playerName);
    p.declare("heading", m_heading);
    p.declare("hit_flash", false);

    m_abilities = {
        { "🗡", "Slash", 0.0f, 1.2f, 0.0f }, { "🔥", "Fireball", 0.0f, 4.0f, 20.0f }, { "🛡", "Guard", 0.0f, 8.0f, 0.0f },
        { "❄", "Frost Nova", 0.0f, 12.0f, 30.0f }, { "💚", "Mend", 0.0f, 15.0f, 25.0f }, { "🌀", "Blink", 0.0f, 6.0f, 15.0f },
    };
    m_blips = { { "enemy", 30, 35, 4, 2 }, { "enemy", 70, 62, -3, 3 }, { "enemy", 58, 28, 2, -4 }, { "quest", 78, 22, 0, 0 } };
    m_quests = {
        { "The Blacksmith's Debt", "Talk to Brunhild at the forge", false },
        { "Wolves at the Gate", "Wolves slain: 3 / 8", false },
        { "A Key to Nowhere", "Found the rusty key", true },
    };

    p.on("cast", [this](const Args& a) { castAbility(argInt(a, 0)); });
    p.on("take_damage", [this](const Args&) { takeHit(); });
    p.on("add_loot", [this](const Args&) {
        static const char* kLoot[] = { "🪙 +35 gold", "💎 Flawless Sapphire", "🧪 Health Potion ×2", "🪵 Oak Plank ×4", "📜 Scroll of Recall" };
        addToast(std::string("Looted ") + kLoot[static_cast<int>(random01() * 4.99f)], "loot");
    });
    syncHud();
}

// Continuous values go out every frame; the lists only when they change (the page compares), so the toast and damage
// elements are not rebuilt, and their entrance animations not restarted, every frame.
void ShowcaseModule::syncHud() {
    auto it = m_pages.find("hud");
    if (it == m_pages.end()) return;
    khy::ui::Page& p = *it->second;
    p.set("hp", m_hp);
    p.set("ghost_hp", m_ghostHp);
    p.set("max_hp", m_maxHp);
    p.set("mp", m_mp);
    p.set("max_mp", m_maxMp);
    p.set("sp", m_sp);
    p.set("xp", m_xp);
    p.set("xp_next", m_xpNext);
    p.set("level", m_level);
    p.set("heading", m_heading);
    p.set("hit_flash", m_hitFlash);
    p.set("abilities", listOf(m_abilities, [](const Ability& a) {
        Value v = Value::object();
        v["icon"] = a.icon; v["cooldown"] = a.cooldown; v["max_cooldown"] = a.maxCooldown;
        return v;
    }));
    p.set("blips", listOf(m_blips, [](const Blip& b) {
        Value v = Value::object();
        v["kind"] = b.kind; v["x"] = b.x; v["y"] = b.y;
        return v;
    }));
    p.set("quests", listOf(m_quests, [](const Quest& q) {
        Value v = Value::object();
        v["title"] = q.title; v["step"] = q.step; v["done"] = q.done;
        return v;
    }));
    p.set("toasts", listOf(m_toasts, [](const Toast& t) {
        Value v = Value::object();
        v["text"] = t.text; v["kind"] = t.kind;
        return v;
    }));
    p.set("damage", listOf(m_damage, [](const Damage& d) {
        Value v = Value::object();
        v["amount"] = d.amount; v["x"] = d.x; v["y"] = d.y; v["crit"] = d.crit;
        return v;
    }));
}

void ShowcaseModule::addToast(const std::string& text, const std::string& kind) {
    m_toasts.push_back({ text, kind, 4.0f });
    if (m_toasts.size() > 5) m_toasts.erase(m_toasts.begin());
    syncHud();
}

void ShowcaseModule::castAbility(int index) {
    if (index < 0 || index >= static_cast<int>(m_abilities.size())) return;
    Ability& a = m_abilities[static_cast<size_t>(index)];
    if (a.cooldown > 0.0f) {
        addToast(a.name + " is not ready", "warn");
        return;
    }
    if (m_mp < a.manaCost) {
        addToast("Not enough mana for " + a.name, "warn");
        return;
    }
    m_mp -= a.manaCost;
    a.cooldown = a.maxCooldown;
    if (a.name == "Mend") m_hp = std::min(static_cast<float>(m_maxHp), m_hp + 35.0f);
    if (a.name == "Slash" || a.name == "Fireball" || a.name == "Frost Nova") {
        bool crit = random01() < 0.25f;
        int amount = static_cast<int>((a.name == "Slash" ? 18.0f : 42.0f) * (crit ? 2.0f : 1.0f) * (0.85f + random01() * 0.3f));
        bool show = m_settings->settings().gameplay.showDamageNumbers;
        if (show) m_damage.push_back({ amount, 44.0f + random01() * 12.0f, 38.0f + random01() * 10.0f, 1.1f, crit });
        m_xp += static_cast<float>(amount) * 0.5f;
        if (m_xp >= static_cast<float>(m_xpNext)) {
            m_xp -= static_cast<float>(m_xpNext);
            ++m_level;
            addToast("Level up! You are now level " + std::to_string(m_level), "xp");
        }
    }
    syncHud();
}

void ShowcaseModule::takeHit() {
    const std::string& difficulty = m_settings->settings().gameplay.difficulty;
    float scale = difficulty == "easy" ? 0.5f : difficulty == "hard" ? 1.6f : 1.0f;
    float amount = (8.0f + random01() * 14.0f) * scale;
    m_hp = std::max(0.0f, m_hp - amount);
    m_ghostDelay = 0.6f; // the pale "ghost" bar lingers, then catches up
    m_hitFlash = true;
    m_hitFlashTtl = 0.5f;
    if (m_hp <= 0.0f) {
        addToast("You were defeated — respawning", "warn");
        m_hp = static_cast<float>(m_maxHp);
        m_ghostHp = m_hp;
    }
    syncHud();
}

void ShowcaseModule::updateHud(float dt) {
    m_hudTime += dt;
    m_mp = std::min(static_cast<float>(m_maxMp), m_mp + 3.0f * dt);
    m_sp = 70.0f + 30.0f * std::sin(m_hudTime * 0.7f);
    m_hp = std::min(static_cast<float>(m_maxHp), m_hp + 1.5f * dt);
    if (khy::tickDown(m_ghostDelay, dt)) m_ghostHp = m_hp;
    else m_ghostHp = std::max(m_ghostHp, m_hp);
    for (Ability& a : m_abilities) a.cooldown = std::max(0.0f, a.cooldown - dt);
    for (Blip& b : m_blips) {
        b.x += b.vx * dt;
        b.y += b.vy * dt;
        if (b.x < 12 || b.x > 88) b.vx = -b.vx;
        if (b.y < 12 || b.y > 88) b.vy = -b.vy;
    }
    static const char* kHeadings[] = { "N", "NE", "E", "SE", "S", "SW", "W", "NW" };
    float yawDeg = std::fmod(m_hudTime * 12.0f, 360.0f);
    m_heading = std::string("‹ ") + kHeadings[static_cast<int>((yawDeg + 22.5f) / 45.0f) % 8] + "  " +
                std::to_string(static_cast<int>(yawDeg)) + "° ›";
    for (Toast& t : m_toasts) t.ttl -= dt;
    m_toasts.erase(std::remove_if(m_toasts.begin(), m_toasts.end(), [](const Toast& t) { return t.ttl <= 0.0f; }), m_toasts.end());
    for (Damage& d : m_damage) d.ttl -= dt;
    m_damage.erase(std::remove_if(m_damage.begin(), m_damage.end(), [](const Damage& d) { return d.ttl <= 0.0f; }), m_damage.end());
    if (m_hitFlash && khy::tickDown(m_hitFlashTtl, dt)) m_hitFlash = false;
    if (khy::tickDown(m_nextAutoHit, dt)) {
        takeHit();
        m_nextAutoHit = 5.0f + random01() * 5.0f;
    }
    syncHud();
}

// ------------------------------------------------------------------ dialogue & chat

void ShowcaseModule::buildDialogModel() {
    khy::ui::Page& p = pageOf(m_pages, "dialog", *m_app, "dialog");
    for (const char* name : { "speaker", "role", "portrait", "shown_text" }) p.declare(name, std::string());
    p.declare("typing", false);
    p.declare("choices", Value::list());
    p.declare("messages", Value::list());
    p.declare("draft", std::string());
    p.onChange("draft", [this](const Value& v) { m_draft = v.asText(); });

    m_nodes = {
        { "Brunhild", "Blacksmith of Emberfall", "👩",
          "Ah, a new face. You've the look of someone who breaks swords faster than I can make them. What brings you to my forge?",
          { { "I need my longsword repaired.", 1 }, { "Your brother says you owe him money.", 2 }, { "What's that glowing ore?", 3 }, { "Just passing through.", -1, true } } },
        { "Brunhild", "Blacksmith of Emberfall", "👩",
          "Let me see it... Mm. Notched, bent, and is that troll blood? Forty gold, and I'll have it sharper than your wit by morning.",
          { { "Deal. (Pay 40 gold)", 4 }, { "Forty? That's robbery.", 5 }, { "Never mind.", 0 } } },
        { "Brunhild", "Blacksmith of Emberfall", "👩",
          "Owe HIM? That weasel still has my good tongs. You tell Gunnar that when the tongs come home, so does his coin.",
          { { "I'll pass that along.", 0 }, { "Goodbye.", -1, true } } },
        { "Brunhild", "Blacksmith of Emberfall", "👩",
          "Starsteel. Fell out of the sky last winter, over the Hollow Keep. Burns hotter than anything I've worked. Bring me more and I'll make you something worth dying for.",
          { { "Where exactly did it fall?", 6 }, { "Back.", 0 } } },
        { "Brunhild", "Blacksmith of Emberfall", "👩",
          "Coin first, compliments later. Come back at dawn.", { { "Goodbye.", -1, true } } },
        { "Brunhild", "Blacksmith of Emberfall", "👩",
          "Robbery is the bandits on the north road. This is craftsmanship. Thirty-five, and not a copper less.",
          { { "Fine, thirty-five.", 4 }, { "I'll find another smith.", -1, true } } },
        { "Brunhild", "Blacksmith of Emberfall", "👩",
          "The old watchtower east of the keep. The wolves have been thick there since. Bring a torch — and a better sword.",
          { { "Thanks. (Quest updated)", 0 } } },
    };
    m_node = -1;
    m_messages = {
        { "", "Welcome to the showcase chat. Messages are plain data-bound text — try typing <b>markup</b>.", "#8b93aa", true },
        { "Brunhild", "Forge is open till sundown.", "#ffcf5c", false },
        { "Gunnar", "Don't believe a word she says about the tongs.", "#6fe39a", false },
    };

    p.on("skip", [this](const Args&) { finishTyping(); });
    p.on("choose", [this](const Args& a) { chooseDialog(argInt(a, 0)); });
    p.on("send", [this](const Args&) { sendChat(); });
}

void ShowcaseModule::syncDialog() {
    auto it = m_pages.find("dialog");
    if (it == m_pages.end()) return;
    khy::ui::Page& p = *it->second;
    p.set("speaker", m_speaker);
    p.set("role", m_role);
    p.set("portrait", m_portrait);
    p.set("shown_text", m_shownText);
    p.set("typing", m_typing);
    p.set("draft", m_draft);
    p.set("choices", listOf(m_choices, [](const Choice& c) {
        Value v = Value::object();
        v["text"] = c.text; v["leave"] = c.leave;
        return v;
    }));
    p.set("messages", listOf(m_messages, [](const ChatMessage& m) {
        Value v = Value::object();
        v["who"] = m.who; v["text"] = m.text; v["color"] = m.color; v["system"] = m.system;
        return v;
    }));
}

void ShowcaseModule::startDialogNode(int node) {
    if (node < 0 || node >= static_cast<int>(m_nodes.size())) node = 0;
    m_node = node;
    const DialogNode& n = m_nodes[static_cast<size_t>(node)];
    m_speaker = n.speaker;
    m_role = n.role;
    m_portrait = n.portrait;
    m_fullText = n.text;
    m_shownText.clear();
    m_typedBytes = 0;
    m_typeClock = 0.0f;
    m_typing = true;
    m_choices = n.choices;
    syncDialog();
}

void ShowcaseModule::finishTyping() {
    if (!m_typing) return;
    m_shownText = m_fullText;
    m_typedBytes = m_fullText.size();
    m_typing = false;
    syncDialog();
}

void ShowcaseModule::chooseDialog(int index) {
    if (m_typing || index < 0 || index >= static_cast<int>(m_choices.size())) return;
    const Choice& choice = m_choices[static_cast<size_t>(index)];
    if (choice.leave || choice.next < 0) {
        m_messages.push_back({ "", "You leave the forge.", "#8b93aa", true });
        syncDialog();
        startDialogNode(0);
        setScreen("hud");
        return;
    }
    int price = (m_node == 5) ? 35 : 40;
    if (choice.next == 4 && m_gold >= price) {
        m_gold -= price;
        syncInventory();
    }
    startDialogNode(choice.next);
}

void ShowcaseModule::sendChat() {
    // Data-bound {{ text }} is inserted as a text node by RmlUi — typed
    // "<b>" shows up literally, never as markup. This is the safe path
    // for any player-written text (see also khy/RmlTextSafety.h).
    std::string text = m_draft;
    text.erase(0, text.find_first_not_of(" \t"));
    if (text.empty()) return;
    m_messages.push_back({ "You", text, "#7a9bff", false });
    if (m_messages.size() > 60) m_messages.erase(m_messages.begin());
    m_draft.clear();
    m_npcReplyTimer = 1.2f;
    syncDialog();
}

void ShowcaseModule::updateDialog(float dt) {
    if (m_typing) {
        m_typeClock += dt;
        // ~45 characters/second; advance whole UTF-8 code points so
        // emoji and accents never get cut in half.
        while (m_typeClock > 1.0f / 45.0f && m_typedBytes < m_fullText.size()) {
            m_typeClock -= 1.0f / 45.0f;
            do { ++m_typedBytes; } while (m_typedBytes < m_fullText.size() && (static_cast<unsigned char>(m_fullText[m_typedBytes]) & 0xC0) == 0x80);
        }
        m_shownText = m_fullText.substr(0, m_typedBytes);
        if (m_typedBytes >= m_fullText.size()) m_typing = false;
        syncDialog();
    }
    if (m_npcReplyTimer > 0.0f && khy::tickDown(m_npcReplyTimer, dt)) {
        static const char* kReplies[] = { "Aye.", "Speak up, the bellows are loud!", "Hah! Good one.", "Bring me starsteel and we'll talk." };
        m_messages.push_back({ "Brunhild", kReplies[static_cast<int>(random01() * 3.99f)], "#ffcf5c", false });
        syncDialog();
    }
}

// ------------------------------------------------------------------ loading

void ShowcaseModule::buildLoadingModel() {
    khy::ui::Page& p = pageOf(m_pages, "loading", *m_app, "loading");
    p.declare("area", m_area);
    p.declare("stage", std::string());
    p.declare("progress", 0.0f);
    p.declare("steps", stringList(m_steps));
    p.declare("step_index", 0);
    p.declare("tip", std::string());
    m_tips = {
        "Everything in this UI is RML + RCSS. Edit demos/rmlui_demo/ui/*.rcss and press F5 to see it change live.",
        "Sizes are in dp: the whole UI scales with window height, times the UI-scale setting.",
        "Drag items onto the equipment slots in the inventory — the wrong type is refused.",
        "The settings screen writes settings.json next to the executable. Delete it to reset.",
        "Physics debris goes to sleep once it settles — watch the Physics panel's awake count.",
    };
    m_tip = m_tips[0];
    p.on("continue_if_ready", [this](const Args&) {
        if (m_progress >= 100.0f) setScreen("hud");
    });
}

void ShowcaseModule::syncLoading() {
    auto it = m_pages.find("loading");
    if (it == m_pages.end()) return;
    khy::ui::Page& p = *it->second;
    p.set("stage", m_stage);
    p.set("progress", m_progress);
    p.set("step_index", m_stepIndex);
    p.set("tip", m_tip);
}

void ShowcaseModule::updateLoading(float dt) {
    if (m_progress < 100.0f) {
        // Uneven speed per stage, like real loading.
        float speed = 14.0f + 10.0f * std::sin(static_cast<float>(m_stepIndex) * 2.1f);
        m_progress = std::min(100.0f, m_progress + speed * dt);
        int step = std::min(static_cast<int>(m_progress / 100.0f * static_cast<float>(m_steps.size())), static_cast<int>(m_steps.size()));
        if (step != m_stepIndex) m_stepIndex = step;
        m_stage = m_progress >= 100.0f ? "Ready" : (m_steps[std::min<size_t>(static_cast<size_t>(m_stepIndex), m_steps.size() - 1)] + "…");
    }
    if (khy::tickUp(m_tipTimer, dt, 5.0f)) {
        m_tipTimer = 0.0f;
        m_tipIndex = (m_tipIndex + 1) % static_cast<int>(m_tips.size());
        m_tip = m_tips[static_cast<size_t>(m_tipIndex)];
    }
    syncLoading();
}

// ------------------------------------------------------------------ frame

void ShowcaseModule::update(const khy::UpdateContext& ctx) {
    float dt = std::min(ctx.dt, 0.1f);
    if (!m_keyCapture.empty()) m_keyCaptureArmed = true;

    // Controller: B = back (like Esc), LB/RB = previous/next screen.
    if (auto* input = m_app->getModule<khy::InputModule>()) {
        const khy::InputMap& m = input->map(0);
        auto* is = m_app->getModule<InputScreen>();
        if (!(is && is->capturing()) && m_keyCapture.empty()) {
            if (m.pressed("ui.back")) {
                if (m_showCredits || m_showQuit) {
                    m_showCredits = m_showQuit = false;
                    syncMenu();
                } else {
                    setScreen("menu");
                }
            }
            const int n = static_cast<int>(std::size(kScreens));
            int cur = 0;
            while (cur < n && m_screen != kScreens[cur]) ++cur;
            if (m.pressed("ui.next")) setScreen(kScreens[(cur + 1) % n]);
            if (m.pressed("ui.prev")) setScreen(kScreens[(cur + n - 1) % n]);
            // Pad X or U uses the item under the focus (or the mouse).
            if (m_screen == "inventory" && m.pressed("inv.use")) useItem(m_hovered);
        }
    }

    // Focusing a control pulls its document to the front; keep the nav
    // bar drawn over the screens (they have translucent backdrops).
    if (m_nav) m_nav->toFront();

    // Live preview: anything a settings control changed gets applied now.
    static khy::EngineSettings lastApplied = m_settings->settings();
    if (m_settings->settings() != lastApplied) {
        m_settings->apply();
        lastApplied = m_settings->settings();
    }

    // nav: scale readout
    glm::uvec2 extent = m_app->frameSize();
    if (static_cast<int>(extent.x) != m_width || static_cast<int>(extent.y) != m_height ||
        std::abs(m_uiScaleShown - m_ui->dpRatio()) > 1e-3f) {
        m_width = static_cast<int>(extent.x);
        m_height = static_cast<int>(extent.y);
        m_uiScaleShown = m_ui->dpRatio();
    }
    m_fpsAccum += ctx.dt;
    ++m_fpsFrames;
    if (m_fpsAccum >= 0.5f) {
        m_fps = static_cast<int>(std::lround(static_cast<float>(m_fpsFrames) / m_fpsAccum));
        m_fpsAccum = 0.0f;
        m_fpsFrames = 0;
    }

    if (m_screen == "hud") updateHud(dt);
    if (m_screen == "dialog") updateDialog(dt);
    if (m_screen == "loading") updateLoading(dt);
    updateInventoryToast(dt);
    syncNav();
    syncMenu();
    syncSettings();
}

void ShowcaseModule::onInput(const khy::InputEvent& event) {
    if (!m_keyCapture.empty()) {
        if (m_keyCaptureArmed) keyCaptureEvent(event);
        return;
    }
    if (event.type != khy::EventType::KeyDown || event.repeat) return;
    const khy::Key key = event.key;

    if (key == khy::Key::F1) {
        auto& s = m_settings->settings();
        s.graphics.showDebugOverlay = !s.graphics.showDebugOverlay;
        return;
    }
    if (key == khy::Key::Escape) {
        // Esc while rebinding cancels the capture, not the screen.
        if (auto* is = m_app->getModule<InputScreen>(); is && is->capturing()) return;
        if (m_showCredits || m_showQuit) {
            m_showCredits = m_showQuit = false;
            syncMenu();
        } else {
            setScreen("menu");
        }
        return;
    }
    const int digit = key >= khy::Key::Num1 && key <= khy::Key::Num9 ? static_cast<int>(key) - static_cast<int>(khy::Key::Num1) : -1;
    if (m_screen == "hud" && digit >= 0 && digit < 6) castAbility(digit);
    if (m_screen == "dialog") {
        const bool typingInChat = m_app->window().textInputActive();
        // RmlUi doesn't submit a <form> on Enter in a text field; do it here.
        if (typingInChat && (key == khy::Key::Return || key == khy::Key::KeypadEnter)) {
            sendChat();
            return;
        }
        if (!typingInChat && key == khy::Key::Space) finishTyping();
        if (!typingInChat && digit >= 0) chooseDialog(digit);
    }
    if (m_screen == "loading" && m_progress >= 100.0f) setScreen("hud");
}

void ShowcaseModule::shutdown() {
    m_pages.clear(); // while the UI is still there (see docs/BUGS.md BUG-025)
    m_nav.reset();
}

} // namespace khy_demo
